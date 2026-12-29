#include <QClipboard>
#include <QGuiApplication>
#include <QIcon>
#include <QQuickImageProvider>
#include "backdrop.h"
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
#include <QtWebEngineQuick/qtwebenginequickglobal.h>

#include "backend.h"
#include "theme.h"
#include "translator.h"

int main(int argc, char *argv[]) {
    // Only fall back to software rendering for headless screenshots without a shader backdrop.
    if (qEnvironmentVariable("QT_QPA_PLATFORM") == "offscreen"
        && !qEnvironmentVariableIsEmpty("OMARCHY_LOOK_SCREENSHOT")
        && qEnvironmentVariableIsEmpty("HFIND_BACKDROP_FILE"))
        QQuickWindow::setSceneGraphBackend("software");

    // Embedded Google results need WebEngine initialized before the application object.
    QtWebEngineQuick::initialize();
    QGuiApplication app(argc, argv);
    app.setApplicationName("glassfind");
    app.setApplicationDisplayName("HFind");
    app.setApplicationVersion("0.1.0");

    // Matches the window to glassfind.desktop, so the compositor (Wayland app_id)
    // and the launcher pick up the installed icon.
    app.setDesktopFileName("glassfind");

    QQuickStyle::setStyle("Material");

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

    // Capture the active monitor BEFORE mapping the window so the gradient blur shader
    // radiates smoothly outward from the transparent oval search bar.
    auto *backdropProvider = new BackdropProvider();
    Backdrop backdrop(backdropProvider);
    backdrop.capture();

    QQmlApplicationEngine engine;
    class AppIconProvider : public QQuickImageProvider {
    public:
        AppIconProvider() : QQuickImageProvider(QQuickImageProvider::Pixmap) {}
        QPixmap requestPixmap(const QString &id, QSize *size, const QSize &requestedSize) override {
            const QSize target = requestedSize.isValid() && !requestedSize.isEmpty() ? requestedSize : QSize(36, 36);
            QIcon icon = id.startsWith('/') ? QIcon(id) : QIcon::fromTheme(id);
            if (icon.isNull()) icon = QIcon::fromTheme(QStringLiteral("application-x-executable"));
            QPixmap px = icon.pixmap(target);
            if (size) *size = px.size();
            return px;
        }
    };
    engine.addImageProvider(QStringLiteral("backdrop"), backdropProvider);
    engine.addImageProvider(QStringLiteral("appicon"), new AppIconProvider());
    QObject::connect(&translator, &Translator::changed, &engine, &QQmlEngine::retranslate);
    engine.rootContext()->setContextProperty("translator", &translator);
    engine.rootContext()->setContextProperty("theme", &theme);
    engine.rootContext()->setContextProperty("backend", &backend);
    engine.rootContext()->setContextProperty("backdrop", &backdrop);

    QString query = app.arguments().mid(1).join(" ");
    if (app.arguments().size() == 1 && app.platformName().startsWith("wayland")) {
        const QString selection = currentSelection();
        if (!selection.isEmpty()) {
            query = selection.trimmed();
            query.replace(QRegularExpression(R"([\r\n\t]+)"), " ");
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

    // Compact non-overlay fallback keeps centered resize behavior on Hyprland.
    if (!backdrop.active()
        && app.platformName().startsWith("wayland")
        && !qEnvironmentVariableIsEmpty("HYPRLAND_INSTANCE_SIGNATURE")) {
        QObject::connect(window, &QQuickWindow::frameSwapped, window,
                         [window, previous = window->height()]() mutable {
            const int height = window->height();
            if (height == previous) return;
            const int dy = height / 2 - previous / 2;
            previous = height;
            const auto command = QString("hl.dsp.window.move({window=\"pid:%1\",x=0,y=%2,relative=true})")
                                     .arg(QCoreApplication::applicationPid()).arg(dy);
            auto *move = new QProcess(window);
            QObject::connect(move, &QProcess::finished, move, &QProcess::deleteLater);
            QObject::connect(move, &QProcess::errorOccurred, move, &QProcess::deleteLater);
            move->start("hyprctl", {"dispatch", command});
        }, Qt::QueuedConnection);
    }

    if (const QString shot = qEnvironmentVariable("OMARCHY_LOOK_SCREENSHOT"); !shot.isEmpty()) {
        const QStringList size = qEnvironmentVariable("OMARCHY_LOOK_SIZE").split('x');
        if (auto *win = qobject_cast<QQuickWindow *>(engine.rootObjects().constFirst()); win && size.size() == 2)
            win->resize(size[0].toInt(), size[1].toInt());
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
            if (auto *win = qobject_cast<QQuickWindow *>(engine.rootObjects().constFirst()))
                win->grabWindow().save(shot);
            QCoreApplication::quit();
        });
    }

    return app.exec();
}
