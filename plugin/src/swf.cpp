// SWF tags: the body of a SWF as a list of tags, DefineSprite as a nested list.
//
// Body (after the 8-byte file header): RECT frame size (5 bits nbits, 4 values of nbits bits, padded to a byte),
// u16 frame rate (8.8 fixed), u16 frame count, then tags. A tag header is u16 (code << 6 | length), with length
// 0x3F meaning a u32 length follows (the long form; allowed for any length, kept as read so unchanged tags write
// the same bytes). The list ends with End (code 0). DefineSprite (39): u16 id, u16 frame count, then its own tag
// list up to its own End. Anything after an End inside its container is kept as `tail`.
// Unknown tags, Scaleform's own (1000 and up) included, pass through unchanged.
#include "uixl.hpp"

namespace uixl {

namespace {

uint16_t rd16(const uint8_t* p) { return (uint16_t)(p[0] | p[1] << 8); }
uint32_t rd32(const uint8_t* p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }
void put16(Bytes& b, uint16_t v) { b.push_back(v & 0xFF); b.push_back(v >> 8); }
void put32(Bytes& b, uint32_t v) { for (int k = 0; k < 4; k++) b.push_back((uint8_t)(v >> (8 * k))); }

const int MAX_SPRITE_DEPTH = 32;

bool parse_list(const uint8_t* p, size_t n, std::vector<SwfTag>& out, Bytes& tail, int depth, std::string& error) {
    if (depth > MAX_SPRITE_DEPTH) { error = "sprites nested too deep"; return false; }
    size_t i = 0;
    while (i < n) {
        if (i + 2 > n) { error = "tag header cut off"; return false; }
        SwfTag t;
        uint16_t h = rd16(p + i);
        i += 2;
        t.code = h >> 6;
        uint32_t len = h & 0x3F;
        if (len == 0x3F) {
            if (i + 4 > n) { error = "long tag header cut off"; return false; }
            len = rd32(p + i);
            i += 4;
            t.long_header = true;
        }
        if (len > n - i) { error = "tag " + std::to_string(t.code) + " runs past its container"; return false; }
        if (t.code == SWF_DEFINE_SPRITE && len >= 4) {
            t.sprite_id = rd16(p + i);
            t.sprite_frames = rd16(p + i + 2);
            t.is_sprite = true;
            if (!parse_list(p + i + 4, len - 4, t.children, t.tail, depth + 1, error)) {
                error = "sprite " + std::to_string(t.sprite_id) + ": " + error;
                return false;
            }
        } else {
            t.payload.assign(p + i, p + i + len);
        }
        i += len;
        bool end = t.code == SWF_END;
        out.push_back(std::move(t));
        if (end) break;
    }
    tail.assign(p + i, p + n);
    return true;
}

void write_list(Bytes& out, const std::vector<SwfTag>& tags, const Bytes& tail);

void write_tag(Bytes& out, const SwfTag& t) {
    Bytes inner;
    const Bytes* payload = &t.payload;
    if (t.is_sprite) {
        put16(inner, t.sprite_id);
        put16(inner, t.sprite_frames);
        write_list(inner, t.children, t.tail);
        payload = &inner;
    }
    size_t len = payload->size();
    if (t.long_header || len >= 0x3F) {
        put16(out, (uint16_t)(t.code << 6 | 0x3F));
        put32(out, (uint32_t)len);
    } else {
        put16(out, (uint16_t)(t.code << 6 | len));
    }
    out.insert(out.end(), payload->begin(), payload->end());
}

void write_list(Bytes& out, const std::vector<SwfTag>& tags, const Bytes& tail) {
    for (auto& t : tags) write_tag(out, t);
    out.insert(out.end(), tail.begin(), tail.end());
}

}  // namespace

bool swf_parse(const Bytes& body, Swf& out, std::string& error) {
    if (body.empty()) { error = "empty SWF body"; return false; }
    int nbits = body[0] >> 3;
    size_t rect = (5 + 4 * (size_t)nbits + 7) / 8;
    if (body.size() < rect + 4) { error = "SWF header cut off"; return false; }
    out.header.assign(body.begin(), body.begin() + rect + 4);
    int32_t v[4];
    size_t bit = 5;
    for (int k = 0; k < 4; k++) {
        uint32_t x = 0;
        for (int b = 0; b < nbits; b++, bit++) x = x << 1 | ((body[bit / 8] >> (7 - bit % 8)) & 1);
        if (nbits && (x >> (nbits - 1)) & 1) x |= ~0u << nbits;   // sign
        v[k] = (int32_t)x;
    }
    out.width = (v[1] - v[0]) / 20;
    out.height = (v[3] - v[2]) / 20;
    out.fps = rd16(body.data() + rect) / 256.0;
    out.frames = rd16(body.data() + rect + 2);
    out.tags.clear();
    return parse_list(body.data() + rect + 4, body.size() - rect - 4, out.tags, out.tail, 0, error);
}

Bytes swf_write(const Swf& s) {
    Bytes out = s.header;
    write_list(out, s.tags, s.tail);
    return out;
}

// ----- helpers -----

std::vector<std::pair<uint16_t, std::string>> swf_symbols(const SwfTag& t) {
    std::vector<std::pair<uint16_t, std::string>> out;
    const Bytes& p = t.payload;
    if (p.size() < 2) return out;
    size_t n = rd16(p.data()), i = 2;
    for (size_t k = 0; k < n && i + 2 <= p.size(); k++) {
        uint16_t id = rd16(p.data() + i);
        i += 2;
        size_t e = i;
        while (e < p.size() && p[e]) e++;
        out.emplace_back(id, std::string((const char*)p.data() + i, e - i));
        i = e + 1;
    }
    return out;
}

SwfTag swf_symbol_tag(uint16_t code, const std::vector<std::pair<uint16_t, std::string>>& entries) {
    SwfTag t;
    t.code = code;
    put16(t.payload, (uint16_t)entries.size());
    for (auto& e : entries) {
        put16(t.payload, e.first);
        t.payload.insert(t.payload.end(), e.second.begin(), e.second.end());
        t.payload.push_back(0);
    }
    return t;
}

bool swf_doabc(const SwfTag& t, DoAbc& out) {
    const Bytes& p = t.payload;
    out.flags = 0;
    out.name.clear();
    size_t at = 0;
    if (t.code == SWF_DO_ABC) {
        if (p.size() < 5) return false;
        out.flags = rd32(p.data());
        size_t e = 4;
        while (e < p.size() && p[e]) e++;
        if (e == p.size()) return false;
        out.name.assign((const char*)p.data() + 4, e - 4);
        at = e + 1;
    } else if (t.code != SWF_DO_ABC1) {
        return false;
    }
    out.abc.assign(p.begin() + at, p.end());
    return true;
}

SwfTag swf_doabc_tag(const DoAbc& d) {
    SwfTag t;
    t.code = SWF_DO_ABC;
    t.long_header = true;
    put32(t.payload, d.flags);
    t.payload.insert(t.payload.end(), d.name.begin(), d.name.end());
    t.payload.push_back(0);
    t.payload.insert(t.payload.end(), d.abc.begin(), d.abc.end());
    return t;
}

std::string swf_frame_label(const SwfTag& t) {
    const Bytes& p = t.payload;
    size_t e = 0;
    while (e < p.size() && p[e]) e++;
    return std::string((const char*)p.data(), e);
}

// the character id of a defining tag (its first u16), or -1
bool swf_external_image(const SwfTag& t, ExternalImage& out) {
    const Bytes& p = t.payload;
    if (t.code != SWF_DEFINE_EXTERNAL_IMAGE2 || p.size() < 11 || 11 + (size_t)p[10] > p.size()) return false;
    const size_t file_at = 11 + (size_t)p[10];   // its length byte
    out.id = rd16(p.data());
    out.export_name.assign(p.begin() + 11, p.begin() + file_at);
    out.file.clear();
    if (file_at < p.size() && file_at + 1 + p[file_at] <= p.size())
        out.file.assign(p.begin() + file_at + 1, p.begin() + file_at + 1 + p[file_at]);
    return true;
}

int swf_character_id(const SwfTag& t) {
    switch (t.code) {
        case 2: case 6: case 7: case 10: case 11: case 14: case 20: case 21: case 22: case 32: case 33: case 34:
        case 35: case 36: case 37: case 46: case 48: case 60: case 75: case 83: case 84: case 87: case 90: case 91:
        case 1001: case SWF_DEFINE_SUB_IMAGE: case SWF_DEFINE_EXTERNAL_IMAGE2:
            return t.payload.size() >= 2 ? rd16(t.payload.data()) : -1;
        case SWF_DEFINE_SPRITE:
            return t.sprite_id;
        default:
            return -1;
    }
}

void swf_walk(std::vector<SwfTag>& tags, const std::function<void(SwfTag&, int depth)>& fn, int depth) {
    for (auto& t : tags) {
        fn(t, depth);
        if (t.is_sprite) swf_walk(t.children, fn, depth + 1);
    }
}

}  // namespace uixl
