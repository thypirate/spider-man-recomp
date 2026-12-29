/* Spider-Man: in-game cutscenes without the black bars (sm.enhancement.cutscene-bars).
 *
 * 0x800762D4 runs every frame. It sets the draw area, smaller by the bar height (0x800B58D8, 30 rows in a cutscene) at
 * the top and the bottom, and then draws one black flat quad over each strip. The camera and the culling do not know
 * about the bars, so the game draws the scene behind them too. (O, 15 level openings.) In two openings the bars hide the
 * end of the set: l2a2 (Scorpion; the city shows below the office floor) and l5a2 (Venom; a gap below the street).
 * l5a2 keeps its bars below an 85-pixel margin. l2a2 keeps them at every width: the console cannot draw floor nearer
 * than half the projection distance, and the smaller angle raises that distance, so the edge of the floor stays in view.
 * At 4:3 every scene keeps the bars.
 * The filled choice also shrinks the stored camera angle so widescreen cutscenes keep the original framing. A scene that
 * keeps its bars keeps its angle.
 *
 * The hook runs at the loop step after each bar ("addiu $a3,$a3,1", $a2 = the bar's packet, $a3 = 0 for the first). It
 * gives the draw area its full height back and makes the bar zero rows high. The bar height itself stays:
 * scripts and the cutscene lock read it. The aiming view has the same bars (object +0x900, its flag, and +0xE00,
 * its ramp); those stay.
 *
 * Test aid: SM_CUTSCENE_BARS=original or filled overrides the option for a run. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cpu_state.h"
#include "mod_plugins.h"

#define ID "sm.cutscene-bars"
#define BARS_STEP 0x80076434u
#define ADDIU_A3_A3_1 0x24E70001u
#define PLAYER 0x800B5268u
#define BARS 0x800B58D8u
#define LEVEL_NAME 0x800A568Cu /* "l2a2_t": the name of the level's trigger file */
#define SCREEN_H 240
#define OPEN_SET_MIN_MARGIN 85

static int s_filled;
static uint64_t s_removed, s_aiming, s_open_set, s_refused, s_zoomed;

static int in_ram(uint32_t a) { return a >= 0x80010000u && a < 0x80200000u && (a & 3u) == 0; }

/* A level whose cutscene has nothing to show behind the bars at this margin. */
static int open_set(int margin) {
    char name[5] = {0};
    for (uint32_t i = 0; i < 4u; i++) name[i] = (char)psx_mod_read_byte(LEVEL_NAME + i);
    return !strcmp(name, "l2a2") || (margin < OPEN_SET_MIN_MARGIN && !strcmp(name, "l5a2"));
}

static int aiming_view(void) {
    const uint32_t obj = psx_mod_read_word(PLAYER);
    return in_ram(obj) && (psx_mod_read_word(obj + 0x900u) != 0 ||
                           psx_mod_read_word(obj + 0xE00u) != 0);
}

static uint32_t framed_angle(uint32_t angle, uint32_t bar, int margin) {
    if (bar > 60u) bar = 60u;
    const uint32_t zoomed = angle * (120u - bar) / 120u;
    const uint32_t widest = angle * 256u / (256u + (uint32_t)margin);
    return zoomed > widest ? zoomed : widest;
}

static int widescreen_margin(void) {
    const int margin = (int)psx_mod_widescreen_x_margin();
    return margin > 0 ? margin : 0;
}

static void bar_drawn(struct CPUState* cpu, uint32_t address) {
    (void)address;
    if (!s_filled) return;
    if (aiming_view()) {
        s_aiming++;
        return;
    }
    const int margin = widescreen_margin();
    if (margin == 0) return;
    if (open_set(margin)) {
        s_open_set++;
        return;
    }
    const uint32_t bar = 0x80000000u | (cpu->gpr[6] & 0x1FFFFFu);
    if (cpu->gpr[7] == 0) {
        /* The draw area packet (tag, 0xE3 top left, 0xE4 bottom right) lies right before the first bar.
         * Y starts at bit 10. */
        const uint32_t h = psx_mod_read_word(BARS);
        const uint32_t top = psx_mod_read_word(bar - 8u), bottom = psx_mod_read_word(bar - 4u);
        if (h > SCREEN_H / 2 || top >> 24 != 0xE3u || bottom >> 24 != 0xE4u || ((top >> 10) & 0x3FFu) < h) {
            s_refused++;
            return;
        }
        psx_mod_write_word(bar - 8u, top - (h << 10));
        psx_mod_write_word(bar - 4u, bottom + (h << 10));
    }
    for (uint32_t y = 10u; y <= 22u; y += 4u) psx_mod_write_half(bar + y, 0);
    s_removed++;
}

static void cutscene_angle(struct CPUState* cpu, uint32_t address) {
    (void)address;
    if (!s_filled) return;
    const uint32_t bar = psx_mod_read_word(BARS);
    const int margin = widescreen_margin();
    if (bar == 0u || margin <= 0 || aiming_view() || open_set(margin)) return;
    const uint32_t angle = cpu->gpr[2];
    const uint32_t framed = framed_angle(angle, bar, margin);
    if (framed != angle) {
        cpu->gpr[2] = framed;
        s_zoomed++;
    }
}

static void activate(void) {
    char v[16];
    const char* e = getenv("SM_CUTSCENE_BARS");
    if (e && *e) s_filled = !strcmp(e, "filled");
    else s_filled = psx_mod_current_option_value("bars", v, sizeof v) && !strcmp(v, "filled");
}

/* Debug server: mod_cmd sm_bars "" (state and counters), for test runs. */
static int command(const char* args, char* reply, int cap) {
    (void)args;
    return snprintf(reply, (size_t)cap,
                    "{\"filled\":%d,\"removed\":%llu,\"zoomed\":%llu,\"aiming\":%llu,"
                    "\"open_set\":%llu,\"refused\":%llu}",
                    s_filled, (unsigned long long)s_removed, (unsigned long long)s_zoomed,
                    (unsigned long long)s_aiming, (unsigned long long)s_open_set,
                    (unsigned long long)s_refused) < cap ? 0 : -1;
}

PSX_MOD_CONSTRUCTOR(sm_register_bars) {
    (void)psx_mod_register_activation_plugin(ID, activate);
    (void)psx_mod_register_command("sm_bars", command);
    (void)psx_mod_register_instruction_plugin(ID, BARS_STEP, ADDIU_A3_A3_1, bar_drawn);
    (void)psx_mod_register_instruction_plugin(ID, 0x8002BDE4u, 0xA602000Cu, cutscene_angle);
}
