#include "test_framework.hpp"

#include "game/wheel_injector.hpp"
#include "game/radio_layout.hpp"

#include <algorithm>
#include <cstring>
#include <map>

using namespace viradio::game;

namespace {

class FakeMemory final : public viradio::IMemory {
public:
    uint64_t map_region(size_t size)
    {
        uint64_t at = next_base_;
        next_base_ += ((size + 0xFFFFull) & ~0xFFFFull) + 0x10000ull;
        regions_[at] = std::vector<uint8_t>(size, 0);
        return at;
    }

    uint64_t allocate(size_t size) override
    {
        const uint64_t at = map_region(size);
        allocations_.push_back(at);
        return at;
    }

    void release(uint64_t, size_t) override {}

    bool readable(uint64_t address, size_t size) const override
    {
        return find(address, size) != regions_.end();
    }

    bool read(uint64_t address, void* out, size_t size) const override
    {
        if (!out || size == 0)
            return false;
        const auto it = find(address, size);
        if (it == regions_.end())
            return false;
        std::memcpy(out, it->second.data() + (address - it->first), size);
        return true;
    }

    bool write(uint64_t address, const void* in, size_t size) override
    {
        if (!in || size == 0)
            return false;
        const auto it = find(address, size);
        if (it == regions_.end())
            return false;
        if (fail_once_size_ != 0 && fail_once_base_ != 0 &&
            address < fail_once_base_ + fail_once_size_ &&
            address + size > fail_once_base_) {
            fail_once_base_ = 0;
            fail_once_size_ = 0;
            return false;
        }
        std::memcpy(it->second.data() + (address - it->first), in, size);
        return true;
    }

    void fail_once_on_overlap(uint64_t base, size_t size)
    {
        fail_once_base_ = base;
        fail_once_size_ = size;
    }

    uint64_t image_base = 0x10000000ull;

private:
    std::map<uint64_t, std::vector<uint8_t>>::iterator find(uint64_t address, size_t size)
    {
        auto it = regions_.upper_bound(address);
        if (it == regions_.begin())
            return regions_.end();
        --it;
        if (address + size >= address && address + size <= it->first + it->second.size())
            return it;
        return regions_.end();
    }
    std::map<uint64_t, std::vector<uint8_t>>::const_iterator find(uint64_t address, size_t size) const
    {
        auto it = regions_.upper_bound(address);
        if (it == regions_.begin())
            return regions_.end();
        --it;
        if (address + size >= address && address + size <= it->first + it->second.size())
            return it;
        return regions_.end();
    }

    std::map<uint64_t, std::vector<uint8_t>> regions_;
    std::vector<uint64_t> allocations_;
    uint64_t next_base_ = 0x20000000ull;
    uint64_t fail_once_base_ = 0;
    size_t fail_once_size_ = 0;
};

struct FakeRadio {
    FakeMemory memory;
    uint64_t manager = 0;
    uint64_t list_addr = 0;
    uint64_t original_ui = 0;
    uint64_t current_addr = 0;
    std::vector<uint64_t> original_list;
    std::vector<uint64_t> stock_stations;
    uint32_t stock_count = 141;
    uint32_t stock_wheel = 22;
    uint16_t initial_ui_capacity = 24;

    void write_u16(uint64_t a, uint16_t v) { memory.write(a, &v, 2); }
    void write_u32(uint64_t a, uint32_t v) { memory.write(a, &v, 4); }
    void write_u64(uint64_t a, uint64_t v) { memory.write(a, &v, 8); }
    uint64_t read_u64(uint64_t a) const { uint64_t v = 0; memory.read(a, &v, 8); return v; }
    uint32_t read_u32(uint64_t a) const { uint32_t v = 0; memory.read(a, &v, 4); return v; }
    uint16_t read_u16(uint64_t a) const { uint16_t v = 0; memory.read(a, &v, 2); return v; }

    void build(uint16_t ui_capacity = 24, uint32_t wheel = 22)
    {
        initial_ui_capacity = ui_capacity;
        stock_wheel = wheel;
        manager = memory.map_region(0x2000);
        list_addr = manager + kStationListOffset;
        current_addr = manager + kCurrentStationOffset;
        // A dedicated region holds the image global; image_base is chosen so
        // that image_base + kRadioManagerGlobalRva lands on its first byte.
        const uint64_t map_base = memory.map_region(0x1000);
        memory.image_base = map_base - kRadioManagerGlobalRva;
        write_u64(map_base, manager);

        stock_stations.clear();
        original_list.clear();
        for (uint32_t i = 0; i < stock_count; ++i) {
            const uint64_t station = memory.allocate(kStationSize);
            const uint64_t asset = memory.allocate(kCloneAssetMax);
            // Self pointers as the game lays them out.
            write_u64(station + 0x000, station);
            write_u64(station + 0x018, station + 0x020);
            write_u64(station + 0x190, station + 0x198);
            write_u64(station + 0x268, station + 0x270);
            const uint32_t hash = 0x10000000u + i;
            write_u32(asset + kAssetNameHashOffset, hash);
            write_u32(asset + kAssetTrackListOffset, 0x1234);
            write_u32(asset + kAssetSecondTrackListOffset, 0x5678);
            uint8_t marker[5] = {0x10, 0x00, 0xA0, 0xAA, 0xAA};
            memory.write(asset + 0x100, marker, 5);
            // Marker length is 0x100: give it non-zero bytes to be cleared.
            const uint8_t junk[8] = {1, 2, 3, 4, 5, 6, 7, 8};
            memory.write(asset + 0x40, junk, 8);
            write_u64(station + kStationAssetOffset, asset);
            write_u64(station + 0x380, 0x7777); // genre
            write_u32(station + 0x14, 5);
            write_u64(station + 0x3C0, 0x1111);
            write_u64(station + 0x3D8, 0x2222);
            stock_stations.push_back(station);
            original_list.push_back(station);
        }
        for (uint32_t i = 0; i < stock_count; ++i)
            write_u64(list_addr + 8ull * i, original_list[i]);
        write_u32(manager + kStationCountOffset, stock_count);
        write_u32(manager + kWheelCountOffset, stock_wheel);
        write_u32(manager + kListChangedOffset, 0);
        write_u64(current_addr, original_list[3]);

        // Wheel UI table: 22 station records + 2 hidden station records.
        const size_t ui_bytes = static_cast<size_t>(std::max<int>(ui_capacity, 24)) * kUiRecordSize;
        const uint64_t ui = memory.map_region(ui_bytes);
        original_ui = ui;
        for (uint32_t i = 0; i < 22; ++i) {
            const uint64_t rec = ui + static_cast<uint64_t>(i) * kUiRecordSize;
            write_u32(rec + 0, 0x10000000u + i); // station hash
            write_u32(rec + 4, 0x20000000u + i); // label hash
            write_u64(rec + 8, 0x9000000000000000ull + i); // logo
        }
        {
            const uint64_t rec = ui + 22ull * kUiRecordSize;
            write_u32(rec + 0, kHiddenIconDonorStationHash);
            write_u32(rec + 4, 0x22222222u);
            write_u64(rec + 8, 0xD0D0D0D0D0D0D0D0ull);
            write_u32(rec + 16, 0x98765432u);
        }
        {
            const uint64_t rec = ui + 23ull * kUiRecordSize;
            write_u32(rec + 0, kHiddenTemplateStationHash);
            write_u32(rec + 4, 0x23232323u);
            write_u64(rec + 8, 0xD1D1D1D1D1D1D1D1ull);
        }
        write_u64(manager + kUiTableOffset, ui);
        write_u16(manager + kUiCountOffset, 24);
        write_u16(manager + kUiCapacityOffset, ui_capacity);
    }
};

WheelAlbumEntry entry(int i, uint32_t label = 0, uint64_t logo = 0)
{
    WheelAlbumEntry e;
    e.album_id = "0" + std::to_string(i) + "_album";
    e.station_hash = 0xAA000000u + static_cast<uint32_t>(i);
    e.label_hash = label != 0 ? label : 0xBB000000u + static_cast<uint32_t>(i);
    e.logo_key = logo != 0 ? logo : 0xCC00000000000000ull + static_cast<uint32_t>(i);
    e.texture_hash = 0xDD000000u + static_cast<uint32_t>(i);
    return e;
}

} // namespace

TEST(wheel_two_albums_distinct_and_stock_preserved)
{
    FakeRadio radio;
    radio.build(24); // full UI table: exercises the "move table" path
    WheelInjector injector(radio.memory);
    std::string why;
    CHECK_MSG(injector.attach(radio.memory.image_base, &why), why);
    const std::vector<WheelAlbumEntry> entries = {entry(1), entry(2)};
    const InjectOutcome out = injector.ensure(entries);
    CHECK_MSG(out.status == InjectStatus::ok, out.detail);
    CHECK_EQ(out.albums, 2u);
    CHECK(injector.applied());
    CHECK_EQ(injector.injected_count(), 2u);

    // Stock wheel order is untouched, our two stations sit right after C, and
    // the off-wheel stock stations shifted up in their original order.
    CHECK_EQ(radio.read_u32(radio.manager + kStationCountOffset), 143u);
    CHECK_EQ(radio.read_u32(radio.manager + kWheelCountOffset), 24u);
    for (uint32_t i = 0; i < 22; ++i)
        CHECK_EQ(radio.read_u64(radio.list_addr + 8ull * i), radio.original_list[i]);
    const uint64_t clone0 = injector.station_pointer_for(0);
    const uint64_t clone1 = injector.station_pointer_for(1);
    CHECK(clone0 != 0 && clone1 != 0 && clone0 != clone1);
    CHECK_EQ(radio.read_u64(radio.list_addr + 8ull * 22), clone0);
    CHECK_EQ(radio.read_u64(radio.list_addr + 8ull * 23), clone1);
    for (uint32_t i = 22; i < 141; ++i)
        CHECK_EQ(radio.read_u64(radio.list_addr + 8ull * (i + 2)), radio.original_list[i]);

    // Each clone is its own station object and own asset copy with its own
    // hash, silent track lists and no world-mix genre.
    for (int k = 0; k < 2; ++k) {
        const uint64_t st = injector.station_pointer_for(static_cast<size_t>(k));
        const uint64_t block = st;
        const uint64_t asset = block + kCloneAssetOffset;
        CHECK_EQ(radio.read_u64(st + 0x000), block);
        CHECK_EQ(radio.read_u64(st + 0x018), block + 0x020);
        CHECK_EQ(radio.read_u64(st + 0x190), block + 0x198);
        CHECK_EQ(radio.read_u64(st + 0x268), block + 0x270);
        CHECK_EQ(radio.read_u64(st + kStationAssetOffset), asset);
        CHECK_EQ(radio.read_u64(st + kStationGenreOffset), 0ull);
        CHECK_EQ(radio.read_u32(st + 0x14), 0u);
        CHECK_EQ(radio.read_u64(st + 0x3C0), 0ull);
        CHECK_EQ(radio.read_u64(st + 0x3D8), 0ull);
        CHECK_EQ(radio.read_u32(asset + kAssetNameHashOffset), entries[static_cast<size_t>(k)].station_hash);
        CHECK_EQ(radio.read_u32(asset + kAssetTrackListOffset), 0u);
        CHECK_EQ(radio.read_u32(asset + kAssetSecondTrackListOffset), 0u);
        CHECK_EQ(radio.read_u32(asset + kAssetTracksOffset), 0u);
        // The hidden donor station's records were not touched.
        CHECK_EQ(radio.read_u64(radio.original_ui + 22ull * kUiRecordSize + 8), 0xD0D0D0D0D0D0D0D0ull);
    }
    CHECK_NE(radio.read_u32(clone0 + kCloneAssetOffset + 8), radio.read_u32(clone1 + kCloneAssetOffset + 8));

    // Two UI records: one per album, each with its own label and logo value.
    const uint64_t new_ui = radio.read_u64(radio.manager + kUiTableOffset);
    CHECK(new_ui != 0 && new_ui != radio.original_ui);
    CHECK_EQ(radio.read_u16(radio.manager + kUiCountOffset), 26u);
    for (uint32_t i = 0; i < 24; ++i) {
        for (uint32_t off = 0; off < kUiRecordSize; ++off) {
            uint8_t a = 0, b = 0;
            radio.memory.read(radio.original_ui + i * kUiRecordSize + off, &a, 1);
            radio.memory.read(new_ui + i * kUiRecordSize + off, &b, 1);
            CHECK_EQ(a, b);
        }
    }
    for (int k = 0; k < 2; ++k) {
        const uint64_t rec = new_ui + static_cast<uint64_t>(24 + k) * kUiRecordSize;
        CHECK_EQ(radio.read_u32(rec), entries[static_cast<size_t>(k)].station_hash);
        CHECK_EQ(radio.read_u32(rec + 4), entries[static_cast<size_t>(k)].label_hash);
        CHECK_EQ(radio.read_u64(rec + 8), entries[static_cast<size_t>(k)].logo_key);
        CHECK_EQ(radio.read_u32(rec + 16), entries[static_cast<size_t>(k)].texture_hash);
        CHECK_EQ(radio.read_u32(rec + 20), 0u);
    }
    CHECK(radio.read_u32(new_ui + 24ull * kUiRecordSize) != radio.read_u32(new_ui + 25ull * kUiRecordSize));
    CHECK(radio.read_u64(new_ui + 24ull * kUiRecordSize + 8) != radio.read_u64(new_ui + 25ull * kUiRecordSize + 8));

    // Mapping current station -> album index.
    CHECK_EQ(injector.current_injected_index(), -1);
    radio.write_u64(radio.current_addr, clone1);
    CHECK_EQ(injector.current_injected_index(), 1);
    CHECK_EQ(injector.find_album_by_station_hash(entries[0].station_hash), 0);
    CHECK_EQ(injector.find_album_by_station_hash(entries[1].station_hash), 1);
    CHECK_EQ(injector.find_album_by_station_hash(0xDEADBEEF), -1);
    // Restore refuses while an injected album is tuned.
    std::string detail;
    CHECK(!injector.restore(detail));
    CHECK(injector.applied());
    // Tune back to a stock station and restore.
    radio.write_u64(radio.current_addr, radio.original_list[5]);
    CHECK(injector.restore(detail));
    CHECK_MSG(!injector.applied(), detail);
    CHECK_EQ(radio.read_u32(radio.manager + kStationCountOffset), 141u);
    CHECK_EQ(radio.read_u32(radio.manager + kWheelCountOffset), 22u);
    CHECK_EQ(radio.read_u16(radio.manager + kUiCountOffset), 24u);
    CHECK_EQ(radio.read_u64(radio.manager + kUiTableOffset), radio.original_ui);
    for (uint32_t i = 0; i < 141; ++i)
        CHECK_EQ(radio.read_u64(radio.list_addr + 8ull * i), radio.original_list[i]);
}

TEST(wheel_ui_append_in_place_when_capacity_allows)
{
    FakeRadio radio;
    radio.build(40);
    WheelInjector injector(radio.memory);
    CHECK(injector.attach(radio.memory.image_base));
    const InjectOutcome out = injector.ensure({entry(1), entry(2)});
    CHECK_MSG(out.status == InjectStatus::ok, out.detail);
    CHECK_EQ(radio.read_u64(radio.manager + kUiTableOffset), radio.original_ui);
    CHECK_EQ(radio.read_u16(radio.manager + kUiCountOffset), 26u);
    CHECK_EQ(radio.read_u16(radio.manager + kUiCapacityOffset), 40u);
    const uint64_t rec = radio.original_ui + 24ull * kUiRecordSize;
    CHECK_EQ(radio.read_u32(rec), 0xAA000001u);
    CHECK_EQ(radio.read_u32(rec + 4), 0xBB000001u);
    CHECK_EQ(radio.read_u64(rec + 8), 0xCC00000000000001ull);
    std::string detail;
    CHECK(injector.restore(detail));
    CHECK_EQ(radio.read_u16(radio.manager + kUiCountOffset), 24u);
    CHECK_EQ(radio.read_u64(radio.manager + kUiTableOffset), radio.original_ui);
}

TEST(wheel_three_albums_keep_distinct_identity)
{
    FakeRadio radio;
    radio.build(40);
    WheelInjector injector(radio.memory);
    CHECK(injector.attach(radio.memory.image_base));
    std::vector<WheelAlbumEntry> entries = {entry(1), entry(2), entry(3)};
    entries[2].logo_key = 0; // exercises the hidden donor logo fallback
    const InjectOutcome out = injector.ensure(entries);
    CHECK_MSG(out.status == InjectStatus::ok, out.detail);
    CHECK_EQ(radio.read_u32(radio.manager + kWheelCountOffset), 25u);
    CHECK_EQ(radio.read_u32(radio.manager + kStationCountOffset), 144u);
    CHECK_EQ(radio.read_u32(radio.manager + kStationListOffset +
                             8ull * 24), injector.station_pointer_for(2));
    const uint64_t rec = radio.original_ui + 26ull * kUiRecordSize;
    CHECK_EQ(radio.read_u64(rec + 8), 0xD0D0D0D0D0D0D0D0ull); // hidden donor logo
    CHECK_EQ(radio.read_u32(rec + 16), 0x98765432u);
    CHECK_EQ(radio.read_u32(rec), entries[2].station_hash);
    // Three distinct clones and three distinct asset hashes.
    CHECK(injector.station_pointer_for(0) != injector.station_pointer_for(1));
    CHECK(injector.station_pointer_for(1) != injector.station_pointer_for(2));
    for (int i = 0; i < 3; ++i) {
        const uint32_t hash = radio.read_u32(injector.station_pointer_for(static_cast<size_t>(i)) +
                                             kCloneAssetOffset + kAssetNameHashOffset);
        CHECK_EQ(hash, entries[static_cast<size_t>(i)].station_hash);
    }
}

TEST(wheel_rejects_old_layout_and_retries_with_valid_xbox_station)
{
    FakeRadio radio;
    radio.build(24);
    // Reproduce the previous fixture's 8-byte shift. No stock entries may change.
    for (auto st : radio.stock_stations) {
        radio.write_u64(st + 0x190, 0);
        radio.write_u64(st + 0x268, 0);
        radio.write_u64(st + 0x198, st + 0x1A0);
        radio.write_u64(st + 0x270, st + 0x278);
    }
    WheelInjector injector(radio.memory);
    CHECK(injector.attach(radio.memory.image_base));
    const std::vector<WheelAlbumEntry> albums{entry(1), entry(2), entry(3)};
    auto result = injector.ensure(albums);
    CHECK(result.status == InjectStatus::layout_mismatch);
    CHECK(result.detail.find("layout_matches=0") != std::string::npos);
    CHECK_EQ(radio.read_u32(radio.manager + kWheelCountOffset), 22u);
    CHECK_EQ(radio.read_u64(radio.manager + kUiTableOffset), radio.original_ui);
    // A single valid candidate is sufficient. A missing asset marker is a
    // separate failure and must not be reported as a station layout mismatch.
    const auto st = radio.stock_stations[2];
    radio.write_u64(st + 0x190, st + 0x198);
    radio.write_u64(st + 0x268, st + 0x270);
    radio.write_u64(st + 0x198, 0);
    radio.write_u64(st + 0x270, 0);
    const auto asset = radio.read_u64(st + kStationAssetOffset);
    radio.write_u32(asset + 0x100, 0);
    result = injector.ensure(albums);
    CHECK(result.status == InjectStatus::layout_mismatch);
    CHECK(result.detail.find("layout_matches=1 readable_assets=1 asset_markers=0") != std::string::npos);
    CHECK_EQ(radio.read_u32(radio.manager + kWheelCountOffset), 22u);
    radio.write_u32(asset + 0x100, 0xAAA00010u);
    result = injector.ensure(albums);
    CHECK_MSG(result.status == InjectStatus::ok, result.detail);
    CHECK_EQ(radio.read_u32(radio.manager + kWheelCountOffset), 25u);
    const auto ui = radio.read_u64(radio.manager + kUiTableOffset);
    for (size_t i = 0; i < albums.size(); ++i) {
        const auto rec = ui + (24 + i) * kUiRecordSize;
        CHECK_EQ(radio.read_u64(rec + 8), albums[i].logo_key);
        CHECK_EQ(radio.read_u32(rec + 16), albums[i].texture_hash);
        CHECK_EQ(radio.read_u64(radio.list_addr + (22 + i) * 8), injector.station_pointer_for(i));
    }
}

TEST(wheel_ensure_is_idempotent_and_detects_stale_sets)
{
    FakeRadio radio;
    radio.build(24);
    WheelInjector injector(radio.memory);
    CHECK(injector.attach(radio.memory.image_base));
    const std::vector<WheelAlbumEntry> entries = {entry(1), entry(2)};
    CHECK(injector.ensure(entries).status == InjectStatus::ok);
    const uint32_t count_after = radio.read_u32(radio.manager + kStationCountOffset);
    const uint64_t ui_after = radio.read_u64(radio.manager + kUiTableOffset);
    const InjectOutcome again = injector.ensure(entries);
    CHECK_MSG(again.status == InjectStatus::ok, again.detail);
    CHECK_EQ(radio.read_u32(radio.manager + kStationCountOffset), count_after);
    CHECK_EQ(radio.read_u64(radio.manager + kUiTableOffset), ui_after);
    // Same albums but a changed label/logo must not silently half-apply.
    std::vector<WheelAlbumEntry> changed = entries;
    changed[1].label_hash = 0xDD000001u;
    const InjectOutcome stale = injector.ensure(changed);
    CHECK(stale.status == InjectStatus::stale);
    CHECK_EQ(radio.read_u32(radio.manager + kStationCountOffset), count_after);
    CHECK_EQ(radio.read_u64(radio.manager + kUiTableOffset), ui_after);
    // A changed set (album removed) is stale too in v0.1.
    const InjectOutcome stale2 = injector.ensure({entries[0]});
    CHECK(stale2.status == InjectStatus::stale);
    CHECK_EQ(radio.read_u32(radio.manager + kStationCountOffset), count_after);
}

TEST(wheel_rejects_bad_inputs_without_writing)
{
    // Not attached yet.
    {
        FakeRadio radio;
        radio.build(24);
        WheelInjector injector(radio.memory);
        const InjectOutcome out = injector.ensure({entry(1)});
        CHECK(out.status == InjectStatus::not_ready);
        CHECK(!injector.attach(0));
    }
    // More albums than the safe capacity.
    {
        FakeRadio radio;
        radio.build(24);
        WheelInjector injector(radio.memory);
        CHECK(injector.attach(radio.memory.image_base));
        std::vector<WheelAlbumEntry> many;
        for (int i = 0; i < 17; ++i)
            many.push_back(entry(i + 1));
        const InjectOutcome out = injector.ensure(many);
        CHECK(out.status == InjectStatus::capacity);
        CHECK_EQ(radio.read_u32(radio.manager + kStationCountOffset), 141u);
        CHECK_EQ(radio.read_u64(radio.manager + kUiTableOffset), radio.original_ui);
        CHECK(!injector.applied());
    }
    // Duplicate album station hashes.
    {
        FakeRadio radio;
        radio.build(24);
        WheelInjector injector(radio.memory);
        CHECK(injector.attach(radio.memory.image_base));
        std::vector<WheelAlbumEntry> dup = {entry(1), entry(2)};
        dup[1].station_hash = dup[0].station_hash;
        CHECK(injector.ensure(dup).status == InjectStatus::layout_mismatch);
        CHECK(!injector.applied());
    }
    // Collision with a stock station hash.
    {
        FakeRadio radio;
        radio.build(24);
        WheelInjector injector(radio.memory);
        CHECK(injector.attach(radio.memory.image_base));
        std::vector<WheelAlbumEntry> collide = {entry(1)};
        collide[0].station_hash = 0x10000000u; // equals stock station 0
        CHECK(injector.ensure(collide).status == InjectStatus::layout_mismatch);
        CHECK(!injector.applied());
        // Zero label hash.
        std::vector<WheelAlbumEntry> zero_label = {entry(1)};
        zero_label[0].label_hash = 0;
        CHECK(injector.ensure(zero_label).status == InjectStatus::unsupported);
    }
    // Empty set: nothing to do, no error and no writes.
    {
        FakeRadio radio;
        radio.build(24);
        WheelInjector injector(radio.memory);
        CHECK(injector.attach(radio.memory.image_base));
        const InjectOutcome out = injector.ensure({});
        CHECK(out.status == InjectStatus::ok);
        CHECK(!injector.applied());
        CHECK_EQ(radio.read_u32(radio.manager + kStationCountOffset), 141u);
    }
    // Unexpected layout: wrong wheel count.
    {
        FakeRadio radio;
        radio.build(24, 5);
        WheelInjector injector(radio.memory);
        std::string why;
        CHECK(!injector.attach(radio.memory.image_base, &why));
        CHECK(!why.empty());
    }
    // UI capacity below count is refused at attach.
    {
        FakeRadio radio;
        radio.build(10); // 24 records but capacity says 10
        WheelInjector injector(radio.memory);
        CHECK(!injector.attach(radio.memory.image_base));
    }
}

TEST(wheel_failed_write_rolls_back)
{
    FakeRadio radio;
    radio.build(40); // in-place UI append so the UI area is partially written before failure
    WheelInjector injector(radio.memory);
    CHECK(injector.attach(radio.memory.image_base));
    // Fail the first write that touches the new UI records region; rollback
    // writes go through afterwards.
    radio.memory.fail_once_on_overlap(radio.original_ui + 24ull * kUiRecordSize, kUiRecordSize);
    const InjectOutcome out = injector.ensure({entry(1), entry(2)});
    CHECK(out.status == InjectStatus::write_failed);
    CHECK(!injector.applied());
    CHECK_EQ(radio.read_u32(radio.manager + kStationCountOffset), 141u);
    CHECK_EQ(radio.read_u32(radio.manager + kWheelCountOffset), 22u);
    CHECK_EQ(radio.read_u16(radio.manager + kUiCountOffset), 24u);
    CHECK_EQ(radio.read_u64(radio.manager + kUiTableOffset), radio.original_ui);
    for (uint32_t i = 0; i < 141; ++i)
        CHECK_EQ(radio.read_u64(radio.list_addr + 8ull * i), radio.original_list[i]);
}

TEST(wheel_restore_refuses_when_game_changed_state)
{
    FakeRadio radio;
    radio.build(24);
    WheelInjector injector(radio.memory);
    CHECK(injector.attach(radio.memory.image_base));
    CHECK(injector.ensure({entry(1)}).status == InjectStatus::ok);
    // Simulate the game modifying the wheel count behind our back.
    radio.write_u32(radio.manager + kWheelCountOffset, 99);
    std::string detail;
    CHECK(!injector.restore(detail));
    CHECK(injector.applied());
}

TEST(wheel_refuses_when_logo_field_looks_like_pointer)
{
    FakeRadio radio;
    radio.build(40);
    // Two stock UI logo values pointing at readable memory: the field would be
    // a pointer on such a build, so hashes must not be written into it.
    const uint64_t readable_a = radio.memory.map_region(0x100);
    const uint64_t readable_b = radio.memory.map_region(0x100);
    radio.write_u64(radio.original_ui + 0ull * kUiRecordSize + 8, readable_a);
    radio.write_u64(radio.original_ui + 1ull * kUiRecordSize + 8, readable_b);
    WheelInjector injector(radio.memory);
    CHECK(injector.attach(radio.memory.image_base));
    const InjectOutcome out = injector.ensure({entry(1), entry(2)});
    CHECK(out.status == InjectStatus::layout_mismatch);
    CHECK(out.detail.find("pointer") != std::string::npos);
    CHECK(!injector.applied());
    CHECK_EQ(radio.read_u32(radio.manager + kStationCountOffset), 141u);
    CHECK_EQ(radio.read_u16(radio.manager + kUiCountOffset), 24u);
}
