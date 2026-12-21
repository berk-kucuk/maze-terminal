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

#ifndef TERMWIDGET_H
#define TERMWIDGET_H

#include <qtermwidget.h>

#include "terminalconfig.h"
#include "maze/pasteguard.h"

#include <QAction>
#include <QMimeData>
#include "dbusaddressable.h"

class QLabel;
class QTimer;
namespace Maze { class GlyphButton; }

#ifdef HAVE_LIBCANBERRA
// forwarded declaration from <canberra.h>
struct ca_context;
#endif

class TermWidgetImpl : public QTermWidget
{
    Q_OBJECT

//        QMap< QString, QAction * > actionMap;

    public:

        TermWidgetImpl(TerminalConfig &cfg, QWidget * parent=nullptr);
        virtual ~TermWidgetImpl();
        void propertiesChanged();

        bool hasCommand() const {
            return m_hasCommand;
        }

        MazeKind mazeKind() const { return m_kind; }

        // Every paste goes through here: the clipboard (menu, shortcuts),
        // the X selection (middle click) and text dropped on the terminal.
        // Clean text is pasted at once; anything else is shown first.
        void guardedPaste(bool selection);
        bool guardedDrop(const QMimeData *md);
        static QString dropText(const QMimeData *md);
        // PasteGuard's verdict, plus what only the terminal knows: a text of
        // several lines that arrives unbracketed runs line by line.
        Maze::PasteVerdict verdictFor(const QString &text, bool bracketed) const;

        // Whether the program in the foreground runs as root (a root shell,
        // or sudo itself), read from /proc.
        bool foregroundIsRoot();

    signals:
        void renameSession();
        void removeCurrentSession();

    public slots:
        void zoomIn();
        void zoomOut();
        void zoomReset();
        void customContextMenuCall(const QPoint & pos);

    private slots:
        void activateUrl(const QUrl& url, bool fromContextMenu);
        void bell();

    private:
        bool m_hasCommand;
        MazeKind m_kind = MazeKind::Normal;
#ifdef HAVE_LIBCANBERRA
        ca_context* libcanberra_context;
#endif
};


class TermWidget : public QWidget, public DBusAddressable
{
    Q_OBJECT

    TermWidgetImpl * m_term;
    QVBoxLayout * m_layout;
    QColor m_border;
    // Maze: the pane header (split panes) and hide mode.
    QWidget * m_header = nullptr;
    QLabel * m_headerTitle = nullptr;
    Maze::GlyphButton * m_hideButton = nullptr;
    QTimer * m_headerTimer = nullptr;
    QLabel * m_veil = nullptr;
    bool m_textHidden = false;

    public:
        TermWidget(TerminalConfig &cfg, QWidget * parent=nullptr);

        void propertiesChanged();
        QStringList availableKeyBindings() { return m_term->availableKeyBindings(); }

        TermWidgetImpl * impl() { return m_term; }

        // Maze hide mode: blur the terminal so the people around cannot
        // read it. Typing still works.
        void setTextHidden(bool hidden);
        bool isTextHidden() const { return m_textHidden; }
        // The pane header: program, folder, hide and close buttons. Shown
        // when the tab is split, and always in the split layout.
        void setPaneHeaderVisible(bool visible);

        #ifdef HAVE_QDBUS
        QDBusObjectPath splitHorizontal(const QHash<QString,QVariant> &termArgs);
        QDBusObjectPath splitVertical(const QHash<QString,QVariant> &termArgs);
        QDBusObjectPath getTab();
        void sendText(const QString& text);
        void closeTerminal();
        #endif

        bool eventFilter(QObject * obj, QEvent * evt) override;

    signals:
        void finished();
        void renameSession();
        void removeCurrentSession();
        void splitHorizontal(TermWidget * self);
        void splitVertical(TermWidget * self);
        void splitCollapse(TermWidget * self);
        void termGetFocus(TermWidget * self);
        void termTitleChanged(QString titleText, QString icon);

    public slots:

    protected:
        bool focusNextPrevChild(bool) override {
            // prevent focus change with Tab and, especially, Backtab
            return false;
        }
        void paintEvent (QPaintEvent * event) override;
        void resizeEvent(QResizeEvent * event) override;
        void showEvent(QShowEvent * event) override;

    private slots:
        void term_termGetFocus();
        void term_termLostFocus();
        void updatePaneHeader();

    private:
        void placeVeil();
        QWidget * terminalDisplay() const;
        void setHeaderActive(bool active);
};

#endif

