#include "cefsteam.h"
#include "cef.h"
#include "../version.h"
#include <QJsonArray>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QThread>

namespace ftp {

namespace {
// The scripts. `a` is the JSON object of arguments.
const char* body(const QByteArray& op) {
    if (op == "find")
        return "(async()=>{"
               "const s=[...appStore.allApps].filter(x=>x.app_type===1073741824);"
               "if(a.known){const k=s.find(x=>(x.appid>>>0)===a.known);if(k)return a.known;}"
               // Match by the entry's real exe (RegisterForAppDetails gives it, quoted). An exe ending in '/'
               // matches any entry whose exe is inside that folder (entries made by an app's own installer).
               "if(a.exe){const un=v=>(v||'').replace(/^\"|\"$/g,'');"
               "const det=x=>new Promise(r=>{let u;const t=setTimeout(()=>{try{u.unregister()}catch(e){}r(null)},2000);"
               "u=SteamClient.Apps.RegisterForAppDetails(x.appid,d=>{clearTimeout(t);setTimeout(()=>{try{u.unregister()}catch(e){}},0);r(d)})});"
               "const ds=await Promise.all(s.map(det));"
               "for(let i=0;i<s.length;i++){const e=un(ds[i]&&ds[i].strShortcutExe);"
               "if(e&&(a.exe.endsWith('/')?e.startsWith(a.exe):e===a.exe))return s[i].appid>>>0;}}"
               "const h=a.name&&s.find(x=>x.display_name===a.name);"
               "return h?(h.appid>>>0):0;})()";
    if (op == "add") return "(async()=>{const id=await SteamClient.Apps.AddShortcut(a.name,a.exe,a.dir,'');return id>>>0;})()";
    if (op == "set")
        return "(()=>{const A=SteamClient.Apps;A.SetShortcutName(a.id,a.name);A.SetShortcutExe(a.id,a.exe);"
               "A.SetShortcutStartDir(a.id,a.dir);if(A.SetShortcutIsVR)A.SetShortcutIsVR(a.id,a.vr);return 1;})()";
    if (op == "read")
        return "(()=>{const o=appStore.GetAppOverviewByAppID(a.id);return o?{name:o.display_name}:null;})()";
    if (op == "remove") return "(()=>{SteamClient.Apps.RemoveShortcut(a.id);return 1;})()";
    if (op == "art") return "(async()=>{await SteamClient.Apps.SetCustomArtworkForApp(a.id,a.data,a.mime,a.kind);return 1;})()";
    if (op == "icon") return "(()=>{SteamClient.Apps.SetShortcutIcon(a.id,a.path);return 1;})()";
    // The tools Steam offers this entry; Steam's global list when it offers none.
    if (op == "tools")
        return "(async()=>{let t=await SteamClient.Apps.GetAvailableCompatTools(a.id);const S=SteamClient.Settings;"
               "if((!t||!t.length)&&S&&S.GetGlobalCompatTools)t=await S.GetGlobalCompatTools();"
               "return (t||[]).map(x=>({name:x.strToolName,display:x.strDisplayName}));})()";
    if (op == "compat")
        return "(()=>{const A=SteamClient.Apps;A.SpecifyCompatTool(a.id,a.tool);A.SetShortcutLaunchOptions(a.id,a.opts);return 1;})()";
    return nullptr;
}
} // namespace

QString pickProton(const QList<CompatTool>& tools) {
    // By the display name ("Proton 9.0-4"): tool names like proton_513 and proton_9 don't sort.
    static const QRegularExpression numbered("^proton\\s+(\\d+(\\.\\d+)*)", QRegularExpression::CaseInsensitiveOption);
    QString best, bestVersion, experimental, other;
    for (const auto& t : tools) {
        if (t.name.isEmpty()) continue;
        const auto m = numbered.match(t.display.trimmed());
        if (m.hasMatch()) {
            if (best.isEmpty() || version::newer(m.captured(1), bestVersion)) { best = t.name; bestVersion = m.captured(1); }
            continue;
        }
        const QString both = (t.name + " " + t.display).toLower();
        if (!both.contains("proton")) continue;
        if (both.contains("experimental")) { if (experimental.isEmpty()) experimental = t.name; }
        else if (other.isEmpty()) other = t.name;
    }
    return !best.isEmpty() ? best : !experimental.isEmpty() ? experimental : other;
}

CefSteam::CefSteam(int port, int settleMs) : m_port(port < 0 ? cef::port() : port), m_settleMs(settleMs) {}

QString CefSteam::script(const char* op, const QJsonObject& args) {
    const char* b = body(op);
    if (!b) return {};
    return QStringLiteral("/*%1*/(()=>{const a=%2;return %3;})()")
        .arg(QString::fromLatin1(op), QString::fromUtf8(QJsonDocument(args).toJson(QJsonDocument::Compact)), QString::fromLatin1(b));
}

int CefSteam::artKindNumber(ArtKind k) {
    switch (k) {
    case ArtKind::Portrait: return 0;
    case ArtKind::Hero: return 1;
    case ArtKind::Logo: return 2;
    case ArtKind::Wide: return 3;
    case ArtKind::Icon: break;
    }
    return -1;
}

QJsonValue CefSteam::run(const char* op, const QJsonObject& args, QString* error, bool* ok) {
    *ok = false;
    try {
        const QJsonValue v = cef::evaluate(script(op, args), m_port);
        *ok = true;
        return v;
    } catch (const cef::CefUnreachable&) {
        if (error) *error = QStringLiteral("Steam is not reachable (is it running?)");
    } catch (const cef::CefError& e) {
        if (error) *error = QStringLiteral("Steam: %1").arg(QString::fromStdString(e.what()));
    }
    return {};
}

static double idArg(SteamAppId id) { return double(id); }

std::optional<SteamAppId> CefSteam::findShortcut(const QString& exe, const QString& name, QString* error,
                                                 std::optional<SteamAppId> known) {
    bool ok;
    const QJsonValue v = run("find", {{"exe", exe}, {"name", name}, {"known", known ? double(*known) : 0.0}}, error, &ok);
    if (!ok) return std::nullopt;
    const double d = v.toDouble(0);
    if (d <= 0 || d > 4294967295.0) return std::nullopt;
    return SteamAppId(quint64(d));
}

bool CefSteam::ensureShortcut(const QString& name, const QString& exe, const QString& startDir, bool vr, SteamAppId& appid,
                              QString* error, std::optional<SteamAppId> known) {
    QString e;
    std::optional<SteamAppId> id = findShortcut(exe, name, &e, known);
    if (!id && !e.isEmpty()) { if (error) *error = e; return false; }
    bool ok;
    if (!id) {
        const double d = run("add", {{"name", name}, {"exe", exe}, {"dir", startDir}}, error, &ok).toDouble(0);
        if (!ok) return false;
        if (d <= 0 || d > 4294967295.0) { if (error) *error = QStringLiteral("Steam did not add the entry"); return false; }
        id = SteamAppId(quint64(d));
    }
    // Steam needs a moment after AddShortcut before the fields stick; set, then read back (twice at most).
    for (int attempt = 0; attempt < 2; ++attempt) {
        if (m_settleMs > 0) QThread::msleep(ulong(m_settleMs * (attempt + 1)));
        run("set", {{"id", idArg(*id)}, {"name", name}, {"exe", exe}, {"dir", startDir}, {"vr", vr}}, error, &ok);
        if (!ok) return false;
        if (m_settleMs > 0) QThread::msleep(ulong(m_settleMs));
        const QJsonValue r = run("read", {{"id", idArg(*id)}}, error, &ok);
        if (!ok) return false;
        if (r.toObject()["name"].toString() == name) { appid = *id; return true; }
    }
    if (error) *error = QStringLiteral("Steam did not keep the entry's name");
    return false;
}

bool CefSteam::removeShortcut(SteamAppId appid, QString* error) {
    bool ok;
    run("remove", {{"id", idArg(appid)}}, error, &ok);
    return ok;
}

bool CefSteam::setArtwork(SteamAppId appid, ArtKind kind, const QByteArray& data, const QString& mime, QString* error) {
    const int k = artKindNumber(kind);
    if (k < 0) { if (error) *error = QStringLiteral("icons go through setIcon"); return false; }
    if (mime != "png" && mime != "jpeg") { if (error) *error = QStringLiteral("only PNG and JPEG art"); return false; }
    bool ok;
    run("art", {{"id", idArg(appid)}, {"data", QString::fromLatin1(data.toBase64())}, {"mime", mime}, {"kind", k}}, error, &ok);
    return ok;
}

bool CefSteam::setIcon(SteamAppId appid, const QString& iconPath, QString* error) {
    bool ok;
    run("icon", {{"id", idArg(appid)}, {"path", iconPath}}, error, &ok);
    return ok;
}

std::optional<QList<CompatTool>> CefSteam::compatTools(SteamAppId appid, QString* error) {
    bool ok;
    const QJsonValue v = run("tools", {{"id", idArg(appid)}}, error, &ok);
    if (!ok) return std::nullopt;
    QList<CompatTool> out;
    for (const QJsonValue& t : v.toArray()) out << CompatTool{t["name"].toString(), t["display"].toString()};
    return out;
}

bool CefSteam::setCompatTool(SteamAppId appid, const QString& tool, const QString& launchOptions, QString* error) {
    bool ok;
    run("compat", {{"id", idArg(appid)}, {"tool", tool}, {"opts", launchOptions}}, error, &ok);
    return ok;
}

} // namespace ftp
