/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Leo Kuroshita (@kurogedelic), Hügelton Instruments */
/* Persistent storage on the SPI NOR.
 *
 * Every object has an A/B sector pair. A save goes to the copy that is not
 * the current one: erase the sector, program the payload (from offset 256),
 * then the 32-byte header at offset 0 last. The header is the commit record;
 * on load the valid copy with the highest seq wins, so a torn write leaves
 * the previous copy in charge.
 *
 * Flash access goes through three hooks (also used by the host test):
 *   st_read(off, dst, n)   st_erase(off)   st_prog(off, src, n)
 */
#if BEATBOX
#define ST_MAGIC 0x5342424Cu                   /* LBBS, Beatbox-owned A/B settings, sounds and songs */
#define BB_OWNER_OFF 32u                       /* after the commit header and before side records */
#define BB_OWNER_TAG 0x42424C31u
#define BB_STORE_OCCUPIED (-8)
#else
#define ST_MAGIC 0x554C4546u                   /* "FELU" */
#endif
#define ST_SECTOR 4096u
#define ST_PAYLOAD_OFF 256u
#define ST_PAYLOAD_MAX (ST_SECTOR - ST_PAYLOAD_OFF)

/* flash map (FL_DATA 0x97000..0xDFFFF, FL_GLOB 0xFC000..): settings 0xFC000 / 0xFD000, projects
 * 0x97000..0x9EFFF, user sample slots 0xA0000..0xDBFFF (eng_sample.c), user preset banks 0xDC000..0xDFFFF
 * (upreset.c); the working project (autosave, project.c): copy A 0x9F000, copy B 0xFE000 (the two sectors
 * left: A/B needs no two neighbours); the FM6 patch bank (fm6_bank.c, SLOOP 2.4): 0xE5000 / 0xE6000, the first
 * two sectors of the free 0xE5000..0xFBFFF after the update staging (FL_FM6, fm1_flash.h) */
enum { OBJ_SETTINGS, OBJ_PROJECT0, OBJ_UPRESET0 = OBJ_PROJECT0 + 4, OBJ_AUTOSAVE = OBJ_UPRESET0 + 2, OBJ_FM6BANK, OBJ_COUNT };

typedef struct {
    uint32_t magic;
    uint16_t type, slot;
    uint32_t seq, len, crc, rsv[2];
    uint32_t hcrc;
} st_hdr_t;

static int st_read(uint32_t off, void *dst, uint32_t n);
static int st_erase(uint32_t off);
static int st_prog(uint32_t off, const void *src, uint32_t n);

static uint32_t st_crc32(const void *p, uint32_t n)   /* zlib CRC-32, 4 bits per step */
{
    static const uint32_t T[16] = {
        0x00000000u, 0x1DB71064u, 0x3B6E20C8u, 0x26D930ACu, 0x76DC4190u, 0x6B6B51F4u, 0x4DB26158u, 0x5005713Cu,
        0xEDB88320u, 0xF00F9344u, 0xD6D6A3E8u, 0xCB61B38Cu, 0x9B64C2B0u, 0x86D3D2D4u, 0xA00AE278u, 0xBDBDF21Cu};
    const uint8_t *b = p;
    uint32_t c = 0xFFFFFFFFu;
    while (n--) {
        c ^= *b++;
        c = (c >> 4) ^ T[c & 15u];
        c = (c >> 4) ^ T[c & 15u];
    }
    return ~c;
}

#if BEATBOX
static uint32_t bb_resume_base;
#endif
static uint32_t st_sector(uint32_t obj, uint32_t copy)  /* flash offset of copy A (0) / B (1) */
{
    if (obj == OBJ_SETTINGS)
        return 0xFC000u + copy * ST_SECTOR;
#if BEATBOX
    if (obj == OBJ_AUTOSAVE && bb_resume_base)
        return bb_resume_base + copy * ST_SECTOR;
#endif
    if (obj == OBJ_AUTOSAVE)
        return copy ? 0xFE000u : 0x9F000u;
    if (obj == OBJ_FM6BANK)
        return 0xE5000u + copy * ST_SECTOR;
    if (obj >= OBJ_UPRESET0 && obj < OBJ_AUTOSAVE)
        return 0xDC000u + (obj - OBJ_UPRESET0) * 2u * ST_SECTOR + copy * ST_SECTOR;
    return 0x97000u + (obj - OBJ_PROJECT0) * 2u * ST_SECTOR + copy * ST_SECTOR;
}

#if BEATBOX
/* Clipper shares this physical store. Claim an A/B pair only when each sector is
 * blank or already ours. A separate ownership marker survives a torn body write;
 * the commit header still goes last so the ordinary A/B recovery rules apply. */
static uint8_t bb_store_state[OBJ_COUNT];       /* 0 unknown, 1 available, 2 occupied */
static int beatbox_storage_writable(uint32_t obj)
{
    if (obj >= OBJ_COUNT) return 0;
    if (bb_store_state[obj]) return bb_store_state[obj] == 1u;
    for (uint32_t c = 0; c < 2; c++) {
        uint32_t base = st_sector(obj, c), marker[2];
        if (st_read(base + BB_OWNER_OFF, marker, sizeof marker)) return 0;
        if (marker[0] == BB_OWNER_TAG && marker[1] == ~BB_OWNER_TAG) continue;
        for (uint32_t off = 0; off < ST_SECTOR; off += 256u) {
            uint32_t words[64];
            if (st_read(base + off, words, sizeof words)) return 0;
            for (uint32_t j = 0; j < 64; j++)
                if (words[j] != 0xFFFFFFFFu) {
                    bb_store_state[obj] = 2;
                    return 0;
                }
        }
    }
    bb_store_state[obj] = 1;
    return 1;
}
#endif
static uint8_t st_buf[ST_PAYLOAD_MAX] __attribute__((aligned(4)));

static int st_head(uint32_t obj, uint32_t copy, st_hdr_t *h)   /* commit record valid: 0 */
{
    if (obj >= OBJ_COUNT || copy > 1u)
        return -1;
    if (st_read(st_sector(obj, copy), h, sizeof *h))
        return -1;
    if (h->magic != ST_MAGIC || h->type != obj || h->slot != copy || h->len > ST_PAYLOAD_MAX ||   /* (slot: the copy
                                                     * it was written to; after Felucca 1.0) */
        h->hcrc != st_crc32(h, sizeof *h - 4u))
        return -1;
    return 0;
}

static int st_body(uint32_t obj, uint32_t copy, const st_hdr_t *h)   /* payload -> st_buf, CRC ok: 0 */
{
    if (st_read(st_sector(obj, copy) + ST_PAYLOAD_OFF, st_buf, h->len) || st_crc32(st_buf, h->len) != h->crc)
        return -1;
    return 0;
}

/* the current copy: the valid one with the highest seq (A on a tie), -1 when
 * neither is valid. Headers first, so only the winner's payload is read (it
 * is left in st_buf); *h gets its header. */
static int st_current(uint32_t obj, st_hdr_t *h)
{
    st_hdr_t a, b;
    int va = st_head(obj, 0, &a) == 0, vb = st_head(obj, 1, &b) == 0;
    if (vb && (!va || b.seq > a.seq)) {
        if (st_body(obj, 1, &b) == 0) {
            *h = b;
            return 1;
        }
        vb = 0;
    }
    if (va && st_body(obj, 0, &a) == 0) {
        *h = a;
        return 0;
    }
    if (vb && st_body(obj, 1, &b) == 0) {
        *h = b;
        return 1;
    }
    return -1;
}

/* load object into dst (up to max bytes); returns the length, or -1 */
static int st_load(uint32_t obj, void *dst, uint32_t max)
{
    uint32_t i;
    st_hdr_t h;
    if (st_current(obj, &h) < 0)
        return -1;
    if (h.len > max)
        h.len = max;
    for (i = 0; i < h.len; i++)
        ((uint8_t *)dst)[i] = st_buf[i];
    return (int)h.len;
}

/* 0.7 (SLOOP 2.7's layout): a side record in a copy's own sector, between the header (0..31) and the payload (256..):
 * bytes ST_SIDE_OFF.. carry what an older version must never see in the payload (it checks the payload's exact length).
 * st_save3 programs st_side there with the payload, before the header, so it is committed with its copy; an older save
 * leaves the area erased (0xFF), and the record goes with that copy. The record checks itself (project.c: a magic and
 * a CRC; SLOOP's has its own magic: each firmware reads only its own) */
#define ST_SIDE_OFF 64u
#define ST_SIDE_MAX (ST_PAYLOAD_OFF - ST_SIDE_OFF)
static const void *st_side;                         /* the next save's side record (0: none), for one save */
static uint32_t st_side_len;
/* (Clipper 1.0) a tail: bytes right after the payload, in the rest of the copy's sector, outside the payload's length
 * and CRC (an older version reads the payload as before and never sees them; its save erases them). The tail checks
 * itself (upreset.c: a magic and a CRC) */
static const void *st_tail;                         /* the next save's tail (0: none), for one save */
static uint32_t st_tail_len;
_Static_assert(sizeof(st_hdr_t) <= ST_SIDE_OFF, "the side record starts after the header");
/* the current copy's side bytes (n <= ST_SIDE_MAX) into dst: 0, or -1 (no valid copy) */
static int st_side_load(uint32_t obj, void *dst, uint32_t n)
{
    st_hdr_t h;
    int c = st_current(obj, &h);
    if (c < 0 || n > ST_SIDE_MAX)
        return -1;
    return st_read(st_sector(obj, (uint32_t)c) + ST_SIDE_OFF, dst, n) ? -1 : 0;
}
/* (1.0) the current copy's tail (n bytes after its payload) into dst: 0, or -1 (no valid copy, no room) */
static int st_tail_load(uint32_t obj, void *dst, uint32_t n)
{
    st_hdr_t h;
    int c = st_current(obj, &h);
    if (c < 0 || h.len + n > ST_PAYLOAD_MAX)
        return -1;
    return st_read(st_sector(obj, (uint32_t)c) + ST_PAYLOAD_OFF + h.len, dst, n) ? -1 : 0;
}

/* an object in up to three parts, src then src2 then src3 (SLOOP 2.5: the settings and the SYN kits after them; SLOOP
 * 2.6: then its MIDI settings, which Clipper keeps as they are: project.c set_tail) */
static int st_save3(uint32_t obj, const void *src, uint32_t len, const void *src2, uint32_t len2, const void *src3,
                    uint32_t len3)
{
    uint32_t seq, base, off;
    int cur, rc;
    st_hdr_t h;
    if (obj >= OBJ_COUNT || len + len2 + len3 > ST_PAYLOAD_MAX)
        return -1;
#if BEATBOX
    if (!beatbox_storage_writable(obj))
        return BB_STORE_OCCUPIED;
#endif
    cur = st_current(obj, &h);
    seq = cur < 0 ? 0u : h.seq;
    base = st_sector(obj, cur == 0 ? 1u : 0u);       /* write the other copy */
    for (off = 0; off < len; off++)
        st_buf[off] = ((const uint8_t *)src)[off];    /* the driver wants RAM sources */
    for (off = 0; off < len2; off++)
        st_buf[len + off] = ((const uint8_t *)src2)[off];
    len += len2;
    for (off = 0; off < len3; off++)
        st_buf[len + off] = ((const uint8_t *)src3)[off];
    len += len3;
    {   /* (1.0) the tail right after the payload, programmed with it (whole pages: none wraps) */
        uint32_t tl = st_tail && st_tail_len && len + st_tail_len <= ST_PAYLOAD_MAX ? st_tail_len : 0u, all = len + tl;
        for (off = 0; off < tl; off++)
            st_buf[len + off] = ((const uint8_t *)st_tail)[off];
        if ((rc = st_erase(base)) != 0)
            return rc;
#if BEATBOX
        uint32_t marker[2] = {BB_OWNER_TAG, ~BB_OWNER_TAG};
        if ((rc = st_prog(base + BB_OWNER_OFF, marker, sizeof marker)) != 0)
            return rc;
#endif
        for (off = 0; off < all; off += 256u) {
            uint32_t n = all - off > 256u ? 256u : all - off;
            if ((rc = st_prog(base + ST_PAYLOAD_OFF + off, st_buf + off, n)) != 0)
                return rc;
        }
    }
    if (st_side && st_side_len && st_side_len <= ST_SIDE_MAX) {   /* (0.7) the side record, before the header */
        uint8_t sb[ST_SIDE_MAX];
        memcpy(sb, st_side, st_side_len);              /* (the driver wants RAM sources) */
        if ((rc = st_prog(base + ST_SIDE_OFF, sb, st_side_len)) != 0)
            return rc;
    }
    h.magic = ST_MAGIC;
    h.type = (uint16_t)obj;
    h.slot = (uint16_t)(cur == 0 ? 1 : 0);
    h.seq = seq + 1u;
    h.len = len;
    h.crc = st_crc32(st_buf, len);
    h.rsv[0] = h.rsv[1] = 0xFFFFFFFFu;
    h.hcrc = st_crc32(&h, sizeof h - 4u);
    if ((rc = st_prog(base, &h, sizeof h)) != 0)       /* the commit record, last */
        return rc;
    {   /* read back: a write-protected or failing part must not report SAVED */
        st_hdr_t chk;
        uint32_t c = cur == 0 ? 1u : 0u;
        if (st_head(obj, c, &chk) || memcmp(&chk, &h, sizeof h) || st_body(obj, c, &chk))   /* the whole record */
            return -7;
    }
    return 0;
}
static int st_save2(uint32_t obj, const void *src, uint32_t len, const void *src2, uint32_t len2)
{
    return st_save3(obj, src, len, src2, len2, 0, 0);
}
static int st_save(uint32_t obj, const void *src, uint32_t len) { return st_save2(obj, src, len, 0, 0); }
#if BEATBOX
#include "beatbox_user_store.c"

/* Original autosave sectors can belong to another firmware. On units
 * with an existing Mashine U01-U08 region, use two spare sectors in
 * that owned region. Do not claim sample space merely by playing. */
static int bb_resume_storage(void)
{
    if (beatbox_storage_writable(OBJ_AUTOSAVE)) return 1;
    if (bb_resume_base || bb_store_state[OBJ_AUTOSAVE] != 2u) return 0;
    if (bb_scan_regions()) return 0;
    int owned = -1;
    for (unsigned i = 0; i < BB_USER_REGIONS; i++)
        if (bb_region_state[i] == BB_OWNED) {
            if (owned >= 0) return 0;
            owned = (int)i;
        }
    if (owned < 0) return 0;
    bb_resume_base = bb_region_base((uint32_t)owned) + 17u * ST_SECTOR;
    bb_store_state[OBJ_AUTOSAVE] = 0;
    return beatbox_storage_writable(OBJ_AUTOSAVE);
}
#endif
