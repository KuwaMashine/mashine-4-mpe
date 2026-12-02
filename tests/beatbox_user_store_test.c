/* SPDX-License-Identifier: GPL-3.0-only */
/* Independent mock of the device's one-megabyte NOR, including cuts halfway
 * through an erase or a page program and complete power-cycle cache resets. */
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static uint8_t nor[0x100000], initial[sizeof nor], checkpoint[sizeof nor];
static int cut_at = -1, writes;
static uint32_t bad_read = UINT32_MAX;
static int st_read(uint32_t off, void *dst, uint32_t n)
{
    assert(n <= sizeof nor && off <= sizeof nor - n);
    if (bad_read >= off && bad_read - off < n) return -1;
    memcpy(dst, nor + off, n); return 0;
}
static int st_erase(uint32_t off)
{
    assert(!(off % 4096) && off >= 0xA0000 && off < 0xDC000);
    int cut = writes++ == cut_at;
    memset(nor + off, 255, cut ? 2048 : 4096);
    return cut ? -1 : 0;
}
static int st_prog(uint32_t off, const void *src, uint32_t n)
{
    assert(off >= 0xA0000 && off + n <= 0xDC000 && (off & 255u) + n <= 256u);
    int cut = writes++ == cut_at;
    const uint8_t *p = src;
    for (uint32_t i = 0; i < (cut ? n / 2 : n); ++i) nor[off+i] &= p[i];
    return cut ? -1 : 0;
}
#include "../firmware/src/storage.c"

static uint8_t song[BB_USER_BYTES], result[BB_USER_BYTES];
static void boot(void)
{
    memset(bb_region_state, 0, sizeof bb_region_state);
    memset(bb_user_index, 0, sizeof bb_user_index);
    cut_at = -1; writes = 0; bad_read = UINT32_MAX;
}
static void payload(uint32_t seed)
{
    for (unsigned i = 0; i < sizeof song; ++i) {
        seed = 1664525u * seed + 1013904223u;
        song[i] = (uint8_t)(seed >> 24);
    }
}
static void verify(unsigned slot, unsigned seed, const char *name)
{
    payload(seed);
    assert(bb_user_used(slot) == 1 && strcmp(bb_user_name(slot), name) == 0);
    assert(!bb_user_read(slot, result) && !memcmp(song, result, sizeof song));
}
static void restore(void) { memcpy(nor, checkpoint, sizeof nor); boot(); }

int main(int argc, char **argv)
{
    memset(nor, 255, sizeof nor);
    if (argc == 2) {
        FILE *f = fopen(argv[1], "rb");
        assert(f && fread(nor, 1, sizeof nor, f) == sizeof nor && fgetc(f) == EOF);
        fclose(f);
    } else {
        /* Legacy preset, project, staging and sample 4 data outside our candidates. */
        nor[0x99873] = 19; nor[0xDC450] = 83; nor[0xE0091] = 7; nor[0xEF001] = 22;
    }
    memcpy(initial, nor, sizeof nor);
    boot();
    for (unsigned i = 0; i < 16; ++i) assert(bb_user_used(i) == 0);
    assert(!writes);
    for (unsigned i = 0; i < 16; ++i) {
        unsigned slot = i ^ 8;  /* Prove physical allocation can occur in reverse order. */
        char name[12]; snprintf(name, sizeof name, "SONG %02u", slot+1);
        payload(slot + 100);
        assert(!bb_user_save(slot, name, song)); verify(slot, slot+100, name);
    }
    boot();
    for (unsigned slot = 0; slot < 16; ++slot) {
        char name[12]; snprintf(name, sizeof name, "SONG %02u", slot+1);
        verify(slot, slot+100, name);
    }
    int first = bb_group_region(0, 0), second = bb_group_region(1, 0);
    assert(first >= 0 && second >= 0 && first != second);
    for (unsigned j=0; j<sizeof nor; ++j) {
        uint32_t p = j - bb_region_base(first), q = j - bb_region_base(second);
        if ((p >= sizeof(bb_region_hdr_t) && (p < ST_SECTOR || p >= 17*ST_SECTOR)) &&
            (q >= sizeof(bb_region_hdr_t) && (q < ST_SECTOR || q >= 17*ST_SECTOR)))
            assert(nor[j] == initial[j]);
    }
    puts("16 names and complete 3840-byte sets survive a cold start; original samples, projects and remaining flash preserved");
    /* Both copies now contain valid generations. Retrying after a cut must
     * write the inactive sector even if the interrupted erase damaged its header. */
    payload(300); assert(!bb_user_save(3,"OLD VERSION",song));
    memcpy(checkpoint, nor, sizeof nor);
    for (int operation=0; operation<17; ++operation) {
        restore(); payload(400); cut_at=operation;
        assert(bb_user_save(3,"NEW VERSION",song)<0);
        boot(); verify(3,300,"OLD VERSION"); verify(2,102,"SONG 03");
        payload(400); assert(!bb_user_save(3,"NEW VERSION",song)); boot(); verify(3,400,"NEW VERSION");
    }
    for (int operation=0; operation<2; ++operation) {
        restore(); cut_at=operation;
        assert(bb_user_clear(3)<0); boot(); verify(3,300,"OLD VERSION");
    }
    restore(); assert(!bb_user_clear(3)); boot();
    assert(!bb_user_used(3) && !*bb_user_name(3) && bb_user_read(3,result)<0);
    writes=0; assert(!bb_user_clear(3) && !writes);
    payload(600); assert(!bb_user_save(3,"ELEVENCHARSplus",song)); boot(); verify(3,600,"ELEVENCHARS");
    puts("17 half-written update stages, two interrupted clear stages, durable empty and reuse all pass");
    restore();
    bb_set_hdr_t h;
    int copy = bb_set_current(first,3,&h,result);
    assert(copy>=0);
    uint32_t latest=bb_set_base(first,3,(unsigned)copy);
    nor[latest+ST_PAYLOAD_OFF+3800]^=1; boot(); verify(3,103,"SONG 04");
    restore(); nor[latest+20]^=1; boot(); verify(3,103,"SONG 04");
    restore(); bad_read=latest+3; payload(600);
    assert(bb_user_save(3,"READ FAILED",song)<0 && !writes);
    puts("Damaged newest name or body falls back; flash read errors cannot turn an occupied slot into an erase");
    /* One half-written virgin claim has no project. Never touch it again;
     * use the other two completely erased legacy regions for both groups. */
    memset(nor,255,sizeof nor); boot(); cut_at=0; payload(700);
    assert(bb_user_save(0,"FIRST",song)<0); boot();
    uint8_t torn[16]; memcpy(torn,nor+0xA0000,sizeof torn);
    assert(!bb_user_save(0,"FIRST",song)); assert(!bb_user_save(15,"LAST",song)); boot();
    verify(0,700,"FIRST"); verify(15,700,"LAST"); assert(!memcmp(torn,nor+0xA0000,sizeof torn));
    memset(nor,255,sizeof nor); boot();
    nor[0xB3FFF]=0x11; nor[0xC7FFE]=0x22; /* foreign data only on last page: both samples protected */
    payload(72); assert(bb_user_used(2)==0); assert(!bb_user_save(2,"ONE BANK",song));
    memcpy(checkpoint,nor,sizeof nor); boot();
    assert(bb_user_used(8)==BB_STORE_OCCUPIED && bb_user_save(8,"NO SPACE",song)==BB_STORE_OCCUPIED);
    assert(memcmp(nor,checkpoint,sizeof nor)==0); verify(2,72,"ONE BANK");
    assert(bb_user_used(16)<0 && bb_user_clear(16)<0 && bb_user_read(16,result)<0);
    puts("Torn virgin claim, partially occupied 80 KiB sample regions, insufficient space and slot limits pass");
    return 0;
}
