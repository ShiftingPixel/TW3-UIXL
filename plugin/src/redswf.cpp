// .redswf: a CR2W resource with one CSwfResource chunk (the SWF) and zero or more CSwfTexture chunks.
// Reading and replacing the SWF follows smoothui/witcher3/redswf.py of Smooth UI Remastered (MIT,
// https://github.com/exscape/SmoothUIRemastered), ported to C++.
//
//   0      header, 40 bytes: 'CR2W' | u32 version | u32 flags | u64 timestamp | u32 build |
//          u32 file_size | u32 buffer_size | u32 header_crc | u32 unknown
//   40     10 table slots, 12 bytes each: u32 offset | u32 count | u32 crc32(table)
//          header_crc is the crc32 of these first 160 bytes, with header_crc itself set to 0xDEADBEEF.
//   160    the tables in use, packed in slot order: 0 strings (count = bytes), 1 names (8 bytes: string offset,
//          hash), 3 unknown (16 bytes), 4 exports (24 bytes: u16 class, u16 flags, u32 parent, u32 size,
//          u32 absolute offset, u32 template, u32 crc32(chunk))
//   then   the chunks, back to back, in export order, up to the end of the file. A chunk is 0x00, properties
//          (u16 name, u16 type, u32 size counting itself, value), u16 0, then the class's own body. The
//          CSwfResource body is u32 length | SWF | trailer (in cooked files a u32 0).
// The only absolute offsets are in the exports table: replacing the SWF rewrites that table (offsets, sizes,
// CRCs), the two size fields of the header and the header CRC. Versions 162 and 163 have the same layout and are
// written as 164.
//
// The SWF itself: 3 bytes signature (CFX/CWS zlib, GFX/FWS plain), u8 version, u32 length uncompressed (counting
// these 8 bytes), then the body (frame rectangle, rate, count, tags). The game's files have padding after the
// End tag, past the stated length; it is dropped, as Smooth UI does (plan 2.2).
#include "uixl.hpp"

#include <cstring>

namespace uixl {

namespace {

const uint32_t OFF_VERSION = 4, OFF_FILE_SIZE = 24, OFF_HEADER_CRC = 32, SLOTS = 40, TABLES = 160;
const uint32_t T_STRINGS = 0, T_NAMES = 1, T_EXPORTS = 4;

uint32_t rd32(const Bytes& b, size_t at) {
    return (uint32_t)b[at] | (uint32_t)b[at + 1] << 8 | (uint32_t)b[at + 2] << 16 | (uint32_t)b[at + 3] << 24;
}
uint16_t rd16(const Bytes& b, size_t at) { return (uint16_t)(b[at] | b[at + 1] << 8); }
void wr32(Bytes& b, size_t at, uint32_t v) { for (int k = 0; k < 4; k++) b[at + k] = (uint8_t)(v >> (8 * k)); }

uint32_t header_crc(const Bytes& d) {
    uint8_t h[TABLES];
    std::memcpy(h, d.data(), TABLES);
    uint32_t ph = 0xDEADBEEF;
    std::memcpy(h + OFF_HEADER_CRC, &ph, 4);
    return crc32(h, TABLES);
}

bool fail(std::string& error, const std::string& text) { error = text; return false; }

}  // namespace

bool RedSwf::read(const Bytes& d, std::string& error) {
    data = d;
    stale.clear();
    if (d.size() < TABLES || std::memcmp(d.data(), "CR2W", 4) != 0) return fail(error, "not a CR2W file");
    version = rd32(d, OFF_VERSION);
    if (version < 162 || version > 164) return fail(error, "CR2W version " + std::to_string(version) + " not supported");
    file_size = rd32(d, OFF_FILE_SIZE);
    buffer_size = rd32(d, OFF_FILE_SIZE + 4);
    if (file_size != d.size()) stale.push_back("header file size");
    if (rd32(d, OFF_HEADER_CRC) != header_crc(d)) stale.push_back("header");

    static const uint32_t entry_size[10] = {1, 8, 0, 16, 24, 0, 0, 0, 0, 0};
    uint64_t pos = TABLES;
    for (uint32_t slot = 0; slot < 10; slot++) {
        uint32_t off = rd32(d, SLOTS + slot * 12), count = rd32(d, SLOTS + slot * 12 + 4), crc = rd32(d, SLOTS + slot * 12 + 8);
        table_off[slot] = table_size[slot] = 0;
        if (count == 0) continue;
        if (!entry_size[slot]) return fail(error, "table slot " + std::to_string(slot) + " has an unknown format");
        if (off != pos) return fail(error, "table " + std::to_string(slot) + " is not where expected");
        pos += (uint64_t)count * entry_size[slot];
        if (pos > d.size()) return fail(error, "table " + std::to_string(slot) + " runs past the end of the file");
        if (crc32(d.data() + off, (size_t)(pos - off)) != crc) stale.push_back("table " + std::to_string(slot));
        table_off[slot] = off;
        table_size[slot] = (uint32_t)(pos - off);
    }
    for (uint32_t slot : {T_STRINGS, T_NAMES, T_EXPORTS})
        if (!table_size[slot]) return fail(error, "required table " + std::to_string(slot) + " is empty");
    tables_end = (uint32_t)pos;

    names.clear();
    for (uint32_t i = 0; i < table_size[T_NAMES] / 8; i++) {
        uint32_t start = rd32(d, table_off[T_NAMES] + 8 * i);
        if (start >= table_size[T_STRINGS]) return fail(error, "name " + std::to_string(i) + " outside the strings");
        const char* s = (const char*)d.data() + table_off[T_STRINGS] + start;
        size_t max = table_size[T_STRINGS] - start;
        size_t len = strnlen(s, max);
        if (len == max) return fail(error, "name " + std::to_string(i) + " is not terminated");
        names.emplace_back(s, len);
    }

    chunks.clear();
    for (uint32_t i = 0; i < table_size[T_EXPORTS] / 24; i++) {
        size_t e = table_off[T_EXPORTS] + 24 * i;
        Chunk c{rd16(d, e), rd16(d, e + 2), rd32(d, e + 4), rd32(d, e + 8), rd32(d, e + 12), rd32(d, e + 16), rd32(d, e + 20)};
        if (c.cls >= names.size() || (names[c.cls] != "CSwfResource" && names[c.cls] != "CSwfTexture"))
            return fail(error, "chunk " + std::to_string(i) + " has an unsupported class");
        if (c.offset != pos) return fail(error, "chunk " + std::to_string(i) + " is not where expected");
        pos += c.size;
        if (pos > d.size()) return fail(error, "chunk " + std::to_string(i) + " runs past the end of the file");
        if (crc32(d.data() + c.offset, c.size) != c.crc) stale.push_back("chunk " + std::to_string(i));
        chunks.push_back(c);
    }
    if (pos != d.size()) return fail(error, "the chunks do not end at the end of the file");

    swf_chunk = -1;
    for (size_t i = 0; i < chunks.size(); i++) {
        if (names[chunks[i].cls] != "CSwfResource") continue;
        if (swf_chunk >= 0) return fail(error, "more than one CSwfResource chunk");
        swf_chunk = (int)i;
    }
    if (swf_chunk < 0) return fail(error, "no CSwfResource chunk");

    // the SWF chunk's properties, then u32 length | SWF | trailer
    const Chunk& c = chunks[swf_chunk];
    size_t p = c.offset, end = (size_t)c.offset + c.size;
    if (p >= end || d[p] != 0) return fail(error, "the SWF chunk does not start with 0");
    p++;
    for (;;) {
        if (p + 2 > end) return fail(error, "the SWF chunk's properties run past the chunk");
        uint16_t name = rd16(d, p);
        p += 2;
        if (name == 0) break;
        if (p + 6 > end || name >= names.size()) return fail(error, "bad property header in the SWF chunk");
        uint32_t size = rd32(d, p + 2);
        p += 6;
        if (size < 4 || p + size - 4 > end) return fail(error, "bad property size in the SWF chunk");
        p += size - 4;
    }
    if (p + 4 > end) return fail(error, "the SWF chunk is too short");
    swf_length_at = (uint32_t)p;
    uint32_t len = rd32(d, p);
    if (p + 4 + (uint64_t)len > end) return fail(error, "the SWF runs past its chunk");
    swf_at = (uint32_t)(p + 4);
    swf_size = len;
    if (len < 8) return fail(error, "the SWF chunk does not hold a SWF");
    std::string sig((const char*)d.data() + swf_at, 3);
    if (sig != "CFX" && sig != "CWS" && sig != "GFX" && sig != "FWS") return fail(error, "the SWF chunk does not hold a SWF");
    return true;
}

Bytes RedSwf::swf() const { return Bytes(data.begin() + swf_at, data.begin() + swf_at + swf_size); }

Bytes RedSwf::with_swf(const Bytes& swf, const std::map<int, Bytes>& replaced) const {
    const Chunk& old = chunks[swf_chunk];
    Bytes swf_data(data.begin() + old.offset, data.begin() + swf_length_at);
    for (int k = 0; k < 4; k++) swf_data.push_back((uint8_t)(swf.size() >> (8 * k)));
    swf_data.insert(swf_data.end(), swf.begin(), swf.end());
    swf_data.insert(swf_data.end(), data.begin() + swf_at + swf_size, data.begin() + old.offset + old.size);

    Bytes out(data.begin(), data.begin() + tables_end);
    uint32_t pos = tables_end;
    for (size_t i = 0; i < chunks.size(); i++) {
        Chunk c = chunks[i];
        auto rep = replaced.find((int)i);
        const Bytes* body = (int)i == swf_chunk ? &swf_data : rep != replaced.end() ? &rep->second : nullptr;
        size_t size = body ? body->size() : c.size;
        uint32_t crc = body ? crc32(body->data(), body->size()) : c.crc;
        size_t e = table_off[T_EXPORTS] + 24 * i;
        wr32(out, e + 8, (uint32_t)size);
        wr32(out, e + 12, pos);
        wr32(out, e + 20, crc);
        pos += (uint32_t)size;
    }
    wr32(out, SLOTS + T_EXPORTS * 12 + 8, crc32(out.data() + table_off[T_EXPORTS], table_size[T_EXPORTS]));
    // the buffer size stays as far above the file size as it was
    wr32(out, OFF_FILE_SIZE, pos);
    wr32(out, OFF_FILE_SIZE + 4, buffer_size - file_size + pos);
    wr32(out, OFF_VERSION, 164);
    wr32(out, OFF_HEADER_CRC, header_crc(out));
    out.reserve(pos);
    for (size_t i = 0; i < chunks.size(); i++) {
        auto rep = replaced.find((int)i);
        if ((int)i == swf_chunk) out.insert(out.end(), swf_data.begin(), swf_data.end());
        else if (rep != replaced.end()) out.insert(out.end(), rep->second.begin(), rep->second.end());
        else out.insert(out.end(), data.begin() + chunks[i].offset, data.begin() + chunks[i].offset + chunks[i].size);
    }
    return out;
}

// ------------------------------------------------------------------------------------------ SWF ----

bool swf_unpack(const Bytes& swf, SwfFile& out, std::string& error) {
    if (swf.size() < 8) return fail(error, "too short for a SWF");
    out.sig.assign((const char*)swf.data(), 3);
    out.version = swf[3];
    uint32_t declared = rd32(swf, 4);
    if (declared < 8 + 5) return fail(error, "bad SWF length");
    if (out.sig != "CFX" && out.sig != "CWS" && out.sig != "GFX" && out.sig != "FWS") return fail(error, "no SWF signature");
    if (declared > MAX_FILE_SIZE) return fail(error, "the SWF states " + std::to_string(declared) + " bytes, more than UIXL reads");
    out.body.clear();
    if (out.sig == "CFX" || out.sig == "CWS") {
        // the stream may hold padding after the stated length (plan 2.2): limit the output, and keep what is needed
        if (!zlib_inflate(swf.data() + 8, swf.size() - 8, out.body, (size_t)declared + (1 << 20)) &&
            out.body.size() < declared - 8)
            return fail(error, "the SWF's zlib stream is corrupt");
    } else if (out.sig == "GFX" || out.sig == "FWS") {
        out.body.assign(swf.begin() + 8, swf.end());
    } else {
        return fail(error, "no SWF signature");
    }
    if (out.body.size() < declared - 8) return fail(error, "the SWF is shorter than its header states");
    out.padding = out.body.size() - (declared - 8);
    out.body.resize(declared - 8);
    return true;
}

Bytes swf_pack(const SwfFile& f, const std::string& sig) {
    Bytes out(sig.begin(), sig.end());
    out.push_back(f.version);
    uint32_t len = (uint32_t)f.body.size() + 8;
    for (int k = 0; k < 4; k++) out.push_back((uint8_t)(len >> (8 * k)));
    if (sig == "CFX" || sig == "CWS") {
        Bytes z = zlib_deflate(f.body.data(), f.body.size());
        out.insert(out.end(), z.begin(), z.end());
    } else {
        out.insert(out.end(), f.body.begin(), f.body.end());
    }
    return out;
}

}  // namespace uixl
