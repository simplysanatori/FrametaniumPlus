#include "SettingsModel.h"

namespace ftp {

SettingsModel::SettingsModel(ICore* core, QObject* parent) : QObject(parent), m_core(core), m_s(core->settings()) {
    connect(core, &ICore::settingsChanged, this, [this] { m_s = m_core->settings(); emit changed(); });
}

void SettingsModel::apply(const Settings& s) {
    m_s = s;
    m_core->setSettings(s);
    emit changed();
}

} // namespace ftp
