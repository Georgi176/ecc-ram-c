# ecc-ram-c

**Adaptive Self-Healing Memory Controller (SEC-DED Hamming ECC + Predictive Bit-Flip Quarantine) in C11**

![CI](https://github.com/Georgi176/ecc-ram-c/actions/workflows/ci.yml/badge.svg)

## Problem & Motivation

Single-Event Upsets (SEUs) caused by cosmic radiation, hardware aging, and voltage droop silently corrupt RAM in aerospace systems, rural hospital servers, and edge telemetry nodes. Standard ECC corrects 1-bit flips reactively, but degraded memory banks eventually accumulate 2-bit errors that cause unrecoverable crashes or silent medical/scientific data loss.

## Architectural Innovation

`ecc-ram-c` bridges **hardware Error-Correcting Code (ECC)** with **OS virtual-memory page tables** through **ASQ-ECC (Adaptive Scrubbing & Predictive Quarantine)**:

1. **Exhaustively Verified `(13,8)` SEC-DED Extended Hamming Codec**: Corrects every single-bit error across all 256 byte values and 13 bit positions, and detects double-bit errors deterministically.
2. **Per-Frame Fault Heat Tracking**: Tracks correctable single-bit faults per physical memory frame.
3. **Autonomous Live Page Migration & Quarantine**: Before a failing physical frame suffers an uncorrectable 2-bit fault, the controller scrubs and copies its contents to a hot-spare physical frame, atomically updates the virtual-to-physical page table, and permanently quarantines the degraded frame.

```text
Virtual Page 0 ---> [Page Table] ---> Phys Frame 0 (degrading: 3 single-bit SEUs)
                         |
                         +--> Live Scrub & Migrate --> Hot-Spare Frame 16 (healthy)
                                                       Phys Frame 0 -> QUARANTINED
```

## Build & Verify

```bash
cmake -B build && cmake --build build
ctest --test-dir build --output-on-failure
./build/ecc-ram
```

Compiled with `-std=c11 -Wall -Wextra -Wpedantic -Werror`, verified with `cppcheck` and `Valgrind` (0 leaks).
