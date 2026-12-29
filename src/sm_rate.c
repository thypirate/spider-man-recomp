/* Spider-Man: Smooth Motion, the game's update at 60 fps (sm.enhancement.smooth-motion).
 *
 * The level loop (0x8002C1E0) runs one update per pass, then waits: if no vblank has passed yet it waits for one
 * (call at 0x8002C26C), then it always waits one more (call at 0x8002C28C, return address 0x8002C294), then until
 * drawing is done. So a pass takes at least 2 vblanks: 30 updates a second.
 * Every object measures its own elapsed vblanks (0x8005A440: dt = clock - last tick, capped at 6), so the game is
 * built for a variable step. "Smooth 60 fps" (the default) skips the second wait: a pass then takes at least 1 vblank
 * and the objects see dt = 1. "Original 30 fps" leaves the game as it is.
 * The animation step (0x8005A2DC) assumes a pass of at least 2 vblanks: it adds speed (obj+0x148) once per pass and
 * scales it by dt/2 only when dt is 3 or more. At dt = 1 that plays animations twice as fast, so at rate 60 a hook
 * before 0x8005A308 halves the step when the object's dt (obj+0x80) is 1: speed * dt / 2, the game's own rule.
 * The console's CPU and GPU do not fit an update and a picture into one vblank, so at rate 60 the plugin opens the
 * [timing] guest_cycle_scale gate while the level loop runs and makes the modelled GPU draw time shorter. At rate 30
 * both stay at hardware.
 * Movement (0x80035794, Spider-Man): velocity v (obj+0x60, in units per 2 vblanks) gets accel, friction and a
 * small-value cut once per pass (calls returning to 0x80035850, 0x8003585C, 0x80035864); the step is v when dt < 3,
 * else v + (v>>1)*(dt-2); after collision v is saved back as the step (dt < 3) or (step<<1)/dt. At dt = 1 that
 * moves a full step every vblank: running twice as fast. At rate 60, for an object with dt 1:
 *   - on passes with an odd tick stamp (obj+0x7C) the velocity calls leave alone each axis the game did not set
 *     anew since the last pass, so a built-up velocity (gravity, speeding up, slowing down) changes at the 30 Hz
 *     rate, while one the game sets every pass (a run speed) gets its normal update;
 *   - before 0x800359A0 the step becomes v>>1 (even stamp) or v-(v>>1) (odd): two passes add up to v;
 *   - before 0x80036104 v is put back on each axis collision left alone, else set to step*2 ((step<<1)/dt);
 *   - before 0x80036338 (the fall step s1 from the y velocity s6; the game scales it by dt/2 for dt >= 3) it becomes
 *     s6>>1 or s6-(s6>>1) the same way;
 *   - at the exit 0x80036598 the velocity left for the next pass is recorded, to tell which axes the game sets anew.
 * After the step, in state obj+0xF3C == 1, a feeler casts a line from his position toward obj+0xFB8/obj+0xFC0
 * (0x80072CF4, 0x80075310): on a hit it pushes the velocity by the normal * 4 and points the feeler away; else it
 * turns the feeler by 0x100 + rand(0x40) (obj+0xFB6, at 0x800361FC). It counts per pass, so at rate 60 it runs on
 * the passes where the module counter goes up: before 0x80036138 v1 (the state) is cleared on the others, and the
 * bne at 0x8003613C skips it.
 * The game rounds a falling y velocity to a multiple of 64 between passes (74400 becomes 74368), so the check for an
 * axis set anew ignores changes below 64; without that, gravity ran every vblank in a fall off a ledge.
 * Two other paths of the same movement code: on a wall (obj+0xBC4 set, 0x80035804) it calls 0x800368D4, which has
 * the same velocity calls (returning to 0x80036938, 0x80036944, 0x8003694C) and a step at sp+0x30 (ready at
 * 0x800369FC, s4 = object) but saves no velocity back: those calls get the same odd-pass rule and the step is halved
 * the same way. In state 0x40000 with animation 0x10E (from frame 13) or 0x10F, the position gets the velocity once
 * per pass (call at 0x800358A8, returning to 0x800358B0): at dt 1 it gets half.
 * The jump's rise (0x80045780..) sets the y velocity to obj+0xFA0 every pass while the rise time left obj+0xFA4
 * (16.16, in passes of 2 vblanks) is above 1, and on the last pass to obj+0xFA0 * the time left. At dt 1 the time
 * goes down by half a pass per vblank, so the last vblank had half the velocity, the halved step made it a quarter,
 * and the fall started slower: a lower jump. Before 0x800457BC the time left is doubled (at most 1) on a dt-1 pass.
 * Target swing (hold L1): the aim (gp+0xB80, gp+0xB90) moves by stick * dt * obj+0x910 >> 8, but obj+0x910 is a stick
 * ramp that grows 0x20 per pass up to 0x100 (0x8004AD88): at dt 1 the aim sped up twice as fast. At 0x8004AD8C a dt-1
 * pass adds 0x10 instead.
 * Input lock (obj+0xF38, set by 0x8004FAF0 from level scripts and player code): each pass takes dt off it and clears
 * every button while it was set at the start of the pass (0x80053360). At dt 2 a lock of T vblanks holds 2*ceil(T/2)
 * vblanks, at dt 1 only T: an odd lock ended a vblank early, so a jump went off sooner and shorter taps got through.
 * At 0x8004FAFC an odd lock is rounded up to even at rate 60.
 * Camera (update 0x80070370, target 0x80071378..): it eases by a fixed share per pass: the target point to the
 * player per axis k/16 (+0x130..+0x138: 4, 8, 4), the orientation by slerp toward its look-at goal (t 0x3FF/4096,
 * call at 0x80070444), the distance by 1/8 or 1/2. At dt 1 it turned and caught up twice as fast. A dt-1 pass uses
 * the share a with (1 - a)^2 = 1 - f, so two vblanks cover one pass.
 * Objects run by code modules (enemies, bosses, level scripts: handler above the EXE) count their AI in passes: state
 * timers go up or down by 1 per call (thug obj+0x2DC, obj+0x22C), chance rolls happen once per call. At dt = 1 those
 * run twice as often: henchmen attack twice as often. Their movement (0x8003C028) already scales the position by dt,
 * but adds accel, friction and the cut once per call. So at rate 60 the generic object update (0x8005A4DC: tick,
 * animation step, handler) is done here for such an object, and dt-1 passes come in pairs:
 *   - the first pass is movement only: tick, animation step, then 0x8003C028 with the a1 of the handler's last call,
 *     without accel, friction or the cut (the calls returning to 0x8003C100, 0x8003C210, 0x8003C21C, 0x8003C224),
 *     then the render transform (0x8007A648) if the handler made it last time;
 *   - the second pass runs the handler with dt (obj+0x80) 2, as one rate-30 pass, but before 0x8003C0C8 its movement
 *     step (sp+0x58) is cut back to the pass's own dt (taking back from the budget obj+0x1F4 when a1 is set): the
 *     first pass has already moved the other vblank.
 *   So the AI runs once per 2 vblanks as on the console, and the position still moves every vblank.
 * Two EXE handlers get the same split: the scripted objects 0x8003E5BC (emitters and props: a script at obj+0x248 run
 * through 0x8003C310, waits by dt at obj+0x22C or by call at obj+0x234) and 0x8003777C (waits by call at obj+0x22C,
 * turns by a step per call at obj+0x2E0..). Their scripts create effects (0x800332E0, 0x80014034) and roll rand (the
 * script query 0x8003E1CC), so at dt 1 they did both twice as often. The second pass counter 0x800B4F38 goes up
 * once per 2 passes at rate 60 (see below), so checks such as 0x800B4F38 & 3 (0x8003E6D0) come true as often as at
 * rate 30.
 * Attack lunges are not movement: a "slide" controller (0x800394F4) in the object's controller chain (head obj+0x288,
 * next +0x1C, vtable +0x10 this offset, +0x14 function) moves x by speed +0x20 * dt toward the goal +0x30 and z by
 * +0x28 * dt toward +0x38, clamped at the goal, once the target's flag obj+0x284 bit 16 has started it (+0x3C). It
 * runs only with the handler, so at rate 60 the movement-only pass does its x/z step with dt 1 here (not a step that
 * would reach the goal: the clamp and the finish stay with the game), and before 0x80039548 the handler's pass then
 * gives the slide its own dt 1 instead of 2. The turn controller in the same chain turns by a share of the angle left
 * per call, not by dt, so it stays with the handler.
 * Many modules move their objects with their own code (venom, lizman, carnage, docock, blackcat...), so those move only
 * on the handler's pass: right in game time, but drawn at 30 Hz. For an object that the movement-only pass did not
 * move and that the handler moved by less than 0x200000 per axis, the render translation (obj+0x174, the MATRIX
 * translation 0x8007A648 writes as pos >> 12) is set after the handler to the midpoint of the old and new position;
 * the next movement-only pass draws the new one. Such objects are drawn one vblank late; their position is untouched.
 * The old position is where its last handler pass left it, if the movement-only pass found it there: Mysterio's
 * floating objects (l7a5, handler 0x8019A364) do not move themselves; his handler 0x801997A8 places them (0x80199CF0)
 * earlier in the same pass, so their own handler saw no move and they were drawn at 30 Hz.
 * The pass counter 0x800B4FEC (gp+0x7F8, +1 per pass at 0x8002BBE4) times module code: periodic checks such as
 * (counter + obj+0x219) & 0x1F == 0 (thug handler) and the age of the cached player distance (0x8003B408). A module
 * object that runs every other pass would see only every other value, so a check could never come true. At rate 60
 * the counter goes up on every other dt-1 pass: each module object then sees each value once, as at rate 30. Its
 * twin gp+0x744 (0x800B4F38, +1 at 0x8002BBE8) is held on the same passes. Its readers time things in passes: the
 * HUD's blinking controller message ((count/10) & 1, 0x80017DA0), the pickups' blink and floor check (below), the
 * phase of an effect's wave draw (0x800342BC, count*130) and the camera shake (0x80071378: amplitude +0x270..+0x274
 * times the sine of count * +0x27A..+0x27E). Counting every pass, they blinked, waved and shook twice as fast.
 * Pickups (class 0x80093644, handler 0x8001E898; spawned by 0x8001EB88 from level records and scripts) run every
 * pass and count in passes: a dropped pickup's lifetime (obj+0x128, -1 per call at 0x8001E390, 0xFFFF = forever)
 * and its fade-in (obj+0x124, -2 per call at 0x8001E938); a falling one adds its velocity to its position and
 * gravity and drag to its velocity per call (0x8001EA24: pos +0x10C += vel +0x60). At dt 1 a drop vanished and fell
 * twice as fast (l7a5: lifetime 126 -> 6 in 120 vblanks at 60, 127 -> 80 at 30). On the held passes the lifetime and
 * the fade stay, and 0x8001EA24 is replaced by its spin (dt-scaled: angle +0x12 += +0x86 * dt) and, while it falls,
 * a draw at the midpoint of the step (+0x10C + vel/2); the next pass makes the step.
 * The camera shake's amplitudes shrink by +0x276..+0x278 per pass (0x80071BB8..): on the held passes they stay.
 * Effects live in 14 lists (gp+0x888..gp+0x8BC; elements linked at +4, vtable at +0x38). Each pass 0x8003559C runs
 * every element's update (vtable +0x14) through 0x8003553C, skipping elements with +0x33 set; later the scheduler
 * (0x8002DA0C, from 0x8003565C) draws the lists: 0x8002E1E8 calls each element's draw (vtable +0x1C), the other
 * routines draw theirs inline. Updates age, move and animate their element once per call and never read dt: the
 * rhino dust (vtable 0x8018B834, update 0x8018B6A4, list gp+0x88C), the electric beams of the rhino fight (vtable
 * 0x80091A3C, update 0x80011AC0, list gp+0x8AC), an effect in l5a3 (vtable 0x80091BA0, update 0x80015C30: a
 * lifetime count and a wave phase from 0x800B4F38). At rate 60 the updates run on the passes where the module pass
 * counter goes up; on the others only the beams' update runs, for what it does after its step: it hands the beam to
 * the object at 0x800B5268 (vtable +0x24) every pass. Its step 0x800114BC is skipped then. The draws run every pass
 * from the element as it is: the beams' draw (0x8002F828) only rebuilds each point's direction (+0xC) from its
 * position, so a held pass draws the same picture.
 * Scene skip: during an in-level scene (dialogue, the level 1 intro) the player code turns a press of X (in some scenes also Start,
 * Square, Triangle or Circle) into the skip request 0x800B4F58 = 1 (0x8005349C, every pass). The scene's scripted
 * objects read it to cut their waits (0x8003E638; the script interpreter 0x8003C3D0, 0x8003D6BC..0x8003DD5C), and at
 * the end of the same pass the level loop ends the scene and clears it (0x80049D48). At rate 30 the scripts see the
 * request before it is cleared. At rate 60 they run their handler only on one pass of each pair (above): a
 * press that came on the other pass was cleared before they ran, so the scene ran on (camera route, dialogue) with
 * Spider-Man already free, and in level 1 he walked off the roof. (O: write trace, same at both rates: the player's
 * update sets it, the level loop ends the scene at the end of that pass, 0x8002BCE0 -> 0x80049BC0.) So at rate 60 no
 * object is held back on a pass with the request set: its handler runs on that pass, as at rate 30. Showing it the
 * request on its next handler call instead is too late: ending the scene also puts the camera back to following
 * (mode 3), and a script that hurries through its camera steps after that leaves the scene's camera on (mode 5) with
 * Spider-Man free. (O: level 1, second scene, X at 15 moments: 12 ended that way, none of 16 at rate 30.)
 * Poses: the pose fill 0x80074310 (from 0x800742A8) blends each bone between the two key poses around the whole
 * animation frame obj+0x124 (keys every N frames, weight ((frame - key) << 12) / N at 0x800743BC, GTE interpolation
 * per bone) and leaves out the frame's fraction obj+0x142. A slow animation (the idle) so changes pose only when the
 * whole frame ticks over, at both rates. At rate 60 the fraction (>> 4, to 12 bits) is added to that weight, so the
 * pose moves every vblank between the same keys; at rate 30 the poses stay as they were. The pose source 0x80010614
 * has two more kinds, which use only the whole frame too: angle-and-offset frames (Spider-Man and most people) and
 * stored matrices per frame. At rate 60 both are mixed with the next frame by the fraction (pose_cache, pose_stored).
 * Test aid: the debug command "sm_rate" reports the setting and how many waits were skipped; "sm_rate 30" or
 * "sm_rate 60" switches it in a running game. SM_RATE=30 or 60 overrides the option for a test run. */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cpu_state.h"
#include "mod_plugins.h"
#include "sm_rate.h"

#define ID "sm.rate"
#define WAIT_VBLANKS 0x8005E748u    /* busy-waits until the vblank count (gp+0xC74) has gone up by a0 */
#define SECOND_WAIT_RA 0x0002C294u  /* return address of the level loop's unconditional wait */
#define ANIM_STEP_ADD 0x8005A308u   /* lh v0,292(a0): a0 = object, a1 = this pass's animation step (16.16) */
#define GPU_TIME_SCALE 2u
#define VEC_ADD 0x80065AC0u         /* a0 += a1 (3 words) */
#define VEC_FRICTION 0x80065C50u    /* a0 -= a0 >> bytes at a1 */
#define VEC_CUT 0x80065A64u         /* zero components within +-0x800 */
#define MOVE_ACCEL_RA 0x00035850u
#define MOVE_FRICTION_RA 0x0003585Cu
#define MOVE_CUT_RA 0x00035864u
#define MOVE_STEP_READY 0x800359A0u /* lw v0,4120(s3): sp+0x30 holds this pass's step */
#define MOVE_RIDE_RA 0x000358B0u    /* state 0x40000 (animations 0x10E/0x10F): position += velocity */
#define WALL_ACCEL_RA 0x00036938u   /* the wall movement 0x800368D4 (obj+0xBC4 set): its velocity calls */
#define WALL_FRICTION_RA 0x00036944u
#define WALL_CUT_RA 0x0003694Cu
#define WALL_STEP_READY 0x800369FCu /* lw v0,96(s4): sp+0x30 holds this pass's step, s4 = object */
#define JUMP_PART 0x800457BCu       /* lw v0,4000(s6): last rise pass, v1 = rise time left (16.16) below 1 */
#define CAM_BLEND 0x8007148Cu       /* lw a2,260(s1): s1 = camera, +0x104 = new point, sp+0x10 = last target */
#define CAM_SLERP 0x8006CB24u       /* slerp(a0, a1, t = a2 / 4096) -> a3 */
#define CAM_SLERP_RA 0x8007044Cu    /* the camera's orientation: slerp(+0x204 last, +0x1F4 goal, 0x3FF) -> +0x1E4 */
#define CAM_DIST_EIGHTH 0x80070C78u /* sw v0,464(s2): distance += (goal +0x1D4 - t0) / 8 */
#define CAM_DIST_HALF 0x80070B08u   /* sw v0,464(s2): distance += (goal +0x1D4 - a0) / 2 */
#define POSE_CACHE  0x80010930u     /* lh v1,0x124(s5): v0 = cached frame (obj+0x138), a1 = pose buffer, s3 = bones, s5 = object */
#define POSE_DONE   0x80010B14u     /* lhu v0,0x124(s5): the angle-and-offset pose is built */
#define POSE_STORED 0x800106BCu     /* lh v1,0x124(s5): stored matrices; v0 = anim record, a1 = bones, s1 = model base */
#define POSE_EXIT   0x80010B24u     /* lw ra,0x3C(sp): v0 = the pose's matrices */
#define POSE_SHARED 0x800A58E4u     /* the keyed poses' shared buffer */
#define POSE_WEIGHT 0x800743BCu     /* div v0,v1: v0 = (frame - key) << 12, v1 = frames between keys, a3 = object */
#define INPUT_LOCK 0x8004FAFCu      /* sw a1,3896(a0): a1 = the input lock in vblanks, a0 = object */
#define AIM_RAMP 0x8004AD8Cu        /* sw v0,2320(s0): v0 = the stick ramp obj+0x910 plus 0x20, s0 = object */
#define FEELER_CHECK 0x80036138u    /* addiu v0,zr,1 before bne v1,v0 (0x8003613C): v1 = obj+0xF3C */
#define MOVE_VEL_SAVED 0x80036104u  /* lw v0,216(sp): obj+0x60 holds the velocity saved from the step */
#define MOVE_LANDING 0x80036338u    /* lui v1,0xFFFD: s1 = this pass's fall step from s6 (the y velocity) */
#define RAND 0x8005E7A0u            /* rand(n): ((state & 0xFFFF) * n) >> 16, state at gp+0x1280..0x1288 */
#define MOVE_EXIT 0x80036598u       /* lw ra,372(sp): the movement code's common exit, s3 = object */
#define OBJ_UPDATE 0x8005A4DCu      /* generic object update: tick, animation step (flag bit 1), handler */
#define OBJ_TICK 0x8005A440u        /* obj+0x80 = min(clock - obj+0x7C, 6), obj+0x7C = clock */
#define OBJ_ANIM 0x8005A2DCu        /* animation step */
#define ENEMY_MOVE 0x8003C028u      /* movement of module objects (a0 = object, a1 = use the budget obj+0x1F4) */
#define ENEMY_MOVE_DT 0x8003C0C8u   /* lw v0,676(s5): sp+0x58 holds this call's movement dt */
#define RENDER_XFORM 0x8007A648u    /* render matrix (obj+0x160) and translation (obj+0x174) */
#define MODULE_LO 0x800C6800u       /* end of the EXE's code: handlers above it are in loaded modules */
#define SCRIPT_OBJ 0x8003E5BCu      /* the EXE's scripted objects (emitters, props): waits counted per call */
#define SCRIPT_OBJ2 0x8003777Cu
#define ENEMY_ROOT_RA 0x0003C100u   /* root motion += accel */
#define ENEMY_ACCEL_RA 0x0003C210u
#define ENEMY_FRICTION_RA 0x0003C21Cu
#define ENEMY_CUT_RA 0x0003C224u
#define SLIDE 0x800394F4u           /* controller: slide the target (+4) toward a goal (see the top) */
#define SLIDE_DT 0x80039548u        /* lw v0,32(a3): t0 = the target's dt for the x and z steps */
#define PASS_COUNT_ADD 0x8002BBE4u  /* addiu v0,v0,1: v0 = the pass counter 0x800B4FEC, stored at 0x8002BBEC */
#define GAME_CLOCK 0x800B546Cu
#define PICKUP_LIFE 0x8001E390u     /* sh v0,296(s0): v0 = the pickup's lifetime - 1 */
#define PICKUP_FADE 0x8001E92Cu     /* sll a0,v0,8: v0 = the pickup's fade-in - 2, stored at 0x8001E938 */
#define PICKUP_MOVE 0x8001EA24u     /* pickup spin, fall and floor check: a0 = the pickup */
#define SHAKE_X 0x80071BE0u         /* sh v0,624(s1): v0 = the camera shake amplitude after its decay, v1 before */
#define SHAKE_Y 0x80071C0Cu         /* sh v0,626(s1) */
#define SHAKE_Z 0x80071C38u         /* sh v0,628(s1) */
#define UPDATE_LIST 0x8003553Cu     /* effect list update: a0 = first element, slot +0x14 of each */
#define BEAM_UPDATE 0x80011AC0u     /* the beam effect's update: the step, then its light */
#define STRIP_ARC 0x800114BCu       /* strip effect step: a0 = the effect object */

static int s_sixty;
static uint64_t s_skipped, s_halved, s_vel_skipped, s_steps, s_ride_steps, s_wall_steps, s_jump_parts, s_aim_ramps, s_cam_steps, s_cam_slerps, s_locks;
static uint32_t s_move_obj;              /* object of the step set at MOVE_STEP_READY, 0 = none */
static int32_t s_move_v[3], s_move_step[3];
/* Test aid: the last passes of the movement hooks, for the debug command (stamp, z velocity in, z step set, z step at
 * the save point, z velocity saved). */
#define LOG_N 16
static int32_t s_log[LOG_N][5];
static unsigned s_log_head;

static uint32_t rd(uint32_t a) { return psx_mod_read_word(a & 0x1FFFFFu); }
static void wr(uint32_t a, uint32_t v) { psx_mod_write_word(a & 0x1FFFFFu, v); }
static int32_t obj_dt(uint32_t obj) { return (int32_t)rd(obj + 0x80u); }

/* The faster CPU is for the level loop only. Movies, menus and loading screens wait in busy loops: with the CPU sped
 * up there, every vblank costs the host several times the work and they ran at half speed (30 vblanks a second,
 * 7.5 movie frames a second, observed 2026-12-22). The gate opens on a level pass at rate 60 and shuts when no pass
 * has come for PLAY_GRACE vblanks (a level pass takes at most 6, the game's dt cap). */
#define PLAY_GRACE 8u
static unsigned s_play_age = PLAY_GRACE;
/* The hooks below keep the level at the 30 pace when a pass takes one vblank. Outside the level loop (menus, the
 * title, movies) no wait is skipped, so the game runs as at 30 and the hooks must leave it alone: in the main menu
 * the animation hook zeroed the step of the Spider-Man model (dt 0 there), and it stood still. */
static int rate60(void) { return s_sixty && s_play_age < PLAY_GRACE; }
int sm_rate_is_60(void) { return rate60(); }
static void timing(void) {
    psx_mod_set_guest_cycle_scale_gate(s_sixty && s_play_age < PLAY_GRACE);
    psx_mod_set_gpu_time_scale(s_sixty ? GPU_TIME_SCALE : 1u);
}

/* A level ends in Screen_exitTint (0x800604CC), which reads the picture back a row at a time and recolours each row in
 * memory without waiting for the transfer. With the gate still open the faster CPU passed the transfer, and the first
 * 16 columns stayed untinted. The level loop has ended by then, so the gate shuts here and not after PLAY_GRACE. */
#define EXIT_TINT 0x800604CCu
#define ADDIU_SP_SP_M72 0x27BDFFB8u
static void level_ended(struct CPUState* cpu, uint32_t address) {
    (void)cpu; (void)address;
    if (s_play_age < PLAY_GRACE) { s_play_age = PLAY_GRACE; timing(); }
}

static void apply(void) {
    char v[16] = {0};
    s_sixty = psx_mod_current_option_value("frame_rate", v, sizeof v) && !strcmp(v, "smooth");
    const char* e = getenv("SM_RATE");
    if (e && *e) s_sixty = atoi(e) == 60;
    timing();
}
static int wait_vblanks(struct CPUState* cpu, uint32_t address) {
    (void)address;
    if (!s_sixty || (cpu->gpr[31] & 0x1FFFFFFFu) != SECOND_WAIT_RA) return 0;
    s_skipped++;
    if (s_play_age >= PLAY_GRACE) { s_play_age = 0; timing(); }
    s_play_age = 0;
    return 1; /* the call returns at once; the wait has no result and no other effect */
}
static void anim_step(struct CPUState* cpu, uint32_t address) {
    (void)address;
    if (!rate60()) return;
    const int32_t dt = (int32_t)psx_mod_read_word((cpu->gpr[4] + 0x80u) & 0x1FFFFFu);
    if (dt >= 2) return;
    cpu->gpr[5] = dt <= 0 ? 0u : (uint32_t)((int32_t)cpu->gpr[5] / 2); /* rounds toward zero, as the game does */
    s_halved++;
}
/* Velocity calls of the movement code. On a dt-1 pass with an odd tick stamp, an axis the game left alone since the
 * last pass keeps its velocity (it changes at the 30 Hz rate, as on the console); an axis the game set anew this
 * pass (a run speed, a jump) gets the normal update, as it would every pass at rate 30. */
#define TRACK_N 8
static struct { uint32_t obj; int32_t v[3]; uint32_t stamp; unsigned touched; } s_track[TRACK_N];
static unsigned s_track_next;
static int track_find(uint32_t obj) {
    for (int k = 0; k < TRACK_N; k++) if (s_track[k].obj == obj) return k;
    return -1;
}
static int track_get(uint32_t obj) {
    const int k = track_find(obj);
    if (k >= 0) return k;
    const unsigned n = s_track_next++ % TRACK_N;
    s_track[n].obj = obj; s_track[n].stamp = 0xFFFFFFFFu; s_track[n].touched = 7u;
    return (int)n;
}
/* Test aid: the last hold decisions (stamp, recorded v, v now, axes the game set anew), for "sm_rate olog". */
#define OLOG_N 16
static int32_t s_olog[OLOG_N][8];
static unsigned s_olog_head;
/* Returns the axes to update by hand (bit i = axis i), or -1 to let the original call run. */
static int odd_pass_axes(struct CPUState* cpu, uint32_t ra, int first) {
    if (!rate60() || (cpu->gpr[31] & 0x1FFFFFFFu) != ra) return -1;
    const uint32_t obj = cpu->gpr[4] - 0x60u, stamp = rd(obj + 0x7Cu);
    if (obj_dt(obj) >= 2 || !(stamp & 1u)) return -1;
    const int k = track_get(obj);
    if (first) {
        s_track[k].touched = 0;
        for (int i = 0; i < 3; i++) {
            /* The game rounds a falling y velocity to 64 between passes (74400 -> 74368): that is not a new value. */
            const int32_t d = (int32_t)rd(obj + 0x60u + 4u * (uint32_t)i) - s_track[k].v[i];
            if (d >= 64 || d <= -64 || s_track[k].stamp == 0xFFFFFFFFu) s_track[k].touched |= 1u << i;
        }
        s_track[k].stamp = stamp;
        int32_t* l = s_olog[s_olog_head++ % OLOG_N];
        l[0] = (int32_t)stamp; l[7] = (int32_t)s_track[k].touched;
        for (uint32_t i = 0; i < 3; i++) { l[1 + i] = s_track[k].v[i]; l[4 + i] = (int32_t)rd(obj + 0x60u + 4u * i); }
    } else if (s_track[k].stamp != stamp) {
        return -1;
    }
    s_vel_skipped += 3u - (unsigned)__builtin_popcount(s_track[k].touched);
    return (int)s_track[k].touched;
}
/* Module objects (see the top): the half of a dt-1 pair still owed to the handler, and what its last call did. */
#define SPLIT_N 512
static struct { uint32_t obj, a1; uint8_t owed, moved, drawn, slid, still, xfirst, h0_ok, left; int32_t h0[3]; } s_split[SPLIT_N];
#define SKIP_REQUEST 0x800B4F58u    /* the scene skip request (see the top) */
static uint64_t s_skip_runs;
static unsigned s_split_next;
static uint32_t s_skip_obj, s_run_obj;
static int s_run_slot = -1, s_run_dt;
static uint64_t s_ai_runs, s_ai_skips, s_move_cut, s_skip_moves, s_slides, s_slide_dt, s_mids;
/* Test aid: the last movement-only calls (object, a1, movement dt, obj+0x2A4, obj+0x2A8). */
static uint32_t s_slog[LOG_N][5];
static unsigned s_slog_head;
static int enemy_skip_call(const struct CPUState* cpu, uint32_t ra) {
    return s_skip_obj && (cpu->gpr[31] & 0x1FFFFFFFu) == ra;
}
static int split_slot(uint32_t obj) {
    for (int k = 0; k < SPLIT_N; k++) if (s_split[k].obj == obj) return k;
    const unsigned n = s_split_next++ % SPLIT_N;
    memset(&s_split[n], 0, sizeof s_split[n]);
    s_split[n].obj = obj;
    return (int)n;
}
/* One vblank of a slide axis (speed at +sp, goal at +go, position obj+po), unless it would reach the goal. */
static int slide_axis(uint32_t node, uint32_t obj, uint32_t sp, uint32_t go, uint32_t po) {
    const int32_t speed = (int32_t)rd(node + sp);
    if (!speed) return 0;
    const int32_t p = (int32_t)rd(obj + po), goal = (int32_t)rd(node + go);
    const int32_t np = (int32_t)((uint32_t)p + (uint32_t)speed);
    if ((p <= goal) == (goal < np)) return 0; /* the game's own test (0x80039564-0x80039578): it would clamp */
    wr(obj + po, (uint32_t)np);
    return 1;
}
static int slide_skip(uint32_t obj) {
    int moved = 0;
    uint32_t node = rd(obj + 0x288u);
    for (int n = 0; node && n < 16; n++) {
        if ((node & 0xFFE00000u) != 0x80000000u) break;
        const uint32_t vt = rd(node);
        if ((vt & 0xFFE00000u) != 0x80000000u) break;
        const uint32_t self = node + (uint32_t)(int32_t)(int16_t)psx_mod_read_half((vt + 0x10u) & 0x1FFFFFu);
        if (rd(vt + 0x14u) == SLIDE && rd(self + 4u) == obj && rd(self + 0x3Cu)) {
            moved |= slide_axis(self, obj, 0x20u, 0x30u, 0x04u);
            moved |= slide_axis(self, obj, 0x28u, 0x38u, 0x0Cu);
        }
        node = rd(self + 0x1Cu);
    }
    return moved;
}
static void slide_dt(struct CPUState* cpu, uint32_t address) {
    (void)address;
    const uint32_t target = rd(cpu->gpr[7] + 4u);
    if (!rate60() || !s_run_obj || target != s_run_obj || !s_split[s_run_slot].slid) return;
    cpu->gpr[8] = (uint32_t)s_run_dt;
    s_slide_dt++;
}
/* Test aid, at both rates: per module handler, updates, updates that found the object moved since its last one, and
 * the distance (x+y+z, whole units), for the debug command "sm_rate hstats" ("sm_rate hclear"). */
#define HS_N 48
#define SEEN_N 512
static struct { uint32_t handler; uint32_t calls, moved, drawn, skips, skip_move, skip_xform; uint64_t dist; } s_hs[HS_N];
static struct { uint32_t obj; int32_t p[3], t[3]; } s_seen[SEEN_N];
static unsigned s_seen_next;
static int handler_stats(uint32_t obj, uint32_t handler) {
    int h = -1;
    for (int k = 0; k < HS_N; k++) {
        if (s_hs[k].handler == handler) { h = k; break; }
        if (!s_hs[k].handler) { s_hs[k].handler = handler; h = k; break; }
    }
    int32_t p[3], t[3];
    for (uint32_t i = 0; i < 3; i++) { p[i] = (int32_t)rd(obj + 4u + 4u * i); t[i] = (int32_t)rd(obj + 0x174u + 4u * i); }
    int k = -1;
    for (int j = 0; j < SEEN_N; j++) if (s_seen[j].obj == obj) { k = j; break; }
    if (k < 0) {
        k = (int)(s_seen_next++ % SEEN_N);
        s_seen[k].obj = obj; memcpy(s_seen[k].p, p, sizeof p); memcpy(s_seen[k].t, t, sizeof t);
    }
    if (h < 0) return -1;
    s_hs[h].calls++;
    uint64_t d = 0;
    for (int i = 0; i < 3; i++) d += (uint64_t)llabs((long long)p[i] - s_seen[k].p[i]);
    if (d) { s_hs[h].moved++; s_hs[h].dist += d >> 12; }
    if (memcmp(t, s_seen[k].t, sizeof t)) s_hs[h].drawn++;
    memcpy(s_seen[k].p, p, sizeof p); memcpy(s_seen[k].t, t, sizeof t);
    return h;
}
static uint32_t s_count_clock;
static int s_count_held;
static uint64_t s_count_holds;
static void pass_count(struct CPUState* cpu, uint32_t address) {
    (void)address;
    const uint32_t clock = rd(GAME_CLOCK), d = clock - s_count_clock;
    s_count_clock = clock;
    if (!rate60() || d != 1u) s_count_held = 0;
    else {
        s_count_held ^= 1;
        if (s_count_held) { cpu->gpr[2] -= 1u; cpu->gpr[3] -= 1u; s_count_holds++; } /* both counters stay this pass */
    }
}
static uint64_t s_pickup_holds, s_pickup_mids, s_shake_holds;
static void pickup_life(struct CPUState* cpu, uint32_t address) {
    (void)address;
    if (rate60() && s_count_held) { cpu->gpr[2] += 1u; s_pickup_holds++; }
}
static void pickup_fade(struct CPUState* cpu, uint32_t address) {
    (void)address;
    if (rate60() && s_count_held) cpu->gpr[2] += 2u;
}
static int pickup_move(struct CPUState* cpu, uint32_t address) {
    (void)address;
    if (!rate60() || !s_count_held) return 0;
    const uint32_t obj = cpu->gpr[4];
    const int32_t spin = (int16_t)psx_mod_read_half((obj + 0x86u) & 0x1FFFFFu), dt = (int32_t)rd(obj + 0x80u);
    psx_mod_write_half((obj + 0x12u) & 0x1FFFFFu, (uint16_t)((psx_mod_read_half((obj + 0x12u) & 0x1FFFFFu) + spin * dt) & 0xFFF));
    const int32_t floor_wait = (int32_t)rd(obj + 0x108u);
    const int falls = psx_mod_read_byte((obj + 0xFFu) & 0x1FFFFFu) &&
                      (psx_mod_read_byte((obj + 0x100u) & 0x1FFFFFu) || floor_wait >= 0 || floor_wait < -4);
    if (falls) {
        for (uint32_t i = 0; i < 3; i++)
            wr(obj + 4u + 4u * i, rd(obj + 0x10Cu + 4u * i) + (uint32_t)((int32_t)rd(obj + 0x60u + 4u * i) / 2));
        s_pickup_mids++;
    }
    return 1;
}
static void shake_decay(struct CPUState* cpu, uint32_t address) {
    (void)address;
    if (rate60() && s_count_held) { cpu->gpr[2] = cpu->gpr[3]; s_shake_holds++; }
}
static uint64_t s_feeler_skips;
static void feeler(struct CPUState* cpu, uint32_t address) {
    (void)address;
    if (rate60() && s_count_held && cpu->gpr[3] == 1u) { cpu->gpr[3] = 0; s_feeler_skips++; } /* branches past it */
}
static uint64_t s_upd_runs, s_upd_holds, s_upd_kept;
static int s_upd_inner;
#define PK_N 48
static struct { uint32_t vt, fn, n; } s_pk[PK_N]; /* test: the element kinds updated, for "sm_rate plist" */
static int updates(struct CPUState* cpu, uint32_t address) {
    (void)address;
    if (!rate60() || s_upd_inner) return 0;
    const uint32_t first = cpu->gpr[4], ra = cpu->gpr[31];
    for (uint32_t e = first, guard = 0; e && guard < 512; e = rd(e + 4u), guard++) {
        const uint32_t vt = rd(e + 0x38u), fn = rd(vt + 0x14u);
        for (int k = 0; k < PK_N; k++)
            if (!s_pk[k].vt || (s_pk[k].vt == vt && s_pk[k].fn == fn)) { s_pk[k].vt = vt; s_pk[k].fn = fn; s_pk[k].n++; break; }
    }
    s_upd_inner = 1;
    if (!s_count_held) { (void)psx_mod_call_guest(cpu, UPDATE_LIST, ra, first, 0, 0, 0); s_upd_runs++; }
    else
        for (uint32_t e = first, guard = 0; e && guard < 512; guard++) { /* same walk as 0x8003553C */
            const uint32_t vt = rd(e + 0x38u), fn = rd(vt + 0x14u);
            if (!((rd(e + 0x30u) >> 24) & 0xFFu) && fn == BEAM_UPDATE) {
                (void)psx_mod_call_guest(cpu, fn, ra, e + (uint32_t)(int32_t)(int16_t)(rd(vt + 0x10u) & 0xFFFFu), 0, 0, 0);
                s_upd_kept++;
            } else s_upd_holds++;
            e = rd(e + 4u);
        }
    s_upd_inner = 0;
    return 1;
}
#define ARC_N 8
static struct { uint32_t obj, ra, calls, caller; } s_arc[ARC_N]; /* test: which effects step, for "sm_rate arcs" */
static unsigned s_arc_next;
static uint64_t s_arc_runs, s_arc_skips;
static int strip_arc(struct CPUState* cpu, uint32_t address) {
    (void)address;
    if (!rate60()) return 0;
    const uint32_t obj = cpu->gpr[4];
    int k = -1;
    for (int j = 0; j < ARC_N; j++) if (s_arc[j].obj == obj) { k = j; break; }
    if (k < 0) { k = (int)(s_arc_next++ % ARC_N); s_arc[k].obj = obj; s_arc[k].calls = 0; }
    s_arc[k].ra = cpu->gpr[31]; s_arc[k].calls++; s_arc[k].caller = rd(cpu->gpr[29] + 0x70u);
    if (s_count_held) { s_arc_skips++; return 1; } /* the points stay; the draw finds the same picture */
    s_arc_runs++;
    return 0;
}
static int obj_update(struct CPUState* cpu, uint32_t address) {
    (void)address;
    const uint32_t obj = cpu->gpr[4], ra = cpu->gpr[31], cls = rd(obj + 0x3Cu);
    const uint32_t handler = rd(cls + 0x1Cu);
    if ((handler < MODULE_LO || handler >= 0x80200000u) && handler != SCRIPT_OBJ && handler != SCRIPT_OBJ2) return 0;
    const int hs = handler_stats(obj, handler);
    if (!rate60()) return 0;
    const uint32_t self = obj + (uint32_t)(int32_t)(int16_t)psx_mod_read_half((cls + 0x18u) & 0x1FFFFFu);
    const int anim = psx_mod_read_half(obj & 0x1FFFFFu) & 2u;
    (void)psx_mod_call_guest(cpu, OBJ_TICK, ra, obj, 0, 0, 0);
    if (anim) (void)psx_mod_call_guest(cpu, OBJ_ANIM, ra, obj, 0, 0, 0);
    const int32_t dt = obj_dt(obj);
    const int k = split_slot(obj);
    const int skipping = rd(SKIP_REQUEST) != 0u;   /* its handler has to see it on this pass (see the top) */
    if (dt == 1 && !s_split[k].owed && skipping) s_skip_runs++;
    if (dt == 1 && !s_split[k].owed && !skipping) {
        s_split[k].owed = 1;
        s_ai_skips++;
        const uint32_t a1 = s_split[k].a1;
        const int moved = s_split[k].moved, drawn = s_split[k].drawn;
        if (hs >= 0) { s_hs[hs].skips++; s_hs[hs].skip_move += (uint32_t)moved; s_hs[hs].skip_xform += (uint32_t)drawn; }
        uint32_t before[3];
        for (uint32_t i = 0; i < 3; i++) before[i] = rd(obj + 4u + 4u * i);
        /* In the handler's order: movement and render transform in the order the handler made them (some make the
         * transform first and draw last pass's place), then the controller chain (thug: 0x8015D3D0 movement,
         * 0x8015D3EC transform, 0x8015D4B8 chain). A different order would draw a new place only every other vblank. */
        const int xfirst = drawn && s_split[k].xfirst;
        if (xfirst) (void)psx_mod_call_guest(cpu, RENDER_XFORM, ra, obj, 0, 0, 0);
        s_skip_obj = obj;
        if (moved) (void)psx_mod_call_guest(cpu, ENEMY_MOVE, ra, obj, a1, 0, 0);
        s_skip_obj = 0;
        if (drawn && !xfirst) (void)psx_mod_call_guest(cpu, RENDER_XFORM, ra, obj, 0, 0, 0);
        s_split[k].slid = (uint8_t)slide_skip(obj);
        s_slides += s_split[k].slid;
        s_split[k].still = 1;
        for (uint32_t i = 0; i < 3; i++) if (rd(obj + 4u + 4u * i) != before[i]) s_split[k].still = 0;
        /* Left where its last handler pass put it, through this vblank: another object that moves it (Mysterio's
         * floating objects, placed by 0x801997A8's handler) moves it on handler passes only. */
        s_split[k].left = s_split[k].h0_ok;
        for (uint32_t i = 0; i < 3; i++) if ((int32_t)rd(obj + 4u + 4u * i) != s_split[k].h0[i]) s_split[k].left = 0;
        return 1;
    }
    const uint32_t prev_obj = s_run_obj;
    const int prev_slot = s_run_slot, prev_dt = s_run_dt;
    const int pair = s_split[k].owed && s_split[k].still;
    int32_t old_pos[3];
    for (uint32_t i = 0; i < 3; i++) old_pos[i] = s_split[k].owed && s_split[k].left ? s_split[k].h0[i] : (int32_t)rd(obj + 4u + 4u * i);
    wr(obj + 0x80u, (uint32_t)(dt + s_split[k].owed)); /* the AI's dt: both vblanks of the pair */
    s_split[k].owed = 0; s_split[k].moved = 0; s_split[k].drawn = 0; s_split[k].xfirst = 0;
    s_run_obj = obj; s_run_slot = k; s_run_dt = dt;
    s_ai_runs++;
    (void)psx_mod_call_guest(cpu, handler, ra, self, 0, 0, 0);
    if (s_split[k].obj == obj) {
        s_split[k].slid = 0;
        for (uint32_t i = 0; i < 3; i++) s_split[k].h0[i] = (int32_t)rd(obj + 4u + 4u * i);
        s_split[k].h0_ok = 1; s_split[k].left = 0;
        /* Moved only now: draw it halfway this vblank, at the new place on the next (see the top). */
        if (pair && s_split[k].drawn) {
            int32_t mid[3];
            int ok = 0;
            for (uint32_t i = 0; i < 3; i++) {
                const int32_t p = (int32_t)rd(obj + 4u + 4u * i), d = p - old_pos[i];
                if (d > 0x200000 || d < -0x200000) { ok = -1; break; }
                if (d) ok = 1;
                mid[i] = (int32_t)(((int64_t)old_pos[i] + p) / 2) >> 12;
            }
            if (ok > 0) {
                for (uint32_t i = 0; i < 3; i++) wr(obj + 0x174u + 4u * i, (uint32_t)mid[i]);
                s_mids++;
            }
        }
    }
    s_run_obj = prev_obj; s_run_slot = prev_slot; s_run_dt = prev_dt;
    return 1;
}
/* What the handler's pass did, for the movement-only pass after it. */
static int enemy_move_seen(struct CPUState* cpu, uint32_t address) {
    (void)address;
    if (rate60() && s_run_obj && cpu->gpr[4] == s_run_obj && s_split[s_run_slot].obj == s_run_obj) {
        s_split[s_run_slot].moved = 1;
        s_split[s_run_slot].a1 = cpu->gpr[5];
    }
    return 0;
}
static int render_xform_seen(struct CPUState* cpu, uint32_t address) {
    (void)address;
    if (rate60() && s_run_obj && cpu->gpr[4] == s_run_obj && s_split[s_run_slot].obj == s_run_obj) {
        if (!s_split[s_run_slot].drawn && !s_split[s_run_slot].moved) s_split[s_run_slot].xfirst = 1;
        s_split[s_run_slot].drawn = 1;
    }
    return 0;
}
/* The handler's pass moves only its own vblank: the movement-only pass moved the other. */
static void enemy_move_dt(struct CPUState* cpu, uint32_t address) {
    (void)address;
    const uint32_t obj = cpu->gpr[21], sp = cpu->gpr[29];
    if (s_skip_obj && obj == s_skip_obj) {
        uint32_t* l = s_slog[s_slog_head++ % LOG_N];
        l[0] = obj; l[1] = cpu->gpr[5]; l[2] = rd(sp + 0x58u); l[3] = rd(obj + 0x2A4u); l[4] = rd(obj + 0x2A8u);
        s_skip_moves++;
    }
    if (!rate60() || !s_run_obj || obj != s_run_obj) return;
    const int32_t step = (int32_t)rd(sp + 0x58u);
    if (step <= s_run_dt) return;
    if (cpu->gpr[5]) wr(obj + 0x1F4u, rd(obj + 0x1F4u) + (uint32_t)(step - s_run_dt)); /* a1 is still the argument */
    wr(sp + 0x58u, (uint32_t)s_run_dt);
    s_move_cut++;
}
/* The half of a per-pass amount for this dt-1 pass: v>>1 (even stamp) or v-(v>>1) (odd); two passes add up to v. */
static int32_t half_for(uint32_t obj, int32_t v) { return (rd(obj + 0x7Cu) & 1u) ? v - (v >> 1) : v >> 1; }
static int vec_add(struct CPUState* cpu, uint32_t a) {
    (void)a;
    if (enemy_skip_call(cpu, ENEMY_ROOT_RA) || enemy_skip_call(cpu, ENEMY_ACCEL_RA)) return 1;
    if (rate60() && (cpu->gpr[31] & 0x1FFFFFFFu) == MOVE_RIDE_RA) { /* position += velocity, once per pass */
        const uint32_t obj = cpu->gpr[4] - 4u;
        if (obj_dt(obj) >= 2) return 0;
        for (uint32_t i = 0; i < 3; i++)
            wr(cpu->gpr[4] + 4u * i, rd(cpu->gpr[4] + 4u * i) + (uint32_t)half_for(obj, (int32_t)rd(cpu->gpr[5] + 4u * i)));
        s_ride_steps++;
        return 1;
    }
    int axes = odd_pass_axes(cpu, MOVE_ACCEL_RA, 1);
    if (axes < 0) axes = odd_pass_axes(cpu, WALL_ACCEL_RA, 1);
    if (axes < 0) return 0;
    for (uint32_t i = 0; i < 3; i++)
        if (axes & (1 << i)) wr(cpu->gpr[4] + 4u * i, rd(cpu->gpr[4] + 4u * i) + rd(cpu->gpr[5] + 4u * i));
    return 1;
}
static int vec_friction(struct CPUState* cpu, uint32_t a) {
    (void)a;
    if (enemy_skip_call(cpu, ENEMY_FRICTION_RA)) return 1;
    int axes = odd_pass_axes(cpu, MOVE_FRICTION_RA, 0);
    if (axes < 0) axes = odd_pass_axes(cpu, WALL_FRICTION_RA, 0);
    if (axes < 0) return 0;
    for (uint32_t i = 0; i < 3; i++) {
        if (!(axes & (1 << i))) continue;
        const int32_t v = (int32_t)rd(cpu->gpr[4] + 4u * i);
        const uint32_t sh = psx_mod_read_byte((cpu->gpr[5] + i) & 0x1FFFFFu) & 31u;
        wr(cpu->gpr[4] + 4u * i, (uint32_t)(v - (v >> sh)));
    }
    return 1;
}
static int vec_cut(struct CPUState* cpu, uint32_t a) {
    (void)a;
    if (enemy_skip_call(cpu, ENEMY_CUT_RA)) return 1;
    int axes = odd_pass_axes(cpu, MOVE_CUT_RA, 0);
    if (axes < 0) axes = odd_pass_axes(cpu, WALL_CUT_RA, 0);
    if (axes < 0) return 0;
    for (uint32_t i = 0; i < 3; i++)
        if ((axes & (1 << i)) && rd(cpu->gpr[4] + 4u * i) + 0x800u < 0x1001u) wr(cpu->gpr[4] + 4u * i, 0);
    return 1;
}
static void move_step(struct CPUState* cpu, uint32_t address) {
    (void)address;
    s_move_obj = 0;
    const uint32_t obj = cpu->gpr[19], sp = cpu->gpr[29];
    if (!rate60() || obj_dt(obj) >= 2) return;
    const int odd = (int)(rd(obj + 0x7Cu) & 1u);
    for (int i = 0; i < 3; i++) {
        const int32_t v = (int32_t)rd(sp + 0x30u + 4u * (uint32_t)i);
        s_move_v[i] = v;
        s_move_step[i] = odd ? v - (v >> 1) : v >> 1;
        wr(sp + 0x30u + 4u * (uint32_t)i, (uint32_t)s_move_step[i]);
    }
    s_move_obj = obj;
    s_steps++;
    int32_t* l = s_log[s_log_head++ % LOG_N];
    l[0] = (int32_t)rd(obj + 0x7Cu); l[1] = s_move_v[1]; l[2] = s_move_step[1]; l[3] = l[4] = 0x7FFFFFFF;
}
static void move_saved(struct CPUState* cpu, uint32_t address) {
    (void)address;
    const uint32_t obj = cpu->gpr[19], sp = cpu->gpr[29];
    if (!rate60() || s_move_obj != obj) return;
    s_move_obj = 0;
    for (int i = 0; i < 3; i++) {
        const int32_t step = (int32_t)rd(sp + 0x30u + 4u * (uint32_t)i);
        const int32_t v = step == s_move_step[i] ? s_move_v[i] : (int32_t)((uint32_t)step << 1);
        wr(obj + 0x60u + 4u * (uint32_t)i, (uint32_t)v);
        if (i == 1) { int32_t* l = s_log[(s_log_head - 1u) % LOG_N]; l[3] = step; l[4] = v; }
    }
}
static void move_landing(struct CPUState* cpu, uint32_t address) {
    (void)address;
    const uint32_t obj = cpu->gpr[19];
    if (!rate60() || obj_dt(obj) >= 2) return;
    const int32_t s6 = (int32_t)cpu->gpr[22];
    cpu->gpr[17] = (uint32_t)((rd(obj + 0x7Cu) & 1u) ? s6 - (s6 >> 1) : s6 >> 1); /* two passes add up to s6 */
}
/* The wall movement's step: half of it each dt-1 pass (it saves no velocity back from the step). */
static void wall_step(struct CPUState* cpu, uint32_t address) {
    (void)address;
    const uint32_t obj = cpu->gpr[20], sp = cpu->gpr[29];
    if (!rate60() || obj_dt(obj) >= 2) return;
    for (uint32_t i = 0; i < 3; i++) wr(sp + 0x30u + 4u * i, (uint32_t)half_for(obj, (int32_t)rd(sp + 0x30u + 4u * i)));
    s_wall_steps++;
}
/* The jump's last rise pass: the velocity is scaled by the rise time left, in passes of 2 vblanks. A dt-1 pass
 * covers half of one, so up to half a pass left is a full (halved) step: scale by twice the time left, at most 1. */
static void jump_part(struct CPUState* cpu, uint32_t address) {
    (void)address;
    if (!rate60() || obj_dt(cpu->gpr[22]) >= 2) return;
    const uint32_t left = cpu->gpr[3];
    cpu->gpr[3] = left >= 0x8000u ? 0x10000u : left << 1;
    s_jump_parts++;
}
/* The stick ramp (obj+0x910, 0 to 0x100) grows by 0x20 each pass the stick is pushed; target mode turns its aim by
 * stick * dt * ramp, so a ramp that grows every vblank speeds up twice as fast. A dt-1 pass adds half. */
static void input_lock(struct CPUState* cpu, uint32_t address) {
    (void)address;
    if (!rate60() || (int32_t)cpu->gpr[5] <= 0 || !(cpu->gpr[5] & 1u)) return;
    cpu->gpr[5]++;
    s_locks++;
}
static uint64_t s_pose_blends;
static void pose_weight(struct CPUState* cpu, uint32_t address) {
    (void)address;
    if (!rate60()) return;
    cpu->gpr[2] += (uint32_t)psx_mod_read_half((cpu->gpr[7] + 0x142u) & 0x1FFFFFu) >> 4;
    s_pose_blends++;
}
/* Angle-and-offset poses (models of type 0x2C, Spider-Man among them): the pose builder 0x80010614 turns one stored
 * frame (12 bytes per bone: three angles in 4096ths of a turn, three offsets, after the bones' matrices in the buffer
 * at obj+0x130) into the bones' matrices, and keeps them until the whole frame obj+0x124 changes (obj+0x138). At rate
 * 60 the frame moves half a step per vblank, so the pose changed every other vblank. Here the cache is always missed
 * at rate 60, and when the fraction obj+0x142 is not 0 the stored frame is mixed with the next one for this build
 * only (angles the short way round), then put back once the build ends. The next frame follows the step 0x8005A2DC:
 * looping (obj+0x13C = 1) wraps at the length obj+0x144; playing once (0) stops at the end obj+0x140. */
static uint64_t s_pose_builds, s_pose_mixes, s_pose_stored;
static uint32_t s_mix_at, s_mix_len, s_stored_obj;
static uint8_t s_mix_saved[64u * 12u];
static struct { uint32_t obj; uint16_t frac; } s_built[256];   /* the fraction each object's cached pose was built at */
static uint16_t rh(uint32_t a) { return psx_mod_read_half(a & 0x1FFFFFu); }
static void wh(uint32_t a, uint16_t v) { psx_mod_write_half(a & 0x1FFFFFu, v); }
static void pose_restore(void) {
    for (uint32_t i = 0; i < s_mix_len; i++) psx_mod_write_byte((s_mix_at + i) & 0x1FFFFFu, s_mix_saved[i]);
    s_mix_len = 0;
}
/* The frame after obj+0x124 in the way the step 0x8005A2DC moves it, or -1 when there is none to mix toward. */
static int32_t pose_next(uint32_t obj, int32_t frame) {
    const uint8_t mode = psx_mod_read_byte((obj + 0x13Cu) & 0x1FFFFFu);
    int32_t next = frame + 1;
    if (frame < 0) return -1;
    if (mode == 1u) return next >= (int32_t)rh(obj + 0x144u) ? 0 : next;
    if (mode == 0u) {
        const int8_t dir = (int8_t)psx_mod_read_byte((obj + 0x13Du) & 0x1FFFFFu);
        if (dir == 1) return next > (int16_t)rh(obj + 0x140u) ? -1 : next;
        return dir == -1 ? next : -1;
    }
    return -1;
}
static int32_t mix(int32_t a, int32_t b, uint32_t frac) { return a + (int32_t)(((int64_t)(b - a) * (int64_t)frac) >> 16); }
static void pose_cache(struct CPUState* cpu, uint32_t address) {
    (void)address;
    if (s_mix_len) pose_restore();
    if (!rate60()) return;
    const uint32_t obj = cpu->gpr[21], bones = cpu->gpr[19], buf = cpu->gpr[5];
    const uint32_t frac = rh(obj + 0x142u);
    const int32_t frame = (int16_t)rh(obj + 0x124u);
    const uint32_t k = ((obj >> 3) * 2654435761u) >> 24;
    if ((int32_t)cpu->gpr[2] == frame && s_built[k].obj == obj && s_built[k].frac == frac) return;   /* cache still right */
    cpu->gpr[2] = 0x80000000u;                       /* never equal to the 16-bit frame: build again */
    s_built[k].obj = obj; s_built[k].frac = (uint16_t)frac;
    s_pose_builds++;
    if (!frac || !bones || bones > 64u || !buf) return;
    const int32_t next = pose_next(obj, frame);
    if (next < 0) return;
    const uint32_t data = buf + bones * 24u, a = data + (uint32_t)frame * bones * 12u, b = data + (uint32_t)next * bones * 12u;
    s_mix_at = a; s_mix_len = bones * 12u;
    for (uint32_t i = 0; i < s_mix_len; i++) s_mix_saved[i] = psx_mod_read_byte((a + i) & 0x1FFFFFu);
    for (uint32_t i = 0; i < bones * 6u; i++) {
        const int32_t va = (int16_t)rh(a + i * 2u), vb = (int16_t)rh(b + i * 2u);
        int32_t vm;
        if (i % 6u < 3u) vm = va + mix(0, ((vb - va + 2048) & 4095) - 2048, frac);   /* angle: the short way round */
        else vm = mix(va, vb, frac);
        wh(a + i * 2u, (uint16_t)vm);
    }
    s_pose_mixes++;
}
static void pose_done(struct CPUState* cpu, uint32_t address) {
    (void)cpu; (void)address;
    if (s_mix_len) pose_restore();
}
/* Stored-matrix animations of keyed models (anim record +10 = 0): one 3x3 matrix and offset per bone per frame, used as
 * stored. With a fraction, the frame's and the next frame's matrices are mixed into the keyed poses' shared buffer,
 * which the pose source then returns instead. Neighbouring frames are close, so a straight mix keeps the shape. */
static void pose_stored(struct CPUState* cpu, uint32_t address) {
    (void)address;
    s_stored_obj = 0;
    if (!rate60()) return;
    const uint32_t obj = cpu->gpr[21], bones = cpu->gpr[5];
    const uint32_t frac = rh(obj + 0x142u);
    const int32_t frame = (int16_t)rh(obj + 0x124u);
    if (!frac || !bones || bones > 56u) return;
    const int32_t next = pose_next(obj, frame);
    if (next < 0) return;
    const uint32_t base = cpu->gpr[17] + rd(cpu->gpr[2] + 4u);
    const uint32_t a = base + (uint32_t)frame * bones * 24u, b = base + (uint32_t)next * bones * 24u;
    for (uint32_t i = 0; i < bones * 12u; i++)
        wh(POSE_SHARED + i * 2u, (uint16_t)mix((int16_t)rh(a + i * 2u), (int16_t)rh(b + i * 2u), frac));
    s_stored_obj = obj;
    s_pose_stored++;
}
static void pose_exit(struct CPUState* cpu, uint32_t address) {
    (void)address;
    if (!s_stored_obj) return;
    if (cpu->gpr[21] == s_stored_obj) cpu->gpr[2] = POSE_SHARED;
    s_stored_obj = 0;
}
static void aim_ramp(struct CPUState* cpu, uint32_t address) {
    (void)address;
    if (!rate60() || obj_dt(cpu->gpr[16]) >= 2) return;
    cpu->gpr[2] -= 0x10u;
    s_aim_ramps++;
}
/* The camera eases toward its goals by a fixed share per pass. On a dt-1 pass take the share a that, done twice,
 * covers what the game's share f covers in one pass: (1 - a)^2 = 1 - f. */
static double half_share(double f) { return f <= 0.0 ? 0.0 : f >= 1.0 ? 1.0 : 1.0 - sqrt(1.0 - f); }
static int cam_half_pass(uint32_t cam) { return rate60() && obj_dt(cam) < 2; }
/* Target point: per axis k/16 of the new point and (16-k)/16 of the last (k at +0x130..+0x138). Blend here with the
 * half share and hand the game the result as both inputs. */
static void cam_blend(struct CPUState* cpu, uint32_t address) {
    (void)address;
    const uint32_t cam = cpu->gpr[17], sp = cpu->gpr[29];
    if (!cam_half_pass(cam)) return;
    for (uint32_t i = 0; i < 3; i++) {
        int32_t k = (int32_t)rd(cam + 0x130u + 4u * i);
        if (k < 0) k = 0;
        if (k > 16) k = 16;
        const int32_t last = (int32_t)rd(sp + 0x10u + 4u * i), point = (int32_t)rd(cam + 0x104u + 4u * i);
        const int32_t v = last + (int32_t)((double)((int64_t)point - last) * half_share(k / 16.0));
        wr(cam + 0x104u + 4u * i, (uint32_t)v);
        wr(sp + 0x10u + 4u * i, (uint32_t)v);
    }
    s_cam_steps++;
}
static int cam_slerp(struct CPUState* cpu, uint32_t a) {
    (void)a;
    if (cpu->gpr[31] != CAM_SLERP_RA || !cam_half_pass(cpu->gpr[7] - 0x1E4u)) return 0;
    cpu->gpr[6] = (uint32_t)(int32_t)(half_share((int32_t)cpu->gpr[6] / 4096.0) * 4096.0 + 0.5);
    s_cam_slerps++;
    return 0;
}
/* Distance: the game adds (goal - d) / n, rounded toward zero; a dt-1 pass adds the half share, at least 1 while the
 * game's own step would not be 0. */
static void cam_dist(struct CPUState* cpu, uint32_t cam, int32_t d, int32_t n) {
    if (!cam_half_pass(cam)) return;
    const int32_t diff = (int32_t)rd(cam + 0x1D4u) - d;
    int32_t step = (int32_t)((double)diff * half_share(1.0 / n));
    if (step == 0 && diff / n != 0) step = diff > 0 ? 1 : -1;
    cpu->gpr[2] = (uint32_t)(d + step);
    s_cam_steps++;
}
static void cam_dist_eighth(struct CPUState* cpu, uint32_t address) { (void)address; cam_dist(cpu, cpu->gpr[18], (int32_t)cpu->gpr[8], 8); }
static void cam_dist_half(struct CPUState* cpu, uint32_t address) { (void)address; cam_dist(cpu, cpu->gpr[18], (int32_t)cpu->gpr[4], 2); }
/* The velocity the movement code leaves (the fall path writes the y velocity back only at its end). */
static void move_exit(struct CPUState* cpu, uint32_t address) {
    (void)address;
    if (!rate60()) return;
    const uint32_t obj = cpu->gpr[19];
    const int k = track_get(obj);
    for (uint32_t i = 0; i < 3; i++) s_track[k].v[i] = (int32_t)rd(obj + 0x60u + 4u * i);
    if (s_track[k].stamp == 0xFFFFFFFFu) s_track[k].stamp = 0;
}
/* Test aid: callers of rand() and how often, for the debug command "sm_rate rand" ("sm_rate randclear"). */
#define RAND_N 96
static struct { uint32_t ra, n; } s_rand[RAND_N];
static int rand_seen(struct CPUState* cpu, uint32_t address) {
    (void)address;
    const uint32_t ra = cpu->gpr[31];
    for (int k = 0; k < RAND_N; k++) {
        if (s_rand[k].ra == ra) { s_rand[k].n++; break; }
        if (!s_rand[k].ra) { s_rand[k].ra = ra; s_rand[k].n = 1; break; }
    }
    return 0;
}
static void activate(void) { apply(); }
/* Host-side records of guest objects. After a savestate load they describe the old session, so all go: a pose mix
 * still open would write the old frame's bytes back into the loaded RAM, a cached pose fraction could keep a pose built
 * at another fraction, and a nested update cut short by the load would leave the update list held for good. */
static void forget(void) {
    memset(s_track, 0, sizeof s_track); s_track_next = 0;
    memset(s_split, 0, sizeof s_split); s_split_next = 0;
    s_move_obj = 0; memset(s_move_v, 0, sizeof s_move_v); memset(s_move_step, 0, sizeof s_move_step);
    s_skip_obj = 0; s_run_obj = 0; s_run_slot = -1; s_run_dt = 0; s_count_held = 0; s_count_clock = 0;
    memset(s_arc, 0, sizeof s_arc); s_arc_next = 0;
    memset(s_seen, 0, sizeof s_seen); s_seen_next = 0;
    s_upd_inner = 0;
    s_mix_len = 0; s_mix_at = 0; s_stored_obj = 0;   /* the loaded RAM holds its own frame: nothing to put back */
    memset(s_built, 0, sizeof s_built);
}
static void vblank(void) {
    if (s_play_age < PLAY_GRACE && ++s_play_age == PLAY_GRACE) timing();
}
/* A savestate is most often taken in a level: start as in the level loop, so the first pass after a load keeps the
 * 30 pace too. In a menu the gate shuts again after PLAY_GRACE vblanks. */
static void restored(void) { s_play_age = 0; timing(); forget(); } /* the GPU time scale is not part of savestates */
static int option_changed(const char* option_id, const char* value) {
    (void)option_id; (void)value;
    apply();
    return 1;
}
static int command(const char* args, char* reply, int cap) {
    if (args && *args) {
        const int r = atoi(args);
        if (r == 30 || r == 60) { s_sixty = r == 60; timing(); }
        if (!strcmp(args, "randclear")) memset(s_rand, 0, sizeof s_rand);
        if (!strcmp(args, "rand")) {
            int n = snprintf(reply, (size_t)cap, "{");
            for (int k = 0; k < RAND_N && s_rand[k].ra && n < cap - 32; k++)
                n += snprintf(reply + n, (size_t)(cap - n), "%s\"%08X\":%u", k ? "," : "", s_rand[k].ra, s_rand[k].n);
            return n + snprintf(reply + n, (size_t)(cap - n), "}");
        }
        if (!strcmp(args, "plist")) {
            int n = snprintf(reply, (size_t)cap, "{");
            for (int k = 0; k < PK_N && s_pk[k].vt && n < cap - 40; k++)
                n += snprintf(reply + n, (size_t)(cap - n), "%s\"%08X/%08X\":%u", k ? "," : "", s_pk[k].vt, s_pk[k].fn, s_pk[k].n);
            return n + snprintf(reply + n, (size_t)(cap - n), "}");
        }
        if (!strcmp(args, "arcs")) {
            int n = snprintf(reply, (size_t)cap, "[");
            for (int k = 0; k < ARC_N && n < cap - 48; k++)
                n += snprintf(reply + n, (size_t)(cap - n), "%s[\"%08X\",\"%08X\",%u,\"%08X\"]", k ? "," : "", s_arc[k].obj, s_arc[k].ra, s_arc[k].calls, s_arc[k].caller);
            return n + snprintf(reply + n, (size_t)(cap - n), "]");
        }
        if (!strcmp(args, "hclear")) { memset(s_hs, 0, sizeof s_hs); memset(s_seen, 0, sizeof s_seen); }
        if (!strcmp(args, "hstats")) {
            int n = snprintf(reply, (size_t)cap, "{");
            for (int k = 0; k < HS_N && s_hs[k].handler && n < cap - 80; k++)
                n += snprintf(reply + n, (size_t)(cap - n), "%s\"%08X\":[%u,%u,%llu,%u,%u,%u,%u]", k ? "," : "",
                              s_hs[k].handler, s_hs[k].calls, s_hs[k].moved, (unsigned long long)s_hs[k].dist,
                              s_hs[k].drawn, s_hs[k].skips, s_hs[k].skip_move, s_hs[k].skip_xform);
            return n + snprintf(reply + n, (size_t)(cap - n), "}");
        }
        if (!strcmp(args, "slog")) {
            int n = snprintf(reply, (size_t)cap, "{\"moves\":%llu,\"log\":[", (unsigned long long)s_skip_moves);
            for (unsigned k = 0; k < LOG_N && n < cap - 80; k++) {
                const uint32_t* l = s_slog[(s_slog_head + k) % LOG_N];
                n += snprintf(reply + n, (size_t)(cap - n), "%s[\"%08X\",%u,%d,\"%08X\",\"%08X\"]", k ? "," : "", l[0], l[1],
                              (int32_t)l[2], l[3], l[4]);
            }
            return n + snprintf(reply + n, (size_t)(cap - n), "]}");
        }
        if (!strcmp(args, "olog")) {
            int n = snprintf(reply, (size_t)cap, "[");
            for (unsigned k = 0; k < OLOG_N && n < cap - 120; k++) {
                const int32_t* l = s_olog[(s_olog_head + k) % OLOG_N];
                n += snprintf(reply + n, (size_t)(cap - n), "%s[%d,%d,%d,%d,%d,%d,%d,%d]", k ? "," : "", l[0], l[1], l[2], l[3], l[4], l[5], l[6], l[7]);
            }
            return n + snprintf(reply + n, (size_t)(cap - n), "]");
        }
        if (!strcmp(args, "log")) {
            int n = snprintf(reply, (size_t)cap, "[");
            for (unsigned k = 0; k < LOG_N && n < cap - 80; k++) {
                const int32_t* l = s_log[(s_log_head + k) % LOG_N];
                n += snprintf(reply + n, (size_t)(cap - n), "%s[%d,%d,%d,%d,%d]", k ? "," : "", l[0], l[1], l[2], l[3], l[4]);
            }
            return n + snprintf(reply + n, (size_t)(cap - n), "]");
        }
    }
    return snprintf(reply, (size_t)cap,
                    "{\"rate\":%d,\"skipped\":%llu,\"halved\":%llu,\"steps\":%llu,\"vel_skipped\":%llu,"
                    "\"ai_runs\":%llu,\"ai_skips\":%llu,\"move_cut\":%llu,\"slides\":%llu,\"slide_dt\":%llu,\"mids\":%llu,\"count_holds\":%llu,\"upd_runs\":%llu,\"upd_holds\":%llu,\"upd_kept\":%llu,\"arc_runs\":%llu,\"arc_skips\":%llu,\"feeler_skips\":%llu,\"ride_steps\":%llu,\"wall_steps\":%llu,\"jump_parts\":%llu,\"aim_ramps\":%llu,\"cam_steps\":%llu,\"cam_slerps\":%llu,\"locks\":%llu,\"pickup_holds\":%llu,\"pickup_mids\":%llu,\"shake_holds\":%llu,\"skip_runs\":%llu,\"pose_blends\":%llu,\"pose_builds\":%llu,\"pose_mixes\":%llu,\"pose_stored\":%llu,"
                    "\"cycle_scale\":%u}",
                    s_sixty ? 60 : 30, (unsigned long long)s_skipped, (unsigned long long)s_halved,
                    (unsigned long long)s_steps, (unsigned long long)s_vel_skipped, (unsigned long long)s_ai_runs,
                    (unsigned long long)s_ai_skips, (unsigned long long)s_move_cut, (unsigned long long)s_slides,
                    (unsigned long long)s_slide_dt, (unsigned long long)s_mids, (unsigned long long)s_count_holds, (unsigned long long)s_upd_runs, (unsigned long long)s_upd_holds, (unsigned long long)s_upd_kept,
                    (unsigned long long)s_arc_runs, (unsigned long long)s_arc_skips, (unsigned long long)s_feeler_skips, (unsigned long long)s_ride_steps, (unsigned long long)s_wall_steps,
                    (unsigned long long)s_jump_parts, (unsigned long long)s_aim_ramps, (unsigned long long)s_cam_steps, (unsigned long long)s_cam_slerps, (unsigned long long)s_locks, (unsigned long long)s_pickup_holds, (unsigned long long)s_pickup_mids, (unsigned long long)s_shake_holds, (unsigned long long)s_skip_runs, (unsigned long long)s_pose_blends, (unsigned long long)s_pose_builds, (unsigned long long)s_pose_mixes, (unsigned long long)s_pose_stored, psx_mod_guest_cycle_scale());
}

PSX_MOD_CONSTRUCTOR(sm_register_rate) {
    (void)psx_mod_register_command("sm_rate", command);
    (void)psx_mod_register_activation_plugin(ID, activate);
    (void)psx_mod_register_option_changed_plugin(ID, option_changed);
    (void)psx_mod_register_savestate_plugin(ID, restored);
    (void)psx_mod_register_vblank_plugin(ID, vblank);
    (void)psx_mod_register_function_filter_plugin(ID, WAIT_VBLANKS, wait_vblanks);
    (void)psx_mod_register_instruction_plugin(ID, EXIT_TINT, ADDIU_SP_SP_M72, level_ended);
    (void)psx_mod_register_instruction_plugin(ID, ANIM_STEP_ADD, 0x84820124u, anim_step);
    (void)psx_mod_register_function_filter_plugin(ID, VEC_ADD, vec_add);
    (void)psx_mod_register_function_filter_plugin(ID, VEC_FRICTION, vec_friction);
    (void)psx_mod_register_function_filter_plugin(ID, VEC_CUT, vec_cut);
    (void)psx_mod_register_instruction_plugin(ID, MOVE_STEP_READY, 0x8E621018u, move_step);
    (void)psx_mod_register_instruction_plugin(ID, MOVE_VEL_SAVED, 0x8FA200D8u, move_saved);
    (void)psx_mod_register_instruction_plugin(ID, FEELER_CHECK, 0x24020001u, feeler);
    (void)psx_mod_register_instruction_plugin(ID, MOVE_LANDING, 0x3C03FFFDu, move_landing);
    (void)psx_mod_register_instruction_plugin(ID, WALL_STEP_READY, 0x8E820060u, wall_step);
    (void)psx_mod_register_instruction_plugin(ID, JUMP_PART, 0x8EC20FA0u, jump_part);
    (void)psx_mod_register_instruction_plugin(ID, AIM_RAMP, 0xAE020910u, aim_ramp);
    (void)psx_mod_register_instruction_plugin(ID, INPUT_LOCK, 0xAC850F38u, input_lock);
    (void)psx_mod_register_instruction_plugin(ID, POSE_WEIGHT, 0x0043001Au, pose_weight);
    (void)psx_mod_register_instruction_plugin(ID, POSE_CACHE, 0x86A30124u, pose_cache);
    (void)psx_mod_register_instruction_plugin(ID, POSE_DONE, 0x96A20124u, pose_done);
    (void)psx_mod_register_instruction_plugin(ID, POSE_STORED, 0x86A30124u, pose_stored);
    (void)psx_mod_register_instruction_plugin(ID, POSE_EXIT, 0x8FBF003Cu, pose_exit);
    (void)psx_mod_register_instruction_plugin(ID, CAM_BLEND, 0x8E260104u, cam_blend);
    (void)psx_mod_register_function_filter_plugin(ID, CAM_SLERP, cam_slerp);
    (void)psx_mod_register_instruction_plugin(ID, CAM_DIST_EIGHTH, 0xAE4201D0u, cam_dist_eighth);
    (void)psx_mod_register_instruction_plugin(ID, CAM_DIST_HALF, 0xAE4201D0u, cam_dist_half);
    (void)psx_mod_register_instruction_plugin(ID, MOVE_EXIT, 0x8FBF0174u, move_exit);
    (void)psx_mod_register_function_filter_plugin(ID, RAND, rand_seen);
    (void)psx_mod_register_function_filter_plugin(ID, OBJ_UPDATE, obj_update);
    (void)psx_mod_register_function_filter_plugin(ID, ENEMY_MOVE, enemy_move_seen);
    (void)psx_mod_register_function_filter_plugin(ID, RENDER_XFORM, render_xform_seen);
    (void)psx_mod_register_instruction_plugin(ID, ENEMY_MOVE_DT, 0x8EA202A4u, enemy_move_dt);
    (void)psx_mod_register_instruction_plugin(ID, SLIDE_DT, 0x8CE20020u, slide_dt);
    (void)psx_mod_register_instruction_plugin(ID, PASS_COUNT_ADD, 0x24420001u, pass_count);
    (void)psx_mod_register_function_filter_plugin(ID, UPDATE_LIST, updates);
    (void)psx_mod_register_function_filter_plugin(ID, STRIP_ARC, strip_arc);
    (void)psx_mod_register_instruction_plugin(ID, PICKUP_LIFE, 0xA6020128u, pickup_life);
    (void)psx_mod_register_instruction_plugin(ID, PICKUP_FADE, 0x00022200u, pickup_fade);
    (void)psx_mod_register_function_filter_plugin(ID, PICKUP_MOVE, pickup_move);
    (void)psx_mod_register_instruction_plugin(ID, SHAKE_X, 0xA6220270u, shake_decay);
    (void)psx_mod_register_instruction_plugin(ID, SHAKE_Y, 0xA6220272u, shake_decay);
    (void)psx_mod_register_instruction_plugin(ID, SHAKE_Z, 0xA6220274u, shake_decay);
}
