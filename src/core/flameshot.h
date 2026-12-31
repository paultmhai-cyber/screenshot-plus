// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2017-2019 Alejandro Sirgo Rica & Contributors

#pragma once

#include "core/capturerequest.h"
#include "widgets/capture/capturewidget.h"
#include "widgets/capture/multimonitorcapturesession.h"

#include <QObject>
#include <QPointer>
#include <QVersionNumber>
#include <QWindow>

class ConfigWindow;
class InfoWindow;
class CaptureLauncher;
class QWidget;
#if (defined(Q_OS_MACOS) || defined(Q_OS_WIN))
class QHotkey;
class QTimer;
#endif

enum ErrCode : uint8_t
{
    E_OK = 0,
    E_GENERAL,
    E_ABORTED,
    E_DBUSCONN,
    E_SIG_BASE = 128,
    E_SIGINT = E_SIG_BASE + 2,
    E_SIGTERM = E_SIG_BASE + 15,
};

class Flameshot : public QObject
{
    Q_OBJECT

public:
    enum Origin
    {
        CLI,
        DAEMON
    };

    static Flameshot* instance();

public slots:
    CaptureWidget* gui(
      const CaptureRequest& req = CaptureRequest::GRAPHICAL_MODE);
    void screen(CaptureRequest req, int const screenNumber = -1);
    void full(const CaptureRequest& req);
    void launcher();
    void config();

    void info();


    void openSavePath();

    QVersionNumber getVersion();

public:
    static void setOrigin(Origin origin);
    static Origin origin();
    void setExternalWidget(bool b);
    bool haveExternalWidget();

signals:
    void captureTaken(QPixmap p);
    void captureFailed();
    // Screenshot+: true while the global hotkey is yielded to the other app.
    void hotkeyYieldedChanged(bool yielded);

public slots:
    void requestCapture(const CaptureRequest& request);
    void exportCapture(const QPixmap& p,
                       QRect& selection,
                       const CaptureRequest& req);

private:
    Flameshot();
    bool resolveAnyConfigErrors();

    // class members
    static Origin m_origin;
    bool m_haveExternalWidget;

    QPointer<CaptureWidget> m_captureWindow;
    QPointer<MultiMonitorCaptureSession> m_captureSession;
    QPointer<InfoWindow> m_infoWindow;
    QPointer<CaptureLauncher> m_launcherWindow;
    QPointer<ConfigWindow> m_configWindow;

#if defined(Q_OS_MACOS)
public:
    void showDockIcon(QWidget* window);

private:
    void onWindowVisibilityChanged(QWindow::Visibility newVisibility);
    int m_dockIconVisibleCount = 0;
#endif

#if (defined(Q_OS_MACOS) || defined(Q_OS_WIN))
    QHotkey* m_HotkeyScreenshotCapture;
#endif
#if defined(Q_OS_WIN)
public:
    bool hotkeyYielded() const { return m_hotkeyYielded; }
    // Screenshot+: (re)apply the configured global hotkey immediately.
    // Called on startup, on config-file change, and directly by the
    // Settings shortcuts page / the Ctrl+Alt+X suggestion button so a
    // change takes effect without waiting for the file watcher. Safe to
    // call repeatedly: an unchanged, registered, non-conflicting hotkey
    // is left untouched and triggers no other-app process scan.
    void evaluateGlobalHotkey();

private:
    void setHotkeyYielded(bool yielded);
    void warnHotkeyConflict();
    void warnHotkeyTaken(const QString& shortcut);
    void warnHotkeyFailure(const QString& title, const QString& text);

    QTimer* m_hotkeyPollTimer = nullptr;
    bool m_hotkeyYielded = false;
    bool m_warnedForThisOtherAppRun = false;
    bool m_hotkeyDialogOpen = false;
    QString m_warnedTakenShortcut;
    QString m_warnedInvalidShortcut;
    QString m_warnedApplyFailureShortcut;
#else
public:
    bool hotkeyYielded() const { return false; }

private:
#endif
};
