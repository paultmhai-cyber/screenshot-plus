// SPDX-License-Identifier: GPL-3.0-or-later
// Screenshot+ addition.

#include "core/hotkeyconflictguard.h"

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
};

QTEST_MAIN(TestHotkeyConflictGuard)
#include "tst_hotkeyconflictguard.moc"
