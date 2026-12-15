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
    std::vector<std::pair<std::string, std::vector<Found>>> of_mods;
    if (!mods_dir.empty())
        for (auto& m : mod_order(mods_dir, read_mods_settings(settings))) of_mods.emplace_back(m, mod_bundles(mods_dir + "\\" + m));
    std::vector<Found> of_game = scan_files(game + "\\content", ".bundle", true);
    auto dlc = scan_files(game + "\\dlc", ".bundle", true);
    of_game.insert(of_game.end(), dlc.begin(), dlc.end());
    load(of_mods, std::move(of_game), build_threads());
}

void UiIndex::load(const std::vector<std::pair<std::string, std::vector<Found>>>& of_mods, std::vector<Found> of_game, unsigned threads) {
    files.clear();
    mods.clear();
    // the bundles in the order they count: the mods, winner first, then the game: r4gui first, it holds the UI (blob
    // has copies of some loading screens)
    std::vector<std::pair<std::string, std::string>> bundles;   // (mod, path)
    for (auto it = of_mods.rbegin(); it != of_mods.rend(); ++it) {
        mods.push_back(it->first);
        for (auto& b : it->second) bundles.emplace_back(it->first, b.path);
    }
    std::stable_sort(of_game.begin(), of_game.end(), [](const Found& a, const Found& b) {
        return ends_with(lower(a.path), "\\r4gui.bundle") > ends_with(lower(b.path), "\\r4gui.bundle");
    });
    for (auto& b : of_game) bundles.emplace_back("", b.path);
    std::vector<std::vector<BundleEntry>> ui(bundles.size());   // the UI files of each
    parallel_for(bundles.size(), [&](size_t i) {
        for (auto& e : bundle_entries(bundles[i].second))
            if (ends_with(lower(e.name), ".redswf")) ui[i].push_back(std::move(e));
    }, threads);
    for (size_t i = 0; i < bundles.size(); i++) {
        const std::string& mod = bundles[i].first;
        for (auto& e : ui[i]) {
            UiFile& f = files[lower(e.name)];
            // within one source the first bundle wins (the game has the same files in blob and r4gui)
            if (!f.sources.empty() && f.sources.back().mod == mod) continue;
            if (f.sources.empty()) f.depot = e.name;
            f.sources.push_back({mod, e});
        }
    }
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
