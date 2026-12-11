#include <QApplication>
#include <QObject>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQmlError>
#include <QQuickWindow>
#include <QTimer>

#include "devicebackend.h"

int main(int argc, char *argv[])
{
    qputenv("QT_QUICK_CONTROLS_STYLE", "org.kde.desktop");
    QApplication app(argc, argv);
    app.setOrganizationName(QStringLiteral("netmd"));
    app.setApplicationName(QStringLiteral("netmd-gui"));
    app.setApplicationVersion(QStringLiteral("1.0"));

    DeviceBackend backend;
    QQmlApplicationEngine engine;
    engine.rootContext()->setContextProperty(QStringLiteral("backend"), &backend);
    QObject::connect(&engine, &QQmlApplicationEngine::warnings, &app, [](const QList<QQmlError> &warnings) {
        for (const QQmlError &w : warnings)
            qWarning() << "QML:" << w.toString();
    });
    QObject::connect(&engine, &QQmlApplicationEngine::objectCreationFailed, &app,
            [](const QUrl &url) { qWarning() << "QML object creation failed:" << url; });
    engine.load(QUrl(QStringLiteral("qrc:/qml/main.qml")));
    if (engine.rootObjects().isEmpty()) {
        qWarning() << "failed to load main.qml";
        return 1;
    }

    const QByteArray shotPath = qgetenv("NETMD_GUI_SCREENSHOT");
    if (!shotPath.isEmpty()) {
        QTimer::singleShot(4000, &app, [&app, &engine, shotPath]() {
            for (QObject *obj : engine.rootObjects()) {
                if (auto *window = qobject_cast<QQuickWindow *>(obj)) {
                    bool ok = window->grabWindow().save(QString::fromLatin1(shotPath));
                    qDebug() << "screenshot saved:" << ok;
                    break;
                }
            }
            app.quit();
        });
    }
    return app.exec();
}
