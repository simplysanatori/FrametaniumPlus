#include "ArtModel.h"
#include "JobTracker.h"

namespace ftp {

void ArtModel::load() {
    if (m_appId.isEmpty()) return;
    const int req = ++m_request;
    m_loading = true;
    m_error.clear();
    m_list.clear();
    emit changed();
    Services::core->searchArt(m_appId, m_kind).then(this, [this, req](const Result<QList<ArtCandidate>>& r) {
        if (req != m_request) return;
        m_loading = false;
        if (r.ok()) m_list = *r.value; else m_error = r.error;
        emit changed();
    });
}

QVariantList ArtModel::candidates() const {
    QVariantList out;
    for (int i = 0; i < m_list.size(); ++i)
        out << QVariantMap{{"index", i}, {"id", m_list[i].id}, {"thumb", m_list[i].thumbUrl.isEmpty() ? m_list[i].url : m_list[i].thumbUrl},
                           {"author", m_list[i].author}};
    return out;
}

void ArtModel::apply(int index) {
    if (index < 0 || index >= m_list.size()) return;
    Services::jobs->applyArt(m_appId, m_list[index]);
    m_applied[artKindToString(m_kind)] = m_list[index].id;
    emit changed();
}

} // namespace ftp
