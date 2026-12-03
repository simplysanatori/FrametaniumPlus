#include "QrCode.h"
#include <QPainter>
#include <algorithm>
#include <cstdint>

namespace ftp {

namespace {
// Level M, index = version.
constexpr int kEccPerBlock[16] = {-1, 10, 16, 26, 18, 24, 16, 18, 22, 22, 26, 30, 22, 22, 24, 24};
constexpr int kBlocks[16] = {-1, 1, 1, 1, 2, 2, 4, 4, 4, 5, 5, 5, 8, 9, 9, 10};
constexpr int kMaxVersion = 15;
constexpr int kFormatBitsM = 0;

int rawDataModules(int ver) {
    int r = (16 * ver + 128) * ver + 64;
    if (ver >= 2) {
        const int n = ver / 7 + 2;
        r -= (25 * n - 10) * n - 55;
        if (ver >= 7) r -= 36;
    }
    return r;
}
int dataCodewords(int ver) { return rawDataModules(ver) / 8 - kEccPerBlock[ver] * kBlocks[ver]; }

uint8_t gfMul(uint8_t x, uint8_t y) {
    int z = 0;
    for (int i = 7; i >= 0; --i) {
        z = (z << 1) ^ ((z >> 7) * 0x11D);
        z ^= ((y >> i) & 1) * x;
    }
    return uint8_t(z);
}

std::vector<uint8_t> rsDivisor(int degree) {
    std::vector<uint8_t> r(degree, 0);
    r[degree - 1] = 1;
    uint8_t root = 1;
    for (int i = 0; i < degree; ++i) {
        for (int j = 0; j < degree; ++j) {
            r[j] = gfMul(r[j], root);
            if (j + 1 < degree) r[j] ^= r[j + 1];
        }
        root = gfMul(root, 0x02);
    }
    return r;
}

std::vector<uint8_t> rsRemainder(const std::vector<uint8_t>& data, const std::vector<uint8_t>& div) {
    std::vector<uint8_t> r(div.size(), 0);
    for (uint8_t b : data) {
        const uint8_t f = b ^ r[0];
        r.erase(r.begin());
        r.push_back(0);
        for (size_t i = 0; i < r.size(); ++i) r[i] ^= gfMul(div[i], f);
    }
    return r;
}

struct Grid {
    int size;
    std::vector<bool> mod, fn;
    explicit Grid(int s) : size(s), mod(s * s, false), fn(s * s, false) {}
    bool get(int x, int y) const { return mod[y * size + x]; }
    void setFn(int x, int y, bool dark) { mod[y * size + x] = dark; fn[y * size + x] = true; }
};

std::vector<int> alignmentPositions(int ver) {
    if (ver == 1) return {};
    const int n = ver / 7 + 2;
    const int size = ver * 4 + 17;
    const int step = (ver * 4 + n * 2 + 1) / (n * 2 - 2) * 2;
    std::vector<int> r{6};
    std::vector<int> rest;
    for (int pos = size - 7; int(rest.size()) < n - 1; pos -= step) rest.insert(rest.begin(), pos);
    r.insert(r.end(), rest.begin(), rest.end());
    return r;
}

void drawFormat(Grid& g, int mask) {
    const int data = kFormatBitsM << 3 | mask;
    int rem = data;
    for (int i = 0; i < 10; ++i) rem = (rem << 1) ^ ((rem >> 9) * 0x537);
    const int bits = (data << 10 | rem) ^ 0x5412;
    auto bit = [&](int i) { return ((bits >> i) & 1) != 0; };
    for (int i = 0; i <= 5; ++i) g.setFn(8, i, bit(i));
    g.setFn(8, 7, bit(6));
    g.setFn(8, 8, bit(7));
    g.setFn(7, 8, bit(8));
    for (int i = 9; i < 15; ++i) g.setFn(14 - i, 8, bit(i));
    for (int i = 0; i < 8; ++i) g.setFn(g.size - 1 - i, 8, bit(i));
    for (int i = 8; i < 15; ++i) g.setFn(8, g.size - 15 + i, bit(i));
    g.setFn(8, g.size - 8, true);
}

void drawFunctionPatterns(Grid& g, int ver) {
    const int s = g.size;
    for (int i = 0; i < s; ++i) { g.setFn(6, i, i % 2 == 0); g.setFn(i, 6, i % 2 == 0); }
    auto finder = [&](int x, int y) {
        for (int dy = -4; dy <= 4; ++dy)
            for (int dx = -4; dx <= 4; ++dx) {
                const int d = std::max(std::abs(dx), std::abs(dy));
                const int xx = x + dx, yy = y + dy;
                if (xx >= 0 && xx < s && yy >= 0 && yy < s) g.setFn(xx, yy, d != 2 && d != 4);
            }
    };
    finder(3, 3); finder(s - 4, 3); finder(3, s - 4);
    const auto pos = alignmentPositions(ver);
    const int n = int(pos.size());
    for (int i = 0; i < n; ++i)
        for (int j = 0; j < n; ++j) {
            if ((i == 0 && j == 0) || (i == 0 && j == n - 1) || (i == n - 1 && j == 0)) continue;
            for (int dy = -2; dy <= 2; ++dy)
                for (int dx = -2; dx <= 2; ++dx) g.setFn(pos[i] + dx, pos[j] + dy, std::max(std::abs(dx), std::abs(dy)) != 1);
        }
    drawFormat(g, 0);
    if (ver >= 7) {
        int rem = ver;
        for (int i = 0; i < 12; ++i) rem = (rem << 1) ^ ((rem >> 11) * 0x1F25);
        const long bits = long(ver) << 12 | rem;
        for (int i = 0; i < 18; ++i) {
            const bool b = ((bits >> i) & 1) != 0;
            const int a = s - 11 + i % 3, c = i / 3;
            g.setFn(a, c, b);
            g.setFn(c, a, b);
        }
    }
}

bool maskBit(int mask, int x, int y) {
    switch (mask) {
    case 0: return (x + y) % 2 == 0;
    case 1: return y % 2 == 0;
    case 2: return x % 3 == 0;
    case 3: return (x + y) % 3 == 0;
    case 4: return (x / 3 + y / 2) % 2 == 0;
    case 5: return x * y % 2 + x * y % 3 == 0;
    case 6: return (x * y % 2 + x * y % 3) % 2 == 0;
    default: return ((x + y) % 2 + x * y % 3) % 2 == 0;
    }
}

void applyMask(Grid& g, int mask) {
    for (int y = 0; y < g.size; ++y)
        for (int x = 0; x < g.size; ++x)
            if (!g.fn[y * g.size + x] && maskBit(mask, x, y)) g.mod[y * g.size + x] = !g.mod[y * g.size + x];
}

// Simplified penalty (runs, 2x2 boxes, balance). Any mask decodes; this just avoids the worst ones.
long penalty(const Grid& g) {
    long p = 0;
    const int s = g.size;
    for (int pass = 0; pass < 2; ++pass)
        for (int a = 0; a < s; ++a) {
            int run = 1;
            for (int b = 1; b < s; ++b) {
                const bool cur = pass ? g.get(a, b) : g.get(b, a);
                const bool prev = pass ? g.get(a, b - 1) : g.get(b - 1, a);
                if (cur == prev) { if (++run == 5) p += 3; else if (run > 5) p += 1; }
                else run = 1;
            }
        }
    int dark = 0;
    for (int y = 0; y < s; ++y)
        for (int x = 0; x < s; ++x) {
            dark += g.get(x, y);
            if (x + 1 < s && y + 1 < s) {
                const bool c = g.get(x, y);
                if (c == g.get(x + 1, y) && c == g.get(x, y + 1) && c == g.get(x + 1, y + 1)) p += 3;
            }
        }
    const int total = s * s;
    p += long((std::abs(dark * 20 - total * 10) + total - 1) / total - 1) * 10;
    return p;
}
} // namespace

std::vector<bool> encodeQr(const QByteArray& data, int* outSize) {
    *outSize = 0;
    int ver = 1;
    for (; ver <= kMaxVersion; ++ver) {
        const int countBits = ver <= 9 ? 8 : 16;
        if (4 + countBits + data.size() * 8 <= dataCodewords(ver) * 8) break;
    }
    if (ver > kMaxVersion) return {};
    const int capacityBits = dataCodewords(ver) * 8;

    // Bit stream: mode 0100 (byte), length, data, terminator, pad.
    std::vector<bool> bits;
    auto put = [&](uint32_t v, int n) { for (int i = n - 1; i >= 0; --i) bits.push_back(((v >> i) & 1) != 0); };
    put(0x4, 4);
    put(uint32_t(data.size()), ver <= 9 ? 8 : 16);
    for (char c : data) put(uint8_t(c), 8);
    put(0, std::min(4, capacityBits - int(bits.size())));
    put(0, (8 - int(bits.size()) % 8) % 8);
    for (uint8_t pad = 0xEC; int(bits.size()) < capacityBits; pad ^= 0xEC ^ 0x11) put(pad, 8);
    std::vector<uint8_t> codewords(bits.size() / 8, 0);
    for (size_t i = 0; i < bits.size(); ++i) codewords[i >> 3] |= uint8_t(bits[i]) << (7 - (i & 7));

    // Split into blocks, add ECC, interleave.
    const int numBlocks = kBlocks[ver], eccLen = kEccPerBlock[ver];
    const int raw = rawDataModules(ver) / 8;
    const int numShort = numBlocks - raw % numBlocks;
    const int shortLen = raw / numBlocks;
    const auto div = rsDivisor(eccLen);
    std::vector<std::vector<uint8_t>> blocks;
    for (int i = 0, k = 0; i < numBlocks; ++i) {
        const int datLen = shortLen - eccLen + (i < numShort ? 0 : 1);
        std::vector<uint8_t> dat(codewords.begin() + k, codewords.begin() + k + datLen);
        k += datLen;
        const auto ecc = rsRemainder(dat, div);
        if (i < numShort) dat.push_back(0);
        dat.insert(dat.end(), ecc.begin(), ecc.end());
        blocks.push_back(dat);
    }
    std::vector<uint8_t> all;
    for (size_t i = 0; i < blocks[0].size(); ++i)
        for (int j = 0; j < numBlocks; ++j)
            if (int(i) != shortLen - eccLen || j >= numShort) all.push_back(blocks[j][i]);

    Grid g(ver * 4 + 17);
    drawFunctionPatterns(g, ver);
    // Zigzag placement.
    size_t i = 0;
    for (int right = g.size - 1; right >= 1; right -= 2) {
        if (right == 6) right = 5;
        for (int vert = 0; vert < g.size; ++vert)
            for (int j = 0; j < 2; ++j) {
                const int x = right - j;
                const bool upward = ((right + 1) & 2) == 0;
                const int y = upward ? g.size - 1 - vert : vert;
                if (!g.fn[y * g.size + x] && i < all.size() * 8) {
                    g.mod[y * g.size + x] = ((all[i >> 3] >> (7 - (i & 7))) & 1) != 0;
                    ++i;
                }
            }
    }
    int best = 0;
    long bestPenalty = -1;
    for (int m = 0; m < 8; ++m) {
        applyMask(g, m);
        drawFormat(g, m);
        const long p = penalty(g);
        if (bestPenalty < 0 || p < bestPenalty) { bestPenalty = p; best = m; }
        applyMask(g, m);
    }
    applyMask(g, best);
    drawFormat(g, best);
    *outSize = g.size;
    return g.mod;
}

QrItem::QrItem(QQuickItem* parent) : QQuickPaintedItem(parent) { setAntialiasing(false); }

void QrItem::setText(const QString& t) {
    if (t == m_text) return;
    m_text = t;
    m_modules = encodeQr(t.toUtf8(), &m_size);
    emit textChanged();
    update();
}

void QrItem::paint(QPainter* p) {
    // Dark on white with a 4-module quiet zone, in both themes (phones scan this).
    p->fillRect(boundingRect(), Qt::white);
    if (!m_size) return;
    const int total = m_size + 8;
    const qreal side = std::min(width(), height());
    const qreal unit = std::floor(side / total);
    if (unit < 1) return;
    const qreal off = std::floor((side - unit * total) / 2) + 4 * unit;
    for (int y = 0; y < m_size; ++y)
        for (int x = 0; x < m_size; ++x)
            if (m_modules[y * m_size + x]) p->fillRect(QRectF(off + x * unit, off + y * unit, unit, unit), Qt::black);
}

} // namespace ftp
