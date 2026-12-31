// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2020 Yurii Puchkov at Namecheap & Contributors

#include "shortcutswidget.h"
#include "config/setshortcutwidget.h"
#if defined(Q_OS_WIN)
#include "core/flameshot.h"
#endif
#include "core/qguiappcurrentscreen.h"
#include "core/hotkeyconflictguard.h"
#include "tools/capturetool.h"
#include "tools/toolfactory.h"
#include "utils/globalvalues.h"

#include <QCheckBox>
#include <QCursor>
#include <QDir>
#include <QHeaderView>
#include <QIcon>
#include <QKeyEvent>
#include <QLabel>
#include <QMessageBox>
#include <QRect>
#include <QScreen>
#include <QStringList>
#include <QTableWidget>
#include <QVBoxLayout>
#include <QVector>

namespace {

// The table displays "Enter" where QKeySequence/config use "Return";
// normalise both sides before comparing so the two spellings of the same
// key are recognised as duplicates.
QKeySequence normalizedShortcut(const QString& shortcut)
{
    QString text = shortcut.trimmed();
    text.replace(QStringLiteral("Enter"), QStringLiteral("Return"));
    return QKeySequence(text);
}

bool isGlobalShortcutAction(const QString& shortcutName)
{
    return shortcutName == QStringLiteral("TAKE_SCREENSHOT") ||
           shortcutName == QStringLiteral("SCREENSHOT_HISTORY");
}

} // namespace

ShortcutsWidget::ShortcutsWidget(QWidget* parent)
  : QWidget(parent)
{
    setAttribute(Qt::WA_DeleteOnClose);
    setWindowIcon(QIcon(GlobalValues::iconPath()));
    setWindowTitle(tr("Hot Keys"));

    QRect position = frameGeometry();
    QScreen* screen = QGuiAppCurrentScreen().currentScreen();
    position.moveCenter(screen->availableGeometry().center());
    move(position.topLeft());

    m_layout = new QVBoxLayout(this);
    m_layout->setAlignment(Qt::AlignHCenter | Qt::AlignVCenter);

#if defined(Q_OS_WIN)
    // Screenshot+: no fixed Print Screen hotkey.
#endif

    initInfoTable();
    connect(ConfigHandler::getInstance(),
            &ConfigHandler::fileChanged,
            this,
            &ShortcutsWidget::populateInfoTable);

#if defined(Q_OS_WIN)
    initMsScreenclipCheckbox();
#endif

    show();
}

void ShortcutsWidget::initInfoTable()
{
    m_table = new QTableWidget(this);
    m_table->setToolTip(tr("Available shortcuts in the screen capture mode."));

    m_layout->addWidget(m_table);

    m_table->setColumnCount(2);
    m_table->setSelectionMode(QAbstractItemView::NoSelection);
    m_table->setFocusPolicy(Qt::NoFocus);
    m_table->verticalHeader()->hide();

    // header creation
    QStringList names;
    names << tr("Description") << tr("Key");
    m_table->setHorizontalHeaderLabels(names);
    connect(m_table,
            &QTableWidget::cellClicked,
            this,
            &ShortcutsWidget::onShortcutCellClicked);

    // populate with dynamic data
    populateInfoTable();

    // adjust size
    m_table->horizontalHeader()->setMinimumSectionSize(200);
    m_table->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
    m_table->horizontalHeader()->setSizePolicy(QSizePolicy::Expanding,
                                               QSizePolicy::Expanding);
    m_table->resizeColumnsToContents();
    m_table->resizeRowsToContents();
}

void ShortcutsWidget::populateInfoTable()
{
    loadShortcuts();
    m_table->setRowCount(m_shortcuts.size());

    // add content
    for (int i = 0; i < m_shortcuts.size(); ++i) {
        const auto current_shortcut = m_shortcuts.at(i);
        const auto identifier = current_shortcut.at(0);
        const auto description = current_shortcut.at(1);
        const auto key_sequence = current_shortcut.at(2);
        m_table->setItem(i, 0, new QTableWidgetItem(description));

#if defined(Q_OS_MACOS)
        auto* item = new QTableWidgetItem(nativeOSHotKeyText(key_sequence));
#else
        QTableWidgetItem* item = new QTableWidgetItem(key_sequence);
#endif
        item->setTextAlignment(Qt::AlignCenter);
        m_table->setItem(i, 1, item);

        if (identifier.isEmpty()) {
            QFont font;
            font.setBold(true);
            item->setFont(font);
            item->setFlags(item->flags() ^ Qt::ItemIsEnabled);
            m_table->item(i, 1)->setFont(font);
        }
    }

    // Read-only table items
    for (int x = 0; x < m_table->rowCount(); ++x) {
        for (int y = 0; y < m_table->columnCount(); ++y) {
            QTableWidgetItem* item = m_table->item(x, y);
            item->setFlags(item->flags() ^ Qt::ItemIsEditable);
        }
    }
}

void ShortcutsWidget::onShortcutCellClicked(int row, int col)
{
    if (col != 1) {
        return;
    }
    // Ignore non-changable shortcuts
    if (Qt::ItemIsEnabled !=
        (Qt::ItemIsEnabled & m_table->item(row, col)->flags())) {
        return;
    }

    const QString shortcutName = m_shortcuts.at(row).at(0);
    auto* setShortcutDialog = new SetShortcutDialog(nullptr, shortcutName);
    if (0 == setShortcutDialog->exec()) {
        delete setShortcutDialog;
        return;
    }
    QKeySequence shortcutValue = setShortcutDialog->shortcut();
    delete setShortcutDialog;

    // set no shortcut is Backspace
#if defined(Q_OS_MACOS)
    if (shortcutValue == QKeySequence(Qt::CTRL | Qt::Key_Backspace)) {
        shortcutValue = QKeySequence("");
    }
#else
    if (shortcutValue == QKeySequence(Qt::Key_Backspace)) {
        shortcutValue = QKeySequence("");
    }
#endif
    const QString newShortcut = shortcutValue.toString();

    // Refresh the effective table (defaults included) before checking:
    // ConfigHandler::setShortcut() only sees explicitly stored keys, so
    // without this a new key could silently shadow another action's
    // default (or a local key could shadow the global capture key).
    loadShortcuts();
    if (row >= m_shortcuts.size()) {
        populateInfoTable();
        return;
    }
    if (normalizedShortcut(newShortcut) ==
        normalizedShortcut(m_shortcuts.at(row).at(2))) {
        return; // unchanged
    }

    // Global hotkeys must not swallow ordinary typing system-wide.
    if (isGlobalShortcutAction(shortcutName) && !newShortcut.isEmpty()) {
        const GlobalShortcutError error = validateGlobalShortcut(newShortcut);
        if (error != GlobalShortcutError::None) {
            QString reason;
            switch (error) {
                case GlobalShortcutError::NeedsModifier:
                    reason = tr("Phím toàn cục phải có Ctrl, Alt hoặc Meta "
                                "(riêng F1–F12 được đứng một mình); không "
                                "dùng được một phím chữ/số đơn lẻ như "
                                "\"%1\", và Shift một mình cũng chưa đủ.")
                               .arg(newShortcut);
                    break;
                case GlobalShortcutError::MultipleChords:
                    reason = tr("Phím toàn cục chỉ gồm một tổ hợp phím, "
                                "không dùng được chuỗi nhiều tổ hợp \"%1\".")
                               .arg(newShortcut);
                    break;
                case GlobalShortcutError::InvalidKey:
                case GlobalShortcutError::None:
                    reason = tr("\"%1\" không phải một tổ hợp phím hợp lệ.")
                               .arg(newShortcut);
                    break;
            }
            QMessageBox::warning(
              this,
              tr("Screenshot+ — phím tắt không hợp lệ"),
              reason + tr("\n\nPhím cũ được giữ nguyên."));
            return;
        }
    }

    // Duplicate check against the whole effective table, defaults
    // included, naming the action that already owns the key.
    if (!newShortcut.isEmpty()) {
        const QKeySequence wanted = normalizedShortcut(newShortcut);
        for (int i = 0; i < m_shortcuts.size(); ++i) {
            if (i == row) {
                continue;
            }
            const QString existing = m_shortcuts.at(i).at(2);
            if (existing.isEmpty() ||
                normalizedShortcut(existing) != wanted) {
                continue;
            }
            const QString otherName = m_shortcuts.at(i).at(0);
            const QString otherDescription = m_shortcuts.at(i).at(1);
            QMessageBox::warning(
              this,
              tr("Screenshot+ — phím tắt bị trùng"),
              tr("Phím %1 đã được dùng cho \"%2\"%3 nên không lưu được. "
                 "Hãy đổi phím của \"%2\" trước, hoặc chọn phím khác.")
                .arg(newShortcut,
                     otherDescription,
                     otherName.isEmpty()
                       ? QString()
                       : tr(" (%1)").arg(otherName)));
            return;
        }
    }

    if (!m_config.setShortcut(shortcutName, newShortcut)) {
        QMessageBox::warning(
          this,
          tr("Screenshot+ — không lưu được phím tắt"),
          tr("Không lưu được phím %1 cho \"%2\" (phím dành riêng, trùng "
             "phím đã lưu, hoặc file cấu hình đang lỗi). Phím cũ được giữ "
             "nguyên.")
            .arg(newShortcut.isEmpty() ? tr("(trống)") : newShortcut,
                 m_shortcuts.at(row).at(1)));
        populateInfoTable();
        return;
    }
    populateInfoTable();
#if defined(Q_OS_WIN)
    if (isGlobalShortcutAction(shortcutName)) {
        // Apply immediately (unregister old -> set -> register per the
        // hotkey conflict guard) instead of waiting for the config file watcher;
        // failures are reported by Flameshot itself.
        Flameshot::instance()->evaluateGlobalHotkey();
    }
#endif
}

void ShortcutsWidget::loadShortcuts()
{
    m_shortcuts.clear();
    auto buttonTypes = CaptureToolButton::getIterableButtonTypes();

    // get shortcuts names from capture buttons
    for (const CaptureTool::Type& t : buttonTypes) {
        CaptureTool* tool = ToolFactory().CreateTool(t);
        QString shortcutName = QVariant::fromValue(t).toString();
        appendShortcut(shortcutName, tool->description());
        if (shortcutName == "TYPE_COPY") {
            if (m_config.copyOnDoubleClick()) {
                m_shortcuts << (QStringList() << "" << tool->description()
                                              << tr("Left Double-click"));
            }
        }
        delete tool;
    }

    // additional tools that don't have their own buttons
    appendShortcut("TYPE_TOGGLE_PANEL", tr("Toggle side panel"));
    appendShortcut("TYPE_GRAB_COLOR", tr("Grab a color from the screen"));
    appendShortcut("TYPE_RESIZE_LEFT", tr("Resize selection left 1px"));
    appendShortcut("TYPE_RESIZE_RIGHT", tr("Resize selection right 1px"));
    appendShortcut("TYPE_RESIZE_UP", tr("Resize selection up 1px"));
    appendShortcut("TYPE_RESIZE_DOWN", tr("Resize selection down 1px"));
    appendShortcut("TYPE_SYM_RESIZE_LEFT",
                   tr("Symmetrically decrease width by 2px"));
    appendShortcut("TYPE_SYM_RESIZE_RIGHT",
                   tr("Symmetrically increase width by 2px"));
    appendShortcut("TYPE_SYM_RESIZE_UP",
                   tr("Symmetrically increase height by 2px"));
    appendShortcut("TYPE_SYM_RESIZE_DOWN",
                   tr("Symmetrically decrease height by 2px"));
    appendShortcut("TYPE_SELECT_ALL", tr("Select entire screen"));
    appendShortcut("TYPE_MOVE_LEFT", tr("Move selection left 1px"));
    appendShortcut("TYPE_MOVE_RIGHT", tr("Move selection right 1px"));
    appendShortcut("TYPE_MOVE_UP", tr("Move selection up 1px"));
    appendShortcut("TYPE_MOVE_DOWN", tr("Move selection down 1px"));
    appendShortcut("TYPE_COMMIT_CURRENT_TOOL", tr("Commit text in text area"));
    appendShortcut("TYPE_DELETE_CURRENT_TOOL",
                   tr("Delete selected drawn object"));
    appendShortcut("TYPE_CANCEL", tr("Cancel current selection"));
    appendShortcut("TYPE_CLOSE_ACTIVE_PIN_WINDOW",
                   tr("Close Active Pinned Window"));
    // non-editable shortcuts have an empty shortcut name

    m_shortcuts << (QStringList() << "" << QObject::tr("Quit capture")
                                  << QKeySequence(Qt::Key_Escape).toString());

    // Global hotkeys
#if defined(Q_OS_MACOS)
    appendShortcut("TAKE_SCREENSHOT", tr("Capture screen"));
#elif defined(Q_OS_WIN)
    appendShortcut("TAKE_SCREENSHOT", tr("Capture screen"));
#else
    // TODO - Linux doesn't support global shortcuts for (XServer and Wayland),
    // possibly it will be solved in the QHotKey library later. So it is
    // disabled for now.
#endif
    m_shortcuts << (QStringList()
                    << "" << QObject::tr("Show color picker") << "Right Click");
    m_shortcuts << (QStringList() << "" << QObject::tr("Change the tool's size")
                                  << "Mouse Wheel");
}

void ShortcutsWidget::appendShortcut(const QString& shortcutName,
                                     const QString& description)
{
    QString shortcut = ConfigHandler().shortcut(shortcutName);
    m_shortcuts << (QStringList()
                    << shortcutName
                    << QObject::tr(description.toStdString().c_str())
                    << shortcut.replace("Return", "Enter"));
}

#if defined(Q_OS_MACOS)
const QString& ShortcutsWidget::nativeOSHotKeyText(const QString& text)
{
    m_res = text;
    m_res.replace("Ctrl+", "⌘");
    m_res.replace("Alt+", "⌥");
    m_res.replace("Meta+", "⌃");
    m_res.replace("Shift+", "⇧");
    return m_res;
}
#endif

#if defined(Q_OS_WIN)
void ShortcutsWidget::initMsScreenclipCheckbox()
{
    m_registerMsScreenclip =
      new QCheckBox(tr("Register Screenshot+ as MS-SCREENCLIP application "
                       "(administrator privileges required)"),
                    this);
    m_registerMsScreenclip->setToolTip(
      tr("After registering, you can select Screenshot+ as the default "
         "screenshot application in Windows Settings."));
    m_registerMsScreenclip->setChecked(isMsScreenclipRegistered());
    m_layout->addWidget(m_registerMsScreenclip);

    connect(
      m_registerMsScreenclip, &QCheckBox::clicked, this, [this](bool checked) {
          if (checked) {
              if (!registerMsScreenclip()) {
                  QMessageBox::warning(
                    this,
                    "Screenshot+",
                    tr("The registry could not be changed!") + "\n" +
                      tr("You may start Screenshot+ as administrator ONCE and "
                         "try again!"));
                  m_registerMsScreenclip->setChecked(false);
              }
          } else {
              if (!unregisterMsScreenclip()) {
                  QMessageBox::warning(
                    this,
                    "Screenshot+",
                    tr("The registry could not be changed!") + "\n" +
                      tr("You may start Screenshot+ as administrator ONCE and "
                         "try again!"));
                  m_registerMsScreenclip->setChecked(true);
              }
          }
      });
}

bool ShortcutsWidget::isMsScreenclipRegistered()
{
    QSettings URLAssociations(
      "HKEY_LOCAL_MACHINE\\SOFTWARE\\ScreenshotPlus\\Capabilities\\URLAssociations",
      QSettings::NativeFormat);
    QString value = URLAssociations.value("ms-screenclip", "").toString();
    if (value.toLower() != "screenshotplus")
        return false;

    QSettings RegisteredApplications(
      "HKEY_LOCAL_MACHINE\\SOFTWARE\\RegisteredApplications",
      QSettings::NativeFormat);
    value = RegisteredApplications.value("ScreenshotPlus", "").toString();
    if (value.toLower() !=
        QString("SOFTWARE\\ScreenshotPlus\\Capabilities").toLower())
        return false;

    QSettings FlameshotShellCmd(
      "HKEY_CURRENT_USER\\Software\\Classes\\ScreenshotPlus\\Shell\\Open\\command",
      QSettings::NativeFormat);
    value = FlameshotShellCmd.value(".").toString();
    if (value.toLower() != QString("\"" +
                                   QDir::toNativeSeparators(
                                     QCoreApplication::applicationFilePath()) +
                                   "\" gui")
                             .toLower())
        return false;

    return true; // All registry entries found
}

bool ShortcutsWidget::registerMsScreenclip()
{
    QSettings URLAssociations(
      "HKEY_LOCAL_MACHINE\\SOFTWARE\\ScreenshotPlus\\Capabilities\\URLAssociations",
      QSettings::NativeFormat);
    URLAssociations.setValue("ms-screenclip", "ScreenshotPlus");
    URLAssociations.sync();
    if (QSettings::AccessError == URLAssociations.status()) {
        return false;
    }

    QSettings RegisteredApplications(
      "HKEY_LOCAL_MACHINE\\SOFTWARE\\RegisteredApplications",
      QSettings::NativeFormat);
    RegisteredApplications.setValue("ScreenshotPlus",
                                    "SOFTWARE\\ScreenshotPlus\\Capabilities");
    RegisteredApplications.sync();
    if (QSettings::AccessError == RegisteredApplications.status()) {
        return false;
    }

    QSettings FlameshotShellCmd(
      "HKEY_CURRENT_USER\\Software\\Classes\\ScreenshotPlus\\Shell\\Open\\command",
      QSettings::NativeFormat);
    FlameshotShellCmd.setValue(
      ".",
      "\"" + QDir::toNativeSeparators(QCoreApplication::applicationFilePath()) +
        "\" gui");
    FlameshotShellCmd.sync();
    if (QSettings::AccessError == FlameshotShellCmd.status()) {
        return false;
    }

    return isMsScreenclipRegistered();
}

bool ShortcutsWidget::unregisterMsScreenclip()
{
    QSettings FlameshotShellCmd("HKEY_CURRENT_USER\\Software\\Classes",
                                QSettings::NativeFormat);
    FlameshotShellCmd.remove("ScreenshotPlus");
    FlameshotShellCmd.sync();
    if (QSettings::AccessError == FlameshotShellCmd.status()) {
        return false;
    }

    QSettings RegisteredApplications(
      "HKEY_LOCAL_MACHINE\\SOFTWARE\\RegisteredApplications",
      QSettings::NativeFormat);
    RegisteredApplications.remove("ScreenshotPlus");
    RegisteredApplications.sync();
    if (QSettings::AccessError == RegisteredApplications.status()) {
        return false;
    }

    QSettings URLAssociations(
      "HKEY_LOCAL_MACHINE\\SOFTWARE\\ScreenshotPlus\\Capabilities\\URLAssociations",
      QSettings::NativeFormat);
    URLAssociations.remove("ms-screenclip");
    URLAssociations.sync();
    if (QSettings::AccessError == URLAssociations.status()) {
        return false;
    }

    return !isMsScreenclipRegistered();
}

#endif
