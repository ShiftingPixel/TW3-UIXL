// UIXL - method-level hooks for The Witcher 3's Flash UI files (.redswf).
//
// The C++ core. The parts:
//   util.cpp      strings, hashes, files, parallel_for (shared)
//   bundle.cpp    reading .bundle files, zlib and lz4 (shared)
//   yaml.cpp      the YAML subset of ItemXL and UIXL files; the tags come from yaml_tag_known (shared)
//   cr2w.cpp      the game's resource format (shared)
//   pack.cpp      writing blob0.bundle and metadata.store (shared)
//   modlist.cpp   mod folders, load order, mods.settings, the build stamp (shared)
//   folders.cpp   the game folder, local_paths.json, Documents, .ini files (shared)
// The shared files are the same in ItemXL and UIXL, word for word except #include and namespace; a change to one is
// made in both (docs/contributing/02-architecture.md, "Shared code").
#pragma once

#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace uixl {

// ----- util -----

std::string lower(std::string s);
std::string trim(const std::string& s);
bool starts_with(const std::string& s, const std::string& p);
bool ends_with(const std::string& s, const std::string& p);
std::vector<std::string> split(const std::string& s, char sep);
std::string to_utf8(const std::wstring& w);
std::wstring to_wide(const std::string& s);   // from UTF-8
// the elements of a list or set as one text
template <class C>
std::string join(const C& parts, const char* sep = ", ") {
    std::string out;
    for (auto& p : parts) out += (out.empty() ? "" : sep) + p;
    return out;
}
uint64_t fnv1a64(const std::string& s);
uint32_t crc32(const uint8_t* data, size_t n, uint32_t crc = 0);
std::string fmt_double(double v);  // Python: f"{v:.6f}".rstrip("0").rstrip(".")

using Bytes = std::vector<uint8_t>;
bool read_file(const std::string& path, Bytes& out);
bool write_file(const std::string& path, const void* data, size_t n);
void make_dirs(const std::string& dir);
// fn(0) .. fn(n-1) on `threads` threads (1: in order on this one); fn must only touch its own index's data
void parallel_for(size_t n, const std::function<void(size_t)>& fn, unsigned threads);
unsigned build_threads();   // the threads a build uses: every logical processor

// ----- compression -----

// zlib stream (header + deflate); false when the output would pass `limit` bytes
bool zlib_inflate(const uint8_t* src, size_t n, Bytes& out, size_t limit = (size_t)-1);
// The largest file UIXL reads from a bundle or unpacks from a SWF (the game's largest UI file: 21 MB); a larger
// stated size is a damaged or made-up file, and would only cost memory
const size_t MAX_FILE_SIZE = (size_t)256 << 20;
bool lz4_block_decompress(const uint8_t* src, size_t n, Bytes& out, size_t size);

// ----- bundle -----

struct BundleEntry {
    std::string bundle;  // file path of the bundle
    std::string name;    // depot path, backslashes
    uint64_t offset = 0;
    uint32_t size = 0, zsize = 0, compression = 0;
};

std::vector<BundleEntry> bundle_entries(const std::string& path);
bool bundle_read(const BundleEntry& e, Bytes& out);

// ----- yaml -----

struct Value;
using Map = std::vector<std::pair<std::string, Value>>;

struct Value {
    enum Type { Null, Bool, Int, Float, Str, List, Dict, Op } type = Null;
    bool b = false;
    long long i = 0;
    double f = 0;
    std::string s;                 // Str: the text; Op: the tag without "!" ("after", "wrap", ...)
    std::vector<Value> list;
    Map map;
    std::shared_ptr<Value> op;     // Op: the tagged value

    static Value str(std::string v) { Value x; x.type = Str; x.s = std::move(v); return x; }
    bool is_null() const { return type == Null; }
    bool is_map() const { return type == Dict; }
    bool is_list() const { return type == List; }
    const Value* get(const std::string& k) const;
    Value* get(const std::string& k);
    bool has(const std::string& k) const { return get(k) != nullptr; }
    void set(const std::string& k, Value v);
    std::string text() const;      // Python str() of a scalar
    bool operator==(const Value& o) const;
    bool operator!=(const Value& o) const { return !(*this == o); }
};

// Every document of a YAML file. On a syntax error: empty list and `error` set.
std::vector<Value> yaml_load_all(const std::string& text, std::string& error);
Value yaml_resolve_scalar(const std::string& plain);   // plain scalar -> null/bool/int/float/str (YAML 1.1)
std::string to_json(const Value& v);                     // for the tests
bool yaml_tag_known(const std::string& name);   // the project's tags, without "!" (defined outside yaml.cpp)

// ----- cr2w -----

struct Cr2w {
    uint32_t version = 164, flags = 0, build = 0, table_count = 6;
    uint64_t timestamp = 0;
    Bytes strings;
    std::vector<std::string> names;
    std::vector<uint32_t> hashes;
    struct Import { std::string path, cls; uint16_t flags; };
    std::vector<Import> imports;
    std::vector<Bytes> properties;
    struct Export { std::string cls; uint16_t flags; uint32_t parent, tmpl; Bytes data; };
    std::vector<Export> exports;
    struct Buffer { uint32_t flags, index, disk, mem, crc; Bytes data; bool external; };
    std::vector<Buffer> buffers;
    bool read(const Bytes& data, std::string& error);
    Bytes write();
    uint16_t name(const std::string& n);                // index of a name, added when new
    std::pair<size_t, size_t> find_prop(const Export& e, const std::string& prop) const;
    bool set_prop(Export& e, const std::string& prop, const Bytes& value);
    bool remove_prop(Export& e, const std::string& prop);
};

// ----- pack -----

std::vector<std::string> walk_order(const std::vector<std::string>& paths);
// Writes blob0.bundle and metadata.store into content_dir.
bool write_content(const std::string& content_dir, const std::map<std::string, Bytes>& files, std::string& error);

// ----- redswf -----
// redswf.cpp (after Smooth UI Remastered's redswf.py), deflate.cpp

Bytes zlib_deflate(const uint8_t* src, size_t n);   // zlib stream, fixed Huffman codes

struct RedSwf {
    struct Chunk { uint16_t cls, flags; uint32_t parent, size, offset, tmpl, crc; };
    Bytes data;
    uint32_t version = 0, file_size = 0, buffer_size = 0, tables_end = 0;
    uint32_t table_off[10] = {}, table_size[10] = {};
    std::vector<std::string> names;
    std::vector<Chunk> chunks;
    int swf_chunk = -1;
    uint32_t swf_length_at = 0, swf_at = 0, swf_size = 0;
    std::vector<std::string> stale;   // CRCs or sizes that do not match (tolerated: the game reads such files)
    bool read(const Bytes& d, std::string& error);
    Bytes swf() const;                     // the stored SWF (CFX/CWS/GFX/FWS)
    // the file with another SWF (and other bodies for some chunks: index -> chunk bytes); written as version 164
    Bytes with_swf(const Bytes& swf, const std::map<int, Bytes>& replaced = {}) const;
};

// texture.cpp: the CSwfTexture chunks, images of mods
struct SwfTexture {
    int chunk = -1;
    std::string linkage, compression;   // "hud{f037a0b8}_i3.dds", "TCM_DXTAlpha"
    uint32_t width = 0, height = 0, pitch = 0, data_size = 0;
    bool dxt5 = false;
    size_t width_prop = 0, height_prop = 0, body = 0, data = 0;   // offsets in the file
};
std::vector<SwfTexture> swf_textures(const RedSwf& r);
// a texture name as a mod may write it: lower case, without the {...} the game's export adds (it changes with a patch)
std::string texture_key(const std::string& s);
Bytes texture_chunk(const RedSwf& r, const SwfTexture& t, uint32_t w, uint32_t h, const Bytes& data);
bool read_png(const Bytes& d, uint32_t& w, uint32_t& h, Bytes& rgba, std::string& error);
Bytes dxt_encode(const Bytes& rgba, uint32_t w, uint32_t h, bool dxt5);
bool image_as_dxt(const Bytes& file, bool want_dxt5, uint32_t& w, uint32_t& h, Bytes& data, std::string& error);

struct SwfFile {
    std::string sig;   // CFX, CWS, GFX or FWS as read
    uint8_t version = 0;
    Bytes body;        // after the 8-byte header, up to the stated length
    size_t padding = 0;   // bytes past the stated length (dropped)
};
bool swf_unpack(const Bytes& swf, SwfFile& out, std::string& error);
Bytes swf_pack(const SwfFile& f, const std::string& sig);   // sig decides compression

// ----- swf -----
// swf.cpp: the tags of a SWF body (SwfFile::body)

enum : uint16_t {
    SWF_END = 0, SWF_SHOW_FRAME = 1, SWF_DEFINE_SPRITE = 39, SWF_FRAME_LABEL = 43, SWF_EXPORT_ASSETS = 56,
    SWF_DO_ABC1 = 72, SWF_SYMBOL_CLASS = 76, SWF_DO_ABC = 82, SWF_DEFINE_SUB_IMAGE = 1008, SWF_DEFINE_EXTERNAL_IMAGE2 = 1009,
};

struct SwfTag {
    uint16_t code = 0;
    bool long_header = false;
    Bytes payload;                 // everything but DefineSprite
    bool is_sprite = false;        // DefineSprite: id, frames, children, tail instead of payload
    uint16_t sprite_id = 0, sprite_frames = 0;
    std::vector<SwfTag> children;
    Bytes tail;                    // bytes after the sprite's End tag
};

struct Swf {
    Bytes header;                  // frame rectangle, rate, count as read
    int width = 0, height = 0, frames = 0;
    double fps = 0;
    std::vector<SwfTag> tags;      // up to and with the End tag
    Bytes tail;                    // bytes after the End tag
};

bool swf_parse(const Bytes& body, Swf& out, std::string& error);
Bytes swf_write(const Swf& s);

struct DoAbc { uint32_t flags = 1; std::string name; Bytes abc; };   // flags 1: lazy initialize (as Flash writes)
bool swf_doabc(const SwfTag& t, DoAbc& out);                         // DoABC (82) or DoABC1 (72)
SwfTag swf_doabc_tag(const DoAbc& d);                                // always DoABC (82)
// SymbolClass (76) and ExportAssets (56) share a layout: u16 count, then (u16 id, name) pairs
std::vector<std::pair<uint16_t, std::string>> swf_symbols(const SwfTag& t);
SwfTag swf_symbol_tag(uint16_t code, const std::vector<std::pair<uint16_t, std::string>>& entries);
// DefineExternalImage2: u16 image id, u16 character id, u16 format, u16 width, u16 height, then the export name and the
// file name, each after a length byte
struct ExternalImage { uint16_t id = 0; std::string export_name, file; };
bool swf_external_image(const SwfTag& t, ExternalImage& out);
std::string swf_frame_label(const SwfTag& t);
int swf_character_id(const SwfTag& t);
void swf_walk(std::vector<SwfTag>& tags, const std::function<void(SwfTag&, int depth)>& fn, int depth = 0);

// ----- abc -----
// abc.cpp: the AVM2 bytecode of a DoABC tag

// the instructions UIXL writes or looks for
enum : uint8_t {
    OP_NOP = 0x02, OP_PUSHNULL = 0x20, OP_PUSHUNDEFINED = 0x21, OP_PUSHBYTE = 0x24, OP_PUSHSHORT = 0x25,
    OP_PUSHTRUE = 0x26, OP_PUSHFALSE = 0x27, OP_POP = 0x29, OP_DUP = 0x2A, OP_PUSHSTRING = 0x2C, OP_PUSHINT = 0x2D,
    OP_PUSHUINT = 0x2E, OP_PUSHDOUBLE = 0x2F, OP_PUSHSCOPE = 0x30, OP_CALLSUPER = 0x45, OP_CALLPROPERTY = 0x46,
    OP_RETURNVOID = 0x47, OP_RETURNVALUE = 0x48, OP_CALLPROPLEX = 0x4C, OP_CALLSUPERVOID = 0x4E, OP_CALLPROPVOID = 0x4F,
    OP_NEWARRAY = 0x56, OP_FINDPROPSTRICT = 0x5D, OP_FINDPROPERTY = 0x5E, OP_GETLEX = 0x60, OP_SETPROPERTY = 0x61,
    OP_GETLOCAL = 0x62, OP_SETLOCAL = 0x63, OP_GETPROPERTY = 0x66, OP_INITPROPERTY = 0x68, OP_COERCE = 0x80,
    OP_GETLOCAL0 = 0xD0, OP_SETLOCAL0 = 0xD4,   // 0 to 3 have an instruction each
};

enum : uint8_t {
    // multiname kinds
    ABC_QNAME = 0x07, ABC_QNAME_A = 0x0D, ABC_RTQNAME = 0x0F, ABC_RTQNAME_A = 0x10, ABC_RTQNAME_L = 0x11,
    ABC_RTQNAME_LA = 0x12, ABC_MULTINAME = 0x09, ABC_MULTINAME_A = 0x0E, ABC_MULTINAME_L = 0x1B,
    ABC_MULTINAME_LA = 0x1C, ABC_TYPENAME = 0x1D,
    // namespace kinds
    ABC_NAMESPACE = 0x08, ABC_PACKAGE_NS = 0x16, ABC_PACKAGE_INTERNAL_NS = 0x17, ABC_PROTECTED_NS = 0x18,
    ABC_EXPLICIT_NS = 0x19, ABC_STATIC_PROTECTED_NS = 0x1A, ABC_PRIVATE_NS = 0x05,
    // trait kinds and attributes
    ABC_SLOT = 0, ABC_METHOD = 1, ABC_GETTER = 2, ABC_SETTER = 3, ABC_CLASS = 4, ABC_FUNCTION = 5, ABC_CONST = 6,
    ABC_ATTR_FINAL = 1, ABC_ATTR_OVERRIDE = 2, ABC_ATTR_METADATA = 4,
    // method flags
    ABC_NEED_ARGUMENTS = 1, ABC_NEED_ACTIVATION = 2, ABC_NEED_REST = 4, ABC_HAS_OPTIONAL = 8, ABC_SET_DXNS = 0x40,
    ABC_HAS_PARAM_NAMES = 0x80,
    // instance flags
    ABC_CLASS_SEALED = 1, ABC_CLASS_FINAL = 2, ABC_CLASS_INTERFACE = 4, ABC_CLASS_PROTECTED_NS = 8,
};

struct AbcNamespace { uint8_t kind; uint32_t name; };
struct AbcMultiname {
    uint8_t kind = 0;
    uint32_t name = 0, ns = 0, ns_set = 0, base = 0;
    std::vector<uint32_t> params;
};
struct AbcMethod {
    std::vector<uint32_t> params;      // multiname indices (0 = any)
    uint32_t ret = 0, name = 0;
    uint8_t flags = 0;
    std::vector<std::pair<uint32_t, uint8_t>> options;   // default values: (index, constant kind)
    std::vector<uint32_t> param_names;
};
struct AbcTrait {
    uint32_t name = 0;
    uint8_t kind = 0, attrs = 0;
    uint32_t slot_id = 0;              // slot id; disp_id for methods
    uint32_t type_name = 0, vindex = 0;
    uint8_t vkind = 0;
    uint32_t index = 0;                // method, class or function index
    std::vector<uint32_t> metadata;
};
struct AbcMetadata { uint32_t name = 0; std::vector<std::pair<uint32_t, uint32_t>> items; };
struct AbcInstance {
    uint32_t name = 0, super_name = 0;
    uint8_t flags = 0;
    uint32_t protected_ns = 0;
    std::vector<uint32_t> interfaces;
    uint32_t iinit = 0;
    std::vector<AbcTrait> traits;
};
struct AbcClass { uint32_t cinit = 0; std::vector<AbcTrait> traits; };
struct AbcScript { uint32_t init = 0; std::vector<AbcTrait> traits; };
struct AbcException { uint32_t from, to, target, type, var; };
struct AbcBody {
    uint32_t method = 0, max_stack = 0, locals = 0, init_scope = 0, max_scope = 0;
    Bytes code;
    std::vector<AbcException> exceptions;
    std::vector<AbcTrait> traits;
};

struct Abc {
    uint16_t minor = 16, major = 46;
    std::vector<int32_t> ints;
    std::vector<uint32_t> uints;
    std::vector<double> doubles;
    std::vector<std::string> strings;
    std::vector<AbcNamespace> namespaces;
    std::vector<std::vector<uint32_t>> ns_sets;
    std::vector<AbcMultiname> multinames;
    std::vector<AbcMethod> methods;
    std::vector<AbcMetadata> metadata;
    std::vector<AbcInstance> instances;
    std::vector<AbcClass> classes;     // as many as instances
    std::vector<AbcScript> scripts;
    std::vector<AbcBody> bodies;
    size_t noncanonical = 0;           // u30 values read in a longer form than needed (written short)

    bool read(const Bytes& data, std::string& error);   // also check()
    Bytes write() const;
    bool check(std::string& error) const;                // every index in range

    // pool entries: an equal existing one, else a new one (a private namespace is always new)
    uint32_t string(const std::string& s);
    uint32_t ns(uint8_t kind, const std::string& name);
    uint32_t ns_set(const std::vector<uint32_t>& set);
    uint32_t multiname(const AbcMultiname& m);
    uint32_t qname(uint32_t ns_index, const std::string& name);

    std::string name_of(uint32_t mn_index) const;        // "configUI"
    std::string full_name_of(uint32_t mn_index) const;   // "red.game.witcher3.hud.Hud" (package.name)
    uint8_t ns_kind_of(uint32_t mn_index) const;         // namespace kind of a QName, 0 otherwise
    int find_class(const std::string& full_name) const;  // index in instances/classes, -1
    std::string super_of(int cls) const;                 // the full name of the base class, "" for none
    uint32_t method_scope(int cls);                      // the scope depth of the class's own methods
    AbcTrait* find_trait(std::vector<AbcTrait>& traits, const std::string& name, int kind = -1);
    AbcBody* body_of(uint32_t method);
    std::vector<uint32_t> class_namespaces(int cls) const;   // namespaces of the class's own members
};

// the block of a file that defines a class, and the class's index there; {nullptr, -1} without one
struct ClassAt { Abc* abc = nullptr; int cls = -1; };
const int MAX_BASE_CLASSES = 64;   // a class this far from its first base class is taken for one that extends itself
ClassAt class_in(std::vector<Abc>& abcs, const std::string& full_name);

// abc_code.cpp: instructions, and a hash of a class independent of pool indices (copies in different files compare)
struct AbcInstr {
    uint32_t offset = 0, size = 0;
    uint8_t op = 0;
    std::vector<int64_t> args;   // operands as stored (pool indices, offsets ...); lookupswitch: default, count, cases
};
bool abc_decode(const Bytes& code, std::vector<AbcInstr>& out, std::string& error);
bool abc_insert_before(AbcBody& body, uint8_t at, const Bytes& snippet, std::string& error);
bool abc_rewrite(AbcBody& body, const std::map<size_t, Bytes>& edits, std::string& error);   // instruction number -> code
bool abc_prune(const Abc& a, Abc& out, std::string& error);   // only what the scripts reach, with the constants it uses
const char* abc_op_name(uint8_t op);
uint64_t abc_class_hash(const Abc& a, int cls);
uint64_t abc_method_hash(const Abc& a, uint32_t method);   // signature and code, without pool indexes
std::string abc_class_text(const Abc& a, int cls);   // what the hash is taken of (for diagnosis)
std::string abc_method_text(const Abc& a, uint32_t method);   // the same for one method: copies compare

// ----- browse -----
// browse.cpp: the UI files the game reads, from its bundles and the mods' (the base of a file is the copy of
// the first mod in the load order that has one, else the game's)

struct UiSource {
    std::string mod;          // "" = the game
    BundleEntry entry;
};
struct UiFile {
    std::string depot;        // as spelled in the winning bundle
    std::vector<UiSource> sources;   // winner first, the game's copy last
    std::string name() const;        // file name without extension: "hud"
};
struct Found { std::string path; uintmax_t size = 0; long long time = 0; };   // a file of scan_files
struct UiIndex {
    std::map<std::string, UiFile> files;   // lower-case depot path
    std::vector<std::string> mods;         // mod folders in load order, winner first
    // game: the game folder; mods_dir: "" = none; settings: mods.settings or ""
    void load(const std::string& game, const std::string& mods_dir, const std::string& settings);
    // the same from bundles already listed: the mods' in load order, winner last; the game's and the DLCs'. Their
    // tables are read in threads
    void load(const std::vector<std::pair<std::string, std::vector<Found>>>& of_mods, std::vector<Found> of_game, unsigned threads);
    // by depot path, file name ("hud", "hud.redswf") or a unique end of the depot path
    const UiFile* find(const std::string& name, std::string& error) const;
};
// the SWF's ABC blocks of a .redswf (read and checked); false and error if the file cannot be read
bool ui_read_abcs(const BundleEntry& e, std::vector<Abc>& out, std::string& error);

// ----- runtime -----
// runtime_abc.cpp, made by tools/build_runtime.py: UIXL's runtime (package uixl) as ABC
extern const char* const RUNTIME_VERSION;
const std::map<std::string, int>& runtime_api();   // public class or member -> the runtime version that brought it
extern const char* const RUNTIME_SOURCES_SHA256;
Bytes runtime_abc();
std::vector<std::pair<std::string, std::string>> runtime_sources();   // (path below runtime/src, text) for compile

// ----- hooks -----
// hooks.cpp: trampolines and the blocks UIXL adds to a UI file

struct HookSpec {
    std::string cls, method;   // "red.game.witcher3.hud.Hud", "configUI"
    std::string kind;          // before, after, wrap, replace, add, access (method and function empty)
    std::string mod, function; // the mod (folder name) and its "package.Class.function"
};
// inner.cpp: hooks inside a method ("<member> call|const|read|write <target>[#n]") and !override
struct InnerKey {
    std::string member, what, target;   // "configUI", "call", "updateMinimap"
    int nth = 0;                        // the n-th place (from 1); 0: every place
};
bool member_key_ok(const std::string& key);                       // name, get/set/static/override name, constructor
struct MemberKey { std::string name; int kind = ABC_METHOD; bool is_static = false; };
MemberKey parse_member_key(const std::string& key);               // "get name" -> {"name", ABC_GETTER, false}
bool parse_inner_key(const std::string& key, InnerKey& out);      // false: no inner key
std::string const_literal(const std::string& text);               // "30" -> "n:30", "'a'" -> "s:a", "true" -> "b:true"
int member_method(Abc& a, int cls, const std::string& member, std::string& error);   // method index, -1
bool inner_places(const Abc& a, const AbcBody& body, const InnerKey& key, std::vector<size_t>& places,
                  std::vector<std::string>& seen, std::string& error);   // seen: the names (values) there are
// keys with their chain (call, read, write) or their new value (const: "n:60", ...), all into one method
bool add_inner_hooks(Abc& a, const std::string& cls, const std::string& member,
                     const std::vector<std::pair<InnerKey, std::string>>& keys, std::string& error);
bool add_override(std::vector<Abc>& abcs, size_t block, const std::string& cls, const std::string& name,
                  std::string& error);

struct ModCode {
    std::string mod;
    Bytes abc;
    std::vector<SwfTag> graphics;   // the mod's definitions and symbols (graphics.cpp), with one of its blocks
    double fps = 0;                 // the frame rate of the mod's .swf (its graphics' timelines play at the file's)
};

// graphics.cpp: the definitions of a mod's .swf, taken into a UI file with new character ids
bool mod_graphics(const Swf& s, std::vector<SwfTag>& out, std::string& error);
bool graphic_refs(const SwfTag& t, std::vector<size_t>& refs, std::string& error);
bool remap_graphics(std::vector<SwfTag>& tags, uint32_t& next, std::vector<std::pair<uint16_t, std::string>>& classes,
                    std::vector<std::pair<uint16_t, std::string>>& exports, std::string& error);

// the chain string of the runtime: "<class>.<method>;<b|w|r|a>|<mod>|<function>;..."
std::string hook_chain(const std::string& cls, const std::string& method, const std::vector<HookSpec>& hooks);
// the code of a hook, piece by piece
void emit_u30(Bytes& code, uint32_t v);        // an operand of variable length
void emit_getlocal(Bytes& code, uint32_t n);
void emit_setlocal(Bytes& code, uint32_t n);
void emit_hooks(Abc& a, Bytes& code, const std::string& chain);   // pushes uixl.Hooks, the chain and `this`
void emit_call(Abc& a, Bytes& code, uint8_t op, const char* function, uint32_t args);   // of a public function
void set_hook_stats(bool on);   // chains made from now on carry ";s": the runtime counts their calls
void set_hook_debug(bool on);   // chains made from now on carry ";d": the runtime reports each call
bool add_trampoline(Abc& a, const std::string& cls, const std::string& method, const std::string& chain,
                    std::string& error);
// uixl.Access: public uixl$get$<key>(name):* and uixl$set$<key>(name, value) on the class, reading and
// writing any member by name (private ones too) through MultinameL with the namespaces of the class's members.
// key: the class name with "." and ":" as "_"
std::string accessor_key(const std::string& cls);
bool add_accessors(Abc& a, const std::string& cls, std::string& error);
// !add: public function <method>(...rest):* that calls uixl.Hooks.added(chain, this, rest)
bool add_method(Abc& a, const std::string& cls, const std::string& method, const std::string& chain, std::string& error);
bool locked_package(const std::string& pkg);   // uixl, red, scaleform, flash, ... and their subpackages
// The .redswf with the hooks (in load order), the runtime and the code of each mod that has a hook here.
// A hook that cannot be set is an error for that hook; the others still go in. false when nothing went in.
bool patch_ui_file(const Bytes& redswf, const std::vector<HookSpec>& hooks, const std::vector<ModCode>& mods,
                   Bytes& out, std::vector<std::string>& errors, std::vector<std::string>& notes);

// ----- folders -----
bool is_game(const std::string& dir);          // has content\content0
std::string find_game();                       // a folder above this program, GOG, Steam; "" if none
std::string game_of_process();                 // <game> of <game>\bin\x64_dx12\witcher3.exe
// A path from local_paths.json: in the current folder, or next to this program or up to two folders above
// it (plugin\out -> the repository root). A list: the first path that exists.
std::string local_path(const std::string& name);
std::string module_folder();                   // the folder of the .dll or .exe this code is in
std::string documents_folder();
// The finished build from the stage folder into the output folder. False: the output was not replaced, or turned off.
// message (also set when only a file next to the output's folders failed): for the log. keep: a file never removed
bool move_output(const std::string& stage, const std::string& out_mod, const std::string& stamp_name,
                 const std::string& keep, std::string& message);
// A key of an .ini file, read as a plain file (GetPrivateProfileString does not see it through MO2's
// virtual file system, plain reads do); def without the file, the section or the key.
std::string ini_value(const std::string& file, const std::string& section, const std::string& key,
                      const std::string& def);

// ----- modlist -----

#define OUTPUT_MOD "mod00000_UIXL"

std::vector<std::string> list_dirs(const std::string& dir);
std::vector<Found> scan_files(const std::string& dir, const char* ext, bool recursive);

struct ModSettings {
    struct Entry { bool enabled = true; long priority = -1; };   // -1: no valid Priority
    std::map<std::string, Entry> by_name;   // lower-case section name
    std::vector<std::string> notes;         // for the report: sections the game ignores, unclear ones
};
ModSettings read_mods_settings(const std::string& path);
ModSettings parse_mods_settings(const std::string& file_text);
const ModSettings::Entry* settings_of(const std::string& mod, const ModSettings& ms);
// Folders in Mods\ the game loads: names starting with "mod" (a mod manager disables one by renaming it, e.g. ~mod).
bool is_mod_folder(const std::string& name);
// A mod's content\*.bundle; none without content\metadata.store, as the game ignores them then.
std::vector<Found> mod_bundles(const std::string& mod_dir);
std::string output_stamp(const std::string& out_mod);   // the files of its content folder, for the stamp
// the bundles and the texts (.w3strings) directly in the mod's content folder
struct ModContent { std::vector<Found> bundles, texts; };
ModContent mod_content(const std::string& mod_dir);
// Whether mod a loads before mod b (so a's files win), by the game's rules.
bool loads_before(const std::string& a, const std::string& b, const ModSettings& ms);
// Whether the winner among mods that ship one file is unknown (a section without a valid Priority among them).
bool order_undetermined(const std::vector<std::string>& shippers, const ModSettings& ms);
// Mod folders in the order they apply: the winner last. The own output is left out.
std::vector<std::string> mod_order(const std::string& mods_dir, const ModSettings& ms);
// Moves each mod behind the mods it names (after: mod -> lower-case names). False when they contradict each other.
bool order_after(std::vector<std::string>& order, const std::map<std::string, std::set<std::string>>& after);
// size and time of the DLL or EXE this code runs in: a new build of UIXL changes the stamp
std::string own_binary_stamp();
std::string now_text();

// ----- mods -----
// mods.cpp: Mods\<mod>\uixl\*.yaml and the .swf of their $code

inline const char* const HOOK_KINDS[] = {"before", "after", "wrap", "replace", "add", "set", "filter"};   // the YAML's tags

struct ModFunction {
    bool is_static = false, is_public = false;
    int min = 0, max = 0;                  // number of arguments; max -1: any (rest or arguments)
};
// A mod says which runtime it needs with a name in its constants, RUNTIME_MARK + version ("uixl.Runtime3"), which no
// code uses. UIXL versions that do not know the mark take it for a class of the runtime they do not have, so they refuse
// the mod with "update UIXL" too. Up to RUNTIME_UNMARKED they know every runtime there was, and no mark is written.
const char* const RUNTIME_MARK = "uixl.Runtime";
const int RUNTIME_UNMARKED = 2;

struct ModSwf {
    std::string mod, path;                 // path relative to the mod folder
    std::vector<std::string> classes;      // classes it defines ("mods.uixlexampleclock.Clock")
    std::vector<std::string> functions;    // public static methods ("mods.uixlexampleclock.Clock.afterConfigUI")
    std::vector<std::string> uses;         // classes of UIXL's runtime it uses ("uixl.Pixel", "uixl.style.Game")
    std::map<std::string, ModFunction> methods;   // every method of its classes, "class.name"
    std::vector<Bytes> abcs;               // its DoABC blocks
    std::vector<SwfTag> graphics;          // its definitions and symbols
    int runtime = 0;                       // the runtime version it says it needs (RUNTIME_MARK), 0 = none given
    double fps = 0;                        // its frame rate
    bool captures = false;                 // it takes keys: names uixl.TextEntry, Focus or KeyHints, or calls uixl.Input.capture
};
struct ModHook {
    std::string swf;                       // file name ("hud") or "*"
    std::string cls, member, kind;         // kind: before, after, wrap, replace, add
    std::string mod, function, where;      // where: "<mod>: <yaml> (document n)"
};
struct ModSet {
    std::vector<std::string> order;        // mod folders, winner first (the order of each chain)
    std::vector<ModHook> hooks;            // in that order
    std::vector<ModSwf> code;              // each $code once
    std::vector<std::string> errors, report;
    std::vector<std::string> incompatible;   // "<mod>|<other mod>": $incompatible that hit, for the notice in the game
    std::vector<std::string> outdated;       // mods that need a newer UIXL, for the same notice
};
bool read_mod_swf(const Bytes& data, ModSwf& out, std::string& error);
// order (mod_order) and files (each mod's uixl folder, in that order): when they are known already
ModSet load_mods(const std::string& mods_dir, const ModSettings& ms, const std::vector<std::string>* order = nullptr,
                 const std::vector<std::vector<Found>>* files = nullptr);

// ----- build -----
// build.cpp: the build at game start

struct BuildOptions {
    std::string game;            // game folder
    std::string mods_dir;        // usually <game>\Mods
    std::string mods_settings;   // usually Documents\The Witcher 3\mods.settings ("" = none)
    std::string out_mod;         // usually <mods_dir>\mod00000_UIXL
    std::string environment;     // TW3SE and game build; part of the stamp, so an update of either rebuilds
    std::string modio_dir;       // the game's mod.io mods ("": <%PUBLIC%>\mod.io\8254\mods)
    bool force = false;          // build even when nothing changed
    bool stats = false;          // UIXL.ini stats=1: the runtime counts the calls of every hook and logs them
    bool debug = false;          // UIXL.ini debug=1: the runtime reports every hook call
    bool dry_run = false;        // check only (uixl-cli check): no stamp, nothing written; the report in the result
    bool live = false;           // the check while the game runs: one thread only, the watching thread of low priority
    std::set<std::string> only_mods;   // not empty: read and patch only the UI files these mods (lower case) hook
    std::function<void(const std::string&)> log;
};
struct BuildResult {
    bool built = false;          // false: nothing changed, the old output stays
    bool ok = true;
    int files_written = 0, hooks = 0, errors = 0, conflicts = 0, warnings = 0;
    std::string report;          // text of uixl_report.txt
    std::string laps;            // where the time went: "stamp 0.05  mods 0.01 ..."
    std::vector<std::string> watch;           // the mods' UIXL files the build read (YAML, code, graphics, textures)
};
BuildResult build(const BuildOptions& opt);
// script.cpp: uixl.ws; incompatible: "<mod>|<other mod>" pairs the notice names;
// outdated: mods that need a newer UIXL
std::string uixl_script(const std::string& build_id, int errors, int conflicts,
                        const std::vector<std::string>& incompatible = {},
                        const std::vector<std::string>& outdated = {});

// ----- author -----
// author.cpp: tools for mod authors

// the .as files below source -> out_swf (one DoABC block), with FFDec; UIXL's runtime is known but left out
// runtime: the version of UIXL's runtime the mod needs; 0 = work it out (the result is written back)
bool compile_mod(const std::string& source, const std::string& ffdec, const std::string& out_swf, int& runtime,
                 std::string& error, std::string& ffdec_output, std::vector<std::string>& warnings);
struct NewHook {
    std::string out, mod;            // the mod folder, its name
    std::string file, cls, method;   // "hud", "red.game.witcher3.hud.Hud", "configUI"
    std::string kind = "after";
};
// writes src\mods\<pkg>\<Pkg>.as and uixl\<pkg>.yaml (or adds to them); abc/cls: the class in the game (not for add)
bool new_hook(const NewHook& h, const Abc* abc, int cls, std::vector<std::string>& written, std::string& note,
              std::string& error);

}  // namespace uixl
