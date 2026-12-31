// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2017-2019 Alejandro Sirgo Rica & Contributors

#include "confighandler.h"
#include "tools/capturetool.h"
#include "utils/abstractlogger.h"
#include "utils/portableconfig.h"
#include "utils/shortcuttext.h"
#include "utils/valuehandler.h"

#include <QCoreApplication>
#include <QDebug>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFileSystemWatcher>
#include <QKeySequence>
#include <QMap>
#include <QSet>
#include <QSharedPointer>
#include <QStandardPaths>
#include <QVector>
#include <stdexcept>

#if defined(Q_OS_MACOS)
#include <QProcess>
#endif

// HELPER FUNCTIONS

namespace {

// Screenshot+: resolve once per process where the config file lives.
// Portable (beside the exe) wins when portable.ini / screenshot-plus.ini
// is present and the folder is writable; the portable build ships the
// marker, and deleting both files opts back into per-user settings.
// Otherwise the per-user location (AppData on Windows) is used exactly
// as before, so the installer build does not change behaviour.
struct ResolvedConfig
{
    QString filePath;
    bool portable = false;
};

const ResolvedConfig& resolvedConfig()
{
    static const ResolvedConfig resolved = [] {
        ResolvedConfig result;
        const QString portablePath = PortableConfig::configFilePath(
          QCoreApplication::applicationDirPath());
        if (!portablePath.isEmpty()) {
            result.filePath = portablePath;
            result.portable = true;
            return result;
        }
        QString organization = QCoreApplication::organizationName();
        QString application = QCoreApplication::applicationName();
        if (organization.isEmpty()) {
            organization = QStringLiteral("ScreenshotPlus");
        }
        if (application.isEmpty()) {
            application = QStringLiteral("ScreenshotPlus");
        }
        result.filePath =
          QSettings(QSettings::IniFormat, QSettings::UserScope, organization,
                    application)
            .fileName();
        return result;
    }();
    return resolved;
}

QString defaultSavePath()
{
    ExistingDir handler;
    ValueHandler* base = &handler;
    return base->fallback().toString();
}

// Portable config travels with the exe (USB/shared folder): it must
// stay readable on the next machine/account, i.e. 0644, not the
// 0600 a fresh QSettings/QSaveFile write or a strict umask leaves.
// Per-user configs keep their private permissions untouched.
void ensurePortableConfigPermissions()
{
    const ResolvedConfig& resolved = resolvedConfig();
    if (!resolved.portable) {
        return;
    }
    QFile::setPermissions(resolved.filePath,
                          QFileDevice::ReadOwner | QFileDevice::WriteOwner |
                            QFileDevice::ReadUser | QFileDevice::WriteUser |
                            QFileDevice::ReadGroup |
                            QFileDevice::ReadOther);
}

} // namespace

bool verifyLaunchFile()
{
#if defined(Q_OS_UNIX)
    const QString autostartDir = QStandardPaths::locate(
      QStandardPaths::GenericConfigLocation,
      "autostart/",
      QStandardPaths::LocateDirectory);
    bool res = QFile(autostartDir + "ScreenshotPlus.desktop").exists() ||
               QFile(autostartDir + "Flameshot.desktop").exists();
#elif defined(Q_OS_WIN)
    QSettings bootUpSettings(
      "HKEY_CURRENT_USER\\SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Run",
      QSettings::NativeFormat);
    const QString appPath =
      QDir::toNativeSeparators(QCoreApplication::applicationFilePath());
    auto registeredForThisExe = [&bootUpSettings, &appPath](const char* name) {
        QString value = bootUpSettings.value(name).toString().trimmed();
        if (value.startsWith('"') && value.endsWith('"') && value.size() > 1) {
            value = value.mid(1, value.size() - 2);
        }
        return QString::compare(QDir::toNativeSeparators(value), appPath,
                                Qt::CaseInsensitive) == 0;
    };
    bool res = registeredForThisExe("ScreenshotPlus") ||
               registeredForThisExe("Flameshot");
#endif
    return res;
}

// VALUE HANDLING

/**
 * Use this to declare a setting with a type that is either unrecognized by
 * QVariant or if you need to place additional constraints on its value.
 * @param KEY Name of the setting as in the config file
 *            (a C-style string literal)
 * @param TYPE An instance of a `ValueHandler` derivative. This must be
 *             specified in the form of a constructor, or the macro will
 *             misbehave.
 */
#define OPTION(KEY, TYPE)                                                      \
    { QStringLiteral(KEY), QSharedPointer<ValueHandler>(new TYPE) }

#define SHORTCUT(NAME, DEFAULT_VALUE)                                          \
    { QStringLiteral(NAME),                                                    \
      QSharedPointer<KeySequence>(                                             \
        new KeySequence(QKeySequence(QLatin1String(DEFAULT_VALUE)))) }

/**
 * This map contains all the information that is needed to parse, verify and
 * preprocess each configuration option in the General section.
 * NOTE: Please keep it well structured
 */
// clang-format off
static QMap<class QString, QSharedPointer<ValueHandler>>
        recognizedGeneralOptions = {
//         KEY                            TYPE                 DEFAULT_VALUE
    OPTION("showHelp"                    ,Bool               ( true          )),
    OPTION("showSidePanelButton"         ,Bool               ( true          )),
    OPTION("showDesktopNotification"     ,Bool               ( true          )),
    OPTION("showAbortNotification"       ,Bool               ( true          )),
    OPTION("disabledTrayIcon"            ,Bool               ( false         )),
    // Legacy upload/history keys: recognized so old configs do not
    // trip the unrecognized-setting check; no consumer remains and
    // uploadClientSecret is stripped on config export.
    OPTION("historyConfirmationToDelete" ,Bool               ( true          )),
    // Recognized even when the update checker is compiled out, so a
    // legacy config carrying checkForUpdates is not a config error.
    OPTION("checkForUpdates"             ,Bool               ( true          )),
    OPTION("allowMultipleGuiInstances"   ,Bool               ( false         )),
    OPTION("showMagnifier"               ,Bool               ( true          )),
    OPTION("squareMagnifier"             ,Bool               ( false         )),
    OPTION("autoCloseIdleDaemon"         ,Bool               ( false         )),
    OPTION("startupLaunch"               ,Bool               ( false         )),
    OPTION("showStartupLaunchMessage"    ,Bool               ( true          )),
    OPTION("showQuitPrompt"              ,Bool               ( false         )),
    OPTION("copyURLAfterUpload"          ,Bool               ( true          )),
    OPTION("copyAndCloseAfterUpload"     ,Bool               ( true          )),
    OPTION("copyPathAfterSave"           ,Bool               ( false         )),
    OPTION("antialiasingPinZoom"         ,Bool               ( true          )),
    OPTION("useJpgForClipboard"          ,Bool               ( false         )),
    // Platform-specific keys are recognized on every platform so a
    // config carried across OSes is not an error; only the owning
    // platform reads them.
    OPTION("useNativeFullscreen"         ,Bool               ( false         )),
    OPTION("uploadWithoutConfirmation"   ,Bool               ( false         )),
    OPTION("saveAfterCopy"               ,Bool               ( false         )),
    OPTION("savePath"                    ,ExistingDir        (               )),
    OPTION("savePathFixed"               ,Bool               ( false         )),
    OPTION("saveAsFileExtension"         ,SaveFileExtension  (               )),
    OPTION("saveLastRegion"              ,Bool               ( false         )),
    OPTION("uploadHistoryMax"            ,LowerBoundedInt    ( 0, 25         )),
    OPTION("undoLimit"                   ,BoundedInt         ( 0, 999, 100   )),
    // Interface tab
    OPTION("uiLanguage"                  ,String             ( "vi"          )),
    OPTION("uiColor"                     ,Color              ( {0, 104, 255} )), // accent blue #0068FF
    OPTION("contrastUiColor"             ,Color              ( {0, 82, 204}  )), // darker accent blue
    OPTION("contrastOpacity"             ,BoundedInt         ( 0, 255, 80    )),
    OPTION("buttons"                     ,ButtonList         ( {}            )),
    OPTION("copySaveButtonMigrated"      ,Bool               ( false         )),
    OPTION("minimalButtonsMigrated"      ,Bool               ( false         )),
    // Filename Editor tab
    OPTION("filenamePattern"             ,FilenamePattern    ( {}            )),
    // Others
    // drawThickness shared by Pencil, Line, Arrow, Rectangular Selection, Circle
    OPTION("drawThickness"               ,LowerBoundedInt    ( 1, 3          )),
    OPTION("drawFontSize"                ,LowerBoundedInt    ( 1, 8          )),
    OPTION("drawCircleCounterSize"       ,LowerBoundedInt    ( 1, 1          )),
    OPTION("drawCircleCounterOutline"    ,Bool               ( true          )),
    OPTION("drawPixelateSize"            ,LowerBoundedInt    ( 1, 2          )),
    OPTION("drawRectangleSize"           ,LowerBoundedInt    ( 1, 1          )),
    OPTION("drawMarkerSize"              ,LowerBoundedInt    ( 1, 5          )),
    OPTION("drawColor"                   ,Color              ( {255, 46, 31} )),
    OPTION("userColors"                  ,UserColors         ( 3, 17         )),
    OPTION("ignoreUpdateToVersion"       ,String             ( ""            )),
    OPTION("keepOpenAppLauncher"         ,Bool               ( false         )),
    OPTION("fontFamily"                  ,String             ( ""            )),
    // PREDEFINED_COLOR_PALETTE_LARGE is defined in src/CMakeList.txt file and can be overwritten in GitHub actions
    OPTION("predefinedColorPaletteLarge", Bool               ( PREDEFINED_COLOR_PALETTE_LARGE )),
    // NOTE: If another tool size is added besides drawThickness and
    // drawFontSize, remember to update ConfigHandler::toolSize
    OPTION("copyOnDoubleClick"           ,Bool               ( false         )),
    OPTION("uploadClientSecret"          ,String             ( ""            )),
    OPTION("showSelectionGeometry"       , BoundedInt        ( 0, 5, 4       )),
    OPTION("showSelectionGeometryHideTime", LowerBoundedInt  ( 0, 3000       )),
    OPTION("jpegQuality"                 , BoundedInt        ( 0,100,75      )),
    OPTION("reverseArrow"                ,Bool               ( false         )),
    OPTION("arrowStyle"                  ,BoundedInt         ( 0, 1, 0       )),
    OPTION("insecurePixelate"            ,Bool               ( false         )),
    // Not visible on settings dialog
    OPTION("ignorePrntScrForcesSnipping" ,Bool               ( false         )),
    // Auto-select the monitor under the cursor instead of showing
    // the monitor selection UI. Not supported on Wayland.
    OPTION("captureActiveMonitor"         ,Bool               ( false         )),
    // 0 = pick a monitor first, 1 = start on the monitor under the cursor and
    // follow it until editing begins. Defaults to 1.
    OPTION("monitorSelectionMode"         ,BoundedInt         ( 0, 1, 1       )),
    // Bypass freedesktop portal and use Qt's native X11
    // screenshot method. Intended for WMs without xdg-desktop-portal.
    OPTION("useX11LegacyScreenshot"      ,Bool               ( false         )),
};

static QMap<QString, QSharedPointer<KeySequence>> recognizedShortcuts = {
//           NAME                           DEFAULT_SHORTCUT
    SHORTCUT("TYPE_PENCIL"              ,   "P"                     ),
    SHORTCUT("TYPE_DRAWER"              ,   "D"                     ),
    SHORTCUT("TYPE_ARROW"               ,   "A"                     ),
    SHORTCUT("TYPE_SELECTION"           ,   "S"                     ),
    SHORTCUT("TYPE_RECTANGLE"           ,   "R"                     ),
    SHORTCUT("TYPE_CIRCLE"              ,   "C"                     ),
    SHORTCUT("TYPE_MARKER"              ,   "M"                     ),
    SHORTCUT("TYPE_MOVESELECTION"       ,   "Ctrl+M"                ),
    SHORTCUT("TYPE_UNDO"                ,   "Ctrl+Z"                ),
    SHORTCUT("TYPE_COPY"                ,   "Ctrl+C"                ),
    SHORTCUT("TYPE_SAVE"                ,   "Ctrl+S"                ),
    SHORTCUT("TYPE_ACCEPT"              ,   "Return"                ),
    SHORTCUT("TYPE_COPYSAVE"            ,   "Ctrl+Shift+S"          ),
    SHORTCUT("TYPE_EXIT"                ,   "Ctrl+Q"                ),
    SHORTCUT("TYPE_CANCEL"              ,   "Ctrl+Backspace"        ),
    SHORTCUT("TYPE_OPEN_APP"            ,   "Ctrl+O"                ),
    SHORTCUT("TYPE_PIXELATE"            ,   "B"                     ),
    SHORTCUT("TYPE_INVERT"              ,   "I"                     ),
    SHORTCUT("TYPE_REDO"                ,   "Ctrl+Shift+Z"          ),
    SHORTCUT("TYPE_TEXT"                ,   "T"                     ),
    SHORTCUT("TYPE_TOGGLE_PANEL"        ,   "Space"                 ),
    SHORTCUT("TYPE_GRAB_COLOR"          ,   "G"                     ),
    SHORTCUT("TYPE_RESIZE_LEFT"         ,   "Shift+Left"            ),
    SHORTCUT("TYPE_RESIZE_RIGHT"        ,   "Shift+Right"           ),
    SHORTCUT("TYPE_RESIZE_UP"           ,   "Shift+Up"              ),
    SHORTCUT("TYPE_RESIZE_DOWN"         ,   "Shift+Down"            ),
    SHORTCUT("TYPE_SYM_RESIZE_LEFT"     ,   "Ctrl+Shift+Left"       ),
    SHORTCUT("TYPE_SYM_RESIZE_RIGHT"    ,   "Ctrl+Shift+Right"      ),
    SHORTCUT("TYPE_SYM_RESIZE_UP"       ,   "Ctrl+Shift+Up"         ),
    SHORTCUT("TYPE_SYM_RESIZE_DOWN"     ,   "Ctrl+Shift+Down"       ),
    SHORTCUT("TYPE_SELECT_ALL"          ,   "Ctrl+A"                ),
    SHORTCUT("TYPE_MOVE_LEFT"           ,   "Left"                  ),
    SHORTCUT("TYPE_MOVE_RIGHT"          ,   "Right"                 ),
    SHORTCUT("TYPE_MOVE_UP"             ,   "Up"                    ),
    SHORTCUT("TYPE_MOVE_DOWN"           ,   "Down"                  ),
    SHORTCUT("TYPE_COMMIT_CURRENT_TOOL" ,   "Ctrl+Return"           ),
#if defined(Q_OS_WIN)
    SHORTCUT("TAKE_SCREENSHOT"          ,   "Ctrl+Alt+S"            ),
#elif defined(Q_OS_MACOS)
    SHORTCUT("TAKE_SCREENSHOT"          ,   "Ctrl+Shift+X"          ),
#else
    // Recognized on Linux too (config carried across OSes), but no
    // global hotkey consumer there, so no default.
    SHORTCUT("TAKE_SCREENSHOT"          ,                           ),
#endif
#if defined(Q_OS_MACOS)
    SHORTCUT("TYPE_DELETE_CURRENT_TOOL" ,   "Backspace"             ),
#else
    SHORTCUT("TYPE_DELETE_CURRENT_TOOL" ,   "Delete"                ),
#endif
    // Legacy only: history/upload UI is gone; recognized on every
    // platform so an old config is not an error. Empty defaults, no
    // consumer, not shown in Settings, and excluded from conflict
    // checks (see isLegacyShortcut) so a stored TYPE_IMAGEUPLOADER=
    // Return can never steal TYPE_ACCEPT's Return.
    SHORTCUT("SCREENSHOT_HISTORY"       ,                           ),
    SHORTCUT("TYPE_IMAGEUPLOADER"       ,                           ),
    SHORTCUT("TYPE_PIN"                 ,                           ),
    SHORTCUT("TYPE_SIZEINCREASE"        ,                           ),
    SHORTCUT("TYPE_SIZEDECREASE"        ,                           ),
    SHORTCUT("TYPE_CIRCLECOUNT"         ,                           ),
    SHORTCUT("TYPE_CLOSE_ACTIVE_PIN_WINDOW"      ,   "Ctrl+Q"                ),
};
// clang-format on

// CLASS CONFIGHANDLER

bool ConfigHandler::portableMode()
{
    return resolvedConfig().portable;
}

QString ConfigHandler::resolvedConfigFilePath()
{
    return resolvedConfig().filePath;
}

ConfigHandler::ConfigHandler()
  : m_settings(resolvedConfigFilePath(), QSettings::IniFormat)
{
    static bool firstInitialization = true;
    if (firstInitialization) {
        // check for error every time the file changes
        m_configWatcher.reset(new QFileSystemWatcher());
        ensureFileWatched();
        QObject::connect(m_configWatcher.data(),
                         &QFileSystemWatcher::fileChanged,
                         this,
                         [this](const QString& fileName) {
                             emit getInstance() -> fileChanged();

                             if (QFile(fileName).exists()) {
                                 m_configWatcher->addPath(fileName);
                             }
                             if (m_skipNextErrorCheck) {
                                 m_skipNextErrorCheck = false;
                                 return;
                             }
                             ConfigHandler().checkAndHandleError();
                             if (!QFile(fileName).exists()) {
                                 // File watcher stops watching a deleted file.
                                 // Next time the config is accessed, force it
                                 // to check for errors (and watch again).
                                 m_errorCheckPending = true;
                             }
                         });
    }
    firstInitialization = false;
}

/// Serves as an object to which slots can be connected.
ConfigHandler* ConfigHandler::getInstance()
{
    static ConfigHandler config;
    return &config;
}

// SPECIAL CASES

bool ConfigHandler::startupLaunch()
{
    // Screenshot+ portable: autostart is a per-machine choice stored in
    // that machine's registry, never carried in the portable config to
    // the next PC.
    if (portableMode()) {
        return verifyLaunchFile();
    }
    bool res = value(QStringLiteral("startupLaunch")).toBool();
    if (res != verifyLaunchFile()) {
        setStartupLaunch(res);
    }
    return res;
}

void ConfigHandler::setStartupLaunch(const bool start)
{
    if (!portableMode() &&
        start != value(QStringLiteral("startupLaunch")).toBool()) {
        setValue(QStringLiteral("startupLaunch"), start);
    }
    // Always (re)apply the OS registration: the portable folder may have
    // moved to another drive letter or machine since it was enabled.
#if defined(Q_OS_MACOS)
    /* TODO - there should be more correct way via API, but didn't find it
     without extra dependencies, there should be something like that:
     https://stackoverflow.com/questions/3358410/programmatically-run-at-startup-on-mac-os-x
     But files with this features differs on different MacOS versions and it
     doesn't work not on a BigSur at lease.
     */
    QProcess process;
    if (start) {
        process.start("osascript",
                      QStringList()
                        << "-e"
                        << "tell application \"System Events\" to make login "
                           "item at end with properties {name: "
                           "\"Screenshot+\",path:\"/Applications/"
                           "Screenshot+.app\", hidden:false}");
    } else {
        process.start("osascript",
                      QStringList() << "-e"
                                    << "tell application \"System Events\" to "
                                       "delete login item \"Screenshot+\"");
    }
    if (!process.waitForFinished()) {
        qWarning() << "Login items is changed. " << process.errorString();
    } else {
        qWarning() << "Unable to change login items, error:"
                   << process.readAll();
    }
#elif defined(Q_OS_UNIX)
    QString path =
      QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) +
      "/autostart/";
    QDir autostartDir(path);
    if (!autostartDir.exists()) {
        autostartDir.mkpath(".");
    }

    QFile file(path + "ScreenshotPlus.desktop");
    QFile legacyFile(path + "Flameshot.desktop");
    if (start) {
        if (file.open(QIODevice::WriteOnly)) {
            QByteArray data(
              "[Desktop Entry]\nName=Screenshot+\n"
              "Icon=org.screenshotplus.ScreenshotPlus"
              "\nExec=screenshot-plus\nTerminal=false\nType=Application"
              "\nX-GNOME-Autostart-enabled=true\n");
            file.write(data);
        }
        // One autostart entry only: drop the legacy-named file.
        legacyFile.remove();
    } else {
        file.remove();
        legacyFile.remove();
    }
#elif defined(Q_OS_WIN)
    QSettings bootUpSettings(
      "HKEY_CURRENT_USER\\SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Run",
      QSettings::NativeFormat);
    QSettings bootUpPath(
      "HKEY_CURRENT_USER\\SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\App "
      "Paths",
      QSettings::NativeFormat);
    const QString appPath =
      QDir::toNativeSeparators(QCoreApplication::applicationFilePath());
    const QString appDir =
      QDir::toNativeSeparators(QCoreApplication::applicationDirPath());
    auto unquote = [](QString value) {
        value = value.trimmed();
        if (value.startsWith('"') && value.endsWith('"') && value.size() > 1) {
            value = value.mid(1, value.size() - 2);
        }
        return QDir::toNativeSeparators(value.trimmed());
    };
    auto samePath = [](const QString& a, const QString& b) {
        return QString::compare(a, b, Qt::CaseInsensitive) == 0;
    };
    // Clean only entries that are ours or clearly dead: a legacy
    // "Flameshot" Run entry pointing at this exe, or at a missing
    // flameshot.exe/ScreenshotPlus.exe. A real Flameshot install
    // (existing target elsewhere) is never touched.
    auto cleanLegacyRunEntry = [&]() {
        const QString legacy =
          unquote(bootUpSettings.value("Flameshot").toString());
        if (legacy.isEmpty()) {
            return;
        }
        const QString base = QFileInfo(legacy).fileName();
        const bool dead =
          !QFileInfo::exists(legacy) &&
          (base.compare("flameshot.exe", Qt::CaseInsensitive) == 0 ||
           base.compare("ScreenshotPlus.exe", Qt::CaseInsensitive) == 0);
        if (samePath(legacy, appPath) || dead) {
            bootUpSettings.remove("Flameshot");
        }
    };
    auto cleanAppPath = [&](const QString& exeName) {
        bootUpPath.beginGroup(exeName);
        const QString dir = unquote(bootUpPath.value("Path").toString());
        // Ours (same folder) or dead (folder gone): remove. A real
        // Flameshot App Paths entry pointing at its own folder stays.
        if (!dir.isEmpty() &&
            (samePath(dir, appDir) || !QFileInfo::exists(dir))) {
            bootUpPath.remove("");
        }
        bootUpPath.endGroup();
    };
    if (start) {
        // Quote the path: portable folders often contain spaces.
        bootUpSettings.setValue("ScreenshotPlus",
                                QStringLiteral("\"%1\"").arg(appPath));
        cleanLegacyRunEntry();
        bootUpPath.beginGroup("ScreenshotPlus.exe");
        bootUpPath.setValue("Path", appDir);
        bootUpPath.endGroup();
    } else {
        // Only remove our own Run entry if it points at this exe or is
        // dead; another ScreenshotPlus copy elsewhere keeps its entry.
        const QString ours =
          unquote(bootUpSettings.value("ScreenshotPlus").toString());
        if (samePath(ours, appPath) ||
            (!ours.isEmpty() && !QFileInfo::exists(ours))) {
            bootUpSettings.remove("ScreenshotPlus");
        }
        cleanLegacyRunEntry();
        cleanAppPath("ScreenshotPlus.exe");
        cleanAppPath("flameshot.exe");
    }
#endif
}

void ConfigHandler::setAllTheButtons()
{
    // "All" now means the whole Screenshot+ visible set, nothing more.
    setValue(QStringLiteral("buttons"),
             QVariant::fromValue(CaptureToolButton::visibleButtonTypes()));
}

void ConfigHandler::setToolSize(CaptureTool::Type toolType, int size)
{
    if (toolType == CaptureTool::NONE ||
        toolType == CaptureTool::TYPE_MOVESELECTION) {
        return; // no drawing tool: never write into a size bucket
    }
    size = qBound(1, size, toolType == CaptureTool::TYPE_PIXELATE ? 8 : 30);
    if (toolType == CaptureTool::TYPE_TEXT) {
        setDrawFontSize(size);
    } else if (toolType == CaptureTool::TYPE_RECTANGLE) {
        setDrawRectangleSize(size);
    } else if (toolType == CaptureTool::TYPE_MARKER) {
        setDrawMarkerSize(size);
    } else if (toolType == CaptureTool::TYPE_PIXELATE) {
        setDrawPixelateSize(size);
    } else if (toolType == CaptureTool::TYPE_CIRCLECOUNT) {
        setDrawCircleCounterSize(size);
    } else {
        // All other tools share the same size bucket.
        setDrawThickness(size);
    }
}

int ConfigHandler::toolSize(CaptureTool::Type toolType)
{
    int size;
    if (toolType == CaptureTool::TYPE_TEXT) {
        size = drawFontSize();
    } else if (toolType == CaptureTool::TYPE_RECTANGLE) {
        size = drawRectangleSize();
    } else if (toolType == CaptureTool::TYPE_MARKER) {
        size = drawMarkerSize();
    } else if (toolType == CaptureTool::TYPE_PIXELATE) {
        size = drawPixelateSize();
    } else if (toolType == CaptureTool::TYPE_CIRCLECOUNT) {
        size = drawCircleCounterSize();
    } else {
        // All other tools are sharing the same size
        size = drawThickness();
    }
    // Clamp on read: a hand-edited or legacy config must not push the
    // slider/tools outside 1..30 (1..8 for the blur scale). Keep in
    // sync with maxToolSize/maxPixelateSize in sidepanelwidget.h.
    const int maxSize = toolType == CaptureTool::TYPE_PIXELATE ? 8 : 30;
    return qBound(1, size, maxSize);
}

// DEFAULTS

QString ConfigHandler::filenamePatternDefault()
{
    return QStringLiteral("%F_%H-%M");
}

void ConfigHandler::setDefaultSettings()
{
    for (const auto& key : m_settings.allKeys()) {
        if (isShortcut(key)) {
            // Do not reset Shortcuts
            continue;
        }
        m_settings.remove(key);
    }
    m_settings.sync();
    ensurePortableConfigPermissions();
}

QString ConfigHandler::configFilePath() const
{
    return m_settings.fileName();
}

// GENERIC GETTERS AND SETTERS

namespace {
// Shortcuts whose feature was removed. Recognized so old configs
// parse, but they must never participate in conflict detection or
// default-precedence: a legacy TYPE_IMAGEUPLOADER=Return stored in
// the file would otherwise make shortcut("TYPE_ACCEPT") return
// empty and silently kill the accept key.
bool isLegacyShortcut(const QString& actionName)
{
    return actionName == QStringLiteral("SCREENSHOT_HISTORY") ||
           actionName == QStringLiteral("TYPE_IMAGEUPLOADER");
}
} // namespace

bool ConfigHandler::setShortcut(const QString& actionName,
                                const QString& shortcutValue)
{
    // An all-whitespace value disables the shortcut; spaces around
    // '+' are hand-editing noise, never stored.
    const QString shortcut = normalizeShortcutText(shortcutValue);
    qDebug() << actionName;
    static QVector<QKeySequence> reservedShortcuts = {
#if defined(Q_OS_MACOS)
        Qt::CTRL | Qt::Key_Backspace,
        Qt::Key_Escape,
#else
        Qt::Key_Backspace,
        Qt::Key_Escape,
#endif
    };

    if (hasError()) {
        return false;
    }

    bool errorFlag = false;
    bool wrote = false;

    m_settings.beginGroup(CONFIG_GROUP_SHORTCUTS);
    if (shortcut.isEmpty()) {
        // setValue() already syncs and fixes portable permissions.
        setValue(actionName, "");
    } else if (reservedShortcuts.contains(QKeySequence(shortcut))) {
        // do not allow to set reserved shortcuts
        errorFlag = true;
    } else {
        errorFlag = false;
        // Make no difference for Return and Enter keys
        QString newShortcut = KeySequence().value(shortcut).toString();
        for (auto& otherAction : m_settings.allKeys()) {
            if (actionName == otherAction || isLegacyShortcut(otherAction) ||
                isLegacyShortcut(actionName)) {
                continue;
            }
            QString existingShortcut =
              KeySequence().value(m_settings.value(otherAction)).toString();
            if (newShortcut == existingShortcut) {
                errorFlag = true;
                goto done;
            }
        }
        m_settings.setValue(actionName, KeySequence().value(shortcut));
        wrote = true;
    }
done:
    m_settings.endGroup();
    if (wrote) {
        // Write through like setValue(): a deferred sync could
        // leave the file (and an export reading it) on the old
        // shortcut, or resurrect it over a newer write.
        m_skipNextErrorCheck = true;
        m_settings.sync();
        ensurePortableConfigPermissions();
    }
    return !errorFlag;
}

QString ConfigHandler::shortcut(const QString& actionName)
{
    QString setting = CONFIG_GROUP_SHORTCUTS "/" + actionName;
    QString shortcut = value(setting).toString();
    if (!m_settings.contains(setting)) {
        // The action uses a shortcut that is a flameshot default
        // (not set explicitly by user)
        m_settings.beginGroup(CONFIG_GROUP_SHORTCUTS);
        for (auto& otherAction : m_settings.allKeys()) {
            if (isLegacyShortcut(otherAction)) {
                continue;
            }
            if (KeySequence().value(m_settings.value(otherAction)).toString() ==
                shortcut) {
                // We found an explicit shortcut - it will take precedence
                m_settings.endGroup();
                return {};
            }
        }
        m_settings.endGroup();
    }
    return shortcut;
}

void ConfigHandler::migrateLegacyOptions()
{
    bool changed = false;
    // Written straight to QSettings: the public setValue() refuses while
    // the config is in an error state, which a stale key can itself cause.
    auto write = [this, &changed](const QString& key, const QVariant& value) {
        m_skipNextErrorCheck = true;
        m_settings.setValue(key, value);
        changed = true;
    };

    const QString legacy = QStringLiteral("captureActiveMonitor");
    const QString current = QStringLiteral("monitorSelectionMode");

    // captureActiveMonitor became one value of monitorSelectionMode. Note the
    // contains() check: an explicitly written false is a deliberate opt-out
    // and has to survive the new default of 1, whereas an absent key should
    // simply pick up that default.
    if (m_settings.contains(legacy) && !m_settings.contains(current)) {
        const bool followedCursor =
          m_settings.value(legacy).toString() == QLatin1String("true");
        write(current, followedCursor ? 1 : 0);
        m_settings.remove(legacy);
    }

    // Screenshot+ saves PNG only: rewrite a legacy save extension
    // (jpg/jpeg/...) and the JPG-clipboard flag in the file itself, so no
    // later read can resurrect them. SaveFileExtension also maps any
    // leftover value to "png" in memory.
    const QString extensionKey = QStringLiteral("saveAsFileExtension");
    if (m_settings.contains(extensionKey)) {
        QString extension =
          m_settings.value(extensionKey).toString().trimmed().toLower();
        if (extension.startsWith('.')) {
            extension.remove(0, 1);
        }
        if (extension != QLatin1String("png")) {
            write(extensionKey, QStringLiteral("png"));
        }
    }
    const QString jpgClipboardKey = QStringLiteral("useJpgForClipboard");
    if (m_settings.value(jpgClipboardKey).toString() ==
        QLatin1String("true")) {
        write(jpgClipboardKey, false);
    }

    // A legacy "buttons" list predates Copy+Save and would hide its
    // button forever; add TYPE_COPYSAVE once. The marker keeps a later,
    // deliberate removal removed. An absent list already defaults to all
    // buttons, Copy+Save included, so it only needs the marker.
    const QString markerKey = QStringLiteral("copySaveButtonMigrated");
    if (m_settings.value(markerKey).toString() != QLatin1String("true")) {
        const QString buttonsKey = QStringLiteral("buttons");
        if (m_settings.contains(buttonsKey)) {
            const QVariant raw = m_settings.value(buttonsKey);
            QList<int> buttons = raw.value<QList<int>>();
            if (buttons.isEmpty() && !raw.toString().trimmed().isEmpty()) {
                // Ini lists can come back as a comma-separated string.
                for (const QString& part :
                     raw.toString().split(',', Qt::SkipEmptyParts)) {
                    bool ok = false;
                    const int button = part.trimmed().toInt(&ok);
                    if (ok) {
                        buttons.append(button);
                    }
                }
            }
            const int copySave = static_cast<int>(CaptureTool::TYPE_COPYSAVE);
            if (!buttons.contains(copySave)) {
                buttons.append(copySave);
                write(buttonsKey, QVariant::fromValue(buttons));
            }
        }
        write(markerKey, true);
    }

    // Screenshot+ minimal black bars: a legacy "buttons" list naming
    // every Flameshot tool is rewritten once to the visible set
    // (Chữ/Bút/Khung/Che mờ/Hoàn tác + Hủy/Lưu/Copy+Lưu/tick xanh).
    // CaptureWidget also forces this set, so the clutter cannot return
    // even if the file is hand-edited back.
    const QString minimalMarkerKey =
      QStringLiteral("minimalButtonsMigrated");
    if (m_settings.value(minimalMarkerKey).toString() !=
        QLatin1String("true")) {
        QList<int> minimal;
        for (CaptureTool::Type t :
             CaptureToolButton::visibleButtonTypes()) {
            minimal.append(static_cast<int>(t));
        }
        write(QStringLiteral("buttons"), QVariant::fromValue(minimal));
        write(minimalMarkerKey, true);
    }

    // Screenshot+ black-bar theme: a config still holding the exact old
    // Flameshot purple defaults moves to accent blue. Any other value is
    // a deliberate user colour and is left untouched.
    const auto migrateColor = [this, &write](const QString& key,
                                              const QColor& oldDefault,
                                              const QColor& newDefault) {
        if (!m_settings.contains(key)) {
            return;
        }
        const QColor stored(m_settings.value(key).toString().trimmed());
        if (stored.isValid() && stored.rgb() == oldDefault.rgb()) {
            write(key, newDefault.name());
        }
    };
    // Old default draw colour was pure Qt red, which is not one of the
    // 4 palette colours; move it to the palette red so the colour dot
    // and the selected swatch agree.
    migrateColor(QStringLiteral("drawColor"),
                 QColor(255, 0, 0),
                 QColor(255, 46, 31));
    migrateColor(QStringLiteral("drawColor"),
                 QColor(255, 59, 48),
                 QColor(255, 46, 31));
    migrateColor(QStringLiteral("drawColor"),
                 QColor(0, 104, 255),
                 QColor(30, 64, 255));
    migrateColor(QStringLiteral("drawColor"),
                 QColor(52, 199, 89),
                 QColor(121, 215, 15));
    migrateColor(QStringLiteral("uiColor"),
                 QColor(116, 0, 150),
                 QColor(0, 104, 255));
    migrateColor(QStringLiteral("contrastUiColor"),
                 QColor(39, 0, 50),
                 QColor(0, 82, 204));

    // Screenshot+ light dimming: HAI found the old 190/255 black
    // overlay outside the selection too dark to see what was left
    // out. A config still holding that exact old default moves to
    // a light 80/255; any other value is a deliberate choice.
    if (m_settings.contains(QStringLiteral("contrastOpacity")) &&
        m_settings.value(QStringLiteral("contrastOpacity")).toInt() ==
          190) {
        write(QStringLiteral("contrastOpacity"), 80);
    }

    if (changed) {
        m_settings.sync();
        ensurePortableConfigPermissions();
    }
}

void ConfigHandler::setValue(const QString& key, const QVariant& value)
{
    assertKeyRecognized(key);
    if (!hasError()) {
        // don't let the file watcher initiate another error check
        m_skipNextErrorCheck = true;
        if (key == QStringLiteral("savePath")) {
            // Screenshot+: store portable-friendly form (relative inside
            // the portable tree, empty for this machine's Pictures
            // folder) so the config works on the next PC.
            const QString stored = PortableConfig::storableSavePath(
              value.toString(), QCoreApplication::applicationDirPath(),
              defaultSavePath(), portableMode());
            if (stored.isEmpty()) {
                m_settings.remove(key);
            } else {
                m_settings.setValue(key, stored);
            }
        } else {
            auto val = valueHandler(key)->representation(value);
            m_settings.setValue(key, val);
        }
        // Write through immediately (savePath included): several
        // ConfigHandler instances share the one ini file, and a
        // deferred sync from a stale instance could resurrect old
        // values (e.g. drawColor) over a newer choice. Export
        // reads the file directly, so it must never see a stale
        // copy either.
        m_settings.sync();
        ensurePortableConfigPermissions();
    }
}

QVariant ConfigHandler::value(const QString& key) const
{
    assertKeyRecognized(key);

    if (key == QStringLiteral("savePath")) {
        // Screenshot+: a savePath written on another machine (missing
        // absolute folder, relative portable folder, or empty) must
        // resolve against this machine, not raise a config error.
        if (m_hasError) {
            return defaultSavePath();
        }
        return PortableConfig::resolveSavePath(
          m_settings.value(key).toString(),
          QCoreApplication::applicationDirPath(), defaultSavePath());
    }

    auto val = m_settings.value(key);

    auto handler = valueHandler(key);

    // Check the value for semantic errors
    if (val.isValid() && !handler->check(val)) {
        setErrorState(true);
    }
    if (m_hasError) {
        return handler->fallback();
    }

    return handler->value(val);
}

void ConfigHandler::remove(const QString& key)
{
    // Write through like setValue(): otherwise the file (and an
    // export reading it) keeps the removed key until some later
    // sync, and a stale instance could resurrect it.
    m_skipNextErrorCheck = true;
    m_settings.remove(key);
    m_settings.sync();
    ensurePortableConfigPermissions();
}

void ConfigHandler::resetValue(const QString& key)
{
    m_skipNextErrorCheck = true;
    if (key == QStringLiteral("savePath")) {
        // Absent key = derive this machine's Pictures folder.
        m_settings.remove(key);
    } else {
        m_settings.setValue(key, valueHandler(key)->fallback());
    }
    m_settings.sync();
    ensurePortableConfigPermissions();
}

QSet<QString>& ConfigHandler::recognizedGeneralOptions()
{
    auto keys = ::recognizedGeneralOptions.keys();
    static QSet<QString> options = QSet<QString>(keys.begin(), keys.end());
    return options;
}

QSet<QString>& ConfigHandler::recognizedShortcutNames()
{
    auto keys = recognizedShortcuts.keys();
    static QSet<QString> names = QSet<QString>(keys.begin(), keys.end());
    return names;
}

/**
 * @brief Return keys from group `group`.
 * Use CONFIG_GROUP_GENERAL (General) for general settings.
 */
QSet<QString> ConfigHandler::keysFromGroup(const QString& group) const
{
    QSet<QString> keys;
    for (const QString& key : m_settings.allKeys()) {
        if (group == CONFIG_GROUP_GENERAL && !key.contains('/')) {
            keys.insert(key);
        } else if (key.startsWith(group + "/")) {
            keys.insert(baseName(key));
        }
    }
    return keys;
}

// ERROR HANDLING

bool ConfigHandler::checkForErrors(AbstractLogger* log) const
{
    return checkUnrecognizedSettings(log) && checkShortcutConflicts(log) &&
           checkSemantics(log);
}

/**
 * @brief Parse the config to find settings with unrecognized names.
 * @return Whether the config passes this check.
 *
 * @note An unrecognized option is one that is not included in
 * `recognizedGeneralOptions` or `recognizedShortcutNames` depending on the
 * group the option belongs to.
 */
bool ConfigHandler::checkUnrecognizedSettings(AbstractLogger* log,
                                              QList<QString>* offenders) const
{
    // sort the config keys by group
    QSet<QString> generalKeys = keysFromGroup(CONFIG_GROUP_GENERAL),
                  shortcutKeys = keysFromGroup(CONFIG_GROUP_SHORTCUTS),
                  recognizedGeneralKeys = recognizedGeneralOptions(),
                  recognizedShortcutKeys = recognizedShortcutNames();

    // subtract recognized keys
    generalKeys.subtract(recognizedGeneralKeys);
    shortcutKeys.subtract(recognizedShortcutKeys);

    // what is left are the unrecognized keys - hopefully empty
    bool ok = generalKeys.isEmpty() && shortcutKeys.isEmpty();
    if (log != nullptr || offenders != nullptr) {
        for (const QString& key : generalKeys) {
            if (log) {
                *log << tr("Unrecognized setting: '%1'\n").arg(key);
            }
            if (offenders) {
                offenders->append(key);
            }
        }
        for (const QString& key : shortcutKeys) {
            if (log) {
                *log << tr("Unrecognized shortcut name: '%1'.\n").arg(key);
            }
            if (offenders) {
                offenders->append(CONFIG_GROUP_SHORTCUTS "/" + key);
            }
        }
    }
    return ok;
}

/**
 * @brief Check if there are multiple actions with the same shortcut.
 * @return Whether the config passes this check.
 *
 * @note It is not considered a conflict if action A uses shortcut S because it
 * is the flameshot default (not because the user explicitly configured it), and
 * action B uses the same shortcut.
 */
bool ConfigHandler::checkShortcutConflicts(AbstractLogger* log) const
{
    bool ok = true;
    m_settings.beginGroup(CONFIG_GROUP_SHORTCUTS);
    QStringList shortcuts = m_settings.allKeys();
    QStringList reportedInLog;
    for (auto key1 = shortcuts.begin(); key1 != shortcuts.end(); ++key1) {
        // Legacy shortcuts (removed features) are recognized only so
        // old configs parse; a stored value must never raise a
        // conflict error against a live shortcut.
        if (isLegacyShortcut(*key1)) {
            continue;
        }
        for (auto key2 = key1 + 1; key2 != shortcuts.end(); ++key2) {
            if (isLegacyShortcut(*key2)) {
                continue;
            }
            // values stored in variables are useful when running debugger
            // Compare normalised: "Ctrl + C" conflicts with "Ctrl+C",
            // and two all-whitespace (disabled) values do not.
            QString value1 =
                      KeySequence().value(m_settings.value(*key1)).toString(),
                    value2 =
                      KeySequence().value(m_settings.value(*key2)).toString();
            // The check will pass if:
            // - one shortcut is empty (the action doesn't use a shortcut)
            // - or one of the settings is not found in m_settings, i.e.
            //   user wants to use flameshot's default shortcut for the action
            // - or the shortcuts for both actions are different
            if (!(value1.isEmpty() || !m_settings.contains(*key1) ||
                  !m_settings.contains(*key2) || value1 != value2)) {
                ok = false;
                if (log == nullptr) {
                    break;
                } else if (!reportedInLog.contains(*key1) && // No duplicate
                           !reportedInLog.contains(*key2)) { // log entries
                    reportedInLog.append(*key1);
                    reportedInLog.append(*key2);
                    *log << tr("Shortcut conflict: '%1' and '%2' "
                               "have the same shortcut: %3\n")
                              .arg(*key1, *key2, value1);
                }
            }
        }
    }
    m_settings.endGroup();
    return ok;
}

/**
 * @brief Check each config value semantically.
 * @param log Destination for error log output.
 * @param offenders Destination for the semantically invalid keys.
 * @return Whether the config passes this check.
 */
bool ConfigHandler::checkSemantics(AbstractLogger* log,
                                   QList<QString>* offenders) const
{
    QStringList allKeys = m_settings.allKeys();
    bool ok = true;
    for (const QString& key : allKeys) {
        // Test if the key is recognized
        if (!recognizedGeneralOptions().contains(key) &&
            (!isShortcut(key) ||
             !recognizedShortcutNames().contains(baseName(key)))) {
            continue;
        }
        QVariant val = m_settings.value(key);
        auto valueHandler = this->valueHandler(key);
        // Legacy shortcuts are inert: even a nonsense stored value
        // must not put the whole config into the error state.
        if (isShortcut(key) && isLegacyShortcut(baseName(key))) {
            continue;
        }
        // savePath may legitimately be empty, relative to the portable
        // folder, or an absolute folder from another machine; value()
        // resolves it per machine instead of flagging a config error.
        if (key == QStringLiteral("savePath")) {
            continue;
        }
        if (val.isValid() && !valueHandler->check(val)) {
            // Key does not pass the check
            ok = false;
            if (log == nullptr && offenders == nullptr) {
                break;
            }
            if (log != nullptr) {
                *log << tr("Bad value in '%1'. Expected: %2\n")
                          .arg(key, valueHandler->expected());
            }
            if (offenders != nullptr) {
                offenders->append(key);
            }
        }
    }
    return ok;
}

/**
 * @brief Parse the configuration to find any errors in it.
 *
 * If the error state changes as a result of the check, it will perform the
 * appropriate action, e.g. notify the user.
 *
 * @see ConfigHandler::setErrorState for all the actions.
 */
void ConfigHandler::checkAndHandleError() const
{
    if (!QFile(m_settings.fileName()).exists()) {
        setErrorState(false);
    } else {
        setErrorState(!checkForErrors());
    }

    ensureFileWatched();
}

/**
 * @brief Update the tracked error state of the config.
 * @param error The new error state.
 *
 * The error state is tracked so that signals are not emitted and the user is
 * not spammed every time the config file changes. Instead, only changes in
 * error state get reported.
 */
void ConfigHandler::setErrorState(bool error) const
{
    bool hadError = m_hasError;
    m_hasError = error;
    // Notify user every time m_hasError changes
    if (!hadError && m_hasError) {
        QString msg = errorMessage();
        AbstractLogger::error() << msg;
        emit getInstance() -> error();
    } else if (hadError && !m_hasError) {
        auto msg =
          tr("You have successfully resolved the configuration error.");
        AbstractLogger::info() << msg;
        emit getInstance() -> errorResolved();
    }
}

/**
 * @brief Return if the config contains an error.
 *
 * If an error check is due, it will be performed.
 */
bool ConfigHandler::hasError() const
{
    if (m_errorCheckPending) {
        checkAndHandleError();
        m_errorCheckPending = false;
    }
    return m_hasError;
}

/// Error message that can be used by other classes as well
QString ConfigHandler::errorMessage() const
{
    return tr(
      "The configuration contains an error. Open configuration to resolve.");
}

void ConfigHandler::ensureFileWatched() const
{
    QFile file(m_settings.fileName());
    if (!file.exists()) {
        if (file.open(QFileDevice::WriteOnly)) {
            file.close();
        }
    }
    // A portable config created fresh here (or left 0600 by an
    // earlier write) becomes 0644 so the next machine can read it.
    ensurePortableConfigPermissions();
    if (m_configWatcher != nullptr && m_configWatcher->files().isEmpty() &&
        qApp != nullptr // ensures that the organization name can be accessed
    ) {
        m_configWatcher->addPath(m_settings.fileName());
    }
}

/**
 * @brief Obtain a `ValueHandler` for the config option with the given key.
 * @return Smart pointer to the handler.
 *
 * @note If the key is from the CONFIG_GROUP_GENERAL (General) group, the
 * `recognizedGeneralOptions` map is looked up. If it is from
 * CONFIG_GROUP_SHORTCUTS (Shortcuts), a generic `KeySequence` value handler is
 * returned.
 */
QSharedPointer<ValueHandler> ConfigHandler::valueHandler(
  const QString& key) const
{
    QSharedPointer<ValueHandler> handler;
    if (isShortcut(key)) {
        handler = recognizedShortcuts.value(
          baseName(key), QSharedPointer<KeySequence>(new KeySequence()));
    } else { // General group
        handler = ::recognizedGeneralOptions.value(key);
    }
    return handler;
}

/**
 * This is used so that we can check if there is a mismatch between a config key
 * and its getter function.
 * Debug: throw an exception; Release: set error state
 */
void ConfigHandler::assertKeyRecognized(const QString& key) const
{
    bool recognized = isShortcut(key)
                        ? recognizedShortcutNames().contains(baseName(key))
                        : ::recognizedGeneralOptions.contains(key);
    if (!recognized) {
#if defined(QT_DEBUG)
        // This should never happen, but just in case
        throw std::logic_error(
          tr("Bad config key '%1' in ConfigHandler. Please report "
             "this as a bug.")
            .arg(key)
            .toStdString());
#else
        setErrorState(true);
#endif
    }
}

bool ConfigHandler::isShortcut(const QString& key) const
{
    return m_settings.group() == QStringLiteral(CONFIG_GROUP_SHORTCUTS) ||
           key.startsWith(QStringLiteral(CONFIG_GROUP_SHORTCUTS "/"));
}

QString ConfigHandler::baseName(const QString& key) const
{
    return QFileInfo(key).baseName();
}

// STATIC MEMBER DEFINITIONS

bool ConfigHandler::m_hasError = false;
bool ConfigHandler::m_errorCheckPending = true;
bool ConfigHandler::m_skipNextErrorCheck = false;

QSharedPointer<QFileSystemWatcher> ConfigHandler::m_configWatcher;
