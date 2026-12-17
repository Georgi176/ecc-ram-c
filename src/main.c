#include "ecc_ram.h"

#include <stdio.h>

int main(void) {
    EccMemory mem;
    ecc_mem_init(&mem);

    printf("ASQ-ECC: Adaptive Self-Healing Memory Engine (SEC-DED + Predictive Quarantine)\n");
    printf("==============================================================================\n");

    const uint32_t vaddr = 10U; /* Virtual page 0 */
    (void)ecc_mem_write(&mem, vaddr, 0xA5U);
    printf("Wrote 0xA5 to vaddr=%u (mapped to physical frame %u)\n", vaddr, mem.page_table[0]);

    /* Simulate 3 cosmic-ray single-bit upsets on the same aging physical frame */
    for (uint8_t flip = 0; flip < 3U; ++flip) {
        ecc_inject_bitflip(&mem, vaddr, (uint8_t)(flip * 3U));
        uint8_t val = 0U;
        const EccStatus st = ecc_mem_read(&mem, vaddr, &val);
        printf("  SEU #%u -> Read status=%d | Recovered=0x%02X | Active phys frame=%u\n",
               (unsigned)(flip + 1U), (int)st, val, mem.page_table[0]);
    }

    printf("\nController Telemetry:\n");
    printf("  Corrected 1-bit faults : %llu\n", (unsigned long long)mem.stats.corrected_single_bit);
    printf("  Live pages migrated    : %llu\n", (unsigned long long)mem.stats.pages_migrated);
    printf("  Degraded frames retired: %llu\n", (unsigned long long)mem.stats.frames_quarantined);
    return 0;
}
