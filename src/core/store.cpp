#include "store.h"
#include "fileutil.h"
#include "jsonio.h"
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QRegularExpression>

namespace ftp {

QJsonObject Store::readObject(const QString& path) const {
    QByteArray b;
    if (!readFile(path, b)) return {};
    return QJsonDocument::fromJson(b).object();
}

bool Store::writeObject(const QString& path, const QJsonObject& o, int mode) const {
    return atomicWrite(path, QJsonDocument(o).toJson(QJsonDocument::Indented), mode);
}

// ---- apps ----
QList<AppConfig> Store::apps() const {
    QList<AppConfig> out;
    for (const auto& v : readObject(m_paths.appsFile())["apps"].toArray()) {
        AppConfig c = json::configFrom(v.toObject());
        if (!c.id.isEmpty()) out << c;
    }
    return out;
}

std::optional<AppConfig> Store::app(const QString& id) const {
    for (const auto& c : apps()) if (c.id == id) return c;
    return std::nullopt;
}

bool Store::putApp(const AppConfig& c) {
    StoreLock::Section lock(m_paths.lockFile());
    QJsonObject root = readObject(m_paths.appsFile());
    QJsonArray list = root["apps"].toArray();
    bool replaced = false;
    for (int i = 0; i < list.size(); ++i)
        if (list[i].toObject()["id"].toString() == c.id) { list[i] = json::toJson(c); replaced = true; break; }
    if (!replaced) list.append(json::toJson(c));
    root["version"] = 1;
    root["apps"] = list;
    return writeObject(m_paths.appsFile(), root);
}

bool Store::removeApp(const QString& id) {
    StoreLock::Section lock(m_paths.lockFile());
    QJsonObject root = readObject(m_paths.appsFile());
    QJsonArray list = root["apps"].toArray(), kept;
    for (const auto& v : list) if (v.toObject()["id"].toString() != id) kept.append(v);
    root["apps"] = kept;
    return writeObject(m_paths.appsFile(), root);
}

QString Store::uniqueId(const QString& wanted) const {
    QString base = wanted.toLower();
    base.replace(QRegularExpression("[^a-z0-9._-]+"), "-");
    base.remove(QRegularExpression("^[-.]+|[-.]+$"));
    if (base.isEmpty()) base = "app";
    QSet<QString> used;
    for (const auto& c : apps()) used.insert(c.id);
    QString id = base;
    for (int n = 2; used.contains(id); ++n) id = base + "-" + QString::number(n);
    return id;
}

// ---- settings and secrets ----
Settings Store::settings() const {
    Settings s = json::settingsFrom(readObject(m_paths.settingsFile()));
    s.hasGithubToken = !githubToken().isEmpty();
    s.hasSteamGridDbKey = !steamGridDbKey().isEmpty();
    return s;
}

bool Store::putSettings(const Settings& s) {
    StoreLock::Section lock(m_paths.lockFile());
    return writeObject(m_paths.settingsFile(), json::toJson(s));
}

static QString firstLine(const QString& path) {
    QByteArray b;
    if (!readFile(path, b)) return {};
    return QString::fromUtf8(b).section('\n', 0, 0).trimmed();
}

QString Store::githubToken() const {
    const QString env = qEnvironmentVariable("FTPLUS_GITHUB_TOKEN");
    if (!env.isEmpty()) return env;
    return firstLine(m_paths.githubTokenFile());
}

bool Store::setGithubToken(const QString& token) {
    if (token.trimmed().isEmpty()) return QFile::remove(m_paths.githubTokenFile()) || !QFile::exists(m_paths.githubTokenFile());
    return atomicWrite(m_paths.githubTokenFile(), token.trimmed().toUtf8() + "\n", 0600);
}

QString Store::steamGridDbKey() const {
    const QString own = firstLine(m_paths.sgdbKeyFile());
    if (!own.isEmpty()) return own;
    return firstLine(m_paths.home + "/.config/steamgriddb/api_key");
}

bool Store::setSteamGridDbKey(const QString& key) {
    if (key.trimmed().isEmpty()) return QFile::remove(m_paths.sgdbKeyFile()) || !QFile::exists(m_paths.sgdbKeyFile());
    return atomicWrite(m_paths.sgdbKeyFile(), key.trimmed().toUtf8() + "\n", 0600);
}

// ---- state ----
QHash<QString, AppState> Store::states() const {
    QHash<QString, AppState> out;
    const QJsonObject apps = readObject(m_paths.stateFile())["apps"].toObject();
    for (auto it = apps.begin(); it != apps.end(); ++it) out.insert(it.key(), json::stateFrom(it->toObject()));
    return out;
}

AppState Store::state(const QString& id) const {
    return json::stateFrom(readObject(m_paths.stateFile())["apps"].toObject()[id].toObject());
}

bool Store::changeState(const std::function<void(QJsonObject&)>& change) {
    StoreLock::Section lock(m_paths.lockFile());
    QJsonObject root = readObject(m_paths.stateFile());
    change(root);
    root["version"] = 1;
    return writeObject(m_paths.stateFile(), root);
}

bool Store::updateState(const QString& id, const std::function<void(AppState&)>& change) {
    return changeState([&](QJsonObject& root) {
        QJsonObject apps = root["apps"].toObject();
        AppState s = json::stateFrom(apps[id].toObject());
        change(s);
        apps[id] = json::toJson(s);
        root["apps"] = apps;
    });
}

bool Store::removeState(const QString& id) {
    return changeState([&](QJsonObject& root) {
        for (const char* k : {"apps", "extra"}) {
            QJsonObject o = root[k].toObject();
            o.remove(id);
            root[k] = o;
        }
    });
}

QJsonObject Store::extra(const QString& id) const {
    return readObject(m_paths.stateFile())["extra"].toObject()[id].toObject();
}

bool Store::updateExtra(const QString& id, const std::function<void(QJsonObject&)>& change) {
    return changeState([&](QJsonObject& root) {
        QJsonObject all = root["extra"].toObject();
        QJsonObject e = all[id].toObject();
        change(e);
        all[id] = e;
        root["extra"] = all;
    });
}

bool Store::isTrusted(const QString& repo) const {
    return readObject(m_paths.stateFile())["trustedRepos"].toArray().contains(repo.toLower());
}

bool Store::setTrusted(const QString& repo, bool trusted) {
    return changeState([&](QJsonObject& root) {
        QJsonArray list = root["trustedRepos"].toArray(), out;
        for (const auto& v : list) if (v.toString() != repo.toLower()) out.append(v);
        if (trusted) out.append(repo.toLower());
        root["trustedRepos"] = out;
    });
}

} // namespace ftp
