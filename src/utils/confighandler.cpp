// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2017-2019 Alejandro Sirgo Rica & Contributors

#include "confighandler.h"
#include "tools/capturetool.h"
#include "utils/abstractlogger.h"
#include "utils/valuehandler.h"

#include <QCoreApplication>
#include <QDebug>
#include <QDir>
#include <QFile>
#include <QFileSystemWatcher>
#include <QHash>
#include <QKeySequence>
#include <QMap>
#include <QMutex>
#include <QMutexLocker>
#include <QRecursiveMutex>
#include <QSet>
#include <QSharedPointer>
#include <QStandardPaths>
#include <QVector>
#include <memory>
#include <stdexcept>
#include <utility>

#if defined(Q_OS_MACOS)
#include <QProcess>
#endif

// HELPER FUNCTIONS

bool verifyLaunchFile()
{
#if defined(Q_OS_UNIX)
    QString path = QStandardPaths::locate(QStandardPaths::GenericConfigLocation,
                                          "autostart/",
                                          QStandardPaths::LocateDirectory) +
                   "Flameshot.desktop";
    bool res = QFile(path).exists();
#elif defined(Q_OS_WIN)
    QSettings bootUpSettings(
      "HKEY_CURRENT_USER\\SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Run",
      QSettings::NativeFormat);
    QString rawVal = bootUpSettings.value("AuraPin").toString().trimmed();
    if (rawVal.endsWith(QStringLiteral("--autostart"), Qt::CaseInsensitive)) {
        rawVal.chop(QStringLiteral("--autostart").size());
        rawVal = rawVal.trimmed();
    }
    if (rawVal.startsWith(QLatin1Char('"')) &&
        rawVal.endsWith(QLatin1Char('"')) && rawVal.size() >= 2) {
        rawVal = rawVal.mid(1, rawVal.size() - 2);
    }
    const QString exeNative =
      QDir::toNativeSeparators(QCoreApplication::applicationFilePath());
    bool res = (QDir::toNativeSeparators(rawVal).compare(
                  exeNative, Qt::CaseInsensitive) == 0);
#endif
    return res;
}

namespace {
QString resolveAuraPinConfigFilePath()
{
    static QMutex pathMutex;
    static QString cachedAppDir;
    static QString cachedPath;

    const QString appDir = QCoreApplication::applicationDirPath();
    QMutexLocker locker(&pathMutex);
    if (!cachedPath.isEmpty() && cachedAppDir == appDir) {
        return cachedPath;
    }

    QString resolved;
    if (!appDir.isEmpty()) {
        const QString candidate = appDir + QStringLiteral("/aurapin.ini");
        bool writable = false;
        if (QFile::exists(candidate)) {
            QFile f(candidate);
            writable = f.open(QIODevice::ReadWrite | QIODevice::Append);
        } else {
            const QString probe = appDir + QStringLiteral("/.aurapin_write_test");
            QFile f(probe);
            if (f.open(QIODevice::WriteOnly)) {
                writable = true;
                f.close();
                QFile::remove(probe);
            }
        }
        if (writable) {
            resolved = candidate;
        }
    }
    if (resolved.isEmpty()) {
        const QString userDir =
          QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation);
        QDir().mkpath(userDir);
        resolved = userDir + QStringLiteral("/aurapin.ini");
    }

    if (!appDir.isEmpty()) {
        cachedAppDir = appDir;
        cachedPath = resolved;
    }
    return resolved;
}

struct SharedConfigStore
{
    QRecursiveMutex mutex;
    std::unique_ptr<QSettings> settings;
    QString activePath;
    QHash<QString, std::pair<bool, QVariant>> keyCache;
    bool allKeysCached{ false };
    QStringList cachedAllKeys;

    QSettings& ensureSettingsLocked()
    {
#ifndef USE_PORTABLE_CONFIG
        const QString org =
          qApp ? qApp->organizationName() : QStringLiteral("AuraPin");
        const QString app =
          qApp ? qApp->applicationName() : QStringLiteral("AuraPin");
        const QString keyId = org + QLatin1Char('|') + app;
        if (!settings || activePath != keyId) {
            settings = std::make_unique<QSettings>(
              QSettings::IniFormat, QSettings::UserScope, org, app);
            activePath = keyId;
            keyCache.clear();
            allKeysCached = false;
            cachedAllKeys.clear();
        }
#else
        const QString path = resolveAuraPinConfigFilePath();
        if (!settings || activePath != path) {
            settings =
              std::make_unique<QSettings>(path, QSettings::IniFormat);
            activePath = path;
            keyCache.clear();
            allKeysCached = false;
            cachedAllKeys.clear();
        }
#endif
        return *settings;
    }

    QString fileName()
    {
        QMutexLocker locker(&mutex);
        return ensureSettingsLocked().fileName();
    }

    bool containsKey(const QString& fullKey)
    {
        QMutexLocker locker(&mutex);
        QSettings& s = ensureSettingsLocked();
        auto it = keyCache.constFind(fullKey);
        if (it != keyCache.constEnd()) {
            return it.value().first;
        }
        const bool exists = s.contains(fullKey);
        const QVariant val = exists ? s.value(fullKey) : QVariant();
        keyCache.insert(fullKey, { exists, val });
        return exists;
    }

    QVariant readKey(const QString& fullKey)
    {
        QMutexLocker locker(&mutex);
        QSettings& s = ensureSettingsLocked();
        auto it = keyCache.constFind(fullKey);
        if (it != keyCache.constEnd()) {
            return it.value().second;
        }
        const bool exists = s.contains(fullKey);
        const QVariant val = exists ? s.value(fullKey) : QVariant();
        keyCache.insert(fullKey, { exists, val });
        return val;
    }

    void writeKey(const QString& fullKey, const QVariant& val, bool syncNow = false)
    {
        QMutexLocker locker(&mutex);
        QSettings& s = ensureSettingsLocked();
        s.setValue(fullKey, val);
        keyCache.insert(fullKey, { true, val });
        if (allKeysCached && !cachedAllKeys.contains(fullKey)) {
            cachedAllKeys.append(fullKey);
        }
        if (syncNow) {
            s.sync();
        }
    }

    void removeKey(const QString& fullKey, bool syncNow = false)
    {
        QMutexLocker locker(&mutex);
        QSettings& s = ensureSettingsLocked();
        s.remove(fullKey);
        keyCache.insert(fullKey, { false, QVariant() });
        if (allKeysCached) {
            cachedAllKeys.removeAll(fullKey);
        }
        if (syncNow) {
            s.sync();
        }
    }

    QStringList allKeys()
    {
        QMutexLocker locker(&mutex);
        QSettings& s = ensureSettingsLocked();
        if (!allKeysCached) {
            cachedAllKeys = s.allKeys();
            allKeysCached = true;
        }
        return cachedAllKeys;
    }

    void syncAndInvalidate()
    {
        QMutexLocker locker(&mutex);
        if (settings) {
            settings->sync();
        }
        keyCache.clear();
        allKeysCached = false;
        cachedAllKeys.clear();
    }

    void syncOnly()
    {
        QMutexLocker locker(&mutex);
        if (settings) {
            settings->sync();
        }
    }
};

SharedConfigStore& configStore()
{
    static SharedConfigStore store;
    return store;
}
} // namespace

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
    {                                                                          \
        QStringLiteral(KEY), QSharedPointer<ValueHandler>(new TYPE)            \
    }

#define SHORTCUT(NAME, DEFAULT_VALUE)                                          \
    {                                                                          \
        QStringLiteral(NAME), QSharedPointer<KeySequence>(new KeySequence(     \
                                QKeySequence(QLatin1String(DEFAULT_VALUE))))   \
    }

/**
 * This map contains all the information that is needed to parse, verify and
 * preprocess each configuration option in the General section.
 * NOTE: Please keep it well structured
 */
// clang-format off
static QMap<class QString, QSharedPointer<ValueHandler>>
        recognizedGeneralOptions = {
//         KEY                            TYPE                 DEFAULT_VALUE
    OPTION("showHelp"                    ,Bool               ( false         )),
    OPTION("showSidePanelButton"         ,Bool               ( false         )),
    OPTION("showDesktopNotification"     ,Bool               ( true          )),
    OPTION("showAbortNotification"       ,Bool               ( true          )),
    OPTION("disabledTrayIcon"            ,Bool               ( false         )),
    OPTION("historyConfirmationToDelete" ,Bool               ( true          )),
#if !defined(DISABLE_UPDATE_CHECKER)
    OPTION("checkForUpdates"             ,Bool               ( true          )),
#endif
    OPTION("allowMultipleGuiInstances"   ,Bool               ( false         )),
    OPTION("showMagnifier"               ,Bool               ( true          )),
    OPTION("squareMagnifier"             ,Bool               ( true          )),
    OPTION("autoCloseIdleDaemon"         ,Bool               ( false         )),
    OPTION("startupLaunch"               ,Bool               ( false         )),
    OPTION("showStartupLaunchMessage"    ,Bool               ( true          )),
    OPTION("showQuitPrompt"              ,Bool               ( false         )),
    OPTION("copyURLAfterUpload"          ,Bool               ( true          )),
    OPTION("copyPathAfterSave"           ,Bool               ( false         )),
    OPTION("antialiasingPinZoom"         ,Bool               ( true          )),
    OPTION("useJpgForClipboard"          ,Bool               ( false         )),
#if defined(Q_OS_MACOS)
    OPTION("useNativeFullscreen"         ,Bool               ( false         )),
#endif
    OPTION("uploadWithoutConfirmation"   ,Bool               ( false         )),
    OPTION("saveAfterCopy"               ,Bool               ( false         )),
    OPTION("savePath"                    ,ExistingDir        (               )),
    OPTION("savePathFixed"               ,Bool               ( false         )),
    OPTION("saveAsFileExtension"         ,SaveFileExtension  (               )),
    OPTION("saveLastRegion"              ,Bool               ( false         )),
    OPTION("uploadHistoryMax"            ,LowerBoundedInt    ( 0, 25         )),
    OPTION("undoLimit"                   ,BoundedInt         ( 0, 999, 100   )),
    // Interface tab
    OPTION("uiLanguage"                  ,String             ( "auto"        )),
    OPTION("uiColor"                     ,Color              ( {43, 125, 233})),
    OPTION("contrastUiColor"             ,Color              ( {26, 95, 196} )),
    OPTION("contrastOpacity"             ,BoundedInt         ( 0, 255, 135   )),
    OPTION("buttons"                     ,ButtonList         ( {}            )),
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
    OPTION("drawColor"                   ,Color              ( Qt::red       )),
    OPTION("userColors"                  ,UserColors         ( 3, 17         )),
    OPTION("ignoreUpdateToVersion"       ,String             ( ""            )),
    OPTION("keepOpenAppLauncher"         ,Bool               ( false         )),
    OPTION("fontFamily"                  ,String             ( ""            )),
    // PREDEFINED_COLOR_PALETTE_LARGE is defined in src/CMakeList.txt file and can be overwritten in GitHub actions
    OPTION("predefinedColorPaletteLarge", Bool               ( PREDEFINED_COLOR_PALETTE_LARGE )),
    // NOTE: If another tool size is added besides drawThickness and
    // drawFontSize, remember to update ConfigHandler::toolSize
    OPTION("copyOnDoubleClick"           ,Bool               ( true          )),
    OPTION("uploadClientSecret"          ,String             ( "313baf0c7b4d3ff" )),
    OPTION("showSelectionGeometry"       , BoundedInt        ( 0, 5, 4       )),
    OPTION("showSelectionGeometryHideTime", LowerBoundedInt  ( 0, 3000       )),
    OPTION("jpegQuality"                 , BoundedInt        ( 0,100,75      )),
    OPTION("reverseArrow"                ,Bool               ( false         )),
    OPTION("arrowStyle"                  ,BoundedInt         ( 0, 1, 0       )),
    OPTION("insecurePixelate"            ,Bool               ( false         )),
#if defined(Q_OS_WIN)
    // Not visible on settings dialog
    OPTION("ignorePrntScrForcesSnipping" ,Bool               ( false         )),
#endif
#if !defined(Q_OS_MACOS)
    // Auto-select the monitor under the cursor instead of showing
    // the monitor selection UI. Not supported on Wayland.
    OPTION("captureActiveMonitor"         ,Bool               ( false         )),
#endif
#if defined(Q_OS_UNIX) && !defined(Q_OS_MACOS)
    // Bypass freedesktop portal and use Qt's native X11
    // screenshot method. Intended for WMs without xdg-desktop-portal.
    OPTION("useX11LegacyScreenshot"      ,Bool               ( false         )),
#endif
};

static QMap<QString, QSharedPointer<KeySequence>> recognizedShortcuts = {
//           NAME                           DEFAULT_SHORTCUT
    SHORTCUT("TYPE_PENCIL"              ,   "Shift+3"               ),
    SHORTCUT("TYPE_DRAWER"              ,   "Shift+5"               ),
    SHORTCUT("TYPE_ARROW"               ,   "Shift+4"               ),
    SHORTCUT("TYPE_SELECTION"           ,   "Shift+1"               ),
    SHORTCUT("TYPE_RECTANGLE"           ,   ""                      ),
    SHORTCUT("TYPE_CIRCLE"              ,   "Shift+2"               ),
    SHORTCUT("TYPE_MARKER"              ,   ""                      ),
    SHORTCUT("TYPE_MOVESELECTION"       ,   "Ctrl+M"                ),
    SHORTCUT("TYPE_UNDO"                ,   "Ctrl+Z"                ),
    SHORTCUT("TYPE_COPY"                ,   "Ctrl+C"                ),
    SHORTCUT("TYPE_SAVE"                ,   "Ctrl+S"                ),
    SHORTCUT("TYPE_ACCEPT"              ,   "Return"                ),
    SHORTCUT("TYPE_EXIT"                ,   "Ctrl+Q"                ),
    SHORTCUT("TYPE_CANCEL"              ,   "Ctrl+Backspace"        ),
#ifdef ENABLE_IMGUR
    SHORTCUT("TYPE_IMAGEUPLOADER"       ,                           ),
#endif
#if !defined(Q_OS_MACOS)
    SHORTCUT("TYPE_OPEN_APP"            ,   "Ctrl+O"                ),
#endif
    SHORTCUT("TYPE_PIXELATE"            ,   "Shift+8"               ),
    SHORTCUT("TYPE_INVERT"              ,   ""                      ),
    SHORTCUT("TYPE_REDO"                ,   "Ctrl+Y"                ),
    SHORTCUT("TYPE_TEXT"                ,   "Shift+6"               ),
    SHORTCUT("TYPE_TOGGLE_PANEL"        ,   "Space"                 ),
    SHORTCUT("TYPE_GRAB_COLOR"          ,   ""                      ),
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
    SHORTCUT("TAKE_SCREENSHOT"          ,   "Meta+Shift+x"          ),
#endif
#if defined(Q_OS_MACOS)
    SHORTCUT("TYPE_DELETE_CURRENT_TOOL" ,   "Backspace"             ),
    SHORTCUT("TAKE_SCREENSHOT"          ,   "Ctrl+Shift+X"          ),
    SHORTCUT("SCREENSHOT_HISTORY"       ,   "Alt+Shift+X"           ),
#else
    SHORTCUT("TYPE_DELETE_CURRENT_TOOL" ,   "Delete"                ),
#endif
    SHORTCUT("TYPE_PIN"                 ,   "Ctrl+T"                ),
    SHORTCUT("TYPE_SIZEINCREASE"        ,                           ),
    SHORTCUT("TYPE_SIZEDECREASE"        ,                           ),
    SHORTCUT("TYPE_CIRCLECOUNT"         ,   "Shift+7"               ),
    SHORTCUT("TYPE_OCR"                 ,   "Shift+C"               ),
    SHORTCUT("TYPE_LONG_CAPTURE"        ,   "L"                     ),
    SHORTCUT("TYPE_RECORD_SCREEN"       ,   "G"                     ),
    SHORTCUT("TYPE_BEAUTIFY"            ,   "B"                     ),
    SHORTCUT("TYPE_LAN_SEND"            ,   "Shift+S"               ),
    SHORTCUT("TYPE_AUTO_FIT"            ,   "F"                     ),
    SHORTCUT("TYPE_CLEAR_ANNOTATIONS"   ,   "Ctrl+Shift+Z"          ),
    SHORTCUT("TYPE_TOGGLE_CURSOR"       ,   "`"                     ),
    SHORTCUT("TYPE_COPY_COLOR"          ,   "C"                     ),
    SHORTCUT("TYPE_TOGGLE_COORD_MODE"   ,   "P"                     ),
    SHORTCUT("TYPE_TOGGLE_SHORTCUT_HELP",   "F1"                    ),
    SHORTCUT("TYPE_LONG_AUTO_SCROLL"    ,   "Space"                 ),
    SHORTCUT("TYPE_CLOSE_ACTIVE_PIN_WINDOW"      ,   "Ctrl+Q"                ),
};
// clang-format on

// CLASS CONFIGHANDLER

ConfigHandler::ConfigHandler()
{
    static bool firstInitialization = true;
    if (firstInitialization) {
        firstInitialization = false;
        // check for error every time the file changes
        m_configWatcher.reset(new QFileSystemWatcher());
        ensureFileWatched();
        QObject::connect(m_configWatcher.data(),
                         &QFileSystemWatcher::fileChanged,
                         m_configWatcher.data(),
                         [](const QString& fileName) {
                             ConfigHandler::invalidateCache();
                             emit getInstance()->fileChanged();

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
}

void ConfigHandler::invalidateCache()
{
    configStore().syncAndInvalidate();
}

void ConfigHandler::flushToDisk()
{
    configStore().syncOnly();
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
    bool res = value(QStringLiteral("startupLaunch")).toBool();
    if (res != verifyLaunchFile()) {
        setStartupLaunch(res);
    }
    return res;
}

void ConfigHandler::setStartupLaunch(const bool start)
{
    if (start == value(QStringLiteral("startupLaunch")).toBool()) {
        return;
    }
    setValue(QStringLiteral("startupLaunch"), start);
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
                           "\"Flameshot\",path:\"/Applications/"
                           "flameshot.app\", hidden:false}");
    } else {
        process.start("osascript",
                      QStringList() << "-e"
                                    << "tell application \"System Events\" to "
                                       "delete login item \"Flameshot\"");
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

    QFile file(path + "Flameshot.desktop");
    if (start) {
        if (file.open(QIODevice::WriteOnly)) {
            QByteArray data("[Desktop Entry]\nName=flameshot\nIcon=flameshot"
                            "\nExec=flameshot\nTerminal=false\nType=Application"
                            "\nX-GNOME-Autostart-enabled=true\n");
            file.write(data);
        }
    } else {
        file.remove();
    }
#elif defined(Q_OS_WIN)
    QSettings bootUpSettings(
      "HKEY_CURRENT_USER\\SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Run",
      QSettings::NativeFormat);
    // set workdir for flameshot on startup
    QSettings bootUpPath(
      "HKEY_CURRENT_USER\\SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\App "
      "Paths",
      QSettings::NativeFormat);
    if (start) {
        QString app_path =
          QDir::toNativeSeparators(QCoreApplication::applicationFilePath());
        bootUpSettings.setValue(
          "AuraPin", QStringLiteral("\"%1\" --autostart").arg(app_path));
        bootUpSettings.remove("Flameshot");

        // set application workdir
        bootUpPath.beginGroup("AuraPin.exe");
        bootUpPath.setValue("Path", QCoreApplication::applicationDirPath());
        bootUpPath.endGroup();

    } else {
        bootUpSettings.remove("AuraPin");
        bootUpSettings.remove("Flameshot");

        // remove application workdir
        bootUpPath.beginGroup("AuraPin.exe");
        bootUpPath.remove("");
        bootUpPath.endGroup();
    }
#endif
}

void ConfigHandler::setAllTheButtons()
{
    QList<CaptureTool::Type> buttonlist =
      CaptureToolButton::getIterableButtonTypes();
    setValue(QStringLiteral("buttons"), QVariant::fromValue(buttonlist));
}

void ConfigHandler::setToolSize(CaptureTool::Type toolType, int size)
{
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
        // All other tools are sharing the same size. CaptureTool::NONE lands
        // here too: no tool button is active, but the size still belongs to
        // the shared bucket, which is what toolSize() returns for NONE.
        setDrawThickness(size);
    }
}

int ConfigHandler::toolSize(CaptureTool::Type toolType)
{
    if (toolType == CaptureTool::TYPE_TEXT) {
        return drawFontSize();
    } else if (toolType == CaptureTool::TYPE_RECTANGLE) {
        return drawRectangleSize();
    } else if (toolType == CaptureTool::TYPE_MARKER) {
        return drawMarkerSize();
    } else if (toolType == CaptureTool::TYPE_PIXELATE) {
        return drawPixelateSize();
    } else if (toolType == CaptureTool::TYPE_CIRCLECOUNT) {
        return drawCircleCounterSize();
    } else {
        // All other tools are sharing the same size
        return drawThickness();
    }
}

// DEFAULTS

QString ConfigHandler::filenamePatternDefault()
{
    return QStringLiteral("%F_%H-%M");
}

void ConfigHandler::setDefaultSettings()
{
    const QStringList keys = configStore().allKeys();
    for (const auto& key : keys) {
        if (isShortcut(key)) {
            // Do not reset Shortcuts
            continue;
        }
        configStore().removeKey(key, false);
    }
    configStore().syncAndInvalidate();
}

QString ConfigHandler::configFilePath() const
{
    return configStore().fileName();
}

// GENERIC GETTERS AND SETTERS

namespace {
QString normalizeShortcutForCompare(const QString& seq)
{
    const QString trimmed = seq.trimmed();
    if (trimmed.isEmpty()) {
        return {};
    }
    const QKeySequence ks(trimmed);
    if (ks == QKeySequence(Qt::Key_Enter) || ks == QKeySequence(Qt::Key_Return)) {
        return QStringLiteral("Return");
    }
    return ks.toString(QKeySequence::PortableText);
}
} // namespace

QString ConfigHandler::shortcutScopeOf(const QString& actionName)
{
    if (actionName == QLatin1String("TYPE_CLOSE_ACTIVE_PIN_WINDOW")) {
        return QStringLiteral("PinWindow");
    }
    if (actionName == QLatin1String("TYPE_LONG_AUTO_SCROLL")) {
        return QStringLiteral("LongCapture");
    }
    return QStringLiteral("Capture");
}

QString ConfigHandler::defaultShortcut(const QString& actionName) const
{
    auto handler = recognizedShortcuts.value(actionName);
    if (!handler) {
        return {};
    }
    return handler->fallback().toString();
}

void ConfigHandler::resetAllShortcutsToDefault()
{
    m_skipNextErrorCheck = true;
    const QString prefix = QStringLiteral(CONFIG_GROUP_SHORTCUTS "/");
    const QStringList keys = configStore().allKeys();
    for (const auto& k : keys) {
        if (k.startsWith(prefix)) {
            configStore().removeKey(k, false);
        }
    }
    configStore().syncAndInvalidate();
}

QString ConfigHandler::findShortcutConflict(const QString& actionName,
                                            const QString& shortcut)
{
    const QString normNew = normalizeShortcutForCompare(shortcut);
    if (normNew.isEmpty()) {
        return {};
    }
    const QString scope = shortcutScopeOf(actionName);
    const auto allActions = recognizedShortcuts.keys();
    for (const QString& otherAction : allActions) {
        if (otherAction == actionName) {
            continue;
        }
        if (shortcutScopeOf(otherAction) != scope) {
            continue;
        }
        const QString existingNorm =
          normalizeShortcutForCompare(this->shortcut(otherAction));
        if (!existingNorm.isEmpty() && existingNorm == normNew) {
            return otherAction;
        }
    }
    return {};
}

bool ConfigHandler::setShortcut(const QString& actionName,
                                const QString& shortcut)
{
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

    if (shortcut.isEmpty()) {
        m_skipNextErrorCheck = true;
        configStore().writeKey(
          QStringLiteral(CONFIG_GROUP_SHORTCUTS "/") + actionName,
          QString(),
          true);
        return true;
    }

    if (reservedShortcuts.contains(QKeySequence(shortcut))) {
        return false;
    }

    if (!findShortcutConflict(actionName, shortcut).isEmpty()) {
        return false;
    }

    m_skipNextErrorCheck = true;
    configStore().writeKey(
      QStringLiteral(CONFIG_GROUP_SHORTCUTS "/") + actionName,
      KeySequence().value(shortcut),
      true);
    return true;
}

QString ConfigHandler::shortcut(const QString& actionName)
{
    const QString setting = CONFIG_GROUP_SHORTCUTS "/" + actionName;
    const QString shortcutVal = value(setting).toString();
    if (!configStore().containsKey(setting)) {
        // The action uses a shortcut that is a default (not set explicitly by user)
        const QString scope = shortcutScopeOf(actionName);
        const QString normDefault = normalizeShortcutForCompare(shortcutVal);
        const QString prefix = QStringLiteral(CONFIG_GROUP_SHORTCUTS "/");
        for (const auto& fullKey : configStore().allKeys()) {
            if (!fullKey.startsWith(prefix)) {
                continue;
            }
            const QString otherAction = fullKey.mid(prefix.size());
            if (otherAction == actionName || shortcutScopeOf(otherAction) != scope) {
                continue;
            }
            if (!normDefault.isEmpty() &&
                normalizeShortcutForCompare(
                  configStore().readKey(fullKey).toString()) == normDefault) {
                // We found an explicit shortcut in the same scope - it takes precedence
                return {};
            }
        }
    }
    return shortcutVal;
}

void ConfigHandler::setValue(const QString& key, const QVariant& value)
{
    assertKeyRecognized(key);
    if (!hasError()) {
        // don't let the file watcher initiate another error check
        m_skipNextErrorCheck = true;
        auto val = valueHandler(key)->representation(value);
        configStore().writeKey(key, val, false);
    }
}

QVariant ConfigHandler::value(const QString& key) const
{
    assertKeyRecognized(key);

    auto val = configStore().readKey(key);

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
    configStore().removeKey(key, false);
}

void ConfigHandler::resetValue(const QString& key)
{
    configStore().writeKey(key, valueHandler(key)->fallback(), false);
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
    for (const QString& key : configStore().allKeys()) {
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
    const QString prefix = QStringLiteral(CONFIG_GROUP_SHORTCUTS "/");
    QStringList shortcuts;
    for (const QString& fullKey : configStore().allKeys()) {
        if (fullKey.startsWith(prefix)) {
            shortcuts.append(fullKey.mid(prefix.size()));
        }
    }
    QStringList reportedInLog;
    for (auto key1 = shortcuts.begin(); key1 != shortcuts.end(); ++key1) {
        for (auto key2 = key1 + 1; key2 != shortcuts.end(); ++key2) {
            const QString full1 = prefix + *key1;
            const QString full2 = prefix + *key2;
            // values stored in variables are useful when running debugger
            QString value1 = configStore().readKey(full1).toString(),
                    value2 = configStore().readKey(full2).toString();
            // The check will pass if:
            // - one shortcut is empty (the action doesn't use a shortcut)
            // - or one of the settings is not found in m_settings, i.e.
            //   user wants to use flameshot's default shortcut for the action
            // - or the shortcuts for both actions are different
            if (!(value1.isEmpty() || !configStore().containsKey(full1) ||
                  !configStore().containsKey(full2) ||
                  shortcutScopeOf(*key1) != shortcutScopeOf(*key2) ||
                  value1 != value2)) {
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
    QStringList allKeys = configStore().allKeys();
    bool ok = true;
    for (const QString& key : allKeys) {
        // Test if the key is recognized
        if (!recognizedGeneralOptions().contains(key) &&
            (!isShortcut(key) ||
             !recognizedShortcutNames().contains(baseName(key)))) {
            continue;
        }
        QVariant val = configStore().readKey(key);
        auto valueHandler = this->valueHandler(key);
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
    if (!QFile(configStore().fileName()).exists()) {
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
        emit getInstance()->error();
    } else if (hadError && !m_hasError) {
        auto msg =
          tr("You have successfully resolved the configuration error.");
        AbstractLogger::info() << msg;
        emit getInstance()->errorResolved();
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
    const QString cfgFile = configStore().fileName();
    QFile file(cfgFile);
    if (!file.exists()) {
        if (file.open(QFileDevice::WriteOnly)) {
            file.close();
        }
    }
    if (m_configWatcher != nullptr && m_configWatcher->files().isEmpty() &&
        qApp != nullptr // ensures that the organization name can be accessed
    ) {
        m_configWatcher->addPath(cfgFile);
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
    return key.startsWith(QStringLiteral(CONFIG_GROUP_SHORTCUTS "/"));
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
