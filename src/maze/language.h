/***************************************************************************
 *   Maze Terminal — interface language.                                   *
 *   Copyright (C) 2026 Berk Küçük <berkkucukk@proton.me>                  *
 *   GPL-2.0-or-later, like the rest of this program.                      *
 ***************************************************************************/
#ifndef MAZE_LANGUAGE_H
#define MAZE_LANGUAGE_H

#include <QList>
#include <QString>

class QApplication;
class QComboBox;

/*
 * The languages Maze ships, in the website's order and grouped by script.
 * The setting is "system" (the default: follow the language the system was
 * installed in) or one of these codes. A system language Maze does not ship
 * falls back to English, so every window is either fully translated or
 * fully English — never QTerminal's half-translated extras.
 */
namespace Maze {

struct Language {
    QString code;    // "pt_BR"
    QString native;  // "Português (Brasil)"
    QString script;  // "Latin"
};

const QList<Language> &languages();

// A supported code for any locale spelling ("de_AT.UTF-8", "zh-hk"), or "".
QString normalizeLanguage(const QString &code);

// The language to show for a setting value: the code itself, or for
// "system" (and anything unknown) the system's language, else "en".
QString resolveLanguage(const QString &setting);

// Load and install the translations for the setting; sets the layout
// direction (right-to-left for Arabic and Persian). Call once at start-up.
void installLanguage(QApplication *app, const QString &setting);

// "System default" first, then every language, a separator between scripts.
void fillLanguageCombo(QComboBox *combo, const QString &setting);

} // namespace Maze

#endif
