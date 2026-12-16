// Process memory seam. The production implementation uses the current process
// (VirtualQuery / VirtualProtect / VirtualAlloc); offline tests substitute an
// in-memory fake so the whole wheel injection algorithm is exercised.
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

namespace viradio {

class IMemory {
public:
    virtual ~IMemory() = default;
    virtual bool readable(uint64_t address, size_t size) const = 0;
    virtual bool read(uint64_t address, void* out, size_t size) const = 0;
    virtual bool write(uint64_t address, const void* in, size_t size) = 0;
    // Allocates zero-filled, readable/writable memory and returns its address
    // (0 on failure). Never freed by the game.
    virtual uint64_t allocate(size_t size) = 0;
    virtual void release(uint64_t address, size_t size) = 0;
};

#ifdef _WIN32
class ProcessMemory final : public IMemory {
public:
    bool readable(uint64_t address, size_t size) const override;
    bool read(uint64_t address, void* out, size_t size) const override;
    bool write(uint64_t address, const void* in, size_t size) override;
    uint64_t allocate(size_t size) override;
    void release(uint64_t address, size_t size) override;
};
#endif

} // namespace viradio
