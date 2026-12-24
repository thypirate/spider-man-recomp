/* Spider-Man: no control of Spider-Man while an in-game cutscene runs (sm.enhancement.cutscene-control).
 *
 * A cutscene is several scripts running side by side: one drives Spider-Man (object +0x1A8, "under a scene script"),
 * others drive the camera, the people and the black bars. The game frees Spider-Man when his own script ends or is
 * skipped, not when the scene does, and covers some gaps with an input lock of a fixed length (object +0xF38). (O, at rate
 * 30 without input: the l3a5 and l5a3 openings give control back 6 to 20 vblanks before the bars go.) Control left on
 * for good after a skip was a fault of our 60 fps mode, fixed in sm_rate.c ("Scene skip"), not of the game.
 *
 * The scenes' scripts turn the bars on at the start of a scene and off at its end (0x800B58D8, bar height), and the game's own
 * level code reads that as "a scene is on". The hook runs in the player's input routine 0x80053360 where it reads the
 * input lock: while the bars are up and no script holds Spider-Man, the lock is renewed every pass, so the game's own
 * code clears the buttons. The bars of the aiming view (object +0x900, +0xE00) are not a cutscene.
 *
 * X still skips a scene the game lets the player skip (object +0x1A0): the hook puts Spider-Man back under the scene
 * script for that pass and asks for the skip, so the game ends the scene its own way, with him at the scene's end
 * position (+0x1A4; some scenes have him wait below the map). Control always comes back: if the bars stay up although
 * the scene is over, X (after a second) or time frees Spider-Man until the next scene.
 *
 * Test aid: SM_CUTSCENE_LOCK=0 or 1 overrides the option for a run. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cpu_state.h"
#include "mod_plugins.h"

#define ID "sm.cutscene-control"
#define READ_LOCK 0x800535CCu /* lw $v1,0xF38($s0); $a2 = vblanks of this pass */
#define LW_V1_F38_S0 0x8E030F38u
#define PLAYER 0x800B5268u
#define CAMERA 0x800B5834u
#define BARS 0x800B58D8u
#define SKIP_REQUEST 0x800B4F58u
#define SCENE_CAMERA 5      /* camera mode of the scripted cameras */
#define RENEW 64            /* the lock we write, on top of the pass's own vblanks */
#define SKIP_AFTER 15       /* vblanks of our hold before X asks for the skip again: gaps between two scenes pass first */
#define FREE_ON_X_AFTER 60  /* vblanks of our hold without a scripted camera before X frees Spider-Man */
#define FREE_AFTER 600      /* the same without X */
#define FREE_AFTER_ANY 3600 /* whatever the camera does */

static int s_on = 1, s_env = -1;
static int32_t s_expect;      /* the lock left after our last write; another value is the game's own lock */
static int32_t s_held;        /* vblanks of this hold */
static int32_t s_plain;       /* of these, in a row without a scripted camera */
static int s_skippable;       /* the scene behind the bars now is one the game lets the player skip */
static int s_ours, s_letting_go, s_freed; /* s_freed: given back while the bars were still up */
static uint64_t s_holds, s_passes, s_skips, s_releases;

static int in_ram(uint32_t a) { return a >= 0x80010000u && a < 0x80200000u && (a & 3u) == 0; }

static void let_go(uint32_t obj) {
    if (s_ours && (int32_t)psx_mod_read_word(obj + 0xF38u) == s_expect) psx_mod_write_word(obj + 0xF38u, 0);
    s_ours = 0;
}

static void read_lock(struct CPUState* cpu, uint32_t address) {
    (void)address;
    const uint32_t obj = cpu->gpr[16];
    const int32_t dt = (int32_t)cpu->gpr[6];
    if (!in_ram(obj) || obj != psx_mod_read_word(PLAYER) || dt < 0 || dt > 60) return;
    const int32_t lock = (int32_t)psx_mod_read_word(obj + 0xF38u);
    if (s_ours && lock != s_expect) s_ours = 0; /* the game set its own lock meanwhile */

    const int bars = (int32_t)psx_mod_read_word(BARS) > 0;
    if (!(s_env >= 0 ? s_env : s_on) || !bars) {
        let_go(obj);
        s_held = s_plain = s_letting_go = s_freed = s_skippable = 0;
        return;
    }
    if (psx_mod_read_word(obj + 0x1A8u) != 0) { /* a scene script holds him */
        s_skippable = psx_mod_read_word(obj + 0x1A0u) != 0;
        let_go(obj);
        s_held = s_plain = s_letting_go = s_freed = 0;
        return;
    }
    if (s_freed || psx_mod_read_word(obj + 0x900u) != 0 || psx_mod_read_word(obj + 0xE00u) != 0) {
        let_go(obj);
        return;
    }
    if (!s_ours && lock > 0) return; /* the game's own lock is running */

    if (!s_ours) s_holds++;
    s_held += dt;
    const uint32_t cam = psx_mod_read_word(CAMERA);
    s_plain = in_ram(cam) && psx_mod_read_word(cam + 0x2A0u) == SCENE_CAMERA ? 0 : s_plain + dt;
    const uint32_t pad = psx_mod_read_word(obj + 0xF28u);
    const int x = in_ram(pad & ~3u) && psx_mod_read_byte(pad + 0x31u) != 0;
    if (x && s_skippable && s_held >= SKIP_AFTER) {
        if (s_ours) psx_mod_write_word(obj + 0xF38u, 0);
        s_ours = s_held = s_plain = 0;
        s_skippable = 0; /* once: a script that ignores it plays on, with him held */
        psx_mod_write_word(obj + 0x1A8u, 1);
        psx_mod_write_word(SKIP_REQUEST, 1);
        s_skips++;
        return;
    }
    if ((x && s_plain >= FREE_ON_X_AFTER) || s_plain >= FREE_AFTER || s_held >= FREE_AFTER_ANY)
        s_letting_go = 1;
    /* Free him once X is up: the lock clears the pad records, so a held X would count as a new press and make him jump. */
    if (s_letting_go && !x && !(in_ram(pad & ~3u) && psx_mod_read_byte(pad + 0x30u) != 0)) {
        s_freed = 1;
        s_releases++;
        let_go(obj);
        return;
    }
    /* The game puts the animation speed (+0x148) back from +0xF30 when a lock runs out: keep that harmless. */
    psx_mod_write_half(obj + 0xF30u, psx_mod_read_half(obj + 0x148u));
    psx_mod_write_word(obj + 0xF38u, (uint32_t)(RENEW + dt));
    s_expect = RENEW;
    s_ours = 1;
    s_passes++;
}

static void activate(void) {
    char v[8];
    s_on = psx_mod_current_option_value("hold", v, sizeof v) ? strcmp(v, "false") != 0 : 1;
}

/* Debug server: mod_cmd sm_cutscene "" (state and counters), for test runs. */
static int command(const char* args, char* reply, int cap) {
    (void)args;
    return snprintf(reply, (size_t)cap,
                    "{\"on\":%d,\"env\":%d,\"ours\":%d,\"held\":%d,\"freed\":%d,\"holds\":%llu,\"passes\":%llu,"
                    "\"skips\":%llu,\"releases\":%llu}",
                    s_on, s_env, s_ours, s_held, s_freed, (unsigned long long)s_holds, (unsigned long long)s_passes,
                    (unsigned long long)s_skips, (unsigned long long)s_releases) < cap ? 0 : -1;
}

PSX_MOD_CONSTRUCTOR(sm_register_cutscene) {
    const char* e = getenv("SM_CUTSCENE_LOCK");
    s_env = e && *e ? (e[0] != '0') : -1;
    (void)psx_mod_register_activation_plugin(ID, activate);
    (void)psx_mod_register_command("sm_cutscene", command);
    (void)psx_mod_register_instruction_plugin(ID, READ_LOCK, LW_V1_F38_S0, read_lock);
}
