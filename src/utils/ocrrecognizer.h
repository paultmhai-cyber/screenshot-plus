// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Screenshot+ contributors

#pragma once

#include <QImage>
#include <QString>

#include <functional>

class QObject;

// Screenshot+ OCR: free, offline, no network, no extra DLLs. On
// Windows 10/11 it uses the built-in Windows.Media.Ocr engine; other
// platforms report "not supported". The image is processed in memory
// only -- never sent anywhere, never written to disk.
namespace OcrRecognizer {

struct Outcome
{
    bool ok = false;
    // Recognised text, one line per OCR line, in reading order.
    QString text;
    // Short Vietnamese error message when ok == false.
    QString error;
    // True when Windows has no OCR language pack we can use; the UI
    // then shows how to install one instead of a bare failure.
    bool noLanguagePack = false;
    // Language tag actually used (e.g. "vi", "en-US"), for display.
    QString languageTag;
    // Same language, display-ready: "<tag> · <display name>" when
    // Windows provides a name, else just the tag (e.g. "vi-VN · Tiếng
    // Việt", "en-US · English (United States)"). Empty when no engine
    // ran. The panel can test startsWith("vi") to know Vietnamese was
    // really used.
    QString languageUsed;
    // True when this machine has a Vietnamese OCR language pack
    // installed (vi-VN/vi supported), regardless of which engine ended
    // up running. When false and languageUsed is not Vietnamese, the UI
    // should warn that diacritics will be misread and explain how to
    // install the Vietnamese pack.
    bool vietnameseSupported = false;
};

using Callback = std::function<void(const Outcome&)>;

// Recognise text in @p image on a worker thread; @p callback runs on
// @p context's thread (queued). @p context must be alive at call time
// (the lifetime guard is taken then, on the calling thread); if it is
// destroyed afterwards the callback is dropped. Never blocks the UI
// thread.
void recognizeAsync(const QImage& image, QObject* context, Callback callback);

} // namespace OcrRecognizer
