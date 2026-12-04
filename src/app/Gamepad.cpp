#include "Gamepad.h"
#include <QGuiApplication>
#include <QKeyEvent>
#include <QProcess>
#include <QQuickItem>
#include <QQuickWindow>
#include <SDL3/SDL.h>

namespace ftp {

namespace {
constexpr int kRepeatDelayMs = 380;
constexpr int kRepeatMs = 90;
constexpr int kStickOn = 16000;    // of 32767
constexpr int kStickOff = 9000;

int keyFor(Gamepad::Button b) {
    switch (b) {
    case Gamepad::Up: return Qt::Key_Up;
    case Gamepad::Down: return Qt::Key_Down;
    case Gamepad::Left: return Qt::Key_Left;
    case Gamepad::Right: return Qt::Key_Right;
    default: return 0;
    }
}
} // namespace

Gamepad::Gamepad(QObject* parent) : QObject(parent) {
    connect(&m_poll, &QTimer::timeout, this, &Gamepad::poll);
    m_repeat.setSingleShot(false);
    connect(&m_repeat, &QTimer::timeout, this, [this] {
        if (m_heldDir < 0 || !active()) { releaseAll(); return; }
        m_repeat.setInterval(kRepeatMs);
        sendKey(keyFor(Button(m_heldDir)), true, true);
    });
    connect(qApp, &QGuiApplication::applicationStateChanged, this, [this](Qt::ApplicationState s) {
        if (s != Qt::ApplicationActive) releaseAll();
    });
}

Gamepad::~Gamepad() {
    if (m_sdl) SDL_QuitSubSystem(SDL_INIT_GAMEPAD);
}

bool Gamepad::start() {
    // SDL has no window of its own here; Plus decides itself when to ignore the pad.
    SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
    if (!SDL_InitSubSystem(SDL_INIT_GAMEPAD)) {
        qWarning("gamepad: SDL_Init failed: %s", SDL_GetError());
        return false;
    }
    m_sdl = true;
    m_poll.start(16);
    return true;
}

bool Gamepad::active() const {
    if (m_ignoreFocus) return QGuiApplication::focusWindow() || !QGuiApplication::topLevelWindows().isEmpty();
    return QGuiApplication::applicationState() == Qt::ApplicationActive && QGuiApplication::focusWindow();
}

void Gamepad::releaseAll() {
    m_repeat.stop();
    m_heldDir = -1;
    m_aKey = 0;
    for (bool& s : m_stick) s = false;
}

void Gamepad::sendKey(int key, bool down, bool autoRepeat) {
    QWindow* w = QGuiApplication::focusWindow();
    if (!w && m_ignoreFocus && !QGuiApplication::topLevelWindows().isEmpty()) w = QGuiApplication::topLevelWindows().first();
    if (!w || !key) return;
    QString text;
    if (key == Qt::Key_Space) text = " ";
    else if (key == Qt::Key_Return) text = "\r";
    else if (key == Qt::Key_Escape) text = QString(QChar(0x1b));
    QKeyEvent ev(down ? QEvent::KeyPress : QEvent::KeyRelease, key, Qt::NoModifier, text, autoRepeat);
    QCoreApplication::sendEvent(w, &ev);
}

namespace {
// Steam sets these for anything it starts, non-Steam entries included. Without Steam running,
// steam:// would start Steam instead, so don't try.
bool startedFromSteam() {
    return qEnvironmentVariableIsSet("SteamGameId") || qEnvironmentVariableIsSet("SteamClientLaunch");
}
} // namespace

bool Gamepad::openSteamKeyboard() {
    if (!startedFromSteam()) return false;
    return QProcess::startDetached("xdg-open", {"steam://open/keyboard"});
}

void Gamepad::button(Button b, bool down) {
    if (!active()) { releaseAll(); return; }
    switch (b) {
    case Up: case Down: case Left: case Right:
        if (down) {
            if (m_heldDir >= 0 && m_heldDir != b) sendKey(keyFor(Button(m_heldDir)), false);
            m_heldDir = b;
            sendKey(keyFor(b), true);
            m_repeat.start(kRepeatDelayMs);
        } else if (m_heldDir == b) {
            sendKey(keyFor(b), false);
            m_repeat.stop();
            m_heldDir = -1;
        }
        return;
    case A:
        if (down) {
            // Text fields take Return (accept); everything else takes Space (buttons, switches, list rows).
            auto* qw = qobject_cast<QQuickWindow*>(QGuiApplication::focusWindow());
            if (!qw && m_ignoreFocus && !QGuiApplication::topLevelWindows().isEmpty())
                qw = qobject_cast<QQuickWindow*>(QGuiApplication::topLevelWindows().first());
            QQuickItem* f = qw ? qw->activeFocusItem() : nullptr;
            const bool text = f && (f->inherits("QQuickTextInput") || f->inherits("QQuickTextEdit"));
            // Started from Steam: A on a text field brings up Steam's keyboard; its Enter key accepts.
            if (text && openSteamKeyboard()) return;
            m_aKey = text ? Qt::Key_Return : Qt::Key_Space;
            sendKey(m_aKey, true);
        } else if (m_aKey) {
            sendKey(m_aKey, false);
            m_aKey = 0;
        }
        return;
    case X:
        if (down) { sendKey(Qt::Key_Menu, true); sendKey(Qt::Key_Menu, false); }
        return;
    case B: if (down) emit action("back"); return;
    case Y: if (down) emit action("search"); return;
    case LB: if (down) emit action("prevTab"); return;
    case RB: if (down) emit action("nextTab"); return;
    case Start: if (down) emit action("updateAll"); return;
    case Select: if (down) emit action("check"); return;
    }
}

void Gamepad::axis(int ax, int value) {
    auto set = [&](int idx, Button b, bool on) {
        if (m_stick[idx] == on) return;
        m_stick[idx] = on;
        button(b, on);
    };
    if (ax == SDL_GAMEPAD_AXIS_LEFTY) {
        set(0, Up, m_stick[0] ? value < -kStickOff : value < -kStickOn);
        set(1, Down, m_stick[1] ? value > kStickOff : value > kStickOn);
    } else if (ax == SDL_GAMEPAD_AXIS_LEFTX) {
        set(2, Left, m_stick[2] ? value < -kStickOff : value < -kStickOn);
        set(3, Right, m_stick[3] ? value > kStickOff : value > kStickOn);
    }
}

void Gamepad::poll() {
    SDL_Event e;
    while (SDL_PollEvent(&e)) {
        switch (e.type) {
        case SDL_EVENT_GAMEPAD_ADDED:
            if (SDL_Gamepad* g = SDL_OpenGamepad(e.gdevice.which)) {
                m_pads++;
                m_name = QString::fromUtf8(SDL_GetGamepadName(g));
                emit connectedChanged();
            }
            break;
        case SDL_EVENT_GAMEPAD_REMOVED:
            if (SDL_Gamepad* g = SDL_GetGamepadFromID(e.gdevice.which)) SDL_CloseGamepad(g);
            m_pads = qMax(0, m_pads - 1);
            releaseAll();
            emit connectedChanged();
            break;
        case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
        case SDL_EVENT_GAMEPAD_BUTTON_UP: {
            const bool down = e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN;
            switch (e.gbutton.button) {
            // SDL names buttons by position: SOUTH is A on an Xbox-style layout.
            case SDL_GAMEPAD_BUTTON_SOUTH: button(A, down); break;
            case SDL_GAMEPAD_BUTTON_EAST: button(B, down); break;
            case SDL_GAMEPAD_BUTTON_WEST: button(X, down); break;
            case SDL_GAMEPAD_BUTTON_NORTH: button(Y, down); break;
            case SDL_GAMEPAD_BUTTON_LEFT_SHOULDER: button(LB, down); break;
            case SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER: button(RB, down); break;
            case SDL_GAMEPAD_BUTTON_START: button(Start, down); break;
            case SDL_GAMEPAD_BUTTON_BACK: button(Select, down); break;
            case SDL_GAMEPAD_BUTTON_DPAD_UP: button(Up, down); break;
            case SDL_GAMEPAD_BUTTON_DPAD_DOWN: button(Down, down); break;
            case SDL_GAMEPAD_BUTTON_DPAD_LEFT: button(Left, down); break;
            case SDL_GAMEPAD_BUTTON_DPAD_RIGHT: button(Right, down); break;
            default: break;
            }
            break;
        }
        case SDL_EVENT_GAMEPAD_AXIS_MOTION:
            axis(e.gaxis.axis, e.gaxis.value);
            break;
        default:
            break;
        }
    }
}

} // namespace ftp
