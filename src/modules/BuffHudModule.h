#pragma once

#include <unordered_map>

namespace citlali::mod
{
// 玩家 Buff / 护盾 HUD（暂停开发，默认关闭，不提供开关）：
// 克隆游戏原生文本节点，显示在玩家血条下方。实现保留，后续再评估。
class BuffHudModule
{
public:
    explicit BuffHudModule(ModuleState& state) : state_(state) {}

    void init();
    void tick();
    ModuleState& state();

private:
    static void __fastcall on_buff_info_refresh(void* self, int entity_id, int flag);
    static void __fastcall on_buff_info_init(void* self, void* target);
    static void __fastcall on_buff_icon_init2(void* self, void* data, int a, int b);
    static void __fastcall on_buff_icon_init3(void* self, void* data, int a, int b, int c);

    void reset_overlay();
    void update_overlay(const std::string& text);
    void ensure_overlay();
    bool read_property(void* pd, const char* name, float& value);
    int property_key(const char* name);
    void build_text(std::string& out);

    ModuleState& state_;
    void* refresh_trampoline_ = nullptr;
    void* init_trampoline_ = nullptr;
    void* init2_trampoline_ = nullptr;
    void* init3_trampoline_ = nullptr;

    void* overlay_text_ = nullptr;
    void* overlay_transform_ = nullptr;
    void* overlay_parent_ = nullptr;
    std::string last_text_;

    std::unordered_map<std::string, int> property_keys_;
    std::unordered_map<std::string, ULONGLONG> starts_;

    bool ready_ = false;

    static BuffHudModule* self_;
};
}
