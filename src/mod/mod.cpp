// MyTM 模组与加载器实现
#include "mod/mod.h"
#if defined(MYTM_GLES) && defined(__APPLE__)
#include "platform/ios_glfw_shim.h"
#endif
#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <functional>
#include <sstream>

#ifdef _WIN32
#include <windows.h>
#include <commdlg.h>
#else
#include <sys/stat.h>
#endif

namespace fs = std::filesystem;
namespace mytm {
namespace {

std::string trim(const std::string& s) {
    size_t a = s.find_first_not_of(" \t\r\n");
    size_t b = s.find_last_not_of(" \t\r\n");
    return a == std::string::npos ? "" : s.substr(a, b - a + 1);
}

std::string upper(std::string s) {
    for (char& c : s) c = (char)std::toupper((unsigned char)c);
    return s;
}

std::string lower(std::string s) {
    for (char& c : s) c = (char)std::tolower((unsigned char)c);
    return s;
}

using KV = std::map<std::string, std::string>;
bool readIni(const std::string& path, std::map<std::string, KV>& sec, std::string* err) {
    std::ifstream f(path);
    if (!f) { if (err) *err = "无法打开模组文件"; return false; }
    std::string line, cur;
    int lineno = 0;
    while (std::getline(f, line)) {
        ++lineno;
        line = trim(line);
        if (line.empty() || line[0] == '#' || line[0] == ';') continue;
        if (line.front() == '[' && line.back() == ']') {
            cur = upper(trim(line.substr(1, line.size() - 2)));
            sec[cur];
            continue;
        }
        size_t eq = line.find('=');
        if (eq == std::string::npos) {
            if (err) *err = "第 " + std::to_string(lineno) + " 行缺少 '='";
            return false;
        }
        std::string k = trim(line.substr(0, eq));
        std::string v = trim(line.substr(eq + 1));
        if (cur.empty()) cur = "META";
        sec[cur][k] = v;
    }
    return !sec.empty();
}

std::string get(const std::map<std::string, KV>& sec, const std::string& s, const std::string& k) {
    auto it = sec.find(s);
    if (it == sec.end()) return "";
    auto kv = it->second.find(k);
    return kv == it->second.end() ? "" : kv->second;
}

std::vector<std::string> listIds(const std::string& val) {
    std::vector<std::string> out;
    std::stringstream ss(val);
    std::string tok;
    while (std::getline(ss, tok, ',')) {
        tok = trim(tok);
        if (!tok.empty()) out.push_back(tok);
    }
    return out;
}

std::array<uint8_t, 3> parseColor(const std::string& s, std::array<uint8_t, 3> def) {
    std::vector<std::string> p = listIds(s);
    if (p.size() < 3) return def;
    auto c = [](const std::string& v) -> uint8_t {
        int n = std::atoi(v.c_str());
        return (uint8_t)std::max(0, std::min(255, n));
    };
    return {c(p[0]), c(p[1]), c(p[2])};
}

float parseNum(const std::string& s, float def) {
    if (s.empty()) return def;
    char* end = nullptr;
    float v = std::strtof(s.c_str(), &end);
    return end == s.c_str() ? def : v;
}

bool copyFile(const std::string& src, const std::string& dst) {
    std::ifstream in(src, std::ios::binary);
    if (!in) return false;
    std::ofstream out(dst, std::ios::binary);
    if (!out) return false;
    out << in.rdbuf();
    return out.good();
}

std::string dataPath(const char* sub) {
    static const std::string root = [] {
        const char* env = std::getenv("MYTM_HOME");
        return env && *env ? std::string(env) : std::string("mytm_data");
    }();
    std::string p = root + "/" + sub;
    std::error_code ec;
    fs::create_directories(p, ec);
    return p;
}

}  // namespace

const std::string& ModManager::dataDir() { static const std::string s = dataPath(""); return s; }
const std::string& ModManager::modsDir() { static const std::string s = dataPath("mods"); return s; }
const std::string& ModManager::loadersDir() { static const std::string s = dataPath("loaders"); return s; }
const std::string& ModManager::savesDir() { static const std::string s = dataPath("saves"); return s; }

std::string ModManager::ensureDirs() {
    dataPath("mods");
    dataPath("loaders");
    dataPath("saves");
    dataPath("config");
    dataPath("inbox");
    return dataPath("");
}

std::string ModManager::extOf(const std::string& path) {
    std::string e = fs::path(path).extension().string();
    return upper(e);
}

bool isOfficialKey(const std::string& section, const std::string& key) {
    if (section == "FD") {
        static const char* keys[] = {
            "mob.sheep.speed", "mob.pig.speed", "mob.cow.speed", "mob.chicken.speed",
            "mob.sheep.spawn", "mob.pig.spawn", "mob.cow.spawn", "mob.chicken.spawn",
            "player.walk.amp", "player.speed", "player.jump", "player.gravity",
            "mob.sound.gain",
        };
        for (const char* k : keys) if (key == k) return true;
        return false;
    }
    if (section == "FS") {
        if (key.rfind("texture.mob.", 0) == 0) return true;
        if (key.rfind("item.", 0) == 0) return true;
        if (key == "sound.profile") return true;
        return false;
    }
    return false;
}

bool ModManager::parseMod(const std::string& path, ModInfo* out, std::string* err) {
    if (!out) return false;
    *out = ModInfo();
    if (upper(fs::path(path).extension().string()) != ".MY") {
        if (err) *err = "后缀必须是 .MY";
        return false;
    }
    std::map<std::string, KV> sec;
    if (!readIni(path, sec, err)) return false;
    out->name = get(sec, "META", "name");
    out->desc = get(sec, "META", "desc");
    out->version = get(sec, "META", "version");
    out->fdRequires = get(sec, "META", "requires");
    out->loadAfter = get(sec, "META", "load_after");
    std::string t = upper(get(sec, "META", "type"));
    if (t == "FD") out->type = ModType::FD;
    else if (t == "FS") out->type = ModType::FS;
    else if (t == "FD+FS" || t == "FS+FD" || t == "BOTH") out->type = ModType::Both;
    else {
        bool hasFd = sec.count("FD") && !sec["FD"].empty();
        bool hasFs = sec.count("FS") && !sec["FS"].empty();
        out->type = hasFd && hasFs ? ModType::Both : (hasFd ? ModType::FD : (hasFs ? ModType::FS : ModType::None));
    }
    if (out->name.empty()) out->name = fs::path(path).stem().string();
    out->id = upper(fs::path(path).stem().string());
    out->path = path;
    auto it = sec.find("FD");
    if (it != sec.end()) out->fd = it->second;
    it = sec.find("FS");
    if (it != sec.end()) out->fs = it->second;
    out->valid = out->type != ModType::None;
    if (!out->valid && err) *err = "模组缺少 [FD] 或 [FS] 内容";
    return out->valid;
}

bool ModManager::parseLoader(const std::string& path, LoaderInfo* out, std::string* err) {
    if (!out) return false;
    *out = LoaderInfo();
    if (upper(fs::path(path).extension().string()) != ".MH") {
        if (err) *err = "加载器后缀必须是 .MH";
        return false;
    }
    std::map<std::string, KV> sec;
    if (!readIni(path, sec, err)) return false;
    out->name = get(sec, "META", "name");
    out->desc = get(sec, "META", "desc");
    out->version = get(sec, "META", "version");
    out->openness = lower(get(sec, "META", "openness"));
    if (out->openness.empty()) out->openness = "medium";
    out->independent = lower(get(sec, "META", "independent")) == "1" ||
                       lower(get(sec, "META", "independent")) == "true";
    if (out->name.empty()) out->name = fs::path(path).stem().string();
    out->id = upper(fs::path(path).stem().string());
    out->path = path;
    auto it = sec.find("CONFIG");
    if (it != sec.end()) out->config = it->second;
    return true;
}

void ModManager::reload() {
    ensureDirs();
    mods_.clear();
    loaders_.clear();
    LoaderInfo fhl;
    fhl.id = kOfficialLoaderId;
    fhl.name = "FHL 官方加载器";
    fhl.desc = "限制较多，仅加载固定基础能力：FD 行为包与 FS 资源包";
    fhl.version = "1.0";
    fhl.openness = "low";
    fhl.official = true;
    loaders_.push_back(fhl);

    std::vector<fs::path> mfiles, lfiles;
    for (auto& e : fs::directory_iterator(modsDir())) {
        if (e.is_regular_file() && upper(e.path().extension().string()) == ".MY") mfiles.push_back(e.path());
    }
    for (auto& e : fs::directory_iterator(loadersDir())) {
        if (e.is_regular_file() && upper(e.path().extension().string()) == ".MH") lfiles.push_back(e.path());
    }
    std::sort(mfiles.begin(), mfiles.end());
    std::sort(lfiles.begin(), lfiles.end());
    for (const auto& p : mfiles) {
        ModInfo m;
        if (parseMod(p.string(), &m)) mods_.push_back(m);
    }
    for (const auto& p : lfiles) {
        LoaderInfo l;
        if (parseLoader(p.string(), &l)) loaders_.push_back(l);
    }
    std::vector<std::string> keep;
    for (const auto& id : enabled_) {
        for (const auto& m : mods_) if (m.id == id) { keep.push_back(id); break; }
    }
    enabled_ = keep;
    if (activeLoaderId_ != kOfficialLoaderId) {
        bool found = false;
        for (const auto& l : loaders_) if (l.id == activeLoaderId_) found = true;
        if (!found) activeLoaderId_ = kOfficialLoaderId;
    }
}

bool ModManager::importMod(const std::string& path, std::string* err) {
    ModInfo m;
    if (!parseMod(path, &m, err)) return false;
    std::string dst = std::string(modsDir()) + "/" + m.id + ".MY";
    if (!copyFile(path, dst)) { if (err) *err = "复制模组文件失败"; return false; }
    reload();
    return true;
}

bool ModManager::importLoader(const std::string& path, std::string* err) {
    LoaderInfo l;
    if (!parseLoader(path, &l, err)) return false;
    std::string dst = std::string(loadersDir()) + "/" + l.id + ".MH";
    if (!copyFile(path, dst)) { if (err) *err = "复制加载器文件失败"; return false; }
    reload();
    return true;
}

bool ModManager::removeMod(const std::string& id) {
    std::string dst = std::string(modsDir()) + "/" + id + ".MY";
    std::error_code ec;
    bool ok = fs::remove(dst, ec);
    reload();
    return ok;
}

bool ModManager::removeLoader(const std::string& id) {
    if (id == kOfficialLoaderId) return false;
    std::string dst = std::string(loadersDir()) + "/" + id + ".MH";
    std::error_code ec;
    bool ok = fs::remove(dst, ec);
    reload();
    return ok;
}

bool ModManager::selectLoader(const std::string& id) {
    for (const auto& l : loaders_) if (l.id == id) { activeLoaderId_ = id; return true; }
    return false;
}

const LoaderInfo* ModManager::activeLoader() const {
    for (const auto& l : loaders_) if (l.id == activeLoaderId_) return &l;
    return nullptr;
}

std::vector<ModInfo> ModManager::availableMods() const {
    const LoaderInfo* l = activeLoader();
    if (!officialEnabled_ && (!l || !l->independent)) return {};
    return mods_;
}

void ModManager::setEnabled(const std::vector<std::string>& ids) {
    auto avail = availableMods();
    enabled_.clear();
    for (const auto& id : ids) {
        for (const auto& m : avail) if (m.id == id) { enabled_.push_back(id); break; }
    }
}

bool ModManager::isEnabled(const std::string& id) const {
    return std::find(enabled_.begin(), enabled_.end(), id) != enabled_.end();
}

ActiveRules ModManager::resolve() const {
    ActiveRules r;
    auto avail = availableMods();
    std::map<std::string, ModInfo> byId;
    for (const auto& m : avail) byId[m.id] = m;

    // 拓扑排序：前置包（requires）与加载关系（load_after）先于本模组
    std::vector<std::string> order, visit;
    std::map<std::string, int> state;
    std::function<void(const std::string&)> dfs = [&](const std::string& id) {
        if (state[id] != 0) return;
        state[id] = 1;
        auto it = byId.find(id);
        if (it == byId.end()) { state[id] = 2; return; }
        for (const auto& dep : listIds(it->second.fdRequires))
            if (byId.count(dep) && std::find(enabled_.begin(), enabled_.end(), dep) != enabled_.end()) dfs(dep);
        for (const auto& dep : listIds(it->second.loadAfter))
            if (byId.count(dep) && std::find(enabled_.begin(), enabled_.end(), dep) != enabled_.end()) dfs(dep);
        state[id] = 2;
        order.push_back(id);
    };
    for (const auto& id : enabled_) dfs(id);

    const LoaderInfo* loader = activeLoader();
    bool high = loader && loader->openness == "high";
    bool medium = loader && (loader->openness == "high" || loader->openness == "medium");

    auto allowed = [&](const std::string& section, const std::string& key) {
        if (experimental_) return true;   // 实验性玩法开启：放开全部模组扩展键
        if (officialEnabled_ && (!loader || loader->official)) return isOfficialKey(section, key);
        if (section == "CONFIG") return high || medium;
        if (isOfficialKey(section, key)) return true;
        return high;   // 高开放度加载器允许扩展键
    };

    // 自定义加载器自身 CONFIG（开放度决定可修改范围）
    if (loader && !loader->official) {
        for (const auto& kv : loader->config) {
            if (!allowed("CONFIG", kv.first)) continue;
            if (kv.first == "menu.title") r.menuTitle = kv.second;
            else if (kv.first == "menu.subtitle") r.menuSubtitle = kv.second;
            else if (kv.first == "menu.theme") r.menuTheme = kv.second;
            else if (kv.first == "player.speed" && high) r.playerSpeed = parseNum(kv.second, r.playerSpeed);
            else if (kv.first == "player.gravity" && high) r.playerGravity = parseNum(kv.second, r.playerGravity);
            else if (kv.first == "menu.subtitle" && medium) r.menuSubtitle = kv.second;
        }
    }

    for (const auto& id : order) {
        const ModInfo& m = byId[id];
        if ((int)m.type & (int)ModType::FD) {
            for (const auto& kv : m.fd) {
                if (!allowed("FD", kv.first)) continue;
                float v = parseNum(kv.second, 0.0f);
                if (kv.first == "player.walk.amp") r.playerWalkAmp = v;
                else if (kv.first == "player.speed") r.playerSpeed = v;
                else if (kv.first == "player.jump") r.playerJump = v;
                else if (kv.first == "player.gravity") r.playerGravity = v;
                else if (kv.first == "mob.sound.gain") r.mobSoundGain = v;
                else {
                    size_t dot = kv.first.rfind('.');
                    if (dot == std::string::npos) continue;
                    std::string sp = kv.first.substr(0, dot);
                    std::string fld = kv.first.substr(dot + 1);
                    // 模组键用物种英文名（mob.sheep.speed），运行期按物种中文名查表
                    std::string spName = sp;
                    if (sp.rfind("mob.", 0) == 0) {
                        std::string en = sp.substr(4);
                        spName = en;
                        if (en == "sheep") spName = "羊";
                        else if (en == "pig") spName = "猪";
                        else if (en == "cow") spName = "牛";
                        else if (en == "chicken") spName = "鸡";
                    }
                    if (fld == "speed") r.mobSpeed[spName] = v;
                    else if (fld == "spawn") r.mobSpawn[spName] = v;
                }
            }
        }
        if ((int)m.type & (int)ModType::FS) {
            for (const auto& kv : m.fs) {
                if (!allowed("FS", kv.first)) continue;
                if (kv.first.rfind("texture.mob.", 0) == 0) {
                    std::string sp = kv.first.substr(12);
                    r.mobColor[sp] = parseColor(kv.second, {240, 188, 178});
                } else if (kv.first == "sound.profile") {
                    r.soundProfile = kv.second;
                } else if (kv.first.rfind("item.", 0) == 0) {
                    std::string name = kv.first.substr(5);
                    std::vector<std::string> parts = listIds(kv.second);
                    std::array<uint8_t, 3> col = parts.size() >= 2 ? parseColor(parts[1], {200, 200, 200})
                                                                   : std::array<uint8_t, 3>{200, 200, 200};
                    std::string label = parts.empty() ? name : parts[0];
                    r.newItems.push_back({label, col});
                }
            }
        }
    }
    return r;
}

std::string ModManager::systemPickFile(const std::string& ext) {
    if (std::getenv("MYTM_NO_DIALOG")) return "";
    std::string e = upper(ext);
    if (!e.empty() && e.front() != '.') e = "." + e;
    std::string out;
#if defined(MYTM_GLES) && defined(__APPLE__)
    // iOS：系统文件选择器（UIDocumentPicker），选中文件复制到 inbox 后返回路径
    out = iosPickFile(e);
#elif defined(__linux__)
    std::string cmd = "zenity --file-selection --title='MyTM 导入' --file-filter='*" + e + "' 2>/dev/null";
    FILE* f = popen(cmd.c_str(), "r");
    if (f) {
        char buf[1024];
        if (fgets(buf, sizeof(buf), f)) out = trim(buf);
        pclose(f);
    }
#elif defined(__APPLE__)
    std::string cmd = "osascript -e 'choose file with prompt \"MyTM 导入\" of type {\"" + e + "\"}' 2>/dev/null";
    FILE* f = popen(cmd.c_str(), "r");
    if (f) {
        char buf[1024];
        if (fgets(buf, sizeof(buf), f)) out = trim(buf);
        pclose(f);
    }
#elif defined(_WIN32)
    char buf[MAX_PATH] = {};
    OPENFILENAME ofn{};
    ofn.lStructSize = sizeof(ofn);
    std::string filter = "MyTM\0*" + e + "\0\0";
    ofn.lpstrFilter = filter.c_str();
    ofn.lpstrFile = buf;
    ofn.nMaxFile = MAX_PATH;
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST;
    if (GetOpenFileNameA(&ofn)) out = buf;
#endif
    return out;
}

}  // namespace mytm
