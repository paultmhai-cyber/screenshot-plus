// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2017-2019 Alejandro Sirgo Rica & Contributors

#include "flameshot.h"
#include "core/flameshotdaemon.h"
#include "core/hotkeyconflictguard.h"
#if defined(Q_OS_MACOS) || defined(Q_OS_WIN)
#include "qhotkey.h"
#endif

#if defined(Q_OS_MACOS)
#include <QWindow>
#include <objc/message.h>

namespace {

constexpr long NSApplicationActivationPolicyRegular = 0;
constexpr long NSApplicationActivationPolicyAccessory = 1;

void setActivationPolicy(long policy)
{
    auto sharedApp = reinterpret_cast<id (*)(id, SEL)>(objc_msgSend);
    auto setPolicy = reinterpret_cast<void (*)(id, SEL, long)>(objc_msgSend);
    id nsApp = sharedApp(reinterpret_cast<id>(objc_getClass("NSApplication")),
                         sel_registerName("sharedApplication"));
    setPolicy(nsApp, sel_registerName("setActivationPolicy:"), policy);
}

void setActivationPolicyRegular()
{
    setActivationPolicy(NSApplicationActivationPolicyRegular);
}

void setActivationPolicyAccessory()
{
    setActivationPolicy(NSApplicationActivationPolicyAccessory);
}

constexpr const char* visibleInDockProperty = "_visibleInDock";

// NSMainMenuWindowLevel (24) + 2: above the menu bar, its status items and
// the Dock, but below pop-up menus so Qt menus remain visible.
constexpr long captureWindowLevel = 26;

// Qt::WindowStaysOnTopHint maps to NSFloatingWindowLevel, which is below the
// menu bar and the Dock, so they would cover parts of the capture overlay.
void raiseAboveMenuBar(QWidget* widget)
{
    auto getWindow = reinterpret_cast<id (*)(id, SEL)>(objc_msgSend);
    auto setLevel = reinterpret_cast<void (*)(id, SEL, long)>(objc_msgSend);
    auto nsView = reinterpret_cast<id>(widget->winId());
    id nsWindow = getWindow(nsView, sel_registerName("window"));
    if (nsWindow != nullptr) {
        setLevel(nsWindow, sel_registerName("setLevel:"), captureWindowLevel);
    }
}

} // namespace

#include <CoreGraphics/CoreGraphics.h>
#endif

#include "config/cacheutils.h"
#include "config/configresolver.h"
#include "config/configwindow.h"
#include "config/generalconf.h"
#include "core/qguiappcurrentscreen.h"
#include "utils/abstractlogger.h"
#include "utils/confighandler.h"
#include "utils/screengrabber.h"
#include "utils/screenshotsaver.h"
#include "widgets/capture/capturewidget.h"
#include "widgets/capturelauncher.h"
#include "widgets/infowindow.h"


#include <QApplication>
#include <QBuffer>
#include <QDebug>
#include <QDesktopServices>
#include <QFile>
#include <QGuiApplication>
#include <QMessageBox>
#include <QThread>
#include <QTimer>
#include <QUrl>
#include <QVersionNumber>

#if defined(Q_OS_MACOS)
#include <QScreen>
#endif

Flameshot::Flameshot()
  : m_haveExternalWidget(false)
  , m_captureWindow(nullptr)
#if (defined(Q_OS_MACOS) || defined(Q_OS_WIN))
  , m_HotkeyScreenshotCapture(nullptr)
#endif
{
    QString StyleSheet = CaptureButton::globalStyleSheet();
    qApp->setStyleSheet(StyleSheet);

#if defined(Q_OS_MACOS)
    // Request Screen Recording permission via the proper CoreGraphics API
    if (!CGPreflightScreenCaptureAccess()) {
        CGRequestScreenCaptureAccess();
    }
#endif
#if defined(Q_OS_WIN)
    // Screenshot+: configurable global hotkey (default Ctrl+Alt+S), with
    // hotkey coexistence with other capture apps handled by evaluateGlobalHotkey(). No Print Screen.
    m_HotkeyScreenshotCapture = new QHotkey(
      QKeySequence(ConfigHandler().shortcut("TAKE_SCREENSHOT")), false, this);
    QObject::connect(m_HotkeyScreenshotCapture,
                     &QHotkey::activated,
                     qApp,
                     [this]() { gui(); });
    m_hotkeyPollTimer = new QTimer(this);
    m_hotkeyPollTimer->setInterval(2000);
    QObject::connect(m_hotkeyPollTimer,
                     &QTimer::timeout,
                     this,
                     &Flameshot::evaluateGlobalHotkey);
    QObject::connect(ConfigHandler::getInstance(),
                     &ConfigHandler::fileChanged,
                     this,
                     &Flameshot::evaluateGlobalHotkey);
    // The poll timer is started/stopped by evaluateGlobalHotkey() itself:
    // it only runs while the hotkey conflicts with the other app (process scan
    // needed) or while registration is failing and worth retrying.
    QTimer::singleShot(0, this, &Flameshot::evaluateGlobalHotkey);
#elif defined(Q_OS_MACOS)
    // Never auto-register straight from the config: validate first
    // (applyMacGlobalHotkey), exactly as on Windows.
    m_HotkeyScreenshotCapture = new QHotkey(
      QKeySequence(ConfigHandler().shortcut("TAKE_SCREENSHOT")), false, this);
    QObject::connect(m_HotkeyScreenshotCapture,
                     &QHotkey::activated,
                     qApp,
                     [this]() { gui(); });
    QObject::connect(ConfigHandler::getInstance(),
                     &ConfigHandler::fileChanged,
                     this,
                     &Flameshot::applyMacGlobalHotkey);
    QTimer::singleShot(0, this, &Flameshot::applyMacGlobalHotkey);
#endif
}


#if defined(Q_OS_MACOS)
void Flameshot::applyMacGlobalHotkey()
{
    if (!m_HotkeyScreenshotCapture || origin() == CLI) {
        // The global hotkey belongs to the daemon; a CLI capture
        // registering it too would fight the daemon for the key
        // (and warn that it is taken).
        return;
    }
    const QString shortcut = ConfigHandler().shortcut("TAKE_SCREENSHOT");
    const auto unregisterHotkey = [this]() {
        if (m_HotkeyScreenshotCapture->isRegistered()) {
            m_HotkeyScreenshotCapture->setRegistered(false);
        }
        return !m_HotkeyScreenshotCapture->isRegistered();
    };
    // A hand-edited config must never register e.g. a bare "S"
    // globally, swallowing ordinary typing in every application.
    if (validateGlobalShortcut(shortcut) != GlobalShortcutError::None) {
        unregisterHotkey();
        if (m_warnedInvalidShortcutMac != shortcut) {
            m_warnedInvalidShortcutMac = shortcut;
            QMessageBox::warning(
              nullptr,
              tr("Screenshot+ — phím tắt không hợp lệ"),
              tr("Phím tắt toàn cục \"%1\" không dùng được: phím toàn "
                 "cục phải có Ctrl, Alt hoặc Meta (riêng F1–F12 được "
                 "đứng một mình), không được là một phím chữ/số đơn "
                 "lẻ. Screenshot+ chưa đăng ký phím này; hãy đổi phím "
                 "trong Cài đặt → Phím tắt, hoặc chụp bằng biểu tượng "
                 "Screenshot+ ở thanh menu.")
                .arg(shortcut));
        }
        return;
    }
    m_warnedInvalidShortcutMac.clear();
    if (shortcut.isEmpty()) {
        unregisterHotkey();
        m_warnedTakenShortcutMac.clear();
        return;
    }
    const QKeySequence sequence(shortcut);
    if (m_HotkeyScreenshotCapture->shortcut() != sequence) {
        m_warnedTakenShortcutMac.clear();
        if (!unregisterHotkey() ||
            !m_HotkeyScreenshotCapture->setShortcut(sequence, false)) {
            if (m_warnedTakenShortcutMac != shortcut) {
                m_warnedTakenShortcutMac = shortcut;
                QMessageBox::warning(
                  nullptr,
                  tr("Screenshot+ — không đổi được phím tắt"),
                  tr("Không áp dụng được phím tắt %1 nên hiện không có "
                     "phím tắt toàn cục nào đang hoạt động. Hãy chọn "
                     "phím khác trong Cài đặt → Phím tắt, hoặc chụp "
                     "bằng biểu tượng Screenshot+ ở thanh menu.")
                    .arg(shortcut));
            }
            return;
        }
    }
    if (!m_HotkeyScreenshotCapture->isRegistered()) {
        m_HotkeyScreenshotCapture->setRegistered(true);
    }
    if (m_HotkeyScreenshotCapture->isRegistered()) {
        m_warnedTakenShortcutMac.clear();
    } else if (m_warnedTakenShortcutMac != shortcut) {
        m_warnedTakenShortcutMac = shortcut;
        QMessageBox::warning(
          nullptr,
          tr("Screenshot+ — phím tắt đang bị giữ"),
          tr("Không đăng ký được phím tắt %1 vì ứng dụng khác đang giữ "
             "phím này. Hãy đổi phím trong Cài đặt → Phím tắt, hoặc "
             "chụp bằng biểu tượng Screenshot+ ở thanh menu.")
            .arg(shortcut));
    }
}
#endif

#if defined(Q_OS_WIN)
void Flameshot::setHotkeyYielded(bool yielded)
{
    if (m_hotkeyYielded != yielded) {
        m_hotkeyYielded = yielded;
        emit hotkeyYieldedChanged(yielded);
    }
}

void Flameshot::evaluateGlobalHotkey()
{
    if (!m_HotkeyScreenshotCapture) {
        return;
    }
    const QString shortcut = ConfigHandler().shortcut("TAKE_SCREENSHOT");
    const QKeySequence sequence(shortcut);
    // Recomputed below: only a currently-required, currently
    // failing yield keeps a queued YieldFailure warning live.
    m_hotkeyYieldFailed = false;
    const bool conflictsWithOtherApp =
      shortcutConflictsWithOtherCaptureApp(shortcut);
    if (!conflictsWithOtherApp) {
        // A later change back to a conflicting key must warn again.
        m_warnedForThisOtherAppRun = false;
    }
    const auto setPolling = [this](bool needed) {
        if (needed && !m_hotkeyPollTimer->isActive()) {
            m_hotkeyPollTimer->start();
        } else if (!needed && m_hotkeyPollTimer->isActive()) {
            m_hotkeyPollTimer->stop();
        }
    };
    // Unregister, checking the real result. QHotkey::setRegistered(false)
    // can return false while isRegistered() is already false (its Windows
    // UnregisterHotKey failed after internal removal); only a hotkey that
    // is still registered afterwards is a hard failure.
    const auto unregisterHotkey = [this]() {
        if (!m_HotkeyScreenshotCapture->isRegistered()) {
            return true;
        }
        const bool ok = m_HotkeyScreenshotCapture->setRegistered(false);
        if (!ok && !m_HotkeyScreenshotCapture->isRegistered()) {
            qWarning() << "Screenshot+: QHotkey unregister reported failure"
                          " for"
                       << m_HotkeyScreenshotCapture->shortcut().toString()
                       << "but the hotkey is no longer registered";
        }
        return !m_HotkeyScreenshotCapture->isRegistered();
    };

    // A hand-edited config must never register e.g. a bare "S" globally.
    if (validateGlobalShortcut(shortcut) != GlobalShortcutError::None) {
        unregisterHotkey();
        setHotkeyYielded(false);
        setPolling(false);
        // Not yielded any more: a queued conflict dialog (offering
        // Ctrl+Alt+X) would be stale. The invalid warning below is
        // the live one.
        m_pendingHotkeyConflict = false;
        if (m_warnedInvalidShortcut != shortcut) {
            m_warnedInvalidShortcut = shortcut;
            QTimer::singleShot(0, this, [this, shortcut]() {
                warnHotkeyFailure(
                  tr("Screenshot+ — phím tắt không hợp lệ"),
                  tr("Phím tắt toàn cục \"%1\" không dùng được: phím toàn "
                     "cục phải có Ctrl, Alt hoặc Meta (riêng F1–F12 được "
                     "đứng một mình), không được là một phím chữ/số đơn "
                     "lẻ. Screenshot+ chưa đăng ký phím này; hãy đổi phím "
                     "trong Cài đặt → Phím tắt, hoặc chụp bằng biểu tượng "
                     "Screenshot+ ở khay hệ thống.")
                    .arg(shortcut),
                  HotkeyWarningKind::Invalid,
                  shortcut);
            });
        }
        return;
    }
    m_warnedInvalidShortcut.clear();
    if (m_pendingHotkeyFailure &&
        m_pendingHotkeyFailureKind == HotkeyWarningKind::Invalid) {
        m_pendingHotkeyFailure = false;
    }

    if (shortcut.isEmpty()) {
        unregisterHotkey();
        setHotkeyYielded(false);
        setPolling(false);
        clearPendingHotkeyWarnings();
        return;
    }

    // Apply a changed shortcut immediately. QHotkey::setShortcut() with
    // autoRegister=false returns false and keeps the old key while the
    // hotkey is registered, so unregister first and check every return.
    if (m_HotkeyScreenshotCapture->shortcut() != sequence) {
        m_warnedTakenShortcut.clear();
        const QString previous =
          m_HotkeyScreenshotCapture->shortcut().toString();
        if (!unregisterHotkey()) {
            setPolling(conflictsWithOtherApp);
            if (m_warnedApplyFailureShortcut != shortcut) {
                m_warnedApplyFailureShortcut = shortcut;
                QTimer::singleShot(0, this, [this, previous, shortcut]() {
                    warnHotkeyFailure(
                      tr("Screenshot+ — không đổi được phím tắt"),
                      tr("Không gỡ đăng ký được phím cũ %1 nên chưa đổi "
                         "sang %2 được. Phím cũ vẫn đang hoạt động; hãy thử "
                         "đổi lại trong Cài đặt → Phím tắt.")
                        .arg(previous, shortcut),
                      HotkeyWarningKind::ApplyFailure,
                      shortcut);
                });
            }
            return;
        }
        if (!m_HotkeyScreenshotCapture->setShortcut(sequence, false)) {
            // QHotkey clears the key when it cannot map it natively, so
            // no global hotkey is active now; say so instead of silently
            // keeping a dead setting.
            setHotkeyYielded(false);
            setPolling(false);
            if (m_warnedApplyFailureShortcut != shortcut) {
                m_warnedApplyFailureShortcut = shortcut;
                QTimer::singleShot(0, this, [this, shortcut]() {
                    warnHotkeyFailure(
                      tr("Screenshot+ — không đổi được phím tắt"),
                      tr("Không áp dụng được phím tắt %1 (phím này không "
                         "đăng ký được ở cấp hệ thống) nên hiện không có "
                         "phím tắt toàn cục nào đang hoạt động. Hãy chọn "
                         "phím khác trong Cài đặt → Phím tắt, hoặc chụp "
                         "bằng biểu tượng Screenshot+ ở khay hệ thống.")
                        .arg(shortcut),
                      HotkeyWarningKind::ApplyFailure,
                      shortcut);
                });
            }
            return;
        }
        m_warnedApplyFailureShortcut.clear();
    }

    // hotkey conflict guard: scan processes ONLY when the hotkey duplicates the other app's.
    bool mustYield = false;
    if (conflictsWithOtherApp) {
        const OtherCaptureAppState otherApp = detectOtherCaptureAppState();
        if (otherApp == OtherCaptureAppState::NotRunning) {
            m_warnedForThisOtherAppRun = false;
        }
        mustYield = otherApp == OtherCaptureAppState::RunningLikelyLoggedIn ||
                    otherApp == OtherCaptureAppState::RunningUnknown;
    }
    if (mustYield) {
        // Yield to the other app; never hook or block its hotkey.
        const bool yielded = unregisterHotkey();
        setHotkeyYielded(yielded);
        m_hotkeyYieldFailed = !yielded;
        setPolling(true);
        if (!yielded) {
            if (m_warnedApplyFailureShortcut != shortcut) {
                m_warnedApplyFailureShortcut = shortcut;
                QTimer::singleShot(0, this, [this, shortcut]() {
                    warnHotkeyFailure(
                      tr("Screenshot+ — không nhường được phím tắt"),
                      tr("Phần mềm khác đang dùng phím tắt này nhưng Screenshot+ "
                         "không gỡ đăng "
                         "ký được phím %1, nên phím này có thể vẫn mở "
                         "Screenshot+ thay vì phần mềm kia. Hãy đổi phím trong Cài "
                         "đặt → Phím tắt (ví dụ Ctrl+Alt+X).")
                        .arg(shortcut),
                      HotkeyWarningKind::YieldFailure,
                      shortcut);
                });
            }
        } else {
            m_warnedApplyFailureShortcut.clear();
            if (m_pendingHotkeyFailure &&
                m_pendingHotkeyFailureKind ==
                  HotkeyWarningKind::YieldFailure) {
                m_pendingHotkeyFailure = false;
            }
            if (!m_warnedForThisOtherAppRun) {
                m_warnedForThisOtherAppRun = true;
                QTimer::singleShot(0, this, &Flameshot::warnHotkeyConflict);
            }
        }
        return;
    }

    // No longer yielding (other app gone / key changed): a queued
    // conflict warning must not surface now.
    m_pendingHotkeyConflict = false;
    setHotkeyYielded(false);
    bool registered = m_HotkeyScreenshotCapture->isRegistered();
    if (!registered) {
        const bool ok = m_HotkeyScreenshotCapture->setRegistered(true);
        registered = m_HotkeyScreenshotCapture->isRegistered();
        if (!ok || !registered) {
            if (m_warnedTakenShortcut != shortcut) {
                m_warnedTakenShortcut = shortcut;
                QTimer::singleShot(
                  0, this, [this, shortcut]() { warnHotkeyTaken(shortcut); });
            }
        }
    }
    if (registered) {
        m_warnedTakenShortcut.clear();
        m_warnedApplyFailureShortcut.clear();
        // Registered fine now: queued taken/apply/yield warnings
        // describe a state that no longer exists.
        if (m_pendingHotkeyFailure &&
            m_pendingHotkeyFailureKind != HotkeyWarningKind::Generic &&
            m_pendingHotkeyFailureKind != HotkeyWarningKind::Invalid) {
            m_pendingHotkeyFailure = false;
        }
    }
    // Poll only while relevant: watching for the other app starting/stopping when
    // the key conflicts, or retrying a failed registration. A registered
    // non-conflicting hotkey needs no polling and no process scan.
    setPolling(conflictsWithOtherApp || !registered);
}

void Flameshot::warnHotkeyConflict()
{
    if (!m_hotkeyYielded) {
        // Stale: the other app closed (or the key changed) before
        // this queued/timer warning fired. Offering Ctrl+Alt+X now
        // would be wrong; re-arm so a future yield warns again.
        m_pendingHotkeyConflict = false;
        m_warnedForThisOtherAppRun = false;
        flushPendingHotkeyWarning();
        return;
    }
    if (m_hotkeyDialogOpen) {
        // Another hotkey dialog is open: queue, do not drop. The
        // warned flag is already set, so nothing would re-trigger
        // this warning after that dialog closes.
        m_pendingHotkeyConflict = true;
        return;
    }
    m_hotkeyDialogOpen = true;
    QMessageBox box;
    box.setWindowTitle(tr("Screenshot+ — trùng phím tắt"));
    box.setIcon(QMessageBox::Warning);
    box.setText(
      tr("Phần mềm khác đang dùng phím tắt này. Phím chụp của Screenshot+ "
         "trùng với phần mềm kia nên Screenshot+ đã nhường phím; "
         "bạn vẫn chụp được bằng biểu tượng ở khay hệ thống.\n\n"
         "Đổi phím Screenshot+ sang Ctrl+Alt+X để dùng song song?"));
    auto* changeButton =
      box.addButton(tr("Đổi sang Ctrl+Alt+X"), QMessageBox::AcceptRole);
    box.addButton(tr("Để sau"), QMessageBox::RejectRole);
    box.exec();
    const bool change = box.clickedButton() == changeButton;
    m_hotkeyDialogOpen = false;
    if (!change) {
        flushPendingHotkeyWarning();
        return;
    }
    if (!ConfigHandler().setShortcut("TAKE_SCREENSHOT",
                                     QStringLiteral("Ctrl+Alt+X"))) {
        warnHotkeyFailure(
          tr("Screenshot+ — không đổi được phím tắt"),
          tr("Không lưu được phím Ctrl+Alt+X (có thể phím này đang trùng "
             "một phím tắt khác đã lưu, hoặc file cấu hình đang lỗi) nên "
             "phím chụp vẫn giữ nguyên và vẫn nhường phím. Hãy kiểm "
             "tra Cài đặt → Phím tắt."),
          HotkeyWarningKind::ApplyFailure,
          ConfigHandler().shortcut("TAKE_SCREENSHOT"));
        flushPendingHotkeyWarning();
        return;
    }
    // Apply right away; a registration failure (key held by another app)
    // is reported by evaluateGlobalHotkey() itself.
    evaluateGlobalHotkey();
    flushPendingHotkeyWarning();
}

void Flameshot::warnHotkeyTaken(const QString& shortcut)
{
    warnHotkeyFailure(
      tr("Screenshot+ — phím tắt đang bị giữ"),
      tr("Không đăng ký được phím tắt %1 vì ứng dụng khác đang giữ phím "
         "này. Hãy đổi phím trong Cài đặt → Phím tắt, hoặc chụp bằng biểu "
         "tượng Screenshot+ ở khay hệ thống.")
        .arg(shortcut),
      HotkeyWarningKind::Taken,
      shortcut);
}

void Flameshot::clearPendingHotkeyWarnings()
{
    m_pendingHotkeyConflict = false;
    m_pendingHotkeyFailure = false;
    m_pendingHotkeyFailureKind = HotkeyWarningKind::Generic;
    m_pendingHotkeyFailureShortcut.clear();
    m_pendingHotkeyWarningTitle.clear();
    m_pendingHotkeyWarningText.clear();
}

bool Flameshot::hotkeyWarningStillApplies(HotkeyWarningKind kind,
                                          const QString& shortcut) const
{
    const QString current = ConfigHandler().shortcut("TAKE_SCREENSHOT");
    switch (kind) {
        case HotkeyWarningKind::Generic:
            return true;
        case HotkeyWarningKind::Invalid:
            return current == shortcut &&
                   validateGlobalShortcut(current) !=
                     GlobalShortcutError::None;
        case HotkeyWarningKind::Taken:
            return current == shortcut && !m_hotkeyYielded &&
                   m_HotkeyScreenshotCapture &&
                   !m_HotkeyScreenshotCapture->isRegistered();
        case HotkeyWarningKind::ApplyFailure:
            // Still applies while the configured key is not the one
            // registered and working.
            return current == shortcut &&
                   !(m_HotkeyScreenshotCapture &&
                     m_HotkeyScreenshotCapture->isRegistered() &&
                     m_HotkeyScreenshotCapture->shortcut() ==
                       QKeySequence(current));
        case HotkeyWarningKind::YieldFailure:
            // Registered alone is not enough: after the other app
            // exits the hotkey is registered on purpose, and the
            // queued "could not yield" warning is stale.
            return current == shortcut && m_hotkeyYieldFailed &&
                   shortcutConflictsWithOtherCaptureApp(current) &&
                   m_HotkeyScreenshotCapture &&
                   m_HotkeyScreenshotCapture->isRegistered();
    }
    return true;
}

void Flameshot::warnHotkeyFailure(const QString& title,
                                  const QString& text,
                                  HotkeyWarningKind kind,
                                  const QString& shortcut)
{
    if (!hotkeyWarningStillApplies(kind, shortcut)) {
        // Condition already cleared before this timer/queued
        // warning fired; showing it would be stale.
        flushPendingHotkeyWarning();
        return;
    }
    if (m_hotkeyDialogOpen) {
        // Queue for after the open dialog closes, in its own slot
        // so it neither overwrites nor is overwritten by a queued
        // conflict warning. Latest failure wins within the slot;
        // it is revalidated again when shown.
        m_pendingHotkeyFailure = true;
        m_pendingHotkeyFailureKind = kind;
        m_pendingHotkeyFailureShortcut = shortcut;
        m_pendingHotkeyWarningTitle = title;
        m_pendingHotkeyWarningText = text;
        return;
    }
    m_hotkeyDialogOpen = true;
    QMessageBox::warning(nullptr, title, text);
    m_hotkeyDialogOpen = false;
    flushPendingHotkeyWarning();
}

void Flameshot::flushPendingHotkeyWarning()
{
    if (m_hotkeyDialogOpen) {
        return;
    }
    // Conflict first, then failure; each shown warning flushes the
    // next on close, and each is revalidated at show time, so a
    // stale one is dropped instead of displayed. This terminates:
    // showing a warning consumes its slot, and the warned flags
    // stop evaluateGlobalHotkey() re-queueing the same condition.
    if (m_pendingHotkeyConflict) {
        m_pendingHotkeyConflict = false;
        QTimer::singleShot(0, this, &Flameshot::warnHotkeyConflict);
        return;
    }
    if (m_pendingHotkeyFailure) {
        const HotkeyWarningKind kind = m_pendingHotkeyFailureKind;
        const QString shortcut = m_pendingHotkeyFailureShortcut;
        const QString title = m_pendingHotkeyWarningTitle;
        const QString text = m_pendingHotkeyWarningText;
        m_pendingHotkeyFailure = false;
        m_pendingHotkeyFailureKind = HotkeyWarningKind::Generic;
        m_pendingHotkeyFailureShortcut.clear();
        m_pendingHotkeyWarningTitle.clear();
        m_pendingHotkeyWarningText.clear();
        QTimer::singleShot(0, this, [this, kind, shortcut, title, text]() {
            warnHotkeyFailure(title, text, kind, shortcut);
        });
        return;
    }
    // Nothing queued: re-evaluate once, in case the state changed
    // while the modal dialog was open (polls during it may have
    // found a new condition whose warning is now due; the warned
    // flags keep this from repeating the dialog just closed).
    QTimer::singleShot(0, this, &Flameshot::evaluateGlobalHotkey);
}
#endif

Flameshot* Flameshot::instance()
{
    static Flameshot c;
    return &c;
}

CaptureWidget* Flameshot::gui(const CaptureRequest& req)
{
    if (!resolveAnyConfigErrors()) {
        return nullptr;
    }

    CaptureRequest request = req;
    if (request.captureMode() == CaptureRequest::GRAPHICAL_MODE &&
        request.initialSelection().isNull() &&
        ConfigHandler().saveLastRegion()) {
        request.setInitialSelection(getLastRegion());
    }

#if defined(Q_OS_MACOS)
    // This is required on MacOS because of Mission Control. If you'll switch to
    // another Desktop you cannot take a new screenshot from the tray, you have
    // to switch back to the Flameshot Desktop manually. It is not obvious and a
    // large number of users are confused and report a bug.
    if (m_captureWindow != nullptr) {
        m_captureWindow->close();
        delete m_captureWindow;
        m_captureWindow = nullptr;
    }
#endif

    // A multi-display session has no single window until a display is armed,
    // and loses the one it had when another display is latched.
    if (nullptr == m_captureWindow && nullptr == m_captureSession) {
        // TODO is this unnecessary now?
        int timeout = 5000; // 5 seconds
        const int delay = 100;
        QWidget* modalWidget = nullptr;
        for (; timeout >= 0; timeout -= delay) {
            modalWidget = qApp->activeModalWidget();
            if (nullptr == modalWidget) {
                break;
            }
            modalWidget->close();
            modalWidget->deleteLater();
            QThread::msleep(delay);
        }
        if (0 == timeout) {
            QMessageBox::warning(
              nullptr, tr("Error"), tr("Unable to close active modal widgets"));
            return nullptr;
        }

#if !defined(Q_OS_MACOS)
        // "Capture the display under the cursor": cover every display at once
        // and let pointer focus decide which one is active. macOS keeps the
        // single-window path; it is untested for N fullscreen windows.
        if (ConfigHandler().monitorSelectionMode() ==
              GeneralConf::monitor_selection_follow_cursor &&
            QGuiApplication::screens().size() > 1 &&
            !request.hasSelectedMonitor()) {
            auto* session = new MultiMonitorCaptureSession(this);
            if (session->start(request)) {
                m_captureSession = session;
                m_captureWindow = session->armedWidget();
                connect(session,
                        &MultiMonitorCaptureSession::armedChanged,
                        this,
                        [this](CaptureWidget* armed) {
                            if (armed) {
                                m_captureWindow = armed;
                            }
                        });
                return m_captureWindow;
            }
            delete session;
            emit captureFailed();
            return nullptr;
        }
#endif

        m_captureWindow = new CaptureWidget(request);

#ifdef Q_OS_WIN
        m_captureWindow->show();
#elif defined(Q_OS_MACOS)
        if (ConfigHandler().useNativeFullscreen()) {
            m_captureWindow->showFullScreen();
        } else {
            m_captureWindow->show();
            raiseAboveMenuBar(m_captureWindow);
        }
        m_captureWindow->activateWindow();
        m_captureWindow->raise();
#else
        m_captureWindow->showFullScreen();
//        m_captureWindow->show(); // For CaptureWidget Debugging under Linux
#endif
        return m_captureWindow;
    } else {
        emit captureFailed();
        return nullptr;
    }
}

void Flameshot::screen(CaptureRequest req, const int screenNumber)
{
    if (!resolveAnyConfigErrors()) {
        return;
    }

    bool ok = false;
    QPixmap p;
    QRect geometry;

    if (screenNumber < 0) {
        ScreenGrabber grabber;
        p = grabber.grabEntireDesktop(ok);
        if (ok) {
            QScreen* selectedScreen = grabber.getSelectedScreen();
            if (selectedScreen) {
                geometry = ScreenGrabber().screenGeometry(selectedScreen);
            } else {
                ok = false;
            }
        }
    } else if (screenNumber >= qApp->screens().count()) {
        AbstractLogger() << QObject::tr(
          "Requested screen exceeds screen count");
        ok = false;
    } else {
        // Specific screen number provided - use grabScreen to bypass selector
        QScreen* screen = qApp->screens()[screenNumber];
        p = ScreenGrabber().grabScreen(screen, ok);
        if (ok) {
            geometry = ScreenGrabber().screenGeometry(screen);
        }
    }

    if (ok) {
        QRect region = req.initialSelection();
        if (region.isNull()) {
            region = geometry;
        } else {
            QRect screenGeom = geometry;
            screenGeom.moveTopLeft({ 0, 0 });
            region = region.intersected(screenGeom);
            p = p.copy(region);
        }
        if (req.tasks() & CaptureRequest::PIN) {
            // change geometry for pin task
            req.addPinTask(region);
        }
        exportCapture(p, geometry, req);
    } else {
        emit captureFailed();
    }
}

void Flameshot::full(const CaptureRequest& req)
{
    if (!resolveAnyConfigErrors()) {
        return;
    }

    bool ok = true;
    QPixmap p(ScreenGrabber().grabFullDesktop(ok));
    if (ok) {
        QRect selection; // `flameshot full` does not support region selection
        exportCapture(p, selection, req);
    } else {
        emit captureFailed();
    }
}

void Flameshot::launcher()
{
    if (!resolveAnyConfigErrors()) {
        return;
    }

    if (m_launcherWindow == nullptr) {
        m_launcherWindow = new CaptureLauncher();
    }
    m_launcherWindow->show();
#if defined(Q_OS_MACOS)
    showDockIcon(m_launcherWindow);
#endif
}

void Flameshot::config()
{
    if (!resolveAnyConfigErrors()) {
        return;
    }

    if (m_configWindow == nullptr) {
        m_configWindow = new ConfigWindow();
        m_configWindow->show();
        // Call show() first, otherwise the correct geometry cannot be fetched
        // for centering the window on the screen
        QRect position = m_configWindow->frameGeometry();
        QScreen* currentScreen = QGuiAppCurrentScreen().currentScreen();
        position.moveCenter(currentScreen->availableGeometry().center());
        m_configWindow->move(position.topLeft());
#if defined(Q_OS_MACOS)
        showDockIcon(m_configWindow);
#endif
    }
}

void Flameshot::info()
{
    if (m_infoWindow == nullptr) {
        m_infoWindow = new InfoWindow();
#if defined(Q_OS_MACOS)
        showDockIcon(m_infoWindow);
#endif
    }
}


#if defined(Q_OS_MACOS)
void Flameshot::onWindowVisibilityChanged(QWindow::Visibility newVisibility)
{
    auto* qw = qobject_cast<QWindow*>(sender());
    if (!qw) {
        return;
    }

    if (newVisibility == QWindow::Hidden) {
        qw->setProperty(visibleInDockProperty, false);
        --m_dockIconVisibleCount;
        if (m_dockIconVisibleCount == 0) {
            setActivationPolicyAccessory();
        }
    } else {
        bool windowTrackedInDock = qw->property(visibleInDockProperty).toBool();
        if (!windowTrackedInDock) {
            qw->setProperty(visibleInDockProperty, true);
            ++m_dockIconVisibleCount;
            setActivationPolicyRegular();
        }
    }
}

void Flameshot::showDockIcon(QWidget* w)
{
    QWindow* qw = w->windowHandle();
    if (!qw) {
        return;
    }

    connect(qw,
            &QWindow::visibilityChanged,
            this,
            &Flameshot::onWindowVisibilityChanged);
}
#endif

void Flameshot::openSavePath()
{
    QString savePath = ConfigHandler().savePath();
    if (!savePath.isEmpty()) {
        QDesktopServices::openUrl(QUrl::fromLocalFile(savePath));
    }
}

QVersionNumber Flameshot::getVersion()
{
    return QVersionNumber::fromString(
      QStringLiteral(APP_VERSION).replace("v", ""));
}

void Flameshot::setOrigin(Origin origin)
{
    m_origin = origin;
}

Flameshot::Origin Flameshot::origin()
{
    return m_origin;
}

/**
 * @brief Prompt the user to resolve config errors if necessary.
 * @return Whether errors were resolved.
 */
bool Flameshot::resolveAnyConfigErrors()
{
    bool resolved = true;
    ConfigHandler confighandler;
    if (!confighandler.checkUnrecognizedSettings() ||
        !confighandler.checkSemantics()) {
        auto* resolver = new ConfigResolver();
        QObject::connect(
          resolver, &ConfigResolver::rejected, this, [resolver, &resolved]() {
              resolved = false;
              resolver->deleteLater();
              if (origin() == CLI) {
                  exit(1);
              }
          });
        QObject::connect(
          resolver, &ConfigResolver::accepted, this, [resolver, &resolved]() {
              resolved = true;
              resolver->close();
              resolver->deleteLater();
              // Ensure that the dialog is closed before starting capture
              qApp->processEvents();
          });
        resolver->exec();
        qApp->processEvents();
    }
    return resolved;
}

void Flameshot::requestCapture(const CaptureRequest& request)
{
    if (!resolveAnyConfigErrors()) {
        return;
    }

    switch (request.captureMode()) {
        case CaptureRequest::FULLSCREEN_MODE:
            QTimer::singleShot(request.delay(),
                               [this, request] { full(request); });
            break;
        case CaptureRequest::SCREEN_MODE: {
            int&& number = request.data().toInt();
            QTimer::singleShot(request.delay(), [this, request, number]() {
                screen(request, number);
            });
            break;
        }
        case CaptureRequest::GRAPHICAL_MODE: {
            QTimer::singleShot(
              request.delay(), this, [this, request]() { gui(request); });
            break;
        }
        default:
            emit captureFailed();
            break;
    }
}

void Flameshot::beginExport()
{
    m_lastExportOk = true;
    m_exportInProgress = true;
}

void Flameshot::noteExportFailure()
{
    m_lastExportOk = false;
}

void Flameshot::exportCapture(const QPixmap& capture,
                              QRect& selection,
                              const CaptureRequest& req)
{
    using CR = CaptureRequest;
    int tasks = req.tasks(), mode = req.captureMode();
    QString path = req.path();
    if (!m_exportInProgress) {
        m_lastExportOk = true;
    }

    if ((tasks & CR::PRINT_GEOMETRY) && !(tasks & CR::PRINT_RAW)) {
        QTextStream(stdout)
          << selection.width() << "x" << selection.height() << "+"
          << selection.x() << "+" << selection.y() << "\n";
    }

    if (tasks & CR::PRINT_RAW) {
        QByteArray byteArray;
        QBuffer buffer(&byteArray);
        bool rawOk = capture.save(&buffer, "PNG") && !byteArray.isEmpty();
        if (rawOk) {
            QFile file;
            rawOk = file.open(stdout, QIODevice::WriteOnly) &&
                    file.write(byteArray) == byteArray.size() &&
                    file.flush();
            file.close();
            rawOk = rawOk && file.error() == QFile::NoError;
        }
        if (!rawOk) {
            AbstractLogger::error()
              << QObject::tr("Could not print the raw capture.");
            m_lastExportOk = false;
        }
    }

    if ((tasks & CR::SAVE) && (tasks & CR::COPY)) {
        // Arm here, centrally: CLI full/screen -p -c never passes
        // through the capture widget / Copy+Save tool that used to
        // arm, so a cancelled/failed save still copied (and could
        // auto-save silently). Re-arming an already-armed export is
        // harmless: no save outcome exists yet at this point.
        expectCopyAfterSave();
    }

    if (tasks & CR::SAVE) {
        if (req.path().isEmpty()) {
            bool hardFailure = false;
            saveToFilesystemGUI(capture, &hardFailure);
            if (hardFailure) {
                m_lastExportOk = false;
            }
        } else if (!saveToFilesystem(capture, path)) {
            m_lastExportOk = false;
        }
    }

    if (tasks & CR::COPY) {
        // Resolve the Copy+Save handshake here, in the process
        // that ran the save dialog: the daemon process cannot see
        // a cancellation, so forwarding blindly would copy (and
        // possibly auto-save) after the user cancelled.
        bool allowAutoSave = true;
        if (takeCopySaveOutcome(capture, allowAutoSave) &&
            !FlameshotDaemon::copyToClipboard(capture, allowAutoSave)) {
            AbstractLogger::error()
              << QObject::tr("Could not copy the capture to the "
                             "clipboard.");
            m_lastExportOk = false;
        }
    }

    if (tasks & CR::PIN) {
        if (!FlameshotDaemon::createPin(capture, selection)) {
            AbstractLogger::error()
              << QObject::tr("Could not pin the capture.");
            m_lastExportOk = false;
        }
        if (mode == CR::SCREEN_MODE || mode == CR::FULLSCREEN_MODE) {
            AbstractLogger::info()
              << QObject::tr("Full screen screenshot pinned to screen");
        }
    }


    m_exportInProgress = false;
    emit captureTaken(capture);
}

void Flameshot::setExternalWidget(bool b)
{
    m_haveExternalWidget = b;
}
bool Flameshot::haveExternalWidget()
{
    return m_haveExternalWidget;
}

// STATIC ATTRIBUTES
Flameshot::Origin Flameshot::m_origin = Flameshot::DAEMON;
