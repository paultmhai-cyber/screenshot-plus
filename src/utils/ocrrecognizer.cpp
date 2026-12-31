// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Screenshot+ contributors

#include "ocrrecognizer.h"

#include <QCoreApplication>
#include <QMetaObject>
#include <QPainter>
#include <QPointer>

#include <array>
#include <thread>
#include <utility>

#if defined(Q_OS_WIN)
// Windows.Media.Ocr via C++/WinRT. The headers ship with the Windows
// SDK (cppwinrt folder) and WindowsApp.lib is the umbrella import
// library, both present on the windows-2022 CI runner -- no extra
// DLL to bundle, the engine itself is part of Windows 10/11.
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <cstring>

#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Globalization.h>
#include <winrt/Windows.Graphics.Imaging.h>
#include <winrt/Windows.Media.Ocr.h>
#include <winrt/Windows.Storage.Streams.h>
#endif

namespace {

// @p guard must be created on the caller's (UI) thread, while @p context
// is known alive, and carried by value into the worker. Creating it here
// from a raw context pointer would be UB if the context was destroyed
// while OCR ran. The guard is only tested inside the queued lambda, i.e.
// back on the UI thread.
void deliver(QPointer<QObject> guard,
             const OcrRecognizer::Callback& callback,
             const OcrRecognizer::Outcome& outcome)
{
    QCoreApplication* app = QCoreApplication::instance();
    if (!app) {
        return;
    }
    QMetaObject::invokeMethod(
      app,
      [guard, callback, outcome]() {
          if (guard) {
              callback(outcome);
          }
      },
      Qt::QueuedConnection);
}

#if defined(Q_OS_WIN)

using namespace winrt;
using namespace Windows::Globalization;
using namespace Windows::Graphics::Imaging;
using namespace Windows::Media::Ocr;
using namespace Windows::Storage::Streams;

QString fromHString(const hstring& value)
{
    return QString::fromStdWString(std::wstring(value));
}

struct EngineChoice
{
    OcrEngine engine = nullptr;
    bool vietnameseSupported = false;
};

bool isVietnameseTag(const QString& tag)
{
    const QString lower = tag.toLower();
    return lower == QStringLiteral("vi") ||
           lower.startsWith(QStringLiteral("vi-"));
}

// Vietnamese first, really first: vi-VN, then vi, then any vi* language
// Windows lists as available. Only when no Vietnamese engine can be
// created do we fall back to the user's profile languages, en-US, then
// whatever recogniser exists. Reading Vietnamese with an English engine
// mangles diacritics ("Số" -> "S6", "rồi" -> "rbi"), so the caller also
// reports vietnameseSupported/languageUsed and the UI can warn instead
// of silently returning wrong text. Null engine when the machine has no
// OCR language pack at all.
EngineChoice createEngine()
{
    EngineChoice choice;
    for (const wchar_t* tag : { L"vi-VN", L"vi" }) {
        const Language vietnamese(tag);
        if (OcrEngine::IsLanguageSupported(vietnamese)) {
            choice.vietnameseSupported = true;
            if (OcrEngine engine =
                  OcrEngine::TryCreateFromLanguage(vietnamese)) {
                choice.engine = engine;
                return choice;
            }
        }
    }
    for (const Language& language :
         OcrEngine::AvailableRecognizerLanguages()) {
        if (!isVietnameseTag(fromHString(language.LanguageTag()))) {
            continue;
        }
        choice.vietnameseSupported = true;
        if (OcrEngine engine = OcrEngine::TryCreateFromLanguage(language)) {
            choice.engine = engine;
            return choice;
        }
    }
    // No Vietnamese engine: fall back, but keep vietnameseSupported
    // accurate so the UI can say why diacritics may be wrong.
    if (OcrEngine engine = OcrEngine::TryCreateFromUserProfileLanguages()) {
        choice.engine = engine;
        return choice;
    }
    const Language english(L"en-US");
    if (OcrEngine::IsLanguageSupported(english)) {
        if (OcrEngine engine = OcrEngine::TryCreateFromLanguage(english)) {
            choice.engine = engine;
            return choice;
        }
    }
    for (const Language& language :
         OcrEngine::AvailableRecognizerLanguages()) {
        if (OcrEngine engine = OcrEngine::TryCreateFromLanguage(language)) {
            choice.engine = engine;
            return choice;
        }
    }
    return choice;
}

// Grayscale + gentle linear contrast stretch. No hard threshold: a
// threshold breaks thin Vietnamese diacritics (dấu) into fragments,
// while a linear stretch keeps their grey anti-aliased strokes intact
// and only spreads the actually-used grey range (0.5%-99.5% percentile,
// so a few stray black/white pixels cannot flatten the stretch). The
// stretched value is blended 75/25 with the original to stay gentle on
// noisy/photo backgrounds. A dark border means light-on-dark text
// (dark mode), which Windows OCR reads poorly, so invert to the usual
// dark-on-light.
QImage enhanceForOcr(const QImage& image)
{
    QImage gray = image.convertToFormat(QImage::Format_Grayscale8);
    if (gray.isNull()) {
        return image;
    }
    std::array<qsizetype, 256> histogram{};
    histogram.fill(0);
    for (int y = 0; y < gray.height(); ++y) {
        const uchar* row = gray.constScanLine(y);
        for (int x = 0; x < gray.width(); ++x) {
            ++histogram[row[x]];
        }
    }
    const qsizetype total =
      static_cast<qsizetype>(gray.width()) * gray.height();
    int low = 0;
    int high = 255;
    qsizetype seen = 0;
    for (int v = 0; v < 256; ++v) {
        seen += histogram[v];
        if (seen >= total / 200) { // 0.5th percentile
            low = v;
            break;
        }
    }
    seen = 0;
    for (int v = 255; v >= 0; --v) {
        seen += histogram[v];
        if (seen >= total / 200) { // 99.5th percentile
            high = v;
            break;
        }
    }

    // Border pixels are almost always background.
    double borderSum = 0;
    qsizetype borderCount = 0;
    for (int x = 0; x < gray.width(); ++x) {
        borderSum += gray.constScanLine(0)[x];
        borderSum += gray.constScanLine(gray.height() - 1)[x];
        borderCount += 2;
    }
    for (int y = 1; y + 1 < gray.height(); ++y) {
        borderSum += gray.constScanLine(y)[0];
        borderSum += gray.constScanLine(y)[gray.width() - 1];
        borderCount += 2;
    }
    const bool invert =
      borderCount > 0 && borderSum / static_cast<double>(borderCount) < 110.0;

    const bool stretch = high > low && high - low < 220;
    if (!stretch && !invert) {
        return gray;
    }
    // Floor the grey range used as the stretch denominator: a
    // near-flat region (range of a few levels) would otherwise
    // amplify sensor/JPEG noise into fake strokes.
    const double range = qMax(high - low, 64);
    std::array<uchar, 256> lut{};
    for (int v = 0; v < 256; ++v) {
        double value = v;
        if (stretch) {
            const double stretched =
              qBound(0.0, (v - low) * 255.0 / range, 255.0);
            value = 0.75 * stretched + 0.25 * v;
        }
        if (invert) {
            value = 255.0 - value;
        }
        lut[v] = static_cast<uchar>(qRound(qBound(0.0, value, 255.0)));
    }
    for (int y = 0; y < gray.height(); ++y) {
        uchar* row = gray.scanLine(y);
        for (int x = 0; x < gray.width(); ++x) {
            row[x] = lut[row[x]];
        }
    }
    return gray;
}

// Opaque BGRA bytes for SoftwareBitmap: composite any alpha onto
// white (OCR expects a real background), scale into the engine's size
// limits, and upscale small selections generously -- Windows OCR reads
// small text badly at native size, which showed up as wrong characters.
QImage prepareImage(const QImage& source, uint32_t maxDimension)
{
    if (source.isNull() || source.width() < 1 || source.height() < 1) {
        return QImage();
    }
    QImage image = source;
    if (image.hasAlphaChannel()) {
        QImage opaque(image.size(), QImage::Format_RGB32);
        opaque.fill(Qt::white);
        QPainter painter(&opaque);
        painter.drawImage(0, 0, image);
        painter.end();
        image = opaque;
    }
    const int longest = qMax(image.width(), image.height());
    const double limit =
      maxDimension > 0 ? static_cast<double>(maxDimension) : 10000.0;
    double factor = 1.0;
    if (longest > limit) {
        factor = limit / longest;
    } else if (image.height() < 800) {
        // Aim for ~1000px height (at least ~800 where reachable), capped
        // at 8x -- beyond that smooth interpolation only adds blur -- and
        // capped so neither dimension exceeds the engine limit (a wide,
        // short banner therefore grows less).
        factor = qMin(1000.0 / image.height(), 8.0);
        factor = qMin(factor, limit / longest);
    }
    // Any overshoot of the engine limit scales down, even <1%:
    // RecognizeAsync rejects images past MaxImageDimension.
    // Floor the result so rounding can never push a dimension
    // back over the limit.
    if (factor > 1.01 || factor < 1.0) {
        image = image.scaled(
          qMax(1, static_cast<int>(image.width() * factor)),
          qMax(1, static_cast<int>(image.height() * factor)),
          Qt::IgnoreAspectRatio,
          Qt::SmoothTransformation);
    }
    image = enhanceForOcr(image);
    // White quiet-zone padding: line detection can drop a line that sits
    // close to the selection edge (the last line went missing on a real
    // capture). Padded after enhanceForOcr, which normalises to
    // dark-on-light, so white always matches the background; the pad
    // shrinks rather than exceed the engine's dimension limit.
    int pad = qBound(24, qRound(qMax(image.width(), image.height()) * 0.025),
                     80);
    pad = qMin(pad, qMax(0, static_cast<int>((limit - image.width()) / 2)));
    pad = qMin(pad, qMax(0, static_cast<int>((limit - image.height()) / 2)));
    if (pad > 0) {
        QImage padded(image.width() + 2 * pad,
                      image.height() + 2 * pad,
                      QImage::Format_RGB32);
        padded.fill(Qt::white);
        QPainter painter(&padded);
        painter.drawImage(pad, pad, image);
        painter.end();
        image = padded;
    }
    // Format_ARGB32_Premultiplied is BGRA byte order on little-endian,
    // which is BitmapPixelFormat::Bgra8.
    return image.convertToFormat(QImage::Format_ARGB32_Premultiplied);
}

SoftwareBitmap toSoftwareBitmap(const QImage& image)
{
    const int width = image.width();
    const int height = image.height();
    const uint32_t byteCount =
      static_cast<uint32_t>(width) * static_cast<uint32_t>(height) * 4U;
    Buffer buffer(byteCount);
    buffer.Length(byteCount);
    uint8_t* dest = buffer.data();
    const int rowBytes = width * 4;
    for (int y = 0; y < height; ++y) {
        std::memcpy(dest + static_cast<size_t>(y) * rowBytes,
                    image.constScanLine(y),
                    static_cast<size_t>(rowBytes));
    }
    return SoftwareBitmap::CreateCopyFromBuffer(buffer,
                                                BitmapPixelFormat::Bgra8,
                                                width,
                                                height,
                                                BitmapAlphaMode::Premultiplied);
}

OcrRecognizer::Outcome recognizeOnWindows(const QImage& source)
{
    OcrRecognizer::Outcome outcome;
    init_apartment(apartment_type::multi_threaded);
    struct ApartmentGuard
    {
        ~ApartmentGuard() { uninit_apartment(); }
    } guard;

    const EngineChoice choice = createEngine();
    outcome.vietnameseSupported = choice.vietnameseSupported;
    const OcrEngine& engine = choice.engine;
    if (!engine) {
        outcome.noLanguagePack = true;
        outcome.error = QStringLiteral(
          "Máy chưa có gói ngôn ngữ OCR nào của Windows.");
        return outcome;
    }
    outcome.languageTag =
      fromHString(engine.RecognizerLanguage().LanguageTag());
    const QString displayName =
      fromHString(engine.RecognizerLanguage().DisplayName()).trimmed();
    outcome.languageUsed = displayName.isEmpty()
                             ? outcome.languageTag
                             : outcome.languageTag +
                                 QStringLiteral(" · ") + displayName;

    const QImage image = prepareImage(source, OcrEngine::MaxImageDimension());
    if (image.isNull() || image.width() < 1 || image.height() < 1) {
        outcome.error = QStringLiteral("Vùng chụp trống, không có gì để "
                                       "nhận diện.");
        return outcome;
    }
    const SoftwareBitmap bitmap = toSoftwareBitmap(image);
    // Blocking wait is fine here: this runs on our worker thread, the
    // UI stays responsive and shows "Đang nhận diện chữ…".
    const OcrResult result = engine.RecognizeAsync(bitmap).get();

    // Keep the engine's reading order. Join each line's words with a
    // single space (Vietnamese syllables arrive as separate words) and
    // lines with a newline; collapse runs of blank lines to at most one
    // so paragraph breaks survive without blank-line noise.
    QStringList lines;
    for (const OcrLine& line : result.Lines()) {
        QStringList words;
        for (const auto& word : line.Words()) {
            const QString text = fromHString(word.Text()).trimmed();
            if (!text.isEmpty()) {
                words.append(text);
            }
        }
        const QString text = words.isEmpty()
                               ? fromHString(line.Text()).trimmed()
                               : words.join(QLatin1Char(' '));
        if (text.isEmpty() && (lines.isEmpty() || lines.last().isEmpty())) {
            continue;
        }
        lines.append(text);
    }
    while (!lines.isEmpty() && lines.last().isEmpty()) {
        lines.removeLast();
    }
    outcome.ok = true;
    outcome.text = lines.join(QLatin1Char('\n'));
    return outcome;
}

#endif // Q_OS_WIN

} // namespace

namespace OcrRecognizer {

void recognizeAsync(const QImage& image, QObject* context, Callback callback)
{
    // Guard first, on this (calling/UI) thread: after this point the raw
    // context pointer is never dereferenced or re-wrapped, so the context
    // may be destroyed at any time while the worker runs.
    const QPointer<QObject> guard(context);
    if (image.isNull()) {
        Outcome outcome;
        outcome.error = QStringLiteral("Vùng chụp trống, không có gì để "
                                       "nhận diện.");
        deliver(guard, callback, outcome);
        return;
    }
#if defined(Q_OS_WIN)
    // Copy the image so the worker never shares pixels with the UI.
    std::thread([image = image.copy(), guard, callback]() {
        Outcome outcome;
        try {
            outcome = recognizeOnWindows(image);
        } catch (const winrt::hresult_error& error) {
            outcome.error =
              QStringLiteral("Windows OCR báo lỗi: %1")
                .arg(QString::fromStdWString(
                  std::wstring(error.message())));
        } catch (const std::exception& error) {
            outcome.error = QStringLiteral("Nhận diện chữ thất bại: %1")
                              .arg(QString::fromUtf8(error.what()));
        } catch (...) {
            outcome.error =
              QStringLiteral("Nhận diện chữ thất bại vì lỗi không rõ.");
        }
        deliver(guard, callback, outcome);
    }).detach();
#else
    Q_UNUSED(image)
    Outcome outcome;
    outcome.error = QStringLiteral(
      "Nhận diện chữ chỉ hỗ trợ trên Windows 10/11.");
    deliver(guard, callback, outcome);
#endif
}

} // namespace OcrRecognizer
