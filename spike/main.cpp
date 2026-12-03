// Spike: does a Steam-started shortcut on the Frame load system Qt, render, get pad events and a keyboard?
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QTimer>
#include <QFile>
#include <QDir>
#include <QDateTime>
#include <QProcessEnvironment>
#include <QDesktopServices>
#include <QUrl>
#include <SDL3/SDL.h>

class Log : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString text READ text NOTIFY changed)
public:
    QString text() const { return m_lines.join('\n'); }
    Q_INVOKABLE void add(const QString& s) {
        QFile f(QDir::homePath() + "/ftplus-spike.log");
        if (f.open(QIODevice::Append)) f.write((QDateTime::currentDateTime().toString("hh:mm:ss ") + s + "\n").toUtf8());
        m_lines.prepend(s); while (m_lines.size() > 14) m_lines.removeLast(); emit changed();
    }
    Q_INVOKABLE void openUrl(const QString& u) { add("open " + u + " -> " + (QDesktopServices::openUrl(QUrl(u)) ? "ok" : "failed")); }
signals:
    void changed();
private:
    QStringList m_lines;
};


int main(int argc, char** argv) {
    QQuickStyle::setStyle("Material");
    QGuiApplication app(argc, argv);
    Log log;
    auto env = QProcessEnvironment::systemEnvironment();
    log.add(QString("Qt runtime %1, built %2, platform %3").arg(qVersion(), QT_VERSION_STR, QGuiApplication::platformName()));
    for (auto k : {"LD_LIBRARY_PATH", "WAYLAND_DISPLAY", "DISPLAY", "QT_QPA_PLATFORM", "SteamAppId", "SteamGameId", "STEAM_COMPAT_TOOL_PATHS", "SDL_GAMECONTROLLERCONFIG"})
        log.add(QString("%1=%2").arg(k, env.value(k).left(160)));
    if (!SDL_Init(SDL_INIT_GAMEPAD)) log.add(QString("SDL_Init failed: %1").arg(SDL_GetError()));
    int n = 0; SDL_JoystickID* ids = SDL_GetGamepads(&n);
    for (int i = 0; i < n; ++i) { SDL_Gamepad* g = SDL_OpenGamepad(ids[i]); log.add(QString("pad %1: %2").arg(i).arg(g ? SDL_GetGamepadName(g) : SDL_GetError())); }
    SDL_free(ids);
    QTimer t; QObject::connect(&t, &QTimer::timeout, [&] {
        SDL_Event e;
        while (SDL_PollEvent(&e)) {
            if (e.type == SDL_EVENT_GAMEPAD_ADDED) { SDL_Gamepad* g = SDL_OpenGamepad(e.gdevice.which); log.add(QString("pad added: %1").arg(g ? SDL_GetGamepadName(g) : "?")); }
            else if (e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN) log.add(QString("button %1").arg(SDL_GetGamepadStringForButton((SDL_GamepadButton)e.gbutton.button)));
            else if (e.type == SDL_EVENT_GAMEPAD_AXIS_MOTION && qAbs(e.gaxis.value) > 20000) log.add(QString("axis %1 %2").arg(SDL_GetGamepadStringForAxis((SDL_GamepadAxis)e.gaxis.axis)).arg(e.gaxis.value));
        }
    });
    t.start(16);
    QQmlApplicationEngine engine;
    engine.rootContext()->setContextProperty("spikeLog", &log);
    engine.load(QUrl("qrc:/Main.qml"));
    if (engine.rootObjects().isEmpty()) return 1;
    // FTPLUS_SPIKE_SHOT=<file.png>: grab the window after a moment and quit (desktop/emulator checks).
    const QString shot = env.value("FTPLUS_SPIKE_SHOT");
    if (!shot.isEmpty())
        QTimer::singleShot(2500, [&] {
            auto* w = qobject_cast<QQuickWindow*>(engine.rootObjects().first());
            log.add(QString("shot %1: %2").arg(shot, w && w->grabWindow().save(shot) ? "ok" : "failed"));
            app.quit();
        });
    return app.exec();
}
#include "main.moc"
