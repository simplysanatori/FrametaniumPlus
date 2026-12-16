#include "version.h"
#include <QList>
#include <QRegularExpression>
#include <QStringList>

namespace ftp::version {

namespace {
const QRegularExpression& devRe() {
    static const QRegularExpression re(QStringLiteral("-\\d+-g[0-9a-f]{7,}$"));
    return re;
}

// Digits compare by value without overflow: strip leading zeros, then length, then text.
int cmpDigits(QString a, QString b) {
    while (a.size() > 1 && a.startsWith('0')) a.remove(0, 1);
    while (b.size() > 1 && b.startsWith('0')) b.remove(0, 1);
    if (a.size() != b.size()) return a.size() < b.size() ? -1 : 1;
    return a.compare(b);
}
bool allDigits(const QString& s) {
    if (s.isEmpty()) return false;
    for (QChar c : s) if (!c.isDigit()) return false;
    return true;
}

struct Key {
    QStringList nums;   // digit strings, padded to 4
    bool release = true;
    QStringList pre;
};

Key keyOf(const QString& raw) {
    QString v = devBase(raw);
    v = v.section('+', 0, 0);
    Key k;
    const int dash = v.indexOf('-');
    const QString main = dash < 0 ? v : v.left(dash);
    const QString pre = dash < 0 ? QString() : v.mid(dash + 1);
    for (const QString& n : main.split('.')) k.nums << (allDigits(n) ? n : QStringLiteral("0"));
    while (k.nums.size() < 4) k.nums << QStringLiteral("0");
    if (!pre.isEmpty()) {
        k.release = false;
        static const QRegularExpression sep(QStringLiteral("[.-]"));
        k.pre = pre.split(sep);
    }
    return k;
}

int cmpPrePart(const QString& a, const QString& b) {
    const bool da = allDigits(a), db = allDigits(b);
    if (da && db) return cmpDigits(a, b);
    if (da != db) return da ? -1 : 1;   // numbers sort before words
    return a.compare(b);
}
} // namespace

QString normalize(const QString& v) {
    QString s = v.trimmed();
    while (s.startsWith('v') || s.startsWith('V')) s.remove(0, 1);
    return s;
}

bool isDevBuild(const QString& v) { return devRe().match(normalize(v)).hasMatch(); }

QString devBase(const QString& v) {
    QString s = normalize(v);
    s.remove(devRe());
    return s;
}

// "frame-3d-v0.1.1" -> {"frame-3d-v", "0.1.1"}, "build-325" -> {"build-", "325"}; an empty prefix when there is none.
static QPair<QString, QString> splitPrefix(const QString& raw) {
    static const QRegularExpression dotted(QStringLiteral("^([A-Za-z].*?)(\\d+(?:\\.\\d+)+.*)$"));
    static const QRegularExpression plain(QStringLiteral("^([A-Za-z][A-Za-z_ -]*)(\\d+)$"));
    const QString v = normalize(raw);
    for (const auto* re : {&dotted, &plain})
        if (const auto m = re->match(v); m.hasMatch()) return {m.captured(1).toLower(), m.captured(2)};
    return {{}, v};
}

int compare(const QString& rawA, const QString& rawB) {
    const auto pa = splitPrefix(rawA), pb = splitPrefix(rawB);
    const bool same = !pa.first.isEmpty() && pa.first == pb.first;   // the same kind of tag: only the numbers differ
    const QString a = same ? pa.second : rawA, b = same ? pb.second : rawB;
    const Key ka = keyOf(a), kb = keyOf(b);
    const int n = qMax(ka.nums.size(), kb.nums.size());
    for (int i = 0; i < n; ++i) {
        if (i >= ka.nums.size()) return -1;
        if (i >= kb.nums.size()) return 1;
        if (int c = cmpDigits(ka.nums[i], kb.nums[i])) return c < 0 ? -1 : 1;
    }
    if (ka.release != kb.release) return ka.release ? 1 : -1;
    const int m = qMin(ka.pre.size(), kb.pre.size());
    for (int i = 0; i < m; ++i)
        if (int c = cmpPrePart(ka.pre[i], kb.pre[i])) return c < 0 ? -1 : 1;
    if (ka.pre.size() != kb.pre.size()) return ka.pre.size() < kb.pre.size() ? -1 : 1;
    return 0;
}

} // namespace ftp::version
