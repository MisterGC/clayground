// (c) Clayground Contributors - MIT License, see "LICENSE" file
// Throwaway (#698): loads main.qml, whose root is an XrView. Clayground's
// plugins come from QML_IMPORT_PATH (clayground's build/bin/qml).
#include <QtGui/QGuiApplication>
#include <QQmlApplicationEngine>

int main(int argc, char *argv[])
{
    QGuiApplication app(argc, argv);
    QCoreApplication::setApplicationName("xr_locomotion");
    QQmlApplicationEngine engine;
    QObject::connect(&engine, &QQmlApplicationEngine::objectCreationFailed,
                     &app, [] { QCoreApplication::exit(1); }, Qt::QueuedConnection);
    engine.load(QUrl(QStringLiteral("qrc:/main.qml")));
    return app.exec();
}
