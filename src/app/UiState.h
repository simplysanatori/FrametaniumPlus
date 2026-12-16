// UI-wide state for QML: keyboard/pad vs pointer mode (drives the focus highlight), the open-popup stack
// (B on the pad closes the top one), scrolling the focused item into view, and small text helpers.
#pragma once
#include <QObject>
#include <QPointer>
#include <QQuickItem>
#include <QSettings>

namespace ftp {

class UiState : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool keyboardMode READ keyboardMode WRITE setKeyboardMode NOTIFY keyboardModeChanged)
    Q_PROPERTY(bool popupOpen READ popupOpen NOTIFY popupsChanged)
    Q_PROPERTY(bool fake READ fake CONSTANT)
    Q_PROPERTY(QString version READ version CONSTANT)
    Q_PROPERTY(QString newerVersion READ newerVersion NOTIFY newerVersionChanged)   // installed over this copy; "" = none
public:
    UiState(bool fake, QObject* parent = nullptr);

    bool keyboardMode() const { return m_keyboard; }
    void setKeyboardMode(bool on);
    bool popupOpen() const { return !m_popups.isEmpty(); }
    bool fake() const { return m_fake; }
    QString version() const;
    QString newerVersion() const { return m_newer; }
    void lookForNewer();

    Q_INVOKABLE void popupOpened(QObject* popup);
    Q_INVOKABLE void popupClosed(QObject* popup);
    Q_INVOKABLE QObject* topPopup() const;
    // Scrolls the nearest Flickable ancestor (not ListView/GridView) so the item is fully visible.
    Q_INVOKABLE void ensureVisible(QQuickItem* item);
    // Moves focus to the next/previous item in the tab chain, staying inside `scope` when given.
    Q_INVOKABLE bool moveFocus(QQuickItem* from, bool forward, QQuickItem* scope = nullptr);
    Q_INVOKABLE bool isTextInput(QQuickItem* item) const;
    // The item with keyboard focus in the focused (or only) window.
    Q_INVOKABLE QQuickItem* focusItem() const;
    Q_INVOKABLE bool inPopup(QQuickItem* item) const;                       // inside any popup (menu, sheet)
    Q_INVOKABLE bool isInside(QQuickItem* item, QQuickItem* container) const;
    Q_INVOKABLE void setMenuReturn(QQuickItem* item) { m_menuReturn = item; }
    Q_INVOKABLE QQuickItem* menuReturn() const { return m_menuReturn; }
    // UI-only preferences (sort order, Discover's seen/hidden lists) in ~/.config/frametanium-plus/ui.ini.
    Q_INVOKABLE QVariant pref(const QString& key, const QVariant& fallback = {}) const;
    Q_INVOKABLE void setPref(const QString& key, const QVariant& value);
    Q_INVOKABLE QString homePath() const;
    Q_INVOKABLE QString clipboardText() const;

signals:
    void newerVersionChanged();
    void keyboardModeChanged();
    void popupsChanged();

protected:
    bool eventFilter(QObject* obj, QEvent* ev) override;

private:
    QString m_newer;
    bool m_keyboard = false;
    bool m_fake;
    QList<QPointer<QObject>> m_popups;
    mutable QSettings m_prefs;
    QPointer<QQuickItem> m_menuReturn;
};

} // namespace ftp
