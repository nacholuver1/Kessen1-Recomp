// Diagnostic for the hollow-officer bug (docs/stage-a-plan.md B7gj): a stray write damaged a resident compressed model.
// Remembers each resident compressed model as first seen and reports when it changes. No runtime dependencies, so
// tools/test_tripwire.cpp can drive it with a fake RAM. Off unless K1_TRIPWIRE=1.
#pragma once

#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace k1trip
{
    constexpr uint32_t kRamSize = 0x02000000u;
    constexpr uint32_t kModelTable = 0x004B60D0u; // 256 entries of {decompressed, compressed, flag bytes}
    constexpr uint32_t kModelCount = 256u;
    constexpr uint32_t kMaxModelBytes = 0x00800000u; // a gap this big is not one model

    class Tripwire
    {
    public:
        // A disc read of `sectors` x 2048 bytes into `dest` is being requested. A message when it lands on a live model
        // (the model stays watched, and is remembered anew at the next check).
        std::vector<std::string> noteRead(const uint8_t *ram, uint32_t dest, uint32_t sectors);
        // Compares every watched model; one message per changed model (which is then re-remembered).
        std::vector<std::string> check(const uint8_t *ram);

        std::vector<std::pair<uint32_t, uint32_t>> watchedRanges() const; // [begin, end) of each watched model
        uint32_t watchedModels() const;
        uint64_t watchedBytes() const;
        uint32_t unwatchedModels() const { return m_unwatched; } // resident, but no disc read seen for them: size unknown

    private:
        struct Range
        {
            uint32_t begin, end;
        };
        struct Watch
        {
            uint32_t address = 0; // 0 = not watched
            std::vector<uint8_t> copy;
            std::vector<Range> refresh; // parts a disc read landed on (offsets in copy): taken without comparing
        };
        void cutAtNeighbours(const uint8_t *ram); // a model that appeared later is not part of the one before it
        std::vector<Range> m_reads;
        Watch m_watch[kModelCount];
        uint32_t m_unwatched = 0;
    };
}
