// Graphics from a mod's .swf: the mod's definitions (shapes, sprites, texts, buttons, bitmaps) go
// into the UI file next to its code, with new character ids; every reference to an id is rewritten. SymbolClass
// entries link the mod's classes to its symbols, so `new MyIcon()` works.
//
// Fonts: a mod uses the game's fonts by name ($NormalFont). A font definition without glyphs (what Flash writes for a
// font that is only named) is taken; an embedded font (with glyphs) is refused.
#include <map>
#include <set>

#include "uixl.hpp"

namespace uixl {

namespace {

uint16_t rd16(const uint8_t* p) { return (uint16_t)(p[0] | p[1] << 8); }

int def_id(const SwfTag& t) {   // swf_character_id, and DefineBinaryData
    if (t.code == 87) return t.payload.size() >= 2 ? rd16(t.payload.data()) : -1;
    return swf_character_id(t);
}

// bit reader over a payload (SWF bit fields: high bit first; byte fields little endian)
struct Bits {
    const Bytes& b;
    size_t pos = 0;   // in bits
    bool bad = false;
    explicit Bits(const Bytes& data, size_t byte = 0) : b(data), pos(byte * 8) {}
    uint32_t ub(int n) {
        uint32_t v = 0;
        for (int i = 0; i < n; i++) {
            if (pos >= b.size() * 8) { bad = true; return 0; }
            v = v << 1 | ((b[pos / 8] >> (7 - pos % 8)) & 1);
            pos++;
        }
        return v;
    }
    void align() { pos = (pos + 7) / 8 * 8; }
    size_t at() const { return pos / 8; }
    void skip(size_t bytes) { align(); pos += bytes * 8; if (pos > b.size() * 8) bad = true; }
    uint32_t u8() { align(); return ub(8); }
    uint32_t u16() { align(); uint32_t lo = ub(8); return lo | ub(8) << 8; }
    void cstring() {
        align();
        while (!bad && u8() != 0) {}
    }
};

void rect(Bits& r) { int n = (int)r.ub(5); r.ub(4 * n); r.align(); }
void matrix(Bits& r) {
    r.align();
    if (r.ub(1)) { int n = (int)r.ub(5); r.ub(2 * n); }
    if (r.ub(1)) { int n = (int)r.ub(5); r.ub(2 * n); }
    int n = (int)r.ub(5);
    r.ub(2 * n);
    r.align();
}
void cxform(Bits& r, bool alpha) {
    r.align();
    bool add = r.ub(1), mult = r.ub(1);
    int n = (int)r.ub(4), k = alpha ? 4 : 3;
    if (mult) r.ub(k * n);
    if (add) r.ub(k * n);
    r.align();
}
void filters(Bits& r) {
    int count = (int)r.u8();
    for (int i = 0; i < count && !r.bad; i++) {
        switch (r.u8()) {
            case 0: r.skip(23); break;    // drop shadow
            case 1: r.skip(9); break;     // blur
            case 2: r.skip(15); break;    // glow
            case 3: r.skip(27); break;    // bevel
            case 4: case 7: { int c = (int)r.u8(); r.skip(5 * c + 19); break; }   // gradient glow, gradient bevel
            case 5: { int x = (int)r.u8(), y = (int)r.u8(); r.skip(8 + 4 * x * y + 5); break; }   // convolution
            case 6: r.skip(80); break;    // color matrix
            default: r.bad = true;
        }
    }
}

// a fill style; the offsets of bitmap ids go to refs
void fill_style(Bits& r, int shape, std::vector<size_t>& refs) {
    uint32_t type = r.u8();
    if (type == 0x00) {
        r.skip(shape >= 3 ? 4 : 3);
    } else if (type == 0x10 || type == 0x12 || type == 0x13) {
        matrix(r);
        int n = (int)(r.u8() & 0x0F);
        r.skip(n * (1 + (shape >= 3 ? 4 : 3)));
        if (type == 0x13) r.skip(2);
    } else if (type >= 0x40 && type <= 0x43) {
        size_t at = r.at();
        if (r.u16() != 0xFFFF) refs.push_back(at);
        matrix(r);
    } else {
        r.bad = true;
    }
}

void style_arrays(Bits& r, int shape, std::vector<size_t>& refs) {
    uint32_t n = r.u8();
    if (n == 0xFF && shape >= 2) n = r.u16();
    for (uint32_t i = 0; i < n && !r.bad; i++) fill_style(r, shape, refs);
    n = r.u8();
    if (n == 0xFF && shape >= 2) n = r.u16();
    for (uint32_t i = 0; i < n && !r.bad; i++) {
        r.skip(2);   // width
        if (shape == 4) {
            uint32_t f = r.u16();   // start cap 2, join 2, has fill 1, no h scale, no v scale, hinting, 5, no close, end cap 2
            uint32_t join = (f >> 4) & 3, has_fill = (f >> 3) & 1;
            if (join == 2) r.skip(2);
            if (has_fill) fill_style(r, shape, refs);
            else r.skip(4);
        } else {
            r.skip(shape == 3 ? 4 : 3);
        }
    }
}

// DefineShape 1-4: the offsets of bitmap ids in its fill styles
void shape_refs(const Bytes& p, int shape, std::vector<size_t>& refs, Bits& r) {
    r.skip(2);
    rect(r);
    if (shape == 4) { rect(r); r.skip(1); }
    style_arrays(r, shape, refs);
    r.align();
    int fill_bits = (int)r.ub(4), line_bits = (int)r.ub(4);
    while (!r.bad) {
        if (r.ub(1)) {   // edge
            bool straight = r.ub(1);
            int n = (int)r.ub(4) + 2;
            if (straight) {
                if (r.ub(1)) r.ub(2 * n);
                else { r.ub(1); r.ub(n); }
            } else {
                r.ub(4 * n);
            }
            continue;
        }
        uint32_t flags = r.ub(5);   // new styles, line style, fill 1, fill 0, move to
        if (!flags) break;
        if (flags & 1) { int n = (int)r.ub(5); r.ub(2 * n); }
        if (flags & 2) r.ub(fill_bits);
        if (flags & 4) r.ub(fill_bits);
        if (flags & 8) r.ub(line_bits);
        if ((flags & 16) && shape >= 2) {
            style_arrays(r, shape, refs);
            r.align();
            fill_bits = (int)r.ub(4);
            line_bits = (int)r.ub(4);
        }
    }
    (void)p;
}

// DefineText 1-2: the offsets of font ids
void text_refs(int version, std::vector<size_t>& refs, Bits& r) {
    r.skip(2);
    rect(r);
    matrix(r);
    int glyph_bits = (int)r.u8(), advance_bits = (int)r.u8();
    while (!r.bad) {
        uint32_t flags = r.u8();
        if (!flags) break;
        if (flags & 0x08) { refs.push_back(r.at()); r.skip(2); }
        if (flags & 0x04) r.skip(version == 2 ? 4 : 3);
        if (flags & 0x01) r.skip(2);
        if (flags & 0x02) r.skip(2);
        if (flags & 0x08) r.skip(2);
        int count = (int)r.u8();
        r.ub(count * (glyph_bits + advance_bits));
        r.align();
    }
}

void button_refs(int version, std::vector<size_t>& refs, Bits& r) {
    r.skip(version == 2 ? 5 : 2);
    while (!r.bad) {
        uint32_t flags = r.u8();
        if (!flags) break;
        refs.push_back(r.at());
        r.skip(4);   // character, depth
        matrix(r);
        if (version == 2) {
            cxform(r, true);
            if (flags & 0x10) filters(r);
            if (flags & 0x20) r.skip(1);
        }
    }
}

}  // namespace

// the offsets of the character ids a tag refers to (not the id it defines); false: a tag graphics cannot take
bool graphic_refs(const SwfTag& t, std::vector<size_t>& refs, std::string& error) {
    const Bytes& p = t.payload;
    Bits r(p);
    switch (t.code) {
        case 2: shape_refs(p, 1, refs, r); break;
        case 22: shape_refs(p, 2, refs, r); break;
        case 32: shape_refs(p, 3, refs, r); break;
        case 83: shape_refs(p, 4, refs, r); break;
        case 11: text_refs(1, refs, r); break;
        case 33: text_refs(2, refs, r); break;
        case 7: button_refs(1, refs, r); break;
        case 34: button_refs(2, refs, r); break;
        case 37: {   // DefineEditText
            r.skip(2);
            rect(r);
            uint32_t f1 = r.u8();
            r.u8();
            if (f1 & 0x01) refs.push_back(r.at());
            break;
        }
        case 4: case 5: case 73: case 74: case 78: case 88:   // PlaceObject, RemoveObject; font name, align zones,
            refs.push_back(0);                                // CSM text settings, scaling grid: about one id
            break;
        case 26:   // PlaceObject2
            if (p.size() >= 5 && (p[0] & 0x02)) refs.push_back(3);
            break;
        case 70: {   // PlaceObject3
            if (p.size() < 4) { r.bad = true; break; }
            r.skip(4);
            if ((p[1] & 0x08) || ((p[1] & 0x10) && (p[0] & 0x02))) r.cstring();
            if (p[0] & 0x02) refs.push_back(r.at());
            break;
        }
        default:
            break;
    }
    for (size_t at : refs)
        if (at + 2 > p.size()) r.bad = true;
    if (r.bad) { error = "tag " + std::to_string(t.code) + " cannot be read"; return false; }
    return true;
}

// the definitions and symbols of a mod's .swf: what UIXL takes into a UI file; errors for what it cannot take
bool mod_graphics(const Swf& s, std::vector<SwfTag>& out, std::string& error) {
    static const std::set<int> skip = {0, 1, 9, 24, 41, 43, 58, 63, 64, 65, 69, 72, 77, 82, 86, 4, 5, 26, 70};
    static const std::set<int> take = {2, 7, 11, 20, 21, 22, 32, 33, 34, 35, 36, 37, 39, 48, 56, 73, 74, 75, 76, 78,
                                       83, 87, 88, 90, 14};
    for (auto& t : s.tags) {
        if (skip.count(t.code)) continue;   // main timeline, code, file attributes, metadata
        if (!take.count(t.code)) {
            const char* what = t.code == 10 || t.code == 91 ? "an embedded font"
                               : t.code == 6 || t.code == 8 ? "a JPEG without its own tables (DefineBits)"
                               : t.code == 46 || t.code == 84 ? "a morph shape"
                               : t.code == 57 || t.code == 71 ? "an import of another file's symbols"
                               : t.code >= 1000 ? "a Scaleform tag (textures are replaced with texture:)"
                                                : nullptr;
            error = "the .swf has " + (what ? std::string(what) : "tag " + std::to_string(t.code)) +
                    ", which UIXL cannot take into a UI file";
            return false;
        }
        if ((t.code == 48 || t.code == 75) && t.payload.size() >= 5) {   // DefineFont2/3: only a name, no glyphs
            size_t name = t.payload[4];
            if (t.payload.size() < 7 + name || rd16(t.payload.data() + 5 + name) != 0) {
                error = "the .swf embeds a font (character " + std::to_string(rd16(t.payload.data())) +
                        "); use the game's fonts by name ($NormalFont, $BoldFont, ...) instead";
                return false;
            }
        }
        std::vector<size_t> refs;
        if (t.is_sprite) {
            for (auto& c : t.children) {
                std::vector<size_t> child;
                if (!graphic_refs(c, child, error)) return false;
            }
        } else if (!graphic_refs(t, refs, error)) {
            return false;
        }
        out.push_back(t);
    }
    return true;
}

// gives the definitions new ids from next on and rewrites every reference; symbols (SymbolClass, ExportAssets) are
// returned apart (id 0, the document class, dropped)
bool remap_graphics(std::vector<SwfTag>& tags, uint32_t& next, std::vector<std::pair<uint16_t, std::string>>& classes,
                    std::vector<std::pair<uint16_t, std::string>>& exports, std::string& error) {
    std::map<uint16_t, uint16_t> map;
    for (auto& t : tags) {
        int id = def_id(t);
        if (id < 0) continue;
        if (next > 0xFFFF) { error = "more than 65535 characters in the file"; return false; }
        map[(uint16_t)id] = (uint16_t)next++;
    }
    auto get = [&](uint16_t old, uint16_t& neu) {
        auto it = map.find(old);
        if (it == map.end()) { error = "refers to character " + std::to_string(old) + ", which it does not define"; return false; }
        neu = it->second;
        return true;
    };
    auto rewrite = [&](SwfTag& t) {
        std::vector<size_t> refs;
        if (!graphic_refs(t, refs, error)) return false;
        for (size_t at : refs) {
            uint16_t neu;
            if (!get(rd16(t.payload.data() + at), neu)) return false;
            t.payload[at] = neu & 0xFF;
            t.payload[at + 1] = neu >> 8;
        }
        return true;
    };
    std::vector<SwfTag> defs;
    for (auto& t : tags) {
        if (t.code == SWF_SYMBOL_CLASS || t.code == SWF_EXPORT_ASSETS) {
            for (auto& e : swf_symbols(t)) {
                if (e.first == 0) continue;
                uint16_t neu;
                if (!get(e.first, neu)) return false;
                (t.code == SWF_SYMBOL_CLASS ? classes : exports).push_back({neu, e.second});
            }
            continue;
        }
        if (t.is_sprite) {
            t.sprite_id = map[t.sprite_id];
            for (auto& c : t.children)
                if (!rewrite(c)) return false;
        } else {
            if (!rewrite(t)) return false;
            int id = def_id(t);
            if (id >= 0) {
                uint16_t neu = map[(uint16_t)id];
                t.payload[0] = neu & 0xFF;
                t.payload[1] = neu >> 8;
            }
        }
        defs.push_back(t);
    }
    tags = defs;
    return true;
}

}  // namespace uixl
