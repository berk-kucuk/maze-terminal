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

#include <QMenu>
#include <QVBoxLayout>
#include <QPainter>
#include <QDesktopServices>
#include <QMessageBox>
#include <QPushButton>
#include <QAbstractButton>
#include <QMouseEvent>
#include <cassert>

#ifdef HAVE_QDBUS
    #include <QtDBus/QtDBus>
    #include "termwidgetholder.h"
    #include "terminaladaptor.h"
#endif

#ifdef HAVE_LIBCANBERRA
    #include <canberra.h>
#endif

#include "mainwindow.h"
#include "termwidget.h"
#include "config.h"
#include "properties.h"
#include "qterminalapp.h"
#include "maze/pasteguard.h"
#include "maze/pastedialog.h"

#include <QClipboard>
#include <QFile>
#include <QMimeData>
#include <QDropEvent>

static int TermWidgetCount = 0;


TermWidgetImpl::TermWidgetImpl(TerminalConfig &cfg, QWidget * parent)
    : QTermWidget(0, parent)
#ifdef HAVE_LIBCANBERRA
    , libcanberra_context(nullptr)
#endif
{
    TermWidgetCount++;
    QString name(QStringLiteral("TermWidget_%1"));
    setObjectName(name.arg(TermWidgetCount));

    setFlowControlEnabled(FLOW_CONTROL_ENABLED);
    setFlowControlWarningEnabled(FLOW_CONTROL_WARNING_ENABLED);

    m_hasCommand = cfg.hasCommand();
    m_kind = cfg.mazeKind();

    propertiesChanged();

    setWorkingDirectory(cfg.getWorkingDirectory());

    QStringList mazeEnv;
    QStringList shell = cfg.getShell(&mazeEnv);
    if (!shell.isEmpty())
    {
        setShellProgram(shell.at(0));
        shell.removeAt(0);
        if (!shell.isEmpty())
            setArgs(shell);
    }

    QStringList env{QStringLiteral("TERM=%1").arg(Properties::Instance()->term)};
    if (m_kind == MazeKind::Incognito || m_kind == MazeKind::Tor)
    {
        // bash and zsh both write history to $HISTFILE (oh-my-zsh only sets
        // it when it is empty), so nothing typed here reaches the disk. A Tor
        // tab is private too: what was run over Tor stays off the disk.
        env << QStringLiteral("HISTFILE=/dev/null") << QStringLiteral("MAZE_INCOGNITO=1")
            // The shell's own files may set HISTFILE again; for zsh and bash
            // the private start-up files (TerminalConfig::getShell) turn it
            // back off after them. fish keeps no history in private mode.
            << QStringLiteral("fish_private_mode=1")
            // Programs that keep a history file of their own.
            << QStringLiteral("LESSHISTFILE=-")
            << QStringLiteral("NODE_REPL_HISTORY=")
            << QStringLiteral("PYTHON_HISTORY=/dev/null")   // Python 3.13+
            << QStringLiteral("SQLITE_HISTORY=/dev/null")
            << QStringLiteral("PSQL_HISTORY=/dev/null")
            << QStringLiteral("MYSQL_HISTFILE=/dev/null")
            << QStringLiteral("REDISCLI_HISTFILE=/dev/null");
    }
    env << mazeEnv;
    setEnvironment(env);

    setMotionAfterPasting(Properties::Instance()->m_motionAfterPaste);
    disableBracketedPasteMode(Properties::Instance()->m_disableBracketedPasteMode);

    setContextMenuPolicy(Qt::CustomContextMenu);

    if(Properties::Instance()->swapMouseButtons2and3)
    {
        // Through the paste guard, like a middle click.
        connect(this, &QWidget::customContextMenuRequested,
                this, [this] { guardedPaste(true); });
    }
    else
    {
        connect(this, &QWidget::customContextMenuRequested,
                this, &TermWidgetImpl::customContextMenuCall);
    }

    connect(this, &QTermWidget::urlActivated, this, &TermWidgetImpl::activateUrl);
    connect(this, &QTermWidget::bell, this, &TermWidgetImpl::bell);

    startShellProgram();
}

void TermWidgetImpl::guardedPaste(bool selection)
{
    const QClipboard::Mode mode = selection ? QClipboard::Selection : QClipboard::Clipboard;
    const QString text = QApplication::clipboard()->text(mode);
    if (!Properties::Instance()->mazePasteGuard || text.isEmpty())
    {
        selection ? pasteSelection() : pasteClipboard();
        return;
    }
    const Maze::PasteVerdict verdict = verdictFor(text, bracketedPasteActive());
    if (verdict.level == Maze::PasteVerdict::Clean)
    {
        pasteText(text);
        return;
    }
    // From here on the text that was checked is the text that is pasted.
    // The clipboard is not read again: while the dialog is open any program
    // can replace it, and the user would approve one text and get another.
    switch (Maze::PasteDialog::ask(text, verdict, bracketedPasteActive(), window()))
    {
    case Maze::PasteDialog::AsIs:
        pasteText(text, false);
        break;
    case Maze::PasteDialog::Cleaned:
    {
        const QString cleaned = Maze::PasteGuard::clean(text);
        // The poisoned text is not left on the clipboard to paste elsewhere.
        QApplication::clipboard()->setText(cleaned, mode);
        pasteText(cleaned, false);
        break;
    }
    case Maze::PasteDialog::Cancel:
        break;
    }
    setFocus();
}

Maze::PasteVerdict TermWidgetImpl::verdictFor(const QString &text, bool bracketed) const
{
    return Maze::PasteGuard::inspect(text, bracketed);
}

QString TermWidgetImpl::dropText(const QMimeData *md)
{
    // What the library would type for this drop: files and links as quoted
    // words, anything else as it is.
    if (!md->hasUrls())
        return md->text();
    QString out;
    const QList<QUrl> urls = md->urls();
    for (const QUrl &url : urls)
    {
        QString word = url.isLocalFile() ? url.toLocalFile() : url.toString();
        const QChar q(QLatin1Char('\''));
        out += q + word.replace(q, QLatin1String("'\\''")) + q + QLatin1Char(' ');
    }
    return out;
}

bool TermWidgetImpl::guardedDrop(const QMimeData *md)
{
    // Returns true when the drop was handled here (and must not reach the
    // library). A file name can hold a line break or an escape sequence as
    // well as a text can, so dropped files are checked too.
    if (!Properties::Instance()->mazePasteGuard || !md || !(md->hasText() || md->hasUrls()))
        return false;
    const QString text = dropText(md);
    if (text.isEmpty())
        return false;
    const bool bracketed = bracketedPasteActive();
    const Maze::PasteVerdict verdict = verdictFor(text, bracketed);
    if (verdict.level == Maze::PasteVerdict::Clean)
    {
        // A clean text drop is pasted like a paste, bracketed when the
        // program asked for it (the library would type it in unbracketed).
        if (md->hasUrls())
            return false;
        pasteText(text);
        setFocus();
        return true;
    }
    switch (Maze::PasteDialog::ask(text, verdict, bracketed, window()))
    {
    case Maze::PasteDialog::AsIs:
        pasteText(text, false);
        break;
    case Maze::PasteDialog::Cleaned:
        pasteText(Maze::PasteGuard::clean(text), false);
        break;
    case Maze::PasteDialog::Cancel:
        break;
    }
    setFocus();
    return true;
}

bool TermWidgetImpl::foregroundIsRoot()
{
    const int pid = getForegroundProcessId();
    if (pid <= 0)
        return false;
    QFile status(QStringLiteral("/proc/%1/status").arg(pid));
    if (!status.open(QIODevice::ReadOnly))
        return false;
    const QList<QByteArray> lines = status.readAll().split('\n');
    for (const QByteArray &line : lines)
    {
        if (line.startsWith("Uid:"))
        {
            // Uid: real effective saved fs — root in any of the first two.
            const QList<QByteArray> f = line.simplified().split(' ');
            return (f.size() > 2) && (f.at(1) == "0" || f.at(2) == "0");
        }
    }
    return false;
}

TermWidgetImpl::~TermWidgetImpl()
{
#ifdef HAVE_LIBCANBERRA
    if (libcanberra_context) {
        ca_context_destroy (libcanberra_context);
    }
#endif
}

void TermWidgetImpl::propertiesChanged()
{
    setMargin(Properties::Instance()->terminalMargin);
    setColorScheme(Properties::Instance()->colorScheme);
    setTerminalFont(Properties::Instance()->font);
    setMotionAfterPasting(Properties::Instance()->m_motionAfterPaste);
    disableBracketedPasteMode(Properties::Instance()->m_disableBracketedPasteMode);
    setConfirmMultilinePaste(Properties::Instance()->confirmMultilinePaste);
    setWordCharacters(Properties::Instance()->wordCharacters);
    autoHideMouseAfter(Properties::Instance()->mouseAutoHideDelay);
    setTrimPastedTrailingNewlines(Properties::Instance()->trimPastedTrailingNewlines);
    setTerminalSizeHint(Properties::Instance()->showTerminalSizeHint);

    if (Properties::Instance()->historyLimited)
    {
        setHistorySize(Properties::Instance()->historyLimitedTo);
    }
    else
    {
        // Unlimited history
        setHistorySize(-1);
    }

    setKeyBindings(Properties::Instance()->emulation);
    setTerminalOpacity(1.0 - Properties::Instance()->termTransparency/100.0);
    setTerminalBackgroundImage(Properties::Instance()->backgroundImage);
    setTerminalBackgroundMode(Properties::Instance()->backgroundMode);
    setBidiEnabled(Properties::Instance()->enabledBidiSupport);
    setDrawLineChars(!Properties::Instance()->useFontBoxDrawingChars);
    setBoldIntense(Properties::Instance()->boldIntense);

    /* be consequent with qtermwidget.h here */
    switch(Properties::Instance()->scrollBarPos) {
    case 0:
        setScrollBarPosition(QTermWidget::NoScrollBar);
        break;
    case 1:
        setScrollBarPosition(QTermWidget::ScrollBarLeft);
        break;
    case 2:
    default:
        setScrollBarPosition(QTermWidget::ScrollBarRight);
        break;
    }

    switch(Properties::Instance()->keyboardCursorShape) {
    case 1:
        setKeyboardCursorShape(QTermWidget::KeyboardCursorShape::UnderlineCursor);
        break;
    case 2:
        setKeyboardCursorShape(QTermWidget::KeyboardCursorShape::IBeamCursor);
        break;
    default:
    case 0:
        setKeyboardCursorShape(QTermWidget::KeyboardCursorShape::BlockCursor);
        break;
    }

    setBlinkingCursor(Properties::Instance()->keyboardCursorBlink);

    update();
}

void TermWidgetImpl::customContextMenuCall(const QPoint & pos)
{
    auto mainWindow = findParent<MainWindow>(this);
    if (mainWindow == nullptr)
    {
        return;
    }
    QMenu menu(mainWindow);
    QMap<QString, QAction*> actions = mainWindow->leaseActions();

    QList<QAction*> extraActions = filterActions(pos);
    for (auto& action : extraActions)
    {
        menu.addAction(action);
    }

    if (!actions.isEmpty())
    {
        menu.addSeparator();
    }

    menu.addAction(actions[QStringLiteral(COPY_SELECTION)]);
    menu.addAction(actions[QStringLiteral(PASTE_CLIPBOARD)]);
    menu.addAction(actions[QStringLiteral(PASTE_SELECTION)]);
    menu.addAction(actions[QStringLiteral(ZOOM_IN)]);
    menu.addAction(actions[QStringLiteral(ZOOM_OUT)]);
    menu.addAction(actions[QStringLiteral(ZOOM_RESET)]);
    menu.addSeparator();
    menu.addAction(actions[QStringLiteral(CLEAR_TERMINAL)]);
    menu.addAction(actions[QStringLiteral(SPLIT_HORIZONTAL)]);
    menu.addAction(actions[QStringLiteral(SPLIT_VERTICAL)]);
    // warning TODO/FIXME: disable the action when there is only one terminal
    menu.addAction(actions[QStringLiteral(SUB_COLLAPSE)]);
    menu.addSeparator();
    menu.addAction(actions[QStringLiteral(TOGGLE_MENU)]);
    menu.addAction(actions[QStringLiteral(TOGGLE_BOOKMARKS)]);
    menu.addAction(actions[QStringLiteral(HIDE_WINDOW_BORDERS)]);
    menu.addAction(actions[QStringLiteral(PREFERENCES)]);

    // The disabled actions should be updated before showing the menu because
    // the "Actions" menu of the main window may have not been shown yet.
    mainWindow->updateDisabledActions();

    menu.exec(mapToGlobal(pos));
}

void TermWidgetImpl::zoomIn()
{
    QTermWidget::zoomIn();
// note: do not save zoom here due the #74 Zoom reset option resets font back to Monospace
//    Properties::Instance()->font = getTerminalFont();
//    Properties::Instance()->saveSettings();
}

void TermWidgetImpl::zoomOut()
{
    QTermWidget::zoomOut();
// note: do not save zoom here due the #74 Zoom reset option resets font back to Monospace
//    Properties::Instance()->font = getTerminalFont();
//    Properties::Instance()->saveSettings();
}

void TermWidgetImpl::zoomReset()
{
// note: do not save zoom here due the #74 Zoom reset option resets font back to Monospace
//    Properties::Instance()->font = Properties::Instance()->font;
    setTerminalFont(Properties::Instance()->font);
//    Properties::Instance()->saveSettings();
}

void TermWidgetImpl::activateUrl(const QUrl & url, bool fromContextMenu) {
    if (!(QApplication::keyboardModifiers() & Qt::ControlModifier || fromContextMenu))
        return;
    // A Tor tab's shell has no way out but Tor; the browser that opens the
    // link does — it would fetch the address over the normal connection.
    // A local file or an e-mail address goes no further than this computer.
    const bool network = !url.isLocalFile() && url.scheme() != QLatin1String("mailto");
    if (m_kind == MazeKind::Tor && network)
    {
        QMessageBox box(QMessageBox::Warning, tr("Open this link outside Tor?"),
                        tr("This is a Tor tab, but the link would open in your usual browser, "
                           "over your normal connection — not through Tor.\n\n%1")
                            .arg(url.toDisplayString()),
                        QMessageBox::NoButton, window());
        QPushButton *copy = box.addButton(tr("Copy link"), QMessageBox::AcceptRole);
        QPushButton *open = box.addButton(tr("Open outside Tor"), QMessageBox::DestructiveRole);
        box.addButton(QMessageBox::Cancel);
        box.setDefaultButton(copy);
        box.exec();
        if (box.clickedButton() == copy)
            QApplication::clipboard()->setText(url.toString());
        else if (box.clickedButton() == open)
            QDesktopServices::openUrl(url);
        return;
    }
    QDesktopServices::openUrl(url);
}

void TermWidgetImpl::bell() {
    if (Properties::Instance()->audibleBell) {
#ifdef HAVE_LIBCANBERRA
        if (!libcanberra_context) {
            ca_context_create (&libcanberra_context);
        }
        ca_context_play (libcanberra_context, 0,
                         CA_PROP_EVENT_ID, "bell-terminal",
                         NULL);
#else
        qWarning() << "Bell! But QTerminal is not built with libcanberra, so there's no sound.";
#endif
    }
}

bool TermWidget::eventFilter(QObject * /*obj*/, QEvent * ev)
{
    if (ev->type() == QEvent::MouseButtonPress)
    {
        QMouseEvent *mev = static_cast<QMouseEvent*>(ev);
        if (mev->button() == Qt::MiddleButton)
        {
            if(Properties::Instance()->swapMouseButtons2and3)
            {
                impl()->customContextMenuCall(mev->pos());
            }
            else
            {
                impl()->guardedPaste(true);
            }
            return true;
        }
    }
    else if (ev->type() == QEvent::Drop)
    {
        auto *drop = static_cast<QDropEvent*>(ev);
        const QMimeData *md = drop->mimeData();
        if (impl()->guardedDrop(md))
        {
            drop->acceptProposedAction();
            return true;
        }
    }
    else if ((ev->type() == QEvent::MouseMove
              || ev->type() == QEvent::Enter
              || ev->type() == QEvent::HoverEnter)
             && Properties::Instance()->focusOnMoueOver)
    {
        impl()->setFocus();
    }
    return false;
}

TermWidget::TermWidget(TerminalConfig &cfg, QWidget *parent)
    : QWidget(parent)
    , DBusAddressable(QStringLiteral("/terminals"))
    , m_term(new TermWidgetImpl(cfg, this))
    , m_layout(new QVBoxLayout)
    , m_border(palette().color(QPalette::Window))
{

    #ifdef HAVE_QDBUS
    registerAdapter<TerminalAdaptor, TermWidget>(this);
    #endif

    setFocusProxy(m_term);

    setLayout(m_layout);

    m_layout->addWidget(m_term);
    const auto objs = m_term->children();

    for (QObject *o : objs)
    {
        // Find TerminalDisplay
        if (!o->isWidgetType() || qobject_cast<QWidget*>(o)->isHidden())
        {
            continue;
        }
        o->installEventFilter(this);
    }

    propertiesChanged();

    connect(m_term, &QTermWidget::finished, this, &TermWidget::finished);
    connect(m_term, &QTermWidget::termGetFocus, this, &TermWidget::term_termGetFocus);
    connect(m_term, &QTermWidget::termLostFocus, this, &TermWidget::term_termLostFocus);
    connect(m_term, &QTermWidget::titleChanged, this, [this] { emit termTitleChanged(m_term->title(), m_term->icon()); });
}

void TermWidget::propertiesChanged()
{
    if (Properties::Instance()->highlightCurrentTerminal)
        m_layout->setContentsMargins(2, 2, 2, 2);
    else
        m_layout->setContentsMargins(0, 0, 0, 0);

    m_term->propertiesChanged();
}

void TermWidget::term_termGetFocus()
{
    m_border = palette().color(QPalette::Highlight);
    emit termGetFocus(this);
    update();
}

void TermWidget::term_termLostFocus()
{
    m_border = palette().color(QPalette::Window);
    update();
}

void TermWidget::paintEvent (QPaintEvent *)
{
  if (Properties::Instance()->highlightCurrentTerminal)
    {
      QPainter p(this);
      QPen pen(m_border);
      pen.setWidth(3);
      pen.setBrush(m_border);
      p.setPen(pen);
      p.drawRect(0, 0, width()-1, height()-1);
    }
}

#if HAVE_QDBUS

QDBusObjectPath TermWidget::splitHorizontal(const QHash<QString,QVariant> &termArgs)
{
    TermWidgetHolder *holder = findParent<TermWidgetHolder>(this);
    assert(holder != nullptr);
    TerminalConfig cfg = TerminalConfig::fromDbus(termArgs, this);
    return holder->split(this, Qt::Horizontal, cfg)->getDbusPath();
}

QDBusObjectPath TermWidget::splitVertical(const QHash<QString,QVariant> &termArgs)
{
    TermWidgetHolder *holder = findParent<TermWidgetHolder>(this);
    assert(holder != nullptr);
    TerminalConfig cfg = TerminalConfig::fromDbus(termArgs, this);
    return holder->split(this, Qt::Vertical, cfg)->getDbusPath();
}

QDBusObjectPath TermWidget::getTab()
{
    return findParent<TermWidgetHolder>(this)->getDbusPath();
}

void TermWidget::closeTerminal()
{
    TermWidgetHolder *holder = findParent<TermWidgetHolder>(this);
    holder->splitCollapse(this);
}

void TermWidget::sendText(const QString& text)
{
    // Reached only over D-Bus (org.lxqt.QTerminal.Terminal.sendText): another
    // program typing into this terminal. It used to go straight in, past
    // PasteGuard — and typed into a terminal where sudo was just used, a
    // command runs as root without a password (sudo's grace period belongs
    // to the terminal, not to the program). So it is always shown first,
    // whatever the paste-guard setting.
    if (!impl() || text.isEmpty())
        return;
    Maze::PasteVerdict verdict = impl()->verdictFor(text, false);
    if (verdict.level < Maze::PasteVerdict::Caution)
        verdict.level = Maze::PasteVerdict::Caution;
    verdict.reasons.prepend(tr("Another program is asking to type this into the terminal "
                               "(over D-Bus). Allow it only if you started that yourself."));
    switch (Maze::PasteDialog::ask(text, verdict, false, window()))
    {
    case Maze::PasteDialog::AsIs:
        impl()->sendText(text);
        break;
    case Maze::PasteDialog::Cleaned:
        impl()->sendText(Maze::PasteGuard::clean(text));
        break;
    case Maze::PasteDialog::Cancel:
        break;
    }
}

#endif
