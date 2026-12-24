/* Spider-Man: longer view distance (sm.enhancement.draw-distance).
 *
 * The draw distance is the end of the game's fog. The fog setter at 0x80074B94 (a0 = frames to ease over, a1 = fog
 * start, a2 = fade length) keeps the fog start at 0x800B58FC (gp+4360) and the fog end, start + length, at 0x800B58F8
 * (gp+4356); a shift that brings the length to 0x1000 sits at 0x800B5900. The frame code reads them each pass:
 *   0x80075D90 lhu fog end -> view record +10 -> the far row of the world frustum (0x80075E78..): past it nothing is
 *              drawn;
 *   0x80076598, 0x80076F64, 0x80077168 lhu fog start -> scratchpad 0x1F800284, where the polygon fog shading starts.
 * The hooks sit on the instruction after each load and scale the loaded value, so the RAM keeps the game's own values
 * (savestates, the setter's easing and level scripts see the original) and a change of the option applies at once.
 *
 * The fog start moves out by the chosen factor; the fade keeps its length (and the shift stays right), so far things
 * still melt into the fog colour as before, only farther away. The far row is a signed 16-bit GTE value: the end
 * stays at or below FAR_CAP (a fog end of 62048 made one level draw nothing). The original start is a floor, so a
 * level whose fog already ends near the cap keeps its own fog. "original" changes nothing.
 * Only 1.5x is offered: at 2x the sunset sky of l5a1 (Chase Venom roofs) turns black, and the extra geometry costs
 * more speed at 60 fps.
 * Test aid: SM_VIEW_DISTANCE=original or 1_5 overrides the option for a run. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cpu_state.h"
#include "mod_plugins.h"

#define ID "sm.draw-distance"
#define FOG_END 0x800B58F8u
#define FOG_START 0x800B58FCu
#define AFTER_END_FRUSTUM 0x80075D94u /* lui a0,0x800B after "lhu v0,4356(gp)" */
#define AFTER_START_A 0x8007659Cu     /* lhu v1,4364(gp) after "lhu v0,4360(gp)" */
#define AFTER_START_B 0x80076F68u     /* lw v1,4388(gp) */
#define AFTER_START_C 0x8007716Cu     /* lui at,0x1F80 */
#define LUI_A0_800B 0x3C04800Bu
#define LHU_V1_4364_GP 0x9783110Cu
#define LW_V1_4388_GP 0x8F831124u
#define LUI_AT_1F80 0x3C011F80u
#define FAR_CAP 32000

static int s_tenths = 10; /* factor * 10; 10: original */
static uint64_t s_far_reads, s_start_reads, s_capped;

/* The fog start the game should use now, from the game's own start and end in RAM. */
static int32_t moved_start(int32_t start, int32_t end) {
    const int32_t length = end - start;
    if (s_tenths <= 10 || start <= 0 || length <= 0 || end >= FAR_CAP) return start;
    int64_t moved = (int64_t)start * s_tenths / 10;
    if (moved + length > FAR_CAP) { moved = FAR_CAP - length; s_capped++; }
    return moved > start ? (int32_t)moved : start;
}
static int32_t ram_start(void) { return (int32_t)(uint16_t)psx_mod_read_word(FOG_START); }
static int32_t ram_end(void) { return (int32_t)(uint16_t)psx_mod_read_word(FOG_END); }

static void far_read(struct CPUState* cpu, uint32_t address) {
    (void)address;
    const int32_t start = ram_start(), end = ram_end();
    if ((cpu->gpr[2] & 0xFFFFu) != (uint32_t)end) return; /* not the value just loaded: leave it */
    const int32_t s = moved_start(start, end);
    if (s == start) return;
    cpu->gpr[2] = (uint32_t)(s + (end - start));
    s_far_reads++;
}
static void start_read(struct CPUState* cpu, uint32_t address) {
    (void)address;
    const int32_t start = ram_start(), end = ram_end();
    if ((cpu->gpr[2] & 0xFFFFu) != (uint32_t)start) return;
    const int32_t s = moved_start(start, end);
    if (s == start) return;
    cpu->gpr[2] = (uint32_t)s;
    s_start_reads++;
}

static void activate(void) {
    char choice[16];
    const char* v = getenv("SM_VIEW_DISTANCE");
    if (!v || !*v) {
        if (!psx_mod_current_option_value("view_distance", choice, sizeof choice)) return;
        v = choice;
    }
    s_tenths = !strcmp(v, "1_5") ? 15 : 10;
}

/* Debug server: mod_cmd sm_draw_distance "" (state and counters) or "f<tenths>" (set the factor, 10-20), for test
 * runs. */
static int command(const char* args, char* reply, int cap) {
    if (args && args[0] == 'f') {
        const int t = atoi(args + 1);
        if (t >= 10 && t <= 20) s_tenths = t;
    }
    return snprintf(reply, (size_t)cap, "{\"factor_tenths\":%d,\"far_reads\":%llu,\"start_reads\":%llu,\"capped\":%llu}",
                    s_tenths, (unsigned long long)s_far_reads, (unsigned long long)s_start_reads,
                    (unsigned long long)s_capped) < cap ? 0 : -1;
}

PSX_MOD_CONSTRUCTOR(sm_register_draw_distance) {
    (void)psx_mod_register_activation_plugin(ID, activate);
    (void)psx_mod_register_command("sm_draw_distance", command);
    (void)psx_mod_register_instruction_plugin(ID, AFTER_END_FRUSTUM, LUI_A0_800B, far_read);
    (void)psx_mod_register_instruction_plugin(ID, AFTER_START_A, LHU_V1_4364_GP, start_read);
    (void)psx_mod_register_instruction_plugin(ID, AFTER_START_B, LW_V1_4388_GP, start_read);
    (void)psx_mod_register_instruction_plugin(ID, AFTER_START_C, LUI_AT_1F80, start_read);
}
