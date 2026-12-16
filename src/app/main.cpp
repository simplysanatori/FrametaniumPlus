// Frametanium Plus: one binary. Headless CLI modes, the Update All window, or the app.
#include "../cli/cli.h"
#include "../core/api.h"
#include "../core/factory.h"
#include "../core/http.h"
#include "../fake/FakeCore.h"
#include "AppsModel.h"
#include "Common.h"
#include "Gamepad.h"
#include "JobTracker.h"
#include "SettingsModel.h"
#include "UiState.h"
#include <QCoreApplication>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QMouseEvent>
#include <QKeyEvent>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickItem>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QStyleHints>
#include <QTimer>

namespace {

bool hasDisplay() {
    return !qEnvironmentVariableIsEmpty("WAYLAND_DISPLAY") || !qEnvironmentVariableIsEmpty("DISPLAY")
        || !qEnvironmentVariableIsEmpty("QT_QPA_PLATFORM");
}

// Dev only: FTPLUS_SCRIPT="wait:500;pad:down;key:Return;focus;grab:/tmp/a.png;quit" drives the window through the
// same path the gamepad uses (pad:<a|b|x|...|right> or pad:hold-<b> / pad:release-<b>, axis:<lx|ly|rx|ry>,<v>,
// wheel:<x,y,angle>, blur (focus out), prop:<objectName>,<property>, key:<Qt key name>,
// type:<text>, mouse:<x,y>, focus = print the focused item, grab:<png path>, quit).
void runScript(QQmlApplicationEngine& engine, ftp::Gamepad& pad, const QString& script) {
    pad.setIgnoreFocus(true);
    auto steps = std::make_shared<QStringList>(script.split(';', Qt::SkipEmptyParts));
    auto window = [&engine]() -> QQuickWindow* {
        return engine.rootObjects().isEmpty() ? nullptr : qobject_cast<QQuickWindow*>(engine.rootObjects().first());
    };
    auto next = std::make_shared<std::function<void()>>();
    *next = [steps, &pad, window, next] {
        if (steps->isEmpty()) return;
        const QString step = steps->takeFirst().trimmed();
        const QString cmd = step.section(':', 0, 0), arg = step.section(':', 1);
        int delay = 120;
        QQuickWindow* w = window();
        if (cmd == "wait") delay = arg.toInt();
        else if (cmd == "pad") {
            static const QHash<QString, ftp::Gamepad::Button> map{
                {"a", ftp::Gamepad::A}, {"b", ftp::Gamepad::B}, {"x", ftp::Gamepad::X}, {"y", ftp::Gamepad::Y},
                {"lb", ftp::Gamepad::LB}, {"rb", ftp::Gamepad::RB}, {"start", ftp::Gamepad::Start},
                {"select", ftp::Gamepad::Select}, {"up", ftp::Gamepad::Up}, {"down", ftp::Gamepad::Down},
                {"left", ftp::Gamepad::Left}, {"right", ftp::Gamepad::Right}};
            if (map.contains(arg)) { pad.button(map[arg], true); pad.button(map[arg], false); }
            else if (arg.startsWith("hold-") && map.contains(arg.mid(5))) pad.button(map[arg.mid(5)], true);
            else if (arg.startsWith("release-") && map.contains(arg.mid(8))) pad.button(map[arg.mid(8)], false);
        } else if (cmd == "axis") {   // axis:<lx|ly|rx|ry>,<value>
            static const QHash<QString, ftp::Gamepad::Axis> axes{{"lx", ftp::Gamepad::LeftX}, {"ly", ftp::Gamepad::LeftY},
                                                                  {"rx", ftp::Gamepad::RightX}, {"ry", ftp::Gamepad::RightY}};
            if (axes.contains(arg.section(',', 0, 0))) pad.axis(axes[arg.section(',', 0, 0)], arg.section(',', 1, 1).toInt());
        } else if (cmd == "wheel" && w) {   // wheel:x,y,angle (120 = one notch down when negative)
            const QPointF at(arg.section(',', 0, 0).toDouble(), arg.section(',', 1, 1).toDouble());
            QWheelEvent ev(at, w->mapToGlobal(at), QPoint(), QPoint(0, arg.section(',', 2, 2).toInt()), Qt::NoButton, Qt::NoModifier,
                           Qt::NoScrollPhase, false);
            QCoreApplication::sendEvent(w, &ev);
        } else if (cmd == "blur" && w) {   // what a flicker to inactive does to the window's focus
            QFocusEvent out(QEvent::FocusOut, Qt::ActiveWindowFocusReason);
            QCoreApplication::sendEvent(w, &out);
        } else if (cmd == "prop" && w) {   // prop:<objectName>,<property> prints it
            if (QObject* o = w->findChild<QObject*>(arg.section(',', 0, 0)))
                qInfo("%s.%s = %s", qPrintable(arg.section(',', 0, 0)), qPrintable(arg.section(',', 1, 1)),
                      qPrintable(o->property(qPrintable(arg.section(',', 1, 1))).toString()));
        } else if (cmd == "key" && w) {
            static const QHash<QString, int> keys{{"Up", Qt::Key_Up}, {"Down", Qt::Key_Down}, {"Left", Qt::Key_Left},
                {"Right", Qt::Key_Right}, {"Return", Qt::Key_Return}, {"Escape", Qt::Key_Escape}, {"Space", Qt::Key_Space},
                {"Tab", Qt::Key_Tab}, {"Menu", Qt::Key_Menu}, {"F5", Qt::Key_F5}};
            const int k = keys.value(arg);
            QString text = k == Qt::Key_Return ? "\r" : k == Qt::Key_Space ? " " : QString();
            QKeyEvent press(QEvent::KeyPress, k, Qt::NoModifier, text), release(QEvent::KeyRelease, k, Qt::NoModifier, text);
            QCoreApplication::sendEvent(w, &press);
            QCoreApplication::sendEvent(w, &release);
        } else if (cmd == "type" && w) {
            for (QChar c : arg) {
                QKeyEvent press(QEvent::KeyPress, 0, Qt::NoModifier, QString(c));
                QCoreApplication::sendEvent(w, &press);
            }
        } else if (cmd == "mouse" && w) {   // mouse:x,y moves the pointer there (hover, tooltips)
            const QPointF at(arg.section(',', 0, 0).toDouble(), arg.section(',', 1, 1).toDouble());
            QMouseEvent move(QEvent::MouseMove, at, w->mapToGlobal(at), Qt::NoButton, Qt::NoButton, Qt::NoModifier);
            QCoreApplication::sendEvent(w, &move);
        } else if (cmd == "focus" && w) {
            QQuickItem* f = w->activeFocusItem();
            QString desc = f ? QString::fromLatin1(f->metaObject()->className()) : "none";
            for (QQuickItem* p = f; p; p = p->parentItem())
                if (!p->objectName().isEmpty()) { desc += " in " + p->objectName(); break; }
            qInfo("focus: %s", qPrintable(desc));
        } else if (cmd == "grab" && w) {
            w->grabWindow().save(arg);
            qInfo("grabbed %s", qPrintable(arg));
        } else if (cmd == "quit") {
            QCoreApplication::quit();
            return;
        }
        QTimer::singleShot(delay, *next);
    };
    QTimer::singleShot(300, *next);
}

} // namespace

int main(int argc, char** argv) {
    QStringList args;
    for (int i = 1; i < argc; ++i) args << QString::fromLocal8Bit(argv[i]);
    QCoreApplication::setApplicationName("frametanium-plus");
    QCoreApplication::setOrganizationName("frametanium-plus");
    QString version = QStringLiteral(PROJECT_VERSION_STRING);
    // An installed copy has its release's version next to it.
    if (QFile vf(QFileInfo(QString::fromLocal8Bit(argv[0])).absolutePath() + "/VERSION"); vf.open(QIODevice::ReadOnly))
        if (const QString v = QString::fromUtf8(vf.readLine(128)).trimmed(); !v.isEmpty()) version = v;
    QCoreApplication::setApplicationVersion(version);

    const bool fake = args.contains("--fake") || qEnvironmentVariableIsSet("FTPLUS_FAKE");
    bool usingFake = fake;
    auto makeCore = [&](QObject* parent) -> ftp::ICore* {
        if (!fake) if (auto* c = ftp::createCore(parent)) return c;
        usingFake = true;
        return new ftp::FakeCore(parent);
    };

    const bool updateAll = args.contains("--update-all");
    // Headless: CLI modes, and --update-all with no display (the timer, SSH).
    if (ftp::isCliMode(args) || (updateAll && !hasDisplay())) {
        QCoreApplication app(argc, argv);
        ftp::ICore* core = makeCore(&app);
        return ftp::runCli(*core, args);
    }

    QQuickStyle::setStyle("Material");
    QGuiApplication app(argc, argv);
    // A wheel notch moves 5 lines (120 px) in our lists and pages, not 3: Steam Input can map a stick to the wheel.
    app.styleHints()->setWheelScrollLines(5);
    ftp::ICore* core = makeCore(&app);
    // Closing never waits on the network: requests in flight stop and the workers end, while Qt is still whole.
    QObject::connect(&app, &QCoreApplication::aboutToQuit, core, [core] { ftp::http::abortAll(); core->shutdown(); });

    auto* jobs = new ftp::JobTracker(core, &app);
    ftp::Services::core = core;
    ftp::Services::jobs = jobs;
    auto* apps = new ftp::AppsModel(core, jobs, &app);
    auto* settings = new ftp::SettingsModel(core, &app);
    auto* ui = new ftp::UiState(usingFake, &app);
    QObject::connect(core, &ftp::ICore::jobFinished, ui, &ftp::UiState::lookForNewer);   // Plus may have updated itself
    auto* pad = new ftp::Gamepad(&app);
    pad->start();

    QQmlApplicationEngine engine;
    auto* ctx = engine.rootContext();
    ctx->setContextProperty("updateAllMode", updateAll);
    ctx->setContextProperty("jobs", jobs);
    ctx->setContextProperty("appsModel", apps);
    ctx->setContextProperty("appSettings", settings);
    ctx->setContextProperty("ui", ui);
    ctx->setContextProperty("gamepad", pad);
    engine.loadFromModule("FrametaniumPlus", updateAll ? "UpdateAllWindow" : "Main");
    if (engine.rootObjects().isEmpty()) return 1;

    const QString script = qEnvironmentVariable("FTPLUS_SCRIPT");
    if (!script.isEmpty()) runScript(engine, *pad, script);
    return app.exec();
}
