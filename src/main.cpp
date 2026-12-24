// kagami — desktop anime discovery, downloading, and streaming.

#include <clocale>

#include <QFont>
#include <QFontDatabase>
#include <QGuiApplication>
#include <QIcon>
#include <QKeyEvent>
#include <QKeySequence>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQmlEngine>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QSGRendererInterface>
#include <QTimer>
#include <QUrl>

#include "backend.h"
#include "playerengine.h"
#include "mpvitem.h"
#include "theme.h"
#include "translator.h"

#ifdef Q_OS_ANDROID
#include "androidplatform.h"
#endif

int main(int argc, char *argv[]) {
    QGuiApplication app(argc, argv);
    std::setlocale(LC_NUMERIC, "C");
    app.setApplicationName("kagami");
    app.setApplicationVersion("1.0.0");

    // Matches the window to kagami.desktop, so the compositor (Wayland app_id)
    // and the launcher pick up the installed icon. The compiled-in copy covers
    // a run from build/, and needs qt6-svg's icon engine.
    app.setDesktopFileName("kagami");
    app.setWindowIcon(QIcon::fromTheme("kagami", QIcon(":/kagami.svg")));

    QQuickStyle::setStyle("Material");

    // Prefer variable neo-grotesque UI font when installed so Medium/DemiBold/Bold
    // render optically crisp instead of Liberation Sans faux-bold.
    if (QFontDatabase::hasFamily(QStringLiteral("Adwaita Sans"))) {
        QFont uiFont(QStringLiteral("Adwaita Sans"));
        uiFont.setStyleStrategy(QFont::PreferAntialias);
        app.setFont(uiFont);
    }

    // Installed before anything is translated, and every qsTr() binding is
    // re-evaluated when the Omarchy language changes.
    Translator translator;
    app.installTranslator(&translator);

    Theme theme;
    Backend backend;

    // Embedded libmpv renders via OpenGL FBO inside Qt Quick.
    QQuickWindow::setGraphicsApi(QSGRendererInterface::OpenGL);
    qmlRegisterType<MpvItem>("Kagami", 1, 0, "MpvItem");

    // Note: do not install a custom QQmlNetworkAccessManagerFactory on Qt 6.12 —
    // even a plain QNetworkAccessManager factory stalls async QML Image loads
    // on ReaderThreadExecutionEnforcer. Qt's default QML NAM loads covers fine.
    QQmlApplicationEngine engine;
    QObject::connect(&translator, &Translator::changed, &engine, &QQmlEngine::retranslate);
    engine.rootContext()->setContextProperty("translator", &translator);
    engine.rootContext()->setContextProperty("theme", &theme);
    engine.rootContext()->setContextProperty("backend", &backend);

#ifdef Q_OS_ANDROID
    AndroidPlatform androidPlatform;
    engine.rootContext()->setContextProperty("androidPlatform", &androidPlatform);
#endif
    engine.load(QUrl("qrc:/Main.qml"));
    if (engine.rootObjects().isEmpty())
        return 1;

    // `omarchy agent look app` runs the app offscreen with these set, to see
    // the window without a display: size it to OMARCHY_LOOK_SIZE when given,
    // press the keys in OMARCHY_LOOK_KEYS through the window's Shortcuts,
    // save it once it has settled, and quit.
    if (const QString shot = qEnvironmentVariable("OMARCHY_LOOK_SCREENSHOT"); !shot.isEmpty()) {
        const QStringList size = qEnvironmentVariable("OMARCHY_LOOK_SIZE").split('x');
        if (auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().constFirst()); window && size.size() == 2) {
            const int w = size[0].toInt();
            const int h = size[1].toInt();
            if (w > 0 && h > 0)
                window->resize(w, h);
        }
        const QStringList keys = qEnvironmentVariable("OMARCHY_LOOK_KEYS").split(' ', Qt::SkipEmptyParts);
        for (int i = 0; i < keys.size(); ++i) {
            const QString keyText = keys[i];
            QTimer::singleShot(800 + i * 300, &app, [&engine, keyText] {
                if (engine.rootObjects().isEmpty())
                    return;
                QObject *root = engine.rootObjects().constFirst();
                const QKeySequence key(keyText);
                bool triggered = false;
                for (QObject *shortcut : root->findChildren<QObject *>()) {
                    if (qstrcmp(shortcut->metaObject()->className(), "QQuickShortcut") != 0
                        || !shortcut->property("enabled").toBool())
                        continue;
                    bool matched = (QKeySequence(shortcut->property("sequence").toString()) == key);
                    if (!matched && shortcut->metaObject()->indexOfProperty("sequences") >= 0) {
                        const QVariantList seqs = shortcut->property("sequences").toList();
                        for (const QVariant &s : seqs) {
                            if (QKeySequence(s.toString()) == key) {
                                matched = true;
                                break;
                            }
                        }
                    }
                    if (matched) {
                        QMetaObject::invokeMethod(shortcut, "activated");
                        triggered = true;
                        break;
                    }
                }
                if (!triggered) {
                    if (auto *window = qobject_cast<QQuickWindow *>(root); window && !key.isEmpty()) {
                        const int combined = key[0].toCombined();
                        const Qt::Key qtKey = static_cast<Qt::Key>(combined & ~Qt::KeyboardModifierMask);
                        const Qt::KeyboardModifiers mods = static_cast<Qt::KeyboardModifiers>(combined & Qt::KeyboardModifierMask);
                        const QString text = (keyText.size() == 1) ? keyText : QString();
                        QKeyEvent press(QEvent::KeyPress, qtKey, mods, text);
                        QKeyEvent release(QEvent::KeyRelease, qtKey, mods, text);
                        QCoreApplication::sendEvent(window, &press);
                        QCoreApplication::sendEvent(window, &release);
                    }
                }
            });
        }
        bool delayOk = false;
        const int parsedDelay = qEnvironmentVariable("OMARCHY_LOOK_DELAY_MS").toInt(&delayOk);
        const int delay = (delayOk && parsedDelay >= 0) ? parsedDelay : 1500;
        QTimer::singleShot(800 + keys.size() * 300 + delay, &app, [&engine, shot] {
            if (!engine.rootObjects().isEmpty()) {
                if (auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().constFirst()))
                    window->grabWindow().save(shot);
            }
            QCoreApplication::quit();
        });
    }

    return app.exec();
}
