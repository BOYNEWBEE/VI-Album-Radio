// Access to VISE's native Game UI C ABI (vise_gameui_api_v1) from a native
// .asi plugin. The table is copied out of vise_core.dll; pictures and text keys
// created through it live in VISE's TxdStore / text-hook pools, which is what
// lets each album have its own cover texture and its own wheel label.
#pragma once

#include <vise/game_ui.hpp>

#include <cstdint>
#include <string>
#include <vector>

namespace viradio {

class ViseBridge {
public:
    // Loads the table from vise_core.dll. Returns false and fills `why` when
    // VISE's Game UI bridge is not available in this process.
    bool init(std::string& why);
    bool ready() const { return ready_; }

    vise_status_t text_key(const std::string& text, uint32_t& out_hash);
    vise_status_t text_key_release(uint32_t hash);
    vise_status_t picture_rgba(const std::string& name, uint32_t width, uint32_t height,
                               const uint8_t* rgba, size_t byte_len, uint64_t& out_key);
    vise_status_t picture_release(uint64_t key);
    const char* status_text() const;

    const vise_gameui_api_v1& table() const { return api_; }

private:
    template <typename Fn>
    bool has_field(size_t offset) const
    {
        return api_.size >= offset + sizeof(Fn);
    }

    vise_gameui_api_v1 api_{};
    bool ready_ = false;
};

} // namespace viradio
