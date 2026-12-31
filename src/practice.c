/* GX Practice: press the spin attack button in a race, the game stands still, and the D-pad saves or loads one of two states. Press it
   again, or load a state and wait for the countdown, and the race goes on. "Practice Settings" is a line in the pause menu of Practice mode.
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
/* the settings; they last until the console is switched off */
s32 openFirst = 0, delay = 10 /* tenths of a second */, launch = -1 /* km/h, -1: as saved */, rate = 100 /* % */, noFace = 0, noMap = 0, size[4] = {100, 100, 100, 100} /* speed, energy, lap, times: %, 0: not shown */, unlocked = 1;
s32 panel, line, wait, ran, stills;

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
static f32 depth = 0.02f;
static void text(f32 x, f32 y, const Color *c, f32 size, int align, const char *s) {
    fn_1_49410(); fn_1_494DC(5); fn_1_4955C(size, size); fn_1_495C8(align); fn_1_495FC(); fn_1_4954C(depth);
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
static s32 held; /* the race clocks go back to `clock` before the next frame */
static void ticksKeep(void) { clock[0] = lbl_801A66A0; clock[1] = lbl_801A66A4; clock[2] = lbl_801A66A8; held = 1; }
static void ticksBack(void) { if (held) { lbl_801A66A0 = clock[0]; lbl_801A66A4 = clock[1]; lbl_801A66A8 = clock[2]; } }
static s32 practice(void) { return *(s16 *)lbl_1_bss_960_ == GAME && lbl_1_bss_3C30[5] == 3 && !(FLAGS & 0x800); }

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
/* ---------- the settings ---------- */
enum { START = 1 << 12, B_A = 1 << 8, B_B = 1 << 9, B_L = 1 << 6, B_R = 1 << 5, PRACTICE_ITEM = 10 /* "Status" of the pause menu, which the game never shows */ };
enum { MOVE = 0xA9011300, OK = 0xA9011100, BACK = 0xA9011000 };
static void unlockSet(s32 on);
static void words2(f32 x, f32 y, const Color *c, f32 size, int align, const char *s) { /* the font of the pause menu, which has small letters and a point */
    fn_1_49410(); fn_1_495FC(); fn_1_4954C(0.0006f); fn_1_495C8(align); fn_1_49590(0.4f); fn_1_495B0(0x80000000); fn_1_494DC(0x2A); fn_1_4955C(size, size);
    fn_1_49514(c); fn_1_496FC(x, y); fn_1_4A0D8(s);
}
static char *number(char *o, s32 n) { char d[8]; s32 k = 0; do d[k++] = '0' + n % 10; while (n /= 10); while (k) *o++ = d[--k]; return o; }
static char *put(char *o, const char *s) { while (*s) *o++ = *s++; *o = 0; return o; }
static s32 within(s32 v, s32 low, s32 high) { return v < low ? low : v > high ? high : v; }
enum { LINES = 11, WX = 320, WY = 46 };
static s32 settings(s32 port) { /* one frame of the menu; 1: back, 2: on with the race */
    static const char *const NAME[LINES] = {"Open This Menu First", "Countdown After Load", "Speed After Load", "Game Speed", "Portrait", "Minimap", "Speedometer", "Energy Meter", "Lap Counter", "Timers", "Unlock Everything"};
    static const char *const HELP[LINES] = {"Start opens this menu instead of the pause menu.", "Time to get ready after loading a state.", "The machine goes on at this speed after loading.",
        "Slow motion for the whole race.", "The pilot at the top left.", "The map of the course.", "Size on the screen. The smallest step hides it.", "Size on the screen. The smallest step hides it.", "Size on the screen. The smallest step hides it.", "Size on the screen. The smallest step hides it.", "Your memory card data stays as it is."};
    static const Color YELLOW = {255, 242, 0, 0};
    Pad *p = &lbl_1_bss_9F8[port]; u32 r = p->repeat.buttons | p->repeat.analog, b = p->pressed.buttons, n; s32 step = (r & RIGHT ? 1 : 0) - (r & LEFT ? 1 : 0), big = (r & B_R ? 1 : 0) - (r & B_L ? 1 : 0), i; char s[24], *o;
    if (r & (UP | DOWN)) { line = (line + (r & UP ? LINES - 1 : 1)) % LINES; sound_se_play_always(MOVE); }
    else if (step || big || b & B_A) {
        if (line == 0) openFirst = !openFirst;
        else if (line == 1) delay = within(delay + step + big * 10, 0, 100);
        else if (line == 2) launch = launch < 0 ? (step + big > 0 ? (big > 0 ? 100 : 0) : -1) : step + big < 0 && !launch ? -1 : within(launch + step * 10 + big * 100, 0, 5000);
        else if (line == 3) rate = within(rate + step * 5 + big * 25, 5, 100);
        else if (line == 4) noFace = !noFace;
        else if (line == 5) noMap = !noMap;
        else if (line < 10) {
            s32 *k = &size[line - 6], by = step * 10 + big * 50;
            if (by) *k = !*k ? (by > 0 ? 40 + by : 0) : *k + by < 50 ? (*k > 50 && big ? 50 : 0) : within(*k + by, 50, 200); else *k = *k ? 0 : 100;
        } else unlockSet(!unlocked);
        if (step || big || !line || line > 3) sound_se_play_always(MOVE);
    }
    for (i = 0; i < LINES; i++) {
        const Color *c = i == line ? &YELLOW : &WHITE; f32 y = WY + 72 + i * 23;
        o = s;
        if (i == 0 || i == 10) put(o, (i ? unlocked : openFirst) ? "On" : "Off");
        else if (i == 4 || i == 5 || i > 5 && !size[i - 6]) put(o, i == 4 && !noFace || i == 5 && !noMap ? "Shown" : "Hidden");
        else if (i > 5) put(number(o, size[i - 6]), " %");
        else if (i == 1) { if (delay) { o = number(o, delay / 10); *o++ = '.'; o = number(o, delay % 10); put(o, " s"); } else put(o, "Off"); }
        else if (i == 2) { if (launch >= 0) put(number(o, launch), " km/h"); else put(o, "As Saved"); }
        else put(number(o, rate), " %");
        words2(WX - 205, y, c, 0.7f, 8, NAME[i]); words2(WX + 205, y, c, 0.7f, 10, s);
    }
    depth = 0.0006f; text(WX, WY + 14, &WHITE, 1.0f, 9, "F-ZERO GX"); text(WX, WY + 34, &WHITE, 1.0f, 9, "[ PRACTICE ]"); depth = 0.02f;
    words2(WX, WY + 336, &CYAN, 0.6f, 9, HELP[line]);
    { static const char *const KEY[] = {"< >", "Change", "L  R", "Big Steps", "B", "Back", "Start", "Race"}; static const s16 AT[] = {-196, -158, -82, -44, 48, 66, 118, 164};
      for (i = 0; i < 8; i++) words2(WX + AT[i], WY + 360, i & 1 ? &WHITE : &GOLD, 0.55f, 8, KEY[i]); }
    { Packet w = lbl_1_rodata_26F8; w.x = WX; w.y = WY + 182; w.z = 0.0008f; w.flags = 10; w.image = 2; w.alpha = 1.0f; n = 480; fn_1_50A90(&w, 18, 45, n, 412); }
    if (b & START) { sound_se_play_always(BACK); return 2; }
    if (b & B_B) { sound_se_play_always(BACK); return 1; }
    return 0;
}

/* ---------- the race ---------- */
static s32 hush, quiet, credit, late;
static void countdown(void) { /* the time left, big, each figure in its own place so that nothing jumps about */
    s32 n = wait * 100 / 60, x = MX - 6; char s[2]; Color c = GOLD; f32 y = 190;
    s[1] = 0; if (n >= 1000) { s[0] = '0' + n / 1000; words2(x - 104, y, &c, 2.6f, 9, s); }
    s[0] = '0' + n / 100 % 10; words2(x - 50, y, &c, 2.6f, 9, s); words2(x - 14, y, &c, 2.6f, 9, ".");
    s[0] = '0' + n / 10 % 10; words2(x + 22, y, &c, 2.6f, 9, s); s[0] = '0' + n % 10; words2(x + 76, y, &c, 2.6f, 9, s);
}
static void speedSet(void) { /* the machine goes on where it was heading, or where it looks if it stood still, at the chosen speed */
    u8 *car = fn_1_86254(0); f32 *v, *m, want, now;
    if (launch < 0 || !practice() || lbl_1_bss_3C2A != 0x29 || !car) return;
    v = (f32 *)(car + 0x94); m = (f32 *)(car + 0x14C); want = launch * *(f32 *)(car + 8) / 216.0f; now = v[0] * v[0] + v[1] * v[1] + v[2] * v[2];
    if (now > 100.0f) { f32 r = now > 10000.0f ? now / 200.0f : 50.0f; s32 i; for (i = 0; i < 16; i++) r = (r + now / r) * 0.5f; r = want / r; v[0] *= r; v[1] *= r; v[2] *= r; }
    else { v[0] = -m[2] * want; v[1] = -m[6] * want; v[2] = -m[10] * want; }
    *(f32 *)(car + 0x17C) = launch;
}
static void run(s32 port) { /* one frame of the race as the game does it, or in slow motion now and then none */
    s32 phase = lbl_1_bss_3C2A, open = lbl_1_bss_5104, slow = rate < 100 && practice() && (phase == 0x28 || phase == 0x29) && open == -1 && !(FLAGS & 2) && !lbl_1_bss_50F8 && lbl_1_bss_50E8 == -1 && lbl_1_bss_53F4 == -1, i;
    hush = 0;
    if (slow) {
        for (i = 0; i < 4; i++) if (lbl_1_bss_9F8[i].pressed.buttons & START) late |= 1 << i;
        credit += rate;
        if (credit < 100) { if (!held) ticksKeep(); shown = 1; stills++; hush = credit + rate < 100; lbl_1_bss_26B50 = 1; return; }
        credit -= 100; hush = credit + rate < 100;
        for (i = 0; i < 4; i++) if (late >> i & 1) lbl_1_bss_9F8[i].pressed.buttons |= START;
    }
    late = 0; held = 0; ran++;
    if (quiet) { lbl_1_bss_A88[port].requests &= ~0x20; lbl_1_bss_CC0[port] &= ~0x20; } /* the press that ended the pause is no spin attack */
    if (open == PRACTICE_ITEM && !lbl_1_bss_25BF4 && practice() && lbl_1_bss_9F8[lbl_1_bss_3C20].pressed.buttons & B_A) { sound_se_play_always(OK); panel = 1; lbl_1_bss_25C44 = 0; lbl_1_bss_26B50 = 1; return; }
    fn_1_36B10();
    if (open == -1 && lbl_1_bss_5104 != -1) { /* the pause menu has just opened */
        hush = 0;
        if (practice() && FLAGS & 2 && lbl_1_bss_25BEA == 0) {
            lbl_1_bss_25BE6 |= 1 << PRACTICE_ITEM; lbl_1_bss_25C34 += 24; lbl_1_data_5B70 -= 10;
            if (openFirst) { panel = 1; line = 0; }
        }
    }
    if (hush && lbl_1_bss_26B50) hush = 0;
}
static void bar(void) { /* under the figures: how much of the wait is left */
    s32 all = delay * 6, w = all ? wait * 240 / all : 0;
    debug_draw_begin(); fn_800728A8(1, 4, 5, 0);
    rect(MX - 130, 148, 260, 84, 0x000614B4); rect(MX - 130, 148, 260, 2, 0x5ADCFFFF); rect(MX - 130, 230, 260, 2, 0x5ADCFFFF);
    rect(MX - 120, 216, 240, 6, 0x28303CFF); rect(MX - w / 2, 216, w, 6, 0xFFD628FF);
    debug_draw_end();
}
static void raceUpdate(void) {
    s32 scene = *(s16 *)lbl_1_bss_960_, phase = lbl_1_bss_3C2A, port = fn_1_86678(0) & 0xFF, hold, press, i, go = 0;
    if (port < 4) lastPort = port; else port = lastPort; /* past the goal the machine drives itself */
    hold = port >= 0 && spin(port); press = hold && !before; before = hold; if (!hold) quiet = 0;
    shown = 0; ticksBack();
    if (marked && watching()) { text(612, 452, &WHITE, 0.45f, 10, "SAVE STATES USED"); }
    if (course != lbl_1_bss_3C30[6]) { course = lbl_1_bss_3C30[6]; slot[0] = slot[1] = 0; }
    if (panel == 1) { /* over the pause menu */
        hush = 0; lbl_1_bss_25C44 = 0; lbl_1_bss_26B50 = 1; i = settings(lbl_1_bss_3C20);
        if (!i) return;
        panel = 0;
        if (i == 1) { lbl_1_bss_5104 = PRACTICE_ITEM; return; }
        lbl_1_bss_5104 = 0; lbl_1_bss_9F8[lbl_1_bss_3C20].pressed.buttons = B_A; fn_1_36B10(); return; /* "Continue" */
    }
    if (!frozen) {
        s32 ok = press && (scene == GAME || scene == STORY) && (phase == 0x28 || phase == 0x29 || phase == 0x2B) && !(FLAGS & 0x802) && !lbl_1_bss_50F8 && lbl_1_bss_5104 == -1 && lbl_1_bss_50E8 == -1 && lbl_1_bss_53F4 == -1;
        if (!ok) { run(port < 0 ? 0 : port); return; }
        if (FLAGS & 0x800000) fn_1_F2EDC();
        fn_1_A0C68(); if (!held) ticksKeep(); poolOpen(); frozen = 1; noteFor = wait = panel = hush = 0;
    } else if (panel == 2) {
        i = settings(port); if (i) panel = 0; if (i == 2) go = 1;
        press = 0;
    } else {
        u16 b = lbl_1_bss_9F8[port].pressed.buttons;
        i = b & LEFT ? 0 : b & UP ? 1 : b & RIGHT ? 2 : b & DOWN ? 3 : -1;
        if (press) { if (wait) wait = 0; else go = 1; quiet = 1; } /* during the countdown: stay here after all */
        else if (i >= 0) {
            s32 t = OSGetTick();
            wait = 0; note = i > 1 ? load(i & 1) : phase > 0x29 ? GONE : save(i); noteFor = 60; ticksKeep(); lastTicks = OSGetTick() - t;
            if (note == LOADED) { speedSet(); wait = delay * 6; credit = 0; if (!wait) go = 1; }
        } else if (b & START && !wait && practice()) { panel = 2; sound_se_play_always(OK); }
    }
    shown = 1;
    if (!go && !panel) { if (wait) { countdown(); if (!--wait) go = 1; } else words(); }
    if (go) { /* one more still frame, then on, as the game's own pause does it */
        frozen = 0;
        if (FLAGS & 0x800000) fn_1_F2EFC();
        fn_1_A0D20();
    }
    lbl_1_bss_26B50 = 1;
}
static void raceDraw(void) {
    if (!shown) {
        fn_1_37AA8();
        if (hush) { ticksKeep(); for (s32 i = 0; i < 3; i++) clock[i]++; lbl_1_bss_26B50 = 1; } /* the next frame stands still: the pads keep what they have for the one after */
        return;
    }
    lbl_1_bss_26B50 = 1; fn_1_37AA8(); lbl_1_bss_26B50 = hush; /* 0: the pads are read afresh for the next frame */
    if (frozen && !panel) { if (wait) bar(); else shapes(); }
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
static void raceInit(void) { inits++; dirty = marked && watching(); lastPort = -1; pool[0] = pool[1] = 0; slot[0] = slot[1] = 0; frozen = before = shown = panel = wait = held = hush = quiet = credit = late = 0; course = -1; fn_1_36330(); }

static void goalRecords(u32 player) { /* the goal of Time Attack: after a load the run beats nothing, so ranking, best lap, top speed and prizes stay as they are */
    u8 *s = lbl_1_bss_3C30, *res = s + 0xD4; u32 *time = (u32 *)(res + 0x24) + player, *lap = (u32 *)(res + 0x38) + player; u16 *speed = (u16 *)(res + 0x18) + player;
    u32 t = *time, l = *lap; u16 v = *speed;
    if (!dirty) { fn_1_31C3C(player); return; }
    *time = *lap = 0xFFFFFFFF; *speed = 0; fn_1_31C3C(player); *time = t; *lap = l; *speed = v;
    *(u32 *)(s + 0x1448) = l; *(u16 *)(s + 0x145C) = v; refused++; /* what the result shows of this run */
}
/* ---------- parts of the display, and everything unlocked ---------- */
/* The game asks a few small functions what the player owns. They say yes to everything; the player's own data, in memory and on the card, is
   never touched, and what the game gives away as a prize it still finds out by itself. */
static s32 hasMachine(s16 k) { return (u32)k < 41; }
static s32 hasPart(s16 k) { return (u32)k < 75; }
static s32 hasCup(u8 k) { return k < 6; }
static s32 yes(void) { return 1; }
static s32 hasMovie(s32 k) { return (u32)k < 41; }
static s32 hasGhost(void) { return 4; }
static s32 hasChapter(u8 hard, u8 k) {
    u32 own = *(u16 *)(lbl_1_bss_7F0C0 + 0x64 + hard * 0x30) & 0x8000 >> k, from = (u32)__builtin_return_address(0); const Module *m;
    for (m = *(const Module **)0x800030C8; m; m = m->next) if (m->id == 7 && m->sections > 6) {
        u32 at = m->section[1].at & ~3, size = m->section[1].size, *skip = (u32 *)(at + 0x9A0);
        if (from - at >= size) break;
        if (*skip == 0x40820014) { *skip = 0x48000014; DCStoreRange(skip, 4); ICInvalidateRange(skip, 4); } /* the one place where story mode looks by itself */
        if (from == at + 0x4D4 || from == at + 0x189C || from == at + 0x29A4) return own; /* does something have to be saved; is it new */
    }
    return own ? own : hard < 3 && k < 10 ? 0x8000 >> k : 0;
}
static void faceDraw(const void *at, u32 n, s32 race) { if (!noFace || !practice()) fn_1_C8294(at, n, race); }
static void mapDraw(void) { if (!noMap || !practice()) fn_1_79654(); }
/* Speed, energy, lap and times: the game puts them into its list of flat pictures; what a part has added is then made bigger or smaller
   towards its corner of the screen, or taken out again. */
static u32 listFrom; static u8 busy[64];
static void partBegin(void) { s32 i; listFrom = lbl_1_bss_646D2; for (i = 0; i < 64; i++) busy[i] = lbl_1_bss_4C688[i].active; }
static void resize(Packet *p, f32 k, f32 x, f32 y, f32 dx, f32 dy) { p->x = x + dx + (p->x - x) * k; p->y = y + dy + (p->y - y) * k; p->scale_x *= k; p->scale_y *= k; }
static void partEnd(s32 which, f32 x, f32 y, f32 dx, f32 dy) {
    s32 i, percent = practice() ? size[which] : 100; f32 k = percent * 0.01f;
    if (percent == 100 && dx == 0.0f && dy == 0.0f) return;
    if (!percent) { lbl_1_bss_646D2 = listFrom; for (i = 0; i < 64; i++) if (!busy[i]) lbl_1_bss_4C688[i].active = 0; return; }
    for (i = listFrom; i < lbl_1_bss_646D2; i++) resize(&lbl_1_data_1C504[i], k, x, y, dx, dy);
    for (i = 0; i < 64; i++) if (!busy[i] && lbl_1_bss_4C688[i].active) resize(&lbl_1_bss_4C688[i].p, k, x, y, dx, dy);
}
static f32 grown(f32 by) { return practice() && size[1] > 100 ? (size[1] - 100) * 0.01f * by : 0.0f; } /* a bigger energy meter pushes its neighbours away */
static void speedDraw(s32 a) { partBegin(); fn_1_CADC4(a); partEnd(0, 616, 452, 0, 0); }
static void energyDraw(s32 a) { partBegin(); fn_1_C8DC0(a); partEnd(1, 616, 20, 0, 0); }
static void lapDraw(s32 a, s32 b, s32 c, s32 d) {
    f32 dx = -grown(136), by = -34 - (size[3] - 100) * 1.76f;
    if (practice() && size[2] > 110 && size[3] && by < dx) dx = by; /* big enough to reach down to the times: beside them */
    partBegin(); fn_1_CC280(a, b, c, d); partEnd(2, 466, 20, dx, 0);
}
#define TIMES(call) { partBegin(); call; partEnd(3, 616, 64, 0, grown(42)); }
static void timeDraw(s32 a, s32 b, s32 c, s32 d, s32 f) TIMES(fn_1_CBC24(a, b, c, d, f))
static void lapTimeDraw(s32 a, s32 b, s32 c) TIMES(fn_1_CB424(a, b, c))
static void lapTimesDraw(s32 a, s32 b) TIMES(fn_1_CB028(a, b))
static void starsDraw(s32 a, s32 b, s32 c) { if (size[3]) TIMES(fn_1_CAB38(a, b, c)) else fn_1_CAB38(a, b, c); } /* rivals thrown off the track, under the times */
static u32 masterWon(void) { return lbl_1_bss_84420[2] & 1; }
static u32 diamondWon(void) { return lbl_1_bss_84420[1] & 1; }
static void unlockSet(s32 on) {
    static void *const ASK[][2] = {{fn_1_F7BE4, hasMachine}, {fn_1_F809C, hasPart}, {fn_1_F89E4, hasCup}, {fn_1_F8CF0, yes}, {fn_1_F9CA0, hasChapter}, {fn_1_F9FEC, yes},
        {fn_1_FA070, yes}, {fn_1_FA0BC, yes}, {fn_1_FA69C, hasMovie}, {fn_1_F21B8, hasGhost}};
    static u32 was[N(ASK)]; u32 i;
    for (i = 0; i < N(ASK); i++) {
        u32 *p = ASK[i][0]; if (!was[i]) was[i] = *p;
        *p = on ? 0x48000000 | ((u32)ASK[i][1] - (u32)p & 0x3FFFFFC) : was[i]; DCStoreRange(p, 4); ICInvalidateRange(p, 4);
    }
    unlocked = on;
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
    turn(fn_1_4017C, 42, fn_1_FA070, masterWon); turn(fn_1_40224, 32, fn_1_F9FEC, diamondWon); DCStoreRange(fn_1_4017C, 0x128); ICInvalidateRange(fn_1_4017C, 0x128);
    turn(fn_1_C6F8C, 166, fn_1_C8294, faceDraw); DCStoreRange(fn_1_C6F8C, 0x298); ICInvalidateRange(fn_1_C6F8C, 0x298);
    { static void *const OWN[][2] = {{fn_1_CADC4, speedDraw}, {fn_1_C8DC0, energyDraw}, {fn_1_CC280, lapDraw}, {fn_1_CBC24, timeDraw}, {fn_1_CB424, lapTimeDraw}, {fn_1_CB028, lapTimesDraw}, {fn_1_CAB38, starsDraw}};
      for (i = 0; i < N(OWN); i++) turn(fn_1_C72D4, 86, OWN[i][0], OWN[i][1]); DCStoreRange(fn_1_C72D4, 0x158); ICInvalidateRange(fn_1_C72D4, 0x158); }
    { u8 *loop = (u8 *)fn_1_634 - 0x200; turn(loop, 128, fn_1_79654, mapDraw); DCStoreRange(loop, 0x200); ICInvalidateRange(loop, 0x200); } /* the main loop */
    lbl_1_data_5ED0[PRACTICE_ITEM] = "Practice Settings"; unlockSet(1);
    OSReport("GX PRACTICE %d\n", turned);
}
void _epilog(void) {}
void _unresolved(void) {}
