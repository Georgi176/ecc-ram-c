#include "ecc_ram.h"

#include <string.h>

/* Data bit positions (1-indexed) inside 12-bit Hamming block: 3,5,6,7,9,10,11,12 */
static const uint8_t DATA_POS[8] = {3, 5, 6, 7, 9, 10, 11, 12};

static uint8_t get_pos(uint16_t cw, uint8_t pos1) {
    return (uint8_t)((cw >> (pos1 - 1U)) & 1U);
}

static uint16_t set_pos(uint16_t cw, uint8_t pos1, uint8_t val) {
    if (val != 0U) {
        return (uint16_t)(cw | (1U << (pos1 - 1U)));
    }
    return (uint16_t)(cw & ~(1U << (pos1 - 1U)));
}

uint16_t ecc_encode_byte(uint8_t data) {
    uint16_t cw = 0U;
    for (uint8_t i = 0; i < 8U; ++i) {
        cw = set_pos(cw, DATA_POS[i], (uint8_t)((data >> i) & 1U));
    }

    /* Compute Hamming parity bits at positions 1, 2, 4, 8 */
    for (uint8_t p = 1U; p <= 8U; p = (uint8_t)(p << 1U)) {
        uint8_t parity = 0U;
        for (uint8_t pos = 1U; pos <= 12U; ++pos) {
            if (pos != p && (pos & p) != 0U) {
                parity ^= get_pos(cw, pos);
            }
        }
        cw = set_pos(cw, p, parity);
    }

    /* Overall even parity bit at bit index 12 (position 13) */
    uint8_t overall = 0U;
    for (uint8_t pos = 1U; pos <= 12U; ++pos) {
        overall ^= get_pos(cw, pos);
    }
    if (overall != 0U) {
        cw |= (uint16_t)(1U << 12U);
    }
    return cw;
}

EccStatus ecc_decode_byte(uint16_t codeword, uint8_t *data_out, uint16_t *repaired_out) {
    uint8_t syndrome = 0U;
    for (uint8_t p = 1U; p <= 8U; p = (uint8_t)(p << 1U)) {
        uint8_t parity = 0U;
        for (uint8_t pos = 1U; pos <= 12U; ++pos) {
            if ((pos & p) != 0U) {
                parity ^= get_pos(codeword, pos);
            }
        }
        if (parity != 0U) {
            syndrome |= p;
        }
    }

    uint8_t overall = 0U;
    for (uint8_t bit = 0U; bit < 13U; ++bit) {
        overall ^= (uint8_t)((codeword >> bit) & 1U);
    }

    uint16_t fixed = codeword;
    EccStatus status = ECC_OK;

    if (syndrome == 0U && overall == 0U) {
        status = ECC_OK;
    } else if (syndrome == 0U && overall == 1U) {
        /* Single-bit error in overall parity bit 12 */
        fixed ^= (uint16_t)(1U << 12U);
        status = ECC_CORRECTED_SINGLE;
    } else if (syndrome != 0U && overall == 1U) {
        /* Single-bit error in positions 1..12 */
        if (syndrome <= 12U) {
            fixed ^= (uint16_t)(1U << (syndrome - 1U));
            status = ECC_CORRECTED_SINGLE;
        } else {
            return ECC_UNCORRECTABLE_DOUBLE;
        }
    } else {
        /* syndrome != 0 && overall == 0 -> double-bit error detected */
        return ECC_UNCORRECTABLE_DOUBLE;
    }

    uint8_t data = 0U;
    for (uint8_t i = 0; i < 8U; ++i) {
        if (get_pos(fixed, DATA_POS[i]) != 0U) {
            data |= (uint8_t)(1U << i);
        }
    }
    if (data_out != NULL) {
        *data_out = data;
    }
    if (repaired_out != NULL) {
        *repaired_out = fixed;
    }
    return status;
}

void ecc_mem_init(EccMemory *mem) {
    memset(mem, 0, sizeof(*mem));
    const uint16_t zero_cw = ecc_encode_byte(0U);

    for (uint16_t f = 0; f < ECC_PHYS_FRAMES; ++f) {
        for (uint32_t i = 0; i < ECC_PAGE_SIZE; ++i) {
            mem->frames[f].words[i] = zero_cw;
        }
    }
    for (uint16_t vp = 0; vp < ECC_VIRTUAL_PAGES; ++vp) {
        mem->page_table[vp] = vp;
        mem->frames[vp].in_use = true;
    }
}

static bool migrate_and_quarantine_page(EccMemory *mem, uint16_t vpage) {
    const uint16_t old_frame_idx = mem->page_table[vpage];
    uint16_t spare_idx = ECC_PHYS_FRAMES;

    for (uint16_t f = 0; f < ECC_PHYS_FRAMES; ++f) {
        if (!mem->frames[f].in_use && !mem->frames[f].quarantined) {
            spare_idx = f;
            break;
        }
    }
    if (spare_idx == ECC_PHYS_FRAMES) {
        return false; /* No spare frames left */
    }

    EccPhysFrame *src = &mem->frames[old_frame_idx];
    EccPhysFrame *dst = &mem->frames[spare_idx];

    /* Copy and scrub every word during live migration */
    for (uint32_t i = 0; i < ECC_PAGE_SIZE; ++i) {
        uint8_t byte_val = 0U;
        uint16_t repaired = 0U;
        const EccStatus st = ecc_decode_byte(src->words[i], &byte_val, &repaired);
        if (st == ECC_OK || st == ECC_CORRECTED_SINGLE) {
            dst->words[i] = repaired;
        } else {
            dst->words[i] = src->words[i];
        }
    }

    dst->in_use = true;
    dst->quarantined = false;
    dst->single_bit_faults = 0U;

    src->in_use = false;
    src->quarantined = true;

    mem->page_table[vpage] = spare_idx;
    mem->stats.pages_migrated += 1U;
    mem->stats.frames_quarantined += 1U;
    return true;
}

EccStatus ecc_mem_write(EccMemory *mem, uint32_t vaddr, uint8_t value) {
    const uint32_t vpage = vaddr / ECC_PAGE_SIZE;
    const uint32_t offset = vaddr % ECC_PAGE_SIZE;
    if (vpage >= ECC_VIRTUAL_PAGES) {
        return ECC_ERR_BOUNDS;
    }
    const uint16_t pframe = mem->page_table[vpage];
    mem->frames[pframe].words[offset] = ecc_encode_byte(value);
    mem->stats.writes += 1U;
    return ECC_OK;
}

EccStatus ecc_mem_read(EccMemory *mem, uint32_t vaddr, uint8_t *value_out) {
    const uint32_t vpage = vaddr / ECC_PAGE_SIZE;
    const uint32_t offset = vaddr % ECC_PAGE_SIZE;
    if (vpage >= ECC_VIRTUAL_PAGES) {
        return ECC_ERR_BOUNDS;
    }
    const uint16_t pframe = mem->page_table[vpage];
    EccPhysFrame *frame = &mem->frames[pframe];
    mem->stats.reads += 1U;

    uint16_t repaired = 0U;
    const EccStatus st = ecc_decode_byte(frame->words[offset], value_out, &repaired);
    if (st == ECC_CORRECTED_SINGLE) {
        frame->words[offset] = repaired;
        frame->single_bit_faults += 1U;
        mem->stats.corrected_single_bit += 1U;
        if (frame->single_bit_faults >= ECC_QUARANTINE_THRESHOLD) {
            (void)migrate_and_quarantine_page(mem, (uint16_t)vpage);
        }
    } else if (st == ECC_UNCORRECTABLE_DOUBLE) {
        mem->stats.uncorrectable_double_bit += 1U;
    }
    return st;
}

bool ecc_inject_bitflip(EccMemory *mem, uint32_t vaddr, uint8_t bit_index) {
    const uint32_t vpage = vaddr / ECC_PAGE_SIZE;
    const uint32_t offset = vaddr % ECC_PAGE_SIZE;
    if (vpage >= ECC_VIRTUAL_PAGES || bit_index >= 13U) {
        return false;
    }
    const uint16_t pframe = mem->page_table[vpage];
    mem->frames[pframe].words[offset] ^= (uint16_t)(1U << bit_index);
    return true;
}

uint32_t ecc_mem_scrub_all(EccMemory *mem) {
    uint32_t repaired_count = 0U;
    for (uint16_t vp = 0; vp < ECC_VIRTUAL_PAGES; ++vp) {
        for (uint32_t off = 0; off < ECC_PAGE_SIZE; ++off) {
            uint8_t dummy = 0U;
            const EccStatus st = ecc_mem_read(mem, (uint32_t)vp * ECC_PAGE_SIZE + off, &dummy);
            if (st == ECC_CORRECTED_SINGLE) {
                repaired_count += 1U;
            }
        }
    }
    return repaired_count;
}
