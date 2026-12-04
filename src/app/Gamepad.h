// SDL3 gamepad → the same keys a desktop keyboard sends, delivered to our window.
// D-pad / left stick = arrows (repeat that speeds up while held), A = Space (Return in a text field), X = Menu key.
// Right stick = smooth scrolling of the view under focus, faster the further it's pushed.
// B, Y, LB, RB, Start, Select become `action(name)` for QML: back, search, prevTab, nextTab, updateAll, check.
// The pad works while the window is visible: SteamVR's flat window can flicker inactive, so focus isn't required.
// FTPLUS_INPUT_LOG=1 writes a once-a-second summary of what input arrives to the app log.
#pragma once
#include <QElapsedTimer>
#include <QWheelEvent>
#include <QHash>
#include <QObject>
#include <QPointer>
#include <QTimer>

class QWindow;
class QQuickItem;
class QQuickWindow;

namespace ftp {

class Gamepad : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool connected READ connected NOTIFY connectedChanged)
    Q_PROPERTY(QString name READ name NOTIFY connectedChanged)
public:
    enum Button { A, B, X, Y, LB, RB, Start, Select, Up, Down, Left, Right };
    Q_ENUM(Button)
    enum Axis { LeftX, LeftY, RightX, RightY };

    explicit Gamepad(QObject* parent = nullptr);
    ~Gamepad() override;

    bool connected() const { return m_pads > 0; }
    QString name() const { return m_name; }
    bool start();   // false if SDL can't do gamepads here
    // The single entry points for pad input (also used by the dev key script).
    void button(Button b, bool down);
    void axis(Axis a, int value);   // -32768..32767
    void setIgnoreFocus(bool on) { m_ignoreFocus = on; }   // dev script under offscreen

signals:
    void connectedChanged();
    void action(const QString& name);

protected:
    bool eventFilter(QObject* obj, QEvent* ev) override;

private:
    void poll();
    void sendKey(int key, bool down, bool autoRepeat = false);
    bool openSteamKeyboard();
    bool active() const;
    QWindow* target() const;
    QQuickWindow* quickTarget() const;
    QQuickItem* focusItem() const;
    void releaseAll();
    void scrollTick();
    bool glideWheel(QQuickWindow* qw, const QWheelEvent* w);
    QQuickItem* scrollView() const;
    bool rehomeFocus();
    void log(const QString& line) const;
    void count(const QString& what, const QString& last = {});
    void flushInputLog();

    QTimer m_poll;
    QTimer m_repeat;
    QTimer m_scroll;
    QElapsedTimer m_scrollClock;
    int m_heldDir = -1;      // Button value of the held direction, -1 = none
    int m_repeats = 0;       // repeats so far: the repeat speeds up
    int m_aKey = 0;          // key sent for A (Space or Return), so release matches press
    int m_pads = 0;
    int m_rightY = 0;
    QString m_name;
    bool m_sdl = false;
    bool m_ignoreFocus = false;
    bool m_sending = false;  // our own key events (for the input log)
    bool m_stick[4] = {false, false, false, false};   // up, down, left, right from the left stick
    QPointer<QWindow> m_lastWindow;
    mutable QPointer<QQuickItem> m_lastFocus;
    QPointer<QQuickItem> m_scrolled;   // scrolled by the right stick: focus comes back into view on the next arrow
    bool m_inputLog = false;
    bool m_inputLogAll = false;   // FTPLUS_INPUT_LOG=2: every wheel event
    QElapsedTimer m_wheelClock;
    qint64 m_wheelUntil = 0;      // the glide runs until then (ms on m_wheelClock)
    double m_wheelVel = 0;        // px/s, + = down
    QPointer<QQuickItem> m_wheelView;
    QTimer m_logFlush;
    QHash<QString, int> m_counts;
    QHash<QString, QString> m_last;
};

} // namespace ftp
