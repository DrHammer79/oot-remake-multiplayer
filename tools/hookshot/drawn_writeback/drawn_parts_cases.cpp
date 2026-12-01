// Patch 0061 (row 379): GpuWriteHistory::record reports the parts of a write over live images the GPU drew. The case is
// Longshot's tests/test_wrote_regions.cpp's (GPL-3.0, as this repo) drawn-parts block; tools/hookshot/drawn_writeback_test.py
// compiles it with -I <patched source>/gpu/vk (the Linux AppImage ships no tests/).
#include "gpu_write_history.h"

#include <cstdio>
#include <utility>
#include <vector>

#define CHECK(c)                                                                     \
    do {                                                                             \
        if (!(c)) {                                                                  \
            std::fprintf(stderr, "%s:%d: not true: %s\n", __FILE__, __LINE__, #c); \
            return 1;                                                                \
        }                                                                            \
    } while (0)

int main() {
    // A write reports the part of it over each live image the GPU drew, and only those: an image only made (never
    // drawn), a forgotten one and the bytes outside every image are not reported
    mkwvk::GpuWriteHistory drawn_parts;
    std::vector<std::pair<uint64_t, uint64_t>> drawn;
    drawn_parts.watch(1, 0x1000, 0x3000);   // drawn below
    drawn_parts.watch(2, 0x5000, 0x6000);   // only made
    drawn_parts.watch(3, 0x8000, 0x9000);   // drawn, then forgotten
    drawn_parts.drew(1, 0x1000, 0x3000, 4);
    drawn_parts.drew(3, 0x8000, 0x9000, 4);
    drawn_parts.forget(3, 0x8000, 0x9000);
    drawn_parts.record(0x2000, 0xA000, 5, 0, &drawn);
    CHECK(drawn.size() == 1 && drawn[0].first == 0x2000 && drawn[0].second == 0x3000);
    drawn.clear();
    drawn_parts.record(0x0, 0x1800, 6, 0, &drawn);
    CHECK(drawn.size() == 1 && drawn[0].first == 0x1000 && drawn[0].second == 0x1800);
    drawn.clear();
    drawn_parts.record(0x5000, 0x6000, 7, 0, &drawn);
    CHECK(drawn.empty());
    drawn_parts.record(0x1000, 0x3000, 8);   // (no list given: as before)
    drawn_parts.complete(8);
    CHECK(drawn_parts.newest(0x1000, 0x3000, 1) == 5);
    std::puts("PASS drawn parts");
    return 0;
}
