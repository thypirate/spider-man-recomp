/* Spider-Man: Quick Controls (sm.enhancement.response).
 *
 * The game slows the stick down in two places:
 *   - Turning (0x80053898, a0 = object, a1 = the heading wanted): he gets there in obj+0xF14 = 10 vblanks. While he
 *     walks or runs the routine is called again every pass, so each pass he covers only a tenth of what is left. From a
 *     standstill he starts to walk only once he faces within 11 degrees of the stick (0x8004CAA8).
 *   - Aiming with L1: the stick builds up (obj+0x910, +0x20 per pass of 2 vblanks) to full speed at 0x100.
 * Quick gives a turn 7 vblanks instead of 10, and lets the aim build up one and a half times as fast. The game divides its
 * own limit on the turning speed by the same time, so large turns are quicker too. The full aiming speed is unchanged.
 *
 * The turn time is changed only for the calls that follow the player's stick, told apart by the return address the routine
 * saved. Turns made by level scripts, attacks, zips and cutscenes keep their time. In the air the game already uses 5 or
 * 10 vblanks of its own choice (obj+0xF3C & 6), which stay too. Both values count elapsed vblanks, so the effect is the
 * same at 30 and 60 fps.
 *
 * Test aid: SM_RESPONSE=0 or 1 overrides the option for a run. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cpu_state.h"
#include "mod_plugins.h"

#define ID "sm.response"
#define TURN_TIME 0x800538FCu    /* sw v0,0xF14(s1): v0 = vblanks for the turn, s1 = object */
#define TURN_TIME_WORD 0xAE220F14u
#define SAVED_RA 28u             /* the turn routine's return address, from its sp */
#define GAME_TURN 10u
#define QUICK_TURN 7u
#define STATE 0xF3Cu
#define STATE_AIR 0x6u
#define AIM_RAMP_TEST 0x8004AD90u /* slti v0,v0,0x101: v0 = the aim ramp just stored, s0 = object */
#define AIM_RAMP_TEST_WORD 0x28420101u
#define AIM_RAMP 0x910u

static int s_on, s_env = -1;
static uint64_t s_turns, s_ramps;

static int enabled(void) { return s_env >= 0 ? s_env : s_on; }

static int follows_stick(uint32_t ra) {
    switch (ra) {
        case 0x80044F24u: /* crawling on a wall */
        case 0x80044F90u: /* walking and running */
        case 0x8004CBE4u: /* from a standstill */
        case 0x8003FAB4u: /* aiming */
            return 1;
        default: return 0;
    }
}

static void turn_time(struct CPUState* cpu, uint32_t address) {
    (void)address;
    if (!enabled() || cpu->gpr[2] != GAME_TURN) return;
    if (psx_mod_read_word(cpu->gpr[17] + STATE) & STATE_AIR) return;
    if (!follows_stick(psx_mod_read_word(cpu->gpr[29] + SAVED_RA))) return;
    cpu->gpr[2] = QUICK_TURN;
    s_turns++;
}

/* sm_rate.c has already halved the step of a pass that took one vblank. */
static void aim_ramp(struct CPUState* cpu, uint32_t address) {
    (void)address;
    if (!enabled()) return;
    const uint32_t obj = cpu->gpr[16];
    cpu->gpr[2] += (int32_t)psx_mod_read_word(obj + 0x80u) >= 2 ? 0x10u : 0x8u;
    psx_mod_write_word(obj + AIM_RAMP, cpu->gpr[2]);
    s_ramps++;
}

static void activate(void) {
    char v[16];
    s_on = psx_mod_current_option_value("mode", v, sizeof v) ? strcmp(v, "original") != 0 : 1;
}

/* The in-game menu changes the option during play. */
static int option_changed(const char* option_id, const char* value) {
    (void)option_id;
    (void)value;
    activate();
    return 1;
}

/* Debug server: mod_cmd sm_response "" (state and counters), "0" / "1" (off, on), for test runs. */
static int command(const char* args, char* reply, int cap) {
    if (args && (args[0] == '0' || args[0] == '1')) s_env = args[0] - '0';
    return snprintf(reply, (size_t)cap, "{\"on\":%d,\"env\":%d,\"turns\":%llu,\"ramps\":%llu}", s_on, s_env,
                    (unsigned long long)s_turns, (unsigned long long)s_ramps) < cap ? 0 : -1;
}

PSX_MOD_CONSTRUCTOR(sm_register_response) {
    const char* e = getenv("SM_RESPONSE");
    s_env = e && *e ? (e[0] != '0') : -1;
    (void)psx_mod_register_activation_plugin(ID, activate);
    (void)psx_mod_register_option_changed_plugin(ID, option_changed);
    (void)psx_mod_register_command("sm_response", command);
    (void)psx_mod_register_instruction_plugin(ID, TURN_TIME, TURN_TIME_WORD, turn_time);
    (void)psx_mod_register_instruction_plugin(ID, AIM_RAMP_TEST, AIM_RAMP_TEST_WORD, aim_ramp);
}
