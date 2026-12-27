// MyTM 模组与加载器体系：官方 FHL（FD 行为包 + FS 资源包）与自定义 .MH 加载器
#pragma once
#include <array>
#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace mytm {

enum class ModType { None = 0, FD = 1, FS = 2, Both = 3 };

struct ModInfo {
    std::string id;          // 文件名（不含后缀），用作唯一 id
    std::string name;        // 显示名称
    std::string desc;        // 显示介绍
    std::string version;
    ModType type = ModType::None;
    std::string fdRequires;    // FD 前置包 id（逗号分隔）
    std::string loadAfter;   // FS 加载关系（逗号分隔）
    std::string path;        // 完整文件路径
    std::map<std::string, std::string> fd;  // 行为键值
    std::map<std::string, std::string> fs;  // 资源键值
    bool valid = false;
    std::string error;
};

struct LoaderInfo {
    std::string id;
    std::string name;
    std::string desc;
    std::string version;
    std::string openness;    // low / medium / high
    bool independent = false; // true = 不依赖官方加载器查找模组
    bool official = false;   // 内置 FHL
    std::string path;
    std::map<std::string, std::string> config;
};

// 解析后的游戏生效规则（由原版 + 已启用模组按加载顺序叠加）
struct ActiveRules {
    std::map<std::string, float> mobSpeed;        // sheep/pig/cow/chicken
    std::map<std::string, float> mobSpawn;        // 生成权重倍率
    std::map<std::string, std::array<uint8_t, 3>> mobColor;
    float playerWalkAmp = 1.0f;
    float playerSpeed = 1.0f;
    float playerJump = 8.4f;
    float playerGravity = -26.0f;
    float mobSoundGain = 1.0f;
    std::string soundProfile = "default";         // default / soft / retro
    std::string menuTitle = "MYTM";
    std::string menuSubtitle = "MOUSTACHE STUDIO";
    std::string menuTheme = "gold";               // gold / teal / violet
    std::vector<std::pair<std::string, std::array<uint8_t, 3>>> newItems;
};

class ModManager {
public:
    static constexpr const char* kOfficialLoaderId = "FHL";
    static const std::string& dataDir();
    static const std::string& modsDir();
    static const std::string& loadersDir();
    static const std::string& savesDir();
    static std::string ensureDirs();

    void reload();                       // 重新扫描 .MY 与 .MH
    bool importMod(const std::string& path, std::string* err = nullptr);
    bool importLoader(const std::string& path, std::string* err = nullptr);
    bool removeMod(const std::string& id);
    bool removeLoader(const std::string& id);

    bool officialEnabled() const { return officialEnabled_; }
    void setOfficialEnabled(bool v) { officialEnabled_ = v; }
    // 实验性玩法：即使使用低开放度官方 FHL，也允许模组扩展键生效
    void setExperimental(bool v) { experimental_ = v; }
    bool experimental() const { return experimental_; }
    std::string activeLoaderId() const { return activeLoaderId_; }
    bool selectLoader(const std::string& id);
    const LoaderInfo* activeLoader() const;

    const std::vector<ModInfo>& mods() const { return mods_; }
    const std::vector<LoaderInfo>& loaders() const { return loaders_; }
    std::vector<ModInfo> availableMods() const;   // 官方关闭且无独立加载器时为空

    void setEnabled(const std::vector<std::string>& ids);
    bool isEnabled(const std::string& id) const;
    const std::vector<std::string>& enabled() const { return enabled_; }

    ActiveRules resolve() const;                  // 按依赖顺序聚合规则
    static bool parseMod(const std::string& path, ModInfo* out, std::string* err = nullptr);
    static bool parseLoader(const std::string& path, LoaderInfo* out, std::string* err = nullptr);
    static std::string extOf(const std::string& path);

    // 通过系统文件选择器导入（返回空表示取消）；桌面可用，移动端回退到内建列表
    static std::string systemPickFile(const std::string& ext);

private:
    bool officialEnabled_ = true;
    bool experimental_ = false;
    std::string activeLoaderId_ = kOfficialLoaderId;
    std::vector<ModInfo> mods_;
    std::vector<LoaderInfo> loaders_;
    std::vector<std::string> enabled_;
};

// 判断键是否在官方 FHL 白名单内（官方加载器限制多，只支持固定基础能力）
bool isOfficialKey(const std::string& section, const std::string& key);

}  // namespace mytm
