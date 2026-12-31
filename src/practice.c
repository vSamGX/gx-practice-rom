/* GX Practice: hold the spin attack button in a race, the game stands still, and the D-pad saves or loads one of two states.
   A state is the race program's own memory plus all small blocks of its heaps, packed. Sound, pads, loading and the memory card stay out of it. */
#include "game.h"
#define N(a) (sizeof(a) / sizeof(*(a)))

/* ---------- memory ---------- */
typedef struct Cell { struct Cell *prev, *next; u32 size, pad[5]; } Cell;
typedef struct { s32 size; Cell *free, *used; } Heap;
typedef struct { u8 *at; u32 size; } Part;
enum { PARTS = 700, BIGS = 160, SMALL = 0x10200, RESERVE = 0x20000, TABLE = 4096, LEAST = 0x20000, MOST = 0x80000 };
typedef struct { u32 size, parts, bigs; Part part[PARTS], big[BIGS]; u8 data[4]; } State;

u8 *pool[2]; u32 poolSize[2]; static u32 *table;
State *slot[2]; s32 course = -1, frozen, note, noteFor, lastTicks, lastSize, lastRaw, lastParts, saves, loads, shown, inits, exits, films, lost, lastTo, turned, dirty, refused, marked, stamps;
static u32 clock[3]; static u8 before;

/* LZ4's block format, one stream per part; a stream ends where its part is full */
typedef struct __attribute__((packed)) { u32 v; } Loose;
#define R32(p) (((const Loose *)(p))->v)
static u8 *putLen(u8 *o, u32 n) { while (n >= 255) { *o++ = 255; n -= 255; } *o++ = n; return o; }
static u8 *squeeze(const u8 *s, u32 n, u8 *o, u8 *end) {
    const u8 *i = s, *from = s, *stop = s + n, *last = n > 12 ? stop - 12 : s;
    while (i < last) {
        u32 h = R32(i) * 2654435761u >> 20; const u8 *c = (const u8 *)table[h]; table[h] = (u32)i;
        if (c >= s && c < i && i - c < 65536 && R32(c) == R32(i)) {
            const u8 *e = i + 4, *f = c + 4; u32 lit = i - from, len, off = i - c;
            while (e < last && R32(e) == R32(f)) { e += 4; f += 4; }
            while (e < stop && *e == *f) { e++; f++; }
            len = e - i - 4;
            if (o + lit + lit / 255 + len / 255 + 16 > end) return 0;
            *o++ = (lit < 15 ? lit : 15) << 4 | (len < 15 ? len : 15);
            if (lit >= 15) o = putLen(o, lit - 15);
            while (from < i) *o++ = *from++;
            *o++ = off >> 8; *o++ = off; if (len >= 15) o = putLen(o, len - 15);
            i = from = e;
        } else i += 1 + ((i - from) >> 6);
    }
    { u32 lit = stop - from; if (o + lit + lit / 255 + 16 > end) return 0;
      if (lit) { *o++ = (lit < 15 ? lit : 15) << 4; if (lit >= 15) o = putLen(o, lit - 15); while (from < stop) *o++ = *from++; } }
    return o;
}
static const u8 *spread(const u8 *i, u8 *o, u32 n) {
    u8 *end = o + n;
    while (o < end) {
        u32 t = *i++, lit = t >> 4, len = t & 15, off, x; const u8 *c;
        if (lit == 15) do lit += x = *i++; while (x == 255);
        while (lit--) *o++ = *i++;
        if (o >= end) break;
        off = i[0] << 8 | i[1]; i += 2;
        if (len == 15) do len += x = *i++; while (x == 255);
        len += 4; c = o - off;
        if (off >= 4) while (len >= 4) { ((Loose *)o)->v = R32(c); o += 4; c += 4; len -= 4; }
        while (len--) *o++ = *c++;
    }
    return i;
}

/* ---------- what belongs to a state ---------- */
#define BSS (lbl_1_bss_960_ - 0x960)
#ifdef REGION_J
#define BSS_SIZE 0x8FE84
#else
#define BSS_SIZE 0x8FEA4
#endif
static u8 *const STAY[][2] = { /* parts of the race program's memory that must not go back in time, lowest first */
    {lbl_1_bss_4, lbl_1_bss_9C},                 /* the main loop's buffers */
    {lbl_1_bss_978, lbl_1_bss_D70},              /* pads */
    {lbl_1_bss_384C0, lbl_1_bss_3E000},          /* files being loaded */
    {lbl_1_bss_3E058, lbl_1_bss_4BB9C},          /* fonts */
    {lbl_1_bss_4E688, lbl_1_bss_646E0},          /* this frame's sprites */
    {lbl_1_bss_64710, lbl_1_bss_6C710},          /* this frame's drawing order */
    {lbl_1_bss_6EA98, lbl_1_bss_6F524},          /* sound */
    {lbl_1_bss_6F5C0, lbl_1_bss_6F5F0},          /* programs in memory */
    {lbl_1_bss_6F648, lbl_1_bss_71690},          /* debug text, program loader */
    {lbl_1_bss_7F028, lbl_1_bss_7F0C0 + 0x5360}, /* rumble, records */
    {lbl_1_bss_854C8, lbl_1_bss_85EC0 + 0x1000}, /* the thread that unpacks pictures for the video walls of some tracks */
};
static u8 *const DATA[][2] = { /* the few places of its .data that change */
    {lbl_1_data_2C70, lbl_1_data_2ECC}, {lbl_1_data_44F4, lbl_1_data_44F4 + 16}, {lbl_1_data_5B6C, lbl_1_data_5B6C + 0x40}, {lbl_1_data_644B - 3, lbl_1_data_644B + 1},
    {lbl_1_data_6CA0, lbl_1_data_6CA0 + 0x20}, {lbl_1_data_FCD4, lbl_1_data_FCD4 + 0x80}, {lbl_1_data_1D628, lbl_1_data_1D628 + 0xA0}, {lbl_1_data_1DFA4, lbl_1_data_1DFA4 + 0xC},
    {lbl_1_data_20664, lbl_1_data_20664 + 4}, {lbl_1_data_2A7E0, lbl_1_data_2A7E0 + 0xA4}, {lbl_1_data_2C8D0, lbl_1_data_2C8D0 + 4}, {lbl_1_data_2CC2C, lbl_1_data_2CC2C + 4},
    {lbl_1_data_3C1E4, lbl_1_data_3C1E4 + 4}, {lbl_1_data_3D230, lbl_1_data_3D230 + 4}, {lbl_1_data_3D544, lbl_1_data_3D544 + 0xC},
};
typedef struct Module { u32 id; struct Module *next, *prev; u32 sections; struct { u32 at, size; } *section; } Module;
enum { GAME = 2, STORY = 9 };
static s32 add(State *s, void *at, u32 size) {
    Part *p = &s->part[s->parts - 1];
    if (!size) return 1;
    if (s->parts && p->at + p->size == (u8 *)at) { p->size += size; return 1; }
    if (s->parts && (u8 *)at + size == p->at) { p->at = at; p->size += size; return 1; }
    if (s->parts >= PARTS) return 0;
    p[1].at = at; p[1].size = size; s->parts++; return 1;
}
static s32 collect(State *s) {
    Heap *h = lbl_801A6744; s32 i; u8 *at = BSS; Cell *c; u32 k;
    s->parts = s->bigs = 0;
    for (k = 0; k < N(STAY); k++) { if (!add(s, at, STAY[k][0] - at)) return 0; at = STAY[k][1]; }
    add(s, at, BSS + BSS_SIZE - at);
    for (k = 0; k < N(DATA); k++) add(s, DATA[k][0], DATA[k][1] - DATA[k][0]);
    add(s, &lbl_801A63C0, 4); add(s, &lbl_801A66A0, 4); add(s, &lbl_801A66A4, 4); add(s, &lbl_801A66A8, 4); /* chance, race clocks */
    add(s, lbl_801A66CC + 0x8B4, 4);
    add(s, h + 1, 7 * sizeof *h);
    if (lbl_1_bss_960_[0] == 0 && lbl_1_bss_960_[1] == STORY) { /* the story program keeps count of its mission in its own memory */
        const Module *m; for (m = *(const Module **)0x800030C8; m; m = m->next) if (m->id == 7 && m->sections > 6)
            for (k = 5; k < 7; k++) add(s, (void *)(m->section[k].at & ~3), (m->section[k].size + 7) & ~3);
    }
    for (i = 1; i < 8; i++) {
        if (h[i].size < 0) continue;
        for (c = h[i].free; c; c = c->next) if (!add(s, c, sizeof *c)) return 0;
        for (c = h[i].used; c; c = c->next) {
            u8 *p = (u8 *)(c + 1); u32 big = c->size > SMALL ? p != lbl_1_bss_3BE0 && p != lbl_1_bss_6D828 && p != lbl_1_bss_6EA04 /* course, engine flames */
                : p == lbl_1_bss_6D85C[1] || p == lbl_1_bss_7AC58 /* never change: faces, the CPU drivers' lines */
                || p == lbl_1_bss_85280 || p == lbl_1_bss_85284 || p == lbl_1_data_3F284[0] || p == lbl_1_data_3F284[1]; /* that thread's memory */
            if (p == lbl_1_bss_3BE0) { /* of the course file only its things (0x40 each) and their movements change */
                u8 *from = *(u8 **)(p + 0x70), *to = *(u8 **)(p + 0x54) + *(u32 *)(p + 0x48) * 0x40, *end = (u8 *)c + c->size;
                if (from > p && from < to && to <= end) { if (!add(s, c, sizeof *c) || !add(s, from, to - from)) return 0; continue; }
            }
            if (!add(s, c, big ? sizeof *c : c->size)) return 0;
            if (big) { if (s->bigs >= BIGS) return 0; s->big[s->bigs].at = (u8 *)c; s->big[s->bigs++].size = c->size; }
        }
    }
    return 1;
}
static s32 fits(State *s) { /* the big blocks (models, pictures, sounds) are not in the state: they must still be there */
    Heap *h = lbl_801A6744; s32 i; u32 k, found = 0; Cell *c;
    for (i = 1; i < 8; i++) if (h[i].size >= 0) for (c = h[i].used; c; c = c->next) for (k = 0; k < s->bigs; k++) if (s->big[k].at == (u8 *)c && s->big[k].size == c->size) { found++; break; }
    return found == s->bigs;
}

/* ---------- save and load ---------- */
enum { NOTHING, SAVED, LOADED, EMPTY, NO_ROOM, GONE };
static s32 poolIn[2]; static void (*phaseOut[7])(void); static s32 lastPort;
static void poolCheck(void) { /* the game can throw away a whole heap between two races, and what I had in it */
    Heap *h = lbl_801A6744; s32 k; Cell *c;
    for (k = 0; k < 2; k++) if (pool[k]) {
        for (c = h[poolIn[k]].size < 0 ? 0 : h[poolIn[k]].used; c; c = c->next) if ((u8 *)(c + 1) == pool[k] && c->size == poolSize[k] + 32) break;
        if (!c) { pool[k] = 0; slot[k] = 0; lost++; }
    }
}
static void poolClose(void) {
    s32 k; poolCheck();
    for (k = 0; k < 2; k++) if (pool[k]) { fn_1_46B4(poolIn[k], pool[k], "practice.c", __LINE__); pool[k] = 0; slot[k] = 0; }
}
static void filmDrop(void) { if (lbl_1_data_3F284[0] && lbl_1_bss_25E80 == -1) { fn_1_105724(); films++; } }
static void poolOpen(void) { /* one place for each state, each where most memory is free; the game keeps RESERVE in every heap */
    Heap *h = lbl_801A6744; s32 k, i, in; Cell *c;
    poolCheck();
    for (k = 0; k < 2; k++) {
        u32 most = 0; in = 0;
        if (pool[k]) continue;
        for (i = 1; i < 4; i++) if (h[i].size >= 0) for (c = h[i].free; c; c = c->next) if (c->size > most) { most = c->size; in = i; }
        if (most < RESERVE + LEAST) return;
        most = (most - RESERVE > MOST ? MOST : most - RESERVE) & ~31;
        pool[k] = fn_1_45D0(in, most - 32, "practice.c", __LINE__); poolSize[k] = most - 32; poolIn[k] = in;
    }
}
static s32 save(s32 k) {
    State *s; u8 *end = pool[k] + poolSize[k], *w; u32 i;
    if (!pool[k]) return NO_ROOM;
    slot[k] = 0; table = (u32 *)pool[k]; s = (State *)(pool[k] + TABLE * 4);
    if (!collect(s)) return NO_ROOM;
    w = s->data; lastRaw = 0;
    for (i = 0; i < s->parts; i++) { lastRaw += s->part[i].size; w = squeeze(s->part[i].at, s->part[i].size, w, end); if (!w) return NO_ROOM; }
    s->size = w - (u8 *)s; lastSize = s->size; lastParts = s->parts; slot[k] = s; saves++; return SAVED;
}
static s32 load(s32 k) {
    State *s = slot[k]; const u8 *r; u32 i;
    if (!s) return EMPTY;
    if (!fits(s)) return GONE;
    GXDrawDone(); r = s->data;
    for (i = 0; i < s->parts; i++) { r = spread(r, s->part[i].at, s->part[i].size); DCFlushRange(s->part[i].at, s->part[i].size); }
    GXInvalidateVtxCache(); loads++; dirty = 1; return LOADED;
}

/* ---------- the picture ---------- */
static const Color WHITE = {255, 255, 255, 0}, GOLD = {255, 214, 40, 0}, GREY = {128, 140, 156, 0}, CYAN = {110, 225, 255, 0}, RED = {255, 90, 80, 0};
static void text(f32 x, f32 y, const Color *c, f32 size, int align, const char *s) {
    fn_1_49410(); fn_1_494DC(5); fn_1_4955C(size, size); fn_1_495C8(align); fn_1_495FC(); fn_1_4954C(0.02f);
    fn_1_49514(c); fn_1_496FC(x, y); fn_1_4A0D8(s);
}
#define MX 320
#define MY 350
static void words(void) {
    static const char *const T[] = {"", "SAVED", "LOADED", "NOTHING SAVED YET", "NOT ENOUGH MEMORY", "CANNOT LOAD HERE"};
    text(MX - 34, MY, &WHITE, 0.7f, 10, "SAVE 1"); text(MX + 34, MY, slot[0] ? &GOLD : &GREY, 0.7f, 8, "LOAD 1");
    text(MX, MY - 42, &WHITE, 0.7f, 9, "SAVE 2"); text(MX, MY + 42, slot[1] ? &GOLD : &GREY, 0.7f, 9, "LOAD 2");
    if (noteFor > 0) { noteFor--; text(MX, MY - 78, note > LOADED ? &RED : &CYAN, 0.7f, 9, T[note]); }
}
static void rect(s32 x, s32 y, s32 w, s32 h, u32 c) { Color k; k.r = c >> 24; k.g = c >> 16; k.b = c >> 8; k.a = c; debug_draw_rect_fill(x, y, w, h, k); }
static void shapes(void) {
    debug_draw_begin(); fn_800728A8(1, 4, 5, 0);
    rect(MX - 130, MY - 60, 260, 120, 0x000614B4); rect(MX - 130, MY - 60, 260, 2, 0x5ADCFFFF); rect(MX - 130, MY + 58, 260, 2, 0x5ADCFFFF);
    if (noteFor > 0) rect(MX - 130, MY - 92, 260, 28, 0x000614B4);
    rect(MX - 9, MY - 27, 18, 54, 0xB4BCC8FF); rect(MX - 27, MY - 9, 54, 18, 0xB4BCC8FF); rect(MX - 7, MY - 7, 14, 14, 0x8A93A2FF);
    debug_draw_end();
}

/* ---------- the race ---------- */
#define FLAGS (*(u32 *)lbl_1_bss_3C30)
static s32 spin(s32 port) { /* is the button held that this player chose for the spin attack */
    const PadConfig *c; u32 f, m = pad_get_port_map(port); Pad *p = &lbl_1_bss_9F8[port];
    c = m == 4 ? &lbl_1_rodata_80 : &lbl_1_bss_AA0[port][m == 2 ? 1 : m == 3 ? 2 : 0]; f = c->stick[3];
    if (f >> 31) return 0;
    return (p->held.buttons & f & 0xF7F) || (p->held.analog & (f >> 12 & 0xFFF));
}
static void ticksKeep(void) { clock[0] = lbl_801A66A0; clock[1] = lbl_801A66A4; clock[2] = lbl_801A66A8; }
/* ---------- replays ---------- */
/* A replay of a run with a loaded state gets 32 bytes more behind its last button. The game never reads that far, so the file plays in every
   version of the game; here the viewer shows a small line of text. */
static const char STAMP[32] = "GX PRACTICE: SAVE STATES USED 1";
static s32 watching(void) { return *(s16 *)lbl_1_bss_960_ == 12; }
static void replayKeep(u8 *data, u32 size) { /* the game made a replay file: data has 0x8C000 bytes, cleared before */
    u32 i;
    if (dirty && size + 32 <= 0x8C000) { for (i = 0; i < 32; i++) data[size + i] = STAMP[i]; size += 32; stamps++; }
    fn_1_154CD0(data, size);
}
static void *replayTake(void *to, const void *from, u32 size) { /* a replay file goes to the viewer */
    const u32 *p = from, *s = (const u32 *)STAMP; u32 i, k;
    marked = 0;
    for (i = 0; i + 8 <= size / 4; i++) { for (k = 0; k < 8 && p[i + k] == s[k]; k++); if (k == 8) marked = 1; }
    return fn_80008BA8(to, from, size);
}
static void raceUpdate(void) {
    s32 scene = *(s16 *)lbl_1_bss_960_, phase = lbl_1_bss_3C2A, port = fn_1_86678(0) & 0xFF, hold, i;
    if (port < 4) lastPort = port; else port = lastPort; /* past the goal the machine drives itself */
    hold = port >= 0 && spin(port);
    shown = 0;
    if (marked && watching()) { text(612, 452, &WHITE, 0.45f, 10, "SAVE STATES USED"); }
    if (course != lbl_1_bss_3C30[6]) { course = lbl_1_bss_3C30[6]; slot[0] = slot[1] = 0; }
    if (!frozen) {
        s32 ok = hold && !before && (scene == GAME || scene == STORY) && (phase == 0x28 || phase == 0x29 || phase == 0x2B) && !(FLAGS & 0x802) && !lbl_1_bss_50F8 && lbl_1_bss_5104 == -1 && lbl_1_bss_50E8 == -1 && lbl_1_bss_53F4 == -1;
        before = hold;
        if (!ok) { fn_1_36B10(); return; }
        if (FLAGS & 0x800000) fn_1_F2EDC();
        fn_1_A0C68(); ticksKeep(); poolOpen(); frozen = 1; noteFor = 0;
    }
    lbl_801A66A0 = clock[0]; lbl_801A66A4 = clock[1]; lbl_801A66A8 = clock[2];
    shown = 1;
    if (hold) {
        u16 b = lbl_1_bss_9F8[port].pressed.buttons; s32 t = OSGetTick();
        i = b & LEFT ? 0 : b & UP ? 1 : b & RIGHT ? 2 : b & DOWN ? 3 : -1;
        if (i >= 0) {
            note = i > 1 ? load(i & 1) : phase > 0x29 ? GONE : save(i); noteFor = 60; ticksKeep(); lastTicks = OSGetTick() - t;
        }
        words();
    } else { /* let go: one more still frame, then on, as the game's own pause does it */
        frozen = 0; before = 0;
        if (FLAGS & 0x800000) fn_1_F2EFC();
        fn_1_A0D20();
    }
    lbl_1_bss_26B50 = 1;
}
static void raceDraw(void) {
    if (!shown) { fn_1_37AA8(); return; }
    lbl_1_bss_26B50 = 1; fn_1_37AA8(); lbl_1_bss_26B50 = 0; /* 0: the pads are read afresh for the next frame */
    if (frozen) shapes();
}
/* The starting signal's screens show a film. The game drops it from memory when the countdown is over, which would make states from the
   start useless later, so build.py takes that call out and the film goes when the race is left. */
static void raceExit(void) { filmDrop(); poolClose(); exits++; fn_1_37E98(); }
static void phaseExit(void) { /* from a race back to its start, or on to the next course: give the memory back before the game loads */
    s32 to = lbl_1_bss_50E8;
    if (to >= 0x24 && to <= 0x28) {
        filmDrop(); dirty = marked && watching();
        if (to < 0x28) poolClose();
    }
    lastTo = to; phaseOut[lbl_1_bss_3C2A - 0x28]();
}
static void raceInit(void) { inits++; dirty = marked && watching(); lastPort = -1; pool[0] = pool[1] = 0; slot[0] = slot[1] = 0; frozen = before = shown = 0; course = -1; fn_1_36330(); }

static void goalRecords(u32 player) { /* the goal of Time Attack: after a load the run beats nothing, so ranking, best lap, top speed and prizes stay as they are */
    u8 *s = lbl_1_bss_3C30, *res = s + 0xD4; u32 *time = (u32 *)(res + 0x24) + player, *lap = (u32 *)(res + 0x38) + player; u16 *speed = (u16 *)(res + 0x18) + player;
    u32 t = *time, l = *lap; u16 v = *speed;
    if (!dirty) { fn_1_31C3C(player); return; }
    *time = *lap = 0xFFFFFFFF; *speed = 0; fn_1_31C3C(player); *time = t; *lap = l; *speed = v;
    *(u32 *)(s + 0x1448) = l; *(u16 *)(s + 0x145C) = v; refused++; /* what the result shows of this run */
}
static void turn(void *in, u32 n, void *from, void *to) { /* in the function `in` (n instructions), turn the call of `from` to `to` */
    u32 *p = in, i;
    for (i = 0; i < n; i++) if (p[i] == (0x48000001 | ((u32)from - (u32)(p + i) & 0x3FFFFFC))) { p[i] = 0x48000001 | ((u32)to - (u32)(p + i) & 0x3FFFFFC); turned++; }
}
void _prolog(void) {
    Scene *s = &lbl_1_data_460[2]; s32 i;
    if (s->init == fn_1_36330) { s->init = raceInit; s->update = raceUpdate; s->draw = raceDraw; s->exit = raceExit;
        for (i = 0; i < 7; i++) { phaseOut[i] = lbl_1_data_5ABC[i + 4].exit; lbl_1_data_5ABC[i + 4].exit = phaseExit; } }
    /* story missions and replays run the race from fn_1_3F038 */
    turn(fn_1_3F038, 40, fn_1_36330, raceInit); turn(fn_1_3F038, 40, fn_1_36B10, raceUpdate); turn(fn_1_3F038, 40, fn_1_37AA8, raceDraw); turn(fn_1_3F038, 40, fn_1_37E98, raceExit);
    turn(fn_1_3B11C, 400, fn_1_31C3C, goalRecords);
    turn(fn_1_F3BC0, 600, fn_1_154CD0, replayKeep); turn(fn_1_154D84, 40, fn_80008BA8, replayTake);
    DCStoreRange(fn_1_F3BC0, 2400); ICInvalidateRange(fn_1_F3BC0, 2400); DCStoreRange(fn_1_154D84, 160); ICInvalidateRange(fn_1_154D84, 160);
    DCStoreRange(fn_1_3F038, 160); ICInvalidateRange(fn_1_3F038, 160); DCStoreRange(fn_1_3B11C, 1600); ICInvalidateRange(fn_1_3B11C, 1600);
    OSReport("GX PRACTICE %d\n", turned);
}
void _epilog(void) {}
void _unresolved(void) {}
