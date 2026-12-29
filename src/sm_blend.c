/* Spider-Man: smooth animation changes at 60 fps (sm.enhancement.animation-blend).
 *
 * The game starts an animation (0x8005A18C, 0x8005A278) at its first frame with no transition, so between idle,
 * walking, fighting, crawling and swinging a character snaps from one pose to another in a single vblank: in level 1
 * the bones move about 3 world units per vblank inside an animation and 10 to 60 at a change.
 *
 * The hook runs in the articulated character draw at 0x80077418, where $s3 is the pose (one 24-byte entry per bone:
 * rotation, offset at +0x12, in 16ths of a world unit), $s2 the object, and the object's matrix (+0x160) and position
 * (+4, 20.12) are final. When the animation the pose was built from (+0x136) changes, the difference between the last
 * drawn pose and the new one is kept and fades to nothing over BLEND_VBLANKS; the new animation plays on underneath.
 * Bones differ relative to their parent, so limbs keep their length. The root bone differs in the world, because some
 * changes move the object and the root together (the end of a swing).
 *
 * Only the drawing sees the result: it goes to the shared pose buffer 0x800A58E4 and $s3 is pointed at it. The game
 * reads bone positions from that buffer between draws, so its old content goes back at the end of the draw. Left
 * there, the drawn pose reached the game: in l8a4 Doctor Octopus dropped Spider-Man through the floor. The
 * object's own pose, frame, timing, position and hit checks are the game's. Models of type 0x2C only (Spider-Man and
 * most people); Original 30 fps stays as it is.
 *
 * Model bank entry (0x800A0904 + bank (+0x1B) * 64): bone count at [entry+16]-4, type at [entry+24]-8, parent list at
 * entry+28. Object: bone order (parents first) at +0x12C, root bone +0x134, pose buffer +0x130, frame of the built
 * pose +0x138.
 *
 * Test aid: SM_BLEND=0 or 1 overrides the option for a run; 2 to 30 also sets the length in vblanks. */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cpu_state.h"
#include "mod_plugins.h"
#include "sm_rate.h"

#define ID "sm.animation-blend"
#define DRAW_POSE 0x80077418u /* lw $t3,0x38($s2) */
#define LW_T3_38_S2 0x8E4B0038u
#define DRAW_END 0x80077A18u  /* lw $ra,220($sp): the draw's only exit */
#define LW_RA_220_SP 0x8FBF00DCu
#define MODEL_BANKS 0x800A0904u
#define POSE_SHARED 0x800A58E4u /* room for 56 bones */
#define GAME_CLOCK 0x800B546Cu  /* vblanks */
#define MAX_BONES 56
#define SLOTS 64
#define BLEND_VBLANKS 6
#define MAX_GAP 4        /* vblanks without a draw: the last drawn pose is too old to start from */
#define TELEPORT 160.0   /* world units in one draw: moved by a script, not by motion */
#define SCALE 16.0       /* pose units in a world unit */

typedef struct { double w, x, y, z; } Quat;
typedef struct { double x, y, z; } Vec;
typedef struct { Quat q; Vec t; } Bone;

typedef struct {
    uint32_t obj, clock, start; /* 0 obj: free */
    uint8_t bank, bones, blending;
    uint16_t anim;
    int16_t frame;
    double pos[3], vel[3];      /* object position and its last movement per vblank, world units */
    int16_t object[9];          /* object rotation of the last draw */
    int16_t drawn[MAX_BONES][12];
    Bone off[MAX_BONES];        /* what the last drawn pose had over the new animation */
} Slot;

static Slot s_slot[SLOTS];
static int s_on, s_env = -1, s_len = BLEND_VBLANKS;
static uint64_t s_started, s_drawn, s_skipped;
static uint32_t s_kept[MAX_BONES * 6]; /* the shared buffer's content during a draw */
static uint32_t s_kept_words;

static int in_ram(uint32_t a) { return a >= 0x80010000u && a < 0x80200000u; }

static Quat q_mul(Quat a, Quat b) {
    return (Quat){a.w * b.w - a.x * b.x - a.y * b.y - a.z * b.z, a.w * b.x + a.x * b.w + a.y * b.z - a.z * b.y,
                  a.w * b.y - a.x * b.z + a.y * b.w + a.z * b.x, a.w * b.z + a.x * b.y - a.y * b.x + a.z * b.w};
}
static Quat q_inv(Quat a) { return (Quat){a.w, -a.x, -a.y, -a.z}; }
static Vec q_turn(Quat q, Vec v) {
    const Quat r = q_mul(q_mul(q, (Quat){0, v.x, v.y, v.z}), q_inv(q));
    return (Vec){r.x, r.y, r.z};
}
static Quat q_unit(Quat q) {
    const double n = sqrt(q.w * q.w + q.x * q.x + q.y * q.y + q.z * q.z);
    return n > 1e-9 ? (Quat){q.w / n, q.x / n, q.y / n, q.z / n} : (Quat){1, 0, 0, 0};
}
static Quat q_from(const int16_t* m) { /* row-major 4.12 rotation */
    const double a = m[0] / 4096.0, b = m[1] / 4096.0, c = m[2] / 4096.0, d = m[3] / 4096.0, e = m[4] / 4096.0,
                 f = m[5] / 4096.0, g = m[6] / 4096.0, h = m[7] / 4096.0, i = m[8] / 4096.0;
    Quat q;
    if (a + e + i > 0) q = (Quat){1 + a + e + i, h - f, c - g, d - b};
    else if (a >= e && a >= i) q = (Quat){h - f, 1 + a - e - i, b + d, c + g};
    else if (e >= i) q = (Quat){c - g, b + d, 1 - a + e - i, f + h};
    else q = (Quat){d - b, c + g, f + h, 1 - a - e + i};
    return q_unit(q);
}
static int16_t fix(double v) { return (int16_t)lround(v < -32768 ? -32768 : v > 32767 ? 32767 : v); }
static void q_to(Quat q, int16_t* m) {
    const double x = q.x, y = q.y, z = q.z, w = q.w;
    m[0] = fix(4096 * (1 - 2 * (y * y + z * z))); m[1] = fix(8192 * (x * y - w * z)); m[2] = fix(8192 * (x * z + w * y));
    m[3] = fix(8192 * (x * y + w * z)); m[4] = fix(4096 * (1 - 2 * (x * x + z * z))); m[5] = fix(8192 * (y * z - w * x));
    m[6] = fix(8192 * (x * z - w * y)); m[7] = fix(8192 * (y * z + w * x)); m[8] = fix(4096 * (1 - 2 * (x * x + y * y)));
}
/* The part k (0..1) of a rotation, the short way round. */
static Quat q_part(Quat q, double k) {
    if (q.w < 0) q = (Quat){-q.w, -q.x, -q.y, -q.z};
    const double s = sqrt(q.x * q.x + q.y * q.y + q.z * q.z);
    if (s < 1e-6) return (Quat){1, 0, 0, 0};
    const double half = atan2(s, q.w) * k, f = sin(half) / s;
    return (Quat){cos(half), q.x * f, q.y * f, q.z * f};
}

static Bone bone_of(const int16_t* m) { return (Bone){q_from(m), {m[9], m[10], m[11]}}; }
/* b as seen from its parent p. */
static Bone under(Bone p, Bone b) {
    const Quat i = q_inv(p.q);
    return (Bone){q_mul(i, b.q), q_turn(i, (Vec){b.t.x - p.t.x, b.t.y - p.t.y, b.t.z - p.t.z})};
}

static Slot* slot_of(uint32_t obj, uint32_t clock) {
    Slot* old = &s_slot[0];
    for (int i = 0; i < SLOTS; i++) {
        if (s_slot[i].obj == obj) return &s_slot[i];
        if (!s_slot[i].obj || (old->obj && clock - s_slot[i].clock > clock - old->clock)) old = &s_slot[i];
    }
    memset(old, 0, sizeof *old);
    return old;
}

/* From the old value toward the value the movement leads to, but never past the new one. */
static double lead(double old, double vel, double now) {
    const double p = old + vel;
    if (now >= old) return p < old ? old : p > now ? now : p;
    return p > old ? old : p < now ? now : p;
}

/* Keep what the last drawn pose has over the new one. 0: not a change to blend. */
static int start(Slot* s, const int16_t (*pose)[12], const uint8_t* parent, int root, const int16_t* object, const double* pos, double dt) {
    double far2 = 0;
    for (int k = 0; k < 3; k++) far2 += (pos[k] - s->pos[k]) * (pos[k] - s->pos[k]);
    if (far2 > TELEPORT * TELEPORT) return 0;
    for (int i = 0; i < s->bones; i++) {
        if (i == root) continue;
        const Bone was = under(bone_of(s->drawn[parent[i]]), bone_of(s->drawn[i]));
        const Bone now = under(bone_of(pose[parent[i]]), bone_of(pose[i]));
        s->off[i].q = q_mul(was.q, q_inv(now.q));
        s->off[i].t = (Vec){was.t.x - now.t.x, was.t.y - now.t.y, was.t.z - now.t.z};
    }
    const Quat then = q_from(s->object), here = q_from(object);
    const Bone was = bone_of(s->drawn[root]), now = bone_of(pose[root]);
    s->off[root].q = q_mul(q_mul(q_inv(here), q_mul(then, was.q)), q_inv(now.q));
    const Vec a = q_turn(then, was.t), b = q_turn(here, now.t);
    const double ow[3] = {s->pos[0] + a.x / SCALE, s->pos[1] + a.y / SCALE, s->pos[2] + a.z / SCALE};
    const double nw[3] = {pos[0] + b.x / SCALE, pos[1] + b.y / SCALE, pos[2] + b.z / SCALE};
    double d[3];
    for (int k = 0; k < 3; k++) d[k] = (lead(ow[k], s->vel[k] * dt, nw[k]) - nw[k]) * SCALE;
    s->off[root].t = q_turn(q_inv(here), (Vec){d[0], d[1], d[2]});
    return 1;
}

static void draw_pose(struct CPUState* cpu, uint32_t address) {
    (void)address;
    if (!(s_env >= 0 ? s_env : s_on) || !sm_rate_is_60()) return;
    const uint32_t obj = cpu->gpr[18], at = cpu->gpr[19];
    if (!in_ram(obj) || !in_ram(at)) return;
    if (psx_mod_read_word(obj + 0x128u) & 2u) return; /* drawn mirrored */
    const uint8_t bank = psx_mod_read_byte(obj + 0x1Bu);
    const uint32_t entry = MODEL_BANKS + bank * 64u;
    const uint32_t parts = psx_mod_read_word(entry + 16u), anims = psx_mod_read_word(entry + 24u);
    const uint32_t parents = psx_mod_read_word(entry + 28u), order = psx_mod_read_word(obj + 0x12Cu);
    if (!in_ram(parts) || !in_ram(anims) || !in_ram(parents) || !in_ram(order)) return;
    if (psx_mod_read_word(anims - 8u) != 0x2Cu) return;
    const uint32_t bones = psx_mod_read_word(parts - 4u);
    const int root = psx_mod_read_half(obj + 0x134u);
    if (!bones || bones > MAX_BONES || root >= (int)bones) return;

    int16_t pose[MAX_BONES][12], object[9];
    for (uint32_t i = 0; i < bones * 6u; i++) {
        const uint32_t w = psx_mod_read_word(at + i * 4u);
        pose[i / 6u][i % 6u * 2u] = (int16_t)w;
        pose[i / 6u][i % 6u * 2u + 1u] = (int16_t)(w >> 16);
    }
    for (uint32_t i = 0; i < 9u; i++) object[i] = (int16_t)psx_mod_read_half(obj + 0x160u + i * 2u);
    double pos[3];
    for (uint32_t k = 0; k < 3u; k++) pos[k] = (int32_t)psx_mod_read_word(obj + 4u + k * 4u) / 4096.0;
    const uint16_t anim = psx_mod_read_half(obj + 0x136u);
    const int16_t frame = (int16_t)psx_mod_read_half(obj + 0x138u);
    const uint32_t clock = psx_mod_read_word(GAME_CLOCK);

    Slot* s = slot_of(obj, clock);
    const uint32_t gap = clock - s->clock;
    const int known = s->obj == obj && s->bank == bank && s->bones == bones && gap <= MAX_GAP;
    if (!known) s->blending = 0;
    const int jump = abs(frame - s->frame) > 3 && psx_mod_read_byte(obj + 0x13Cu) != 1u; /* restarted, not looped */
    uint8_t parent[MAX_BONES];
    uint16_t line[MAX_BONES];
    if (known && (s->blending || anim != s->anim || jump)) {
        for (uint32_t i = 0; i < bones; i++) {
            const uint32_t p = psx_mod_read_half(parents + i * 2u), o = psx_mod_read_half(order + i * 2u);
            if (p >= bones || o >= bones) return;
            parent[i] = (uint8_t)p; line[i] = (uint16_t)o;
        }
        if (anim != s->anim || jump) {
            const uint32_t dt = gap ? gap : 1u;
            s->blending = (uint8_t)start(s, (const int16_t (*)[12])pose, parent, root, object, pos, dt);
            s->start = clock - dt;
            if (s->blending) s_started++; else s_skipped++;
        }
    }
    if (known && gap) for (int k = 0; k < 3; k++) s->vel[k] = (pos[k] - s->pos[k]) / gap;
    if (!known) memset(s->vel, 0, sizeof s->vel);
    s->obj = obj; s->clock = clock; s->bank = bank; s->bones = (uint8_t)bones; s->anim = anim; s->frame = frame;
    memcpy(s->pos, pos, sizeof pos);
    memcpy(s->object, object, sizeof object);

    const double t = (double)(clock - s->start) / s_len;
    if (s->blending && t >= 1.0) s->blending = 0;
    if (s->blending) {
        const double k = (1.0 - t) * (1.0 - t);
        Bone out[MAX_BONES];
        int16_t raw[MAX_BONES][12];
        memcpy(raw, pose, sizeof raw);
        for (uint32_t n = 0; n < bones; n++) {
            const int i = line[n];
            const Bone* off = &s->off[i];
            Bone b = i == root ? bone_of(raw[i]) : under(bone_of(raw[parent[i]]), bone_of(raw[i]));
            b.q = q_mul(q_part(off->q, k), b.q);
            b.t = (Vec){b.t.x + off->t.x * k, b.t.y + off->t.y * k, b.t.z + off->t.z * k};
            if (i != root) {
                const Bone* p = &out[parent[i]];
                const Vec v = q_turn(p->q, b.t);
                b = (Bone){q_mul(p->q, b.q), {p->t.x + v.x, p->t.y + v.y, p->t.z + v.z}};
            }
            out[i] = b;
            q_to(q_unit(b.q), pose[i]);
            pose[i][9] = fix(b.t.x); pose[i][10] = fix(b.t.y); pose[i][11] = fix(b.t.z);
        }
        s_kept_words = bones * 6u;
        for (uint32_t i = 0; i < s_kept_words; i++) s_kept[i] = psx_mod_read_word(POSE_SHARED + i * 4u);
        for (uint32_t i = 0; i < bones * 12u; i++)
            psx_mod_write_half(POSE_SHARED + i * 2u, (uint16_t)pose[i / 12u][i % 12u]);
        cpu->gpr[19] = POSE_SHARED;
        s_drawn++;
    }
    memcpy(s->drawn, pose, bones * sizeof pose[0]);
}

static void draw_end(struct CPUState* cpu, uint32_t address) {
    (void)cpu; (void)address;
    for (uint32_t i = 0; i < s_kept_words; i++) psx_mod_write_word(POSE_SHARED + i * 4u, s_kept[i]);
    s_kept_words = 0;
}

static void forget(void) { /* the records describe the session before the load */
    memset(s_slot, 0, sizeof s_slot);
    s_kept_words = 0;
}

static void activate(void) {
    char v[8];
    s_on = psx_mod_current_option_value("blend", v, sizeof v) ? strcmp(v, "false") != 0 : 1;
}
static void read_env(void) {
    const char* e = getenv("SM_BLEND");
    const int v = e && *e ? atoi(e) : -1;
    s_env = v < 0 ? -1 : v != 0;
    s_len = v >= 2 && v <= 30 ? v : BLEND_VBLANKS;
}

/* Debug server: mod_cmd sm_blend "" (state and counters), "pose <object hex>" (the bones as last drawn, with the
 * object's matrix and position), "len <vblanks>" (1 = no blend, poses still recorded), for test runs. */
static int command(const char* args, char* reply, int cap) {
    if (args && !strncmp(args, "pose ", 5)) {
        const uint32_t obj = (uint32_t)strtoul(args + 5, NULL, 16);
        for (int i = 0; i < SLOTS; i++) {
            const Slot* s = &s_slot[i];
            if (!obj || s->obj != obj) continue;
            int n = snprintf(reply, (size_t)cap, "{\"clock\":%u,\"anim\":%u,\"frame\":%d,\"blending\":%d,\"pos\":[%.3f,%.3f,%.3f],\"m\":[",
                             s->clock, s->anim, s->frame, s->blending, s->pos[0], s->pos[1], s->pos[2]);
            for (int k = 0; k < 9 && n < cap; k++) n += snprintf(reply + n, (size_t)(cap - n), "%s%d", k ? "," : "", s->object[k]);
            if (n < cap) n += snprintf(reply + n, (size_t)(cap - n), "],\"t\":[");
            for (int b = 0; b < s->bones && n < cap; b++)
                n += snprintf(reply + n, (size_t)(cap - n), "%s%d,%d,%d", b ? "," : "", s->drawn[b][9], s->drawn[b][10], s->drawn[b][11]);
            if (n < cap) n += snprintf(reply + n, (size_t)(cap - n), "]}");
            return n < cap ? 0 : -1;
        }
        return snprintf(reply, (size_t)cap, "{}") < cap ? 0 : -1;
    }
    if (args && !strncmp(args, "len ", 4) && atoi(args + 4) > 0) s_len = atoi(args + 4); /* 1: record only */
    return snprintf(reply, (size_t)cap, "{\"on\":%d,\"env\":%d,\"vblanks\":%d,\"started\":%llu,\"drawn\":%llu,\"skipped\":%llu}",
                    s_on, s_env, s_len, (unsigned long long)s_started, (unsigned long long)s_drawn,
                    (unsigned long long)s_skipped) < cap ? 0 : -1;
}

PSX_MOD_CONSTRUCTOR(sm_register_blend) {
    read_env();
    (void)psx_mod_register_activation_plugin(ID, activate);
    (void)psx_mod_register_savestate_plugin(ID, forget);
    (void)psx_mod_register_command("sm_blend", command);
    (void)psx_mod_register_instruction_plugin(ID, DRAW_POSE, LW_T3_38_S2, draw_pose);
    (void)psx_mod_register_instruction_plugin(ID, DRAW_END, LW_RA_220_SP, draw_end);
}
