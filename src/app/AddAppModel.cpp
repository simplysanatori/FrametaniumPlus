#include "AddAppModel.h"
#include "JobTracker.h"
#include <QRegularExpression>

namespace ftp {

namespace {
// A link or owner/name: preview it. Plain words: search GitHub.
bool looksLikeRepo(const QString& t) {
    static const QRegularExpression re(R"(^(?:https?://)?(?:www\.)?(?:github\.com/)?[\w.-]+/[\w.-]+/?$)");
    return re.match(t).hasMatch();
}
} // namespace

AddAppModel::AddAppModel(QObject* parent) : QObject(parent) {
    m_debounce.setSingleShot(true);
    m_debounce.setInterval(400);
    connect(&m_debounce, &QTimer::timeout, this, &AddAppModel::lookUp);
    resetOptions();
}

void AddAppModel::resetOptions() {
    m_options = AppOptions{};
    const Settings s = Services::core->settings();
    m_options.includePrereleases = s.prereleasesByDefault;
    m_options.addToSteam = s.addToSteamByDefault;
    emit optionsChanged();
}

void AddAppModel::setUrl(const QString& u) {
    if (u == m_url) return;
    m_url = u;
    emit urlChanged();
    ++m_request;   // drop replies for the old text
    m_preview.reset();
    m_error.clear();
    m_resolving = false;
    m_searching = false;
    emit previewChanged();
    if (m_url.trimmed().size() < 3) {
        m_suggestions.clear();
        emit suggestionsChanged();
        m_debounce.stop();
        return;
    }
    m_debounce.start();
}

void AddAppModel::lookUp() {
    const QString t = m_url.trimmed();
    const int req = ++m_request;
    if (looksLikeRepo(t)) {
        m_suggestions.clear();
        emit suggestionsChanged();
        m_resolving = true;
        emit previewChanged();
        Services::core->resolveUrl(t, m_options).then(this, [this, req](const Result<AppConfig>& r) {
            if (req != m_request) return;
            m_resolving = false;
            if (r.ok()) m_preview = *r.value; else m_error = r.error;
            emit previewChanged();
        });
    } else {
        m_searching = true;
        emit suggestionsChanged();
        Services::core->searchGithub(t).then(this, [this, req](const Result<QList<AppConfig>>& r) {
            if (req != m_request) return;
            m_searching = false;
            m_suggestions.clear();
            if (r.ok())
                for (const auto& c : *r.value) m_suggestions << QVariantMap{{"name", c.name}, {"author", c.author}, {"url", c.url}};
            else { m_error = r.error; emit previewChanged(); }
            emit suggestionsChanged();
        });
    }
}

bool AddAppModel::alreadyAdded() const {
    if (!m_preview) return false;
    for (const auto& a : Services::core->apps())
        if (a.id == m_preview->id || a.url.compare(m_preview->url, Qt::CaseInsensitive) == 0) return true;
    return false;
}

void AddAppModel::setOption(const QString& key, const QVariant& value) {
    m_options = optionsFromMap({{key, value}}, m_options);
    if (key == "kind") m_options.trackOnly = value.toString() == "track";
    if (key == "trackOnly" && value.toBool()) m_options.kind = InstallKind::TrackOnly;
    emit optionsChanged();
}

void AddAppModel::pickSuggestion(int index) {
    const auto m = m_suggestions.value(index).toMap();
    if (m.isEmpty()) return;
    setUrl(m["author"].toString() + "/" + m["name"].toString());
    m_debounce.stop();
    lookUp();
}

QString AddAppModel::add(bool install) {
    if (!m_preview) return {};
    AppConfig c = *m_preview;
    c.options = m_options;
    Services::core->addApp(c);
    if (install && !c.options.trackOnly) Services::jobs->install(c.id);
    const QString id = c.id;
    return id;
}

void AddAppModel::clear() {
    setUrl({});
    resetOptions();
}

} // namespace ftp
