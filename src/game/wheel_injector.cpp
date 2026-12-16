#include "wheel_injector.hpp"

#include <algorithm>
#include <cstring>
#include <set>
#include <unordered_set>

namespace viradio::game {

const char* inject_status_name(InjectStatus status)
{
    switch (status) {
    case InjectStatus::ok: return "ok";
    case InjectStatus::not_ready: return "not_ready";
    case InjectStatus::layout_mismatch: return "layout_mismatch";
    case InjectStatus::unsupported: return "unsupported";
    case InjectStatus::out_of_memory: return "out_of_memory";
    case InjectStatus::capacity: return "capacity";
    case InjectStatus::write_failed: return "write_failed";
    case InjectStatus::stale: return "stale";
    }
    return "unknown";
}

namespace {

inline uint16_t get_u16(const uint8_t* p) { return static_cast<uint16_t>(p[0] | (p[1] << 8)); }
inline uint32_t get_u32(const uint8_t* p)
{
    return static_cast<uint32_t>(p[0]) | (static_cast<uint32_t>(p[1]) << 8) |
           (static_cast<uint32_t>(p[2]) << 16) | (static_cast<uint32_t>(p[3]) << 24);
}
inline uint64_t get_u64(const uint8_t* p)
{
    uint64_t v = 0;
    std::memcpy(&v, p, 8);
    return v;
}
inline void put_u16(uint8_t* p, uint16_t v)
{
    p[0] = static_cast<uint8_t>(v & 0xFF);
    p[1] = static_cast<uint8_t>((v >> 8) & 0xFF);
}
inline void put_u32(uint8_t* p, uint32_t v)
{
    p[0] = static_cast<uint8_t>(v & 0xFF);
    p[1] = static_cast<uint8_t>((v >> 8) & 0xFF);
    p[2] = static_cast<uint8_t>((v >> 16) & 0xFF);
    p[3] = static_cast<uint8_t>((v >> 24) & 0xFF);
}
inline void put_u64(uint8_t* p, uint64_t v)
{
    std::memcpy(p, &v, 8);
}

} // namespace

WheelInjector::WheelInjector(IMemory& memory, size_t max_albums)
    : memory_(memory), max_albums_(max_albums)
{
}

WheelInjector::~WheelInjector() = default;

bool WheelInjector::read_u16(uint64_t address, uint16_t& out) const
{
    uint8_t b[2] = {};
    if (!memory_.read(address, b, sizeof(b)))
        return false;
    out = get_u16(b);
    return true;
}

bool WheelInjector::read_u32(uint64_t address, uint32_t& out) const
{
    uint8_t b[4] = {};
    if (!memory_.read(address, b, sizeof(b)))
        return false;
    out = get_u32(b);
    return true;
}

bool WheelInjector::read_u64(uint64_t address, uint64_t& out) const
{
    uint8_t b[8] = {};
    if (!memory_.read(address, b, sizeof(b)))
        return false;
    out = get_u64(b);
    return true;
}

bool WheelInjector::write_u16(uint64_t address, uint16_t value)
{
    uint8_t b[2];
    put_u16(b, value);
    return memory_.write(address, b, sizeof(b));
}

bool WheelInjector::write_u32(uint64_t address, uint32_t value)
{
    uint8_t b[4];
    put_u32(b, value);
    return memory_.write(address, b, sizeof(b));
}

bool WheelInjector::write_u64(uint64_t address, uint64_t value)
{
    uint8_t b[8];
    put_u64(b, value);
    return memory_.write(address, b, sizeof(b));
}

bool WheelInjector::read_manager_state()
{
    if (radio_ == 0)
        return false;
    if (!memory_.readable(radio_, kCurrentStationOffset + sizeof(uint64_t)))
        return false;
    if (!read_u64(radio_ + kUiTableOffset, ui_table_) ||
        !read_u16(radio_ + kUiCountOffset, ui_count_) ||
        !read_u16(radio_ + kUiCapacityOffset, ui_capacity_) ||
        !read_u32(radio_ + kStationCountOffset, station_count_) ||
        !read_u32(radio_ + kWheelCountOffset, wheel_count_) ||
        !read_u64(radio_ + kCurrentStationOffset, current_station_))
        return false;
    if (station_count_ > kStationListCapacity)
        return false;
    station_list_.assign(station_count_, 0);
    if (station_count_ > 0 &&
        !memory_.read(radio_ + kStationListOffset, station_list_.data(),
                      station_list_.size() * sizeof(uint64_t)))
        return false;
    return true;
}

bool WheelInjector::validate_layout(std::string& detail) const
{
    if (station_count_ < kStockStationCount || station_count_ > 240u) {
        detail = "unexpected stock station count " + std::to_string(station_count_);
        return false;
    }
    if (wheel_count_ < kStockWheelCount || wheel_count_ > kMaxWheelCount ||
        wheel_count_ > station_count_) {
        detail = "unexpected wheel station count " + std::to_string(wheel_count_);
        return false;
    }
    if (station_count_ + 1u > kStationListCapacity) {
        detail = "station list has no room for the reference look-ahead";
        return false;
    }
    if (!memory_.readable(radio_ + kStationListOffset,
                          (station_count_ + 1u) * sizeof(uint64_t))) {
        detail = "station list look-ahead is not readable";
        return false;
    }
    for (uint32_t i = 0; i < station_count_; ++i) {
        if (station_list_[i] == 0) {
            detail = "station list contains a null entry at index " + std::to_string(i);
            return false;
        }
    }
    if (ui_table_ == 0 || ui_count_ == 0 || ui_count_ > kMaxUiEntries ||
        ui_capacity_ < ui_count_ || ui_capacity_ > 4096) {
        detail = "unexpected wheel UI table " + std::to_string(ui_count_) + "/" +
                 std::to_string(ui_capacity_);
        return false;
    }
    if (!memory_.readable(ui_table_, static_cast<size_t>(ui_count_) * kUiRecordSize)) {
        detail = "wheel UI table is not readable";
        return false;
    }
    return true;
}

bool WheelInjector::attach(uint64_t image_base, std::string* detail)
{
    auto fail = [&](const std::string& why) {
        attached_ = false;
        last_error_ = why;
        if (detail)
            *detail = why;
        return false;
    };
    if (applied_) {
        if (detail)
            *detail = "already injected";
        return true;
    }
    if (image_base == 0)
        return fail("no game image base");
    uint64_t manager = 0;
    if (!memory_.read(image_base + kRadioManagerGlobalRva, &manager, sizeof(manager)) ||
        manager == 0) {
        return fail("radio manager has not been created yet");
    }
    if (!memory_.readable(manager, kCurrentStationOffset + sizeof(uint64_t)))
        return fail("radio manager is not readable");
    image_base_ = image_base;
    radio_ = manager;
    if (!read_manager_state())
        return fail("radio manager fields are not readable");
    std::string why;
    if (!validate_layout(why))
        return fail(why);
    attached_ = true;
    last_error_.clear();
    return true;
}

bool WheelInjector::validate_template(uint64_t current, std::vector<uint8_t>& station_out,
                                      std::vector<uint8_t>& asset_out, size_t& asset_len_out,
                                      uint64_t& template_address_out, std::string& detail) const
{
    unsigned readable = 0, matched = 0, assets = 0, markers = 0;
    for (uint32_t i = 1; i < wheel_count_; ++i) {
        const uint64_t station = station_list_[i];
        if (station == 0 || station == current)
            continue;
        std::vector<uint8_t> station_bytes(kStationSize);
        if (!memory_.read(station, station_bytes.data(), station_bytes.size()))
            continue;
        ++readable;
        bool layout_ok = true;
        for (size_t k = 0; k < sizeof(kStationSelfPointerOffsets) / sizeof(uint32_t); ++k) {
            if (get_u64(station_bytes.data() + kStationSelfPointerOffsets[k]) !=
                station + kStationSelfPointerTargets[k]) {
                layout_ok = false;
                break;
            }
        }
        if (!layout_ok)
            continue;
        ++matched;
        const uint64_t asset = get_u64(station_bytes.data() + kStationAssetOffset);
        if (asset == 0)
            continue;
        std::vector<uint8_t> asset_bytes(kCloneAssetMax);
        if (!memory_.read(asset, asset_bytes.data(), asset_bytes.size()))
            continue;
        ++assets;
        size_t asset_len = 0;
        bool marker_found = false;
        for (size_t k = 12; k + 5 <= asset_bytes.size(); ++k) {
            if (asset_bytes[k] == 0x10 && asset_bytes[k + 2] == 0xA0 &&
                asset_bytes[k + 3] == 0xAA && asset_bytes[k + 4] == 0xAA) {
                asset_len = k;
                marker_found = true;
                break;
            }
        }
        if (marker_found)
            ++markers;
        if (!marker_found || asset_len < kAssetTracksOffset || asset_len > kCloneAssetMax)
            continue;
        station_out = std::move(station_bytes);
        asset_out = std::move(asset_bytes);
        asset_len_out = asset_len;
        template_address_out = station;
        return true;
    }
    detail = "no eligible stock station: readable=" + std::to_string(readable) +
             " layout_matches=" + std::to_string(matched) + " readable_assets=" +
             std::to_string(assets) + " asset_markers=" + std::to_string(markers);
    return false;
}

bool WheelInjector::build_clone(const std::vector<uint8_t>& tpl_station,
                                const std::vector<uint8_t>& tpl_asset, size_t asset_len,
                                uint64_t template_address, uint32_t station_hash,
                                uint64_t& block_out, std::string& detail)
{
    if (tpl_station.size() != kStationSize || tpl_asset.size() < asset_len)
        return false;
    const uint64_t block = memory_.allocate(kCloneBlockSize);
    if (block == 0) {
        detail = "VirtualAlloc failed for a station clone";
        return false;
    }
    std::vector<uint8_t> zeros(kCloneBlockSize, 0);
    if (!memory_.write(block, zeros.data(), zeros.size())) {
        memory_.release(block, kCloneBlockSize);
        detail = "station clone memory is not writable";
        return false;
    }

    std::vector<uint8_t> st = tpl_station;
    // Rebase every self-pointer that pointed inside the template station.
    for (uint32_t k = 0; k + 8 <= kStationSize; k += 8) {
        uint64_t v = get_u64(st.data() + k);
        if (v >= template_address && v < template_address + kStationSize) {
            v = block + (v - template_address);
            put_u64(st.data() + k, v);
        }
    }
    auto put32 = [&](uint32_t off, uint32_t v) { put_u32(st.data() + off, v); };
    auto put64 = [&](uint32_t off, uint64_t v) { put_u64(st.data() + off, v); };
    auto zero = [&](uint32_t off, uint32_t len) {
        std::memset(st.data() + off, 0, len);
    };

    // Reset the copied station to an idle, silent station. Offsets are the PC
    // 1.0.2.1 values documented by the public GTA6-FM / Custom Radio research.
    put32(0x14, 0);                    // inline track list count
    zero(0x20, 0x100);                 // inline list storage
    put32(0x120, 10);
    zero(0x124, 12);
    put64(0x330, 0xFFFFFFFFull);
    put32(0x338, 0);
    put64(0x340, 0x7F);
    put64(0x348, 0x7F);
    zero(0x350, 0x10);
    zero(0x368, 0x38);                 // playback state + genre (no world mix)
    put64(0x3A0, 0xBFF0000000000000ull); // -1.0
    zero(0x3E7, 0x60A - 0x3E7);
    put32(0x61C, 0xFFFFFFFFu);         // no physical slot
    put64(0x3C0, 0);                   // runtime track list 1
    put64(0x3D8, 0);                   // runtime track list 2

    // Asset copy at +0x700 with our own station hash and no tracks.
    std::vector<uint8_t> as = tpl_asset;
    as.resize(kCloneAssetMax, 0);
    put_u32(as.data() + kAssetNameHashOffset, station_hash);
    put_u32(as.data() + kAssetTrackListOffset, 0);
    if (asset_len > kAssetTracksOffset) {
        put_u32(as.data() + kAssetSecondTrackListOffset, 0);
        std::memset(as.data() + kAssetTracksOffset, 0, asset_len - kAssetTracksOffset);
    }
    for (size_t k = asset_len; k < as.size(); ++k)
        as[k] = 0;
    const uint64_t asset_ptr = block + kCloneAssetOffset;
    put_u64(st.data() + kStationAssetOffset, asset_ptr);
    put_u64(st.data() + kStationGenreOffset, 0);

    if (!memory_.write(block, st.data(), st.size()) ||
        !memory_.write(block + kCloneAssetOffset, as.data(), as.size())) {
        memory_.release(block, kCloneBlockSize);
        detail = "cannot write the station clone";
        return false;
    }
    block_out = block;
    return true;
}

bool WheelInjector::rollback_locked()
{
    // Restore the original list/counts/UI fields. Clones and any new UI table
    // stay allocated (leaking a few KiB is safer than freeing live game reads).
    bool ok = true;
    if (!orig_list_.empty())
        ok = memory_.write(radio_ + kStationListOffset, orig_list_.data(),
                           orig_list_.size() * sizeof(uint64_t)) && ok;
    ok = write_u32(radio_ + kStationCountOffset, orig_station_count_) && ok;
    ok = write_u32(radio_ + kWheelCountOffset, orig_wheel_count_) && ok;
    ok = write_u64(radio_ + kUiTableOffset, orig_ui_table_) && ok;
    ok = write_u16(radio_ + kUiCountOffset, orig_ui_count_) && ok;
    ok = write_u16(radio_ + kUiCapacityOffset, orig_ui_capacity_) && ok;
    const uint8_t flag = orig_change_flag_;
    ok = memory_.write(radio_ + kListChangedOffset, &flag, 1) && ok;
    return ok;
}

InjectOutcome WheelInjector::ensure(const std::vector<WheelAlbumEntry>& entries)
{
    InjectOutcome out;
    auto refuse = [&](InjectStatus status, const std::string& why) {
        out.status = status;
        out.detail = why;
        last_error_ = why;
        return out;
    };
    if (entries.empty())
        return refuse(InjectStatus::ok, "no albums to inject");
    if (entries.size() > max_albums_)
        return refuse(InjectStatus::capacity,
                      "more albums (" + std::to_string(entries.size()) +
                          ") than the v0.1 safe capacity (" + std::to_string(max_albums_) + ")");
    if (applied_) {
        bool same = entries.size() == applied_entries_.size();
        for (size_t i = 0; same && i < entries.size(); ++i) {
            const WheelAlbumEntry& a = entries[i];
            const WheelAlbumEntry& b = applied_entries_[i];
            same = a.album_id == b.album_id && a.station_hash == b.station_hash &&
                   a.label_hash == b.label_hash && a.logo_key == b.logo_key &&
                   a.texture_hash == b.texture_hash;
        }
        if (same)
            return InjectOutcome{InjectStatus::ok, "already injected", clones_.size()};
        return refuse(InjectStatus::stale,
                      "album set or metadata changed while injected; restart the game (v0.1)");
    }
    if (!attached_)
        return refuse(InjectStatus::not_ready, "radio manager is not attached");
    // Refresh the snapshot: the game may have changed its manager since attach.
    if (!read_manager_state())
        return refuse(InjectStatus::layout_mismatch, "radio manager fields became unreadable");
    std::string why;
    if (!validate_layout(why))
        return refuse(InjectStatus::layout_mismatch, why);

    const uint32_t n = static_cast<uint32_t>(entries.size());
    if (station_count_ + n > kStationListCapacity - 1u)
        return refuse(InjectStatus::capacity, "station list has no room for more stations");
    if (wheel_count_ + n > kMaxWheelCount)
        return refuse(InjectStatus::capacity, "wheel would exceed the conservative station bound");
    if (ui_count_ + n > kMaxUiEntries)
        return refuse(InjectStatus::capacity, "wheel UI table would exceed its bound");

    // Our hashes must not collide with any stock station or UI record.
    std::unordered_set<uint32_t> used_hashes;
    for (uint32_t i = 0; i < station_count_; ++i) {
        const uint64_t st = station_list_[i];
        uint64_t asset = 0;
        uint32_t hash = 0;
        if (!read_u64(st + kStationAssetOffset, asset) || asset == 0 ||
            !read_u32(asset + kAssetNameHashOffset, hash)) {
            return refuse(InjectStatus::layout_mismatch,
                          "station asset hash unreadable at list index " + std::to_string(i));
        }
        used_hashes.insert(hash);
    }
    for (uint32_t i = 0; i < ui_count_; ++i) {
        uint32_t hash = 0;
        if (read_u32(ui_table_ + static_cast<uint64_t>(i) * kUiRecordSize, hash) && hash != 0)
            used_hashes.insert(hash);
    }
    std::unordered_set<uint32_t> ours;
    for (const WheelAlbumEntry& e : entries) {
        if (e.album_id.empty() || e.station_hash == 0 || e.label_hash == 0)
            return refuse(InjectStatus::unsupported, "album entry has an empty id or zero hash");
        if (!ours.insert(e.station_hash).second)
            return refuse(InjectStatus::layout_mismatch, "duplicate album station hash");
        if (used_hashes.count(e.station_hash))
            return refuse(InjectStatus::layout_mismatch,
                          "album station hash collides with an existing station");
    }

    // Safety heuristic for the 64-bit UI logo field: the multi-cover design
    // writes VISE picture keys (64-bit hashes) there. If the stock records
    // instead hold readable memory pointers, this build's field is a pointer
    // and writing hash keys could crash the wheel, so refuse before any write.
    {
        int pointer_like = 0;
        for (uint32_t i = 0; i < ui_count_; ++i) {
            uint64_t logo = 0;
            const uint64_t rec = ui_table_ + static_cast<uint64_t>(i) * kUiRecordSize;
            if (read_u64(rec + 8, logo) && logo > 0x10000ull && memory_.readable(logo, 8))
                ++pointer_like;
        }
        if (pointer_like >= 2) {
            return refuse(InjectStatus::layout_mismatch,
                          "wheel UI logo field looks like a memory pointer (" +
                              std::to_string(pointer_like) +
                              " stock records point at readable memory); refusing asset-key cover injection");
        }
    }

    std::vector<uint8_t> tpl_station;
    std::vector<uint8_t> tpl_asset;
    size_t tpl_asset_len = 0;
    uint64_t tpl_address = 0;
    if (!validate_template(current_station_, tpl_station, tpl_asset, tpl_asset_len,
                           tpl_address, why))
        return refuse(InjectStatus::layout_mismatch, why);

    // Snapshot originals for rollback/restore.
    orig_station_count_ = station_count_;
    orig_wheel_count_ = wheel_count_;
    orig_ui_table_ = ui_table_;
    orig_ui_count_ = ui_count_;
    orig_ui_capacity_ = ui_capacity_;
    orig_list_ = station_list_;
    uint8_t change_flag = 0;
    if (!memory_.read(radio_ + kListChangedOffset, &change_flag, 1))
        change_flag = 0;
    orig_change_flag_ = change_flag;

    // Hidden donor logo, used only when an album has no picture key.
    uint64_t donor_logo = 0;
    uint32_t donor_texture = 0;
    for (uint32_t i = 0; i < ui_count_; ++i) {
        uint32_t hash = 0;
        uint64_t logo = 0;
        const uint64_t rec = ui_table_ + static_cast<uint64_t>(i) * kUiRecordSize;
        if (read_u32(rec, hash) && hash == kHiddenIconDonorStationHash &&
            read_u64(rec + 8, logo)) {
            donor_logo = logo;
            read_u32(rec + 16, donor_texture);
            break;
        }
    }
    if (donor_logo == 0) {
        for (uint32_t i = 0; i < ui_count_; ++i) {
            uint32_t hash = 0;
            uint64_t logo = 0;
            const uint64_t rec = ui_table_ + static_cast<uint64_t>(i) * kUiRecordSize;
            if (read_u32(rec, hash) && hash == kHiddenTemplateStationHash &&
                read_u64(rec + 8, logo)) {
                donor_logo = logo;
                read_u32(rec + 16, donor_texture);
                break;
            }
        }
    }

    // Create the clones first; nothing in the game has been touched yet.
    std::vector<Clone> clones;
    clones.reserve(n);
    for (const WheelAlbumEntry& e : entries) {
        Clone c;
        c.station_hash = e.station_hash;
        c.label_hash = e.label_hash;
        c.logo_key = e.logo_key != 0 ? e.logo_key : donor_logo;
        c.texture_hash = e.logo_key != 0 ? e.texture_hash : donor_texture;
        if (!build_clone(tpl_station, tpl_asset, tpl_asset_len, tpl_address, e.station_hash,
                         c.block, why)) {
            for (const Clone& made : clones)
                memory_.release(made.block, kCloneBlockSize);
            return refuse(InjectStatus::out_of_memory, why);
        }
        c.station = c.block;
        clones.push_back(c);
    }

    // Build the wheel UI records for our albums.
    std::vector<uint8_t> our_records(static_cast<size_t>(n) * kUiRecordSize, 0);
    for (uint32_t i = 0; i < n; ++i) {
        uint8_t* rec = our_records.data() + static_cast<size_t>(i) * kUiRecordSize;
        put_u32(rec, clones[i].station_hash);
        put_u32(rec + 4, clones[i].label_hash);
        put_u64(rec + 8, clones[i].logo_key);
        put_u32(rec + 16, clones[i].texture_hash);
    }

    // UI table: append in place when the game's array has room, otherwise move
    // it to our own larger copy (same approach as the proven single-station mod).
    uint64_t new_ui_table = ui_table_;
    uint16_t new_ui_count = static_cast<uint16_t>(ui_count_ + n);
    bool moved_table = false;
    bool write_ok = true;
    if (ui_capacity_ >= new_ui_count) {
        write_ok = memory_.write(ui_table_ + static_cast<uint64_t>(ui_count_) * kUiRecordSize,
                                 our_records.data(), our_records.size());
        write_ok = write_ok && write_u16(radio_ + kUiCountOffset, new_ui_count);
    } else {
        const size_t new_bytes = static_cast<size_t>(new_ui_count) * kUiRecordSize;
        const uint64_t allocated = memory_.allocate(new_bytes);
        if (allocated == 0) {
            for (const Clone& made : clones)
                memory_.release(made.block, kCloneBlockSize);
            return refuse(InjectStatus::out_of_memory, "no memory for the wheel UI table copy");
        }
        std::vector<uint8_t> table(static_cast<size_t>(ui_count_) * kUiRecordSize, 0);
        write_ok = memory_.read(ui_table_, table.data(), table.size());
        if (write_ok) {
            write_ok = memory_.write(allocated, table.data(), table.size()) &&
                       memory_.write(allocated + table.size(), our_records.data(),
                                     our_records.size());
        }
        write_ok = write_ok && write_u64(radio_ + kUiTableOffset, allocated) &&
                   write_u16(radio_ + kUiCountOffset, new_ui_count) &&
                   write_u16(radio_ + kUiCapacityOffset, new_ui_count);
        if (write_ok) {
            new_ui_table = allocated;
            moved_table = true;
        }
    }

    // Station list: keep stock stations 0..wheel-1, append our clones, then
    // shift the off-wheel stock stations up by N.
    if (write_ok) {
        std::vector<uint64_t> tail;
        tail.reserve(static_cast<size_t>(n) + (station_count_ - wheel_count_));
        for (const Clone& c : clones)
            tail.push_back(c.station);
        for (uint32_t i = wheel_count_; i < station_count_; ++i)
            tail.push_back(station_list_[i]);
        write_ok = memory_.write(radio_ + kStationListOffset +
                                     static_cast<uint64_t>(wheel_count_) * sizeof(uint64_t),
                                 tail.data(), tail.size() * sizeof(uint64_t));
        write_ok = write_ok &&
                   write_u32(radio_ + kStationCountOffset, station_count_ + n) &&
                   write_u32(radio_ + kWheelCountOffset, wheel_count_ + n);
        const uint8_t one = 1;
        write_ok = write_ok && memory_.write(radio_ + kListChangedOffset, &one, 1);
    }
    if (!write_ok) {
        (void)rollback_locked();
        for (const Clone& made : clones)
            memory_.release(made.block, kCloneBlockSize);
        return refuse(InjectStatus::write_failed, "a radio write failed; original state restored");
    }

    // Verify everything landed as intended before declaring success.
    bool verified = true;
    {
        uint32_t count_now = 0, wheel_now = 0;
        uint16_t uic_now = 0;
        uint64_t uip_now = 0;
        verified = read_u32(radio_ + kStationCountOffset, count_now) &&
                   read_u32(radio_ + kWheelCountOffset, wheel_now) &&
                   read_u16(radio_ + kUiCountOffset, uic_now) &&
                   read_u64(radio_ + kUiTableOffset, uip_now) &&
                   count_now == station_count_ + n && wheel_now == wheel_count_ + n &&
                   uic_now == new_ui_count && uip_now == new_ui_table;
        for (uint32_t i = 0; verified && i < n; ++i) {
            uint64_t ptr = 0;
            uint64_t asset = 0;
            uint32_t hash = 0;
            verified = read_u64(radio_ + kStationListOffset +
                                    static_cast<uint64_t>(wheel_count_ + i) * sizeof(uint64_t),
                                ptr) &&
                       ptr == clones[i].station &&
                       read_u64(ptr + kStationAssetOffset, asset) && asset != 0 &&
                       read_u32(asset + kAssetNameHashOffset, hash) &&
                       hash == clones[i].station_hash;
            uint32_t rec_hash = 0, rec_label = 0, rec_texture = 0;
            uint64_t rec_logo = 0;
            const uint64_t rec = new_ui_table +
                                 static_cast<uint64_t>(ui_count_ + i) * kUiRecordSize;
            verified = verified && read_u32(rec, rec_hash) && read_u32(rec + 4, rec_label) &&
                       read_u64(rec + 8, rec_logo) && rec_hash == clones[i].station_hash &&
                       rec_label == clones[i].label_hash && rec_logo == clones[i].logo_key &&
                       read_u32(rec + 16, rec_texture) && rec_texture == clones[i].texture_hash;
        }
    }
    if (!verified) {
        (void)rollback_locked();
        for (const Clone& made : clones)
            memory_.release(made.block, kCloneBlockSize);
        return refuse(InjectStatus::write_failed,
                      "injected radio state did not verify; original state restored");
    }

    clones_ = std::move(clones);
    applied_entries_ = entries;
    applied_ = true;
    ui_table_moved_ = moved_table;
    post_ui_table_ = new_ui_table;
    post_ui_count_ = new_ui_count;
    last_error_.clear();
    out.status = InjectStatus::ok;
    out.albums = n;
    out.detail = "injected " + std::to_string(n) + " album station(s) at wheel index " +
                 std::to_string(wheel_count_) + " (wheel now " +
                 std::to_string(wheel_count_ + n) + ")";
    return out;
}

uint32_t WheelInjector::station_hash_for(size_t index) const
{
    return index < clones_.size() ? clones_[index].station_hash : 0;
}

uint64_t WheelInjector::station_pointer_for(size_t index) const
{
    return index < clones_.size() ? clones_[index].station : 0;
}

int WheelInjector::find_album_by_station_hash(uint32_t hash) const
{
    for (size_t i = 0; i < clones_.size(); ++i) {
        if (clones_[i].station_hash == hash)
            return static_cast<int>(i);
    }
    return -1;
}

uint64_t WheelInjector::current_station_pointer() const
{
    uint64_t ptr = 0;
    if (radio_ == 0 || !read_u64(radio_ + kCurrentStationOffset, ptr))
        return 0;
    return ptr;
}

int WheelInjector::current_injected_index() const
{
    if (!applied_)
        return -1;
    const uint64_t cur = current_station_pointer();
    for (size_t i = 0; i < clones_.size(); ++i) {
        if (clones_[i].station == cur)
            return static_cast<int>(i);
    }
    return -1;
}

bool WheelInjector::restore(std::string& detail)
{
    if (!applied_) {
        detail = "nothing injected";
        return true;
    }
    uint64_t manager = 0;
    if (!memory_.read(image_base_ + kRadioManagerGlobalRva, &manager, sizeof(manager)) ||
        manager != radio_) {
        detail = "radio manager changed; refusing to restore";
        return false;
    }
    uint32_t count_now = 0, wheel_now = 0;
    uint16_t uic_now = 0;
    uint64_t uip_now = 0, cur = 0;
    if (!read_u32(radio_ + kStationCountOffset, count_now) ||
        !read_u32(radio_ + kWheelCountOffset, wheel_now) ||
        !read_u16(radio_ + kUiCountOffset, uic_now) ||
        !read_u64(radio_ + kUiTableOffset, uip_now) ||
        !read_u64(radio_ + kCurrentStationOffset, cur)) {
        detail = "radio manager fields unreadable; refusing to restore";
        return false;
    }
    if (count_now != orig_station_count_ + clones_.size() ||
        wheel_now != orig_wheel_count_ + clones_.size() || uic_now != post_ui_count_ ||
        uip_now != post_ui_table_) {
        detail = "radio state was changed by the game; refusing to restore";
        return false;
    }
    for (size_t i = 0; i < clones_.size(); ++i) {
        uint64_t ptr = 0;
        if (!read_u64(radio_ + kStationListOffset +
                          static_cast<uint64_t>(orig_wheel_count_ + i) * sizeof(uint64_t),
                      ptr) ||
            ptr != clones_[i].station) {
            detail = "injected station list no longer matches; refusing to restore";
            return false;
        }
    }
    for (size_t i = 0; i < clones_.size(); ++i) {
        if (cur == clones_[i].station) {
            detail = "an injected album is currently tuned; leaving the wheel intact";
            return false;
        }
    }
    bool ok = true;
    if (!orig_list_.empty())
        ok = memory_.write(radio_ + kStationListOffset, orig_list_.data(),
                           orig_list_.size() * sizeof(uint64_t)) && ok;
    ok = write_u32(radio_ + kStationCountOffset, orig_station_count_) && ok;
    ok = write_u32(radio_ + kWheelCountOffset, orig_wheel_count_) && ok;
    ok = write_u64(radio_ + kUiTableOffset, orig_ui_table_) && ok;
    ok = write_u16(radio_ + kUiCountOffset, orig_ui_count_) && ok;
    ok = write_u16(radio_ + kUiCapacityOffset, orig_ui_capacity_) && ok;
    const uint8_t flag = 1;
    ok = memory_.write(radio_ + kListChangedOffset, &flag, 1) && ok;
    if (!ok) {
        detail = "restore write failed";
        return false;
    }
    // Verify the original wheel is back.
    uint32_t c2 = 0, w2 = 0;
    uint16_t u2 = 0;
    uint64_t t2 = 0;
    if (!read_u32(radio_ + kStationCountOffset, c2) || !read_u32(radio_ + kWheelCountOffset, w2) ||
        !read_u16(radio_ + kUiCountOffset, u2) || !read_u64(radio_ + kUiTableOffset, t2) ||
        c2 != orig_station_count_ || w2 != orig_wheel_count_ || u2 != orig_ui_count_ ||
        t2 != orig_ui_table_) {
        detail = "restore verification failed";
        return false;
    }
    applied_ = false;
    applied_entries_.clear();
    clones_.clear(); // allocations stay alive on purpose
    ui_table_moved_ = false;
    detail = "restored the original wheel";
    return true;
}

} // namespace viradio::game
