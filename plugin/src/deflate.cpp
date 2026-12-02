// zlib compression (RFC 1950/1951) for writing compressed SWF (CFX/CWS). Inflating is in bundle.cpp.
//
// LZ77 with hash chains over a 32 KB window, coded with the fixed Huffman codes (block type 1). Simpler and a
// little larger than zlib's dynamic codes; the game reads any valid stream (and uncompressed GFX, plan S10).
#include "uixl.hpp"

#include <cstring>

namespace uixl {

namespace {

struct BitWriter {
    Bytes& out;
    uint32_t bits = 0;
    int count = 0;
    explicit BitWriter(Bytes& o) : out(o) {}
    void put(uint32_t value, int n) {   // LSB first
        bits |= value << count;
        count += n;
        while (count >= 8) { out.push_back((uint8_t)bits); bits >>= 8; count -= 8; }
    }
    void put_rev(uint32_t code, int n) {   // Huffman codes go MSB first
        uint32_t r = 0;
        for (int i = 0; i < n; i++) r |= ((code >> i) & 1) << (n - 1 - i);
        put(r, n);
    }
    void flush() { if (count) { out.push_back((uint8_t)bits); bits = 0; count = 0; } }
};

void literal(BitWriter& w, int sym) {   // fixed code for literal/length symbol 0..287
    if (sym < 144) w.put_rev(0x30 + sym, 8);
    else if (sym < 256) w.put_rev(0x190 + sym - 144, 9);
    else if (sym < 280) w.put_rev(sym - 256, 7);
    else w.put_rev(0xC0 + sym - 280, 8);
}

const int LEN_BASE[29] = {3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31, 35, 43, 51, 59, 67, 83, 99, 115,
                          131, 163, 195, 227, 258};
const int LEN_EXTRA[29] = {0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0};
const int DIST_BASE[30] = {1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193, 257, 385, 513, 769, 1025, 1537,
                           2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577};
const int DIST_EXTRA[30] = {0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12,
                            13, 13};

void match(BitWriter& w, int len, int dist) {
    int i = 28;
    while (LEN_BASE[i] > len) i--;
    literal(w, 257 + i);
    if (LEN_EXTRA[i]) w.put(len - LEN_BASE[i], LEN_EXTRA[i]);
    int d = 29;
    while (DIST_BASE[d] > dist) d--;
    w.put_rev(d, 5);
    if (DIST_EXTRA[d]) w.put(dist - DIST_BASE[d], DIST_EXTRA[d]);
}

uint32_t adler32(const uint8_t* p, size_t n) {
    uint32_t a = 1, b = 0;
    while (n) {
        size_t k = n < 5552 ? n : 5552;
        n -= k;
        while (k--) { a += *p++; b += a; }
        a %= 65521; b %= 65521;
    }
    return (b << 16) | a;
}

}  // namespace

Bytes zlib_deflate(const uint8_t* src, size_t n) {
    const int WINDOW = 32768, HASH_BITS = 15, MAX_CHAIN = 48, MIN_MATCH = 3, MAX_MATCH = 258;
    Bytes out;
    out.reserve(n / 2 + 64);
    out.push_back(0x78);
    out.push_back(0x9C);
    BitWriter w(out);
    w.put(1, 1);   // one final block
    w.put(1, 2);   // fixed Huffman
    std::vector<int32_t> head(1 << HASH_BITS, -1), prev(WINDOW, -1);
    auto hash = [&](size_t i) {
        return (uint32_t)((src[i] << 10) ^ (src[i + 1] << 5) ^ src[i + 2]) & ((1u << HASH_BITS) - 1);
    };
    auto insert = [&](size_t i) {
        if (i + MIN_MATCH > n) return;
        uint32_t h = hash(i);
        prev[i % WINDOW] = head[h];
        head[h] = (int32_t)i;
    };
    size_t i = 0;
    while (i < n) {
        int best = 0, best_dist = 0;
        if (i + MIN_MATCH <= n) {
            int32_t cand = head[hash(i)];
            int chain = MAX_CHAIN;
            size_t limit = std::min<size_t>(MAX_MATCH, n - i);
            while (cand >= 0 && (int64_t)i - cand <= WINDOW && chain--) {
                const uint8_t* a = src + cand;
                const uint8_t* b = src + i;
                if (a[best] == b[best]) {
                    size_t l = 0;
                    while (l < limit && a[l] == b[l]) l++;
                    if ((int)l > best) { best = (int)l; best_dist = (int)(i - cand); if (l == limit) break; }
                }
                int32_t next = prev[cand % WINDOW];
                if (next >= cand) break;
                cand = next;
            }
        }
        if (best >= MIN_MATCH) {
            match(w, best, best_dist);
            for (int k = 0; k < best; k++) insert(i + k);
            i += best;
        } else {
            literal(w, src[i]);
            insert(i);
            i++;
        }
    }
    literal(w, 256);
    w.flush();
    uint32_t ad = adler32(src, n);
    for (int k = 3; k >= 0; k--) out.push_back((uint8_t)(ad >> (8 * k)));
    return out;
}

}  // namespace uixl
