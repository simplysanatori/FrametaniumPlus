// Import/Export: our JSON to/from a path, and the frame-updates lists.
#pragma once
#include "Common.h"
#include <QObject>
#include <QtQml/qqmlregistration.h>

namespace ftp {

class ImportExport : public QObject {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QString defaultExportPath READ defaultExportPath CONSTANT)
    Q_PROPERTY(QString report READ report NOTIFY reportChanged)
    Q_PROPERTY(bool reportOk READ reportOk NOTIFY reportChanged)
    Q_PROPERTY(bool frameUpdatesFound READ frameUpdatesFound CONSTANT)
public:
    explicit ImportExport(QObject* parent = nullptr) : QObject(parent) {}
    QString defaultExportPath() const;
    QString report() const { return m_report; }
    bool reportOk() const { return m_ok; }
    bool frameUpdatesFound() const;
    Q_INVOKABLE void exportTo(const QString& path);
    Q_INVOKABLE void importFrom(const QString& path);
    Q_INVOKABLE void importFrameUpdates();
    // Other app managers with apps we don't have: [{key, name, apps, file}].
    Q_INVOKABLE QVariantList managers() const;
    Q_INVOKABLE void importManager(const QString& key);
signals:
    void reportChanged();
private:
    void setReport(const QString& text, bool ok) { m_report = text; m_ok = ok; emit reportChanged(); }
    QString describe(const ImportReport& r) const;
    QString m_report;
    bool m_ok = true;
};

} // namespace ftp
