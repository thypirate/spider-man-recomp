/* Spider-Man: left-stick menu navigation (sm.enhancement.menu-stick).
 *
 * The game's general menu object (updated by 0x800174CC once per picture) reads an Up-held byte at 0x800A4E94 and a
 * Down-held byte at 0x800A4EA4, with its own repeat for a held direction. The pad routine 0x8006B514 copies the raw
 * data of the pad (0x800A50EC, new every vblank) to 0x800A5130 and rebuilds the button bytes from the copy, on every
 * call. The main-menu module (code at 0x800C6800 and above) calls that routine before its own button handling; play
 * calls it from below that address.
 *
 * The first hook runs at the general menu updater's entry. With a good analog pad and no D-pad direction pressed, a
 * vertical stick push of at least 64 writes the matching held byte. The D-pad therefore keeps priority and its repeat
 * stays the game's. The second hook runs at the pad routine's entry, but only for the main-menu module: with a good
 * analog pad and no D-pad button pressed, it clears the active-low D-pad bit for the longer stick axis in the raw data
 * (the copy would be overwritten). The routine then rebuilds the button bytes with that direction held, so main-menu
 * pages see the stick like the D-pad. A return address below 0x800C6800 is left alone, so play is unchanged.
 *
 * Only pad bytes are read or written and no input state is kept between calls, so savestates and rewind see the same
 * game state. SM_MENU_STICK=0 switches both hooks off for a test run. The debug command sm_menu_stick reports that
 * override and a call counter for each hook. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#include "cpu_state.h"
#include "mod_plugins.h"

#define ID "sm.menu-stick"
#define GENERAL_MENU_ENTRY 0x800174CCu
#define PAD_ROUTINE_ENTRY 0x8006B514u
#define MAIN_MENU_BASE 0x800C6800u

#define PAD_RAW 0x800A50ECu
#define PAD_COPY 0x800A5130u
/* The same layout in both. */
#define PAD_STATUS 0u
#define PAD_TYPE 1u
#define PAD_DPAD 2u
#define PAD_LX 6u
#define PAD_LY 7u
#define MENU_UP_HELD 0x800A4E94u
#define MENU_DOWN_HELD 0x800A4EA4u

#define DPAD_UP 0x10u
#define DPAD_RIGHT 0x20u
#define DPAD_DOWN 0x40u
#define DPAD_LEFT 0x80u
#define DPAD_MASK 0xF0u
#define STICK_TRAVEL 64

static int s_env = -1; /* -1 = default on, 0 = off for a test run, 1 = on */
static uint64_t s_general_calls, s_main_menu_calls;

static int analog_good(uint32_t pad) {
    return psx_mod_read_byte(pad + PAD_STATUS) == 0x00u && psx_mod_read_byte(pad + PAD_TYPE) == 0x73u;
}

static int stick_delta(uint32_t address) { return (int)psx_mod_read_byte(address) - 128; }

static void general_menu_entry(struct CPUState *cpu, uint32_t address) {
    (void)cpu;
    (void)address;
    if (s_env == 0) return;
    s_general_calls++;
    if (!analog_good(PAD_COPY)) return;
    /* A pressed D-pad direction is active low and always wins. */
    if ((psx_mod_read_byte(PAD_COPY + PAD_DPAD) & DPAD_MASK) != DPAD_MASK) return;
    const int y = stick_delta(PAD_COPY + PAD_LY);
    if (y <= -STICK_TRAVEL)
        psx_mod_write_byte(MENU_UP_HELD, 1);
    else if (y >= STICK_TRAVEL)
        psx_mod_write_byte(MENU_DOWN_HELD, 1);
}

static void pad_routine_entry(struct CPUState *cpu, uint32_t address) {
    (void)address;
    if (s_env == 0 || (cpu->gpr[31] & 0x1FFFFFFFu) < (MAIN_MENU_BASE & 0x1FFFFFFFu)) return;
    s_main_menu_calls++;
    if (!analog_good(PAD_RAW)) return;
    const uint8_t buttons = psx_mod_read_byte(PAD_RAW + PAD_DPAD);
    if ((buttons & DPAD_MASK) != DPAD_MASK) return;
    const int x = stick_delta(PAD_RAW + PAD_LX), y = stick_delta(PAD_RAW + PAD_LY);
    const int ax = x < 0 ? -x : x, ay = y < 0 ? -y : y;
    uint8_t bit = 0;
    if (ax > ay) {
        if (ax >= STICK_TRAVEL) bit = x < 0 ? DPAD_LEFT : DPAD_RIGHT;
    } else {
        /* Equal axes choose up or down, as in the shared menu provider. */
        if (ay >= STICK_TRAVEL) bit = y < 0 ? DPAD_UP : DPAD_DOWN;
    }
    if (bit) psx_mod_write_byte(PAD_RAW + PAD_DPAD, (uint8_t)(buttons & (uint8_t)~bit));
}

static int command(const char *args, char *reply, int cap) {
    (void)args;
    return snprintf(reply, (size_t)cap, "{\"on\":%d,\"env\":%d,\"general\":%llu,\"main_menu\":%llu}",
                    s_env != 0, s_env, (unsigned long long)s_general_calls,
                    (unsigned long long)s_main_menu_calls) < cap ? 0 : -1;
}

PSX_MOD_CONSTRUCTOR(sm_register_menu_stick) {
    const char *e = getenv("SM_MENU_STICK");
    s_env = e && *e ? (e[0] != '0') : -1;
    (void)psx_mod_register_command("sm_menu_stick", command);
    (void)psx_mod_register_function_entry_plugin(ID, GENERAL_MENU_ENTRY, general_menu_entry);
    (void)psx_mod_register_function_entry_plugin(ID, PAD_ROUTINE_ENTRY, pad_routine_entry);
}
