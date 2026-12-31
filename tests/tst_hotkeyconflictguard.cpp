// SPDX-License-Identifier: GPL-3.0-or-later
// Screenshot+ addition.

#include "core/hotkeyconflictguard.h"
#include "utils/shortcuttext.h"

#include <QtTest>

class TestHotkeyConflictGuard : public QObject
{
    Q_OBJECT
private slots:
    void conflictsWithOtherCaptureShortcuts()
    {
        QVERIFY(shortcutConflictsWithOtherCaptureApp(QStringLiteral("Ctrl+Alt+S")));
        QVERIFY(shortcutConflictsWithOtherCaptureApp(QStringLiteral("Ctrl+Alt+A")));
    }

    void suggestedReplacementDoesNotConflict()
    {
        QVERIFY(!shortcutConflictsWithOtherCaptureApp(QStringLiteral("Ctrl+Alt+X")));
        QVERIFY(!shortcutConflictsWithOtherCaptureApp(QStringLiteral("Ctrl+Shift+S")));
        QVERIFY(!shortcutConflictsWithOtherCaptureApp(QString()));
    }

    // Hand-edited whitespace is noise: an all-whitespace shortcut is
    // disabled, and spaces around '+' do not hide a conflict or make
    // a valid global shortcut invalid.
    void whitespaceShortcutNormalised()
    {
        QCOMPARE(normalizeShortcutText(QStringLiteral("   ")), QString());
        QCOMPARE(normalizeShortcutText(QStringLiteral(" Ctrl + Alt + S ")),
                 QStringLiteral("Ctrl+Alt+S"));
        QCOMPARE(validateGlobalShortcut(QStringLiteral("   ")),
                 GlobalShortcutError::None);
        QCOMPARE(validateGlobalShortcut(QStringLiteral(" Ctrl + Alt + X ")),
                 GlobalShortcutError::None);
        QVERIFY(shortcutConflictsWithOtherCaptureApp(
          QStringLiteral(" Ctrl + Alt + S ")));
    }

    void globalShortcutNeedsRealModifier()
    {
        // A bare letter/number would swallow typing system-wide.
        QCOMPARE(validateGlobalShortcut(QStringLiteral("S")),
                 GlobalShortcutError::NeedsModifier);
        QCOMPARE(validateGlobalShortcut(QStringLiteral("1")),
                 GlobalShortcutError::NeedsModifier);
        QCOMPARE(validateGlobalShortcut(QStringLiteral("Space")),
                 GlobalShortcutError::NeedsModifier);
        QCOMPARE(validateGlobalShortcut(QStringLiteral("Return")),
                 GlobalShortcutError::NeedsModifier);
        // Shift alone is not enough: Shift+S eats every capital S.
        QCOMPARE(validateGlobalShortcut(QStringLiteral("Shift+S")),
                 GlobalShortcutError::NeedsModifier);
        // F13+ are outside the F1-F12 standalone allowance.
        QCOMPARE(validateGlobalShortcut(QStringLiteral("F13")),
                 GlobalShortcutError::NeedsModifier);
    }

    void globalShortcutAcceptsModifiersAndFunctionKeys()
    {
        QCOMPARE(validateGlobalShortcut(QStringLiteral("Ctrl+Alt+S")),
                 GlobalShortcutError::None);
        QCOMPARE(validateGlobalShortcut(QStringLiteral("Ctrl+Alt+X")),
                 GlobalShortcutError::None);
        QCOMPARE(validateGlobalShortcut(QStringLiteral("Alt+F4")),
                 GlobalShortcutError::None);
        QCOMPARE(validateGlobalShortcut(QStringLiteral("Ctrl+F13")),
                 GlobalShortcutError::None);
        // F1-F12 may stand alone.
        QCOMPARE(validateGlobalShortcut(QStringLiteral("F1")),
                 GlobalShortcutError::None);
        QCOMPARE(validateGlobalShortcut(QStringLiteral("F12")),
                 GlobalShortcutError::None);
        QCOMPARE(validateGlobalShortcut(QStringLiteral("Shift+F5")),
                 GlobalShortcutError::None);
        // Empty means the hotkey is disabled.
        QCOMPARE(validateGlobalShortcut(QString()),
                 GlobalShortcutError::None);
    }

    void globalShortcutRejectsChordsAndModifierOnly()
    {
        QCOMPARE(validateGlobalShortcut(QStringLiteral("Ctrl+Alt+S, Ctrl+X")),
                 GlobalShortcutError::MultipleChords);
        QCOMPARE(validateGlobalShortcut(QStringLiteral("Ctrl")),
                 GlobalShortcutError::InvalidKey);
    }

    // Regression: a large main window whose title mentions login (chat
    // title) must stay Main, never read as the login screen -- otherwise
    // Screenshot+ retakes the hotkey and blocks the other app.
    void largeMainWindowWithLoginInTitleStaysMain()
    {
        QCOMPARE(classifyOtherAppWindow(
                   QStringLiteral("Hỗ trợ đăng nhập tài khoản"), 1280, 800),
                 OtherAppWindowKind::Main);
        QCOMPARE(classifyOtherAppWindow(QStringLiteral("Login help - chat"),
                                        900, 600),
                 OtherAppWindowKind::Main);
        QCOMPARE(classifyOtherAppWindow(QStringLiteral("Đăng nhập"), 1920, 1040),
                 OtherAppWindowKind::Main);
    }

    void smallTightLoginWindowIsLogin()
    {
        QCOMPARE(classifyOtherAppWindow(QStringLiteral("Đăng nhập"), 420, 640),
                 OtherAppWindowKind::Login);
        QCOMPARE(classifyOtherAppWindow(QStringLiteral("Đăng nhập ABC"),
                                        450, 700),
                 OtherAppWindowKind::Login);
        QCOMPARE(classifyOtherAppWindow(QStringLiteral("ABC - Đăng nhập"),
                                        450, 700),
                 OtherAppWindowKind::Login);
        QCOMPARE(classifyOtherAppWindow(
                   QStringLiteral("Quét mã QR để đăng nhập"), 500, 650),
                 OtherAppWindowKind::Login);
        QCOMPARE(classifyOtherAppWindow(QStringLiteral("Login"), 400, 600),
                 OtherAppWindowKind::Login);
    }

    // Hyphenated / bracketed spellings of the same tight login
    // captions must not read as unknown (yielding for nothing).
    void hyphenatedAndBracketedLoginTitles()
    {
        QCOMPARE(classifyOtherAppWindow(QStringLiteral("Log-in"), 420, 640),
                 OtherAppWindowKind::Login);
        QCOMPARE(classifyOtherAppWindow(QStringLiteral("Sign-in"), 420, 640),
                 OtherAppWindowKind::Login);
        QCOMPARE(
          classifyOtherAppWindow(QStringLiteral("(Đăng nhập)"), 420, 640),
          OtherAppWindowKind::Login);
        // Still tight: a chat title merely containing the words at
        // login size stays Other.
        QCOMPARE(classifyOtherAppWindow(
                   QStringLiteral("Nhóm log-in không được cho anh em mình"),
                   700, 500),
                 OtherAppWindowKind::Other);
        // Word boundaries: "log-in"/"sign-in" inside another word is
        // not a login caption.
        for (const QString& title :
             { QStringLiteral("Blog-in"), QStringLiteral("Design-in"),
               QStringLiteral("Catalog-in"),
               QStringLiteral("ABC - Blog-in") }) {
            QCOMPARE(classifyOtherAppWindow(title, 420, 640),
                     OtherAppWindowKind::Other);
        }
        // ...while the real hyphenated caption at a segment edge
        // still counts.
        QCOMPARE(classifyOtherAppWindow(QStringLiteral("ABC - Log-in"),
                                        420, 640),
                 OtherAppWindowKind::Login);
        QCOMPARE(classifyOtherAppWindow(QStringLiteral("Sign-in ABC"),
                                        420, 640),
                 OtherAppWindowKind::Login);
    }

    // Anything ambiguous is Other (caller yields), never Login: a small
    // resized main/chat window mentioning login, "qr" inside another
    // word, a login title at non-login size, or an unreadable rect.
    // A failed process snapshot must read as unknown (yield the
    // hotkey), never as not running (take the hotkey back and
    // block the other app). Only a successful empty snapshot
    // proves not running.
    void failedSnapshotIsUnknownNotNotRunning()
    {
        QCOMPARE(otherCaptureAppStateForSnapshot(std::nullopt),
                 OtherCaptureAppState::RunningUnknown);
        QCOMPARE(otherCaptureAppStateForSnapshot(0),
                 OtherCaptureAppState::NotRunning);
        QCOMPARE(otherCaptureAppStateForSnapshot(2),
                 OtherCaptureAppState::RunningUnknown);
    }

    void ambiguousWindowsAreOtherNotLogin()
    {
        QCOMPARE(classifyOtherAppWindow(
                   QStringLiteral("Nhóm hỗ trợ đăng nhập không được cho anh em"),
                   700, 500),
                 OtherAppWindowKind::Other);
        QCOMPARE(classifyOtherAppWindow(QStringLiteral("Sqrl chat"), 420, 640),
                 OtherAppWindowKind::Other);
        QCOMPARE(classifyOtherAppWindow(QStringLiteral("Đăng nhập"), 800, 700),
                 OtherAppWindowKind::Other);
        QCOMPARE(classifyOtherAppWindow(QStringLiteral("Đăng nhập"), 0, 0),
                 OtherAppWindowKind::Other);
        QCOMPARE(classifyOtherAppWindow(QStringLiteral("Cuộc trò chuyện"),
                                        420, 640),
                 OtherAppWindowKind::Other);
        // Minimized main window: tiny rect, chat title matching a
        // login phrase -- never Login.
        QCOMPARE(classifyOtherAppWindow(QStringLiteral("Đăng nhập"), 160, 28),
                 OtherAppWindowKind::Other);
        QCOMPARE(classifyOtherAppWindow(QStringLiteral("Login"), 220, 40),
                 OtherAppWindowKind::Other);
    }
};

QTEST_MAIN(TestHotkeyConflictGuard)
#include "tst_hotkeyconflictguard.moc"
