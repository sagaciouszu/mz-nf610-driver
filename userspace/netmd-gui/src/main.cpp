#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickWindow>
#include <QTimer>

#include "devicebackend.h"

int main(int argc, char *argv[])
{
    qputenv("QT_QUICK_CONTROLS_STYLE", "org.kde.desktop");
    QGuiApplication app(argc, argv);
    app.setOrganizationName(QStringLiteral("netmd"));
    app.setApplicationName(QStringLiteral("netmd-gui"));
    app.setApplicationVersion(QStringLiteral("1.0"));

    DeviceBackend backend;
    QQmlApplicationEngine engine;
    engine.rootContext()->setContextProperty(QStringLiteral("backend"), &backend);
    engine.load(QUrl(QStringLiteral("qrc:/main.qml")));
    if (engine.rootObjects().isEmpty())
        return 1;

    const QByteArray shotPath = qgetenv("NETMD_GUI_SCREENSHOT");
    if (!shotPath.isEmpty()) {
        QTimer::singleShot(2500, &app, [&app, &engine, shotPath]() {
            for (QObject *obj : engine.rootObjects()) {
                if (auto *window = qobject_cast<QQuickWindow *>(obj)) {
                    window->grabWindow().save(QString::fromLatin1(shotPath));
                    break;
                }
            }
            app.quit();
        });
    }
    return app.exec();
}
