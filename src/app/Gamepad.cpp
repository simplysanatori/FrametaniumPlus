#include "Gamepad.h"
#include "../core/paths.h"
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QGuiApplication>
#include <QKeyEvent>
#include <QKeySequence>
#include <QProcess>
#include <QQuickItem>
#include <QQuickWindow>
#include <SDL3/SDL.h>

namespace ftp {

namespace {
constexpr int kRepeatDelayMs = 250;
constexpr int kRepeatStartMs = 110;   // then faster each repeat, down to kRepeatFastMs
constexpr int kRepeatFastMs = 40;
constexpr int kStickOn = 16000;       // of 32767
constexpr int kStickOff = 9000;
constexpr int kScrollDeadzone = 7000;
constexpr double kScrollMinPx = 150;  // px/s just past the deadzone
constexpr double kScrollMaxPx = 2800; // px/s pushed all the way
// Steam Input on the Frame sends the sticks as slow, fine wheel steps (about -36 each, a few a second). Each step
// keeps a steady glide going instead of jumping: speed per 36 units, held a little past the last step.
constexpr double kWheelPxPer36 = 900;  // px/s
constexpr double kWheelMaxPx = 2800;
constexpr int kWheelHoldMs = 380;

int keyFor(Gamepad::Button b) {
    switch (b) {
    case Gamepad::Up: return Qt::Key_Up;
    case Gamepad::Down: return Qt::Key_Down;
    case Gamepad::Left: return Qt::Key_Left;
    case Gamepad::Right: return Qt::Key_Right;
    default: return 0;
    }
}

bool scrollable(QQuickItem* i) {
    return i->inherits("QQuickFlickable") && i->isVisible() && i->property("contentHeight").toReal() > i->height() + 1;
}

// The biggest visible view under `item`, popups left out.
void biggestView(QQuickItem* item, QQuickItem*& best) {
    if (!item->isVisible() || item->inherits("QQuickPopupItem")) return;
    if (scrollable(item) && (!best || item->width() * item->height() > best->width() * best->height())) best = item;
    for (QQuickItem* c : item->childItems()) biggestView(c, best);
}

// The topmost control in view inside a plain Flickable.
void firstInView(QQuickItem* item, QQuickItem* view, QQuickItem*& best, qreal& bestY) {
    if (!item->isVisible()) return;
    if (item->activeFocusOnTab() && item->isEnabled()) {
        const QRectF r = item->mapRectToItem(view, QRectF(0, 0, item->width(), item->height()));
        if (r.top() >= 0 && r.bottom() <= view->height() && (!best || r.top() < bestY)) { best = item; bestY = r.top(); }
    }
    for (QQuickItem* c : item->childItems()) firstInView(c, view, best, bestY);
}
} // namespace

Gamepad::Gamepad(QObject* parent) : QObject(parent) {
    connect(&m_poll, &QTimer::timeout, this, &Gamepad::poll);
    m_repeat.setSingleShot(false);
    connect(&m_repeat, &QTimer::timeout, this, [this] {
        if (m_heldDir < 0 || !active()) { releaseAll(); return; }
        ++m_repeats;
        m_repeat.setInterval(qMax(kRepeatFastMs, kRepeatStartMs - 10 * m_repeats));
        sendKey(keyFor(Button(m_heldDir)), true, true);
    });
    m_scroll.setInterval(16);
    connect(&m_scroll, &QTimer::timeout, this, &Gamepad::scrollTick);
    // Held input stays held through a brief inactive flicker; only a hidden window drops it.
    connect(qApp, &QGuiApplication::applicationStateChanged, this, [this](Qt::ApplicationState s) {
        if (m_inputLog) count(QStringLiteral("app state"), QString::number(int(s)));
        if (!active()) releaseAll();
    });
    connect(qApp, &QGuiApplication::focusWindowChanged, this, [this](QWindow* w) {
        if (w) m_lastWindow = w;
        if (m_inputLog) count(QStringLiteral("focus window"), w ? QStringLiteral("ours") : QStringLiteral("none"));
    });
    m_inputLog = !qEnvironmentVariable("FTPLUS_INPUT_LOG").isEmpty();
    m_inputLogAll = qEnvironmentVariable("FTPLUS_INPUT_LOG") == QLatin1String("2");
    qApp->installEventFilter(this);   // fine wheel steps become a glide
    m_wheelClock.start();
    if (m_inputLog) {
        connect(&m_logFlush, &QTimer::timeout, this, &Gamepad::flushInputLog);
        m_logFlush.start(1000);
        log(QStringLiteral("input log on"));
    }
}

Gamepad::~Gamepad() {
    if (m_sdl) SDL_QuitSubSystem(SDL_INIT_GAMEPAD);
}

bool Gamepad::start() {
    // SDL has no window of its own here; Plus decides itself when to ignore the pad.
    SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
    if (!SDL_InitSubSystem(SDL_INIT_GAMEPAD)) {
        qWarning("gamepad: SDL_Init failed: %s", SDL_GetError());
        log(QStringLiteral("gamepad: SDL could not start: %1").arg(QString::fromUtf8(SDL_GetError())));
        return false;
    }
    m_sdl = true;
    m_poll.start(16);
    return true;
}

QWindow* Gamepad::target() const {
    if (QWindow* f = QGuiApplication::focusWindow()) return f;
    if (m_lastWindow && m_lastWindow->isVisible()) return m_lastWindow;
    for (QWindow* w : QGuiApplication::topLevelWindows())
        if (w->isVisible() && qobject_cast<QQuickWindow*>(w)) return w;
    return nullptr;
}

QQuickWindow* Gamepad::quickTarget() const { return qobject_cast<QQuickWindow*>(target()); }

QQuickItem* Gamepad::focusItem() const {
    QQuickWindow* qw = quickTarget();
    if (!qw) return nullptr;
    if (QQuickItem* f = qw->activeFocusItem()) { m_lastFocus = f; return f; }
    // Qt Quick drops its focus item while the window is inactive: use where focus was.
    return m_lastFocus && m_lastFocus->window() == qw && m_lastFocus->isVisible() ? m_lastFocus.data() : nullptr;
}

bool Gamepad::active() const {
    const QWindow* w = target();
    return w && w->isVisible() && w->visibility() != QWindow::Minimized && w->visibility() != QWindow::Hidden;
}

void Gamepad::releaseAll() {
    m_repeat.stop();
    m_scroll.stop();
    m_heldDir = -1;
    m_aKey = 0;
    m_rightY = 0;
    for (bool& s : m_stick) s = false;
}

void Gamepad::sendKey(int key, bool down, bool autoRepeat) {
    QWindow* w = target();
    if (!w || !key) return;
    QString text;
    if (key == Qt::Key_Space) text = " ";
    else if (key == Qt::Key_Return) text = "\r";
    else if (key == Qt::Key_Escape) text = QString(QChar(0x1b));
    QKeyEvent ev(down ? QEvent::KeyPress : QEvent::KeyRelease, key, Qt::NoModifier, text, autoRepeat);
    m_sending = true;
    auto* qw = qobject_cast<QQuickWindow*>(w);
    QQuickItem* item = qw && !qw->activeFocusItem() ? focusItem() : nullptr;
    if (item) {
        // The window is inactive for a moment: hand the key to the focused item and up, as Qt Quick would.
        if (m_inputLog && down) count(QStringLiteral("pad key to the item (window inactive)"));
        for (; item; item = item->parentItem()) {
            ev.setAccepted(true);
            QCoreApplication::sendEvent(item, &ev);
            if (ev.isAccepted()) break;
        }
    } else {
        QCoreApplication::sendEvent(w, &ev);
    }
    m_sending = false;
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
            m_repeats = 0;
            // After a right-stick scroll the first press brings focus to what's in view; holding moves on from there.
            if (!rehomeFocus()) sendKey(keyFor(b), true);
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
            QQuickItem* f = focusItem();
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

void Gamepad::axis(Axis a, int value) {
    if (m_inputLog) {
        static const char* names[] = {"left x", "left y", "right x", "right y"};
        count(QStringLiteral("axis ") + names[a], QString::number(value));
    }
    if (a == RightY) {
        m_rightY = value;
        if (qAbs(value) >= kScrollDeadzone && !m_scroll.isActive() && active()) {
            m_scrollClock.restart();
            m_scroll.start();
        }
        return;
    }
    if (a == RightX) return;
    auto set = [&](int idx, Button b, bool on) {
        if (m_stick[idx] == on) return;
        m_stick[idx] = on;
        button(b, on);
    };
    if (a == LeftY) {
        set(0, Up, m_stick[0] ? value < -kStickOff : value < -kStickOn);
        set(1, Down, m_stick[1] ? value > kStickOff : value > kStickOn);
    } else {
        set(2, Left, m_stick[2] ? value < -kStickOff : value < -kStickOn);
        set(3, Right, m_stick[3] ? value > kStickOff : value > kStickOn);
    }
}

// The view to scroll: the nearest one around focus, else the biggest one on the page.
QQuickItem* Gamepad::scrollView() const {
    QQuickItem* f = focusItem();
    for (QQuickItem* p = f; p; p = p->parentItem()) {
        if (scrollable(p)) return p;
        if (p->inherits("QQuickPopupItem")) return nullptr;   // a menu or sheet that doesn't scroll
    }
    QQuickWindow* qw = quickTarget();
    QQuickItem* best = nullptr;
    if (qw) biggestView(qw->contentItem(), best);
    return best;
}

void Gamepad::scrollTick() {
    const qint64 now = m_wheelClock.elapsed();
    const bool gliding = m_wheelView && now < m_wheelUntil;
    if (!gliding && (qAbs(m_rightY) < kScrollDeadzone || !active())) { m_scroll.stop(); return; }
    const double dt = qMin<qint64>(m_scrollClock.restart(), 50) / 1000.0;
    QQuickItem* v = gliding ? m_wheelView.data() : scrollView();
    if (!v) return;
    double dy;
    if (gliding) {
        // Full speed while steps keep coming, easing out over the last 150 ms.
        dy = m_wheelVel * qMin(1.0, (m_wheelUntil - now) / 150.0) * dt;
    } else {
        // Speed follows how far the stick is pushed, gently at first.
        const double t = (qAbs(m_rightY) - kScrollDeadzone) / double(32767 - kScrollDeadzone);
        dy = (m_rightY > 0 ? 1 : -1) * (kScrollMinPx + (kScrollMaxPx - kScrollMinPx) * t * t) * dt;
    }
    const qreal y = v->property("contentY").toReal();
    const qreal origin = v->property("originY").toReal();
    const qreal top = origin - v->property("topMargin").toReal();
    const qreal bottom = origin + v->property("contentHeight").toReal() + v->property("bottomMargin").toReal() - v->height();
    if (bottom <= top) return;
    const qreal ny = qBound(top, y + dy, bottom);
    if (qFuzzyCompare(ny + 1, y + 1)) return;
    v->setProperty("contentY", ny);
    m_scrolled = v;
}

// Focus scrolled out of view by the right stick: move it to what's in view instead of jumping back.
bool Gamepad::rehomeFocus() {
    QQuickItem* view = m_scrolled;
    m_scrolled = nullptr;
    QQuickItem* f = focusItem();
    if (!view || !view->isVisible() || !f || !(f == view || view->isAncestorOf(f))) return false;
    const QRectF vp(0, 0, view->width(), view->height());
    auto inView = [&](QQuickItem* i) { return i && vp.contains(i->mapRectToItem(view, QRectF(0, 0, i->width(), i->height())).center()); };
    if (view->inherits("QQuickItemView")) {
        if (inView(view->property("currentItem").value<QQuickItem*>())) return false;
        int idx = -1;
        QMetaObject::invokeMethod(view, "indexAt", Q_RETURN_ARG(int, idx),
                                  Q_ARG(qreal, view->property("contentX").toReal() + view->width() / 2),
                                  Q_ARG(qreal, view->property("contentY").toReal() + view->height() / 2));
        if (idx < 0) return false;
        view->setProperty("currentIndex", idx);
        return true;
    }
    if (inView(f)) return false;
    QQuickItem* best = nullptr;
    qreal bestY = 0;
    if (QQuickItem* content = view->property("contentItem").value<QQuickItem*>()) firstInView(content, view, best, bestY);
    if (!best) return false;
    best->forceActiveFocus(Qt::TabFocusReason);
    return true;
}

// A fine wheel step (less than a mouse notch, no pixel delta: Steam's stick-to-wheel) starts or keeps a glide of
// the view under the pointer. Mouse notches and touchpads scroll as usual. Zero steps keep a glide going.
bool Gamepad::glideWheel(QQuickWindow* qw, const QWheelEvent* w) {
    if (!qw || !w->pixelDelta().isNull()) return false;
    const int a = w->angleDelta().y();
    const qint64 now = m_wheelClock.elapsed();
    if (a == 0) {
        if (w->angleDelta().x() != 0 || !m_wheelView || now >= m_wheelUntil) return false;
        m_wheelUntil = now + kWheelHoldMs;
        return true;
    }
    if (qAbs(a) >= 120) return false;
    QQuickItem* view = nullptr;
    for (QQuickItem* i = qw->contentItem(); i;) {
        QQuickItem* c = i->childAt(i->mapFromScene(w->scenePosition()).x(), i->mapFromScene(w->scenePosition()).y());
        if (!c) break;
        i = c;
        if (scrollable(c)) view = c;   // the innermost scrollable under the pointer
    }
    if (!view) view = scrollView();
    if (!view) return false;
    const double sign = (a > 0) != w->inverted() ? -1 : 1;   // wheel up = towards the top
    m_wheelVel = sign * qMin(kWheelMaxPx, kWheelPxPer36 * qAbs(a) / 36.0);
    m_wheelView = view;
    m_wheelUntil = now + kWheelHoldMs;
    if (!m_scroll.isActive()) { m_scrollClock.restart(); m_scroll.start(); }
    return true;
}

bool Gamepad::eventFilter(QObject* obj, QEvent* ev) {
    if (!qobject_cast<QWindow*>(obj)) return false;
    switch (ev->type()) {
    case QEvent::KeyPress: {
        const auto* k = static_cast<QKeyEvent*>(ev);
        count(QStringLiteral("key %1 %2%3").arg(m_sending ? "pad" : "other", QKeySequence(k->key()).toString(),
                                                k->isAutoRepeat() ? " (repeat)" : ""));
        break;
    }
    case QEvent::Wheel: {
        const auto* w = static_cast<QWheelEvent*>(ev);
        if (m_inputLogAll)
            log(QStringLiteral("wheel %1ms angle %2,%3 pixels %4,%5 phase %6 source %7 inverted %8")
                    .arg(m_wheelClock.elapsed()).arg(w->angleDelta().x()).arg(w->angleDelta().y())
                    .arg(w->pixelDelta().x()).arg(w->pixelDelta().y()).arg(int(w->phase())).arg(int(w->source()))
                    .arg(w->inverted()));
        else if (m_inputLog)
            count(QStringLiteral("wheel"), QStringLiteral("angle %1 pixels %2").arg(w->angleDelta().y()).arg(w->pixelDelta().y()));
        if (glideWheel(qobject_cast<QQuickWindow*>(obj), w)) return true;
        break;
    }
    case QEvent::FocusIn: count(QStringLiteral("window focus in")); break;
    case QEvent::FocusOut: count(QStringLiteral("window focus out")); break;
    default: break;
    }
    return false;
}

void Gamepad::count(const QString& what, const QString& last) {
    if (!m_inputLog) return;
    m_counts[what]++;
    if (!last.isEmpty()) m_last[what] = last;
}

void Gamepad::flushInputLog() {
    if (m_counts.isEmpty()) return;
    QStringList parts;
    for (auto it = m_counts.cbegin(); it != m_counts.cend(); ++it)
        parts << QStringLiteral("%1 x%2%3").arg(it.key()).arg(it.value())
                     .arg(m_last.contains(it.key()) ? " (last " + m_last[it.key()] + ")" : QString());
    parts.sort();
    log("input: " + parts.join(", "));
    m_counts.clear();
    m_last.clear();
}

void Gamepad::log(const QString& line) const {
    const QString dir = Paths::fromEnvironment().logsDir();
    QDir().mkpath(dir);
    QFile f(dir + "/frametanium-plus.log");
    if (f.open(QIODevice::Append))
        f.write((QDateTime::currentDateTime().toString("yyyy-MM-dd HH:mm:ss") + " " + line + "\n").toUtf8());
}

void Gamepad::poll() {
    SDL_Event e;
    while (SDL_PollEvent(&e)) {
        switch (e.type) {
        case SDL_EVENT_GAMEPAD_ADDED:
            if (SDL_Gamepad* g = SDL_OpenGamepad(e.gdevice.which)) {
                m_pads++;
                m_name = QString::fromUtf8(SDL_GetGamepadName(g));
                log(QStringLiteral("gamepad connected: %1").arg(m_name));
                emit connectedChanged();
            }
            break;
        case SDL_EVENT_GAMEPAD_REMOVED:
            if (SDL_Gamepad* g = SDL_GetGamepadFromID(e.gdevice.which)) SDL_CloseGamepad(g);
            m_pads = qMax(0, m_pads - 1);
            log(QStringLiteral("gamepad disconnected"));
            releaseAll();
            emit connectedChanged();
            break;
        case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
        case SDL_EVENT_GAMEPAD_BUTTON_UP: {
            const bool down = e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN;
            if (m_inputLog && down) count(QStringLiteral("button"), QString::number(e.gbutton.button));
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
            switch (e.gaxis.axis) {
            case SDL_GAMEPAD_AXIS_LEFTX: axis(LeftX, e.gaxis.value); break;
            case SDL_GAMEPAD_AXIS_LEFTY: axis(LeftY, e.gaxis.value); break;
            case SDL_GAMEPAD_AXIS_RIGHTX: axis(RightX, e.gaxis.value); break;
            case SDL_GAMEPAD_AXIS_RIGHTY: axis(RightY, e.gaxis.value); break;
            default: break;
            }
            break;
        default:
            break;
        }
    }
}

} // namespace ftp
