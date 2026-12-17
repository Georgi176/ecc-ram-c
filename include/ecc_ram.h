#ifndef ECC_RAM_H
#define ECC_RAM_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define ECC_PAGE_SIZE            64U
#define ECC_VIRTUAL_PAGES        16U
#define ECC_PHYS_FRAMES          24U /* 16 active + 8 hot-spare frames */
#define ECC_QUARANTINE_THRESHOLD 3U

typedef enum {
    ECC_OK = 0,
    ECC_CORRECTED_SINGLE,
    ECC_UNCORRECTABLE_DOUBLE,
    ECC_ERR_BOUNDS
} EccStatus;

typedef struct {
    uint16_t words[ECC_PAGE_SIZE]; /* 13-bit SEC-DED Hamming codewords */
    uint32_t single_bit_faults;
    bool in_use;
    bool quarantined;
} EccPhysFrame;

typedef struct {
    uint64_t reads;
    uint64_t writes;
    uint64_t corrected_single_bit;
    uint64_t uncorrectable_double_bit;
    uint64_t pages_migrated;
    uint64_t frames_quarantined;
} EccStats;

typedef struct {
    EccPhysFrame frames[ECC_PHYS_FRAMES];
    uint16_t page_table[ECC_VIRTUAL_PAGES]; /* vpage -> physical frame index */
    EccStats stats;
} EccMemory;

/* Core (13,8) SEC-DED Extended Hamming Codec */
uint16_t ecc_encode_byte(uint8_t data);
EccStatus ecc_decode_byte(uint16_t codeword, uint8_t *data_out, uint16_t *repaired_out);

/* Self-Healing Memory Controller with Predictive Quarantine */
void ecc_mem_init(EccMemory *mem);
EccStatus ecc_mem_write(EccMemory *mem, uint32_t vaddr, uint8_t value);
EccStatus ecc_mem_read(EccMemory *mem, uint32_t vaddr, uint8_t *value_out);

/* Fault injection (for testing/radiation simulation) */
bool ecc_inject_bitflip(EccMemory *mem, uint32_t vaddr, uint8_t bit_index);

/* Background adaptive memory scrubber */
uint32_t ecc_mem_scrub_all(EccMemory *mem);

#endif /* ECC_RAM_H */
