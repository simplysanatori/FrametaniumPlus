#include "UiState.h"
#include <QClipboard>
#include <QDir>
#include <QGuiApplication>
#include <QKeyEvent>
#include <QQuickWindow>

namespace ftp {

UiState::UiState(bool fake, QObject* parent)
    : QObject(parent), m_fake(fake),
      // --fake keeps its own prefs, so test runs don't answer the first-start import for real.
      m_prefs(QDir::homePath() + "/.config/frametanium-plus/" + (fake ? "ui-fake.ini" : "ui.ini"), QSettings::IniFormat) {
    qApp->installEventFilter(this);
}

QString UiState::version() const { return QCoreApplication::applicationVersion(); }

void UiState::lookForNewer() {
    QFile f(QCoreApplication::applicationDirPath() + "/VERSION");
    const QString v = f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readLine(128)).trimmed() : QString();
    const QString now = v == version() ? QString() : v;
    if (now == m_newer) return;
    m_newer = now;
    emit newerVersionChanged();
}

void UiState::setKeyboardMode(bool on) {
    if (on == m_keyboard) return;
    m_keyboard = on;
    emit keyboardModeChanged();
}

bool UiState::eventFilter(QObject* obj, QEvent* ev) {
    switch (ev->type()) {
    case QEvent::KeyPress: {
        const int k = static_cast<QKeyEvent*>(ev)->key();
        if (k != Qt::Key_Shift && k != Qt::Key_Control && k != Qt::Key_Alt && k != Qt::Key_Meta) setKeyboardMode(true);
        break;
    }
    case QEvent::MouseButtonPress:
    case QEvent::TouchBegin:
        if (qobject_cast<QWindow*>(obj)) setKeyboardMode(false);
        break;
    default:
        break;
    }
    return false;
}

void UiState::popupOpened(QObject* popup) {
    m_popups.removeAll(popup);
    m_popups << popup;
    emit popupsChanged();
}

void UiState::popupClosed(QObject* popup) {
    m_popups.removeAll(popup);
    m_popups.removeAll(nullptr);
    emit popupsChanged();
}

QObject* UiState::topPopup() const {
    for (auto i = m_popups.size() - 1; i >= 0; --i) if (m_popups[i]) return m_popups[i];
    return nullptr;
}

void UiState::ensureVisible(QQuickItem* item) {
    if (!item) return;
    for (QQuickItem* p = item->parentItem(); p; p = p->parentItem()) {
        if (!p->inherits("QQuickFlickable")) continue;
        if (p->inherits("QQuickItemView")) return;   // lists scroll to their current item themselves
        QQuickItem* content = p->property("contentItem").value<QQuickItem*>();
        if (!content) return;
        const QRectF r = item->mapRectToItem(content, QRectF(0, 0, item->width(), item->height()));
        const qreal y = p->property("contentY").toReal();
        const qreal h = p->height();
        const qreal margin = 24;
        const qreal contentH = p->property("contentHeight").toReal();
        qreal ny = y;
        if (r.top() - margin < y) ny = r.top() - margin;
        else if (r.bottom() + margin > y + h) ny = qMin(r.bottom() + margin - h, r.top() - margin);
        ny = qBound<qreal>(0, ny, qMax<qreal>(0, contentH - h));
        if (!qFuzzyCompare(ny + 1, y + 1)) p->setProperty("contentY", ny);
        return;
    }
}

bool UiState::moveFocus(QQuickItem* from, bool forward, QQuickItem* scope) {
    if (!from) return false;
    QQuickItem* next = from;
    for (int guard = 0; guard < 500; ++guard) {
        next = next->nextItemInFocusChain(forward);
        if (!next || next == from) return false;
        if (!next->isVisible() || !next->isEnabled()) continue;
        if (scope && !scope->isAncestorOf(next)) {
            // Don't leave the scope (a popup or a page); stop at its edge.
            return false;
        }
        next->forceActiveFocus(forward ? Qt::TabFocusReason : Qt::BacktabFocusReason);
        return true;
    }
    return false;
}

bool UiState::isTextInput(QQuickItem* item) const {
    return item && (item->inherits("QQuickTextInput") || item->inherits("QQuickTextEdit"));
}

QQuickItem* UiState::focusItem() const {
    QWindow* w = QGuiApplication::focusWindow();
    if (!w && !QGuiApplication::topLevelWindows().isEmpty()) w = QGuiApplication::topLevelWindows().first();
    auto* qw = qobject_cast<QQuickWindow*>(w);
    return qw ? qw->activeFocusItem() : nullptr;
}

bool UiState::inPopup(QQuickItem* item) const {
    for (QQuickItem* p = item; p; p = p->parentItem()) if (p->inherits("QQuickPopupItem")) return true;
    return false;
}

bool UiState::isInside(QQuickItem* item, QQuickItem* container) const {
    return item && container && (item == container || container->isAncestorOf(item));
}

QVariant UiState::pref(const QString& key, const QVariant& fallback) const { return m_prefs.value(key, fallback); }
void UiState::setPref(const QString& key, const QVariant& value) { m_prefs.setValue(key, value); }
QString UiState::homePath() const { return QDir::homePath(); }
QString UiState::clipboardText() const { return QGuiApplication::clipboard()->text().trimmed(); }

} // namespace ftp
