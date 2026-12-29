#include <QDesktopServices>
#include <QClipboard>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocalServer>
#include <QLocalSocket>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickItem>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QRegularExpression>
#include <QTemporaryDir>
#include <QtTest>

#include "backend.h"
#include "selection.h"
#include "theme.h"
#include "translator.h"

namespace {

bool write(const QString &path, const QByteArray &contents) {
    QFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(contents) == contents.size();
}

int lines(const QString &path) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll().count('\n') : 0;
}

// The window's item with this objectName. What a Repeater, ListView or Loader
// makes isn't a QObject child of the window, so findChild never finds it; walk
// the items instead. Popups aren't items: find those with findChild.
QQuickItem *item(QQuickItem *from, const QString &name) {
    for (auto *child : from->childItems()) {
        if (child->objectName() == name)
            return child;
        if (auto *found = item(child, name))
            return found;
    }
    return nullptr;
}

// A hyprctl that answers with response.json beside it and counts its calls.
QString fakeHyprctl(const QString &directory) {
    const QString command = directory + "/hyprctl";
    write(command, "#!/bin/bash\necho >> '" + directory.toUtf8() + "/calls'\ncat '" + directory.toUtf8()
                       + "/response.json'\n");
    QFile::setPermissions(command, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
    return command;
}

QJsonObject readCatalog(const QString &path) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(file.readAll()).object() : QJsonObject();
}

// The placeholders in a text, sorted: %1 to %99, and the count (%n, %Ln).
QStringList placeholders(const QString &text) {
    static const QRegularExpression placeholder("%L?(?:[1-9][0-9]?|n)");
    QStringList found;
    for (auto it = placeholder.globalMatch(text); it.hasNext();)
        found << it.next().captured();
    found.sort();
    return found;
}

// Every text the sources hand to qsTr() or tr(), and whether a call passes it
// a count. It walks the code a token at a time, so a string never hides a
// comment or the other way round, C++'s adjacent literals join, and QML's
// single quotes count. A text that isn't a literal can't be in a catalog.
QMap<QString, bool> translatables(const QString &folder, QStringList *problems) {
    QMap<QString, bool> found;
    for (const QFileInfo &info : QDir(folder).entryInfoList({"*.qml", "*.js", "*.cpp", "*.h"}, QDir::Files)) {
        QFile file(info.filePath());
        if (!file.open(QIODevice::ReadOnly))
            continue;
        const QString code = QString::fromUtf8(file.readAll());
        qsizetype i = 0;
        auto literal = [&](QString *text) {
            const QChar quote = code[i++];
            for (; i < code.size() && code[i] != quote; ++i) {
                if (code[i] == '\\' && i + 1 < code.size()) {
                    const QChar escaped = code[++i];
                    const int digits = escaped == 'u' ? 4 : escaped == 'x' ? 2 : 0;
                    bool hex = false;
                    const ushort unit = code.mid(i + 1, digits).toUShort(&hex, 16);
                    if (digits && hex) {
                        *text += QChar(unit);
                        i += digits;
                    } else {
                        *text += escaped == 'n' ? QChar('\n') : escaped == 't' ? QChar('\t') : escaped;
                    }
                } else {
                    *text += code[i];
                }
            }
            ++i;
        };
        auto skipSpace = [&] {
            while (i < code.size() && code[i].isSpace())
                ++i;
        };
        while (i < code.size()) {
            const QChar c = code[i];
            if (code.mid(i, 2) == "//") {
                i = code.indexOf('\n', i);
                if (i < 0)
                    break;
            } else if (code.mid(i, 2) == "/*") {
                i = code.indexOf("*/", i + 2);
                if (i < 0)
                    break;
                i += 2;
            } else if (c == '"' || c == '\'') {
                QString skipped;
                literal(&skipped);
            } else if (c.isLetter() || c == '_') {
                const qsizetype start = i;
                while (i < code.size() && (code[i].isLetterOrNumber() || code[i] == '_'))
                    ++i;
                const QString word = code.mid(start, i - start);
                skipSpace();
                if ((word != "qsTr" && word != "tr") || i >= code.size() || code[i] != '(')
                    continue;
                ++i;
                skipSpace();
                if (i >= code.size() || (code[i] != '"' && code[i] != '\'')) {
                    *problems << info.fileName() + ": not a literal: " + code.mid(start, 40);
                    continue;
                }
                QString text;
                do {
                    literal(&text);
                    skipSpace();
                } while (i < code.size() && code[i] == '"');
                // The arguments after the text, to the call's closing parenthesis.
                int depth = 0, commas = 0;
                while (i < code.size()) {
                    const QChar d = code[i];
                    if (d == '"' || d == '\'') {
                        QString skipped;
                        literal(&skipped);
                        continue;
                    }
                    if (d == '(' || d == '[' || d == '{')
                        ++depth;
                    else if ((d == ')' || d == ']' || d == '}') && depth-- == 0)
                        break;
                    else if (d == ',' && depth == 0)
                        ++commas;
                    ++i;
                }
                found[text] = found.value(text) || commas >= 2;
            } else {
                ++i;
            }
        }
    }
    return found;
}

} // namespace

class GlassFindTests : public QObject {
    Q_OBJECT

    QUrl openedFile;
    Q_INVOKABLE void recordOpen(const QUrl &url) { openedFile = url; }

private slots:
    void initTestCase() { QQuickStyle::setStyle("Material"); }

    void selectionSocketFitsLongSessionPath() {
        const QString directory = "/run/user/1000/hypr/" + QString(62, QChar('a'));
        QVERIFY(selectionSocket(directory).toUtf8().size() < 107);
    }

    void selectionExpiresOnWindowChange() {
        SelectionState state;
        QVERIFY(!state.available);
        state.selected(true);
        state.event("windowtitle>>123");
        QVERIFY(state.available);
        state.event("activewindowv2>>456");
        QVERIFY(!state.available);
        state.event("activewindowv2>>123");
        QVERIFY(!state.available);
        state.selected(true);
        QVERIFY(state.available);
        state.selected(false);
        QVERIFY(!state.available);
    }

    void primarySelection() {
        QTemporaryDir dir;
        const QString program = dir.filePath("clipboard");
        const QString selection = program + ".selection";
        const QByteArray script = R"(#!/bin/sh
if [ "$*" = "--primary --no-newline --type text" ]; then
    cat "$0.selection"
else
    exit 1
fi
)";
        QVERIFY(write(program, script));
        QVERIFY(QFile::setPermissions(program, QFile::ReadOwner | QFile::ExeOwner | QFile::WriteOwner));
        QVERIFY(write(selection, "6*7"));
        QCOMPARE(readPrimarySelection(program), "6*7");
        QVERIFY(write(selection, "   "));
        QVERIFY(readPrimarySelection(program).isEmpty());
        QCOMPARE(QFileInfo(selection).size(), 3);
        QVERIFY(write(program, "#!/bin/sh\necho stale\nexit 1\n"));
        QVERIFY(readPrimarySelection(program).isEmpty());
    }

    void arithmetic() {
        Backend b;
        b.search(" (2 + 3) * 4^2 ");
        QCOMPARE(b.mode, "calc");
        QCOMPARE(b.rows, QStringList{"80"});
        b.search("12.5%"); QCOMPARE(b.rows, QStringList{"0.125"});
        for (QString query : {"2026", "-42", "2+", "1/0", "2+2 explained"}) {
            b.search(query);
            QCOMPARE(b.mode, "go");
            QCOMPARE(b.rows, QStringList{query});
        }
        b.search("HCALC (2+3)*4^2"); QCOMPARE(b.rows, QStringList{"80"});
        b.search("hcalc 1/0"); QVERIFY(b.rows.isEmpty());
        b.search("hcalc 2+"); QVERIFY(b.rows.isEmpty());
        b.search("hcalc 50% * 80"); QCOMPARE(b.rows, QStringList{"40"});
    }
    void dictionary() {
        Backend b;
        b.search("hdict");
        QCOMPARE(b.mode, "dict");
        QVERIFY(b.rows.isEmpty());
        b.search("HDICT Bank");
        QVERIFY(b.rows.size() > 2);
        QCOMPARE(b.rows.size(), b.meanings.size());
        QCOMPARE(b.meanings.first().toMap()["part"].toString(), "noun");
        b.search("hdict curious");
        QVERIFY(!b.meanings.isEmpty());
        const auto detail = b.meanings.first().toMap();
        for (const auto key : {"ipa", "origin", "example", "synonyms", "antonyms"})
            QVERIFY2(!detail[key].toString().isEmpty(), key);
        b.search("hdict rizz");
        QVERIFY(!b.meanings.isEmpty());
        QVERIFY(b.meanings.first().toMap()["usage"].toString().contains("slang"));
        b.search("hdict ice   cream");
        QVERIFY(!b.rows.isEmpty());
        QCOMPARE(b.headword, "ice cream");
        b.search("hdict children");
        QCOMPARE(b.headword, "child");
        b.search("hdict elephants");
        QVERIFY(!b.rows.isEmpty());
        b.search("hdict zzzzunknownword");
        QVERIFY(b.rows.isEmpty());
        QVERIFY(b.meanings.isEmpty());
        b.search("hdictionary");
        QCOMPARE(b.mode, "go");
    }
    void sectionHistory() {
        QTemporaryDir dir;
        const auto path = dir.filePath("history");
        Backend b(dir.path(), {}, path);
        b.search("plain Google query");
        b.flushRecent();
        b.search("hcalc 5+");
        b.flushRecent();
        b.search("hdict missingzzzzzzz");
        b.flushRecent();
        QVERIFY(b.recentItems().isEmpty());
        b.search("hcalc 3*7");
        QTRY_COMPARE(b.recentItems()["calc"].toList().size(), 1);
        b.search("hcalc 3*7");
        b.flushRecent();
        b.search("hdict curious");
        b.activate(1);
        const QString definition = b.rows.at(1);
        b.search("hdict CURIOUS");
        b.flushRecent();
        QVERIFY(write(dir.filePath("example.txt"), "test"));
        b.search("hfile example");
        QTRY_COMPARE(b.rows.size(), 1);
        b.flushRecent();
        Backend reopened(dir.path(), {}, path);
        const auto saved = reopened.recentItems();
        QCOMPARE(saved.size(), 3);
        QCOMPARE(saved["calc"].toList().size(), 1);
        QCOMPARE(saved["calc"].toList().first().toMap()["result"].toString(), "21");
        QCOMPARE(saved["dict"].toList().size(), 1);
        QCOMPARE(saved["dict"].toList().first().toMap()["result"].toString(), definition);
        QCOMPARE(saved["file"].toList().first().toMap()["result"].toString(), dir.filePath("example.txt"));
        QVERIFY(reopened.history().isEmpty());
        reopened.search("hfile");
        QVERIFY(reopened.removeRecent("example"));
        QVERIFY(QFile::exists(dir.filePath("example.txt")));
        reopened.search("hcalc");
        QVERIFY(reopened.removeRecent(""));
        Backend after({}, {}, path);
        QVERIFY(after.recentItems()["file"].toList().isEmpty());
        QVERIFY(after.recentItems()["calc"].toList().isEmpty());
        QCOMPARE(after.recentItems()["dict"].toList().size(), 1);
    }
    void routes() {
        Backend b;
        b.search("HAI how"); QCOMPARE(b.mode, "ai");
        b.search("a+b"); QCOMPARE(b.rows, QStringList{"a+b"});
        for (QString query : {"go cats", "ai how", "calc 2+2", "hair", "hfiles"}) {
            b.search(query);
            QCOMPARE(b.mode, "go");
            QCOMPARE(b.rows, QStringList{query});
        }
        b.search("hfile");
        QCOMPARE(b.mode, "file");
        QVERIFY(b.rows.isEmpty());
    }
    void adaptiveRoutes() {
        Backend b;
        for (QString query : {"hyprland.lua", "~/notes.md", "/etc/hosts"}) {
            b.search(query);
            QCOMPARE(b.mode, "file");
        }
        b.search("define ephemeral");
        QCOMPARE(b.mode, "dict");
        QCOMPARE(b.headword, "ephemeral");
        b.search("ephemeral meaning");
        QCOMPARE(b.mode, "dict");
        QCOMPARE(b.headword, "ephemeral");

        for (QString query : {"how do I configure hyprland?", "explain quantum tunneling in simple terms"}) {
            b.search(query);
            QCOMPARE(b.mode, "ai");
        }
        for (QString query : {"github.com", "https://archlinux.org", "rustlang"}) {
            b.search(query);
            QCOMPARE(b.mode, "go");
        }
        b.search("how do I configure hyprland?", false);
        QCOMPARE(b.mode, "go");
    }
    void appSearch() {
        Backend b;
        b.search("kitty");
        QCOMPARE(b.mode, "app");
        QVERIFY(!b.rows.isEmpty());
        QVERIFY(!b.appResults.isEmpty());
        b.search("happ kitty");
        QCOMPARE(b.mode, "app");
        QVERIFY(!b.rows.isEmpty());
        b.search("kitty", false);
        QCOMPARE(b.mode, "go");
    }
    void files() {
        QTemporaryDir dir;
        QVERIFY(write(dir.filePath("glass example.txt"), "test"));
        Backend b(dir.path()); b.search("hfile example glass");
        QTRY_COMPARE(b.rows, QStringList{dir.filePath("glass example.txt")});
    }

    void themeFallsBack() {
        QTemporaryDir dir;
        Theme theme(dir.path());
        QCOMPARE(theme.accent(), QColor("#FFD60A"));
        QCOMPARE(theme.accentForeground(), QColor("black"));
        QVERIFY(!theme.light());
        QCOMPARE(theme.radius(), 0);
    }

    void themeReadsThePalette() {
        QTemporaryDir dir;
        QVERIFY(QDir(dir.path()).mkpath("theme"));
        QVERIFY(write(dir.path() + "/theme/colors.toml", "mode = \"light\"\n"
                                                         "theme_type = \"dark\"\n"
                                                         "accent = \"#112233\"\n"
                                                         "bg = #fafafa # paper\n"
                                                         "foreground = '#202020'\n"
                                                         "color1 = \"#aa0000\"\n"));

        Theme theme(dir.path());
        QCOMPARE(theme.accent(), QColor("#112233"));
        QCOMPARE(theme.accentForeground(), QColor("white"));
        QCOMPARE(theme.background(), QColor("#fafafa"));
        QCOMPARE(theme.foreground(), QColor("#202020"));
        QCOMPARE(theme.colors().value("red").value<QColor>(), QColor("#aa0000"));
        QVERIFY(theme.light());
    }

    void themeAsksHyprlandAgainOnlyWhenItReloads() {
        // The fake Hyprland lives outside the theme directory, whose changes
        // the Theme also follows.
        QTemporaryDir dir, hypr;
        const QString command = fakeHyprctl(hypr.path());
        QVERIFY(write(hypr.filePath("response.json"), "{\"int\":4}"));
        QLocalServer events;
        QVERIFY(events.listen(hypr.filePath("events.sock")));

        // Once on start, and once more when the event socket connects.
        Theme theme(dir.path(), nullptr, command, events.fullServerName());
        QTRY_VERIFY(events.hasPendingConnections());
        QLocalSocket *hyprland = events.nextPendingConnection();
        QTRY_COMPARE(lines(hypr.filePath("calls")), 2);
        QTRY_COMPARE(theme.radius(), 4);

        QVERIFY(write(hypr.filePath("response.json"), "{\"int\":10}"));
        QTest::qWait(300);
        QCOMPARE(lines(hypr.filePath("calls")), 2);
        // Events arrive in pieces; only a whole configreloaded line counts.
        hyprland->write("activewindow>>kitty,~\nconfigrel");
        hyprland->flush();
        QTest::qWait(100);
        QCOMPARE(lines(hypr.filePath("calls")), 2);
        hyprland->write("oaded>>\n");
        QTRY_COMPARE(theme.radius(), 10);
        QCOMPARE(lines(hypr.filePath("calls")), 3);
    }

    void themeReachesHyprlandOnceItListens() {
        QTemporaryDir dir, hypr;
        const QString command = fakeHyprctl(hypr.path());
        QVERIFY(write(hypr.filePath("response.json"), "{\"int\":4}"));
        Theme theme(dir.path(), nullptr, command, hypr.filePath("events.sock"));
        QTRY_COMPARE(theme.radius(), 4);

        QVERIFY(write(hypr.filePath("response.json"), "{\"int\":8}"));
        QLocalServer events;
        QVERIFY(events.listen(hypr.filePath("events.sock")));
        QTRY_VERIFY_WITH_TIMEOUT(events.hasPendingConnections(), 5000);
        QTRY_COMPARE(theme.radius(), 8);
    }

    void translatorFallsBackToEnglish() {
        QTemporaryDir dir;
        Translator translator(dir.path() + "/language", dir.path());
        QCOMPARE(translator.language(), QString("en"));
        QVERIFY(translator.translate("Main", "Save").isNull());
    }

    void translatorFollowsTheLanguageFile() {
        QTemporaryDir dir;
        QVERIFY(write(dir.path() + "/language", "pt-BR\n"));
        QVERIFY(write(dir.path() + "/pt.json", R"({"Save": "Guardar", "Open": "Abrir"})"));
        QVERIFY(write(dir.path() + "/pt-BR.json", R"({"Save": "Salvar"})"));

        Translator translator(dir.path() + "/language", dir.path());
        QCOMPARE(translator.language(), QString("pt-BR"));
        QCOMPARE(translator.translate("Main", "Save"), QString("Salvar"));
        QCOMPARE(translator.translate("Main", "Open"), QString("Abrir"));
        QVERIFY(translator.translate("Main", "Quit").isNull());
    }

    void translatorSeesAFirstPick() {
        // Before the first pick there is no ~/.config/omarchy to watch.
        QTemporaryDir dir;
        QVERIFY(write(dir.path() + "/da.json", R"({"Save": "Gem"})"));
        Translator translator(dir.path() + "/omarchy/language", dir.path());
        QVERIFY(QDir(dir.path()).mkpath("omarchy"));
        QVERIFY(write(dir.path() + "/omarchy/language", "da\n"));
        QTRY_COMPARE(translator.translate("Main", "Save"), QString("Gem"));
    }

    void translatorPicksPluralForms() {
        QTemporaryDir dir;
        QVERIFY(write(dir.path() + "/language", "ru\n"));
        QVERIFY(write(dir.path() + "/en.json", R"({"%n clips": {"one": "%n clip", "other": "%n clips"},
                                                   "%n files": {"one": "%n file", "other": "%n files"}})"));
        QVERIFY(write(dir.path() + "/ru.json", R"({"%n clips": {"one": "%n клип", "few": "%n клипа", "many": "%n клипов", "other": "%n клипа"}})"));

        Translator translator(dir.path() + "/language", dir.path());
        QCOMPARE(translator.translate("Main", "%n clips", nullptr, 21), QString("%n клип"));
        QCOMPARE(translator.translate("Main", "%n clips", nullptr, 22), QString("%n клипа"));
        QCOMPARE(translator.translate("Main", "%n clips", nullptr, 25), QString("%n клипов"));
        // An untranslated counted string falls back to English, with English rules.
        QCOMPARE(translator.translate("Main", "%n files", nullptr, 21), QString("%n files"));
    }

    void englishCatalogListsEveryString() {
        // en.json is what translators work from: every text the sources
        // translate is in it, as itself or, when counted, as its English
        // plural forms, and nothing else is.
        const QString sources = QFileInfo(QFINDTESTDATA("../src/Main.qml")).absolutePath();
        QStringList problems;
        const QMap<QString, bool> used = translatables(sources, &problems);
        const QJsonObject english = readCatalog(sources + "/i18n/en.json");
        for (auto it = used.begin(); it != used.end(); ++it) {
            const QJsonValue value = english.value(it.key());
            if (value.isUndefined())
                problems << "missing from en.json: " + it.key();
            else if (it.value() && (value.toObject().keys() != QStringList{"one", "other"}
                                    || value.toObject().value("other").toString() != it.key()))
                problems << "counted, so needs its one and other forms: " + it.key();
            else if (!it.value() && value.toString() != it.key())
                problems << "should be itself: " + it.key();
        }
        for (const QString &key : english.keys())
            if (!used.contains(key))
                problems << "in en.json but no source translates it: " + key;
        QVERIFY2(problems.isEmpty(), qPrintable(problems.join('\n')));
    }

    void catalogsMatchTheEnglishOne() {
        // A catalog may lack a string (it shows in English meanwhile), but what
        // it has translates something in en.json, with the same placeholders,
        // and a counted string has every form its language uses.
        const QString folder = QFileInfo(QFINDTESTDATA("../src/i18n/en.json")).absolutePath();
        const QJsonObject english = readCatalog(folder + "/en.json");
        QStringList problems;
        for (const QFileInfo &file : QDir(folder).entryInfoList({"*.json"}, QDir::Files)) {
            const QString code = file.completeBaseName();
            const QJsonObject catalog = readCatalog(file.filePath());
            if (catalog.isEmpty())
                problems << code + ": not a JSON object, or empty";
            // Some languages reach a form only at a million ("many" in French).
            QSet<QString> categories{"other", Translator::pluralCategory(code, 1000000)};
            for (long long n = 0; n <= 1000; ++n)
                categories << Translator::pluralCategory(code, n);
            for (auto it = catalog.begin(); it != catalog.end(); ++it) {
                const QString where = code + ": " + it.key() + ": ";
                const QJsonValue source = english.value(it.key());
                if (source.isUndefined()) {
                    problems << where + "not in en.json";
                } else if (source.isString()) {
                    if (!it.value().isString() || it.value().toString().isEmpty())
                        problems << where + "needs a translation";
                    else if (placeholders(it.value().toString()) != placeholders(it.key()))
                        problems << where + "has other placeholders than the English";
                } else {
                    const QJsonObject forms = it.value().toObject();
                    const QStringList wanted = placeholders(source.toObject().value("other").toString());
                    for (const QString &category : categories)
                        if (forms.value(category).toString().isEmpty())
                            problems << where + "needs its " + category + " form";
                    // A form other than "other" may say its number in words.
                    for (auto form = forms.begin(); form != forms.end(); ++form) {
                        const QStringList has = placeholders(form.value().toString());
                        QStringList needed = wanted;
                        if (form.key() != "other")
                            needed.removeIf([&](const QString &p) { return p.endsWith('n') && !has.contains(p); });
                        if (has != needed)
                            problems << where + form.key() + " has other placeholders than the English";
                    }
                }
            }
        }
        QVERIFY2(problems.isEmpty(), qPrintable(problems.join('\n')));
    }

    void windowLoadsAndAnswersTheKeyboard() {
        QGuiApplication::setDesktopFileName("glassfind");
        // A temp language and theme, so the test never depends on the desktop's.
        QTemporaryDir dir;
        Translator translator(dir.path() + "/language");
        QCoreApplication::installTranslator(&translator);
        Theme theme(dir.path());
        QVERIFY(QDir(dir.path()).mkpath("Documents"));
        QVERIFY(write(dir.filePath("Documents/example.txt"), "sample"));
        for (int i = 0; i < 20; ++i)
            QVERIFY(write(dir.filePath(QString("Documents/extra-long-example-%1.txt").arg(i)), "sample"));
        Backend backend(dir.filePath("Documents"), dir.filePath("Downloads"), dir.filePath("history"));

        QQmlApplicationEngine engine;
        QStringList warnings;
        connect(&engine, &QQmlEngine::warnings, this, [&](const QList<QQmlError> &errors) {
            for (const auto &error : errors)
                warnings << error.toString();
        });
        engine.rootContext()->setContextProperty("translator", &translator);
        engine.rootContext()->setContextProperty("theme", &theme);
        engine.rootContext()->setContextProperty("backend", &backend);
        engine.rootContext()->setContextProperty("initialQuery", QString());
        engine.load(QUrl("qrc:/Main.qml"));
        QVERIFY(!engine.rootObjects().isEmpty());
        auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
        QVERIFY(window);
        auto *reveal = item(window->contentItem(), "elasticReveal");
        QVERIFY(reveal);
        QVERIFY(reveal->clip());
        QCOMPARE(window->width(), 700);
        QVERIFY(reveal->width() < window->width());
        QObject observer;
        bool recoiled = false;
        connect(reveal, &QQuickItem::widthChanged, &observer, [&, previous = qreal(0)]() mutable {
            if (reveal->width() < previous) recoiled = true;
            previous = reveal->width();
        });
        QVERIFY(QTest::qWaitForWindowExposed(window));
        QTRY_VERIFY(recoiled);
        QTRY_VERIFY(!reveal->clip());
        QTRY_COMPARE(window->width(), 700);
        QCOMPARE(reveal->size(), QSizeF(window->size()));
        window->requestActivate();
        QVERIFY(QTest::qWaitForWindowActive(window));

        auto *query = item(window->contentItem(), "query");
        auto toggleHistory = [&](QQuickItem *input, const char *filterName) {
            const auto text = input->property("text");
            QTest::keyClick(window, Qt::Key_H, Qt::ControlModifier);
            QTRY_VERIFY(item(window->contentItem(), filterName));
            auto *filter = item(window->contentItem(), filterName);
            QTRY_VERIFY(filter->hasActiveFocus());
            QTest::keyClick(window, Qt::Key_H, Qt::ControlModifier);
            QTRY_VERIFY(!filter->isVisible());
            QTRY_VERIFY(input->hasActiveFocus());
            QCOMPARE(input->property("text"), text);
        };
        QVERIFY(query);
        QCOMPARE(query->property("font").value<QFont>().pixelSize(), 20);
        QVERIFY(write(dir.filePath("shell.toml"), "[font]\nbase-size = 11\n"));
        QTRY_COMPARE(query->property("font").value<QFont>().pixelSize(), 18);
        QVERIFY(write(dir.filePath("shell.toml"), "[font]\nbase-size = 15 # larger\n"));
        QTRY_COMPARE(query->property("font").value<QFont>().pixelSize(), 25);
        QVERIFY(QFile::remove(dir.filePath("shell.toml")));
        QTRY_COMPARE(query->property("font").value<QFont>().pixelSize(), 20);
        QTRY_COMPARE(window->height(), 64);
        QVERIFY(!item(window->contentItem(), "goButton")->isVisible());
        QVERIFY(!item(window->contentItem(), "helpButton")->isVisible());
        auto *bar = item(window->contentItem(), "searchBar");
        QVERIFY(bar);
        QTRY_COMPARE(bar->size(), QSizeF(window->size()));
        // Offscreen has no compositor, so verify the gesture reaches the move handler.
        auto drag = [&](const char *name, QPoint start) {
            auto *handler = window->findChild<QObject *>(name);
            QVERIFY(handler);
            QTest::mousePress(window, Qt::LeftButton, {}, start);
            QTest::mouseMove(window, start + QPoint(40, 0));
            QTest::mouseMove(window, start + QPoint(50, 0));
            const bool activated = handler->property("active").toBool();
            QTest::mouseRelease(window, Qt::LeftButton, {}, start + QPoint(50, 0));
            QVERIFY(activated);
        };
        if (QGuiApplication::platformName() == "offscreen") {
            drag("barDrag", QPoint(30, 32));
            drag("queryDrag", QPoint(145, 32));
            for (char key : QByteArray("example")) QTest::keyClick(window, key);
            drag("queryDrag", QPoint(85, 32));
            QCOMPARE(query->property("text").toString(), QString("example"));
            QTest::keyClick(window, Qt::Key_A, Qt::ControlModifier);
            QTest::keyClick(window, Qt::Key_Backspace);
        }
        QTest::keyClick(window, Qt::Key_F1);
        QTRY_VERIFY(window->height() > 64);
        QTest::keyClick(window, Qt::Key_Escape);
        QTRY_COMPARE(window->height(), 64);
        for (char key : QByteArray("hfile x")) QTest::keyClick(window, key);
        QCOMPARE(query->property("text").toString(), "x");
        QTRY_COMPARE(window->minimumHeight(), 470);
        QTRY_COMPARE(window->height(), 470);
        QTRY_COMPARE(bar->mapToScene(QPointF(bar->width() / 2, 0)), QPointF(window->width() / 2., 0));
        QTRY_VERIFY(item(window->contentItem(), "fileName"));
        toggleHistory(query, "recentFilter");
        auto *name = item(window->contentItem(), "fileName");
        auto *location = item(window->contentItem(), "fileLocation");
        QVERIFY(location);
        QCOMPARE(name->property("text").toString(), "example.txt");
        QCOMPARE(location->property("text").toString(), dir.filePath("Documents"));
        QTRY_VERIFY(location->y() >= name->height());
        auto *hint = item(window->contentItem(), "fileShortcut");
        QVERIFY(hint && hint->isVisible());
        auto *keys = item(hint, "shortcutKeys");
        auto *action = item(hint, "shortcutAction");
        QVERIFY(keys && action);
        QCOMPARE(keys->property("text").toString(), "CTRL + ENTER");
        QCOMPARE(action->property("text").toString(), "TO OPEN FOLDER");
        QTRY_VERIFY(action->scale() < 1);
        QTRY_COMPARE(action->width() * action->scale(), keys->width());
        QTRY_VERIFY(name->mapToItem(hint, QPointF(name->width(), 0)).x() < 0);
        QCOMPARE(hint->x() + hint->width(), hint->parentItem()->width() - 16);

        const auto folio = dir.filePath("folio");
        QVERIFY(write(folio, R"(#!/bin/sh
echo "$1" >> "$0.args"
)"));
        QVERIFY(QFile::setPermissions(folio, QFile::ReadOwner | QFile::ExeOwner));
        QSignalSpy opened(&backend, &Backend::filesOpened);
        const auto originalPath = qgetenv("PATH");
        const auto gio = dir.filePath("gio");
        QVERIFY(write(gio, R"(#!/bin/sh
[ "$1" = open ] && [ "$#" = 2 ] || exit 1
echo "$2" >> "$0.args"
[ ! -f "$0.fail" ]
)"));
        QVERIFY(QFile::setPermissions(gio, QFile::ReadOwner | QFile::ExeOwner));
        qputenv("PATH", dir.path().toUtf8());
        QTest::keyClick(window, Qt::Key_Return);
        qputenv("PATH", originalPath);
        QTRY_COMPARE(opened.size(), 1);
        qputenv("PATH", dir.path().toUtf8());
        QTest::mouseClick(window, Qt::LeftButton, {}, name->mapToScene(name->boundingRect().center()).toPoint());
        qputenv("PATH", originalPath);
        QTRY_COMPARE(opened.size(), 2);
        QFile requests(gio + ".args");
        QVERIFY(requests.open(QIODevice::ReadOnly));
        QCOMPARE(requests.readAll(), (dir.filePath("Documents/example.txt").toUtf8() + "\n").repeated(2));
        qputenv("PATH", dir.path().toUtf8());
        QTest::keyClick(window, Qt::Key_Return, Qt::ControlModifier);
        qputenv("PATH", originalPath);
        QCOMPARE(opened.size(), 3);
        QVERIFY(write(gio + ".fail", "fail"));
        qputenv("PATH", dir.path().toUtf8());
        QTest::keyClick(window, Qt::Key_Return);
        qputenv("PATH", originalPath);
        QTRY_COMPARE(backend.status, "filesError");
        QCOMPARE(opened.size(), 3);
        QTRY_COMPARE(lines(folio + ".args"), 1);
        QFile captured(folio + ".args");
        QVERIFY(captured.open(QIODevice::ReadOnly));
        QCOMPARE(captured.readLine().trimmed(), dir.filePath("Documents").toUtf8());
        auto *list = item(window->contentItem(), "fileList");
        QVERIFY(list);
        auto *thumb = item(list, "scrollThumb");
        QVERIFY(thumb);
        QTRY_COMPARE(thumb->width(), 2.);
        const auto center = list->mapToScene(list->boundingRect().center());
        QWheelEvent wheel(center, window->mapToGlobal(center.toPoint()), {}, QPoint(0, -120),
                          Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
        const auto before = list->property("contentY").toReal();
        QCoreApplication::sendEvent(window, &wheel);
        QCOMPARE(list->property("contentY").toReal(), before + 132);
        QWheelEvent touchpad(center, window->mapToGlobal(center.toPoint()), QPoint(0, 10), QPoint(0, 12),
                             Qt::NoButton, Qt::NoModifier, Qt::ScrollUpdate, false);
        QCoreApplication::sendEvent(window, &touchpad);
        QCOMPARE(list->property("contentY").toReal(), before + 112);
        QTest::keyClick(window, Qt::Key_L, Qt::ControlModifier);
        QTest::keyClick(window, Qt::Key_Backspace);
        QCOMPARE(query->property("text").toString(), QString());
        QCOMPARE(backend.mode, "file");
        QTest::keyClick(window, Qt::Key_Backspace);
        QTRY_COMPARE(window->maximumHeight(), 64);
        QTRY_COMPARE(window->height(), 64);
        for (char key : QByteArray("3*8")) QTest::keyClick(window, key);
        QTRY_COMPARE(window->height(), 360);
        QTest::keyClick(window, Qt::Key_Return);
        QCOMPARE(QGuiApplication::clipboard()->text(), "24");
        QTest::keyClick(window, Qt::Key_X);
        QCOMPARE(backend.mode, "go");
        QTRY_COMPARE(window->height(), 64);
        QTest::keyClick(window, Qt::Key_L, Qt::ControlModifier);
        QTest::keyClick(window, Qt::Key_Backspace);
        for (const auto &keyword : {QByteArray("hfile"), QByteArray("hcalc"), QByteArray("hdict")}) {
            for (char key : keyword) QTest::keyClick(window, key);
            QCOMPARE(window->height(), 64);
            QTest::keyClick(window, Qt::Key_Space);
            QTRY_COMPARE(window->height(), keyword == "hcalc" ? 360 : 470);
            QCOMPARE(query->property("text").toString(), QString());
            QVERIFY(query->hasActiveFocus());
            QTest::keyClick(window, Qt::Key_Backspace);
            QTRY_COMPARE(window->height(), 64);
            QCOMPARE(backend.mode, "go");
        }
        for (char key : QByteArray("hdict curious")) QTest::keyClick(window, key);
        QCOMPARE(query->property("text").toString(), "curious");
        QTRY_VERIFY(item(window->contentItem(), "definition"));
        toggleHistory(query, "recentFilter");
        auto *origin = item(window->contentItem(), "originButton");
        QVERIFY(origin && origin->isVisible());
        QTest::mouseClick(window, Qt::LeftButton, {}, origin->mapToScene(origin->boundingRect().center()).toPoint());
        QTRY_VERIFY(item(window->contentItem(), "wordOrigin")->isVisible());
        QTest::mouseClick(window, Qt::LeftButton, {}, origin->mapToScene(origin->boundingRect().center()).toPoint());
        QVERIFY(backend.rows.size() > 1);
        QTest::keyClick(window, Qt::Key_Down);
        QTest::keyClick(window, Qt::Key_Return);
        QCOMPARE(QGuiApplication::clipboard()->text(), backend.rows.at(1));
        QTest::keyClick(window, Qt::Key_L, Qt::ControlModifier);
        for (char key : QByteArray("hcalc ")) QTest::keyClick(window, key);
        auto *symbol = item(window->contentItem(), "emptyModeIcon");
        QVERIFY(symbol && symbol->isVisible());
        QTRY_VERIFY(symbol->property("phase").toReal() > 0);
        for (char key : QByteArray("6*7")) QTest::keyClick(window, key);
        QCOMPARE(query->property("text").toString(), "6*7");
        QTRY_VERIFY(!symbol->isVisible());
        QTRY_COMPARE(window->height(), 360);
        QCOMPARE(backend.rows, QStringList{"42"});
        QTest::keyClick(window, Qt::Key_Return);
        QCOMPARE(backend.status, "copied");

        toggleHistory(query, "recentFilter");
        auto *historyControl = item(window->contentItem(), "sectionHistoryButton");
        QVERIFY(historyControl && historyControl->isVisible());
        QTest::keyClick(window, Qt::Key_L, Qt::ControlModifier);
        for (char key : QByteArray("hcalc 9+5")) QTest::keyClick(window, key);
        QTest::mouseClick(window, Qt::LeftButton, {}, historyControl->mapToScene(historyControl->boundingRect().center()).toPoint());
        QTRY_VERIFY(item(window->contentItem(), "recentFilter"));
        auto *recentFilter = item(window->contentItem(), "recentFilter");
        QTRY_VERIFY(recentFilter->hasActiveFocus());
        auto *recentDrawer = window->findChild<QObject *>("sectionHistoryDrawer");
        QVERIFY(recentDrawer);
        QCOMPARE(recentDrawer->property("height").toInt(), window->height());
        QTest::keyClick(window, Qt::Key_4);
        QTest::keyClick(window, Qt::Key_2);
        QTest::keyClick(window, Qt::Key_Return);
        QTRY_VERIFY(!recentDrawer->property("visible").toBool());
        QCOMPARE(backend.rows, QStringList{"42"});
        QCOMPARE(query->property("text").toString(), "6*7");
        // Switch an existing query to Google and intercept the browser handoff.
        auto *go = item(window->contentItem(), "goButton");
        QVERIFY(go);
        QTest::mouseClick(window, Qt::LeftButton, {}, go->mapToScene(go->boundingRect().center()).toPoint());
        QCOMPARE(backend.mode, "go");
        QTRY_COMPARE(window->height(), 64);
        QCOMPARE(backend.rows, QStringList{"6*7"});
        QVERIFY(!historyControl->isVisible());
        QVERIFY(!backend.recentItems().contains("go"));
        QFile launcher(dir.filePath("omarchy-launch-browser"));
        QVERIFY(launcher.open(QIODevice::WriteOnly));
        launcher.write("#!/bin/sh\nprintf '%s\\n' \"$@\" > \"$0.args\"\nexit 1\n");
        launcher.close();
        QVERIFY(launcher.setPermissions(QFile::ReadOwner | QFile::ExeOwner));
        const auto path = qgetenv("PATH");
        qputenv("PATH", dir.path().toUtf8() + ":" + path);
        QTest::keyClick(window, Qt::Key_Return);
        qputenv("PATH", path);
        QTRY_COMPARE(backend.status, "error");
        QFile args(launcher.fileName() + ".args");
        QVERIFY(args.open(QIODevice::ReadOnly));
        QCOMPARE(args.readAll(), QByteArray("https://www.google.com/search?q=6%2A7\n"));

        // Simulate Codex JSON output without sending a real question.
        QImage sample(24, 16, QImage::Format_RGB32);
        sample.fill(Qt::red);
        QVERIFY(sample.save(dir.filePath("codex.png")));
        const auto agent = dir.filePath("codex");
        QVERIFY(write(agent, R"(#!/bin/sh
cat > "$0.args"
if [ -d inputs ]; then
    test -f inputs/0/codex.png && test -f inputs/1/example.txt || exit 1
    test -f inputs/2/Region.png || exit 1
    echo "$@" > "$0.flags"
fi
printf 'a,b' > report.csv
printf 'hello' > notes.txt
cp "$0.png" z.png
ln -s notes.txt skip.txt
sleep 0.6
echo '{"type":"item.completed","item":{"type":"agent_message","text":"6 × 7 = 42"}}'
)"));
        QVERIFY(QFile::setPermissions(agent, QFile::ReadOwner | QFile::ExeOwner));
        auto *ai = item(window->contentItem(), "aiButton");
        QVERIFY(ai);
        QTest::mouseClick(window, Qt::LeftButton, {}, ai->mapToScene(ai->boundingRect().center()).toPoint());
        QCOMPARE(backend.mode, "ai");
        QTRY_COMPARE(window->height(), 560);
        auto *greeting = item(window->contentItem(), "greeting");
        QVERIFY(greeting && greeting->isVisible());
        auto *smile = item(window->contentItem(), "emptySmile");
        auto *wave = item(window->contentItem(), "thinkingWave");
        auto *thinkingSmile = item(window->contentItem(), "thinkingSmile");
        QVERIFY(smile && smile->isVisible());
        QVERIFY(wave && !wave->isVisible());
        QVERIFY(thinkingSmile && !thinkingSmile->isVisible());
        auto *editor = item(window->contentItem(), "composer");
        QTRY_VERIFY(editor && editor->hasActiveFocus());
        if (QGuiApplication::platformName() == "offscreen") {
            const auto center = editor->mapToScene(editor->boundingRect().center()).toPoint();
            const auto padding = center - QPoint(0, 25);
            QTest::mouseMove(window, padding);
            QTRY_COMPARE(window->cursor().shape(), Qt::OpenHandCursor);
            drag("composerDrag", padding);
            const auto draft = editor->property("text").toString();
            editor->setProperty("text", "");
            QTest::mouseMove(window, center);
            QTRY_COMPARE(window->cursor().shape(), Qt::OpenHandCursor);
            drag("composerDrag", center);
            QTest::keyClick(window, Qt::Key_X);
            QTest::mouseMove(window, center);
            QTRY_COMPARE(window->cursor().shape(), Qt::OpenHandCursor);
            drag("composerDrag", center);
            QCOMPARE(editor->property("text").toString(), QString("x"));
            editor->setProperty("text", draft);
            editor->setProperty("cursorPosition", int(draft.size()));
        }
        QVERIFY(backend.attach(QUrl::fromLocalFile(dir.filePath("codex.png"))));
        QVERIFY(backend.attach(QUrl::fromLocalFile(dir.filePath("Documents/example.txt"))));
        QVERIFY(!backend.attach(QUrl("https://example.com")));
        QCOMPARE(backend.uploads().size(), 2);
        // Exercise the actual capture menu with a synthetic screen and region picker.
        const auto grim = dir.filePath("grim");
        const auto slurp = dir.filePath("slurp");
        QVERIFY(write(grim, R"(#!/bin/sh
if [ "$#" = 3 ]; then
    [ "$1" = -g ] && [ "$2" = "-20,10 24x16" ] || exit 2
    shift 2
fi
cp "$(dirname "$0")/codex.png" "$1"
)"));
        QVERIFY(write(slurp, "#!/bin/sh\nexit 1\n"));
        for (const auto &tool : {grim, slurp})
            QVERIFY(QFile::setPermissions(tool, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));
        QSignalSpy captures(&backend, &Backend::captureFinished);
        qputenv("PATH", dir.path().toUtf8() + ":" + path);
        auto hoverButton = [&](QQuickItem *button) {
            QTest::mouseMove(window, button->mapToScene(button->boundingRect().center()).toPoint());
            QTRY_COMPARE(window->cursor().shape(), Qt::PointingHandCursor);
        };
        auto capture = [&](const char *choice) {
            auto *screen = item(window->contentItem(), "screenButton");
            QVERIFY(screen);
            hoverButton(screen);
            QTest::mouseClick(window, Qt::LeftButton, {}, screen->mapToScene(screen->boundingRect().center()).toPoint());
            QTRY_VERIFY(item(window->contentItem(), choice));
            auto *option = item(window->contentItem(), choice);
            QTRY_VERIFY(option->isVisible());
            QTest::qWait(250);
            QVERIFY(option->width() >= 180);
            hoverButton(option);
            if (qEnvironmentVariableIsSet("GLASSFIND_MENU_SCREENSHOT"))
                window->grabWindow().save(qEnvironmentVariable("GLASSFIND_MENU_SCREENSHOT"));
            QTest::mouseClick(window, Qt::LeftButton, {}, option->mapToScene(option->boundingRect().center()).toPoint());
            QVERIFY(!window->isVisible());
            QTRY_VERIFY(window->isVisible());
            QTRY_VERIFY(editor->hasActiveFocus());
        };
        capture("captureRegion");
        QCOMPARE(backend.uploads().size(), 2);
        capture("captureFull");
        QCOMPARE(backend.uploads().last(), "Screen.png");
        const auto screenFile = backend.screenshot(2).toLocalFile();
        QCOMPARE(QImage(screenFile), sample);
        backend.detach(2);
        QVERIFY(!QFile::exists(screenFile));
        QVERIFY(write(slurp, "#!/bin/sh\ncat >/dev/null\necho '-20,10 24x16'\n"));
        capture("captureRegion");
        QCOMPARE(captures.size(), 3);
        QCOMPARE(backend.uploads().last(), "Region.png");
        const auto regionFile = backend.screenshot(2).toLocalFile();
        QCOMPARE(QImage(regionFile), sample);
        qputenv("PATH", path);
        for (char key : QByteArray(" please")) QTest::keyClick(window, key);
        QCOMPARE(editor->property("text").toString(), "6*7 please");
        qputenv("PATH", dir.path().toUtf8() + ":" + path);
        QTest::keyClick(window, Qt::Key_Return);
        qputenv("PATH", path);
        QVERIFY(backend.thinking);
        QVERIFY(backend.uploads().isEmpty());
        QVERIFY(!QFile::exists(regionFile));
        QVERIFY(!smile->isVisible());
        QVERIFY(wave->isVisible() && thinkingSmile->isVisible());
        if (qEnvironmentVariableIsSet("GLASSFIND_TEST_SCREENSHOT"))
            window->grabWindow().save(qEnvironmentVariable("GLASSFIND_TEST_SCREENSHOT"));
        QTRY_COMPARE(backend.messages.size(), 2);
        QVERIFY(!greeting->isVisible());
        QVERIFY(!wave->isVisible() && !thinkingSmile->isVisible());
        QFile flags(agent + ".flags");
        QVERIFY(flags.open(QIODevice::ReadOnly));
        QCOMPARE(flags.readAll().count("--image"), 2);
        QCOMPARE(backend.messages.last(), "6 × 7 = 42");
        auto *reply = item(window->contentItem(), "assistantReply");
        QTRY_VERIFY(reply && reply->property("equation").toBool());
        QCOMPARE(reply->property("length").toInt(), 10);
        QCOMPARE(backend.attachments.value("1").toList().size(), 3);
        QTRY_VERIFY(item(window->contentItem(), "downloadButton"));
        QTRY_VERIFY(item(window->contentItem(), "attachmentPreview"));
        auto *preview = item(window->contentItem(), "attachmentPreview");
        QTRY_COMPARE(preview->property("status").toInt(), 1); // Image.Ready
        QVERIFY(preview->width() <= 68);
        auto *view = item(window->contentItem(), "previewButton");
        QVERIFY(view && view->isVisible());
        hoverButton(view);
        QTest::mouseClick(window, Qt::LeftButton, {}, view->mapToScene(view->boundingRect().center()).toPoint());
        QTRY_VERIFY(item(window->contentItem(), "fullImage"));
        auto *fullImage = item(window->contentItem(), "fullImage");
        QTRY_COMPARE(fullImage->property("status").toInt(), 1);
        QVERIFY(fullImage->width() > preview->width());
        QVERIFY(!QFile::exists(dir.filePath("Downloads/HFind/z.png")));
        QTest::keyClick(window, Qt::Key_Escape);
        QTRY_VERIFY(!fullImage->isVisible());
        QVERIFY(window->isVisible());
        auto *save = item(window->contentItem(), "downloadButton");
        auto *launch = item(window->contentItem(), "openButton");
        QVERIFY(launch && launch->isVisible());
        QDesktopServices::setUrlHandler("file", this, "recordOpen");
        const bool clicked = QMetaObject::invokeMethod(launch, "click");
        const QUrl firstOpen = openedFile;
        openedFile.clear();
        QMetaObject::invokeMethod(launch, "click");
        QDesktopServices::unsetUrlHandler("file");
        QVERIFY(clicked);
        QCOMPARE(firstOpen.toLocalFile(), dir.filePath("Downloads/HFind/notes.txt"));
        QCOMPARE(openedFile, firstOpen);
        QCOMPARE(openedFile.toLocalFile(), save->property("saved").toString());
        QVERIFY(!backend.openDownload(dir.filePath("missing.txt")));
        if (qEnvironmentVariableIsSet("GLASSFIND_DOWNLOAD_SCREENSHOT")) {
            QTest::qWait(250);
            window->grabWindow().save(qEnvironmentVariable("GLASSFIND_DOWNLOAD_SCREENSHOT"));
        }
        QCOMPARE(backend.download(1, 2), dir.filePath("Downloads/HFind/z.png"));
        QCOMPARE(QImage(dir.filePath("Downloads/HFind/z.png")), sample);
        QVERIFY(write(dir.filePath("Downloads/HFind/report.csv"), "original"));
        QCOMPARE(backend.download(1, 1), dir.filePath("Downloads/HFind/report (1).csv"));
        QFile downloaded(dir.filePath("Downloads/HFind/report (1).csv"));
        QVERIFY(downloaded.open(QIODevice::ReadOnly));
        QCOMPARE(downloaded.readAll(), "a,b");
        QVERIFY(backend.download(1, -1).isEmpty());
        for (char key : QByteArray("why")) QTest::keyClick(window, key);
        QCOMPARE(editor->property("text").toString(), "why");
        qputenv("PATH", dir.path().toUtf8() + ":" + path);
        QTest::keyClick(window, Qt::Key_Return);
        qputenv("PATH", path);
        QTRY_COMPARE(backend.messages.size(), 4);
        QFile prompt(agent + ".args");
        QVERIFY(prompt.open(QIODevice::ReadOnly));
        const auto history = prompt.readAll();
        QVERIFY(history.contains("separate numbered line"));
        QVERIFY(history.contains("6*7 please") && history.contains("42") && history.contains("why"));
        auto *newChat = item(window->contentItem(), "newChat");
        QVERIFY(newChat && newChat->isVisible());
        hoverButton(newChat);
        QCOMPARE(backend.history().size(), 1);
        const auto id = backend.chatId();
        QTest::mouseClick(window, Qt::LeftButton, {}, newChat->mapToScene(newChat->boundingRect().center()).toPoint());
        QTRY_VERIFY(backend.messages.isEmpty());
        QVERIFY(backend.attachments.isEmpty());
        QVERIFY(backend.download(1, 0).isEmpty());
        QTRY_VERIFY(greeting->isVisible());
        QVERIFY(smile->isVisible());
        toggleHistory(editor, "historyFilter");
        auto *historyButton = item(window->contentItem(), "historyButton");
        QVERIFY(historyButton);
        QVERIFY(QMetaObject::invokeMethod(historyButton, "click"));
        QTRY_VERIFY(item(window->contentItem(), "historyFilter"));
        auto *filter = item(window->contentItem(), "historyFilter");
        QTRY_VERIFY(filter->hasActiveFocus());
        auto *drawer = window->findChild<QObject *>("historyDrawer");
        QVERIFY(drawer);
        QTRY_VERIFY(drawer->property("opened").toBool());
        QCOMPARE(drawer->property("height").toInt(), window->height());
        filter->setProperty("text", "why");
        QTRY_VERIFY(item(window->contentItem(), "openChat"));
        hoverButton(item(window->contentItem(), "openChat"));
        QVERIFY(QMetaObject::invokeMethod(item(window->contentItem(), "openChat"), "click"));
        QTRY_COMPARE(backend.messages.size(), 4);
        QTRY_VERIFY(!drawer->property("visible").toBool());
        QTRY_VERIFY(editor->hasActiveFocus());
        if (qEnvironmentVariableIsSet("HUNDA_CHAT_SHOT"))
            window->grabWindow().save(qEnvironmentVariable("HUNDA_CHAT_SHOT"));
        qputenv("PATH", dir.path().toUtf8() + ":" + path);
        backend.search("hai stop this");
        backend.activate(0);
        qputenv("PATH", path);
        QVERIFY(backend.thinking);
        backend.stop();
        QVERIFY(!backend.thinking);
        QCOMPARE(backend.messages.size(), 4);
        Backend reopened({}, {}, dir.filePath("history"));
        reopened.openChat(id);
        QCOMPARE(reopened.messages.size(), 4);
        QCOMPARE(reopened.messages.first(), "6*7 please");
        QVERIFY(!reopened.deleteChat("../outside"));
        QVERIFY(reopened.deleteChat(id));
        Backend deleted({}, {}, dir.filePath("history"));
        QVERIFY(deleted.history().isEmpty());

        auto *help = window->findChild<QObject *>("help");
        QTest::keyClick(window, Qt::Key_F1);
        QTRY_VERIFY(help->property("opened").toBool());
        // A Material popup animates out: `opened` drops at once, `visible` after.
        QTest::keyClick(window, Qt::Key_Escape);
        QTRY_VERIFY(!help->property("visible").toBool());

        editor->forceActiveFocus();
        QTest::keyClick(window, Qt::Key_Backspace);
        QTRY_COMPARE(window->height(), 64);
        for (char key : QByteArray("hai hello")) QTest::keyClick(window, key);
        QTRY_VERIFY(editor->hasActiveFocus());
        QCOMPARE(editor->property("text").toString(), "hello");
        QTest::keyClick(window, Qt::Key_Return, Qt::ShiftModifier);
        QCOMPARE(editor->property("text").toString(), "hello\n");
        window->close();
        QVERIFY(window->isVisible());
        QTRY_VERIFY(!window->isVisible());
        QCOMPARE(window->width(), 700);
        QCOMPARE(reveal->property("progress").toReal(), 0.0);
        QVERIFY2(warnings.isEmpty(), qPrintable(warnings.join('\n')));
        QCoreApplication::removeTranslator(&translator);
    }
};

QTEST_MAIN(GlassFindTests)
#include "glassfind_tests.moc"
