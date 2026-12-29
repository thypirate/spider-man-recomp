/* Spider-Man: steady geometry (sm.enhancement.geometry).
 *
 * The framework's PGXP keeps the exact place and depth of every projected corner, for geometry without wobble and
 * textures with perspective. This mod is its switch (game.toml: pgxp_mod_only), so the launcher's Mods page turns it
 * on and off. Nothing happens while the feature is off. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cpu_state.h"
#include "mod_plugins.h"
#include "pgxp.h"

#define ID "sm.geometry"

/* Separate character and scenery submission counts from GPU lookups. */
static struct {
    unsigned actors, parts, alt, projections, saves, copies, grids, shared, faces;
    unsigned corners, exact, triangles, whole, failed, alt_faces, alt_corners, alt_exact, rejected;
    unsigned tested, missing, corrected, alt_corrected;
    unsigned fail_copy, fail_fields, fail_shadow, fail_capture, zero_z, zero_alt, saturated;
    unsigned world_points, grid_points, grid_faces, grid_fallback, grid_displaced, world_missing;
    unsigned scenery, scenery_exact, scenery_tri, scenery_whole, joined, part_grid;
} stats;
static int in_part, measure, light, world, world_path;
#define COUNT(field) do { if (measure) ++stats.field; } while (0)

/* The mesh uses byte indices. Joint copies address slots descending from
 * base + 0x1f38. Keep the two lifetimes separate, even at equal pixels. */
static PGXPNativeWord mesh[256], joints[1000];
static unsigned mesh_count, owner[1000];
static uint32_t actor_id;

/* The frame descriptor owns this list. Reuse retires only that list's
 * shadows. The fixed capacity is a host storage bound, never a guest address. */
enum { BANK_WORDS = 32768 };
static uint32_t published[2][BANK_WORDS], used[2], list_start, list_limit;
static int active_bank = -1;
static uint32_t join_list = 1;

static void begin_list(struct CPUState *cpu, uint32_t pc) {
    (void)cpu; (void)pc;
    ++join_list;
    if (!light || !pgxp_active()) return;
    world_path = 0;
    const uint32_t desc = psx_mod_read_word(0x800B54A8);
    int b = desc == 0x8009A6E4 ? 0 : desc == 0x8009A75C ? 1 : -1;
    active_bank = -1;
    if (b < 0) return;
    while (used[b]) pgxp_invalidate_word(published[b][--used[b]]);
    list_start = psx_mod_read_word(desc + 0x74) & 0xffffff;
    list_limit = psx_mod_read_word(0x800B4FE8) & 0xffffff;
    if (list_start && list_start < list_limit && list_limit <= 0x200000)
        active_bank = b;
}

/* A saturated projection can survive capture but fail the GPU's
 * truncation check. Resolve ambiguous coordinates now so that
 * every face using this vertex can fall back as a unit. */
static int capture_point(uint32_t at, uint32_t word, PGXPNativeWord *p) {
    if (!pgxp_native_capture_words(&at, &word, p, 1) || !p->word.valid) return 0;
    if ((int16_t)word != (p->word.x16 >> 16) ||
        (int16_t)(word >> 16) != (p->word.y16 >> 16)) {
        int32_t x, y;
        int sx = (int32_t)(word << 21) >> 21;
        int sy = (int32_t)(word << 5) >> 21;
        if (pgxp_peek_precise_vertex(at, word, sx, sy, &x, &y) != PGXP_SRC_DATAFLOW) {
            p->word.valid = 0;
            return 0;
        }
    }
    return 1;
}

static void transform(struct CPUState *cpu, uint32_t pc) {
    const uint32_t *r = cpu->gpr;
    if (!light || !in_part || !pgxp_active()) return;
    const int alt = in_part == 2;
    const uint32_t top = alt ? r[7] : r[11];
    const uint32_t at = alt ? r[3] : r[2];
    const uint32_t offset = at - (top - (alt ? 0x3f8 : 0x1f38));
    if (offset >= 256*8 || (offset & 7)) { COUNT(failed); return; }
    unsigned i = offset / 8;
    mesh_count = i + 1;
    PGXPNativeWord *p = &mesh[i];
    p->word.valid = 0;
    const unsigned flags = alt ? r[24] : r[25];
    if (alt ? (flags & 2) : (pc == 0x8007B998 || pc == 0x8007BBA0)) {
        COUNT(copies);
        const uint32_t src = alt ? r[8] : r[9];
        const uint32_t back = top - src;
        if (!(back & 7) && back / 8 < 1000 && owner[back / 8] == actor_id &&
            joints[back / 8].word.value == psx_mod_read_word(src))
            *p = joints[back / 8];
        if (!p->word.valid) COUNT(fail_copy);
    } else {
        COUNT(projections);
        /* SXY2 just went to 0(v0). Never accept the projection calculated
         * but discarded on the copy path. Save bit 0 before t9 changes. */
        /* On the scratchpad path t2 may already have been adjusted by
         * widescreen. Read the stored clip flags and undo a2's decrement. */
        const uint32_t word = alt ? psx_mod_read_word(at) : r[13];
        if (pgxp_store_flagged_gte_sxy(at, 14, cpu->gte_data[14], word)) {
            capture_point(at, word, p);
            if (!p->word.valid) COUNT(fail_capture);
        } else if (measure) {
            if ((cpu->gte_data[14] ^ word) & 0x07ff07ff) COUNT(fail_fields);
            else {
                COUNT(fail_shadow);
                if (!cpu->gte_data[19]) {
                    COUNT(zero_z);
                    if (alt) COUNT(zero_alt);
                }
                if (cpu->gte_ctrl[31] & 0x6000) COUNT(saturated);
            }
        }
        if (flags & 1) {
            COUNT(saves);
            const uint32_t back = top - (r[6] + (alt ? 8 : 0));
            if (!(back & 7) && back / 8 < 1000) {
                joints[back / 8] = *p;
                owner[back / 8] = actor_id;
            }
        }
    }
    if (!p->word.valid) COUNT(failed);
}

/* Same sign and magnitude policy as gte_nclip. The scratchpad builder
 * shifts both axes by two, so its double area is in sixteenths of a pixel.
 * Adjust the rounding shift instead of scaling a 32.32 product up. */
static int32_t screen_coord(int32_t value) {
    /* A packed shadow includes clip flags above the GPU's signed 11-bit
     * field. Keep the 16 fractional bits and sign-extend from bit 26. */
    return (int32_t)((uint32_t)value << 5) >> 5;
}

/* World meshes live in the same eight-byte table as character parts.
 * F278 pipelines the next RTPS before storing the previous SXY2, now
 * SXY1. F0BC appends a vertex created by near-plane clipping. */

static void world_vertex(struct CPUState *cpu, uint32_t pc) {
    if (!world || in_part || !pgxp_active()) return;
    const uint32_t *r = cpu->gpr;
    int scratch = pc == 0x8007F360;
    uint32_t at = scratch ? r[3] : pc == 0x8007F0BC ? r[22] :
                  pc == 0x8007C230 ? r[7] : r[2];
    uint32_t base = scratch ? 0x1F800000 : psx_mod_read_word(0x800B58F0);
    uint32_t offset = at - base;
    if (offset >= sizeof(mesh)/sizeof(mesh[0])*8 || (offset & 7)) return;
    unsigned i = offset / 8;
    if (!i) {
        world_path = 1 + scratch;
        mesh_count = 0;
    }
    if (world_path != 1 + scratch || i > mesh_count) return;
    mesh_count = i + 1;
    PGXPNativeWord *p = &mesh[i];
    p->word.valid = 0;
    unsigned reg = scratch ? 13 : 14;
    uint32_t word = psx_mod_read_word(at);
    if (pgxp_store_flagged_gte_sxy(at, reg, cpu->gte_data[reg], word))
        capture_point(at, word, p);
    COUNT(world_points);
}


static void winding(uint32_t *reg, const PGXPWordShadow *a, const PGXPWordShadow *b,
                    const PGXPWordShadow *c, int reverse, int alt) {
    int64_t ax = screen_coord(a->x16), ay = screen_coord(a->y16);
    int64_t cross = (screen_coord(b->x16) - ax) * (screen_coord(c->y16) - ay)
                  - (screen_coord(b->y16) - ay) * (screen_coord(c->x16) - ax);
    if (reverse) cross = -cross;
    const int32_t old = (int32_t)*reg;
    if (!cross || (old && (old < 0) == (cross < 0))) return;
    const unsigned shift = alt ? 28 : 32;
    const uint64_t mag = (uint64_t)(cross < 0 ? -cross : cross);
    uint64_t area = (mag + (1ull << (shift - 1))) >> shift;
    if (!area) area = 1;
    if (area > INT32_MAX) area = INT32_MAX;
    *reg = cross < 0 ? 0u - (uint32_t)area : (uint32_t)area;
    COUNT(corrected);
    if (alt) COUNT(alt_corrected);
}

static void visibility(struct CPUState *cpu, uint32_t pc) {
    int alt = pc != 0x8007C640;
    if (!light || !pgxp_active()) return;
    if (in_part ? in_part != 1 + alt : !world || world_path != 1 + alt) return;
    COUNT(tested);
    uint32_t *r = cpu->gpr;
    uint32_t indices = psx_mod_read_word(r[4] + 4);
    const PGXPWordShadow *p[4];
    for (unsigned i = 0; i < 4; ++i, indices >>= 8) {
        unsigned k = indices & 255;
        if (k >= mesh_count || !mesh[k].word.valid) {
            COUNT(missing);
            return;
        }
        p[i] = &mesh[k].word;
        /* Other emitters also call C4D8 with their own four points.
         * Verify the inputs before changing a winding decision. C5F4
         * stored the first word and C5F0 shifted the last three into
         * SXY0..2. The scratchpad path retains all four in s0..s3. */
        if (!in_part) {
            uint32_t input = alt ? r[16+i] : i ? cpu->gte_data[11+i] : psx_mod_read_word(r[2]+8);
            if (input != p[i]->value) {
                COUNT(missing);
                return;
            }
        }
    }
    /* C640 is after the optional pair of negations and before the
     * unconditional t4 flip. F4B8/F4D0 still have raw results. */
    int reverse = !alt && r[14] != 0;
    winding(&r[alt ? 14 : 25], p[0], p[1], p[2], reverse, alt);
    winding(&r[alt ? 15 : 12], p[1], p[2], p[3], reverse, alt);
}
static void scope(struct CPUState *cpu, uint32_t pc) {
    (void)cpu;
    if ((!light && !measure) || !pgxp_active()) return;
    if (pc == 0x8007D33C) {
        if (in_part) COUNT(grids);
        return;
    }
    world_path = 0;
    in_part = pc == 0x80077C08 ? 1 : pc == 0x80077CC4 ? 2 : 0;
    if (pc == 0x80077198) {
        if (++actor_id == 0) {
            memset(owner, 0, sizeof owner);
            actor_id = 1;
        }
        COUNT(actors);
    } else if (in_part) {
        if (in_part == 2) COUNT(alt);
        COUNT(parts);
        mesh_count = 0;
    }
}

static int grid_corner(unsigned i, uint32_t word, PGXPNativeWord *out);

/* Two pieces of scenery are placed separately, each with its own rounding, so
 * a corner they share can land up to a pixel apart. The original hides most of
 * that: both round to one pixel. Exact corners would open a hairline between
 * the pieces, so within one display list corners at the same depth and pixel
 * take the first one's place. Half a pixel also counts across a pixel border,
 * or the pair would part and rejoin as the camera turns. A small face, or one
 * with two corners on one pixel, stays as it is: joining there would change
 * its shape. */
enum { JOIN_SLOTS = 4096, JOIN_PROBES = 16, JOIN_MIN_EDGE = 4 };
static struct { uint32_t pixel, list; int32_t x, y; uint16_t z; } join[JOIN_SLOTS];

/* The slot of a corner to join within reach, or the free slot that ended the
 * search in *open (-1: none). */
static int join_find(int32_t px, int32_t py, int32_t x, int32_t y, unsigned z,
                     int32_t reach, int *open) {
    const uint32_t pixel = ((uint32_t)py & 0xffff) << 16 | ((uint32_t)px & 0xffff);
    const uint32_t first = (pixel * 2654435761u) >> 20;
    *open = -1;
    for (unsigned i = 0; i < JOIN_PROBES; ++i) {
        const unsigned at = (first + i) & (JOIN_SLOTS - 1);
        if (join[at].list != join_list) {
            *open = (int)at;
            return -1;
        }
        if (join[at].pixel == pixel && abs((int)join[at].z - (int)z) <= 1 &&
            abs(join[at].x - x) < reach && abs(join[at].y - y) < reach) return (int)at;
    }
    return -1;
}

static void join_corner(PGXPNativeWord *p) {
    const int32_t x = screen_coord(p->word.x16), y = screen_coord(p->word.y16);
    const int32_t px = x >> 16, py = y >> 16;
    const int sx = (x & 0x8000) ? 1 : -1, sy = (y & 0x8000) ? 1 : -1;
    int open, unused;
    if (!p->word.z) return;
    int at = join_find(px, py, x, y, p->word.z, 65536, &open);
    if (at < 0) at = join_find(px + sx, py, x, y, p->word.z, 32768, &unused);
    if (at < 0) at = join_find(px, py + sy, x, y, p->word.z, 32768, &unused);
    if (at < 0) at = join_find(px + sx, py + sy, x, y, p->word.z, 32768, &unused);
    if (at >= 0) {
        if (join[at].x == x && join[at].y == y) return;
        p->word.x16 += join[at].x - x;
        p->word.y16 += join[at].y - y;
        p->word.flags |= PGXP_F_PLACED;
        COUNT(joined);
    } else if (open >= 0) {
        join[open].list = join_list;
        join[open].pixel = ((uint32_t)py & 0xffff) << 16 | ((uint32_t)px & 0xffff);
        join[open].x = x;
        join[open].y = y;
        join[open].z = p->word.z;
    }
}

static void join_corners(PGXPNativeWord *src, const uint32_t *words, unsigned n) {
    int low[2] = {2048, 2048}, high[2] = {-2048, -2048};
    for (unsigned i = 0; i < n; ++i) {
        const int c[2] = {(int32_t)(words[i] << 21) >> 21, (int32_t)(words[i] << 5) >> 21};
        for (unsigned k = 0; k < 2; ++k) {
            if (c[k] < low[k]) low[k] = c[k];
            if (c[k] > high[k]) high[k] = c[k];
        }
    }
    if (high[0] - low[0] < JOIN_MIN_EDGE && high[1] - low[1] < JOIN_MIN_EDGE) return;
    for (unsigned i = 0; i < n; ++i) {
        unsigned k = 0;
        while (k < n && (k == i || ((words[k] ^ words[i]) & 0x07ff07ff))) ++k;
        if (k == n) join_corner(&src[i]);
    }
}

/* A long edge can also meet corners along its middle, where there is no corner
 * to join. The framework closes such a gap by growing a marked face a little
 * when it draws it. Blended faces would show the overlap, and a fogged face
 * would grow past its fog layer (0x8007CB98 decides on that layer), so both
 * keep their size. */
#define SCENERY_GROWTH 0.15f /* native pixels */
static int may_grow(unsigned op) {
    if (in_part || (op & 2)) return 0;
    return !(int16_t)psx_mod_read_word(0x1F8002E4) || (int32_t)psx_mod_read_word(0x1F800354) < 0;
}

static void submit(uint32_t packet, uint32_t indices, unsigned cell, int subdivided) {
    unsigned op = psx_mod_read_word(packet + 4) >> 24;
    if ((op & 0xe0) != 0x20) { COUNT(rejected); return; }
    unsigned n = (op & 8) ? 4 : 3;
    unsigned stride = 4 + ((op & 4) ? 4 : 0) + ((op & 16) ? 4 : 0);
    uint32_t dst[4], words[4];
    for (unsigned i = 0; i < n; ++i) {
        dst[i] = packet + 8 + i * stride;
        words[i] = psx_mod_read_word(dst[i]);
    }
    if (light && (in_part || world) && (!subdivided || world)) {
        PGXPNativeWord src[4];
        unsigned i;
        for (i = 0; i < n; ++i, indices >>= 8) {
            if (subdivided) {
                static const unsigned delta[4] = {8, 0, 9, 1};
                if (cell >= 64 || !grid_corner(cell + delta[i], words[i], &src[i])) break;
                continue;
            }
            unsigned k = indices & 255;
            if (k >= mesh_count || !mesh[k].word.valid || mesh[k].word.value != words[i]) break;
            src[i] = mesh[k];
        }
        if (i == n && !in_part) {
            join_corners(src, words, n);
            if (may_grow(op))
                for (unsigned k = 0; k < n; ++k) src[k].word.flags |= PGXP_F_EXPAND;
        }
        int bank = active_bank;
        uint32_t start = packet & 0xffffff;
        if (i != n || bank < 0 || start < list_start || start + 12 + (n-1)*stride > list_limit ||
            used[bank] + n > BANK_WORDS || !pgxp_native_publish_words(dst, src, n)) {
            if (subdivided) COUNT(grid_fallback);
            else if (!in_part) COUNT(world_missing);
            else COUNT(rejected);
            for (i = 0; i < n; ++i) pgxp_invalidate_word(dst[i]);
        } else {
            for (i = 0; i < n; ++i) published[bank][used[bank]++] = dst[i];
        }
    }
    if (!measure) return;
    unsigned mask = 0;
    for (unsigned i = 0; i < n; ++i) {
        int32_t x, y;
        int sx = (int32_t)(words[i] << 21) >> 21;
        int sy = (int32_t)(words[i] << 5) >> 21;
        if (pgxp_peek_precise_vertex(dst[i], words[i], sx, sy, &x, &y) == PGXP_SRC_DATAFLOW) {
            if (in_part) COUNT(exact);
            else COUNT(scenery_exact);
            if (in_part == 2) COUNT(alt_exact);
            mask |= 1u << i;
        }
    }
    if (!in_part) {
        stats.scenery += n;
        stats.scenery_tri += n - 2;
        stats.scenery_whole += (mask & 7) == 7;
        stats.scenery_whole += (mask & 14) == 14;
        return;
    }
    stats.corners += n;
    if (in_part == 2) stats.alt_corners += n;
    stats.triangles += n - 2;
    stats.whole += (mask & 7) == 7;
    stats.whole += (mask & 14) == 14;
}

static void face(struct CPUState *cpu, uint32_t pc) {
    if ((!light && !measure) || !pgxp_active()) return;
    COUNT(shared);
    if ((!in_part && !world && !measure) || (in_part && (pc == 0x8007F770) != (in_part == 2))) return;
    if (in_part) COUNT(faces);
    /* Only a face with this flag can be cut into a grid (0x8007C7C8). */
    if (measure && in_part && (psx_mod_read_word(cpu->gpr[4]) & 0x1000)) COUNT(part_grid);
    if (in_part == 2) COUNT(alt_faces);
    int alt = pc == 0x8007F770;
    if (!in_part && world && world_path != 1 + alt) mesh_count = 0;
    submit(cpu->gpr[2], light ? psx_mod_read_word(cpu->gpr[4] + 4) : 0, 0, 0);
}

/* CD44 lays an untextured fog polygon over the face just submitted, with the
 * same four corners. Left on whole pixels it slides off the exact face: a dark
 * rim on one side of a fogged sign and a pale one on the other. */
static void fog(struct CPUState *cpu, uint32_t pc) {
    (void)pc;
    if (!light || (!in_part && !world) || !pgxp_active()) return;
    const int alt = cpu->gpr[31] == 0x8007F804;
    if (in_part ? in_part != 1 + alt : world_path != 1 + alt) return;
    submit(cpu->gpr[2], psx_mod_read_word(cpu->gpr[4] + 4), 0, 0);
}

/* D170 saves the original face before either triangular half is
 * projected. Scratchpad grid pitch is 0x80 with 16-byte nodes.
 * Both halves use the same slots on their shared diagonal. */
static PGXPNativeWord grid[64];
static unsigned grid_indices, grid_size;
static int grid_triangle;
static uint64_t grid_valid;

static void start_grid(struct CPUState *cpu, uint32_t pc) {
    (void)pc;
    if (!world || !pgxp_active()) return;
    grid_valid = 0;
    grid_triangle = !(psx_mod_read_word(cpu->gpr[2] + 4) & 0x08000000);
    grid_indices = psx_mod_read_word(cpu->gpr[4] + 4);
}

static void grid_capture(struct CPUState *cpu, uint32_t at, uint32_t word) {
    unsigned i = (at - 0x1F800000u) >> 4;
    if (i >= 64) return;
    grid_size = cpu->gpr[6];
    grid_valid &= ~(UINT64_C(1) << i);
    COUNT(grid_points);
    if (pgxp_store_flagged_gte_sxy(at, 14, cpu->gte_data[14], word) &&
        capture_point(at, word, grid+i))
        grid_valid |= UINT64_C(1) << i;
}

/* The grid encodes clip bits in both axes. Restore the same upper
 * bits that PGXP removes when it decodes an 11-bit GP0 coordinate. */
static int32_t grid_field(int32_t position, uint16_t half) {
    int32_t parsed = (int32_t)((uint32_t)half << 21) >> 21;
    int32_t flags = (int16_t)half - parsed;
    return (int32_t)((uint32_t)position + ((uint32_t)flags << 16));
}

/* D534 moves the integer edge by a pixel to conceal T junctions.
 * Replace that screen-space bias on the host only. Use the same
 * projected endpoints as the unsplit neighbour. Weight by camera Z
 * so different subdivision counts lie on the same straight edge. */
static int grid_corner(unsigned i, uint32_t word, PGXPNativeWord *out) {
    if (i >= 64 || !(grid_valid & (UINT64_C(1) << i))) return 0;
    *out = grid[i];
    unsigned x = i & 7, y = i >> 3, n = grid_size;
    if (!n || n > 7 || x > n || y > n) return 0;
    unsigned a, b, step;
    if (!x) { a = 1; b = 0; step = y; }
    else if (y == n) { a = 0; b = 2; step = x; }
    else if (grid_triangle && x == y) { a = 1; b = 2; step = x; }
    else if (!grid_triangle && !y) { a = 1; b = 3; step = x; }
    else if (!grid_triangle && x == n) { a = 3; b = 2; step = y; }
    else return out->word.value == word;
    a = (grid_indices >> (8*a)) & 255;
    b = (grid_indices >> (8*b)) & 255;
    /* The grid RTPS is independently valid, even if an endpoint of
     * the original edge was behind the camera. Only straighten the
     * edge when both parent projections are usable and local. */
    int32_t px = screen_coord(out->word.x16);
    int32_t py = screen_coord(out->word.y16);
    const PGXPWordShadow *u = &mesh[a].word, *v = &mesh[b].word;
    if (a < mesh_count && b < mesh_count && u->valid && v->valid && u->z && v->z) {
        int64_t k = u->z * (n-step), l = v->z * step;
        int32_t ex = (int32_t)((k*screen_coord(u->x16) + l*screen_coord(v->x16))/(k+l));
        int32_t ey = (int32_t)((k*screen_coord(u->y16) + l*screen_coord(v->y16))/(k+l));
        if (llabs((int64_t)ex - px) <= 2 * 65536 && llabs((int64_t)ey - py) <= 2 * 65536) {
            px = ex;
            py = ey;
        } else {
            COUNT(grid_displaced);
        }
    }
    out->word.x16 = grid_field(px, (uint16_t)word);
    out->word.y16 = grid_field(py, (uint16_t)(word >> 16));
    out->word.value = word;
    out->word.flags |= PGXP_F_PLACED;
    return 1;
}

static void grid_packet(struct CPUState *cpu, uint32_t pc) {
    if ((!world && !measure) || !pgxp_active()) return;
    uint32_t packet = cpu->gpr[2];
    int triangle = pc == 0x8007D704 || pc == 0x8007D8C0 ||
                   pc == 0x8007DBDC || pc == 0x8007E04C;
    switch (pc) {
        case 0x8007D65C: packet -= 24; break;
        case 0x8007D704: packet -= 20; break;
        case 0x8007D7F8: packet -= 36; break;
        case 0x8007D8C0: packet -= 28; break;
    }
    unsigned offset = cpu->gpr[4] - 0x1F800000u;
    if (!triangle) offset -= 16;
    COUNT(grid_faces);
    submit(packet, 0, offset >> 4, 1);
}


/* Large near polygons are cut into a grid (0x8007D33C). Each grid point is projected with RTPS, read from SXY2 and
 * packed with clip bits (X clamped to +-0x3FE, Y to +-0x1FE, bits 13-15 of the X half replaced) before
 * "sw $s0,0($a1)" at 0x8007D454. The packing drops the exact place, so the pieces of a near wall or floor wobble
 * against each other. On the next instruction the stored word gets back the exact place and depth of the projection,
 * which the GTE still holds, as data the loads and stores of the polygon builder carry on. The framework allows it
 * only when the GPU's two 11-bit fields are unchanged: clamped points keep their whole pixels. */
#define GRID_AFTER_STORE 0x8007D458u
#define MFC2_T9_R27 0x4819B000u
static uint64_t s_miss[8]; static unsigned s_miss_n;
static uint64_t s_grid_placed, s_grid_missed, s_grid_clamped, s_grid_noshadow;
static void grid_point(struct CPUState* cpu, uint32_t address) {
    (void)address;
    if ((light && !world) || !pgxp_active()) return;
    const uint32_t at = cpu->gpr[5];
    const uint32_t src = cpu->gte_data[14], word = psx_mod_read_word(at);
    if (world) {
        grid_capture(cpu, at, word);
        return;
    }
    if (pgxp_store_flagged_gte_sxy(at, 14u, src, word)) { if (measure) s_grid_placed++; return; }
    if (!measure) return;
    s_grid_missed++;
    if (((src ^ word) & 0x07FF07FFu) != 0u) { s_grid_clamped++; s_miss[s_miss_n++ & 7] = (uint64_t)src << 32 | word; }
    else { int32_t x16, y16; if (!pgxp_get_gte_sxy(2u, &x16, &y16)) s_grid_noshadow++; }
}

/* The disabled feature is Off. Preserve Full on existing enabled profiles. */
static void reset_draw(void) {
    in_part = world_path = 0;
    grid_valid = 0;
    actor_id = 0;
    mesh_count = 0;
    memset(owner, 0, sizeof owner);
    memset(used, 0, sizeof used);
    active_bank = -1;
    ++join_list;
}

static void activate(void) {
    char value[24];
    const char *e = getenv("SM_GEOMETRY");
    world = light = measure = 0;
    psx_mod_set_precise_expand(0.0f);
    if (e && !strcmp(e, "0")) return;
    light = !psx_mod_current_option_value("mode", value, sizeof value) || strcmp(value, "full") != 0;
    if (e && !strcmp(e, "light")) light = 1;
    if (e && !strcmp(e, "full")) light = 0;
    world = light && !getenv("SM_CHARACTER_ONLY");
    measure = getenv("SM_PACKET_STATS") != NULL;
    reset_draw();
    if (measure) memset(&stats, 0, sizeof stats);
    pgxp_set_manual_transport(light);
    if (world) psx_mod_set_precise_expand(SCENERY_GROWTH);
    pgxp_mod_request(1, !light, !light);
}

static int command(const char* args, char* reply, int cap) {
    if (args && args[0] == 'c') {
        int n = snprintf(reply, (size_t)cap,
            "{\"actors\":%u,\"parts\":%u,\"alt\":%u,\"projections\":%u,\"saves\":%u,"
            "\"copies\":%u,\"grids\":%u,\"shared\":%u,\"faces\":%u,\"corners\":%u,"
            "\"exact\":%u,\"triangles\":%u,\"whole\":%u,\"failed\":%u,"
            "\"alt_faces\":%u,\"alt_corners\":%u,\"alt_exact\":%u,\"rejected\":%u,"
            "\"tested\":%u,\"missing\":%u,\"corrected\":%u,\"alt_corrected\":%u,"
            "\"fail_copy\":%u,\"fail_fields\":%u,\"fail_shadow\":%u,\"fail_capture\":%u,"
            "\"zero_z\":%u,\"zero_alt\":%u,\"saturated\":%u,"
            "\"world_points\":%u,\"grid_points\":%u,\"grid_faces\":%u,\"grid_fallback\":%u,\"grid_displaced\":%u,\"world_missing\":%u,"
            "\"scenery\":%u,\"scenery_exact\":%u,\"scenery_tri\":%u,\"scenery_whole\":%u,"
            "\"joined\":%u,\"part_grid\":%u}",
            stats.actors, stats.parts, stats.alt, stats.projections, stats.saves, stats.copies,
            stats.grids, stats.shared, stats.faces, stats.corners, stats.exact, stats.triangles,
            stats.whole, stats.failed, stats.alt_faces, stats.alt_corners, stats.alt_exact, stats.rejected,
            stats.tested, stats.missing, stats.corrected, stats.alt_corrected,
            stats.fail_copy, stats.fail_fields, stats.fail_shadow, stats.fail_capture,
            stats.zero_z, stats.zero_alt, stats.saturated,
            stats.world_points, stats.grid_points, stats.grid_faces, stats.grid_fallback, stats.grid_displaced, stats.world_missing,
            stats.scenery, stats.scenery_exact, stats.scenery_tri, stats.scenery_whole,
            stats.joined, stats.part_grid);
        return n >= 0 && n < cap ? 0 : -1;
    }
    (void)args;
    if (args && args[0] == 'm') {
        int n = snprintf(reply, (size_t)cap, "[");
        for (int i = 0; i < 8 && n < cap; i++)
            n += snprintf(reply + n, (size_t)(cap - n), "%s\"%08X>%08X\"", i ? "," : "", (unsigned)(s_miss[i] >> 32), (unsigned)s_miss[i]);
        if (n < cap) n += snprintf(reply + n, (size_t)(cap - n), "]");
        return n < cap ? 0 : -1;
    }
    return snprintf(reply, (size_t)cap, "{\"grid_placed\":%llu,\"grid_missed\":%llu,\"clamped\":%llu,\"noshadow\":%llu}",
                    (unsigned long long)s_grid_placed, (unsigned long long)s_grid_missed, (unsigned long long)s_grid_clamped,
                    (unsigned long long)s_grid_noshadow) < cap ? 0 : -1;
}

PSX_MOD_CONSTRUCTOR(sm_register_geometry) {
    (void)psx_mod_register_activation_plugin(ID, activate);
    (void)psx_mod_register_savestate_plugin(ID, reset_draw);
    (void)psx_mod_register_command("sm_geometry", command);
    (void)psx_mod_register_instruction_plugin(ID, 0x8007B6E4, 0x000FC403, world_vertex);
    (void)psx_mod_register_instruction_plugin(ID, 0x8007BF34, 0x000FC403, world_vertex);
    (void)psx_mod_register_instruction_plugin(ID, 0x8007C3D0, 0x000FC403, world_vertex);
    (void)psx_mod_register_instruction_plugin(ID, 0x8007C230, 0xACE80004, world_vertex);
    (void)psx_mod_register_instruction_plugin(ID, 0x8007F0BC, 0x26D60008, world_vertex);
    (void)psx_mod_register_instruction_plugin(ID, 0x8007F360, 0xA46B0006, world_vertex);
    (void)psx_mod_register_instruction_plugin(ID, 0x8007D170, 0xAD040014, start_grid);
    (void)psx_mod_register_instruction_plugin(ID, 0x8007D65C, 0x24140018, grid_packet);
    (void)psx_mod_register_instruction_plugin(ID, 0x8007D704, 0x24140014, grid_packet);
    (void)psx_mod_register_instruction_plugin(ID, 0x8007D7F8, 0x24140024, grid_packet);
    (void)psx_mod_register_instruction_plugin(ID, 0x8007D8C0, 0x2414001C, grid_packet);
    (void)psx_mod_register_instruction_plugin(ID, 0x8007D9D0, 0x3C171F80, grid_packet);
    (void)psx_mod_register_instruction_plugin(ID, 0x8007DBDC, 0x3C171F80, grid_packet);
    (void)psx_mod_register_instruction_plugin(ID, 0x8007DE34, 0x3C171F80, grid_packet);
    (void)psx_mod_register_instruction_plugin(ID, 0x8007E04C, 0x3C171F80, grid_packet);
    (void)psx_mod_register_instruction_plugin(ID, GRID_AFTER_STORE, MFC2_T9_R27, grid_point);
    (void)psx_mod_register_instruction_plugin(ID, 0x80075D94, 0x3C04800B, begin_list);
    (void)psx_mod_register_instruction_plugin(ID, 0x8007BCC0, 0x004A1024, transform);
    (void)psx_mod_register_instruction_plugin(ID, 0x8007BDC4, 0x004A1024, transform);
    (void)psx_mod_register_instruction_plugin(ID, 0x8007B910, 0xAC480004, transform);
    (void)psx_mod_register_instruction_plugin(ID, 0x8007BB20, 0xAC480004, transform);
    (void)psx_mod_register_instruction_plugin(ID, 0x8007B998, 0x8D2F0000, transform);
    (void)psx_mod_register_instruction_plugin(ID, 0x8007BBA0, 0x8D2F0000, transform);
    (void)psx_mod_register_instruction_plugin(ID, 0x8007C640, 0x000C6022, visibility);
    (void)psx_mod_register_instruction_plugin(ID, 0x8007F4B8, 0x1DC00009, visibility);
    (void)psx_mod_register_instruction_plugin(ID, 0x8007F4D0, 0x05C00003, visibility);
    (void)psx_mod_register_instruction_plugin(ID, 0x80077198, 0x27BDFF20, scope);
    (void)psx_mod_register_instruction_plugin(ID, 0x80077C08, 0x8F821170, scope);
    (void)psx_mod_register_instruction_plugin(ID, 0x80077CA8, 0x8FBF0020, scope);
    (void)psx_mod_register_instruction_plugin(ID, 0x80077CC4, 0x8F821170, scope);
    (void)psx_mod_register_instruction_plugin(ID, 0x80077D4C, 0x8FBF001C, scope);
    (void)psx_mod_register_instruction_plugin(ID, 0x8007F770, 0x33196000, face);
    (void)psx_mod_register_instruction_plugin(ID, 0x8007CDD4, 0x000D6E00, fog);
    (void)psx_mod_register_instruction_plugin(ID, 0x8007D33C, 0x27BDFFF8, scope);
    (void)psx_mod_register_instruction_plugin(ID, 0x8007CB1C, 0x33196000, face);
}
