// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Screenshot+ contributors

#include "ocrrecognizer.h"

#include <QCoreApplication>
#include <QMetaObject>
#include <QPainter>
#include <QPointer>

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

void deliver(QObject* context,
             const OcrRecognizer::Callback& callback,
             const OcrRecognizer::Outcome& outcome)
{
    // Deliver through qApp so a capture widget closed mid-OCR cannot
    // be touched from the worker thread; the QPointer is only read
    // back on the UI thread.
    QPointer<QObject> guard(context);
    QMetaObject::invokeMethod(
      QCoreApplication::instance(),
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

// Vietnamese first, then the user's profile languages, then en-US,
// then whatever recogniser Windows has. Null when the machine has no
// OCR language pack at all.
OcrEngine createEngine()
{
    const Language vietnamese(L"vi");
    if (OcrEngine::IsLanguageSupported(vietnamese)) {
        if (OcrEngine engine = OcrEngine::TryCreateFromLanguage(vietnamese)) {
            return engine;
        }
    }
    if (OcrEngine engine = OcrEngine::TryCreateFromUserProfileLanguages()) {
        return engine;
    }
    const Language english(L"en-US");
    if (OcrEngine::IsLanguageSupported(english)) {
        if (OcrEngine engine = OcrEngine::TryCreateFromLanguage(english)) {
            return engine;
        }
    }
    for (const Language& language :
         OcrEngine::AvailableRecognizerLanguages()) {
        if (OcrEngine engine = OcrEngine::TryCreateFromLanguage(language)) {
            return engine;
        }
    }
    return nullptr;
}

// Opaque BGRA bytes for SoftwareBitmap: composite any alpha onto
// white (OCR expects a real background), scale into the engine's
// size limits, upscale tiny selections so small text stays legible.
QImage prepareImage(const QImage& source, uint32_t maxDimension)
{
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
    if (maxDimension > 0 && longest > static_cast<int>(maxDimension)) {
        const double factor =
          static_cast<double>(maxDimension) / static_cast<double>(longest);
        image = image.scaled(
          qMax(1, qRound(image.width() * factor)),
          qMax(1, qRound(image.height() * factor)),
          Qt::IgnoreAspectRatio,
          Qt::SmoothTransformation);
    } else if (image.height() < 200 && image.width() < 1200) {
        image = image.scaled(image.width() * 2,
                             image.height() * 2,
                             Qt::IgnoreAspectRatio,
                             Qt::SmoothTransformation);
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

    OcrEngine engine = createEngine();
    if (!engine) {
        outcome.noLanguagePack = true;
        outcome.error = QStringLiteral(
          "Máy chưa có gói ngôn ngữ OCR nào của Windows.");
        return outcome;
    }
    outcome.languageTag =
      fromHString(engine.RecognizerLanguage().LanguageTag());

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

    QStringList lines;
    for (const OcrLine& line : result.Lines()) {
        lines.append(fromHString(line.Text()));
    }
    while (!lines.isEmpty() && lines.last().trimmed().isEmpty()) {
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
    if (image.isNull()) {
        Outcome outcome;
        outcome.error = QStringLiteral("Vùng chụp trống, không có gì để "
                                       "nhận diện.");
        deliver(context, callback, outcome);
        return;
    }
#if defined(Q_OS_WIN)
    // Copy the image so the worker never shares pixels with the UI.
    std::thread([image = image.copy(), context, callback]() {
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
        deliver(context, callback, outcome);
    }).detach();
#else
    Q_UNUSED(image)
    Outcome outcome;
    outcome.error = QStringLiteral(
      "Nhận diện chữ chỉ hỗ trợ trên Windows 10/11.");
    deliver(context, callback, outcome);
#endif
}

} // namespace OcrRecognizer
