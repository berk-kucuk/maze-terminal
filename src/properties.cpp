/***************************************************************************
 *   Copyright (C) 2010 by Petr Vanek                                      *
 *   petr@scribus.info                                                     *
 *                                                                         *
 *   This program is free software; you can redistribute it and/or modify  *
 *   it under the terms of the GNU General Public License as published by  *
 *   the Free Software Foundation; either version 2 of the License, or     *
 *   (at your option) any later version.                                   *
 *                                                                         *
 *   This program is distributed in the hope that it will be useful,       *
 *   but WITHOUT ANY WARRANTY; without even the implied warranty of        *
 *   MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the         *
 *   GNU General Public License for more details.                          *
 *                                                                         *
 *   You should have received a copy of the GNU General Public License     *
 *   along with this program.  If not, see <http://www.gnu.org/licenses/>. *
 ***************************************************************************/

#include <qtermwidget.h>
#include <cassert>
#include <QApplication>
#include <QFontDatabase>
#include <QFontInfo>

#include "properties.h"
#include "config.h"
#include "mainwindow.h"
#include "qterminalapp.h"

Properties * Properties::m_instance = nullptr;

using namespace Qt::Literals::StringLiterals;

Properties * Properties::Instance(const QString& filename)
{
    if (!m_instance)
        m_instance = new Properties(filename);
    return m_instance;
}

Properties::Properties(const QString& filename)
    : filename(filename)
{
    if (filename.isEmpty())
        m_settings = new QSettings();
    else
        m_settings = new QSettings(filename);
    //qDebug("Properties constructor called");

    m_watcher = new QFileSystemWatcher();
    m_watcher->addPath(m_settings->fileName());
    QObject::connect(m_watcher, &QFileSystemWatcher::fileChanged, [this](const QString &path) {
        if (m_settings)
        {
            m_settings->sync();
            loadSettings();
            if (!m_watcher->files().contains(path))
                m_watcher->addPath(path);
            // Maze: every Maze Terminal window is its own process; when one
            // of them changes a setting, the others apply it at once too.
            for (MainWindow *w : QTerminalApp::Instance()->getWindowList())
                QMetaObject::invokeMethod(w, "propertiesChanged", Qt::QueuedConnection);
        }
    });
}

Properties::~Properties()
{
    //qDebug("Properties destructor called");
    delete m_settings;
    m_instance = nullptr;
    delete  m_watcher;
    m_watcher = nullptr;
}

QFont Properties::defaultFont()
{
    // Maze: the same font Konsole starts with — the desktop's fixed-width
    // font (System Settings → Fonts → Fixed width; Hack 10 on Plasma).
    QFont fixed = QFontDatabase::systemFont(QFontDatabase::FixedFont);
    if (QFontInfo(fixed).fixedPitch() && fixed.family() != QLatin1String("Monospace"))
        return fixed;
    QFont default_font = QApplication::font();
    default_font.setFamily(QLatin1String(DEFAULT_FONT));
    default_font.setPointSize(10);
    default_font.setStyleHint(QFont::TypeWriter);
    return default_font;
}

// Maze: bumped when the window layout changes, so settings saved by an older
// Maze Terminal get the new window defaults once instead of keeping, say, a
// fixed tab width the new header no longer suits.
static const int kMazeUiVersion = 5;

// Maze: the first window. With the session list on the side (the default
// layout) 1360x800 leaves the terminal about 135 columns of Hack 10 — room
// for fastfetch's logo and its longest lines (~110 columns) side by side.
// MainWindow shrinks it to fit a smaller screen.
static const QSize kDefaultWindowSize(1360, 800);

void Properties::loadSettings()
{
    if (m_settings->value(QLatin1String("MazeUiVersion"), 0).toInt() < kMazeUiVersion)
    {
        const int from = m_settings->value(QLatin1String("MazeUiVersion"), 0).toInt();
        if (from < 2)
            for (const char *key : {"MainWindow/size", "MainWindow/fixedSize", "MainWindow/state",
                                    "FixedTabWidth", "FixedTabWidthValue", "TerminalMargin",
                                    "fontFamily", "fontSize", "font"})
                m_settings->remove(QLatin1String(key));
        // 3: tabs on the side became the default layout.
        if (from < 3)
            m_settings->remove(QLatin1String("MazeLayout"));
        // 4: a shorter drop-down by default.
        if (from < 4)
            m_settings->remove(QLatin1String("DropMode/Height"));
        // 5: a wider first window. A saved size narrower than the new default
        // is dropped once, so the next window opens at the new width; a
        // window made wider on purpose keeps its size.
        if (from < 5)
            for (const char *key : {"MainWindow/size", "MainWindow/fixedSize"})
                if (m_settings->value(QLatin1String(key)).toSize().width() < kDefaultWindowSize.width())
                    m_settings->remove(QLatin1String(key));
        m_settings->setValue(QLatin1String("MazeUiVersion"), kMazeUiVersion);
    }

    guiStyle = m_settings->value(QLatin1String("guiStyle"), QString()).toString();
    if (!guiStyle.isNull())
        QApplication::setStyle(guiStyle);

    colorScheme = m_settings->value(QLatin1String("colorScheme"), QLatin1String("Maze")).toString();

    highlightCurrentTerminal = m_settings->value(QLatin1String("highlightCurrentTerminal"), false).toBool();
    focusOnMoueOver = m_settings->value(QLatin1String("focusOnMoueOver"), false).toBool();
    showTerminalSizeHint = m_settings->value(QLatin1String("showTerminalSizeHint"), true).toBool();

    font = QFont(qvariant_cast<QString>(m_settings->value(QLatin1String("fontFamily"), defaultFont().family())),
                 qvariant_cast<int>(m_settings->value(QLatin1String("fontSize"), defaultFont().pointSize())));
    //Legacy font setting
    font = qvariant_cast<QFont>(m_settings->value(QLatin1String("font"), font));

    // Maze: a first window of about 135x40 cells instead of 600x400.
    mainWindowSize = m_settings->value(QLatin1String("MainWindow/size")).toSize();
    if (!mainWindowSize.isValid())
        mainWindowSize = kDefaultWindowSize;
    fixedWindowSize = m_settings->value(QLatin1String("MainWindow/fixedSize"), kDefaultWindowSize).toSize().expandedTo(QSize(300, 200));
    mainWindowPosition = m_settings->value(QLatin1String("MainWindow/pos")).toPoint();
    mainWindowState = m_settings->value(QLatin1String("MainWindow/state")).toByteArray();

    historyLimited = m_settings->value(QLatin1String("HistoryLimited"), true).toBool();
    historyLimitedTo = m_settings->value(QLatin1String("HistoryLimitedTo"), 10000).toUInt();

    emulation = m_settings->value(QLatin1String("emulation"), QLatin1String("default")).toString();

    // sessions
    int size = m_settings->beginReadArray(QLatin1String("Sessions"));
    for (int i = 0; i < size; ++i)
    {
        m_settings->setArrayIndex(i);
        QString name(m_settings->value(QLatin1String("name")).toString());
        if (name.isEmpty())
            continue;
        sessions[name] = m_settings->value(QLatin1String("state")).toString();
    }
    m_settings->endArray();

    terminalMargin = m_settings->value(QLatin1String("TerminalMargin"), 12).toInt();

    termTransparency = m_settings->value(QLatin1String("TerminalTransparency"), 0).toInt();
    backgroundImage = m_settings->value(QLatin1String("TerminalBackgroundImage"), QString()).toString();
    backgroundMode = qBound(0, m_settings->value(QLatin1String("TerminalBackgroundMode"), 0).toInt(), 4);

    /* default to Right. see qtermwidget.h */
    scrollBarPos = m_settings->value(QLatin1String("ScrollbarPosition"), 2).toInt();
    /* default to North. I'd prefer South but North is standard (they say) */
    tabsPos = qBound(0, m_settings->value(QLatin1String("TabsPosition"), 0).toInt(), 3);
    /* default to BlockCursor */
    keyboardCursorShape = m_settings->value(QLatin1String("KeyboardCursorShape"), 0).toInt();
    keyboardCursorBlink = m_settings->value(QLatin1String("KeyboardCursorBlink"), false).toBool();
    hideTabBarWithOneTab = m_settings->value(QLatin1String("HideTabBarWithOneTab"), false).toBool();
    // For "Motion after paste", 2 (scrolling to bottom) makes more sense
    m_motionAfterPaste = m_settings->value(QLatin1String("MotionAfterPaste"), 2).toInt();
    m_disableBracketedPasteMode = m_settings->value(QLatin1String("DisableBracketedPasteMode"), false).toBool();

    /* fixed tabs width */
    fixedTabWidth = m_settings->value(QLatin1String("FixedTabWidth"), false).toBool();
    fixedTabWidthValue = m_settings->value(QLatin1String("FixedTabWidthValue"), 190).toInt();
    /* tabs features */
    showCloseTabButton = m_settings->value(QLatin1String("ShowCloseTabButton"), true).toBool();
    closeTabOnMiddleClick = m_settings->value(QLatin1String("CloseTabOnMiddleClick"), true).toBool();

    /* toggles */
    borderless = m_settings->value(QLatin1String("Borderless"), true).toBool();
    tabBarless = m_settings->value(QLatin1String("TabBarless"), false).toBool();
    menuVisible = m_settings->value(QLatin1String("MenuVisible"), false).toBool();
    boldIntense = m_settings->value(QLatin1String("BoldIntense"), true).toBool();
    noMenubarAccel = m_settings->value(QLatin1String("NoMenubarAccel"), true).toBool();
    askOnExit = m_settings->value(QLatin1String("AskOnExit"), true).toBool();
    saveSizeOnExit = m_settings->value(QLatin1String("SaveSizeOnExit"), true).toBool();
    savePosOnExit = m_settings->value(QLatin1String("SavePosOnExit"), true).toBool();
    saveStateOnExit = m_settings->value(QLatin1String("SaveStateOnExit"), true).toBool();
    useCWD = m_settings->value(QLatin1String("UseCWD"), true).toBool();
    m_openNewTabRightToActiveTab = m_settings->value(QLatin1String("OpenNewTabRightToActiveTab"), false).toBool();
    audibleBell = m_settings->value(QLatin1String("AudibleBell"), false).toBool();
    term = m_settings->value(QLatin1String("Term"), QLatin1String("xterm-256color")).toString();
    handleHistoryCommand = m_settings->value(QLatin1String("HandleHistory")).toString();

    // bookmarks
    useBookmarks = m_settings->value(QLatin1String("UseBookmarks"), false).toBool();
    bookmarksVisible = m_settings->value(QLatin1String("BookmarksVisible"), true).toBool();
    QString s;
    QFileInfo fInfo(m_settings->fileName());
    if (fInfo.exists())
    {
        s = fInfo.canonicalPath() + QString::fromLatin1("/qterminal_bookmarks.xml");
    }
    else
    { // fInfo.canonicalPath() gives "."
        s = m_settings->fileName().section(QLatin1String("/"), 0, -2) + QString::fromLatin1("/qterminal_bookmarks.xml");
    }
    bookmarksFile = m_settings->value(QLatin1String("BookmarksFile"), s).toString();

    terminalsPreset = m_settings->value(QLatin1String("TerminalsPreset"), 0).toInt();

    m_settings->beginGroup(QLatin1String("DropMode"));
    dropShortCut = QKeySequence(m_settings->value(QLatin1String("ShortCut"), QLatin1String("F12")).toString());
    dropLockShortCut = QKeySequence(m_settings->value(QLatin1String("KeepOpenShortCut")).toString());
    dropKeepOpen = m_settings->value(QLatin1String("KeepOpen"), false).toBool();
    dropShowOnStart = m_settings->value(QLatin1String("ShowOnStart"), true).toBool();
    dropWidth = qBound(25, m_settings->value(QLatin1String("Width"), 70).toInt(), 100);
    dropHeight = qBound(25, m_settings->value(QLatin1String("Height"), 38).toInt(), 100);
    m_settings->endGroup();

    changeWindowTitle = m_settings->value(QLatin1String("ChangeWindowTitle"), true).toBool();
    changeWindowIcon = m_settings->value(QLatin1String("ChangeWindowIcon"), true).toBool();
    enabledBidiSupport = m_settings->value(QLatin1String("enabledBidiSupport"), true).toBool();
    useFontBoxDrawingChars = m_settings->value(QLatin1String("UseFontBoxDrawingChars"), false).toBool();

    confirmMultilinePaste = m_settings->value(QLatin1String("ConfirmMultilinePaste"), false).toBool();
    mazePasteGuard = m_settings->value(QLatin1String("MazePasteGuard"), true).toBool();
    mazeLayout = qBound(0, m_settings->value(QLatin1String("MazeLayout"), 1).toInt(), 1);
    mazeGlass = m_settings->value(QLatin1String("MazeGlass"), true).toBool();
    mazeLanguage = m_settings->value(QLatin1String("MazeLanguage"), QStringLiteral("system")).toString();
    trimPastedTrailingNewlines = m_settings->value(QLatin1String("TrimPastedTrailingNewlines"), false).toBool();
    wordCharacters = m_settings->value(QLatin1String("WordCharacters"), QLatin1String(":@-./_~")).toString();

    windowMaximized = m_settings->value(QLatin1String("LastWindowMaximized"), false).toBool();

    swapMouseButtons2and3 = m_settings->value(QLatin1String("SwapMouseButtons2and3"), false).toBool();

    mouseAutoHideDelay = m_settings->value(QLatin1String("MouseAutoHideDelay"), -1).toInt();
    if (mouseAutoHideDelay > 0)
    {
        mouseAutoHideDelay *= 1000;
    }
    else
    {
        mouseAutoHideDelay = -1; // disable (no zero delay)
    }

    prefDialogSize = m_settings->value(QLatin1String("PrefDialogSize")).toSize();
}

void Properties::saveSettings()
{
    m_settings->setValue(QLatin1String("MazeUiVersion"), kMazeUiVersion);
    m_settings->setValue(QLatin1String("guiStyle"), guiStyle);
    m_settings->setValue(QLatin1String("colorScheme"), colorScheme);
    m_settings->setValue(QLatin1String("highlightCurrentTerminal"), highlightCurrentTerminal);
    m_settings->setValue(QLatin1String("focusOnMoueOver"), focusOnMoueOver);
    m_settings->setValue(QLatin1String("showTerminalSizeHint"), showTerminalSizeHint);
    m_settings->setValue(QLatin1String("fontFamily"), font.family());
    m_settings->setValue(QLatin1String("fontSize"), font.pointSize());
    //Clobber legacy setting
    m_settings->remove(QLatin1String("font"));

    m_settings->beginGroup(QLatin1String("Shortcuts"));
    MainWindow *mainWindow = QTerminalApp::Instance()->getWindowList()[0];
    assert(mainWindow != nullptr);

    QMapIterator< QString, QAction * > it(mainWindow->leaseActions());
    while( it.hasNext() )
    {
        it.next();
        QStringList sequenceStrings;
        const auto shortcuts = it.value()->shortcuts();
        for (const QKeySequence &shortcut : shortcuts)
            sequenceStrings.append(shortcut.toString());
        m_settings->setValue(it.key(), sequenceStrings.join(QLatin1Char('|')));
    }
    m_settings->endGroup();

    m_settings->setValue(QLatin1String("MainWindow/size"), mainWindowSize);
    m_settings->setValue(QLatin1String("MainWindow/fixedSize"), fixedWindowSize);
    m_settings->setValue(QLatin1String("MainWindow/pos"), mainWindowPosition);
    m_settings->setValue(QLatin1String("MainWindow/state"), mainWindowState);

    m_settings->setValue(QLatin1String("HistoryLimited"), historyLimited);
    m_settings->setValue(QLatin1String("HistoryLimitedTo"), historyLimitedTo);

    m_settings->setValue(QLatin1String("emulation"), emulation);

    // sessions
    m_settings->beginWriteArray(QLatin1String("Sessions"));
    int i = 0;
    Sessions::iterator sit = sessions.begin();
    while (sit != sessions.end())
    {
        m_settings->setArrayIndex(i);
        m_settings->setValue(QLatin1String("name"), sit.key());
        m_settings->setValue(QLatin1String("state"), sit.value());
        ++sit;
        ++i;
    }
    m_settings->endArray();

    m_settings->setValue(QLatin1String("TerminalMargin"), terminalMargin);
    m_settings->setValue(QLatin1String("TerminalTransparency"), termTransparency);
    m_settings->setValue(QLatin1String("TerminalBackgroundImage"), backgroundImage);
    m_settings->setValue(QLatin1String("TerminalBackgroundMode"), backgroundMode);
    m_settings->setValue(QLatin1String("ScrollbarPosition"), scrollBarPos);
    m_settings->setValue(QLatin1String("TabsPosition"), tabsPos);
    m_settings->setValue(QLatin1String("KeyboardCursorShape"), keyboardCursorShape);
    m_settings->setValue(QLatin1String("KeyboardCursorBlink"), keyboardCursorBlink);
    m_settings->setValue(QLatin1String("HideTabBarWithOneTab"), hideTabBarWithOneTab);
    m_settings->setValue(QLatin1String("MotionAfterPaste"), m_motionAfterPaste);
    m_settings->setValue(QLatin1String("DisableBracketedPasteMode"), m_disableBracketedPasteMode);

    m_settings->setValue(QLatin1String("FixedTabWidth"), fixedTabWidth);
    m_settings->setValue(QLatin1String("FixedTabWidthValue"), fixedTabWidthValue);
    m_settings->setValue(QLatin1String("ShowCloseTabButton"), showCloseTabButton);
    m_settings->setValue(QLatin1String("CloseTabOnMiddleClick"), closeTabOnMiddleClick);

    m_settings->setValue(QLatin1String("Borderless"), borderless);
    m_settings->setValue(QLatin1String("TabBarless"), tabBarless);
    m_settings->setValue(QLatin1String("BoldIntense"), boldIntense);
    m_settings->setValue(QLatin1String("NoMenubarAccel"), noMenubarAccel);
    m_settings->setValue(QLatin1String("MenuVisible"), menuVisible);
    m_settings->setValue(QLatin1String("AskOnExit"), askOnExit);
    m_settings->setValue(QLatin1String("SavePosOnExit"), savePosOnExit);
    m_settings->setValue(QLatin1String("SaveSizeOnExit"), saveSizeOnExit);
    m_settings->setValue(QLatin1String("SaveStateOnExit"), saveStateOnExit);
    m_settings->setValue(QLatin1String("UseCWD"), useCWD);
    m_settings->setValue(QLatin1String("OpenNewTabRightToActiveTab"), m_openNewTabRightToActiveTab);
    m_settings->setValue(QLatin1String("AudibleBell"), audibleBell);
    m_settings->setValue(QLatin1String("Term"), term);
    m_settings->setValue(QLatin1String("HandleHistory"), handleHistoryCommand);

    // bookmarks
    m_settings->setValue(QLatin1String("UseBookmarks"), useBookmarks);
    m_settings->setValue(QLatin1String("BookmarksVisible"), bookmarksVisible);
    m_settings->setValue(QLatin1String("BookmarksFile"), bookmarksFile);

    m_settings->setValue(QLatin1String("TerminalsPreset"), terminalsPreset);

    m_settings->beginGroup(QLatin1String("DropMode"));
    m_settings->setValue(QLatin1String("ShortCut"), dropShortCut.toString());
    m_settings->setValue(QLatin1String("KeepOpenShortCut"), dropLockShortCut.toString());
    m_settings->setValue(QLatin1String("KeepOpen"), dropKeepOpen);
    m_settings->setValue(QLatin1String("ShowOnStart"), dropShowOnStart);
    m_settings->setValue(QLatin1String("Width"), dropWidth);
    m_settings->setValue(QLatin1String("Height"), dropHeight);
    m_settings->endGroup();

    m_settings->setValue(QLatin1String("ChangeWindowTitle"), changeWindowTitle);
    m_settings->setValue(QLatin1String("ChangeWindowIcon"), changeWindowIcon);
    m_settings->setValue(QLatin1String("enabledBidiSupport"), enabledBidiSupport);
    m_settings->setValue(QLatin1String("UseFontBoxDrawingChars"), useFontBoxDrawingChars);

    m_settings->setValue(QLatin1String("ConfirmMultilinePaste"), confirmMultilinePaste);
    m_settings->setValue(QLatin1String("MazePasteGuard"), mazePasteGuard);
    m_settings->setValue(QLatin1String("MazeLayout"), mazeLayout);
    m_settings->setValue(QLatin1String("MazeGlass"), mazeGlass);
    m_settings->setValue(QLatin1String("MazeLanguage"), mazeLanguage);
    m_settings->setValue(QLatin1String("TrimPastedTrailingNewlines"), trimPastedTrailingNewlines);
    m_settings->setValue(QLatin1String("WordCharacters"), wordCharacters);

    m_settings->setValue(QLatin1String("LastWindowMaximized"), windowMaximized);
    m_settings->setValue(QLatin1String("SwapMouseButtons2and3"), swapMouseButtons2and3);

    int autoDelay = mouseAutoHideDelay;
    if (autoDelay > 0)
    {
        autoDelay /= 1000;
    }
    else
    {
        autoDelay = 0; // means disabling when saved
    }
    m_settings->setValue(QLatin1String("MouseAutoHideDelay"), autoDelay);

    m_settings->setValue(QLatin1String("PrefDialogSize"), prefDialogSize);

    // the config file may be created now
    if (!m_watcher->files().contains(m_settings->fileName()))
    {
        m_settings->sync();
        m_watcher->addPath(m_settings->fileName());
    }
}

int Properties::versionComparison(const QString &v1, const QString &v2)
{
    int res = 0;
    QStringList list1 = v1.split(QLatin1String("."));
    QStringList list2 = v2.split(QLatin1String("."));
    int N = qMin(list1.size(), list2.size());
    for (int i = 0; i < N; ++i)
    {
        int n1 = list1.at(i).toInt();
        int n2 = list2.at(i).toInt();
        if (n1 != n2)
        {
            if (n1 < n2)
                res = -1;
            else
                res = 1;
            break;
        }
    }
    if (res == 0 && list1.size() > list2.size())
        res = -1;
    return res;
}

void Properties::migrate_settings()
{
    // Deal with rearrangements of settings.
    // If this method becomes unbearably huge we should look at the config-update
    // system used by kde and razor.
    QSettings settings;
    QString lastVersion = settings.value(QLatin1String("version"), QLatin1String("0.0.0")).toString();
    QString currentVersion(QLatin1String(QTERMINAL_VERSION));
    if (versionComparison(currentVersion, lastVersion) < 0)
    {
        qDebug() << "Warning: Configuration file was written by a newer version "
                 << "of QTerminal. Some settings might be incompatible.";
    }

    if (versionComparison(lastVersion, QLatin1String("0.4.0")) < 0)
    {
        // ===== Paste Selection -> Paste Clipboard =====
        settings.beginGroup(QLatin1String("Shortcuts"));
        if(!settings.contains(QLatin1String(PASTE_CLIPBOARD)))
        {
            QString value = settings.value(QLatin1String("Paste Selection"), QLatin1String(PASTE_CLIPBOARD_SHORTCUT)).toString();
            settings.setValue(QLatin1String(PASTE_CLIPBOARD), value);
        }
        settings.remove(QLatin1String("Paste Selection"));
        settings.endGroup();
    }

    if (versionComparison(lastVersion, QLatin1String("0.6.0")) <= 0)
    {
        // ===== AlwaysShowTabs -> HideTabBarWithOneTab =====
        if(!settings.contains(QLatin1String("HideTabBarWithOneTab")))
        {
            QString hideValue = settings.value(QLatin1String("AlwaysShowTabs"), false).toString();
            settings.setValue(QLatin1String("HideTabBarWithOneTab"), hideValue);
        }
        settings.remove(QLatin1String("AlwaysShowTabs"));

        // ===== termOpacity -> TerminalTransparency =====
        if(!settings.contains(QLatin1String("TerminalTransparency")))
        {
            int termOpacityValue = settings.value(QLatin1String("termOpacity"), 100).toInt();
            termOpacityValue = termOpacityValue == 99  ? 100 : termOpacityValue;
            settings.setValue(QLatin1String("TerminalTransparency"), 100 - termOpacityValue);
        }
        settings.remove(QLatin1String("termOpacity"));
        // geometry -> size, pos
        if (!settings.contains(QLatin1String("MainWindow/size")) && settings.contains(QLatin1String("MainWindow/geometry")))
        {
            QWidget geom;
            geom.restoreGeometry(settings.value(QLatin1String("MainWindow/geometry")).toByteArray());
            settings.setValue(QLatin1String("MainWindow/size"), geom.size());
            settings.setValue(QLatin1String("MainWindow/pos"), geom.pos());
            settings.setValue(QLatin1String("MainWindow/isMaximized"), geom.isMaximized());
            settings.remove(QLatin1String("MainWindow/geometry"));
        }
    }

    if (currentVersion > lastVersion)
        settings.setValue(QLatin1String("version"), currentVersion);
}

void Properties::removeAccelerator(QString& str)
{
    // Chinese, Japanese,...
    static const QRegularExpression regexp{u"\\s*\\(&[a-zA-Z0-9]\\)\\s*"_s};
    str.remove(regexp);
    // other languages
    str.remove(QLatin1Char('&'));
}

QString Properties::getShortcut(const QString &name, const QString &defaultShortcut) const
{
    m_settings->beginGroup(QStringLiteral("Shortcuts"));
    QString sequence = m_settings->value(name, defaultShortcut).toString();
    m_settings->endGroup();
    return sequence;
}

QString Properties::configDir() const
{
    return QFileInfo(m_settings->fileName()).absoluteDir().canonicalPath();
}

QString Properties::profile() const
{
    return filename;
}

