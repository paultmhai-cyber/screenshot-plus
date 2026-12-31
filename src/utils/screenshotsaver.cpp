// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2017-2019 Alejandro Sirgo Rica & Contributors

#include "screenshotsaver.h"
#include "core/flameshotdaemon.h"
#include "utils/abstractlogger.h"
#include "utils/confighandler.h"
#include "utils/copysavehandshake.h"
#include "utils/desktopinfo.h"
#include "utils/filenamehandler.h"
#include "utils/globalvalues.h"

#include <QByteArray>
#include <QDebug>
#include <QImageWriter>
#include <QPixmap>
#include <QProcess>
#include <QTemporaryFile>

#if USE_WAYLAND_CLIPBOARD
#include <KSystemClipboard>
#endif

#include <QApplication>
#include <QBuffer>
#include <QClipboard>
#include <QElapsedTimer>
#include <QFileDialog>
#include <QGuiApplication>
#include <QMessageBox>
#include <QMimeData>
#include <QPointer>
#include <QStandardPaths>
#include <QTimer>
#include <qimagewriter.h>
#include <qmimedatabase.h>
#if defined(Q_OS_MACOS)
#include "widgets/capture/capturewidget.h"
#include <QUtiMimeConverter>

namespace {
// Qt has no native pasteboard mapping for image/png, so it publishes it
// under com.trolltech.anymime.*, which only Qt apps can read. This
// converter exposes the encoded bytes as public.png. Screenshot+ is
// PNG-only, so no JPEG mapping is offered.
class EncodedImageUtiConverter : public QUtiMimeConverter
{
public:
    QString utiForMime(const QString& mime) const override
    {
        if (mime == QLatin1String("image/png")) {
            return QStringLiteral("public.png");
        }
        return {};
    }

    QString mimeForUti(const QString& uti) const override
    {
        if (uti == QLatin1String("public.png")) {
            return QStringLiteral("image/png");
        }
        return {};
    }

    QList<QByteArray> convertFromMime(const QString& mime,
                                      const QVariant& data,
                                      const QString& uti) const override
    {
        if (!canConvert(mime, uti)) {
            return {};
        }
        return { data.toByteArray() };
    }

    QVariant convertToMime(const QString& mime,
                           const QList<QByteArray>& data,
                           const QString& uti) const override
    {
        if (!canConvert(mime, uti) || data.isEmpty()) {
            return {};
        }
        return data.first();
    }
};

// Converters must be created after QGuiApplication; the instance registers
// itself globally and lives for the rest of the process.
void ensureEncodedImageUtiConverter()
{
    static EncodedImageUtiConverter converter;
}
} // namespace
#endif

namespace {

// Outcome of the most recent save, remembered for the copy step of a
// Copy+Save export (see expectCopyAfterSave in the header). Bound to the
// capture by cache key + size so an unrelated copy is never affected, and
// short-lived: the copy step of the same export follows immediately.
enum class SaveOutcome
{
    None,
    Saved,
    Cancelled,
    Failed
};

struct PendingSave
{
    bool copyExpected = false;
    SaveOutcome outcome = SaveOutcome::None;
    qint64 cacheKey = 0;
    QSize size;
    QElapsedTimer age;
};

PendingSave& pendingSave()
{
    static PendingSave pending;
    return pending;
}

bool pendingMatches(const QPixmap& capture)
{
    const PendingSave& pending = pendingSave();
    return pending.outcome != SaveOutcome::None &&
           pending.cacheKey == capture.cacheKey() &&
           pending.size == capture.size() && pending.age.elapsed() < 5000;
}

void recordSaveOutcome(const QPixmap& capture, SaveOutcome outcome)
{
    PendingSave& pending = pendingSave();
    // A cancelled/failed save only gates the copy when Copy+Save armed
    // the handshake; a plain Save the user cancelled must not block a
    // later copy. A successful save is always recorded so the copy step
    // of the same export does not write the file a second time through
    // the "save after copy" setting.
    // No expiry here: the user may sit in the save dialog for
    // minutes, and cancelling it must still cancel the copy.
    const bool copyExpected = pending.copyExpected;
    pending.copyExpected = false;
    if (outcome != SaveOutcome::Saved && !copyExpected) {
        return;
    }
    pending.outcome = outcome;
    pending.cacheKey = capture.cacheKey();
    pending.size = capture.size();
    pending.age.restart();
}

void clearPendingSave()
{
    pendingSave() = PendingSave{};
}

// An arm whose save never arrived (export aborted between arming and
// saving) must not gate a later plain Save/Copy. Checked when a save
// or copy starts, i.e. before the save dialog opens, so a long stay
// in that dialog never expires a legitimate arm.
void expireStaleArm()
{
    PendingSave& pending = pendingSave();
    if (pending.outcome == SaveOutcome::None &&
        CopySaveHandshake::armExpired(pending.copyExpected,
                                      pending.age.elapsed())) {
        pending.copyExpected = false;
    }
}

// Force a ".png" suffix, replacing any other extension the user typed.
QString forcePngPath(const QString& path)
{
    if (path.endsWith(QStringLiteral(".png"), Qt::CaseInsensitive)) {
        return path;
    }
    const QFileInfo info(path);
    const QString base = info.completeBaseName();
    if (base.isEmpty()) {
        return path + QStringLiteral(".png");
    }
    return info.dir().filePath(base + QStringLiteral(".png"));
}

} // namespace

void expectCopyAfterSave()
{
    PendingSave& pending = pendingSave();
    pending.copyExpected = true;
    pending.outcome = SaveOutcome::None;
    pending.age.restart();
}

bool saveToFilesystem(const QPixmap& capture,
                      const QString& path,
                      const QString& messagePrefix,
                      bool* hardFailure)
{
    if (hardFailure) {
        *hardFailure = false;
    }
    expireStaleArm();
    // Screenshot+: PNG only, never JPEG/other formats. properScreenshotPath
    // rewrites any suffix (e.g. a fixed path ending in .jpg) to .png and
    // auto-numerates instead of overwriting an existing file.
    const QString completePath = forcePngPath(
      FileNameHandler().properScreenshotPath(path, QStringLiteral("png")));
    QFile file{ completePath };
    bool okay = false;

    if (file.open(QIODevice::WriteOnly)) {
        okay = capture.save(&file, "PNG");
        // A failed flush/close (full disk, NFS) means the PNG on disk
        // is truncated even though save() reported success.
        if (okay && !file.flush()) {
            okay = false;
        }
        file.close();
        if (okay && file.error() != QFile::NoError) {
            okay = false;
        }

        QString saveMessage = messagePrefix;
        QString notificationPath = completePath;
        if (!saveMessage.isEmpty()) {
            saveMessage += " ";
        }

        if (okay) {
            saveMessage += QObject::tr("Capture saved as ") + completePath;
            AbstractLogger::info().attachNotificationPath(notificationPath)
              << saveMessage;
        } else {
            saveMessage +=
              QObject::tr("Error trying to save as ") + completePath;
            if (file.error() != QFile::NoError) {
                saveMessage += ": " + file.errorString();
            }
            notificationPath = "";
            AbstractLogger::error().attachNotificationPath(notificationPath)
              << saveMessage;
        }
    } else {
        AbstractLogger::error()
          << QObject::tr("Error trying to save as ") + completePath + ": " +
               file.errorString();
    }
    if (!okay && hardFailure) {
        *hardFailure = true;
    }
    recordSaveOutcome(capture,
                      okay ? SaveOutcome::Saved : SaveOutcome::Failed);
    return okay;
}

QString ShowSaveFileDialog(const QString& title, const QString& directory)
{
    QFileDialog dialog(nullptr, title, directory);
    dialog.setAcceptMode(QFileDialog::AcceptSave);

    // Screenshot+: PNG only.
    dialog.setMimeTypeFilters({ QStringLiteral("image/png") });
    dialog.selectMimeTypeFilter(QStringLiteral("image/png"));
    dialog.setDefaultSuffix(QStringLiteral("png"));
    if (dialog.exec() != QDialog::Accepted) {
        return {};
    }
    const QString selected = dialog.selectedFiles().constFirst();
    // The user may still type another extension (e.g. "shot.jpg") into a
    // native dialog; Screenshot+ writes PNG, so the name must say so.
    const QString pngPath = forcePngPath(selected);
    if (pngPath != selected && QFileInfo::exists(pngPath)) {
        // The dialog's overwrite prompt covered the typed name, not the
        // forced .png name; ask before replacing that file.
        const auto answer = QMessageBox::question(
          nullptr,
          title,
          QObject::tr("%1 already exists. Overwrite it?").arg(pngPath));
        if (answer != QMessageBox::Yes) {
            return {};
        }
    }
    return pngPath;
}

bool saveToClipboardMime(const QPixmap& capture, const QString& imageType)
{
    // Screenshot+: the clipboard always carries PNG, whatever was asked
    // for, so pasting yields a picture and never a JPEG.
    Q_UNUSED(imageType)
    const QString pngType = QStringLiteral("png");
    QByteArray array;
    QBuffer buffer{ &array };
    QImageWriter imageWriter{ &buffer, "PNG" };
    // Check the encode itself: ignoring write()'s result left an
    // empty/garbled buffer whose load failure was only logged, while
    // the user was told the capture was on the clipboard.
    const bool encoded =
      !capture.isNull() && imageWriter.write(capture.toImage()) &&
      !array.isEmpty();

    QPixmap formattedPixmap;
    bool isLoaded =
      encoded &&
      formattedPixmap.loadFromData(
        reinterpret_cast<uchar*>(array.data()), array.size(), "PNG");
    if (isLoaded) {

        auto* mimeData = new QMimeData();

#if defined(Q_OS_MACOS)
        // Publish the encoded bytes first (as public.png) so
        // apps pick them over TIFF, then setImageData for a public.tiff
        // fallback that macOS can always access.
        ensureEncodedImageUtiConverter();
        mimeData->setData("image/" + pngType, array);
        mimeData->setImageData(formattedPixmap.toImage());
        QApplication::clipboard()->setMimeData(mimeData);
#elif defined(USE_WAYLAND_CLIPBOARD)
        if (QGuiApplication::platformName() == "wayland") {
            mimeData->setImageData(formattedPixmap.toImage());
            mimeData->setData(QStringLiteral("x-kde-force-image-copy"),
                              QByteArray());
            KSystemClipboard::instance()->setMimeData(mimeData,
                                                      QClipboard::Clipboard);
        } else {
            mimeData->setData("image/" + pngType, array);
            QApplication::clipboard()->setMimeData(mimeData);
        }
#else
        mimeData->setData("image/" + pngType, array);
        mimeData->setImageData(formattedPixmap.toImage());
        QApplication::clipboard()->setMimeData(mimeData);
#endif

        return true;
    }
    AbstractLogger::error()
      << QObject::tr("Error while saving to clipboard");
    return false;
}

// If data is saved to the clipboard before the notification is sent via
// dbus, the application freezes.
bool takeCopySaveOutcome(const QPixmap& capture, bool& allowAutoSave)
{
    expireStaleArm();
    if (!pendingMatches(capture)) {
        return true;
    }
    const SaveOutcome outcome = pendingSave().outcome;
    clearPendingSave();
    if (outcome == SaveOutcome::Cancelled) {
        return false;
    }
    // Saved (or the save failed and was already reported): copy
    // the image, but never write the file a second time.
    allowAutoSave = false;
    return true;
}

bool saveToClipboard(const QPixmap& capture,
                     bool allowAutoSave,
                     bool* autoSaveFailed)
{
    if (autoSaveFailed) {
        *autoSaveFailed = false;
    }
    // Copy+Save handshake: the save step of this same export already ran.
    if (!takeCopySaveOutcome(capture, allowAutoSave)) {
        // The user cancelled the save dialog: cancel the whole
        // Copy+Save. Nothing is copied and nothing is saved silently
        // through the "save after copy" setting either.
        AbstractLogger() << QObject::tr("Copy+Save cancelled.");
        return true;
    }

    bool autoSaved = false;
    if (allowAutoSave && ConfigHandler().saveAfterCopy() &&
        !ConfigHandler().savePath().isEmpty()) {
        autoSaved = saveToFilesystem(
          capture,
          ConfigHandler().savePath(),
          QObject::tr("Capture saved to clipboard."));
        if (!autoSaved && autoSaveFailed) {
            // The copy below may still succeed; report the failed
            // file write on its own channel instead of letting the
            // export look fully successful (CLI exit 0).
            *autoSaveFailed = true;
        }
        // That auto-save is this copy's own file; do not let its recorded
        // outcome suppress the auto-save of a later copy of the same image.
        clearPendingSave();
    }
    // Screenshot+: clipboard image is always PNG (paste as picture).
    bool copied = false;
#if defined(Q_OS_MACOS)
    copied = saveToClipboardMime(capture, "png");
#else
#if defined(Q_OS_UNIX)
    if (DesktopInfo().waylandDetected()) {
        copied = saveToClipboardMime(capture, "png");
    } else {
        QApplication::clipboard()->setPixmap(capture);
        copied = !capture.isNull();
    }
#else
    // Windows: publish PNG bytes plus the bitmap so chat apps paste
    // the capture as an inline image, not as a file.
    copied = saveToClipboardMime(capture, "png");
#endif
#endif
    if (!copied) {
        // A log line is not enough: the clipboard still holds whatever
        // was there before, so say so where the user will see it
        // (same visible-dialog treatment as a save error).
        QMessageBox copyErrBox(
          QMessageBox::Warning,
          QObject::tr("Copy Error"),
          autoSaved
            ? QObject::tr("Could not copy the capture to the clipboard "
                          "(PNG encoding failed). The PNG file was "
                          "saved, but pasting will not give this image.")
            : QObject::tr("Could not copy the capture to the clipboard "
                          "(PNG encoding failed). Nothing was copied; "
                          "pasting will not give this image."));
        copyErrBox.setWindowIcon(QIcon(GlobalValues::iconPath()));
        copyErrBox.exec();
        return false;
    }
    if (!autoSaved && !(autoSaveFailed && *autoSaveFailed)) {
        AbstractLogger() << QObject::tr("Capture saved to clipboard.");
    }
    return true;
}

class ClipboardWatcherMimeData : public QMimeData
{
public:
    ClipboardWatcherMimeData(const QImage& img, QWidget* owner)
      : m_image(img)
      , m_owner(owner)
    {}

protected:
    QStringList formats() const override
    {
        return { QStringLiteral("image/png"),
                 QStringLiteral("application/x-qt-image") };
    }

    QVariant retrieveData(const QString& mimeType,
                          QMetaType type) const override
    {
        if (mimeType == QLatin1String("application/x-qt-image")) {
            notifyOwner();
            return QVariant::fromValue(m_image);
        }
        if (mimeType == QLatin1String("image/png")) {
            QByteArray ba;
            QBuffer buffer(&ba);
            buffer.open(QIODevice::WriteOnly);
            if (m_image.isNull() || !m_image.save(&buffer, "PNG") ||
                ba.isEmpty()) {
                // Do not hand back empty PNG bytes or close the owner:
                // the compositor can still fetch the Qt image format.
                // (retrieveData is const, but logging is not: the
                // failure is recorded, not swallowed.)
                AbstractLogger::error()
                  << QObject::tr("Error while saving to clipboard");
                return {};
            }
            notifyOwner();
            return ba;
        }
        auto result = QMimeData::retrieveData(mimeType, type);
        if (result.isValid())
            notifyOwner();
        return result;
    }

private:
    void notifyOwner() const
    {
        if (m_notified || m_owner.isNull())
            return;
        m_notified = true;
        AbstractLogger::info() << QObject::tr("Capture saved to clipboard.");
        QPointer<QWidget> guard = m_owner;
        QTimer::singleShot(0, [guard]() {
            if (guard)
                guard->close();
        });
    }

    QImage m_image;
    mutable bool m_notified{ false };
    QPointer<QWidget> m_owner;
};

bool saveToClipboardGnomeWorkaround(const QPixmap& pixmap, QWidget* keepAlive)
{
    if (pixmap.isNull() || !keepAlive) {
        AbstractLogger::error()
          << QObject::tr("Error while saving to clipboard");
        return false;
    }
    auto* mimeData = new ClipboardWatcherMimeData(pixmap.toImage(), keepAlive);
    QClipboard* clipboard = QGuiApplication::clipboard();
    clipboard->setMimeData(mimeData);
    if (clipboard->mimeData() != mimeData) {
        AbstractLogger::error()
          << QObject::tr("Error while saving to clipboard");
        return false;
    }
    keepAlive->hide();
    // Stay alive until the compositor fetches the data (the watcher
    // mime data closes keepAlive) or another app replaces the
    // selection. A fixed timeout closed the owner before slow
    // compositors fetched, silently losing the copy while reporting
    // success.
    QPointer<QWidget> guard = keepAlive;
    QObject::connect(
      clipboard, &QClipboard::dataChanged, keepAlive, [guard, mimeData]() {
          if (guard &&
              QGuiApplication::clipboard()->mimeData() != mimeData) {
              guard->close();
          }
      });
    return true;
}

bool saveToFilesystemGUI(const QPixmap& capture, bool* hardFailure)
{
    if (hardFailure) {
        *hardFailure = false;
    }
    expireStaleArm();
    ConfigHandler config;
    QString defaultSavePath = config.savePath();
    if (defaultSavePath.isEmpty() || !QDir(defaultSavePath).exists() ||
        !QFileInfo(defaultSavePath).isWritable()) {
        defaultSavePath =
          QStandardPaths::writableLocation(QStandardPaths::PicturesLocation);
    }
    // Screenshot+: PNG only, whatever extension an old config still holds.
    QString savePath = FileNameHandler().properScreenshotPath(
      defaultSavePath, QStringLiteral("png"));
#if defined(Q_OS_MACOS)
    for (QWidget* widget : qApp->topLevelWidgets()) {
        QString className(widget->metaObject()->className());
        if (0 ==
            className.compare(CaptureWidget::staticMetaObject.className())) {
            widget->showNormal();
            widget->hide();
            break;
        }
    }
#endif
    if (!config.savePathFixed()) {
        savePath = ShowSaveFileDialog(QObject::tr("Save screenshot"), savePath);
    }
    if (savePath.isEmpty()) {
        // Dialog cancelled. Recorded only for an armed Copy+Save, whose
        // copy step then does nothing instead of saving silently.
        recordSaveOutcome(capture, SaveOutcome::Cancelled);
        return false;
    }
    savePath = forcePngPath(savePath);

    QFile file{ savePath };
    bool okay = false;
    if (file.open(QIODevice::WriteOnly)) {
        okay = capture.save(&file, "PNG");
        if (okay && !file.flush()) {
            okay = false;
        }
        file.close();
        if (okay && file.error() != QFile::NoError) {
            okay = false;
        }
    }
    if (okay) {
        // Don't use QDir::separator() here, as Qt internally always uses '/'
        const QString pathNoFile = savePath.left(savePath.lastIndexOf('/'));
        config.setSavePath(pathNoFile);

        const QString msg = QObject::tr("Capture saved as ") + savePath;
        AbstractLogger().attachNotificationPath(savePath) << msg;

        // In Copy+Save the clipboard must end up holding the image, not
        // the file path, so the path copy is skipped there.
        if (config.copyPathAfterSave() && !pendingSave().copyExpected) {
            QString clipboardPath = savePath;
#ifdef Q_OS_WIN
            clipboardPath.replace('/', '\\');
#endif
            if (!FlameshotDaemon::copyToClipboard(
                  clipboardPath,
                  QObject::tr("Path copied to clipboard as ") +
                    clipboardPath)) {
                AbstractLogger::error()
                  << QObject::tr(
                       "Saved as %1 but could not copy the path to the "
                       "clipboard.")
                       .arg(savePath);
                if (hardFailure) {
                    *hardFailure = true;
                }
                recordSaveOutcome(capture, SaveOutcome::Saved);
                return false;
            }
        }
    } else {
        QString msg = QObject::tr("Error trying to save as ") + savePath;
        if (file.error() != QFile::NoError) {
            msg += ": " + file.errorString();
        }
        QMessageBox saveErrBox(
          QMessageBox::Warning, QObject::tr("Save Error"), msg);
        saveErrBox.setWindowIcon(QIcon(GlobalValues::iconPath()));
        saveErrBox.exec();
    }
    if (!okay && hardFailure) {
        *hardFailure = true;
    }
    recordSaveOutcome(capture,
                      okay ? SaveOutcome::Saved : SaveOutcome::Failed);
    return okay;
}
