#include "memory.hpp"

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <algorithm>
#include <cstring>
#include <vector>

namespace viradio {

bool ProcessMemory::readable(uint64_t address, size_t size) const
{
    if (address == 0 || size == 0)
        return address != 0;
    const uint64_t end = address + size;
    if (end < address)
        return false;
    uint64_t cursor = address;
    while (cursor < end) {
        MEMORY_BASIC_INFORMATION mbi{};
        if (VirtualQuery(reinterpret_cast<LPCVOID>(cursor), &mbi, sizeof(mbi)) != sizeof(mbi))
            return false;
        if (mbi.State != MEM_COMMIT)
            return false;
        if (mbi.Protect & (PAGE_GUARD | PAGE_NOACCESS))
            return false;
        const DWORD base_protect = mbi.Protect & 0xFF;
        const bool can_read = base_protect == PAGE_READONLY || base_protect == PAGE_READWRITE ||
                              base_protect == PAGE_WRITECOPY || base_protect == PAGE_EXECUTE_READ ||
                              base_protect == PAGE_EXECUTE_READWRITE ||
                              base_protect == PAGE_EXECUTE_WRITECOPY;
        if (!can_read)
            return false;
        const uint64_t region_end = reinterpret_cast<uint64_t>(mbi.BaseAddress) + mbi.RegionSize;
        if (region_end <= cursor)
            return false;
        cursor = region_end;
    }
    return true;
}

bool ProcessMemory::read(uint64_t address, void* out, size_t size) const
{
    if (!out || size == 0)
        return false;
    if (!readable(address, size))
        return false;
    std::memcpy(out, reinterpret_cast<const void*>(address), size);
    return true;
}

bool ProcessMemory::write(uint64_t address, const void* in, size_t size)
{
    if (!in || size == 0)
        return false;
    if (!readable(address, size))
        return false;
    struct SavedProtection {
        uint64_t base;
        size_t size;
        DWORD protect;
    };
    std::vector<SavedProtection> changed;
    uint64_t cursor = address;
    const uint64_t end = address + size;
    while (cursor < end) {
        MEMORY_BASIC_INFORMATION mbi{};
        if (VirtualQuery(reinterpret_cast<LPCVOID>(cursor), &mbi, sizeof(mbi)) != sizeof(mbi)) {
            for (const SavedProtection& saved : changed) {
                DWORD ignored = 0;
                VirtualProtect(reinterpret_cast<LPVOID>(saved.base), saved.size, saved.protect, &ignored);
            }
            return false;
        }
        const DWORD prot = mbi.Protect & 0xFF;
        const bool writable = prot == PAGE_READWRITE || prot == PAGE_WRITECOPY ||
                              prot == PAGE_EXECUTE_READWRITE || prot == PAGE_EXECUTE_WRITECOPY;
        DWORD old = 0;
        if (!writable) {
            const uint64_t region_end = reinterpret_cast<uint64_t>(mbi.BaseAddress) + mbi.RegionSize;
            const size_t span = static_cast<size_t>(std::min<uint64_t>(region_end, end) - cursor);
            if (!VirtualProtect(reinterpret_cast<LPVOID>(cursor), span, PAGE_READWRITE, &old)) {
                for (const SavedProtection& saved : changed) {
                    DWORD ignored = 0;
                    VirtualProtect(reinterpret_cast<LPVOID>(saved.base), saved.size, saved.protect, &ignored);
                }
                return false;
            }
            changed.push_back({cursor, span, old});
        }
        const uint64_t region_end = reinterpret_cast<uint64_t>(mbi.BaseAddress) + mbi.RegionSize;
        if (region_end <= cursor)
            break;
        cursor = region_end;
    }
    std::memcpy(reinterpret_cast<void*>(address), in, size);
    for (const SavedProtection& saved : changed) {
        DWORD ignored = 0;
        VirtualProtect(reinterpret_cast<LPVOID>(saved.base), saved.size, saved.protect, &ignored);
    }
    FlushInstructionCache(GetCurrentProcess(), reinterpret_cast<LPCVOID>(address), size);
    return true;
}

uint64_t ProcessMemory::allocate(size_t size)
{
    if (size == 0)
        return 0;
    void* p = VirtualAlloc(nullptr, size, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    return reinterpret_cast<uint64_t>(p);
}

void ProcessMemory::release(uint64_t address, size_t)
{
    if (address != 0)
        VirtualFree(reinterpret_cast<LPVOID>(address), 0, MEM_RELEASE);
}

} // namespace viradio
#endif
