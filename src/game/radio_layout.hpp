// GTA VI 1.0.2.1 radio manager layout used by the wheel injector.
//
// Addresses are validated at run time against the values VISE and the public
// GTA6-FM / GTA6 Custom Radio research report for build 1.0.2.1. Any mismatch
// makes the injector refuse to touch memory and leaves the stock radio alone.
#pragma once

#include <cstddef>
#include <cstdint>

namespace viradio::game {

// Global holding the audRadioAudioEntity* radio manager.
inline constexpr uint32_t kRadioManagerGlobalRva = 0x0AB5CDF8u;

// Radio manager field offsets (PC / Xbox build 1.0.2.1).
inline constexpr uint32_t kUiTableOffset = 0x08u;        // pointer to 0x18-byte UI records
inline constexpr uint32_t kUiCountOffset = 0x10u;        // u16 count
inline constexpr uint32_t kUiCapacityOffset = 0x12u;     // u16 capacity
inline constexpr uint32_t kStationListOffset = 0x40u;    // pointer list, capacity 256
inline constexpr uint32_t kStationCountOffset = 0x840u;  // u32 total station count
inline constexpr uint32_t kWheelCountOffset = 0x964u;    // u32 stations drawn on the wheel
inline constexpr uint32_t kListChangedOffset = 0x978u;   // u8 "list changed" flag
inline constexpr uint32_t kCurrentStationOffset = 0xF60u; // station* currently tuned

inline constexpr uint32_t kStationListCapacity = 256u;
inline constexpr uint32_t kStockStationCount = 141u;
inline constexpr uint32_t kStockWheelCount = 22u;
inline constexpr uint32_t kMaxWheelCount = 48u;          // conservative bound
inline constexpr uint32_t kMaxUiEntries = 1024u;

// Station object layout (0x668 bytes on PC build 1.0.2.1).
inline constexpr size_t kStationSize = 0x668u;
inline constexpr uint32_t kStationAssetOffset = 0x360u;
inline constexpr uint32_t kStationGenreOffset = 0x380u;
// The final two inline arrays are eight bytes earlier on the 1.0.2.1 Xbox build.
inline constexpr uint32_t kStationSelfPointerOffsets[] = {0x000u, 0x018u, 0x190u, 0x268u};
inline constexpr uint32_t kStationSelfPointerTargets[] = {0x000u, 0x020u, 0x198u, 0x270u};

// One station clone block: station at +0, copy of RadioStationSettings at +0x700.
inline constexpr size_t kCloneBlockSize = 0x1000u;
inline constexpr uint32_t kCloneAssetOffset = 0x700u;
inline constexpr size_t kCloneAssetMax = 0x400u;

// RadioStationSettings / track list blocks.
inline constexpr size_t kUiRecordSize = 0x18u; // station, label, dictionary key, texture hash, padding
inline constexpr uint32_t kAssetNameHashOffset = 0x08u;
inline constexpr uint32_t kAssetTrackListOffset = 0x38u; // u32
inline constexpr uint32_t kAssetSecondTrackListOffset = 0x3Cu; // u32
inline constexpr uint32_t kAssetTracksOffset = 0x40u;

// Hidden stock stations unrelated to our albums (used only as safe fallbacks).
inline constexpr uint32_t kHiddenIconDonorStationHash = 0x914C61B6u;
inline constexpr uint32_t kHiddenTemplateStationHash = 0xFD094486u; // radio_mudclub

// v0.1 safe number of albums on the wheel at once.
inline constexpr size_t kMaxAlbums = 16u;

} // namespace viradio::game
