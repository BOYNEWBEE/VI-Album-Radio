#include "vise_bridge.hpp"

#include <algorithm>
#include <cstddef>
#include <cstring>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace viradio {

namespace {

using GetGameUiApiFn = int(VISE_CALL*)(void*, uint32_t);

} // namespace

bool ViseBridge::init(std::string& why)
{
    ready_ = false;
    api_ = {};
#ifdef _WIN32
    HMODULE core = GetModuleHandleW(L"vise_core.dll");
    if (!core) {
        why = "vise_core.dll is not loaded in this process";
        return false;
    }
    const auto get_api = reinterpret_cast<GetGameUiApiFn>(
        reinterpret_cast<void*>(GetProcAddress(core, "vise_core_get_gameui_api")));
    if (!get_api) {
        why = "vise_core_get_gameui_api is missing (VISE core is too old for the Game UI bridge)";
        return false;
    }
    vise_gameui_api_v1 table{};
    if (!get_api(&table, sizeof(table))) {
        why = "VISE core has not published its Game UI table for this build yet";
        return false;
    }
    const size_t needed = std::max(
        offsetof(vise_gameui_api_v1, picture_release) + sizeof(table.picture_release),
        std::max(offsetof(vise_gameui_api_v1, picture_rgba) + sizeof(table.picture_rgba),
                 offsetof(vise_gameui_api_v1, text_key) + sizeof(table.text_key)));
    if (table.size < needed || table.size > sizeof(table) ||
        table.version != VISE_GAMEUI_API_VERSION) {
        why = "VISE Game UI table is a different version";
        return false;
    }
    if (!table.available) {
        why = "VISE Game UI bridge reports no verified surface for this game build";
        return false;
    }
    if (!table.text_key || !table.text_key_release || !table.picture_rgba || !table.picture_release) {
        why = "VISE Game UI table is missing text/picture entry points";
        return false;
    }
    api_ = table;
    ready_ = true;
    return true;
#else
    why = "VISE Game UI bridge requires Windows";
    return false;
#endif
}

vise_status_t ViseBridge::text_key(const std::string& text, uint32_t& out_hash)
{
    out_hash = 0;
    if (!ready_ || !has_field<decltype(api_.text_key)>(offsetof(vise_gameui_api_v1, text_key)) ||
        !api_.text_key)
        return VISE_ERR_NOT_SUPPORTED;
    return api_.text_key(api_.ctx, text.c_str(), &out_hash);
}

vise_status_t ViseBridge::text_key_release(uint32_t hash)
{
    if (hash == 0 || !ready_ ||
        !has_field<decltype(api_.text_key_release)>(offsetof(vise_gameui_api_v1, text_key_release)) ||
        !api_.text_key_release)
        return VISE_ERR_NOT_SUPPORTED;
    return api_.text_key_release(api_.ctx, hash);
}

vise_status_t ViseBridge::picture_rgba(const std::string& name, uint32_t width, uint32_t height,
                                       const uint8_t* rgba, size_t byte_len, uint64_t& out_key)
{
    out_key = 0;
    if (!ready_ ||
        !has_field<decltype(api_.picture_rgba)>(offsetof(vise_gameui_api_v1, picture_rgba)) ||
        !api_.picture_rgba)
        return VISE_ERR_NOT_SUPPORTED;
    return api_.picture_rgba(api_.ctx, name.c_str(), width, height, rgba, byte_len, &out_key);
}

vise_status_t ViseBridge::picture_release(uint64_t key)
{
    if (key == 0 || !ready_ ||
        !has_field<decltype(api_.picture_release)>(offsetof(vise_gameui_api_v1, picture_release)) ||
        !api_.picture_release)
        return VISE_ERR_NOT_SUPPORTED;
    return api_.picture_release(api_.ctx, key);
}

const char* ViseBridge::status_text() const
{
    if (!ready_ || !api_.status)
        return "unavailable";
    const char* text = nullptr;
    if (api_.status(api_.ctx, &text) != VISE_OK || !text)
        return "unknown";
    return text;
}

} // namespace viradio
