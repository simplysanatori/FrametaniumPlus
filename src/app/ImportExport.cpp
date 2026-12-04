#include "ImportExport.h"
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>

namespace ftp {

namespace {
QString expand(QString p) {
    p = p.trimmed();
    if (p == "~") return QDir::homePath();
    if (p.startsWith("~/")) p = QDir::homePath() + p.mid(1);
    return p;
}
QString fuApps() { return QDir::homePath() + "/.config/frame-updates/apps.json"; }
QString fuInstalled() { return QDir::homePath() + "/.local/share/frame-updates/installed.json"; }
} // namespace

QString ImportExport::defaultExportPath() const { return "~/frametanium-plus-apps.json"; }

bool ImportExport::frameUpdatesFound() const { return QFileInfo::exists(fuApps()) || QFileInfo::exists(fuInstalled()); }

QString ImportExport::describe(const ImportReport& r) const {
    QStringList parts;
    parts << tr("Added %1, updated %2, skipped %3").arg(r.added).arg(r.updated).arg(r.skipped);
    parts << r.messages;
    return parts.join('\n');
}

void ImportExport::exportTo(const QString& path) {
    const QString p = expand(path);
    if (p.isEmpty()) { setReport(tr("Enter a file path"), false); return; }
    QSaveFile f(p);
    if (!f.open(QIODevice::WriteOnly) || f.write(Services::core->exportJson()) < 0 || !f.commit()) {
        setReport(tr("Couldn't write %1: %2").arg(p, f.errorString()), false);
        return;
    }
    setReport(tr("Saved %1").arg(p), true);
}

void ImportExport::importFrom(const QString& path) {
    const QString p = expand(path);
    QFile f(p);
    if (!f.open(QIODevice::ReadOnly)) { setReport(tr("Couldn't open %1").arg(p), false); return; }
    const ImportReport r = Services::core->importJson(f.readAll());
    setReport(describe(r), r.added + r.updated > 0 || r.messages.isEmpty());
}

void ImportExport::importFrameUpdates() {
    ImportReport total;
    bool any = false;
    for (const QString& p : {fuApps(), fuInstalled()}) {
        QFile f(p);
        if (!f.open(QIODevice::ReadOnly)) continue;
        any = true;
        const ImportReport r = Services::core->importJson(f.readAll());
        total.added += r.added; total.updated += r.updated; total.skipped += r.skipped; total.messages << r.messages;
    }
    if (!any) { setReport(tr("No frame-updates lists found"), false); return; }
    setReport(describe(total), true);
}

QVariantList ImportExport::managers() const {
    QVariantList out;
    for (const auto& m : Services::core->otherManagers())
        out << QVariantMap{{"key", m.key}, {"name", m.name}, {"apps", m.apps}, {"file", m.file}};
    return out;
}

void ImportExport::importManager(const QString& key) {
    const ImportReport r = Services::core->importFromManager(key);
    setReport(describe(r), r.added + r.updated > 0 || r.messages.isEmpty());
}

} // namespace ftp
