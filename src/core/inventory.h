// 通用物品栏：10 格快捷栏 + 27 格背包，支持堆叠、增删与存读
#pragma once
#include <algorithm>
#include <cstdlib>
#include <string>
#include <vector>
#include "core/items.h"

namespace mytm {

struct ItemSlot {
    int id = -1;      // -1 空；否则为物品 id
    int count = 0;
    bool empty() const { return id < 0 || count <= 0; }
    void clear() { id = -1; count = 0; }
};

struct Inventory {
    static constexpr int HOTBAR = 10, BAG = 27, SLOTS = HOTBAR + BAG;
    ItemSlot hotbar[HOTBAR];
    ItemSlot bag[BAG];
    int selected = 0;

    ItemSlot& slot(int i) { return i < HOTBAR ? hotbar[i] : bag[i - HOTBAR]; }
    const ItemSlot& slot(int i) const { return i < HOTBAR ? hotbar[i] : bag[i - HOTBAR]; }
    ItemSlot& selectedSlot() { return slot(selected); }
    const ItemSlot& selectedSlot() const { return slot(selected); }
    int selectedId() const { return selectedSlot().id; }

    int count(int id) const {
        int n = 0;
        for (int i = 0; i < SLOTS; ++i) {
            const ItemSlot& s = slot(i);
            if (!s.empty() && s.id == id) n += s.count;
        }
        return n;
    }

    // 放入物品：先堆叠到已有同类格，再占用空格（快捷栏优先，再背包）
    int add(int id, int n) {
        if (id < 0 || id >= ITEM_COUNT || n <= 0) return 0;
        int maxS = itemMaxStack(id), added = 0;
        for (int pass = 0; pass < 2; ++pass) {
            for (int i = 0; i < SLOTS && n > 0; ++i) {
                ItemSlot& s = slot(i);
                if (pass == 0) {
                    if (!s.empty() && s.id == id && s.count < maxS) {
                        int k = std::min(n, maxS - s.count);
                        s.count += k; n -= k; added += k;
                    }
                } else if (s.empty()) {
                    int k = std::min(n, maxS);
                    s.id = id; s.count = k; n -= k; added += k;
                }
            }
        }
        return added;
    }

    // 取出物品（先扣背包，再扣快捷栏）；数量不足返回 false 且不修改
    bool take(int id, int n) {
        if (n <= 0) return true;
        if (count(id) < n) return false;
        for (int pass = 0; pass < 2 && n > 0; ++pass) {
            for (int k = 0; k < SLOTS && n > 0; ++k) {
                int i = pass == 0 ? (SLOTS - 1 - k) : k;   // 先从背包尾部扣
                ItemSlot& s = slot(i);
                if (s.empty() || s.id != id) continue;
                int takeN = std::min(n, s.count);
                s.count -= takeN; n -= takeN;
                if (s.count <= 0) s.clear();
            }
        }
        return true;
    }

    void clear() {
        for (int i = 0; i < SLOTS; ++i) slot(i).clear();
        selected = 0;
    }

    // 存档序列化：37 个槽位 "id:count,..."（空槽 -1:0）
    std::string serialize() const {
        std::string out;
        for (int i = 0; i < SLOTS; ++i) {
            if (i) out += ",";
            const ItemSlot& s = slot(i);
            out += std::to_string(s.empty() ? -1 : s.id) + ":" + std::to_string(s.empty() ? 0 : s.count);
        }
        return out;
    }
    void deserialize(const std::string& str) {
        for (int i = 0; i < SLOTS; ++i) slot(i).clear();
        selected = 0;
        size_t pos = 0;
        int idx = 0;
        while (pos <= str.size() && idx < SLOTS) {
            size_t comma = str.find(',', pos);
            std::string part = str.substr(pos, comma == std::string::npos ? std::string::npos : comma - pos);
            size_t colon = part.find(':');
            if (colon != std::string::npos) {
                int id = std::atoi(part.substr(0, colon).c_str());
                int cnt = std::atoi(part.substr(colon + 1).c_str());
                if (id >= 0 && id < ITEM_COUNT && cnt > 0) {
                    ItemSlot& s = slot(idx);
                    s.id = id; s.count = std::min(cnt, itemMaxStack(id));
                }
            }
            ++idx;
            if (comma == std::string::npos) break;
            pos = comma + 1;
        }
    }
};

inline bool recipeCraftable(const Recipe& r, const Inventory& inv) {
    for (int i = 0; i < r.nIn; ++i)
        if (inv.count(r.in[i]) < r.inCount[i]) return false;
    return true;
}

// 执行合成：扣除全部材料并把产物放入背包
inline bool craftRecipe(const Recipe& r, Inventory& inv) {
    if (!recipeCraftable(r, inv)) return false;
    for (int i = 0; i < r.nIn; ++i) inv.take(r.in[i], r.inCount[i]);
    inv.add(r.out, r.outCount);
    return true;
}

}  // namespace mytm
