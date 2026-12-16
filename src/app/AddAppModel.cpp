#include "AddAppModel.h"
#include "JobTracker.h"
#include <QRegularExpression>

namespace ftp {

namespace {
// A full link (GitHub, GitLab, Forgejo): preview it. Anything else (words, owner/, owner/na…): search GitHub for
// suggestions, and preview when a suggestion matches exactly or on Enter.
bool isLink(const QString& t) {
    static const QRegularExpression re(R"(^(?:https?://)?[\w-]+(?:\.[\w-]+)+(?::\d+)?/[\w.-]+/[\w.-]+(?:/\S*)?$)", QRegularExpression::CaseInsensitiveOption);
    return re.match(t).hasMatch();
}
bool isOwnerName(const QString& t) {
    static const QRegularExpression re(R"(^[\w.-]+/[\w.-]+$)");
    return re.match(t).hasMatch();
}
// The options that change which release/download is picked.
bool samePick(const AppOptions& a, const AppOptions& b) {
    return a.includePrereleases == b.includePrereleases && a.fallbackToOlderReleases == b.fallbackToOlderReleases &&
           a.assetRegex == b.assetRegex && a.excludeTagsRegex == b.excludeTagsRegex;
}
} // namespace

AddAppModel::AddAppModel(QObject* parent) : QObject(parent) {
    m_debounce.setSingleShot(true);
    m_debounce.setInterval(400);
    connect(&m_debounce, &QTimer::timeout, this, &AddAppModel::lookUp);
    m_reresolve.setSingleShot(true);
    m_reresolve.setInterval(800);
    connect(&m_reresolve, &QTimer::timeout, this, [this] {
        if (m_preview && !samePick(m_options, m_previewOptions)) resolve(m_preview->config.url);
    });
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

void AddAppModel::resolveNow() {
    const QString t = m_url.trimmed();
    if (t.isEmpty() || m_preview || m_resolving) return;
    m_debounce.stop();
    resolve(t);
}

void AddAppModel::resolve(const QString& t) {
    const int req = ++m_request;
    m_suggestions.clear();
    m_searching = false;
    emit suggestionsChanged();
    m_resolving = true;
    m_error.clear();
    emit previewChanged();
    const AppOptions used = m_options;
    Services::core->resolveUrl(t, used).then(this, [this, req, used](const Result<ResolvedApp>& r) {
        if (req != m_request) return;
        m_resolving = false;
        if (r.ok()) { m_preview = *r.value; m_previewOptions = used; } else m_error = r.error;
        emit previewChanged();
    });
}

void AddAppModel::lookUp() {
    const QString t = m_url.trimmed();
    if (isLink(t)) { resolve(t); return; }
    const int req = ++m_request;
    m_searching = true;
    emit suggestionsChanged();
    Services::core->searchGithub(t).then(this, [this, req, t](const Result<QList<AppConfig>>& r) {
        if (req != m_request) return;
        m_searching = false;
        m_suggestions.clear();
        QString exact;
        if (r.ok()) {
            for (const auto& c : *r.value) {
                m_suggestions << QVariantMap{{"name", c.name}, {"author", c.author}, {"url", c.url}};
                if (isOwnerName(t) && t.compare(c.author + "/" + c.name, Qt::CaseInsensitive) == 0) exact = c.url;
            }
        } else { m_error = r.error; emit previewChanged(); }
        emit suggestionsChanged();
        if (!exact.isEmpty()) resolve(exact);
    });
}

bool AddAppModel::alreadyAdded() const {
    if (!m_preview) return false;
    for (const auto& a : Services::core->apps())
        if (a.id == m_preview->config.id || a.url.compare(m_preview->config.url, Qt::CaseInsensitive) == 0) return true;
    return false;
}

void AddAppModel::setOption(const QString& key, const QVariant& value) {
    m_options = optionsFromMap({{key, value}}, m_options);
    if (key == "kind") m_options.trackOnly = value.toString() == "track";
    if (key == "trackOnly" && value.toBool()) m_options.kind = InstallKind::TrackOnly;
    emit optionsChanged();
    if (m_preview && !samePick(m_options, m_previewOptions)) m_reresolve.start();
}

void AddAppModel::pickSuggestion(int index) {
    const auto m = m_suggestions.value(index).toMap();
    if (m.isEmpty()) return;
    setUrl(m["author"].toString() + "/" + m["name"].toString());
    m_debounce.stop();
    resolve(m["url"].toString());
}

QString AddAppModel::add(bool install) {
    if (!m_preview) return {};
    AppConfig c = m_preview->config;
    c.options = m_options;
    // What the lookup found wins over Auto (an AppImage = AppImage), unless the
    // options that change the pick were changed after it (then the check after adding decides).
    if (samePick(m_options, m_previewOptions)) {
        // No Frame download: added anyway; Install on its page offers the files.
        if (m_preview->installable && c.options.kind == InstallKind::Auto) c.options.kind = m_preview->config.options.kind;
        c.options.includePrereleases = m_preview->config.options.includePrereleases;   // it may only have those
    }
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
