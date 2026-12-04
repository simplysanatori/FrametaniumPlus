// SDL3 gamepad → the same keys a desktop keyboard sends, delivered to the focused window.
// D-pad / left stick = arrows (with repeat), A = Space (Return in a text field), X = Menu key.
// B, Y, LB, RB, Start, Select become `action(name)` for QML: back, search, prevTab, nextTab, updateAll, check.
// The pad is ignored while the window isn't active.
#pragma once
#include <QObject>
#include <QTimer>

namespace ftp {

class Gamepad : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool connected READ connected NOTIFY connectedChanged)
    Q_PROPERTY(QString name READ name NOTIFY connectedChanged)
public:
    enum Button { A, B, X, Y, LB, RB, Start, Select, Up, Down, Left, Right };
    Q_ENUM(Button)

    explicit Gamepad(QObject* parent = nullptr);
    ~Gamepad() override;

    bool connected() const { return m_pads > 0; }
    QString name() const { return m_name; }
    bool start();   // false if SDL can't do gamepads here
    // The single entry point for pad input (also used by the dev key script).
    void button(Button b, bool down);
    void setIgnoreFocus(bool on) { m_ignoreFocus = on; }   // dev script under offscreen

signals:
    void connectedChanged();
    void action(const QString& name);

private:
    void poll();
    void sendKey(int key, bool down, bool autoRepeat = false);
    bool openSteamKeyboard();
    bool active() const;
    void releaseAll();
    void axis(int axis, int value);

    QTimer m_poll;
    QTimer m_repeat;
    int m_heldDir = -1;      // Button value of the held direction, -1 = none
    int m_aKey = 0;          // key sent for A (Space or Return), so release matches press
    int m_pads = 0;
    QString m_name;
    bool m_sdl = false;
    bool m_ignoreFocus = false;
    bool m_stick[4] = {false, false, false, false};   // up, down, left, right from the left stick
};

} // namespace ftp
