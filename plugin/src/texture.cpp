// Textures of a UI file: the CSwfTexture chunks of a .redswf, and the images a mod brings to replace
// them (DDS or PNG), encoded as the game's texture is (DXT1 or DXT5, one mip, as every UI texture of the game).
//
// CSwfTexture, as the game's files have it: properties width, height (Uint32), compression
// (ETextureCompression: TCM_DXTAlpha, TCM_DXTNoAlpha), textureGroup (CName), linkageName (String: the .dds name the
// SWF refers to), then the body: u32 0, u32 1, u32 width, u32 height, u32 pitch, u32 data size, the DXT data, and
// a 4-byte tail. The DXT data is not in DDS order: in each 8-byte half of a block (the alpha half of DXT5, the
// color half) the two 32-bit words are swapped (indices first, then the end points).
// The SWF refers to it with DefineExternalImage2 (1009): u16 image id, u16 character id, u16 format (14),
// u16 width, u16 height, u8-length export name, u8-length file name (= the chunk's linkageName). An atlas has
// DefineSubImage tags (1008: u16 character, u16 image id, u16 x1, y1, x2, y2) that cut pieces out of it.
//
// PNG reading and DXT encoding are written here (no outside code): PNG 8-bit gray, gray+alpha, RGB, RGBA and
// palette, not interlaced; DXT by the bounding box of each 4x4 block's colors.
#include <algorithm>
#include <cstring>

#include "uixl.hpp"

namespace uixl {

namespace {

uint32_t be32(const uint8_t* p) { return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3]; }
uint32_t le32(const uint8_t* p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }

int paeth(int a, int b, int c) {
    int p = a + b - c, pa = std::abs(p - a), pb = std::abs(p - b), pc = std::abs(p - c);
    return pa <= pb && pa <= pc ? a : pb <= pc ? b : c;
}

uint16_t rgb565(int r, int g, int b) { return (uint16_t)((r * 31 + 127) / 255 << 11 | (g * 63 + 127) / 255 << 5 | (b * 31 + 127) / 255); }
void unpack565(uint16_t c, int out[3]) {
    out[0] = (c >> 11 & 31) * 255 / 31;
    out[1] = (c >> 5 & 63) * 255 / 63;
    out[2] = (c & 31) * 255 / 31;
}

// the color part of a block (8 bytes); four_colors: no 1-bit alpha mode (DXT5, or DXT1 without transparency)
void color_block(const uint8_t px[16][4], Bytes& out, bool dxt1) {
    int lo[3] = {255, 255, 255}, hi[3] = {0, 0, 0};
    bool transparent = false;
    for (int i = 0; i < 16; i++) {
        if (dxt1 && px[i][3] < 128) { transparent = true; continue; }
        for (int k = 0; k < 3; k++) { lo[k] = std::min(lo[k], (int)px[i][k]); hi[k] = std::max(hi[k], (int)px[i][k]); }
    }
    if (lo[0] > hi[0]) { lo[0] = lo[1] = lo[2] = hi[0] = hi[1] = hi[2] = 0; }
    for (int k = 0; k < 3; k++) {   // inset the box a little: less error at the ends
        int inset = (hi[k] - lo[k]) / 16;
        lo[k] += inset;
        hi[k] -= inset;
    }
    uint16_t c0 = rgb565(hi[0], hi[1], hi[2]), c1 = rgb565(lo[0], lo[1], lo[2]);
    bool three = dxt1 && transparent;   // c0 <= c1: three colors and transparent black
    if (three ? c0 > c1 : c0 < c1) std::swap(c0, c1);
    if (!three && c0 == c1) { if (c1 > 0) c1--; else c0++; }
    int e0[3], e1[3], pal[4][3];
    unpack565(c0, e0);
    unpack565(c1, e1);
    for (int k = 0; k < 3; k++) {
        pal[0][k] = e0[k];
        pal[1][k] = e1[k];
        pal[2][k] = three ? (e0[k] + e1[k]) / 2 : (2 * e0[k] + e1[k]) / 3;
        pal[3][k] = three ? 0 : (e0[k] + 2 * e1[k]) / 3;
    }
    uint32_t idx = 0;
    for (int i = 0; i < 16; i++) {
        int best = 0, dist = 1 << 30;
        if (three && px[i][3] < 128) {
            best = 3;
        } else {
            for (int c = 0; c < (three ? 3 : 4); c++) {
                int d = 0;
                for (int k = 0; k < 3; k++) d += (px[i][k] - pal[c][k]) * (px[i][k] - pal[c][k]);
                if (d < dist) { dist = d; best = c; }
            }
        }
        idx |= (uint32_t)best << (2 * i);
    }
    out.push_back(c0 & 0xFF); out.push_back(c0 >> 8);
    out.push_back(c1 & 0xFF); out.push_back(c1 >> 8);
    for (int k = 0; k < 4; k++) out.push_back((uint8_t)(idx >> (8 * k)));
}

void alpha_block(const uint8_t px[16][4], Bytes& out) {
    int lo = 255, hi = 0;
    for (int i = 0; i < 16; i++) { lo = std::min(lo, (int)px[i][3]); hi = std::max(hi, (int)px[i][3]); }
    if (lo == hi) { if (hi < 255) hi++; else lo--; }
    int pal[8] = {hi, lo};
    for (int k = 1; k < 7; k++) pal[k + 1] = ((7 - k) * hi + k * lo) / 7;
    uint64_t bits = 0;
    for (int i = 0; i < 16; i++) {
        int best = 0, dist = 1 << 30;
        for (int c = 0; c < 8; c++) {
            int d = std::abs(px[i][3] - pal[c]);
            if (d < dist) { dist = d; best = c; }
        }
        bits |= (uint64_t)best << (3 * i);
    }
    out.push_back((uint8_t)hi);
    out.push_back((uint8_t)lo);
    for (int k = 0; k < 6; k++) out.push_back((uint8_t)(bits >> (8 * k)));
}

}  // namespace

std::string texture_key(const std::string& s) {
    std::string o;
    int depth = 0;
    for (char c : s) {
        if (c == '{') depth++;
        else if (c == '}' && depth) depth--;
        else if (!depth) o += (char)std::tolower((unsigned char)c);
    }
    return o;
}

bool read_png(const Bytes& d, uint32_t& w, uint32_t& h, Bytes& rgba, std::string& error) {
    static const uint8_t sig[8] = {0x89, 'P', 'N', 'G', 13, 10, 26, 10};
    if (d.size() < 33 || std::memcmp(d.data(), sig, 8) != 0) { error = "not a PNG file"; return false; }
    Bytes idat, palette, trns;
    int depth = 0, type = -1, interlace = 0;
    for (size_t p = 8; p + 12 <= d.size();) {
        uint32_t len = be32(&d[p]);
        if (p + 12 + (size_t)len > d.size()) { error = "PNG chunk past the end"; return false; }
        std::string kind((const char*)&d[p + 4], 4);
        const uint8_t* c = &d[p + 8];
        if (kind == "IHDR" && len >= 13) {
            w = be32(c);
            h = be32(c + 4);
            depth = c[8];
            type = c[9];
            interlace = c[12];
        } else if (kind == "PLTE") {
            palette.assign(c, c + len);
        } else if (kind == "tRNS") {
            trns.assign(c, c + len);
        } else if (kind == "IDAT") {
            idat.insert(idat.end(), c, c + len);
        } else if (kind == "IEND") {
            break;
        }
        p += 12 + len;
    }
    int channels = type == 0 ? 1 : type == 2 ? 3 : type == 3 ? 1 : type == 4 ? 2 : type == 6 ? 4 : 0;
    if (!channels || depth != 8) { error = "PNG: only 8-bit gray, RGB, palette, gray+alpha or RGBA images"; return false; }
    if (interlace) { error = "PNG: interlaced images are not read; save it without interlacing"; return false; }
    if (!w || !h || w > 8192 || h > 8192) { error = "PNG: size " + std::to_string(w) + " x " + std::to_string(h); return false; }
    size_t stride = (size_t)w * channels;
    Bytes raw;
    if (!zlib_inflate(idat.data(), idat.size(), raw, (stride + 1) * h) || raw.size() < (stride + 1) * h) {
        error = "PNG: the image data is corrupt";
        return false;
    }
    Bytes img(stride * h);
    for (uint32_t y = 0; y < h; y++) {
        uint8_t f = raw[y * (stride + 1)];
        const uint8_t* src = &raw[y * (stride + 1) + 1];
        uint8_t* row = &img[y * stride];
        const uint8_t* up = y ? &img[(y - 1) * stride] : nullptr;
        for (size_t x = 0; x < stride; x++) {
            int a = x >= (size_t)channels ? row[x - channels] : 0, b = up ? up[x] : 0;
            int c = up && x >= (size_t)channels ? up[x - channels] : 0;
            int v = src[x];
            switch (f) {
                case 0: break;
                case 1: v += a; break;
                case 2: v += b; break;
                case 3: v += (a + b) / 2; break;
                case 4: v += paeth(a, b, c); break;
                default: error = "PNG: unknown row filter"; return false;
            }
            row[x] = (uint8_t)v;
        }
    }
    rgba.resize((size_t)w * h * 4);
    for (size_t i = 0; i < (size_t)w * h; i++) {
        const uint8_t* s = &img[i * channels];
        uint8_t* o = &rgba[i * 4];
        switch (type) {
            case 0: o[0] = o[1] = o[2] = s[0]; o[3] = 255; break;
            case 4: o[0] = o[1] = o[2] = s[0]; o[3] = s[1]; break;
            case 2: o[0] = s[0]; o[1] = s[1]; o[2] = s[2]; o[3] = 255; break;
            case 6: std::memcpy(o, s, 4); break;
            case 3:
                if ((size_t)s[0] * 3 + 2 >= palette.size()) { error = "PNG: palette index out of range"; return false; }
                o[0] = palette[s[0] * 3];
                o[1] = palette[s[0] * 3 + 1];
                o[2] = palette[s[0] * 3 + 2];
                o[3] = s[0] < trns.size() ? trns[s[0]] : 255;
                break;
        }
    }
    return true;
}

Bytes dxt_encode(const Bytes& rgba, uint32_t w, uint32_t h, bool dxt5) {
    Bytes out;
    for (uint32_t by = 0; by < (h + 3) / 4; by++)
        for (uint32_t bx = 0; bx < (w + 3) / 4; bx++) {
            uint8_t px[16][4];
            for (int i = 0; i < 16; i++) {
                uint32_t x = std::min(w - 1, bx * 4 + i % 4), y = std::min(h - 1, by * 4 + i / 4);
                std::memcpy(px[i], &rgba[((size_t)y * w + x) * 4], 4);
            }
            if (dxt5) alpha_block(px, out);
            color_block(px, out, !dxt5);
        }
    return out;
}

// a DDS: its first mip, if it is DXT1 or DXT5
bool read_dds_mip0(const Bytes& d, uint32_t& w, uint32_t& h, bool& dxt5, Bytes& data, std::string& error) {
    if (d.size() < 128 || std::memcmp(d.data(), "DDS ", 4) != 0) { error = "not a DDS file"; return false; }
    h = le32(&d[12]);
    w = le32(&d[16]);
    std::string fourcc((const char*)&d[84], 4);
    size_t start = 128;
    if (fourcc == "DX10") {
        if (d.size() < 148) { error = "short DX10 header"; return false; }
        uint32_t dxgi = le32(&d[128]);
        start = 148;
        fourcc = dxgi == 71 || dxgi == 72 ? "DXT1" : dxgi == 77 || dxgi == 78 ? "DXT5" : "DXGI " + std::to_string(dxgi);
    }
    if (fourcc != "DXT1" && fourcc != "DXT5") { error = "DDS format " + fourcc + ": UI textures are DXT1 or DXT5"; return false; }
    dxt5 = fourcc == "DXT5";
    size_t size = (size_t)std::max(1u, (w + 3) / 4) * std::max(1u, (h + 3) / 4) * (dxt5 ? 16 : 8);
    if (!w || !h || d.size() < start + size) { error = "the DDS is shorter than its first mip"; return false; }
    data.assign(d.begin() + start, d.begin() + start + size);
    return true;
}

// an image file (.dds or .png) as DXT data in the format of the texture it replaces
bool image_as_dxt(const Bytes& file, bool want_dxt5, uint32_t& w, uint32_t& h, Bytes& data, std::string& error) {
    if (file.size() >= 4 && std::memcmp(file.data(), "DDS ", 4) == 0) {
        bool dxt5;
        if (!read_dds_mip0(file, w, h, dxt5, data, error)) return false;
        if (dxt5 != want_dxt5) {
            error = std::string("the DDS is ") + (dxt5 ? "DXT5" : "DXT1") + ", the game's texture " +
                    (want_dxt5 ? "DXT5" : "DXT1") + " (or use a PNG: UIXL encodes it)";
            return false;
        }
        return true;
    }
    Bytes rgba;
    if (!read_png(file, w, h, rgba, error)) {
        if (error == "not a PNG file") error = "neither a DDS nor a PNG file";
        return false;
    }
    data = dxt_encode(rgba, w, h, want_dxt5);
    return true;
}

// ----- in a .redswf -----

// DDS order <-> the game's order (the same swap both ways)
void dxt_swap_order(Bytes& data) {
    for (size_t i = 0; i + 8 <= data.size(); i += 8) std::swap_ranges(data.begin() + i, data.begin() + i + 4, data.begin() + i + 4);
}

namespace {

uint16_t rd16(const Bytes& b, size_t at) { return (uint16_t)(b[at] | b[at + 1] << 8); }
void wr32(Bytes& b, size_t at, uint32_t v) { for (int k = 0; k < 4; k++) b[at + k] = (uint8_t)(v >> (8 * k)); }

}  // namespace

std::vector<SwfTexture> swf_textures(const RedSwf& r) {
    std::vector<SwfTexture> out;
    const Bytes& d = r.data;
    for (size_t i = 0; i < r.chunks.size(); i++) {
        const RedSwf::Chunk& c = r.chunks[i];
        if (r.names[c.cls] != "CSwfTexture") continue;
        SwfTexture t;
        t.chunk = (int)i;
        size_t p = c.offset + 1, end = (size_t)c.offset + c.size;
        bool ok = true;
        for (;;) {
            if (p + 2 > end) { ok = false; break; }
            uint16_t name = rd16(d, p);
            if (name == 0) { p += 2; break; }
            if (p + 8 > end || name >= r.names.size()) { ok = false; break; }
            uint16_t type = rd16(d, p + 2);
            uint32_t size = le32(&d[p + 4]);
            if (size < 4 || p + 4 + size > end) { ok = false; break; }
            const std::string& pn = r.names[name];
            size_t v = p + 8;
            if ((pn == "width" || pn == "height") && size >= 8) (pn == "width" ? t.width_prop : t.height_prop) = v;
            if (pn == "compression" && size >= 6 && rd16(d, v) < r.names.size()) t.compression = r.names[rd16(d, v)];
            if (pn == "linkageName" && size > 4) {
                uint8_t n = d[v];
                size_t len = n & 0x3F;
                if (v + 1 + len <= end) t.linkage.assign((const char*)&d[v + 1], len);
            }
            (void)type;
            p += 4 + size;
        }
        if (!ok || p + 24 > end) continue;
        t.body = p;
        t.width = le32(&d[p + 8]);
        t.height = le32(&d[p + 12]);
        t.pitch = le32(&d[p + 16]);
        t.data_size = le32(&d[p + 20]);
        if (p + 24 + (size_t)t.data_size > end) continue;
        t.dxt5 = t.pitch == std::max(1u, (t.width + 3) / 4) * 16;
        out.push_back(t);
    }
    return out;
}

// the texture chunk with new DXT data (DDS order) and size (properties width and height, body header, data; the tail kept)
Bytes texture_chunk(const RedSwf& r, const SwfTexture& t, uint32_t w, uint32_t h, const Bytes& data) {
    const RedSwf::Chunk& c = r.chunks[t.chunk];
    Bytes out(r.data.begin() + c.offset, r.data.begin() + t.body + 24);
    if (t.width_prop) wr32(out, t.width_prop - c.offset, w);
    if (t.height_prop) wr32(out, t.height_prop - c.offset, h);
    size_t b = t.body - c.offset;
    wr32(out, b + 8, w);
    wr32(out, b + 12, h);
    wr32(out, b + 16, std::max(1u, (w + 3) / 4) * (t.dxt5 ? 16 : 8));
    wr32(out, b + 20, (uint32_t)data.size());
    Bytes game = data;
    dxt_swap_order(game);
    out.insert(out.end(), game.begin(), game.end());
    out.insert(out.end(), r.data.begin() + t.body + 24 + t.data_size, r.data.begin() + c.offset + c.size);
    return out;
}

}  // namespace uixl
