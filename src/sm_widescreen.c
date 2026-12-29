/* Spider-Man: widescreen view (sm.enhancement.widescreen).
 *
 * The framework shows more to the left and right of the original picture in the levels (3D scenes); menus, movies and
 * loading screens stay 4:3 with side bars. The game's own assumptions that the screen is 4:3 (culling at the screen
 * edges, full-screen quads) are moved out by the same margin here, only while a wide view is active; at 4:3 the
 * margin is 0 and every hook leaves the original values. Fixed widescreen choices and Fit to screen can reach 12:5;
 * real 2560x1080 and 3440x1440 monitors are 2.370 and 2.389, wider than 21:9.
 * Test aid: SM_WIDESCREEN=16:9, 21:9, 4:3 or fit overrides the option; SM_SIDE_FILL the side bars; SM_MOVIE_FIT the
 * movie size; the debug command "sm_widescreen" reports the margin. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cpu_state.h"
#include "mod_plugins.h"

#define ID "sm.widescreen"
#define WIDESCREEN_MAX_NUM 12u
#define WIDESCREEN_MAX_DEN 5u

/* Pixels added on each side of the 512-wide screen: 0 at 4:3. */
static int margin(void) { const int m = (int)psx_mod_widescreen_x_margin(); return m > 0 ? m : 0; }
/* Screen X of a packed screen word whose bits 13-15 carry clip codes: bits 0-12, sign-extended. */
static int32_t word_x(uint32_t w) { return (int32_t)(w << 19) >> 19; }

/* World frustum. Each frame 0x80075D18 builds the view's clip planes (rows at 0x800BA8DC, loaded into the GTE light
 * and colour matrices for the world test at 0x8007B1B4) from the view box: the side planes take their slope from half
 * the box width, read as "subu $v0,$v0,<X min>" after loading X max (512) at three sites. A world piece outside a 4:3
 * side plane is never drawn, which leaves black wedges in the side margins. The hook adds both margins to the width
 * there; the projection distance (computed earlier from the same box) and the box itself stay as they are. */
#define PLANES_A 0x80075ECCu
#define PLANES_B 0x80075F64u
#define PLANES_C 0x80076058u
#define SUBU_V0_V0_A0 0x00441023u
#define SUBU_V0_V0_V1 0x00431023u
static uint64_t s_planes_widened;
static void frustum_width(struct CPUState* cpu, uint32_t address) {
    (void)address;
    const int m = margin();
    if (!m) return;
    cpu->gpr[2] = (uint32_t)((int32_t)cpu->gpr[2] + 2 * m);
    s_planes_widened++;
}

/* Object cull at the screen sides. The mesh transforms (0x8007BBD4, 0x8007BD04, 0x8007F2C8) project every vertex of
 * an object and fold its screen word into $v0 (starts 0x60006000) with "and $v0,$v0,$t2"; the caller drops the
 * object when a bit survives. In the word, bits 0-12 hold the screen X (sign-extended from bit 12), bit 13 is X < 0
 * and bit 14 is X >= the view width ($t4 low half, 512), so an object with every vertex left or right of the 4:3
 * picture is dropped and leaves a hole in the side margins. Before the AND, bit 13 stays only for X < -margin and
 * bit 14 only for X >= width + margin. $t2 was already stored and is reloaded per vertex, so only the fold changes;
 * the drawn vertices are untouched. */
#define OBJ_FOLD_A 0x8007BCC0u
#define OBJ_FOLD_B 0x8007BDC4u
#define OBJ_FOLD_C 0x8007F368u
#define AND_V0_V0_T2 0x004A1024u
static uint64_t s_fold_kept;
static void obj_fold(struct CPUState* cpu, uint32_t address) {
    (void)address;
    const int m = margin();
    if (!m) return;
    uint32_t w = cpu->gpr[10];
    const int32_t x = (int32_t)(w << 19) >> 19;
    const int32_t width = (int32_t)(cpu->gpr[12] & 0xFFFFu);
    if ((w & 0x2000u) && x >= -m) { w &= ~0x2000u; s_fold_kept++; }
    if ((w & 0x4000u) && x < width + m) { w &= ~0x4000u; s_fold_kept++; }
    cpu->gpr[10] = w;
}

/* Polygon cull of the same objects. The drawer at 0x8007F394 ANDs the four vertex words of each polygon
 * ($s0-$s3) into $t7 and drops the polygon on mask 0x6000E000, so a polygon with every vertex left (bit 13) or right
 * (bit 14) of the 4:3 picture is dropped. The test sits in a branch delay slot; the hook runs on the AND before it
 * ("and $t7,$t7,$s3") and leaves bit 13 in $t7 only if all four X are < -margin, bit 14 only if all are >= width +
 * margin; the AND with $s3 then keeps the vanilla bits of the fourth word. */
#define POLY_FOLD 0x8007F474u
#define AND_T7_T7_S3 0x01F37824u
#define VIEW_PTR 0x800B5918u
static uint64_t s_poly_kept;
static void poly_fold(struct CPUState* cpu, uint32_t address) {
    (void)address;
    const int m = margin();
    if (!m) return;
    uint32_t t7 = cpu->gpr[15];
    if (!(t7 & 0x6000u)) return;
    const uint32_t view = psx_mod_read_word(VIEW_PTR & 0x1FFFFFu);
    const int32_t width = (int32_t)(psx_mod_read_word(view & 0x1FFFFFu) & 0xFFFFu);
    int all_left = 1, all_right = 1;
    for (int r = 16; r <= 19; r++) {
        const int32_t x = word_x(cpu->gpr[r]);
        if (x >= -m) all_left = 0;
        if (x < width + m) all_right = 0;
    }
    if ((t7 & 0x2000u) && !all_left) { t7 &= ~0x2000u; s_poly_kept++; }
    if ((t7 & 0x4000u) && !all_right) { t7 &= ~0x4000u; s_poly_kept++; }
    cpu->gpr[15] = t7;
}

/* Subdivided polygons. Large near polygons are cut into a grid (0x8007D33C), each grid point projected and stored
 * as a packed screen word in the same form ($s0: bit 13 X < 0, bit 14 X >= the width in $s4) before
 * "sw $s0,0($a1)"; the grid's pieces are dropped by folds on those bits (0x8007D6BC and the like). Before the store,
 * the bits are cleared for points inside the side margins. The GPU reads only bits 0-10 of X, so the drawn point is
 * the same. */
#define GRID_STORE 0x8007D454u
#define SW_S0_0_A1 0xACB00000u
static uint64_t s_grid_kept;
static void grid_store(struct CPUState* cpu, uint32_t address) {
    (void)address;
    const int m = margin();
    if (!m) return;
    uint32_t w = cpu->gpr[16];
    const int32_t x = word_x(w);
    const int32_t width = (int32_t)(cpu->gpr[20] & 0xFFFFu);
    if ((w & 0x2000u) && x >= -m) { w &= ~0x2000u; s_grid_kept++; }
    if ((w & 0x4000u) && x < width + m) { w &= ~0x4000u; s_grid_kept++; }
    cpu->gpr[16] = w;
}

/* Cutscene letterbox. 0x800762D4 draws the two black bars as flat quads from X 0 to 0x200 ($t1), writing the X
 * fields with "sh $zr" and "sh $t1"; the hook on the loop step after each bar ("addiu $a3,$a3,1") moves the four X
 * fields of the packet in $a2 out by the margin, so the bars cover the side margins too. */
#define BARS_STEP 0x80076434u
#define ADDIU_A3_A3_1 0x24E70001u
#define SCREEN_W 512
static uint64_t s_bars_widened;
/* Moves the X fields of a flat quad (offsets 8, 12, 16, 20) that sit on a 4:3 screen edge out by the margin. */
static void quad_to_edges(uint32_t prim, int m) {
    prim &= 0x1FFFFFu;
    for (uint32_t off = 8u; off <= 20u; off += 4u) {
        const int32_t x = (int16_t)psx_mod_read_half(prim + off);
        if (x <= 0) psx_mod_write_half(prim + off, (uint16_t)(int16_t)(x - m));
        else if (x >= SCREEN_W) psx_mod_write_half(prim + off, (uint16_t)(int16_t)(x + m));
    }
}
static void letterbox_bar(struct CPUState* cpu, uint32_t address) {
    (void)address;
    const int m = margin();
    if (!m) return;
    quad_to_edges(cpu->gpr[6], m);
    s_bars_widened++;
}

/* Screen wipe. 0x80060D0C closes the picture with four flat quads around a shrinking box (left one from X 0, right
 * one to 0x200, top and bottom between them); the hook at the join after each quad ("lui $a2,0x800B") moves the
 * edges that sit on the 4:3 sides out by the margin, so the wipe covers the side margins too. */
#define WIPE_JOIN 0x80060E38u
#define LUI_A2_800B 0x3C06800Bu
static uint64_t s_wipe_widened;
static void wipe_quad(struct CPUState* cpu, uint32_t address) {
    (void)address;
    const int m = margin();
    if (!m) return;
    quad_to_edges(cpu->gpr[7], m);
    s_wipe_widened++;
}

/* Pause and game-over screens. Both are drawn for the 512-wide screen over a picture that is wider here, so the blue
 * tint, the menu's white frame and the light strip behind the button line stopped at the 4:3 edges. Only what already
 * touches a side of the screen moves out; the emblem, the texts and the HUD keep their place and size. The routines
 * are named after the notes of the spider-man-decomp project (SomeoneIsWorking, MIT). OVERLAY_MARGIN adds 2 pixels
 * because the margin is rounded down.
 *
 * Tint: Pause_drawEmblem (0x8006A21C) draws a mirrored mesh of blended triangles and quads, red for the emblem and blue
 * around it. Only corners of blue quads lie on X 0 and 512. Before "sw $v1,0($t0)" links a finished face, those move
 * out; neighbouring faces share them, so no gap or overlap appears.
 * Frame: the menu box (0x8006D7C4: X in $a0, width in $a2) grows at its entry when it spans the whole screen; smaller
 * boxes stay.
 * Strip: Bar_draw (0x8006D34C: X in $a0, width in $a2) draws from X 512 to the left with a negative width; the start
 * moves out and the inner end stays. */
#define EMBLEM_FACE 0x8006A650u
#define SW_V1_0_T0 0xAD030000u
#define MENU_BOX 0x8006D7C4u
#define ADDIU_SP_SP_M80 0x27BDFFB0u
#define MENU_STRIP 0x8006D34Cu
#define ADDIU_SP_SP_M40 0x27BDFFD8u
#define FLAT_QUAD_BLENDED 0x2Au
#define OVERLAY_MARGIN(m) ((m) + 2)
static uint64_t s_tint_widened, s_box_opened, s_strip_widened;
static void emblem_face(struct CPUState* cpu, uint32_t address) {
    (void)address;
    const int m = margin();
    if (!m) return;
    const uint32_t prim = cpu->gpr[8];
    /* Triangles have no corner on a side, and a fourth corner's offset would be the next packet. */
    if (psx_mod_read_word((prim + 4u) & 0x1FFFFFu) >> 24 != FLAT_QUAD_BLENDED) return;
    quad_to_edges(prim, OVERLAY_MARGIN(m));
    s_tint_widened++;
}
static void menu_box(struct CPUState* cpu, uint32_t address) {
    (void)address;
    const int m = margin();
    const int32_t x = (int32_t)cpu->gpr[4], width = (int32_t)cpu->gpr[6];
    if (!m || x > 0 || x + width < SCREEN_W) return;
    cpu->gpr[4] = (uint32_t)(x - OVERLAY_MARGIN(m));
    cpu->gpr[6] = (uint32_t)(width + 2 * OVERLAY_MARGIN(m));
    s_box_opened++;
}
static void menu_strip(struct CPUState* cpu, uint32_t address) {
    (void)address;
    const int m = margin();
    const int32_t x = (int32_t)cpu->gpr[4], width = (int32_t)cpu->gpr[6];
    if (!m || x != SCREEN_W || width >= 0) return;
    cpu->gpr[4] = (uint32_t)(x + OVERLAY_MARGIN(m));
    cpu->gpr[6] = (uint32_t)(width - OVERLAY_MARGIN(m));
    s_strip_widened++;
}

/* Stills. A level ends on its last picture: Screen_exitTint (0x800604CC) copies it to the other frame buffer, reads one
 * buffer back row by row, makes it dark blue (red and green a sixth of r + g + b, blue a third) and writes it again.
 * After a death the game-over loop (0x800160EC) copies that buffer once more and draws only its menu over it. All of it
 * covers 512 columns, so the side margins kept the untinted level and differed between the two buffers. The hooks
 * repeat each step in the margins once the game's own step is done; each reads the row range from the RECT the game
 * passed (x, y, w, h halfwords on the stack).
 * No 3D is drawn over a still, so after 45 vblanks the framework took it for a flat 4:3 screen. A stamp of the game's
 * vblank count, renewed by every pass of the menu loop, keeps the view of the picture; UNTIL_FLIP then keeps it until
 * another frame buffer is shown (after the menu the still stays up for 80 vblanks more), and does nothing without a
 * hold before it. If the renderer cannot reach the margins, nothing is held and the still is 4:3. */
#define TINT_COPIED 0x80060544u
#define SB_ZR_144_S0 0xA2000090u
#define TINT_DONE 0x800606ECu
#define LW_A0_24_SP 0x8FA40018u
#define OVER_COPIED 0x80016178u
#define SB_ZR_24_S0 0xA2000018u
#define OVER_LOOP 0x80016208u
#define ADDU_A0_S1_ZR 0x02202021u
#define VBLANK_COUNT 0x800B5468u
#define STILL_FRESH 30u
#define BUFFER_ROWS 256
#define TINT_ROWS 240
static int s_still_wide, s_still_stamped;
static uint32_t s_still_vblank;
static uint64_t s_stills, s_over_passes;
static uint32_t stack_half(struct CPUState* cpu, uint32_t offset) {
    return psx_mod_read_half((cpu->gpr[29] + offset) & 0x1FFFFFu);
}
static uint32_t vblanks(void) { return psx_mod_read_word(VBLANK_COUNT & 0x1FFFFFu); }
static void still_stamp(void) {
    if (!s_still_wide) return;
    s_still_vblank = vblanks();
    s_still_stamped = 1;
}
static void still_copied(struct CPUState* cpu, uint32_t rect) {
    const int y = (int)stack_half(cpu, rect + 2u), h = (int)stack_half(cpu, rect + 6u);
    s_still_wide = psx_mod_copy_widescreen_margins(0, y, y ^ BUFFER_ROWS, h, NULL);
    s_stills += (uint64_t)s_still_wide;
    still_stamp();
}
static void tint_copied(struct CPUState* cpu, uint32_t address) { (void)address; still_copied(cpu, 16u); }
static void over_copied(struct CPUState* cpu, uint32_t address) { (void)address; still_copied(cpu, 32u); }
static void tint_done(struct CPUState* cpu, uint32_t address) {
    (void)address;
    /* The factors of the game's own shifts, in 1/4096: 341/2048 and 1365/4096. */
    static const int32_t dark_blue[9] = { 682, 682, 682, 682, 682, 682, 1365, 1365, 1365 };
    const int y = (int)stack_half(cpu, 42u) - TINT_ROWS; /* the row RECT, one past the last row */
    if (y < 0) return;
    s_still_wide = psx_mod_copy_widescreen_margins(0, y, y, TINT_ROWS, dark_blue);
    still_stamp();
}
static void game_over_pass(struct CPUState* cpu, uint32_t address) {
    (void)cpu; (void)address;
    s_over_passes++;
    still_stamp();
}
static int retained_picture(void) {
    if (s_still_stamped && vblanks() - s_still_vblank <= STILL_FRESH) return PSX_MOD_SCENE_HOLD;
    s_still_stamped = 0;
    return PSX_MOD_SCENE_UNTIL_FLIP;
}

/* Vertex clip codes. Five transforms (0x8007B630, 0x8007B7A0, 0x8007B9D4, 0x8007BEA4, 0x8007C2B4) read the view's
 * clip box (*0x800B5918: X max 512 at +0, X min 0 at +4) into $s0 and $s1 and give each projected vertex a bit for
 * X > $s0 and one for X < $s1 ("slt"); the polygon code drops a polygon whose vertices share a bit, which cuts the
 * world at the 4:3 edges. Right after the unpack the box grows by the margin on both sides. */
#define CLIP_BOX_A 0x8007B67Cu
#define CLIP_BOX_B 0x8007B7E8u
#define CLIP_BOX_C 0x8007BA1Cu
#define CLIP_BOX_D 0x8007BEECu
#define CLIP_BOX_E 0x8007C308u
#define SRL_S5_S4_16 0x0014AC02u
#define ANDI_S4_FFFF 0x3294FFFFu
static uint64_t s_box_widened;
static void clip_box(struct CPUState* cpu, uint32_t address) {
    (void)address;
    const int m = margin();
    if (!m) return;
    cpu->gpr[16] = (uint32_t)((int32_t)cpu->gpr[16] + m);
    cpu->gpr[17] = (uint32_t)((int32_t)(int16_t)(uint16_t)cpu->gpr[17] - m);
    s_box_widened++;
}

static int command(const char* args, char* reply, int cap) {
    (void)args;
    return snprintf(reply, (size_t)cap, "{\"margin\":%d,\"planes\":%llu,\"fold_kept\":%llu,\"poly_kept\":%llu,"
                    "\"grid_kept\":%llu,\"box_widened\":%llu,\"bars\":%llu,\"wipe\":%llu,"
                    "\"tint\":%llu,\"box\":%llu,\"strip\":%llu,\"stills\":%llu,\"over\":%llu}", margin(),
                    (unsigned long long)s_planes_widened, (unsigned long long)s_fold_kept,
                    (unsigned long long)s_poly_kept, (unsigned long long)s_grid_kept,
                    (unsigned long long)s_box_widened, (unsigned long long)s_bars_widened,
                    (unsigned long long)s_wipe_widened, (unsigned long long)s_tint_widened,
                    (unsigned long long)s_box_opened, (unsigned long long)s_strip_widened, (unsigned long long)s_stills,
                    (unsigned long long)s_over_passes);
}

static void side_fill_activate(void) {
    static const struct { const char* name; int mode; } modes[] = {
        { "black", PSX_MOD_SIDE_FILL_BLACK }, { "mirror", PSX_MOD_SIDE_FILL_MIRROR },
        { "stretch", PSX_MOD_SIDE_FILL_STRETCH }, { "repeat", PSX_MOD_SIDE_FILL_REPEAT },
    };
    char choice[16];
    const char* fill = getenv("SM_SIDE_FILL");
    if (!fill || !*fill) {
        if (!psx_mod_current_option_value("side_fill", choice, sizeof choice)) return;
        fill = choice;
    }
    for (size_t i = 0; i < sizeof modes / sizeof modes[0]; i++)
        if (strcmp(fill, modes[i].name) == 0) { (void)psx_mod_set_side_fill(modes[i].mode); return; }
}
/* Movies whose picture covers only part of the 4:3 screen's height (black rows above and below) get bars on all four
 * sides of a wide view. "full" enlarges them, uncropped, until they touch the sides; movies close to 4:3 keep their
 * size. SM_MOVIE_FIT=full or original overrides the option for a test run. */
static void movie_fit_activate(void) {
    char choice[16];
    const char* fit = getenv("SM_MOVIE_FIT");
    if (!fit || !*fit) {
        if (!psx_mod_current_option_value("movie_fit", choice, sizeof choice)) return;
        fit = choice;
    }
    if (strcmp(fit, "full") == 0) (void)psx_mod_set_movie_fit(PSX_MOD_MOVIE_FIT_FILL);
}
static void activate(void) {
    const char* aspect = getenv("SM_WIDESCREEN");
    char choice[16];
    unsigned num = 16, den = 9;
    if (!aspect || !*aspect) {
        if (!psx_mod_current_option_value("aspect", choice, sizeof choice)) return;
        aspect = choice;
    }
    const int fit = !strcmp(aspect, "fit");
    if (!fit && sscanf(aspect, "%u%*[_:]%u", &num, &den) != 2) return;
    if (!num || !den || (uint64_t)num * 3u == (uint64_t)den * 4u) return; /* 4:3 is the original view */
    if ((uint64_t)num * WIDESCREEN_MAX_DEN > (uint64_t)den * WIDESCREEN_MAX_NUM) {
        num = WIDESCREEN_MAX_NUM;
        den = WIDESCREEN_MAX_DEN;
    }
    if (!psx_mod_set_fixed_display_aspect(num, den)) return;
    if (fit) (void)psx_mod_set_adaptive_display_aspect(WIDESCREEN_MAX_NUM, WIDESCREEN_MAX_DEN);
    psx_mod_set_retained_scene_predicate(retained_picture);
    side_fill_activate();
    movie_fit_activate();
}

PSX_MOD_CONSTRUCTOR(sm_register_widescreen) {
    (void)psx_mod_register_activation_plugin(ID, activate);
    (void)psx_mod_register_command("sm_widescreen", command);
    (void)psx_mod_register_instruction_plugin(ID, PLANES_A, SUBU_V0_V0_A0, frustum_width);
    (void)psx_mod_register_instruction_plugin(ID, PLANES_B, SUBU_V0_V0_A0, frustum_width);
    (void)psx_mod_register_instruction_plugin(ID, PLANES_C, SUBU_V0_V0_V1, frustum_width);
    (void)psx_mod_register_instruction_plugin(ID, OBJ_FOLD_A, AND_V0_V0_T2, obj_fold);
    (void)psx_mod_register_instruction_plugin(ID, OBJ_FOLD_B, AND_V0_V0_T2, obj_fold);
    (void)psx_mod_register_instruction_plugin(ID, OBJ_FOLD_C, AND_V0_V0_T2, obj_fold);
    (void)psx_mod_register_instruction_plugin(ID, WIPE_JOIN, LUI_A2_800B, wipe_quad);
    (void)psx_mod_register_instruction_plugin(ID, BARS_STEP, ADDIU_A3_A3_1, letterbox_bar);
    (void)psx_mod_register_instruction_plugin(ID, EMBLEM_FACE, SW_V1_0_T0, emblem_face);
    (void)psx_mod_register_instruction_plugin(ID, MENU_BOX, ADDIU_SP_SP_M80, menu_box);
    (void)psx_mod_register_instruction_plugin(ID, MENU_STRIP, ADDIU_SP_SP_M40, menu_strip);
    (void)psx_mod_register_instruction_plugin(ID, TINT_COPIED, SB_ZR_144_S0, tint_copied);
    (void)psx_mod_register_instruction_plugin(ID, TINT_DONE, LW_A0_24_SP, tint_done);
    (void)psx_mod_register_instruction_plugin(ID, OVER_COPIED, SB_ZR_24_S0, over_copied);
    (void)psx_mod_register_instruction_plugin(ID, OVER_LOOP, ADDU_A0_S1_ZR, game_over_pass);
    (void)psx_mod_register_instruction_plugin(ID, GRID_STORE, SW_S0_0_A1, grid_store);
    (void)psx_mod_register_instruction_plugin(ID, POLY_FOLD, AND_T7_T7_S3, poly_fold);
    (void)psx_mod_register_instruction_plugin(ID, CLIP_BOX_A, SRL_S5_S4_16, clip_box);
    (void)psx_mod_register_instruction_plugin(ID, CLIP_BOX_B, SRL_S5_S4_16, clip_box);
    (void)psx_mod_register_instruction_plugin(ID, CLIP_BOX_C, SRL_S5_S4_16, clip_box);
    (void)psx_mod_register_instruction_plugin(ID, CLIP_BOX_D, ANDI_S4_FFFF, clip_box);
    (void)psx_mod_register_instruction_plugin(ID, CLIP_BOX_E, SRL_S5_S4_16, clip_box);
}
