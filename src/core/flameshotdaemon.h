#pragma once

#include <QByteArray>
#include <QObject>

#if !(defined(Q_OS_MACOS) || defined(Q_OS_WIN))
#include <QtDBus/QDBusAbstractAdaptor>
#endif

class QPixmap;
class QRect;
class QDBusMessage;
class QDBusConnection;
class TrayIcon;
class CaptureWidget;

#if !defined(DISABLE_UPDATE_CHECKER)
class QNetworkAccessManager;
class QNetworkReply;
class QVersionNumber;
#endif

class FlameshotDaemon : public QObject
{
    Q_OBJECT
public:
    static void start();
    static FlameshotDaemon* instance();
    // Return false only when the capture/text/pin could not be
    // delivered anywhere (daemon unreachable AND local fallback
    // failed), so CLI callers can exit non-zero instead of
    // silently losing the copy/pin. With no daemon running these
    // fall back to this process: clipboard directly (Windows/macOS
    // clipboards outlive the process), pin hosted locally (the
    // process stays alive until the pin closes).
    static bool createPin(const QPixmap& capture, QRect geometry);
    static bool copyToClipboard(const QPixmap& capture,
                                bool allowAutoSave = true);
    static bool copyToClipboard(const QString& text,
                                const QString& notification = "");
    static bool isThisInstanceHostingWidgets();
    // True while this (non-daemon) process owns the clipboard
    // selection on Linux: it must stay alive until the selection is
    // replaced, or the copy is lost when it exits.
    static bool isHostingClipboardLocally();
    // The started daemon instance, without auto-starting one
    // (instance() auto-starts on macOS, so it cannot tell a CLI
    // process whether it is the daemon).
    static FlameshotDaemon* startedInstance();
    void sendTrayNotification(
      const QString& text,
      const QString& title = QStringLiteral("Screenshot+ Info"),
      const int timeout = 5000);

#if defined(USE_KDSINGLEAPPLICATION)
public slots:
    void messageReceivedFromSecondaryInstance(const QByteArray& message);
#endif

#if !defined(DISABLE_UPDATE_CHECKER)
public:
    void showUpdateNotificationIfAvailable(CaptureWidget* widget);

public slots:
    void checkForUpdates();
    void getLatestAvailableVersion();

private slots:
    void handleReplyCheckUpdates(QNetworkReply* reply);

signals:
    void newVersionAvailable(QVersionNumber version);
#endif

private:
    FlameshotDaemon();
    // Unreachable: no daemon/CLI host accepted the message, the
    // caller falls back to handling it in this process. Ok/Failed:
    // the other process handled it and reported this result back
    // (D-Bus reply / KDSingleApplication ack), so no local fallback
    // may run -- it would duplicate a pin or mask a failure.
    enum class DaemonResult
    {
        Unreachable,
        Ok,
        Failed
    };
    static DaemonResult sendToDaemon(const QByteArray& kdsaData,
                                     const QString& dbusMethod,
                                     const QByteArray& dbusData);
    void quitIfIdle();
    bool attachPin(const QPixmap& pixmap, QRect geometry);
    bool attachScreenshotToClipboard(const QPixmap& pixmap,
                                     bool allowAutoSave = true);

    bool attachPin(const QByteArray& data);
    bool attachScreenshotToClipboard(const QByteArray& screenshot);
    bool attachTextToClipboard(const QString& text,
                               const QString& notification);

    void initTrayIcon();
    void enableTrayIcon(bool enable);

#if !(defined(Q_OS_MACOS) || defined(Q_OS_WIN))
    static QDBusMessage createMethodCall(const QString& method);
    static DaemonResult call(const QDBusMessage& m);
#endif

    bool m_persist;
    bool m_hostingClipboard;
    bool m_clipboardSignalBlocked;
    QList<QWidget*> m_widgets;
    TrayIcon* m_trayIcon;

#if !defined(DISABLE_UPDATE_CHECKER)
    QString m_appLatestUrl;
    QString m_appLatestVersion;
    bool m_showManualCheckAppUpdateStatus;
    QNetworkAccessManager* m_networkCheckUpdates;
#endif

    static FlameshotDaemon* m_instance;

#if !(defined(Q_OS_MACOS) || defined(Q_OS_WIN))
    friend class FlameshotDBusAdapter;
#endif
};
