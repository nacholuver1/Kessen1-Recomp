// Diagnostic write trap for the stray write (docs/stage-a-plan.md B7go): whole pages inside watched models are made
// read-only; the first write to one faults, is recorded and let through. Windows only, no runtime dependencies
// (tools/test_wtrap.cpp). Off unless K1_TRIPWIRE=1 and K1_WRITETRAP=1.
#pragma once

#include <cstddef>
#include <cstdint>
#include <utility>
#include <vector>

namespace k1trap
{
    constexpr int kFrames = 16;

    struct Record
    {
        uint32_t address = 0; // guest address of the faulting write
        uint32_t pc = 0, ra = 0, word = 0; // filled by the capture callback
        int frames = 0;
        uint64_t stack[kFrames] = {}; // host instruction addresses, faulting one first
    };

    // Called inside the exception handler: must not allocate, lock or touch protected memory for writing.
    using Capture = void (*)(Record &);

    bool install(uint8_t *ram, size_t size, Capture capture);
    // Replace the protected set with the whole pages inside these guest ranges [begin, end).
    // Pages touching an `open` range [address, address + bytes) are never protected.
    void arm(const std::vector<std::pair<uint32_t, uint32_t>> &ranges,
             const std::vector<std::pair<uint32_t, uint32_t>> &open = {});
    // Make every page touching [begin, begin + bytes) writable (before a disc read into it).
    void release(uint32_t begin, uint32_t bytes);
    std::vector<Record> drain();
    uint32_t armedPages();
    uint32_t dropped(); // records lost because the buffer was full
}
