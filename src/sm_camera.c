/* Spider-Man: right-stick camera (sm.enhancement.camera).
 *
 * The game reads only the left stick. Its chase camera (object pointer at 0x800B5834) keeps a stored yaw at +0x236
 * (12 bits, 4096 = a full turn). In the normal follow mode (+0x2A0 = 3) the routine at 0x80072428 builds the camera
 * from that yaw each pass: the desired position from the target point, the look-at goal (+0x1F4) that the
 * orientation eases toward, and the yaw read back for the player's controls. The game turns the camera itself
 * through 0x80071054, which either sets the yaw at once or starts a timed turn (speed at 0x800B5B5C, vblanks left at
 * 0x800B5B60, end yaw at 0x800B5B64), stepped in the main camera routine before the mode routine runs.
 *
 * The hook sits on the first instruction of the mode routine (0x80072428, $a0 = camera). While the right stick is
 * pushed sideways, it turns the stored yaw by the stick times the camera's own vblanks per pass (+0x80), so the speed
 * is the same at 30 and 60 fps, and it ends a timed turn the game had started, so the stick wins. The game then
 * builds the camera from the new yaw with its own easing, and the player's controls follow the view as usual. When
 * the stick is let go nothing is held: the yaw is the game's again, so its own follow carries on from where the stick
 * left it. Only an analog pad (pad buffer 0x800A5130: status 0, type 0x73) is read; right stick X is 0x800A5134.
 *
 * Modes 15-17 (0x800726A8) are the boss lock: with a boss object at 0x800B523C they turn the yaw toward it, then run
 * the same mode routine. The stick works there only while no boss is set, so the boss framing stays the game's.
 * Other modes (fixed and scripted cameras) are left alone.
 *
 * Test aid: SM_CAMERA=0 or 1 overrides the option for a run. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cpu_state.h"
#include "mod_plugins.h"

#define ID "sm.camera"
#define MODE3_ENTRY 0x80072428u
#define ADDIU_SP_M160 0x27BDFF60u /* addiu $sp,$sp,-0xA0 */
#define PAD_STATUS 0x800A5130u
#define PAD_TYPE 0x800A5131u
#define PAD_RX 0x800A5134u
#define TURN_SPEED 0x800B5B5Cu
#define TURN_LEFT 0x800B5B60u
#define BOSS_TARGET 0x800B523Cu
#define DEAD_ZONE 32
#define FULL_TURN_PER_VBLANK 34.0 /* 4096 units a turn: about 180 degrees a second at full push */

static int s_on, s_env = -1, s_sign = 1;
static double s_frac;
static uint64_t s_turns, s_cancelled;

static int in_ram(uint32_t a) { return a >= 0x80010000u && a < 0x80200000u; }

static void mode3_entry(struct CPUState* cpu, uint32_t address) {
    (void)address;
    if (!(s_env >= 0 ? s_env : s_on)) return;
    const uint32_t cam = cpu->gpr[4];
    if (!in_ram(cam)) return;
    const int32_t mode = (int32_t)psx_mod_read_word(cam + 0x2A0u);
    if (!(mode == 3 || (mode >= 15 && mode <= 17 && psx_mod_read_word(BOSS_TARGET) == 0))) return;
    if (psx_mod_read_byte(PAD_STATUS) != 0x00u || psx_mod_read_byte(PAD_TYPE) != 0x73u) { s_frac = 0; return; }
    const int d = (int)psx_mod_read_byte(PAD_RX) - 128;
    if (d > -DEAD_ZONE && d < DEAD_ZONE) { s_frac = 0; return; }
    const int push = d > 0 ? d - DEAD_ZONE + 1 : d + DEAD_ZONE - 1; /* 1..96 past the dead zone */
    const int32_t dt = (int32_t)psx_mod_read_word(cam + 0x80u);
    if (dt <= 0 || dt > 8) return;
    s_frac += s_sign * FULL_TURN_PER_VBLANK * push / (128 - DEAD_ZONE) * dt;
    const int step = (int)s_frac;
    s_frac -= step;
    if (step == 0) return;
    const uint16_t yaw = psx_mod_read_half(cam + 0x236u);
    psx_mod_write_half(cam + 0x236u, (uint16_t)((yaw + step) & 0xFFF));
    if (psx_mod_read_word(TURN_LEFT) != 0) {
        psx_mod_write_word(TURN_LEFT, 0);
        psx_mod_write_word(TURN_SPEED, 0);
        s_cancelled++;
    }
    s_turns++;
}

static void activate(void) {
    char v[8];
    s_on = psx_mod_current_option_value("right_stick", v, sizeof v) ? strcmp(v, "false") != 0 : 1;
}
static void read_env(void) {
    const char* e = getenv("SM_CAMERA");
    s_env = e && *e ? (e[0] != '0') : -1;
}

/* Debug server: mod_cmd sm_camera "" (state and counters), "s+" / "s-" (turn direction), for test runs. */
static int command(const char* args, char* reply, int cap) {
    if (args && args[0] == 's') s_sign = args[1] == '-' ? -1 : 1;
    return snprintf(reply, (size_t)cap, "{\"on\":%d,\"env\":%d,\"sign\":%d,\"turns\":%llu,\"cancelled\":%llu}", s_on,
                    s_env, s_sign, (unsigned long long)s_turns, (unsigned long long)s_cancelled) < cap ? 0 : -1;
}

PSX_MOD_CONSTRUCTOR(sm_register_camera) {
    read_env();
    (void)psx_mod_register_activation_plugin(ID, activate);
    (void)psx_mod_register_command("sm_camera", command);
    (void)psx_mod_register_instruction_plugin(ID, MODE3_ENTRY, ADDIU_SP_M160, mode3_entry);
}
