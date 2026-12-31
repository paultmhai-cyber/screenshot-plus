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
    // False when the last export's copy/pin/save-path step really
    // failed (not a user cancel), for CLI exit codes.
    bool lastExportOk() const { return m_lastExportOk; }
    // A partial export done outside exportCapture (GNOME Wayland
    // save/copy in CaptureWidget::closeEvent) brackets itself with
    // beginExport()/noteExportFailure() so the following
    // exportCapture() for the remaining tasks does not reset
    // lastExportOk and hide a hard failure from the CLI exit code.
    void beginExport();
    void noteExportFailure();

private:
    Flameshot();
    bool resolveAnyConfigErrors();

    // class members
    static Origin m_origin;
    bool m_haveExternalWidget;
    bool m_lastExportOk = true;
    bool m_exportInProgress = false;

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
    // Validate + (re)register the global hotkey, as Windows does in
    // evaluateGlobalHotkey(): a hand-edited bare "S" must never be
    // registered system-wide, and a config change applies at once.
    void applyMacGlobalHotkey();
    int m_dockIconVisibleCount = 0;
    QString m_warnedInvalidShortcutMac;
    QString m_warnedTakenShortcutMac;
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
    // Why a failure warning was raised, so a queued one can be
    // revalidated before it is shown: a warning whose condition has
    // already cleared (other app closed, shortcut fixed/registered)
    // must not pop up stale, and must not offer Ctrl+Alt+X when the
    // hotkey is no longer yielded.
    enum class HotkeyWarningKind
    {
        Generic,     // historical fact (e.g. saving the new key failed)
        Invalid,     // configured shortcut is not a valid global key
        ApplyFailure,// changing/registering the configured key failed
        Taken,       // another app holds the configured key
        YieldFailure,// could not unregister while yielding
    };
    void warnHotkeyConflict();
    void warnHotkeyTaken(const QString& shortcut);
    void warnHotkeyFailure(const QString& title,
                           const QString& text,
                           HotkeyWarningKind kind =
                             HotkeyWarningKind::Generic,
                           const QString& shortcut = QString());
    bool hotkeyWarningStillApplies(HotkeyWarningKind kind,
                                   const QString& shortcut) const;
    void clearPendingHotkeyWarnings();
    // Show a hotkey warning that arrived while another hotkey dialog
    // was open. Suppressing it outright lost it forever on the paths
    // that also stop polling (invalid shortcut, apply failure):
    // nothing ever re-triggered the warning.
    void flushPendingHotkeyWarning();

    QTimer* m_hotkeyPollTimer = nullptr;
    bool m_hotkeyYielded = false;
    // True only while yielding is required but unregistering keeps
    // failing. A queued YieldFailure warning is stale the moment
    // this clears (other app gone, key changed, yield succeeded),
    // even though the hotkey is registered again by then.
    bool m_hotkeyYieldFailed = false;
    bool m_warnedForThisOtherAppRun = false;
    bool m_hotkeyDialogOpen = false;
    // Warnings queued while a hotkey dialog was open. Conflict and
    // failure warnings queue separately: latest-wins across both
    // kinds silently dropped whichever came first, and nothing
    // re-triggered it (its warned flag was already set). Each queued
    // warning is revalidated when shown and cleared by
    // evaluateGlobalHotkey() once its condition is gone.
    bool m_pendingHotkeyConflict = false;
    bool m_pendingHotkeyFailure = false;
    HotkeyWarningKind m_pendingHotkeyFailureKind =
      HotkeyWarningKind::Generic;
    QString m_pendingHotkeyFailureShortcut;
    QString m_pendingHotkeyWarningTitle;
    QString m_pendingHotkeyWarningText;
    QString m_warnedTakenShortcut;
    QString m_warnedInvalidShortcut;
    QString m_warnedApplyFailureShortcut;
#else
public:
    bool hotkeyYielded() const { return false; }

private:
#endif
};
