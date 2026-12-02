/* SPDX-License-Identifier: GPL-3.0-only */
/* Two groups of eight named sets. A group exclusively claims one wholly erased
 * legacy 80 KiB sample region. Its first sector is an immutable ownership
 * record; each set then has its own two sectors. Sample 4 and P1..4 are outside
 * the candidate list. The lookup never depends on the order groups were saved. */
#define BB_USER_GROUPS 2u
#define BB_USER_REGIONS 3u
#define BB_USER_COUNT 16u
#define BB_USER_BYTES 3840u
#define BB_USER_REGION_SIZE (20u * ST_SECTOR)
#define BB_USER_REGION_MAGIC 0x34475242u /* BRG4 */
#define BB_USER_MAGIC 0x34535542u        /* BUS4 */

typedef struct {
    uint32_t magic, group, version, crc;
} bb_region_hdr_t;
typedef struct {
    uint32_t magic, seq, slot, length, crc;
    char name[12];
    uint32_t header_crc;
} bb_set_hdr_t;
_Static_assert(sizeof(bb_set_hdr_t) == 36 && BB_USER_BYTES == ST_PAYLOAD_MAX, "user set record layout");

enum { BB_UNSCANNED, BB_UNCLAIMED, BB_ERASED, BB_FOREIGN, BB_OWNED };
static uint8_t bb_region_state[BB_USER_REGIONS]; /* BB_OWNED + logical group */
static struct { uint8_t known, used; char name[12]; } bb_user_index[BB_USER_COUNT];

static uint32_t bb_region_base(uint32_t region)
{
    return 0xA0000u + region * BB_USER_REGION_SIZE;
}

static int bb_scan_regions(void)
{
    for (uint32_t i = 0; i < BB_USER_REGIONS; ++i) {
        if (bb_region_state[i]) continue;
        bb_region_hdr_t h;
        if (st_read(bb_region_base(i), &h, sizeof h)) return -1;
        if (h.magic == BB_USER_REGION_MAGIC && h.group < BB_USER_GROUPS && h.version == 1u &&
            h.crc == st_crc32(&h, sizeof h - 4u))
            bb_region_state[i] = BB_OWNED + (uint8_t)h.group;
        else
            bb_region_state[i] = h.magic == 0xFFFFFFFFu ? BB_UNCLAIMED : BB_FOREIGN;
    }
    return 0;
}

static int bb_region_erased(uint32_t region)
{
    uint32_t words[64];
    if (bb_region_state[region] == BB_UNCLAIMED) {
        for (uint32_t off = 0; off < BB_USER_REGION_SIZE; off += sizeof words) {
            if (st_read(bb_region_base(region) + off, words, sizeof words)) return -1;
            for (uint32_t j = 0; j < sizeof words / sizeof words[0]; ++j)
                if (words[j] != 0xFFFFFFFFu) {
                    bb_region_state[region] = BB_FOREIGN;
                    return 0;
                }
        }
        bb_region_state[region] = BB_ERASED;
    }
    return bb_region_state[region] == BB_ERASED;
}

/* A nonnegative result is a physical region. -2 means room for an unallocated
 * group (read-only query). -8 means no safe free region, or duplicate ownership. */
static int bb_group_region(uint32_t group, int claim)
{
    if (bb_scan_regions()) return -1;
    int found = -1;
    for (uint32_t i = 0; i < BB_USER_REGIONS; ++i)
        if (bb_region_state[i] == BB_OWNED + group) {
            if (found >= 0) return BB_STORE_OCCUPIED;
            found = (int)i;
        }
    if (found >= 0) return found;
    for (uint32_t i = 0; i < BB_USER_REGIONS; ++i) {
        int blank = bb_region_erased(i);
        if (blank < 0) return -1;
        if (!blank) continue;
        if (!claim) return -2;
        bb_region_hdr_t h = {BB_USER_REGION_MAGIC, group, 1u, 0}, check;
        h.crc = st_crc32(&h, sizeof h - 4u);
        /* Never erase a claim marker. A torn first claim cannot affect any
         * saved project: no body writes are allowed until its readback passes. */
        bb_region_state[i] = BB_UNSCANNED;
        uint32_t base = bb_region_base(i);
        if (st_prog(base, &h, sizeof h) || st_read(base, &check, sizeof check) || memcmp(&h, &check, sizeof h))
            return -1;
        bb_region_state[i] = BB_OWNED + (uint8_t)group;
        return (int)i;
    }
    return BB_STORE_OCCUPIED;
}

static uint32_t bb_set_base(int region, uint32_t slot, unsigned copy)
{
    return bb_region_base((uint32_t)region) + (1u + (slot % 8u) * 2u + copy) * ST_SECTOR;
}

/* A checksum-valid header and body must agree. A tombstone has zero length.
 * Read errors abort writes rather than mistaking an unreadable live copy for
 * an empty slot. On CRC damage the older complete generation can still win. */
static int bb_set_current(int region, uint32_t slot, bb_set_hdr_t *winner, void *dst)
{
    bb_set_hdr_t h[2];
    unsigned valid[2];
    for (unsigned c = 0; c < 2; ++c) {
        if (st_read(bb_set_base(region, slot, c), &h[c], sizeof h[c])) return -3;
        valid[c] = h[c].magic == BB_USER_MAGIC && h[c].slot == slot &&
                   (h[c].length == 0 || h[c].length == BB_USER_BYTES) && h[c].name[11] == 0 &&
                   h[c].header_crc == st_crc32(&h[c], sizeof h[c] - 4u);
    }
    unsigned newest = valid[1] && (!valid[0] || (int32_t)(h[1].seq - h[0].seq) > 0);
    for (unsigned pass = 0; pass < 2; ++pass) {
        unsigned c = newest ^ pass;
        if (!valid[c]) continue;
        if (h[c].length) {
            if (st_read(bb_set_base(region, slot, c) + ST_PAYLOAD_OFF, dst, BB_USER_BYTES)) return -3;
            if (st_crc32(dst, BB_USER_BYTES) != h[c].crc) continue;
        }
        *winner = h[c];
        return (int)c;
    }
    return -1;
}

static void bb_index_record(uint32_t slot, const bb_set_hdr_t *h)
{
    bb_user_index[slot].used = !!h->length;
    memcpy(bb_user_index[slot].name, h->name, sizeof h->name);
    bb_user_index[slot].known = 1;
}

static int bb_user_used(uint32_t slot)
{
    if (slot >= BB_USER_COUNT) return -1;
    if (bb_user_index[slot].known) return bb_user_index[slot].used;
    int region = bb_group_region(slot / 8u, 0);
    if (region < 0) return region == -2 ? 0 : region;
    bb_set_hdr_t h = {0};
    int current = bb_set_current(region, slot, &h, st_buf);
    if (current == -3) return -1;
    bb_index_record(slot, &h);
    return bb_user_index[slot].used;
}

static const char *bb_user_name(uint32_t slot)
{
    return bb_user_used(slot) == 1 ? bb_user_index[slot].name : "";
}

static int bb_user_read(uint32_t slot, void *project)
{
    if (slot >= BB_USER_COUNT || !project) return -1;
    int region = bb_group_region(slot / 8u, 0);
    if (region < 0) return -1;
    bb_set_hdr_t h;
    if (bb_set_current(region, slot, &h, project) < 0 || !h.length) return -1;
    bb_index_record(slot, &h);
    return 0;
}

static int bb_user_write(uint32_t slot, const char *name, const void *project)
{
    if (slot >= BB_USER_COUNT) return -1;
    int region = bb_group_region(slot / 8u, project != 0);
    if (region == -2 && !project) return 0;
    if (region < 0) return region;
    bb_set_hdr_t old = {0}, h = {0}, check;
    int current = bb_set_current(region, slot, &old, st_buf);
    if (current == -3) return -1;
    if (!project && !old.length) return 0;
    unsigned copy = current == 0 ? 1u : 0u;
    uint32_t base = bb_set_base(region, slot, copy);
    h.magic = BB_USER_MAGIC; h.seq = old.seq + 1u; h.slot = slot;
    if (project) {
        h.length = BB_USER_BYTES;
        h.crc = st_crc32(project, BB_USER_BYTES);
        for (unsigned i = 0; i < 11 && name && name[i]; ++i) {
            unsigned ch = (uint8_t)name[i];
            h.name[i] = (char)(ch >= 32 && ch <= 126 ? ch : '?');
        }
    }
    h.header_crc = st_crc32(&h, sizeof h - 4u);
    bb_user_index[slot].known = 0;
    if (st_erase(base)) return -1;
    for (uint32_t off = 0; off < h.length; off += 256u)
        if (st_prog(base + ST_PAYLOAD_OFF + off, (const uint8_t *)project + off, 256u)) return -1;
    if (st_prog(base, &h, sizeof h)) return -1;
    if (bb_set_current(region, slot, &check, st_buf) != (int)copy || memcmp(&check, &h, sizeof h)) return -1;
    bb_index_record(slot, &h);
    return 0;
}

static int bb_user_save(uint32_t slot, const char *name, const void *project)
{
    return project ? bb_user_write(slot, name, project) : -1;
}
static int bb_user_clear(uint32_t slot) { return bb_user_write(slot, 0, 0); }
