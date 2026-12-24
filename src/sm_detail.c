/* Spider-Man: distant characters keep their full model (sm.enhancement.distant-detail).
 *
 * The character draw (0x8007756C, one pass per body part) picks each part's mesh by the object's depth: mesh +24
 * (signed half) is a distance step, +26 the index of a simpler mesh in the model's part list (0xFFFF: none). The
 * step is scaled by the view's half at [0x800B5918]+14 and divided by 192; while that is below the depth, the draw
 * moves to the simpler mesh. When the last mesh of the chain is still too near for the depth, the part is not drawn.
 *
 * The hook runs on "slt $v0,$v0,$s5" at 0x800775E8, the first compare: $v0 holds the full mesh's threshold, $s5 the
 * depth, $s0 the full mesh. If any mesh of the chain would be drawn at this depth, the full mesh is drawn (threshold
 * raised above the depth). If none would, the compare stays as it was and the part is left out as on the PS1: the
 * draw distance does not change. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cpu_state.h"
#include "mod_plugins.h"

#define ID "sm.distant-detail"
#define LOD_COMPARE 0x800775E8u
#define SLT_V0_V0_S5 0x0055102Au
#define VIEW_PTR 0x800B5918u
#define MODEL_PARTS 0x800A0914u /* + model * 64: the part list */

static int s_on, s_env = -1; /* s_on: set by the activation when the feature is on */
static uint64_t s_full, s_same, s_left_out;

static int in_ram(uint32_t a) { return a >= 0x80010000u && a < 0x80200000u; }

/* The game's threshold: step * scale / 192, signed, rounded toward zero (mult; mulhi by 0xAB8F69E3; sra 7). */
static int32_t threshold(uint32_t mesh, uint32_t scale) {
    const int32_t step = (int16_t)(psx_mod_read_word(mesh + 24u) & 0xFFFFu);
    return (int32_t)(step * (int32_t)scale) / 192;
}

static void lod_compare(struct CPUState* cpu, uint32_t address) {
    (void)address;
    if (!(s_env >= 0 ? s_env : s_on)) return;
    const int32_t depth = (int32_t)cpu->gpr[21];
    if ((int32_t)cpu->gpr[2] >= depth) { s_same++; return; } /* full mesh already drawn */
    const uint32_t view = psx_mod_read_word(VIEW_PTR);
    const uint32_t obj = cpu->gpr[18];
    if (!in_ram(view) || !in_ram(obj)) return;
    const uint32_t scale = (psx_mod_read_word(view + 12u) >> 16) & 0xFFFFu;
    const uint32_t model = (psx_mod_read_word(obj + 24u) >> 24) & 0xFFu;
    const uint32_t parts = psx_mod_read_word(MODEL_PARTS + model * 64u);
    if (!in_ram(parts)) return;
    uint32_t mesh = cpu->gpr[16];
    for (int i = 0; i < 16 && in_ram(mesh); i++) {
        const uint32_t next = psx_mod_read_word(mesh + 24u) >> 16;
        if (next == 0xFFFFu) break;
        mesh = psx_mod_read_word(parts + next * 4u);
        if (in_ram(mesh) && threshold(mesh, scale) >= depth) {
            cpu->gpr[2] = (uint32_t)depth; /* slt gives 0: the full mesh */
            s_full++;
            return;
        }
    }
    s_left_out++;
}

/* Test aid: SM_FULL_MODELS=0 or 1 overrides the option for a run. */
static void activate(void) {
    char v[8];
    s_on = psx_mod_current_option_value("full_models", v, sizeof v) ? strcmp(v, "false") != 0 : 1;
}
static void read_env(void) {
    const char* e = getenv("SM_FULL_MODELS");
    s_env = e && *e ? (e[0] != '0') : -1;
}

static int command(const char* args, char* reply, int cap) {
    (void)args;
    return snprintf(reply, (size_t)cap, "{\"on\":%d,\"env\":%d,\"full\":%llu,\"same\":%llu,\"left_out\":%llu}", s_on, s_env,
                    (unsigned long long)s_full, (unsigned long long)s_same, (unsigned long long)s_left_out) < cap ? 0 : -1;
}

PSX_MOD_CONSTRUCTOR(sm_register_distant_detail) {
    read_env();
    (void)psx_mod_register_activation_plugin(ID, activate);
    (void)psx_mod_register_command("sm_detail", command);
    (void)psx_mod_register_instruction_plugin(ID, LOD_COMPARE, SLT_V0_V0_S5, lod_compare);
}
