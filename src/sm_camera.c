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
 * Up and down: the same routine also reads a stored pitch at +0x234 (0 = the game's own view, positive looks down from
 * above, negative looks up from below), which the game never changes. The stick's Y moves it by the same rule, up to a
 * limit each way, and it eases back to 0 when the stick is let go or the camera is not the stick's, so the game's own
 * view height always returns. With the option off a pitch left in a savestate is put back to 0. The camera record's
 * layout was checked against the notes of spider-man-decomp by Baris Hamil (MIT),
 * https://github.com/SomeoneIsWorking/spider-man-decomp (docs/notes/camera.md); no code was taken from it.
 *
 * Modes 15-17 (0x800726A8) are the boss lock: with a boss object at 0x800B523C they turn the yaw toward it, then run
 * the same mode routine. The stick works there only while no boss is set, so the boss framing stays the game's.
 * Other modes (fixed and scripted cameras) are left alone.
 *
 * Test aid: SM_CAMERA=0 or 1 overrides the option for a run; SM_CAMERA_Y=normal, inverted or off the up/down choice. */
#include <math.h>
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
#define PAD_RY 0x800A5135u
#define TURN_SPEED 0x800B5B5Cu
#define TURN_LEFT 0x800B5B60u
#define BOSS_TARGET 0x800B523Cu
#define DEAD_ZONE 32
#define FULL_TURN_PER_VBLANK 34.0 /* 4096 units a turn: about 180 degrees a second at full push */

#define PITCH_PER_VBLANK 20.0
#define PITCH_DOWN_MAX 700  /* looking down from above, about 61 degrees */
#define PITCH_UP_MAX (-380) /* looking up from below, about 33 degrees */
/* Where the game's own view is already low, the full range puts the camera so near the floor that the floor covers
 * the picture (seen in the Waterfront Warehouse from about -320). There the range is shorter, about 26 degrees. */
#define PITCH_UP_LOW (-300)
#define VIEW_LOWEST (-210) /* elevation plus pitch */
/* The game adds its own elevation (0x800B5828, same units) to the pitch. Past straight overhead (1024) its yaw
 * read-back turns by half a turn, which wall cameras (elevation 740) could reach, so the sum stops short of it. */
#define VIEW_ELEVATION 0x800B5828u
#define VIEW_TOP 900
/* The far roof camera (distance 0x800B582C around 1900, indoors around 550) stands past the roof's edge, where the
 * game's camera collision finds no floor. There it may go only this far below the target point (the floor is about
 * 96 below it). Wall views are exempt: player on a wall (+0xBC4), or an elevation the game itself put below 0. */
#define VIEW_DISTANCE 0x800B582Cu
#define PLAYER 0x800B5268u
#define FAR_VIEW 1000
#define FAR_DROP 60
#define UNITS_PER_RADIAN 651.9
/* On a ceiling (player on a wall or ceiling, surface normal +0xA6 pointing down; +y is down) the surface is 96 units
 * above him. The game's collision does not always stop the camera there: next to a shaft in the ceiling of Hidden
 * Switches it finds nothing, and the stick lifted the camera out of the room. So the camera may stand only this far
 * above the target point. */
#define ON_WALL 0xBC4u
#define NORMAL_Y 0xA6u
#define CEILING_NORMAL 0x600
#define CEILING_RISE 30
#define PITCH_SETTLE 40 /* a view past the limit when he reaches the ceiling comes back at this rate per vblank */
#define PITCH_RETURN 10     /* let go: a tenth of the way back per vblank */

static int s_on, s_env = -1, s_sign = 1;
static int s_y = 1, s_env_y = -2; /* up/down: 1 normal (stick up looks up), -1 inverted, 0 off; -2 = no override */
static double s_frac, s_frac_y;
static uint64_t s_turns, s_cancelled, s_pitched;

static int in_ram(uint32_t a) { return a >= 0x80010000u && a < 0x80200000u; }

/* Stick travel past the dead zone, -96..96; 0 inside it. */
static int push_of(uint32_t axis) {
    const int d = (int)psx_mod_read_byte(axis) - 128;
    if (d > -DEAD_ZONE && d < DEAD_ZONE) return 0;
    return d > 0 ? d - DEAD_ZONE + 1 : d + DEAD_ZONE - 1;
}

static void turn(uint32_t cam, int push, int32_t dt) {
    if (push == 0) { s_frac = 0; return; }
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

static void pitch_limits(int* up, int* down) {
    int32_t elev = (int32_t)(psx_mod_read_word(VIEW_ELEVATION) & 0xFFFu);
    if (elev >= 0x800) elev -= 0x1000;
    const int32_t dist = (int32_t)psx_mod_read_word(VIEW_DISTANCE);
    const uint32_t player = psx_mod_read_word(PLAYER);
    *up = PITCH_UP_MAX;
    *down = PITCH_DOWN_MAX;
    if (*down > VIEW_TOP - elev) *down = VIEW_TOP - elev;
    if (elev >= 0 && *up < VIEW_LOWEST - elev)
        *up = VIEW_LOWEST - elev > PITCH_UP_LOW ? PITCH_UP_LOW : VIEW_LOWEST - elev;
    if (in_ram(player) && psx_mod_read_word(player + ON_WALL) != 0 &&
        (int16_t)psx_mod_read_half(player + NORMAL_Y) > CEILING_NORMAL) {
        const double rise = dist > CEILING_RISE ? (double)CEILING_RISE / dist : 1.0;
        const int high = (int)(asin(rise) * UNITS_PER_RADIAN) - elev;
        if (*down > high) *down = high;
    }
    if (elev >= 0 && dist > FAR_VIEW && in_ram(player) && psx_mod_read_word(player + ON_WALL) == 0) {
        const int low = -elev - (int)(asin((double)FAR_DROP / dist) * UNITS_PER_RADIAN);
        if (*up < low) *up = low;
    }
    if (*down < 0) *down = 0; /* the game's own view is always allowed */
    if (*up > 0) *up = 0;
}

static void tilt(uint32_t cam, int push, int32_t dt) {
    const int old = (int16_t)psx_mod_read_half(cam + 0x234u);
    int pitch = old;
    if (push != 0) {
        s_frac_y += PITCH_PER_VBLANK * push / (128 - DEAD_ZONE) * dt;
        const int step = (int)s_frac_y;
        s_frac_y -= step;
        pitch += step;
    } else {
        s_frac_y = 0;
        for (int32_t v = 0; v < dt && pitch != 0; v++) {
            const int back = pitch / PITCH_RETURN;
            pitch -= back ? back : (pitch > 0 ? 1 : -1);
        }
    }
    if (pitch != 0) {
        int up, down;
        pitch_limits(&up, &down);
        if (pitch > down) {
            const int settle = old - PITCH_SETTLE * dt;
            if (pitch > settle) pitch = settle > down ? settle : down;
        }
        if (pitch < up) pitch = up;
    }
    if (pitch == old) return;
    psx_mod_write_half(cam + 0x234u, (uint16_t)(int16_t)pitch);
    s_pitched++;
}

static void mode3_entry(struct CPUState* cpu, uint32_t address) {
    (void)address;
    const uint32_t cam = cpu->gpr[4];
    if (!in_ram(cam)) return;
    if (!(s_env >= 0 ? s_env : s_on)) {
        if (psx_mod_read_half(cam + 0x234u) != 0) psx_mod_write_half(cam + 0x234u, 0);
        return;
    }
    const int32_t dt = (int32_t)psx_mod_read_word(cam + 0x80u);
    if (dt <= 0 || dt > 8) return;
    const int32_t mode = (int32_t)psx_mod_read_word(cam + 0x2A0u);
    const int ours = mode == 3 || (mode >= 15 && mode <= 17 && psx_mod_read_word(BOSS_TARGET) == 0);
    int x = 0, y = 0;
    if (ours && psx_mod_read_byte(PAD_STATUS) == 0x00u && psx_mod_read_byte(PAD_TYPE) == 0x73u) {
        x = push_of(PAD_RX);
        y = push_of(PAD_RY) * (s_env_y != -2 ? s_env_y : s_y);
        /* A mostly sideways push must not tilt the view. */
        if (2 * abs(y) < abs(x)) y = 0;
    }
    turn(cam, x, dt);
    tilt(cam, y, dt);
}

static int up_down(const char* v) { return !strcmp(v, "off") ? 0 : !strcmp(v, "inverted") ? -1 : 1; }
static void activate(void) {
    char v[8];
    s_on = psx_mod_current_option_value("right_stick", v, sizeof v) ? strcmp(v, "false") != 0 : 1;
    char y[16];
    s_y = psx_mod_current_option_value("up_down", y, sizeof y) ? up_down(y) : 1;
}
static void read_env(void) {
    const char* e = getenv("SM_CAMERA");
    s_env = e && *e ? (e[0] != '0') : -1;
    e = getenv("SM_CAMERA_Y");
    s_env_y = e && *e ? up_down(e) : -2;
}

/* Debug server: mod_cmd sm_camera "" (state and counters), "s+" / "s-" (turn direction), for test runs. */
static int command(const char* args, char* reply, int cap) {
    if (args && args[0] == 's') s_sign = args[1] == '-' ? -1 : 1;
    return snprintf(reply, (size_t)cap, "{\"on\":%d,\"env\":%d,\"sign\":%d,\"up_down\":%d,"
                    "\"turns\":%llu,\"cancelled\":%llu,\"pitched\":%llu}",
                    s_on, s_env, s_sign, s_env_y != -2 ? s_env_y : s_y, (unsigned long long)s_turns,
                    (unsigned long long)s_cancelled, (unsigned long long)s_pitched) < cap ? 0 : -1;
}

PSX_MOD_CONSTRUCTOR(sm_register_camera) {
    read_env();
    (void)psx_mod_register_activation_plugin(ID, activate);
    (void)psx_mod_register_command("sm_camera", command);
    (void)psx_mod_register_instruction_plugin(ID, MODE3_ENTRY, ADDIU_SP_M160, mode3_entry);
}
