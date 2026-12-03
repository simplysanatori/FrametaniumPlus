// Frametanium Plus: one binary. Headless CLI modes, the Update All window, or the app.
#include "../cli/cli.h"
#include "../core/api.h"
#include "../core/factory.h"
#include "../fake/FakeCore.h"
#include <QCoreApplication>
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>

int main(int argc, char** argv) {
    QStringList args;
    for (int i = 1; i < argc; ++i) args << QString::fromLocal8Bit(argv[i]);
    QCoreApplication::setApplicationName("frametanium-plus");
    QCoreApplication::setOrganizationName("frametanium-plus");

    const bool fake = args.contains("--fake") || qEnvironmentVariableIsSet("FTPLUS_FAKE");
    auto makeCore = [&](QObject* parent) -> ftp::ICore* {
        if (!fake) if (auto* c = ftp::createCore(parent)) return c;
        return new ftp::FakeCore(parent);
    };

    if (ftp::isCliMode(args)) {
        QCoreApplication app(argc, argv);
        ftp::ICore* core = makeCore(&app);
        return ftp::runCli(*core, args);
    }

    QQuickStyle::setStyle("Material");
    QGuiApplication app(argc, argv);
    ftp::ICore* core = makeCore(&app);
    QQmlApplicationEngine engine;
    engine.rootContext()->setContextProperty("updateAllMode", args.contains("--update-all"));
    // Lane B: register view models here and expose `core` to QML through them.
    Q_UNUSED(core);
    engine.loadFromModule("FrametaniumPlus", "Main");
    if (engine.rootObjects().isEmpty()) return 1;
    return app.exec();
}
