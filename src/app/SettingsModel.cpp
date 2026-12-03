#include "SettingsModel.h"
#include "../core/background.h"
#include <QCoreApplication>

namespace ftp {

SettingsModel::SettingsModel(ICore* core, QObject* parent) : QObject(parent), m_core(core), m_s(core->settings()) {
    connect(core, &ICore::settingsChanged, this, [this] { m_s = m_core->settings(); emit changed(); });
}

void SettingsModel::apply(const Settings& s) {
    m_s = s;
    m_core->setSettings(s);
    emit changed();
}

void SettingsModel::setBackground(const QString& v) {
    if (v == m_s.background) return;
    const QString e = background::apply(v, QCoreApplication::applicationDirPath());
    if (!e.isEmpty()) {
        emit message(tr("Background updates: %1").arg(e), true);
        emit changed();   // the choice snaps back
        return;
    }
    Settings s = m_s;
    s.background = v;
    apply(s);
}

} // namespace ftp
