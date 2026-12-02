/* SPDX-License-Identifier: GPL-3.0-only */
#define BEATBOX 1
#define main upstream_storage_tests
#include "storage_test.c"
#undef main
#include <assert.h>

int main(int argc, char **argv)
{
    static uint8_t initial[sizeof nor];
    uint8_t a[] = {11, 12, 13}, b[] = {20, 30, 40}, out[3];
    memset(nor, 255, sizeof nor);
    if (argc == 2) {
        FILE *f = fopen(argv[1], "rb");
        assert(f && fread(nor, 1, sizeof nor, f) == sizeof nor);
        fclose(f);
    } else {
        memcpy(nor + st_sector(OBJ_SETTINGS, 0), "FELU", 4);
        memcpy(nor + st_sector(OBJ_AUTOSAVE, 1), "FELU", 4);
    }
    /* Foreign named slot even if only the end of its second copy contains data. */
    nor[st_sector(OBJ_PROJECT0, 1) + 4095] = 77;
    memcpy(initial, nor, sizeof nor);
    assert(st_save(OBJ_AUTOSAVE, a, sizeof a) == BB_STORE_OCCUPIED);
    assert(st_save(OBJ_SETTINGS, a, sizeof a) == BB_STORE_OCCUPIED);
    assert(st_save(OBJ_PROJECT0, a, sizeof a) == BB_STORE_OCCUPIED);
    assert(st_save(OBJ_PROJECT0, a, 0) == BB_STORE_OCCUPIED);
    assert(memcmp(nor, initial, sizeof nor) == 0);
    unsigned free_slot = OBJ_PROJECT0 + 1;
    assert(st_save(free_slot, a, sizeof a) == 0);
    fail_after = 2;
    assert(st_save(free_slot, b, sizeof b) != 0);
    fail_after = -1;
    memset(bb_store_state, 0, sizeof bb_store_state);
    assert(st_load(free_slot, out, sizeof out) == 3 && memcmp(out, a, 3) == 0);
    assert(st_save(free_slot, b, sizeof b) == 0);
    memset(bb_store_state, 0, sizeof bb_store_state);
    assert(st_load(free_slot, out, sizeof out) == 3 && memcmp(out, b, 3) == 0);
    for (uint32_t i = 0; i < sizeof nor; i++)
        if (!(i >= st_sector(free_slot, 0) && i < st_sector(free_slot, 1) + ST_SECTOR))
            assert(nor[i] == initial[i]);
    memset(nor, 255, sizeof nor);
    memset(bb_store_state, 0, sizeof bb_store_state);
    for (unsigned obj = 0; obj < OBJ_COUNT; obj++) {
        assert(st_save(obj, a, sizeof a) == 0);
        assert(st_load(obj, out, sizeof out) == 3 && memcmp(out, a, 3) == 0);
    }
    puts("PASS: foreign settings, autosave, occupied slot and data preserved across failed writes; own slot recall, power-cut retry and fresh autosave pass.");
    return 0;
}
