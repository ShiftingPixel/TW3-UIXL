// The UI files the game reads: <game>\content\**.bundle, <game>\dlc\**.bundle, and the bundles in each mod's content
// folder (<Mods>\<mod>\content\*.bundle), in load order (modlist.cpp).
#include "uixl.hpp"

#include <algorithm>

namespace uixl {

std::string UiFile::name() const {
    std::string n = depot.substr(depot.find_last_of('\\') + 1);
    size_t dot = n.rfind('.');
    return lower(dot == std::string::npos ? n : n.substr(0, dot));
}

void UiIndex::load(const std::string& game, const std::string& mods_dir, const std::string& settings) {
    files.clear();
    mods.clear();
    auto add = [&](const std::string& mod, const std::string& bundle) {
        for (auto& e : bundle_entries(bundle)) {
            if (!ends_with(lower(e.name), ".redswf")) continue;
            UiFile& f = files[lower(e.name)];
            // within one source the first bundle wins (the game has the same files in blob and r4gui)
            if (!f.sources.empty() && f.sources.back().mod == mod) continue;
            if (f.sources.empty()) f.depot = e.name;
            f.sources.push_back({mod, e});
        }
    };
    if (!mods_dir.empty()) {
        std::vector<std::string> order = mod_order(mods_dir, read_mods_settings(settings));
        std::reverse(order.begin(), order.end());   // winner first
        mods = order;
        for (auto& m : order)
            for (auto& b : scan_files(mods_dir + "\\" + m + "\\content", ".bundle", false)) add(m, b.path);
    }
    // the game: r4gui first, it holds the UI (blob has copies of some loading screens)
    std::vector<Found> bundles = scan_files(game + "\\content", ".bundle", true);
    auto dlc = scan_files(game + "\\dlc", ".bundle", true);
    bundles.insert(bundles.end(), dlc.begin(), dlc.end());
    std::stable_sort(bundles.begin(), bundles.end(), [](const Found& a, const Found& b) {
        return ends_with(lower(a.path), "\\r4gui.bundle") > ends_with(lower(b.path), "\\r4gui.bundle");
    });
    for (auto& b : bundles) add("", b.path);
    for (auto& kv : files) kv.second.depot = kv.second.sources.front().entry.name;
}

const UiFile* UiIndex::find(const std::string& name, std::string& error) const {
    std::string n = lower(name);
    std::replace(n.begin(), n.end(), '/', '\\');
    auto it = files.find(n);
    if (it != files.end()) return &it->second;
    if (!ends_with(n, ".redswf")) n += ".redswf";
    std::vector<const UiFile*> hits;
    for (auto& kv : files)
        if (kv.first == n || ends_with(kv.first, "\\" + n)) hits.push_back(&kv.second);
    if (hits.size() == 1) return hits[0];
    if (hits.empty()) {
        // suggest names that contain the text
        std::string stem = n.substr(0, n.size() - 7), near;
        for (auto& kv : files)
            if (kv.second.name().find(stem) != std::string::npos) near += (near.empty() ? "" : ", ") + kv.second.name();
        error = "no UI file " + name + (near.empty() ? "" : " (similar: " + near + ")");
    } else {
        error = name + " is not unique:";
        for (auto* h : hits) error += " " + h->depot;
    }
    return nullptr;
}

bool ui_read_abcs(const BundleEntry& e, std::vector<Abc>& out, std::string& error) {
    out.clear();
    Bytes data;
    if (!bundle_read(e, data)) { error = "cannot read " + e.name + " from " + e.bundle; return false; }
    RedSwf r;
    SwfFile s;
    Swf w;
    if (!r.read(data, error) || !swf_unpack(r.swf(), s, error) || !swf_parse(s.body, w, error)) return false;
    for (auto& t : w.tags) {
        DoAbc d;
        if (!swf_doabc(t, d)) continue;
        Abc a;
        if (!a.read(d.abc, error)) return false;
        out.push_back(std::move(a));
    }
    return true;
}

}  // namespace uixl
