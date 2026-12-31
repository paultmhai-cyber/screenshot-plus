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
};

using Callback = std::function<void(const Outcome&)>;

// Recognise text in @p image on a worker thread; @p callback runs on
// @p context's thread (queued). If @p context is destroyed first the
// callback is dropped. Never blocks the UI thread.
void recognizeAsync(const QImage& image, QObject* context, Callback callback);

} // namespace OcrRecognizer
