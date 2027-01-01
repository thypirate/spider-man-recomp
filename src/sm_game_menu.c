/* The in-game menu (F10, Ctrl+L, or Select + L3): recomp-ui's full menu.
 *
 * Without a provider from the game the runtime offers that menu only to games
 * with more than one disc, and a one-disc game gets the small one (fullscreen,
 * window size, volume, resume). Registering it here gives this game all of its
 * rows.
 * It needs OpenGL; the other renderers keep the small menu.
 * Builds without the launcher have no recomp-ui, so nothing is registered.
 */
#if defined(RECOMP_LAUNCHER) && defined(__has_include)
#if __has_include("recomp_ui_psx_menu.h") && __has_include("psx_menu_host.h")
#include "common/launcher_look.h"
#include "menu_looks.h"
#include "mod_plugins.h"
#include "psx_menu_host.h"
#include "psx_savestate_menu.h"
#include "recomp_ui_psx_menu.h"

/* The page "Game": this port's own options (mods/preloaded/packages). Steady walls is
 * the port's Steady Geometry feature, which switches PGXP here (game.toml:
 * pgxp_mod_only), so the PGXP row of the Graphics page is that feature too. */
static const char *const k_off_on[] = {"Off", "On"};
static const char *const k_false_true[] = {"false", "true"};
static const char *const k_distance[] = {"Original", "Farther"};
static const char *const k_fog[] = {"original", "1_5"};
static const char *const k_response[] = {"Original", "Quick"};
static const char *const k_response_values[] = {"original", "quick"};
static const RecompUiPsxMenuRow k_game_rows[] = {
    {.page = "Game", .label = "Camera stick", .help = "Turn the camera around the hero with the right stick.",
     .choices = k_off_on, .choice_count = 2, .package = "sm.enhancement.camera", .feature = "camera",
     .option = "right_stick", .values = k_false_true},
    {.page = "Game", .label = "Turning and aiming", .help = "Quick reacts sooner. Original is the PlayStation timing.",
     .choices = k_response, .choice_count = 2, .package = "sm.enhancement.response", .feature = "response",
     .option = "mode", .values = k_response_values},
    {.page = "Game", .label = "View distance", .help = "How far the city is drawn.",
     .choices = k_distance, .choice_count = 2, .package = "sm.enhancement.draw-distance", .feature = "draw-distance",
     .option = "view_distance", .values = k_fog},
    {.page = "Game", .label = "Steady walls", .help = "Keeps walls and streets from wobbling.",
     .choices = k_off_on, .choice_count = 2, .package = "sm.enhancement.geometry", .feature = "geometry"},
    {.page = "Graphics", .label = "PGXP precision", .help = "Steadier 3D: polygons stop wobbling. Applies with a quick restart.",
     .choices = k_off_on, .choice_count = 2, .package = "sm.enhancement.geometry", .feature = "geometry"},
};

PSX_MOD_CONSTRUCTOR(sm_register_game_menu) {
    recomp_ui_psx_menu_set_look(port_menu_look_spider_man(k_game_rows, (int)(sizeof k_game_rows / sizeof k_game_rows[0])));
    (void)psx_menu_set_provider(recomp_ui_psx_menu_provider());
    /* The save states (F7) and the launcher in the same look. */
    psx_savestate_menu_set_painter(port_savestate_look_spider_man());
    recomp_launcher_set_look(port_launcher_look_spider_man());
}
#endif
#endif
