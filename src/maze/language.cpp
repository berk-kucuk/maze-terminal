/***************************************************************************
 *   Maze Terminal — interface language.                                   *
 *   Copyright (C) 2026 Berk Küçük <berkkucukk@proton.me>                  *
 *   GPL-2.0-or-later, like the rest of this program.                      *
 ***************************************************************************/
#include "language.h"

#include <QApplication>
#include <QComboBox>
#include <QLibraryInfo>
#include <QLocale>
#include <QTranslator>

namespace Maze {

const QList<Language> &languages()
{
    static const QList<Language> list = {
        {QStringLiteral("en"), QStringLiteral("English"), QStringLiteral("Latin")},
        {QStringLiteral("tr"), QStringLiteral("Türkçe"), QStringLiteral("Latin")},
        {QStringLiteral("az"), QStringLiteral("Azərbaycanca"), QStringLiteral("Latin")},
        {QStringLiteral("de"), QStringLiteral("Deutsch"), QStringLiteral("Latin")},
        {QStringLiteral("es"), QStringLiteral("Español"), QStringLiteral("Latin")},
        {QStringLiteral("fr"), QStringLiteral("Français"), QStringLiteral("Latin")},
        {QStringLiteral("it"), QStringLiteral("Italiano"), QStringLiteral("Latin")},
        {QStringLiteral("pt_BR"), QStringLiteral("Português (Brasil)"), QStringLiteral("Latin")},
        {QStringLiteral("nl"), QStringLiteral("Nederlands"), QStringLiteral("Latin")},
        {QStringLiteral("pl"), QStringLiteral("Polski"), QStringLiteral("Latin")},
        {QStringLiteral("id"), QStringLiteral("Bahasa Indonesia"), QStringLiteral("Latin")},
        {QStringLiteral("vi"), QStringLiteral("Tiếng Việt"), QStringLiteral("Latin")},
        {QStringLiteral("ru"), QStringLiteral("Русский"), QStringLiteral("Cyrillic")},
        {QStringLiteral("uk"), QStringLiteral("Українська"), QStringLiteral("Cyrillic")},
        {QStringLiteral("ar"), QStringLiteral("العربية"), QStringLiteral("Arabic")},
        {QStringLiteral("fa"), QStringLiteral("فارسی"), QStringLiteral("Arabic")},
        {QStringLiteral("hi"), QStringLiteral("हिन्दी"), QStringLiteral("Devanagari")},
        {QStringLiteral("zh_CN"), QStringLiteral("简体中文"), QStringLiteral("CJK")},
        {QStringLiteral("zh_TW"), QStringLiteral("繁體中文"), QStringLiteral("CJK")},
        {QStringLiteral("ja"), QStringLiteral("日本語"), QStringLiteral("CJK")},
        {QStringLiteral("ko"), QStringLiteral("한국어"), QStringLiteral("CJK")},
    };
    return list;
}

QString normalizeLanguage(const QString &code)
{
    QString c = code.trimmed().section(QLatin1Char('.'), 0, 0)
                    .section(QLatin1Char('@'), 0, 0)
                    .replace(QLatin1Char('-'), QLatin1Char('_')).toLower();
    if (c.isEmpty())
        return {};
    for (const Language &l : languages())
        if (l.code.toLower() == c)
            return l.code;
    if (c == QLatin1String("zh_hk") || c == QLatin1String("zh_mo") || c == QLatin1String("zh_hant"))
        return QStringLiteral("zh_TW");
    const QString base = c.section(QLatin1Char('_'), 0, 0);
    if (base == QLatin1String("pt"))
        return QStringLiteral("pt_BR");
    if (base == QLatin1String("zh"))
        return QStringLiteral("zh_CN");
    for (const Language &l : languages())
        if (l.code == base)
            return l.code;
    return {};
}

QString resolveLanguage(const QString &setting)
{
    const QString chosen = normalizeLanguage(setting);
    if (!chosen.isEmpty())
        return chosen;
    // uiLanguages() follows LANGUAGE, LC_ALL, LC_MESSAGES and LANG, in order.
    for (const QString &ui : QLocale::system().uiLanguages()) {
        const QString code = normalizeLanguage(ui);
        if (!code.isEmpty())
            return code;
    }
    return QStringLiteral("en");
}

void installLanguage(QApplication *app, const QString &setting)
{
    const QString code = resolveLanguage(setting);
    app->setLayoutDirection(code == QLatin1String("ar") || code == QLatin1String("fa")
                                ? Qt::RightToLeft : Qt::LeftToRight);
    if (code == QLatin1String("en"))
        return;

    // Qt's own strings (standard buttons, file dialogs).
    auto *qt = new QTranslator(app);
    if (qt->load(QStringLiteral("qt_") + code, QLibraryInfo::path(QLibraryInfo::TranslationsPath)))
        app->installTranslator(qt);
    else
        delete qt;

#ifdef TRANSLATIONS_DIR
    // QTerminal named its Korean file ko_KR; every other file is the code.
    const QString file = code == QLatin1String("ko") ? QStringLiteral("ko_KR") : code;
    auto *own = new QTranslator(app);
    if (own->load(QStringLiteral("qterminal_") + file, QString::fromUtf8(TRANSLATIONS_DIR)))
        app->installTranslator(own);
    else
        delete own;
#endif
}

void fillLanguageCombo(QComboBox *combo, const QString &setting)
{
    combo->clear();
    combo->addItem(QApplication::translate("Maze::Language", "System default"),
                   QStringLiteral("system"));
    QString group;
    for (const Language &l : languages()) {
        if (l.script != group)
            combo->insertSeparator(combo->count());
        group = l.script;
        combo->addItem(l.native, l.code);
    }
    combo->setMaxVisibleItems(combo->count());
    const int i = combo->findData(normalizeLanguage(setting));
    combo->setCurrentIndex(i < 0 ? 0 : i);
}

} // namespace Maze
