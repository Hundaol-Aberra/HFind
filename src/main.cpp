
#include <QClipboard>
#include <QGuiApplication>
#include "selection.h"
#include <QIcon>
#include <QProcess>
#include <QRegularExpression>
#include <QKeySequence>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QTimer>
#include <QUrl>

#include "backend.h"
#include "theme.h"
#include "translator.h"

int main(int argc, char *argv[]) {
    // The screenshot helper tries RHI first even on hosts without offscreen GL.
    if (qEnvironmentVariable("QT_QPA_PLATFORM") == "offscreen"
        && !qEnvironmentVariableIsEmpty("OMARCHY_LOOK_SCREENSHOT"))
        QQuickWindow::setSceneGraphBackend("software");

    QGuiApplication app(argc, argv);
    app.setApplicationName("glassfind");
    app.setApplicationDisplayName("HFind");
    app.setApplicationVersion("0.1.0");

    // Matches the window to glassfind.desktop, so the compositor (Wayland app_id)
    // and the launcher pick up the installed icon. The compiled-in copy covers
    // a run from build/, and needs qt6-svg's icon engine.
    app.setDesktopFileName("glassfind");

    QQuickStyle::setStyle("Material");

    // Installed before anything is translated, and every qsTr() binding is
    // re-evaluated when the Omarchy language changes.
    Translator translator;
    app.installTranslator(&translator);

    Theme theme;
    auto refreshIcon = [&] {
        app.setWindowIcon(QIcon(theme.light() ? ":/glassfind-black.svg" : ":/glassfind.svg"));
    };
    QObject::connect(&theme, &Theme::changed, &app, refreshIcon);
    refreshIcon();
    Backend backend;
    QObject::connect(&app, &QCoreApplication::aboutToQuit, &backend, &Backend::flushRecent);

    QQmlApplicationEngine engine;
    QObject::connect(&translator, &Translator::changed, &engine, &QQmlEngine::retranslate);
    engine.rootContext()->setContextProperty("translator", &translator);
    engine.rootContext()->setContextProperty("theme", &theme);
    engine.rootContext()->setContextProperty("backend", &backend);
    QString query = app.arguments().mid(1).join(" ");
    if (app.arguments().size() == 1 && app.platformName().startsWith("wayland")) {
        const QString selection = currentSelection();
        if (!selection.isEmpty()) {
            query = selection.trimmed();
            query.replace(QRegularExpression(R"([\r\n\t]+)"), " ");
            // Wayland needs a focused client to set the regular clipboard.
            QObject::connect(&app, &QGuiApplication::focusWindowChanged, &app,
                             [selection](QWindow *window) {
                if (window) QGuiApplication::clipboard()->setText(selection);
            }, Qt::SingleShotConnection);
        }
    }
    engine.rootContext()->setContextProperty("initialQuery", query);
    engine.load(QUrl("qrc:/Main.qml"));
    if (engine.rootObjects().isEmpty())
        return 1;

    auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
    QObject::connect(&backend, &Backend::filesOpened, window, &QWindow::close);
    QObject::connect(&backend, &Backend::closeRequested, window, &QWindow::close);

    // Hyprland keeps a floating window centered during a client resize.
    // Offset half the height change after the new frame has been committed.
    if (app.platformName().startsWith("wayland") && !qEnvironmentVariableIsEmpty("HYPRLAND_INSTANCE_SIGNATURE")) {
        QObject::connect(window, &QQuickWindow::frameSwapped, window,
                         [window, previous = window->height()]() mutable {
            const int height = window->height();
            if (height == previous) return;
            const int dy = height / 2 - previous / 2;
            previous = height;
            const auto command = QString("hl.dsp.window.move({window=\"pid:%1\",x=0,y=%2,relative=true})")
                                     .arg(QCoreApplication::applicationPid()).arg(dy);
            auto *move = new QProcess(window);
            QObject::connect(move, &QProcess::finished, move, &QObject::deleteLater);
            QObject::connect(move, &QProcess::errorOccurred, move, &QObject::deleteLater);
            move->start("hyprctl", {"dispatch", command});
        }, Qt::QueuedConnection);
    }

    // `omarchy agent look app` runs the app offscreen with these set, to see
    // the window without a display: size it to OMARCHY_LOOK_SIZE when given,
    // press the keys in OMARCHY_LOOK_KEYS through the window's Shortcuts,
    // save it once it has settled, and quit.
    if (const QString shot = qEnvironmentVariable("OMARCHY_LOOK_SCREENSHOT"); !shot.isEmpty()) {
        const QStringList size = qEnvironmentVariable("OMARCHY_LOOK_SIZE").split('x');
        if (auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().constFirst()); window && size.size() == 2)
            window->resize(size[0].toInt(), size[1].toInt());
        const QStringList keys = qEnvironmentVariable("OMARCHY_LOOK_KEYS").split(' ', Qt::SkipEmptyParts);
        for (int i = 0; i < keys.size(); ++i) {
            QTimer::singleShot(800 + i * 300, &app, [&engine, key = QKeySequence(keys[i])] {
                for (QObject *shortcut : engine.rootObjects().constFirst()->findChildren<QObject *>()) {
                    if (qstrcmp(shortcut->metaObject()->className(), "QQuickShortcut") == 0
                        && shortcut->property("enabled").toBool()
                        && QKeySequence(shortcut->property("sequence").toString()) == key) {
                        QMetaObject::invokeMethod(shortcut, "activated");
                        break;
                    }
                }
            });
        }
        const int delay = qEnvironmentVariableIsSet("OMARCHY_LOOK_DELAY_MS") ? qEnvironmentVariableIntValue("OMARCHY_LOOK_DELAY_MS") : 1500;
        QTimer::singleShot(800 + keys.size() * 300 + delay, &app, [&engine, shot] {
            if (auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().constFirst()))
                window->grabWindow().save(shot);
            QCoreApplication::quit();
        });
    }

    return app.exec();
}
