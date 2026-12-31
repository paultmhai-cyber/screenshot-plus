#include "flameshotdaemon.h"
#include "core/flameshot.h"
#include "tools/pin/pinwidget.h"
#include "utils/abstractlogger.h"
#include "utils/confighandler.h"
#include "utils/desktopinfo.h"
#include "utils/globalvalues.h"
#include "utils/screenshotsaver.h"
#include "widgets/capture/capturewidget.h"
#include "widgets/trayicon.h"

#include <QApplication>
#include <QClipboard>
#include <QIODevice>
#include <QMetaType>
#include <QPixmap>
#include <QRect>

#if !(defined(Q_OS_MACOS) || defined(Q_OS_WIN))
#include <QDBusConnection>
#include <QDBusError>
#include <QDBusMessage>
#endif

#if !defined(DISABLE_UPDATE_CHECKER)
#include <QDesktopServices>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QTimer>
#include <QUrl>
#endif

#if defined(USE_KDSINGLEAPPLICATION)
#include <QBuffer>
#endif
#if defined(USE_KDSINGLEAPPLICATION) &&                                        \
  (defined(Q_OS_MACOS) || defined(Q_OS_WIN))
#include <kdsingleapplication.h>

#include <QElapsedTimer>
#include <QThread>
#include <QUuid>
#endif

#ifdef Q_OS_WIN
#endif

namespace {
/**
 * @brief Read a pin message written by FlameshotDaemon::createPin.
 *
 * A QPixmap loses its device pixel ratio when it goes through a QDataStream,
 * so it travels next to the pixmap and is restored here. Without it the pin is
 * laid out in device pixels and comes out too big on a scaled screen. Messages
 * from an older flameshot don't carry it, in which case the pixmap keeps the
 * ratio it was created with.
 */
void readPin(QDataStream& stream, QPixmap& pixmap, QRect& geometry)
{
    qreal devicePixelRatio = 0;
    stream >> pixmap >> geometry >> devicePixelRatio;
    if (stream.status() == QDataStream::Ok && devicePixelRatio > 0) {
        pixmap.setDevicePixelRatio(devicePixelRatio);
    }
}

// Pins hosted by a non-daemon (CLI) process because no daemon was
// reachable. The process must stay alive while any exist; closing
// the last one quits a CLI process that has nothing else to do.
QList<QWidget*>& localPins()
{
    static QList<QWidget*> pins;
    return pins;
}

bool& localClipboardHosted()
{
    static bool hosted = false;
    return hosted;
}

// On Linux the clipboard selection is owned by this process: exiting
// loses the copy. Host it until another app replaces the selection
// (or a daemon takes over a later copy), like xclip does. Windows /
// macOS clipboards outlive the process, and the KDE Wayland
// clipboard asks the compositor to persist the data, so neither
// needs hosting.
bool clipboardNeedsLocalHosting()
{
#if defined(Q_OS_MACOS) || defined(Q_OS_WIN)
    return false;
#else
#if defined(USE_WAYLAND_CLIPBOARD)
    if (DesktopInfo().waylandDetected()) {
        return false;
    }
#endif
    return true;
#endif
}

void watchLocalClipboard()
{
    static bool watching = false;
    if (watching) {
        return;
    }
    watching = true;
    QObject::connect(
      QApplication::clipboard(), &QClipboard::dataChanged, qApp, []() {
          if (!localClipboardHosted()) {
              return;
          }
          // Our own writes are signal-blocked, so this change is
          // another app replacing the selection: hosting is done.
          localClipboardHosted() = false;
          if (localPins().isEmpty() &&
              !FlameshotDaemon::startedInstance()) {
              qApp->exit(Flameshot::instance()->lastExportOk() ? E_OK
                                                                : E_GENERAL);
          }
      });
}

bool attachPinLocally(const QPixmap& capture, QRect geometry)
{
    if (capture.isNull()) {
        return false;
    }
    auto* pinWidget = new PinWidget(capture, geometry);
    localPins().append(pinWidget);
    QObject::connect(pinWidget, &QObject::destroyed, qApp, [pinWidget]() {
        localPins().removeOne(pinWidget);
        if (localPins().isEmpty() &&
            !FlameshotDaemon::isHostingClipboardLocally()) {
            qApp->exit(Flameshot::instance()->lastExportOk() ? E_OK
                                                              : E_GENERAL);
        }
    });
    pinWidget->show();
    pinWidget->activateWindow();
    return true;
}

bool copyImageLocally(const QPixmap& capture, bool allowAutoSave)
{
    if (capture.isNull()) {
        return false;
    }
    // Direct clipboard write in this process; saveToClipboard
    // honours the Copy+Save handshake and save-after-copy, and
    // reports encode failure for a non-zero CLI exit.
    QClipboard* clipboard = QApplication::clipboard();
    const bool host = clipboardNeedsLocalHosting();
    if (host) {
        watchLocalClipboard();
        clipboard->blockSignals(true);
    }
    bool autoSaveFailed = false;
    const bool copied =
      saveToClipboard(capture, allowAutoSave, &autoSaveFailed);
    if (host) {
        clipboard->blockSignals(false);
        // Hosting follows the clipboard write itself, even when
        // the save-after-copy file failed.
        localClipboardHosted() = copied;
    }
    return copied && !autoSaveFailed;
}

bool copyTextLocally(const QString& text, const QString& notification)
{
    if (!notification.isEmpty()) {
        AbstractLogger::info() << notification;
    }
    QClipboard* clipboard = QApplication::clipboard();
    const bool host = clipboardNeedsLocalHosting();
    if (host) {
        watchLocalClipboard();
        clipboard->blockSignals(true);
    }
    clipboard->setText(text);
    const bool copied = clipboard->text() == text;
    if (host) {
        clipboard->blockSignals(false);
        localClipboardHosted() = copied;
    }
    return copied;
}

#if defined(USE_KDSINGLEAPPLICATION)
// Handle one KDSingleApplication message from another Screenshot+
// process (the daemon and a CLI pin/clipboard host share this).
// Senders that need the real result append an ack key as the last
// stream field; the result is sent back on that key so the sending
// CLI process can exit non-zero when the copy/pin failed here,
// instead of reporting success for a merely delivered message.
bool dispatchKdsaMessage(const QByteArray& message)
{
    QByteArray copy = message;
    QBuffer buffer(&copy);
    buffer.open(QIODevice::ReadOnly);
    QDataStream stream(&buffer);
    QString methodCall;
    stream >> methodCall;
    bool ok = false;
    bool known = true;
    if (methodCall == QStringLiteral("attachPin")) {
        QPixmap capture;
        QRect geometry;
        readPin(stream, capture, geometry);
        ok = !capture.isNull() &&
             FlameshotDaemon::createPin(capture, geometry);
    } else if (methodCall ==
               QStringLiteral("attachScreenshotToClipboard")) {
        QPixmap capture;
        bool allowAutoSave = true;
        stream >> capture;
        if (!stream.atEnd()) {
            // Senders write allowAutoSave before the ack key.
            stream >> allowAutoSave;
        }
        ok = !capture.isNull() &&
             FlameshotDaemon::copyToClipboard(capture, allowAutoSave);
    } else if (methodCall == QStringLiteral("attachTextToClipboard")) {
        QString text;
        QString notification;
        stream >> text >> notification;
        ok = !text.isEmpty() &&
             FlameshotDaemon::copyToClipboard(text, notification);
    } else if (methodCall == QStringLiteral("activateDaemon")) {
        // Second GUI/daemon launch: surface the running daemon
        // instead of silently doing nothing. In a CLI host there
        // is nothing to activate, which is still not a failure.
        if (FlameshotDaemon::startedInstance()) {
            Flameshot::instance()->config();
        }
        ok = true;
    } else {
        known = false;
        qWarning() << "Screenshot+: unknown message from second"
                      " instance:"
                   << message;
    }
    if (known && !stream.atEnd()) {
        QString ackKey;
        stream >> ackKey;
#if defined(Q_OS_MACOS) || defined(Q_OS_WIN)
        if (!ackKey.isEmpty()) {
            KDSingleApplication ack(ackKey);
            if (!ack.isPrimaryInstance()) {
                ack.sendMessage(QByteArray(1, ok ? '\x01' : '\x00'));
            }
        }
#endif
    }
    if (known && !ok) {
        AbstractLogger::error()
          << QObject::tr("Could not handle %1 from another "
                         "Screenshot+ process.")
               .arg(methodCall);
    }
    return ok;
}
#endif
}

/**
 * @brief A way of accessing the flameshot daemon both from the daemon itself,
 * and from subcommands.
 *
 * The daemon is necessary in order to:
 * - Host the system tray,
 * - Listen for hotkey events that will trigger captures,
 * - Host pinned screenshot widgets,
 * - Host the clipboard on X11, where the clipboard gets lost once flameshot
 *   quits.
 *
 * If the `autoCloseIdleDaemon` option is true, the daemon will close as soon as
 * it is not needed to host pinned screenshots and the clipboard.
 *
 * Both the daemon and non-daemon flameshot processes use the same public API,
 * which is implemented as static methods. In the daemon process, this class is
 * also instantiated as a singleton, so it can listen to D-Bus calls via the
 * sigslot mechanism. The instantiation is done by calling `start` (this must be
 * done only in the daemon process). Any instance (as opposed to static) members
 * can only be used if the current process is a daemon.
 *
 * @note The daemon will be automatically launched where necessary, via D-Bus.
 * This applies only to Linux.
 */
FlameshotDaemon::FlameshotDaemon()
  : m_persist(false)
  , m_hostingClipboard(false)
  , m_clipboardSignalBlocked(false)
  , m_trayIcon(nullptr)
#if !defined(DISABLE_UPDATE_CHECKER)
  , m_appLatestVersion(QStringLiteral(APP_VERSION).replace("v", ""))
  , m_showManualCheckAppUpdateStatus(false)
  , m_networkCheckUpdates(nullptr)
#endif
{
    connect(
      QApplication::clipboard(), &QClipboard::dataChanged, this, [this]() {
          if (!m_hostingClipboard || m_clipboardSignalBlocked) {
              m_clipboardSignalBlocked = false;
              return;
          }
          m_hostingClipboard = false;
          quitIfIdle();
      });

    m_persist = !ConfigHandler().autoCloseIdleDaemon();
    connect(ConfigHandler::getInstance(),
            &ConfigHandler::fileChanged,
            this,
            [this]() {
                ConfigHandler config;
                enableTrayIcon(!config.disabledTrayIcon());
                m_persist = !config.autoCloseIdleDaemon();
            });

#if !defined(DISABLE_UPDATE_CHECKER)
    if (ConfigHandler().checkForUpdates()) {
        getLatestAvailableVersion();
    }
#endif
}

void FlameshotDaemon::start()
{
    if (!m_instance) {
        m_instance = new FlameshotDaemon();
        // Tray icon needs FlameshotDaemon::instance() to be non-null
        m_instance->initTrayIcon();
        qApp->setQuitOnLastWindowClosed(false);
    }
}

// Try to hand a message to the running daemon and learn the real
// result: Ok/Failed when the other process handled it and acked,
// Unreachable when no daemon/CLI host accepted it (the caller then
// falls back to this process). A delivered-but-failed copy/pin must
// never read as success, and must not fall back locally either
// (that would duplicate a pin). On Windows/macOS without
// KDSingleApplication there is no daemon channel at all, so this
// always reports unreachable and the local fallback runs: that
// configuration must still compile and work, just without a
// shared daemon.
FlameshotDaemon::DaemonResult FlameshotDaemon::sendToDaemon(
  const QByteArray& kdsaData,
  const QString& dbusMethod,
  const QByteArray& dbusData)
{
#if defined(USE_KDSINGLEAPPLICATION) &&                                        \
  (defined(Q_OS_MACOS) || defined(Q_OS_WIN))
    Q_UNUSED(dbusMethod)
    Q_UNUSED(dbusData)
    // Two keys: the daemon key (also used by main() for the tray
    // daemon) and a CLI-host key. A CLI process hosting a pin must
    // not hold the daemon key primary, or a daemon started later
    // would see itself as secondary and quit. So: probe the daemon
    // key, release it if we are primary (no daemon), then fall back
    // to the host key, where a second CLI invocation can still send
    // its pin/copy to this process instead of vanishing.
    //
    // The ack key is unique to this call: the handler sends the
    // result back on it (see dispatchKdsaMessage), and we wait for
    // it below. Without the ack a daemon-side failure (null pixmap,
    // PNG encode, save-after-copy) left the CLI exiting 0.
    const QString ackKey =
      QStringLiteral("org.screenshotplus.ScreenshotPlus-ack-") +
      QUuid::createUuid().toString(QUuid::WithoutBraces);
    KDSingleApplication ackApp(ackKey);
    bool ackReceived = false;
    bool ackOk = false;
    QObject::connect(
      &ackApp,
      &KDSingleApplication::messageReceived,
      qApp,
      [&ackReceived, &ackOk](const QByteArray& message) {
          ackReceived = true;
          ackOk = !message.isEmpty() && message.at(0) != '\x00';
      });
    QByteArray messageWithAck = kdsaData;
    {
        QDataStream ackStream(&messageWithAck, QIODevice::Append);
        ackStream << ackKey;
    }
    const auto waitForAck = [&ackReceived, &ackOk]() {
        QElapsedTimer timer;
        timer.start();
        while (!ackReceived && timer.elapsed() < 15000) {
            QCoreApplication::processEvents(
              QEventLoop::ExcludeUserInputEvents, 50);
            if (!ackReceived) {
                QThread::msleep(5);
            }
        }
        if (!ackReceived) {
            // An older daemon never acks, a wedged one cannot: the
            // result is unknown, so report failure rather than
            // success, and do not redo it locally (duplicate pin).
            AbstractLogger::error()
              << QObject::tr("Screenshot+ daemon did not confirm "
                             "the copy/pin result.");
            return DaemonResult::Failed;
        }
        return ackOk ? DaemonResult::Ok : DaemonResult::Failed;
    };
    {
        KDSingleApplication daemonProbe(
          QStringLiteral("org.screenshotplus.ScreenshotPlus"));
        if (!daemonProbe.isPrimaryInstance()) {
            if (!daemonProbe.sendMessage(messageWithAck)) {
                qWarning() << "Screenshot+: could not reach the running"
                              " Screenshot+ daemon; handling locally";
                return DaemonResult::Unreachable;
            }
            return waitForAck();
        }
        // Primary = no daemon. daemonProbe is destroyed here,
        // releasing the daemon key so a daemon can start later even
        // while this process keeps hosting a pin.
    }
    static KDSingleApplication* hostKdsa = [] {
        auto* app = new KDSingleApplication(
          QStringLiteral("org.screenshotplus.ScreenshotPlus-cli-host"));
        if (app->isPrimaryInstance()) {
            QObject::connect(
              app,
              &KDSingleApplication::messageReceived,
              qApp,
              [](const QByteArray& message) {
                  dispatchKdsaMessage(message);
              });
        }
        return app;
    }();
    if (hostKdsa->isPrimaryInstance()) {
        // No daemon and no CLI host: handle locally.
        return DaemonResult::Unreachable;
    }
    if (!hostKdsa->sendMessage(messageWithAck)) {
        qWarning() << "Screenshot+: could not reach the running"
                      " Screenshot+ CLI host; handling locally";
        return DaemonResult::Unreachable;
    }
    return waitForAck();
#elif !(defined(Q_OS_MACOS) || defined(Q_OS_WIN))
    Q_UNUSED(kdsaData)
    QDBusMessage m = createMethodCall(dbusMethod);
    m << dbusData;
    return call(m);
#else
    Q_UNUSED(kdsaData)
    Q_UNUSED(dbusMethod)
    Q_UNUSED(dbusData)
    return DaemonResult::Unreachable;
#endif
}

bool FlameshotDaemon::createPin(const QPixmap& capture, QRect geometry)
{
    if (instance()) {
        return instance()->attachPin(capture, geometry);
    }
    QByteArray kdsaData;
    QDataStream kdsaStream(&kdsaData, QIODevice::WriteOnly);
    kdsaStream << QStringLiteral("attachPin") << capture << geometry
               << capture.devicePixelRatio();
    QByteArray dbusData;
    QDataStream dbusStream(&dbusData, QIODevice::WriteOnly);
    dbusStream << capture << geometry << capture.devicePixelRatio();
    const DaemonResult result =
      sendToDaemon(kdsaData, QStringLiteral("attachPin"), dbusData);
    if (result != DaemonResult::Unreachable) {
        return result == DaemonResult::Ok;
    }
    // No daemon: pin from this process and keep it alive.
    return attachPinLocally(capture, geometry);
}

bool FlameshotDaemon::copyToClipboard(const QPixmap& capture,
                                      bool allowAutoSave)
{
    if (instance()) {
        return instance()->attachScreenshotToClipboard(capture,
                                                       allowAutoSave);
    }
    QByteArray kdsaData;
    QDataStream kdsaStream(&kdsaData, QIODevice::WriteOnly);
    kdsaStream << QStringLiteral("attachScreenshotToClipboard") << capture
               << allowAutoSave;
    QByteArray dbusData;
    QDataStream dbusStream(&dbusData, QIODevice::WriteOnly);
    dbusStream << capture << allowAutoSave;
    const DaemonResult result = sendToDaemon(
      kdsaData, QStringLiteral("attachScreenshotToClipboard"), dbusData);
    if (result != DaemonResult::Unreachable) {
        return result == DaemonResult::Ok;
    }
    return copyImageLocally(capture, allowAutoSave);
}

bool FlameshotDaemon::copyToClipboard(const QString& text,
                                      const QString& notification)
{
    if (instance()) {
        return instance()->attachTextToClipboard(text, notification);
    }
    QByteArray kdsaData;
    QDataStream kdsaStream(&kdsaData, QIODevice::WriteOnly);
    kdsaStream << QStringLiteral("attachTextToClipboard") << text
               << notification;
    // The D-Bus text method takes (text, notification) directly,
    // not a byte array; handle it without sendToDaemon's payload.
#if !(defined(Q_OS_MACOS) || defined(Q_OS_WIN))
    QDBusMessage m =
      createMethodCall(QStringLiteral("attachTextToClipboard"));
    m << text << notification;
    const DaemonResult result = call(m);
    if (result != DaemonResult::Unreachable) {
        return result == DaemonResult::Ok;
    }
    return copyTextLocally(text, notification);
#else
    const DaemonResult result =
      sendToDaemon(kdsaData, QString(), QByteArray());
    if (result != DaemonResult::Unreachable) {
        return result == DaemonResult::Ok;
    }
    return copyTextLocally(text, notification);
#endif
}

/**
 * @brief Is this instance of flameshot hosting any windows as a daemon?
 */
bool FlameshotDaemon::isThisInstanceHostingWidgets()
{
    return (startedInstance() && !startedInstance()->m_widgets.isEmpty()) ||
           !localPins().isEmpty();
}

bool FlameshotDaemon::isHostingClipboardLocally()
{
    return localClipboardHosted();
}

FlameshotDaemon* FlameshotDaemon::startedInstance()
{
    return m_instance;
}

void FlameshotDaemon::sendTrayNotification(const QString& text,
                                           const QString& title,
                                           const int timeout)
{
    if (m_trayIcon) {
        m_trayIcon->showMessage(
          title, text, QIcon(GlobalValues::iconPath()), timeout);
    }
}

#if !defined(DISABLE_UPDATE_CHECKER)
void FlameshotDaemon::showUpdateNotificationIfAvailable(CaptureWidget* widget)
{
    if (!m_appLatestUrl.isEmpty() &&
        ConfigHandler().ignoreUpdateToVersion().compare(m_appLatestVersion) <
          0) {
        widget->showAppUpdateNotification(m_appLatestVersion, m_appLatestUrl);
    }
}

void FlameshotDaemon::getLatestAvailableVersion()
{
    // This features is required for MacOS and Windows user and for Linux users
    // who installed Flameshot not from the repository.
    QNetworkRequest requestCheckUpdates(QUrl(FLAMESHOT_APP_VERSION_URL));
    if (nullptr == m_networkCheckUpdates) {
        m_networkCheckUpdates = new QNetworkAccessManager(this);
        connect(m_networkCheckUpdates,
                &QNetworkAccessManager::finished,
                this,
                &FlameshotDaemon::handleReplyCheckUpdates);
    }
    m_networkCheckUpdates->get(requestCheckUpdates);

    // check for updates each 24 hours
    QTimer::singleShot(1000 * 60 * 60 * 24, [this]() {
        if (ConfigHandler().checkForUpdates()) {
            this->getLatestAvailableVersion();
        }
    });
}

void FlameshotDaemon::checkForUpdates()
{
    bool autoCheckEnabled = ConfigHandler().checkForUpdates();

    if (autoCheckEnabled) {
        if (!m_appLatestUrl.isEmpty()) {
            QDesktopServices::openUrl(QUrl(m_appLatestUrl));
        }
    } else {
        m_showManualCheckAppUpdateStatus = true;

        if (m_appLatestUrl.isEmpty()) {
            getLatestAvailableVersion();
        } else {
            QVersionNumber appLatestVersion =
              QVersionNumber::fromString(m_appLatestVersion);
            if (Flameshot::instance()->getVersion() < appLatestVersion) {
                QDesktopServices::openUrl(QUrl(m_appLatestUrl));
            } else {
                sendTrayNotification(tr("You have the latest version"),
                                     "Screenshot+");
            }
        }
    }
}
#endif

/**
 * @brief Return the daemon instance.
 *
 * If this instance of flameshot is the daemon, a singleton instance of
 * `FlameshotDaemon` is returned. As a side effect`start` will called if it
 * wasn't called earlier. If this instance of flameshot is not the daemon,
 * `nullptr` is returned.
 *
 * This strategy is used because the daemon needs to receive signals from D-Bus,
 * for which an instance of a `QObject` is required. The singleton serves as
 * that object.
 */
FlameshotDaemon* FlameshotDaemon::instance()
{
#if defined(Q_OS_MACOS)
    // The daemon process is its own mini-daemon. A CLI process must
    // NOT auto-start one here: doing so made createPin/copyToClipboard
    // host the pin/clipboard in the CLI process (with a tray icon and
    // persist=true, so closing the pin never quit it) instead of
    // forwarding to the running daemon, or hosting the pin locally
    // and exiting when it closes.
    if (Flameshot::origin() != Flameshot::CLI) {
        start();
    }
#endif
    return m_instance;
}

/**
 * @brief Quit the daemon if it has nothing to do and the 'persist' flag is not
 * set.
 */
void FlameshotDaemon::quitIfIdle()
{
    if (m_persist) {
        return;
    }
    if (!m_hostingClipboard && m_widgets.isEmpty()) {
        qApp->exit(Flameshot::instance()->lastExportOk() ? E_OK
                                                          : E_GENERAL);
    }
}

// SERVICE METHODS

bool FlameshotDaemon::attachPin(const QPixmap& pixmap, QRect geometry)
{
    if (pixmap.isNull()) {
        AbstractLogger::error()
          << QObject::tr("Could not pin the capture.");
        return false;
    }
    auto* pinWidget = new PinWidget(pixmap, geometry);
    m_widgets.append(pinWidget);
    connect(pinWidget, &QObject::destroyed, this, [=, this]() {
        m_widgets.removeOne(pinWidget);
        quitIfIdle();
    });

    pinWidget->show();
    pinWidget->activateWindow();
    return true;
}

bool FlameshotDaemon::attachScreenshotToClipboard(const QPixmap& pixmap,
                                                  bool allowAutoSave)
{
    QClipboard* clipboard = QApplication::clipboard();
    clipboard->blockSignals(true);
    // This variable is necessary because the signal doesn't get blocked on
    // windows for some reason
    m_clipboardSignalBlocked = true;
    bool autoSaveFailed = false;
    const bool copied =
      saveToClipboard(pixmap, allowAutoSave, &autoSaveFailed);
    clipboard->blockSignals(false);
    // Hosting follows the clipboard write; a failed save-after-copy
    // file is reported to the caller (CLI exit) without dropping
    // the hosted clipboard.
    m_hostingClipboard = copied;
    if (!copied) {
        AbstractLogger::error()
          << QObject::tr("Could not copy the capture to the clipboard.");
        quitIfIdle();
    }
    return copied && !autoSaveFailed;
}

// D-BUS / KDSingleApplication METHODS

bool FlameshotDaemon::attachPin(const QByteArray& data)
{
    QDataStream stream(data);
    QPixmap pixmap;
    QRect geometry;

    readPin(stream, pixmap, geometry);

    return attachPin(pixmap, geometry);
}

bool FlameshotDaemon::attachScreenshotToClipboard(
  const QByteArray& screenshot)
{
    QDataStream stream(screenshot);
    QPixmap p;
    bool allowAutoSave = true;
    stream >> p;
    if (!stream.atEnd()) {
        stream >> allowAutoSave;
    }

    return attachScreenshotToClipboard(p, allowAutoSave);
}

bool FlameshotDaemon::attachTextToClipboard(const QString& text,
                                            const QString& notification)
{
    // Must send notification before clipboard modification on linux
    if (!notification.isEmpty()) {
        AbstractLogger::info() << notification;
    }

    QClipboard* clipboard = QApplication::clipboard();

    clipboard->blockSignals(true);
    // This variable is necessary because the signal doesn't get blocked on
    // windows for some reason
    m_clipboardSignalBlocked = true;
    clipboard->setText(text);
    const bool copied = clipboard->text() == text;
    clipboard->blockSignals(false);
    m_hostingClipboard = copied;
    if (!copied) {
        AbstractLogger::error()
          << QObject::tr("Could not copy the text to the clipboard.");
        quitIfIdle();
    }
    return copied;
}

void FlameshotDaemon::initTrayIcon()
{
    if (!ConfigHandler().disabledTrayIcon()) {
        enableTrayIcon(true);
    }
    // Screenshot+: no fixed Print Screen hotkey on Windows.
}

void FlameshotDaemon::enableTrayIcon(bool enable)
{
    if (enable) {
        if (m_trayIcon == nullptr) {
            m_trayIcon = new TrayIcon();
        } else {
            m_trayIcon->show();
            return;
        }
    } else if (m_trayIcon) {
        m_trayIcon->hide();
    }
}

#if !defined(DISABLE_UPDATE_CHECKER)
void FlameshotDaemon::handleReplyCheckUpdates(QNetworkReply* reply)
{
    if (!ConfigHandler().checkForUpdates() &&
        !m_showManualCheckAppUpdateStatus) {
        return;
    }

    if (reply->error() == QNetworkReply::NoError) {
        QJsonDocument response = QJsonDocument::fromJson(reply->readAll());
        QJsonObject json = response.object();
        m_appLatestVersion = json["tag_name"].toString().replace("v", "");

        QVersionNumber appLatestVersion =
          QVersionNumber::fromString(m_appLatestVersion);
        if (Flameshot::instance()->getVersion() < appLatestVersion) {
            emit newVersionAvailable(appLatestVersion);
            m_appLatestUrl = json["html_url"].toString();
            if (m_showManualCheckAppUpdateStatus) {
                QDesktopServices::openUrl(QUrl(m_appLatestUrl));
            }
        } else if (m_showManualCheckAppUpdateStatus) {
            sendTrayNotification(tr("You have the latest version"),
                                 "Screenshot+");
        }
    } else {
        qWarning() << "Failed to get information about the latest version. "
                   << reply->errorString();
        if (m_showManualCheckAppUpdateStatus) {
            if (FlameshotDaemon::instance()) {
                FlameshotDaemon::instance()->sendTrayNotification(
                  tr("Failed to get information about the latest version."),
                  "Screenshot+");
            }
        }
    }
    m_showManualCheckAppUpdateStatus = false;
}
#endif

#if !(defined(Q_OS_MACOS) || defined(Q_OS_WIN))
QDBusMessage FlameshotDaemon::createMethodCall(const QString& method)
{
    QDBusMessage m = QDBusMessage::createMethodCall(
      QStringLiteral("org.screenshotplus.ScreenshotPlus"),
      QStringLiteral("/"),
      QStringLiteral("org.screenshotplus.ScreenshotPlus"),
      method);
    return m;
}

FlameshotDaemon::DaemonResult FlameshotDaemon::call(const QDBusMessage& m)
{
    QDBusConnection sessionBus = QDBusConnection::sessionBus();
    if (!sessionBus.isConnected()) {
        // No session bus: the caller handles it locally (pin hosted
        // by the CLI process, clipboard hosted until replaced).
        AbstractLogger::error() << tr("Unable to connect via DBus");
        return DaemonResult::Unreachable;
    }
    const QDBusMessage reply = sessionBus.call(m);
    if (reply.type() == QDBusMessage::ErrorMessage) {
        const QString errorName = reply.errorName();
        if (errorName ==
              QStringLiteral("org.freedesktop.DBus.Error.ServiceUnknown") ||
            errorName ==
              QStringLiteral("org.freedesktop.DBus.Error.NameHasNoOwner")) {
            // No daemon owns the name (and auto-activation did not
            // produce one), so the message was not delivered: fall
            // back to this process. NoReply/Disconnected are NOT
            // here: the daemon may already have received and acted
            // on the message (pin/copy) before the ack was lost, so
            // the result is unknown -- Failed below, never a local
            // fallback that would duplicate it.
            return DaemonResult::Unreachable;
        }
        AbstractLogger::error()
          << tr("Screenshot+ daemon call failed: %1")
               .arg(reply.errorMessage());
        return DaemonResult::Failed;
    }
    const QList<QVariant> arguments = reply.arguments();
    if (arguments.isEmpty() ||
        arguments.constFirst().metaType() != QMetaType::fromType<bool>()) {
        // An older daemon replies without the result: unknown is
        // not success, and redoing it locally could duplicate a pin.
        AbstractLogger::error()
          << tr("Screenshot+ daemon did not confirm the copy/pin "
                "result.");
        return DaemonResult::Failed;
    }
    return arguments.constFirst().toBool() ? DaemonResult::Ok
                                            : DaemonResult::Failed;
}
#endif

#if defined(USE_KDSINGLEAPPLICATION)
void FlameshotDaemon::messageReceivedFromSecondaryInstance(
  const QByteArray& message)
{
    // Shared with the CLI-host path, including the result ack.
    dispatchKdsaMessage(message);
}
#endif

// STATIC ATTRIBUTES
FlameshotDaemon* FlameshotDaemon::m_instance = nullptr;
