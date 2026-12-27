// MyTM 存档读写实现（纯文本，跨端可读可改）
#include "core/save.h"
#include "mod/mod.h"
#include <algorithm>
#include <cctype>
#include <cstdio>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <sstream>

namespace fs = std::filesystem;
namespace mytm {

std::string SaveStore::dir() { return ModManager::savesDir(); }

std::string SaveStore::safeName(const std::string& name) {
    std::string s;
    for (char c : name) {
        if (std::isalnum((unsigned char)c) || c == '_' || c == '-' || c == '.' ||
            (unsigned char)c >= 0x80) s.push_back(c);
        else s.push_back('_');
    }
    if (s.empty()) s = "world";
    return s;
}

static std::string nowStr() {
    std::time_t t = std::time(nullptr);
    std::tm tm{};
#if defined(_WIN32)
    localtime_s(&tm, &t);
#else
    localtime_r(&t, &tm);
#endif
    char buf[64] = {};
    std::strftime(buf, sizeof(buf), "%Y-%m-%d %H:%M", &tm);
    return buf;
}

static std::vector<std::string> splitCsv(const std::string& s) {
    std::vector<std::string> out;
    std::stringstream ss(s);
    std::string tok;
    while (std::getline(ss, tok, ',')) {
        if (!tok.empty()) out.push_back(tok);
    }
    return out;
}

static std::string joinCsv(const std::vector<std::string>& v) {
    std::string s;
    for (size_t i = 0; i < v.size(); ++i) {
        if (i) s += ",";
        s += v[i];
    }
    return s;
}

bool SaveStore::create(const SaveInfo& info, std::string* err) {
    std::string name = safeName(info.name);
    std::string base = dir() + "/" + name;
    std::error_code ec;
    fs::create_directories(base, ec);
    if (ec) { if (err) *err = "无法创建存档目录"; return false; }
    SaveInfo s = info;
    s.name = name;
    if (s.created.empty()) s.created = nowStr();
    return save(s);
}

bool SaveStore::save(const SaveInfo& info) {
    std::string base = dir() + "/" + safeName(info.name);
    std::error_code ec;
    fs::create_directories(base, ec);
    std::ofstream f(base + "/save.ini");
    if (!f) return false;
    f << "name=" << safeName(info.name) << "\n"
      << "seed=" << info.seed << "\n"
      << "mode=" << (int)info.mode << "\n"
      << "difficulty=" << info.difficulty << "\n"
      << "mods=" << joinCsv(info.mods) << "\n"
      << "cheats=" << (info.cheats ? 1 : 0) << "\n"
      << "keepInventory=" << (info.keepInventory ? 1 : 0) << "\n"
      << "flyInCheats=" << (info.flyInCheats ? 1 : 0) << "\n"
      << "instaBreak=" << (info.instaBreak ? 1 : 0) << "\n"
      << "expMobs=" << (info.expMobs ? 1 : 0) << "\n"
      << "expStructures=" << (info.expStructures ? 1 : 0) << "\n"
      << "expVoice=" << (info.expVoice ? 1 : 0) << "\n"
      << "expLoader=" << (info.expLoader ? 1 : 0) << "\n"
      << "showCoords=" << (info.showCoords ? 1 : 0) << "\n"
      << "mobSpawn=" << (info.mobSpawn ? 1 : 0) << "\n"
      << "structureSpawn=" << (info.structureSpawn ? 1 : 0) << "\n"
      << "created=" << info.created << "\n"
      << "health=" << info.health << "\n"
      << "hunger=" << info.hunger << "\n"
      << "food=" << info.food << "\n"
      << "inventory=" << info.inventory << "\n";
    f.close();
    std::ofstream e(base + "/edits.txt");
    for (const auto& d : info.edits)
        e << d.x << "," << d.y << "," << d.z << "," << (int)d.block << "\n";
    return true;
}

bool SaveStore::load(const std::string& name, SaveInfo* out) {
    if (!out) return false;
    std::string base = dir() + "/" + safeName(name);
    std::ifstream f(base + "/save.ini");
    if (!f) return false;
    *out = SaveInfo();
    std::string line;
    while (std::getline(f, line)) {
        size_t eq = line.find('=');
        if (eq == std::string::npos) continue;
        std::string k = line.substr(0, eq), v = line.substr(eq + 1);
        if (k == "name") out->name = v;
        else if (k == "seed") out->seed = (unsigned)std::strtoul(v.c_str(), nullptr, 10);
        else if (k == "mode") out->mode = (std::atoi(v.c_str()) == 1) ? GameMode::Creative : GameMode::Survival;
        else if (k == "difficulty") out->difficulty = std::max(0, std::min(3, std::atoi(v.c_str())));
        else if (k == "mods") out->mods = splitCsv(v);
        else if (k == "cheats") out->cheats = std::atoi(v.c_str()) != 0;
        else if (k == "keepInventory") out->keepInventory = std::atoi(v.c_str()) != 0;
        else if (k == "flyInCheats") out->flyInCheats = std::atoi(v.c_str()) != 0;
        else if (k == "instaBreak") out->instaBreak = std::atoi(v.c_str()) != 0;
        else if (k == "expMobs") out->expMobs = std::atoi(v.c_str()) != 0;
        else if (k == "expStructures") out->expStructures = std::atoi(v.c_str()) != 0;
        else if (k == "expVoice") out->expVoice = std::atoi(v.c_str()) != 0;
        else if (k == "expLoader") out->expLoader = std::atoi(v.c_str()) != 0;
        else if (k == "showCoords") out->showCoords = std::atoi(v.c_str()) != 0;
        else if (k == "mobSpawn") out->mobSpawn = std::atoi(v.c_str()) != 0;
        else if (k == "structureSpawn") out->structureSpawn = std::atoi(v.c_str()) != 0;
        else if (k == "created") out->created = v;
        else if (k == "health") out->health = std::atoi(v.c_str());
        else if (k == "hunger") out->hunger = (float)std::atof(v.c_str());
        else if (k == "food") out->food = std::atoi(v.c_str());
        else if (k == "inventory") out->inventory = v;
    }
    std::ifstream e(base + "/edits.txt");
    while (std::getline(e, line)) {
        std::vector<std::string> p = splitCsv(line);
        if (p.size() < 4) continue;
        out->edits.push_back({std::atoi(p[0].c_str()), std::atoi(p[1].c_str()),
                              std::atoi(p[2].c_str()), (uint8_t)std::atoi(p[3].c_str())});
    }
    return true;
}

bool SaveStore::appendEdit(const std::string& name, const BlockDiff& d) {
    std::ofstream f(dir() + "/" + safeName(name) + "/edits.txt", std::ios::app);
    if (!f) return false;
    f << d.x << "," << d.y << "," << d.z << "," << (int)d.block << "\n";
    return true;
}

std::vector<SaveInfo> SaveStore::list() {
    std::vector<SaveInfo> out;
    std::error_code ec;
    for (auto& e : fs::directory_iterator(dir(), ec)) {
        if (!e.is_directory()) continue;
        SaveInfo s;
        if (load(e.path().filename().string(), &s)) out.push_back(s);
    }
    std::sort(out.begin(), out.end(), [](const SaveInfo& a, const SaveInfo& b) {
        return a.created > b.created;
    });
    return out;
}

bool SaveStore::remove(const std::string& name) {
    std::error_code ec;
    return fs::remove_all(dir() + "/" + safeName(name), ec) > 0;
}

}  // namespace mytm
