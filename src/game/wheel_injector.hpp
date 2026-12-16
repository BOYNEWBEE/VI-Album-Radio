// Multi-album radio wheel injection, written against the known GTA VI 1.0.2.1
// radio manager layout. The algorithm is pure memory-model code (IMemory), so
// the same implementation is unit-tested offline with a fake manager.
//
// Strategy (matches the single-station approach public GTA6-FM / GTA6 Custom
// Radio research proved on 1.0.2.1, extended to N albums):
//   * every album gets its own cloned station object and its own asset copy
//     with a unique station hash (so labels/logos/state can never be shared);
//   * the clones are inserted immediately after the last stock wheel station,
//     shifting the off-wheel stock stations up, so stock order is untouched;
//   * every album gets its own 0x18-byte wheel UI record with its own label
//     hash and its own 64-bit logo key;
//   * anything unexpected is refused before any write, and a failed write is
//     rolled back.
#pragma once

#include "memory.hpp"
#include "radio_layout.hpp"

#include <cstdint>
#include <string>
#include <vector>

namespace viradio::game {

enum class InjectStatus {
    ok,
    not_ready,          // game radio manager not created/readable yet
    layout_mismatch,    // unexpected build/layout/state; nothing written
    unsupported,        // feature not possible in the current state
    out_of_memory,
    capacity,           // more albums than the v0.1 safe limit
    write_failed,       // a write/verification failed (rolled back when possible)
    stale               // album set changed while already injected; restart needed
};

const char* inject_status_name(InjectStatus status);

struct WheelAlbumEntry {
    std::string album_id;     // stable folder identity
    uint32_t station_hash = 0;
    uint32_t label_hash = 0;
    uint64_t logo_key = 0;    // 64-bit asset/picture key (0 = hidden donor fallback)
    uint32_t texture_hash = 0; // texture inside the VISE picture dictionary
};

struct InjectOutcome {
    InjectStatus status = InjectStatus::not_ready;
    std::string detail;
    size_t albums = 0;
};

class WheelInjector {
public:
    explicit WheelInjector(IMemory& memory, size_t max_albums = kMaxAlbums);
    ~WheelInjector();
    WheelInjector(const WheelInjector&) = delete;
    WheelInjector& operator=(const WheelInjector&) = delete;

    // Reads the radio manager pointer and validates the layout. Safe to call
    // repeatedly until the game has created its radio manager.
    bool attach(uint64_t image_base, std::string* detail = nullptr);
    bool attached() const { return attached_; }

    // Injects exactly this set of albums. Idempotent for an identical set.
    // Returns stale without writing when a different set was already injected.
    InjectOutcome ensure(const std::vector<WheelAlbumEntry>& entries);

    // Removes our stations/UI records and restores the original wheel state.
    // Refuses (returns false) if the game changed the state in the meantime.
    bool restore(std::string& detail);

    bool applied() const { return applied_; }
    size_t injected_count() const { return clones_.size(); }
    const std::vector<WheelAlbumEntry>& entries() const { return applied_entries_; }
    uint64_t radio_object() const { return radio_; }

    uint32_t station_hash_for(size_t index) const;
    uint64_t station_pointer_for(size_t index) const;
    int find_album_by_station_hash(uint32_t hash) const;
    // Index into the injected entries when the currently tuned station is one
    // of ours, else -1.
    int current_injected_index() const;
    uint64_t current_station_pointer() const;

    // Last failure reason (attach/ensure/restore).
    const std::string& last_error() const { return last_error_; }

private:
    struct Clone {
        uint64_t block = 0;
        uint64_t station = 0;
        uint32_t station_hash = 0;
        uint32_t label_hash = 0;
        uint64_t logo_key = 0; // resolved logo value written to the UI record
        uint32_t texture_hash = 0;
    };

    bool read_u16(uint64_t address, uint16_t& out) const;
    bool read_u32(uint64_t address, uint32_t& out) const;
    bool read_u64(uint64_t address, uint64_t& out) const;
    bool write_u16(uint64_t address, uint16_t value);
    bool write_u32(uint64_t address, uint32_t value);
    bool write_u64(uint64_t address, uint64_t value);
    bool read_manager_state();
    bool validate_layout(std::string& detail) const;
    bool validate_template(uint64_t current, std::vector<uint8_t>& station_out,
                           std::vector<uint8_t>& asset_out, size_t& asset_len_out,
                           uint64_t& template_address_out, std::string& detail) const;
    bool build_clone(const std::vector<uint8_t>& tpl_station,
                     const std::vector<uint8_t>& tpl_asset, size_t asset_len,
                     uint64_t template_address, uint32_t station_hash,
                     uint64_t& block_out, std::string& detail);
    bool rollback_locked();

    IMemory& memory_;
    size_t max_albums_ = kMaxAlbums;

    bool attached_ = false;
    uint64_t image_base_ = 0;
    uint64_t radio_ = 0;

    // Snapshot of the manager fields at attach time.
    uint64_t ui_table_ = 0;
    uint16_t ui_count_ = 0;
    uint16_t ui_capacity_ = 0;
    uint32_t station_count_ = 0;
    uint32_t wheel_count_ = 0;
    uint64_t current_station_ = 0;
    std::vector<uint64_t> station_list_;

    // Original state saved at injection time (for restore).
    uint32_t orig_station_count_ = 0;
    uint32_t orig_wheel_count_ = 0;
    uint8_t orig_change_flag_ = 0;
    uint64_t orig_ui_table_ = 0;
    uint16_t orig_ui_count_ = 0;
    uint16_t orig_ui_capacity_ = 0;
    std::vector<uint64_t> orig_list_;

    // Post-injection UI state (for restore validation).
    uint64_t post_ui_table_ = 0;
    uint16_t post_ui_count_ = 0;
    bool ui_table_moved_ = false;

    bool applied_ = false;
    std::vector<Clone> clones_;
    std::vector<WheelAlbumEntry> applied_entries_;
    std::string last_error_;
};

} // namespace viradio::game
