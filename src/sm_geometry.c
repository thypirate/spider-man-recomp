/* Spider-Man: steady geometry (sm.enhancement.geometry).
 *
 * The framework's PGXP keeps the exact place and depth of every projected corner, for geometry without wobble and
 * textures with perspective. This mod is its switch (game.toml: pgxp_mod_only), so the launcher's Mods page turns it
 * on and off. Nothing happens while the feature is off. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#include "cpu_state.h"
#include "mod_plugins.h"
#include "pgxp.h"

#define ID "sm.geometry"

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
    if (!pgxp_active()) return;
    const uint32_t at = cpu->gpr[5];
    const uint32_t src = cpu->gte_data[14], word = psx_mod_read_word(at);
    if (pgxp_store_flagged_gte_sxy(at, 14u, src, word)) { s_grid_placed++; return; }
    s_grid_missed++;
    if (((src ^ word) & 0x07FF07FFu) != 0u) { s_grid_clamped++; s_miss[s_miss_n++ & 7] = (uint64_t)src << 32 | word; }
    else { int32_t x16, y16; if (!pgxp_get_gte_sxy(2u, &x16, &y16)) s_grid_noshadow++; }
}

/* CPU mode carries the exact values through the game's own add, shift and merge of screen words (level 1: 75% to 80%
 * precise triangles, sewer: 61% to 69%, before the grid hook). The game leaves out faces that point away by the sign
 * of their whole-pixel area. At exact places that sign is wrong for thin faces, so ask for the test on the exact
 * places. The request also turns on geometry correction and perspective textures. */
static void activate(void) {
    const char* e = getenv("SM_GEOMETRY"); /* test aid: SM_GEOMETRY=0 keeps it off for a run */
    if (e && e[0] == '0') return;
    pgxp_mod_request(1, 1, 1);
}

static int command(const char* args, char* reply, int cap) {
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
    (void)psx_mod_register_command("sm_geometry", command);
    (void)psx_mod_register_instruction_plugin(ID, GRID_AFTER_STORE, MFC2_T9_R27, grid_point);
}
