/* GX Practice: press the spin attack button in a race, the game stands still, and the D-pad saves or loads one of two states. Press it
   again, or load a state and wait for the countdown, and the race goes on. "Practice Settings" is a line in the pause menu of Practice mode.
   A state is the race program's own memory plus all small blocks of its heaps, packed. Sound, pads, loading and the memory card stay out of it.
   All states lie in the console's sound memory: the game keeps a store of files there, which is made 3 MB smaller at the start. */
#include "game.h"
#define N(a) (sizeof(a) / sizeof(*(a)))

/* ---------- memory ---------- */
typedef struct Cell { struct Cell *prev, *next; u32 size, pad[5]; } Cell;
typedef struct { s32 size; Cell *free, *used; } Heap;
typedef struct { u8 *at; u32 size; } Part;
enum { PARTS = 700, BIGS = 160, SMALL = 0x10200, RESERVE = 0x20000, TABLE = 4096, MOST = 0x80000, CHUNK = 0x10000, ROOM = 0xC24000, ROOMS = 0xF24000, FAVS = 12, BLOBS = 34 };
typedef struct { u32 size, parts, bigs; Part part[PARTS], big[BIGS]; u8 data[4]; } State;

static u32 *table;
/* One packed state in the sound memory. `lo` is where it lay while it was made: that place was free then, so it can be unpacked from there. */
/* machines built from parts (car 50, the parts in the player's record): numbers of body, cockpit and booster in one, as the game does it for their names */
#define MIX(b, c, o) ((b) << 10 | ((c) - 25) << 5 | ((o) - 50))
static u32 partsNow(void) { const CarPart *q = lbl_1_bss_5480[0].part; return MIX(q[0].id, q[1].id, q[2].id); }
typedef struct { u32 at, size, sum, seed, mark; s32 born; State *lo; s16 kmh; u8 course, car, energy, racers; u16 parts; u8 ghost /* the one that ran in that race */, pad; } Blob;
Blob blob[BLOBS]; s32 slot[2], rew[3], fav[FAVS] /* numbers of blobs, + 1 */; s32 course = -1, frozen, note, noteFor, lastTicks, lastSize, lastRaw, lastParts, saves, loads, shown, inits, exits, films, lost, lastTo, turned, dirty, refused, marked, stamps;
static u32 clock[3]; static u8 before;
s32 ghost, tape, back /* numbers of blobs: the ghost chosen, a replay to be played, what the selection screens chose */; extern s32 racing; static s32 ghostFixed(const void *);
/* the settings; they last until the console is switched off */
s32 openFirst = 0, delay = 10 /* tenths of a second */, launch = -1 /* km/h, -1: as saved */, charge = 0 /* energy after a load in %, 0: as saved */, rate = 100 /* % */, unlocked = 1;
s32 panel, line, page, item, wait, ran, stills, newCar = -1, newCourse = -1, newPaint = -1 /* chosen in the menu, -1: as it is */, again, anews, train, moving /* the display part that is being moved, + 1 */;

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
    {lbl_1_data_3C1E4, lbl_1_data_3C1E4 + 4}, {lbl_1_data_3D230, lbl_1_data_3D230 + 4}, {lbl_1_data_3D544, lbl_1_data_3D544 + 0xC}, {(u8 *)lbl_1_data_3E52C, (u8 *)lbl_1_data_3E52C + 16} /* what the ghosts do */,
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
    s->parts = s->bigs = 0; add(s, lbl_1_bss_5480, sizeof(MachineRecord)); add(s, &lbl_1_bss_8B3A0, sizeof(Choice)); /* first and once more: what a new race with this state needs before the rest */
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
                || p == lbl_1_bss_85280 || p == lbl_1_bss_85284 || p == lbl_1_data_3F284[0] || p == lbl_1_data_3F284[1] || ghostFixed(p); /* that thread's memory */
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
static void (*phaseOut[7])(void); static s32 lastPort;
static void filmDrop(void) { if (lbl_1_data_3F284[0] && lbl_1_bss_25E80 == -1) { fn_1_105724(); films++; } }
/* To pack and unpack, the end of the largest free piece of the heaps is used, without taking it: the game gives memory out from the other end. */
static s32 isFree(const void *lo, u32 n) {
    Heap *h = lbl_801A6744; s32 i; Cell *c;
    for (i = 1; i < 4; i++) if (h[i].size >= 0) for (c = h[i].free; c; c = c->next) if ((u8 *)lo >= (u8 *)(c + 1) && (u8 *)lo + n <= (u8 *)c + c->size) return 1;
    return 0;
}
static u8 *largest(u32 *size) {
    Heap *h = lbl_801A6744; s32 i; Cell *c; u8 *end = 0; *size = 0;
    for (i = 1; i < 4; i++) if (h[i].size >= 0) for (c = h[i].free; c; c = c->next) if (c->size > *size) { *size = c->size; end = (u8 *)c + c->size; }
    return (u8 *)((u32)end & ~31);
}
static ARQRequest request; static volatile s32 carrying;
static void carried(u32 r) { carrying = 0; }
static void carry(s32 out, void *main, u32 at, u32 n) { /* between main and sound memory; 0: into the sound memory */
    u32 k; n = (n + 31) & ~31; if (out) DCInvalidateRange(main, n); else DCFlushRange(main, n);
    for (; n; n -= k, main = (u8 *)main + k, at += k) { k = n < CHUNK ? n : CHUNK; carrying = 1; ARQPostRequest(&request, 0, out, 1, out ? at : (u32)main, out ? (u32)main : at, k, carried); while (carrying); }
}
static u32 sumOf(const void *at, u32 n) { const u32 *p = at; u32 x = 0; for (n = (n + 3) / 4; n; n--) x = (x << 1 | x >> 31) + *p++; return x; }
static struct { State *s; u8 *raw, *w, *end; s32 stage /* 1 packing, 2 sending */, to; u32 part, done, sent; } job;
u32 raceSeed; s32 ages;
static s32 held1(s32 i) { s32 k; if (job.to == i || ghost == i || racing == i || tape == i || back == i) return 1; for (k = 0; k < 2; k++) if (slot[k] == i) return 1; for (k = 0; k < 3; k++) if (rew[k] == i) return 1; for (k = 0; k < FAVS; k++) if (fav[k] == i) return 1; return 0; }
static s32 used(s32 i) { s32 k; if (held1(i)) return 1; for (k = 1; k <= BLOBS; k++) if (blob[k - 1].ghost == i && held1(k)) return 1; return 0; }
static s32 place(u32 size) { /* room for a state in the sound memory; the oldest rewind states give way */
    s32 i, k, n; u32 at;
    size = (size + 31) & ~31;
    for (;;) {
        for (n = 1; n <= BLOBS && used(n); n++);
        if (n <= BLOBS) for (i = 0; i <= BLOBS; i++) {
            if (i && !used(i)) continue;
            at = i ? blob[i - 1].at + blob[i - 1].size : ROOM;
            if (at + size > ROOMS) continue;
            for (k = 1; k <= BLOBS; k++) if (used(k) && at < blob[k - 1].at + blob[k - 1].size && blob[k - 1].at < at + size) break;
            if (k > BLOBS) { blob[n - 1].at = at; blob[n - 1].size = size; blob[n - 1].ghost = 0; return n; }
        }
        for (i = 2; i >= 0 && !rew[i]; i--);
        if (i < 0) return 0;
        rew[i] = 0;
    }
}
static void copy(const u32 *s, u32 *o, u32 n) { for (; n >= 32; n -= 32, s += 8, o += 8) { u32 a = s[0], b = s[1], c = s[2], d = s[3]; o[0] = a; o[1] = b; o[2] = c; o[3] = d; a = s[4]; b = s[5]; c = s[6]; d = s[7]; o[4] = a; o[5] = b; o[6] = c; o[7] = d; } for (; n; n -= 4) *o++ = *s++; }
static void jobDrop(void) { job.stage = job.to = 0; }
static s32 jobStart(s32 raw) { /* raw: first a plain copy of everything in one go, which is quick, to be packed over the next frames */
    u32 most, all = 0, i, room; u8 *end = largest(&most), *lo;
    jobDrop(); room = most - 64 < MOST ? most - 64 : MOST; if (most < 0x30000) return NO_ROOM;
    lo = (u8 *)((u32)(end - room) & ~31); table = (u32 *)lo; job.s = (State *)(lo + TABLE * 4); job.end = end - 32; job.w = job.s->data; job.raw = 0; job.part = job.done = job.sent = 0;
    if (!collect(job.s)) return NO_ROOM;
    for (i = 0; i < job.s->parts; i++) all += job.s->part[i].size;
    lastRaw = all;
    if (raw) {
        u8 *r = lo - all; if (most < room + all + RESERVE + 64) return NO_ROOM;
        job.raw = r; for (i = 0; i < job.s->parts; i++) { copy((u32 *)job.s->part[i].at, (u32 *)r, job.s->part[i].size); r += job.s->part[i].size; }
    }
    job.stage = 1; return SAVED;
}
static s32 jobStep(s32 much) { /* 0: goes on, else the number of the finished state, or -1 */
    State *s = job.s;
    u8 *lo = job.raw && job.stage == 1 ? job.raw : (u8 *)s - TABLE * 4;
    if (!isFree(lo, job.end - lo)) { jobDrop(); return -1; } /* the game took the memory after all */
    while (job.stage == 1 && much > 0) {
        const Part *p = &s->part[job.part]; u32 n = p->size - job.done; if (n > CHUNK) n = CHUNK;
        job.w = squeeze(job.raw ? job.raw : p->at + job.done, n, job.w, job.end); if (!job.w) { jobDrop(); return -1; }
        if (job.raw) job.raw += n;
        much -= n; job.done += n;
        if (job.done == p->size) { job.done = 0; if (++job.part == s->parts) {
            Blob *b; s->size = job.w - (u8 *)s; job.to = place(s->size); if (!job.to) { jobDrop(); return -1; }
            b = &blob[job.to - 1]; b->lo = s; b->seed = raceSeed; b->course = lbl_1_bss_3C30[6]; b->racers = lbl_1_bss_3C30[9]; b->car = lbl_1_bss_2625C[0]; b->parts = partsNow(); b->ghost = racing; b->sum = sumOf(s, s->size); lastSize = s->size; lastParts = s->parts; job.stage = 2;
        } }
    }
    if (job.stage == 2 && much > 0) {
        Blob *b = &blob[job.to - 1]; u32 n = b->size - job.sent; if (much < 0x1000000 && n > CHUNK) n = CHUNK;
        carry(0, (u8 *)s + job.sent, b->at + job.sent, n); job.sent += n;
        if (job.sent == b->size) { s32 k = job.to; job.stage = 0; return k; }
    }
    return 0;
}
static Blob next; /* what is known when a state is begun, for the menu */
static void note1(void) { const u8 *c = fn_1_86254(0); next.born = ran; next.mark = sumOf(lbl_1_bss_5480, sizeof(MachineRecord)); next.kmh = c ? *(const f32 *)(c + 0x17C) : 0; next.energy = c && *(const f32 *)(c + 0x184) > 0 ? *(const f32 *)(c + 0x184) + 0.5f : 0; }
static void note2(s32 k) { Blob *b = &blob[k - 1]; b->born = next.born; b->mark = next.mark; b->kmh = next.kmh; b->energy = next.energy; }
static void rewindIn(s32 k) { note2(k); rew[2] = rew[1]; rew[1] = rew[0]; rew[0] = k; job.to = 0; }
static void jobEnd(void) { s32 k; if (job.stage && (k = jobStep(0x7FFFFFFF)) > 0) rewindIn(k); jobDrop(); }
static s32 sought; /* 1: the shapes of this course have been looked through */
static void statesDrop(void) { jobDrop(); sought = 0; slot[0] = slot[1] = rew[0] = rew[1] = rew[2] = ages = 0; } /* the favorites stay */
static s32 save(s32 k) {
    s32 n; slot[k] = 0; note1(); n = jobStart(0); if (n != SAVED) return n;
    n = jobStep(0x7FFFFFFF); if (n <= 0) { jobDrop(); return NO_ROOM; }
    note2(n); slot[k] = n; job.to = 0; saves++; return SAVED;
}
static State *fetch(s32 k) { /* a state back from the sound memory, 0 if it cannot be */
    const Blob *b = &blob[k - 1]; if (!isFree(b->lo, b->size)) return 0;
    carry(1, b->lo, b->at, b->size); return b->lo->size <= b->size && sumOf(b->lo, b->lo->size) == b->sum ? b->lo : 0;
}
static const u8 *unpack(const Part *p, const u8 *r) { u32 k, n; for (k = 0; k < p->size; k += n) { n = p->size - k < CHUNK ? p->size - k : CHUNK; r = spread(r, p->at + k, n); } DCFlushRange(p->at, p->size); return r; }
/* Until the picture before is drawn, at most a second. Not GXDrawDone: the game fills one queue while the chip reads the other, so that may wait for ever. */
static void drawn(void) { s32 t = OSGetTick(); while (!lbl_801A6CB4 && OSGetTick() - t < 40500000); }
static s32 load(s32 k) {
    State *s; const u8 *r; u32 i;
    if (!k) return EMPTY;
    jobDrop(); s = fetch(k); if (!s || !fits(s)) return GONE;
    drawn(); r = s->data;
    for (i = 0; i < s->parts; i++) r = unpack(&s->part[i], r);
    GXInvalidateVtxCache(); loads++; dirty = 1; return LOADED;
}

/* ---------- the picture ---------- */
static const Color WHITE = {255, 255, 255, 0}, GOLD = {255, 214, 40, 0}, GREY = {128, 140, 156, 0}, CYAN = {110, 225, 255, 0}, RED = {255, 90, 80, 0};
static f32 depth = 0.02f;
/* Wide screen: the picture of 640 is stretched by 4/3. The game squeezes a flat picture to 3/4 towards a line of the screen when its flag is set
   (fn_1_4F734); ours go towards the left or right edge or the middle, so that they look as on a 4:3 screen and keep their distance from there. */
static s32 wide(void) { u32 k = fn_1_A6F1C(); return k == 1 || k == 2; }
static f32 narrow(f32 x, f32 to) { return wide() ? to + (x - to) * 0.75f : x; }
static void lean(Packet *p, f32 to) { p->flags |= 0x8000000; *(f32 *)&p->rest[0] = to; }
static void leanFrom(u32 from, f32 to) { for (; from < lbl_1_bss_646D2; from++) lean(&lbl_1_data_1C504[from], to); }
static void text(f32 x, f32 y, const Color *c, f32 size, int align, const char *s) {
    u32 from = lbl_1_bss_646D2;
    fn_1_49410(); fn_1_494DC(5); fn_1_4955C(size, size); fn_1_495C8(align); fn_1_495FC(); fn_1_4954C(depth);
    fn_1_49514(c); fn_1_496FC(x, y); fn_1_4A0D8(s); leanFrom(from, 320);
}
static s32 practice(void), watching(void), viewing(void); extern s32 rewinds; static s32 rewindNext(void);
static void words2(f32 x, f32 y, const Color *c, f32 size, int align, const char *s);
static char *number(char *o, s32 n), *put(char *o, const char *s);
#define MX 320
#define MY 326
static void words(void) {
    static const char *const T[] = {"", "SAVED", "LOADED", "NOTHING SAVED YET", "NOT ENOUGH MEMORY", "CANNOT LOAD HERE"};
    s32 i; char s[24]; text(MX - 34, MY, &WHITE, 0.7f, 10, "SAVE 1"); text(MX + 34, MY, slot[0] ? &GOLD : &GREY, 0.7f, 8, "LOAD 1");
    text(MX - 114, MY + 70, &CYAN, 0.7f, 8, "L"); text(MX - 94, MY + 70, &WHITE, 0.7f, 8, "SAVE 2"); text(MX + 114, MY + 70, &CYAN, 0.7f, 10, "R"); text(MX + 94, MY + 70, slot[1] ? &GOLD : &GREY, 0.7f, 10, "LOAD 2");
    if (practice()) { text(MX, MY - 42, rate < 100 ? &WHITE : &GREY, 0.7f, 9, "FASTER"); text(MX, MY + 42, rate > 5 ? &WHITE : &GREY, 0.7f, 9, "SLOWER"); }
    if (rewinds) { i = rewindNext(); if (i) put(number(put(s, "REWIND "), (ran - blob[rew[i - 1] - 1].born + 30) / 60), " SEC"); else put(s, "REWIND"); text(MX - 114, MY + 93, &CYAN, 0.7f, 8, "C LEFT"); text(MX + 114, MY + 93, i ? &GOLD : &GREY, 0.7f, 10, s); }
    if (noteFor > 0) { noteFor--; text(MX, MY - 72, note > LOADED ? &RED : &CYAN, 0.7f, 9, T[note]); }
    else if (practice()) { put(number(put(s, "Game Speed   "), rate), " %"); words2(MX, MY - 72, &GOLD, 0.7f, 9, s); }
    else text(MX, MY - 72, &GOLD, 0.7f, 9, "PAUSE");
}
static void rects(void) { debug_draw_begin(); fn_800728A8(1, 4, 5, 0); fn_80072864(0); fn_80072AB0(0, 0, 0); fn_80072B28(1); } /* the rest of what a thing on the course may have left behind: faces turned away hidden, ... */
static void rectAt(s32 x, s32 y, s32 w, s32 h, u32 c) { Color k; k.r = c >> 24; k.g = c >> 16; k.b = c >> 8; k.a = c; debug_draw_rect_fill(x, y, w, h, k); }
static void rect(s32 x, s32 y, s32 w, s32 h, u32 c) { s32 a = narrow(x, 320) + 0.5f; rectAt(a, y, (s32)(narrow(x + w, 320) + 0.5f) - a, h, c); }
static void shapes(void) {
    rects();
    rect(MX - 130, MY - 90, 260, 201, 0x000614B4); rect(MX - 130, MY - 90, 260, 2, 0x5ADCFFFF); rect(MX - 130, MY + 109, 260, 2, 0x5ADCFFFF);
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
static s32 practice(void) { return *(s16 *)lbl_1_bss_960_ == GAME && lbl_1_bss_8B3A0.mode == 3 && !(FLAGS & 0x800); }

/* ---------- replays ---------- */
/* The replay viewer shows our display too. The game leaves the display's pictures (set 0x94, 1.1 MB) out of memory there: they are fetched when the
   race is built and there is room (else only our own parts show). What was pressed comes out of the replay: `taken`. */
enum { HUD = 0x94, HUDROOM = 0x150000, HUDWORD = 0xDFFB8004 /* as in a Practice race */ };
s32 away /* hidden with Y */, hudHere; static s32 hintFor; static PadControl taken;
/* A replay of a run with a loaded state gets 32 bytes more behind its last button. The game never reads that far, so the file plays in every
   version of the game; here the viewer shows a small line of text. */
static const char STAMP[32] = "GX PRACTICE: SAVE STATES USED 1";
static s32 watching(void) { return *(s16 *)lbl_1_bss_960_ == 12; }
enum { WATCH = 5 }; /* `learn`: a replay of the list in the settings is only watched, then back to Practice */
extern s32 learn; static s32 viewing(void) { return watching() && (!learn || learn == WATCH); }
static s32 display(void) { return practice() || viewing() && !away; }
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
    u32 from = lbl_1_bss_646D2;
    fn_1_49410(); fn_1_495FC(); fn_1_4954C(0.0006f); fn_1_495C8(align); fn_1_49590(0.4f); fn_1_495B0(0x80000000); fn_1_494DC(0x2A); fn_1_4955C(size, size);
    fn_1_49514(c); fn_1_496FC(x, y); fn_1_4A0D8(s); leanFrom(from, 320);
}
static char *number(char *o, s32 n) { char d[8]; s32 k = 0; do d[k++] = '0' + n % 10; while (n /= 10); while (k) *o++ = d[--k]; return o; }
static char *put(char *o, const char *s) { while (*s) *o++ = *s++; *o = 0; return o; }
static s32 within(s32 v, s32 low, s32 high) { return v < low ? low : v > high ? high : v; }
enum { WX = 320, WY = 46 };
enum { FIRST, DELAY, LAUNCH, RATE, UNLOCK, TRACK, MACHINE, ENERGY, CHARGE, EARLY, ENDLESS, TRAIN, LEAD, DISPLAY, FAVORITES, REWIND, SOLIDS, HITBOX, COLOR, BALL, MUSIC, GHOSTS, TRAIL, WIDTH, CLEAR, STAYS, LAYOUT, PIECES, KEEP = 64, FAV = 66 };
/* the parts of the display: the game's own, then ours. Size in %, 0: not shown; moved by x, y from the usual place */
enum { P_SPEED, P_METER, P_LAP, P_TIME, P_PLACE, P_FACE, P_MAP, O_TRIGGER, O_STICK, O_BUTTON, O_GRIP, O_BOOST, O_224, O_ENERGY, O_CHECK, O_YAW, O_PACE, O_SPOT, O_TIMING, NPARTS };
typedef struct { s16 size, x, y; } Piece;
static const struct { const char *name; s16 x, y; Piece p; } PART[NPARTS] = { /* x, y: the corner it grows from; then the user's layout */
    {"Speedometer", 616, 452, {120, 8, -8}}, {"Energy Meter", 616, 20, {110, 20, -15}}, {"Lap Counter", 410, 20, {0, 0, 0}}, {"Timers", 616, 64, {0, -110, 0}}, {"Position", 320, 20, {0, 0, 0}}, {"Portrait", 24, 24, {0, 110, 0}}, {"Minimap", 632, 408, {0, 0, 0}},
    {"L and R Triggers", 13, 6, {100, 0, 0}}, {"Control Stick", 18, 46, {100, 0, 0}}, {"Buttons", 16, 152, {100, 0, 0}}, {"Grip and Ground", 15, 420, {100, 0, 0}}, {"Boost Info", 511, 50, {100, 0, 0}}, {"Speed 224", 475, 452, {100, 0, 0}},
    {"Exact Energy", 511, 134, {0, 0, 0}}, {"Checkpoints", 15, 232, {0, 0, 0}}, {"Yaw", 15, 268, {0, 0, 0}}, {"Exact Speeds", 15, 304, {0, 0, 0}}, {"Coordinates", 15, 356, {0, 0, 0}}, {"Boost Timing", 200, 432, {100, 0, 0}}};
static const s16 EDGE[NPARTS] = {640, 640, 320, 640, 320, 0, 640, 0, 0, 0, 0, 640, 640, 640, 0, 0, 0, 0, 320}; /* the side of the screen each belongs to */
Piece part[NPARTS]; s32 layout;
static void layoutSet(s32 k) { s32 i; layout = k; for (i = 0; i < NPARTS; i++) { part[i] = PART[i].p; if (k) { part[i].size = i < O_TRIGGER || i == O_TIMING ? 100 : 0; part[i].x = part[i].y = 0; } } }
static const u8 MAIN[] = {TRACK, MACHINE, COLOR, ENERGY, CHARGE, LAUNCH, DELAY, RATE, EARLY, ENDLESS, FAVORITES, REWIND, GHOSTS, TRAIL, WIDTH, CLEAR, STAYS, MUSIC, DISPLAY, SOLIDS, HITBOX, BALL, TRAIN, LEAD, UNLOCK, FIRST}; enum { MROWS = 26, SHOWN = 11 };
static s32 rowItem(s32 i) { return page == 2 ? KEEP + i : page ? LAYOUT + i : MAIN[i]; }
static s32 favorites(void) { s32 n = 0; while (n < FAVS && fav[n]) n++; return n; }
static s32 rowsOf(void) { return page == 2 ? 2 + favorites() : page ? NPARTS + 1 : MROWS; }
s32 solids, hitbox, ball /* outlines: 0 or how opaque in %: what is solid (red), the machine against rails and road (green), against solid things (yellow) */, rewinds = 1, pend /* the favorite that waits for its race */, pendFor; static s32 backTo, removing;
static const u8 CUPS[] = {1, 16, 26, 8, 5, 14, 7, 11, 13, 3, 15, 10, 29, 9, 27, 24, 25, 17, 21, 28, 31, 32, 33, 34, 35, 36}; /* the courses as the cups have them */
s32 early = 1, endless, lead = 40 /* frames of the boost that the meter shows */;
static f32 *energy(void) { u8 *car = fn_1_86254(0); f32 *e = car ? (f32 *)(car + 0x184) : 0; return e && lbl_1_bss_3C2A >= 0x28 && lbl_1_bss_3C2A <= 0x29 && *e > 0.0f ? e : 0; }
static s32 percent(s32 v, s32 step) { v = (step > 0 ? v / 5 : (v + 4) / 5) * 5 + step * 5; return within(v, 1, 100); }
static void settingsOpen(s32 how) { panel = how; line = page = moving = 0; newCar = newCourse = newPaint = -1; }
static void window(s32 y, s32 h) { u32 from = lbl_1_bss_646D2; Packet w = lbl_1_rodata_26F8; w.x = WX; w.y = y; w.z = 0.0008f; w.flags = 10; w.image = 2; w.alpha = 1.0f; fn_1_50A90(&w, 18, 45, 480, h); leanFrom(from, 320); }
static void keys(s32 y, const char *const *k, const s16 *at, s32 n) { s32 i; for (i = 0; i < n; i++) words2(WX + at[i], y, i & 1 ? &WHITE : &GOLD, 0.55f, 8, k[i]); }
static char *whole(char *o, s32 n) { if (n < 0) { *o++ = '-'; n = -n; } return number(o, n); }
static s32 byStick; static f32 restX, restY;
static s32 cStick(s32 port, s32 *x, s32 *y) { /* how far the C stick pushes in this frame: slow and exact near the middle, quick at the end */
    const PadAxes *a = &lbl_1_bss_A48[port].held; f32 h = a->cx / 59.0f, v = a->cy / -59.0f; /* not lbl_1_bss_BF0: under the pause menu that is rubbish */
    if (h * h + v * v < 0.01f) { *x = *y = 0; restX = restY = 0; return 0; }
    restX += h * (h < 0 ? -h : h) * 7; restY += v * (v < 0 ? -v : v) * 7; *x = restX; *y = restY; restX -= *x; restY -= *y; return 1;
}
static s32 mover(Pad *p, s32 port) { /* the menu is away: the C stick or the D-pad pushes one part of the display about. 1: done */
    static s32 since; s32 cx, cy, low, high, top; Piece *q = &part[moving - 1]; u32 b = p->pressed.buttons, h = p->held.buttons | p->held.analog & 15, r = p->repeat.buttons; s32 n, i = moving - 1; char s[40], *o;
    if (cStick(port, &cx, &cy)) { if (byStick) byStick = 40; } else if (byStick && !(h & 15) && !--byStick) return 1;
    since = h & 15 ? since + 1 : 0; n = since == 1 ? 1 : since < 14 ? 0 : since < 50 ? 2 : 5;
    low = wide() ? -EDGE[i] / 3 : 0; high = wide() ? 853 - EDGE[i] / 3 : 640; /* the edges of the screen */
    q->x = within(q->x + cx + (h & RIGHT ? n : 0) - (h & LEFT ? n : 0), low - PART[i].x, high - PART[i].x); q->y = within(q->y + cy + (h & DOWN ? n : 0) - (h & UP ? n : 0), -PART[i].y, 480 - PART[i].y);
    q->size = within(q->size + (r & B_R ? 10 : 0) - (r & B_L ? 10 : 0), 50, 200);
    if (b & 1 << 10) { sound_se_play_always(MOVE); q->x = PART[i].p.x; q->y = PART[i].p.y; q->size = PART[i].p.size ? PART[i].p.size : 100; }
    o = put(put(s, PART[i].name), "   X "); o = whole(o, PART[i].x + q->x); o = whole(put(o, "  Y "), PART[i].y + q->y); put(number(put(o, "   "), q->size), " %");
    top = PART[i].y + q->y > 240 ? 60 : 370; words2(WX, top + 16, &WHITE, 0.7f, 9, s);
    { static const char *const KEY[] = {"C  D-pad", "Move", "L  R", "Size", "X", "Reset", "A", "Done"}; static const s16 AT[] = {-206, -126, -66, -28, 24, 40, 100, 116}; keys(top + 42, KEY, AT, 8); }
    window(top + 30, 72);
    if (b & (B_A | B_B | START)) { sound_se_play_always(BACK); return 1; }
    return 0;
}
static s32 kept(s32 n) { s32 i; for (i = 0; i < FAVS; i++) if (fav[i] == n) return 1; return 0; }
static char *track(char *o, s32 v) { const char *w; char last = ' '; for (w = lbl_1_data_2AA24[lbl_1_data_2B0D4[v]]; *w; w++) { *o++ = last != ' ' && *w >= 'A' && *w <= 'Z' ? *w + 32 : *w; last = *w; } *o++ = ' '; *o++ = ' '; return put(o, lbl_1_data_2B2B8[v]); }
/* Garage machines in the list, after the 41 others: Gallant Star -G4, Quick Star -G4, Omega Gantlet -V2, Omega Bruiser -V2, Heavy Star -G4, Hard Banger. The game makes the names */
static const u16 MIXED[] = {MIX(15, 44, 58), MIX(23, 44, 58), MIX(15, 44, 60), MIX(3, 44, 60), MIX(3, 44, 58), MIX(3, 27, 60)}; enum { OWN = 41, CARS = OWN + 6, GARAGE = 50 };
static const struct { char name[8]; u32 c; } PAINT[] = {{"Stock", 0}, {"Red", 0xFA1E1E01}, {"Orange", 0xFA821401}, {"Yellow", 0xFADC1E01}, {"Lime", 0x8CDC1E01}, {"Green", 0x008C2801}, {"Cyan", 0x1EDCE601}, {"Blue", 0x328CFA01}, {"Navy", 0x1E32A001}, {"Purple", 0x8232C801}, {"Pink", 0xFA78C801}, {"White", 0xFAFAFA01}, {"Silver", 0xA0A0AA01}, {"Black", 0x28282801}}; enum { PAINTS = 14 };
static u32 paintOf(s32 i, s32 id) { return PAINT[i].c ? PAINT[i].c : fn_1_151BE8(id, 0); }
static s32 carNow(void) { s32 i, c = lbl_1_bss_2625C[0]; if (c < OWN) return c; for (i = 0; i < CARS - OWN; i++) if (MIXED[i] == partsNow()) return OWN + i; return -1; } /* -1: the player's own from the garage */
static s32 paintNow(void) { const MachineRecord *q = lbl_1_bss_5480; s32 i, k; /* -1: painted by hand */
    if (lbl_1_bss_2625C[0] < OWN) { for (i = 3; i && !(q->e.color >> i & 1); i--); return i; }
    for (i = 0; i < PAINTS; i++) { for (k = 0; k < 3 && q->part[k].color == paintOf(i, q->part[k].id); k++); if (k == 3) return i; } return -1;
}
static const char *carName(s32 car, u32 parts, char *o) { if (car < OWN) return lbl_1_data_28060[car].name; fn_1_14FEAC(parts >> 10, (parts >> 5 & 31) + 25, (parts & 31) + 50, o, 0); return o; }
static s32 chosen(void) { return newCar >= 0 || newCourse >= 0 || newPaint >= 0; }
/* ---------- music ---------- */
/* `tune`: 0 the track's own, 1 off, 2 all songs shuffled, then SONG, then the pilots' themes in the order of the machines. Off plays everything as always, but silent:
   the game keeps a volume for each song. So the disc is read as in the original, and the song goes on where it is when it is turned on again. */
static const struct { u8 id; char name[19]; } SONG[] = {{25, "Mute City"}, {4, "Casino Palace"}, {41, "Sand Ocean"}, {20, "Lightning"}, {50, "Aeropolis"}, {27, "Big Blue"}, {33, "Port Town"}, {13, "Green Plant"}, {11, "Fire Field"}, {9, "Cosmo Terminal"}, {35, "Phantom Road"}, {22, "Outer Space"},
    {26, ""}, {5, ""}, {42, ""}, {21, ""}, {51, ""}, {28, ""}, {34, ""}, {14, ""}, {12, ""}, {10, ""}, {36, ""}, {23, ""}, /* the same tracks, final lap */
    {44, "Mute City Classic"}, {43, "Big Blue Classic"}, {37, "Red Canyon"}, {2, "Big Blue Story"}, {47, "Story 7"}, {48, "Story 9"}, {49, "Story Ending"},
    {1, "Opening"}, {45, "Main Menu"}, {46, "Story Menu"}, {8, "Customize"}, {15, "Garage"}, {32, "Pilot Profiles"}, {38, "Replay"}, {16, "Goal"}, {53, "Winning Run"}, {18, "Interview"}, {55, "Options"}, {40, "Credits"}};
enum { LASTS = 12, SONGS = N(SONG), SHUFFLE = 2, PILOTS = 3 + SONGS, TUNES = PILOTS + 41, SONGIDS = 97, RETIRED = 0x27 }; static const u8 GROUP[] = {0, 1, SHUFFLE, 3, 3 + LASTS, 3 + 2 * LASTS, 3 + 2 * LASTS + 7, PILOTS};
s32 tune, playing /* 0: what the game chose */, silent; static s32 tuneSeen, tuneWait, tuneOff; static s16 loud[SONGIDS];
static void silence(s32 on) { s32 i; if (on == silent) return; for (i = 0; i < SONGIDS; i++) { if (on) loud[i] = lbl_1_data_2D93C[i]; lbl_1_data_2D93C[i] = on ? -999 : loud[i]; } silent = on; }
/* Shuffle: every song once before one comes again, drawn with chance of our own (the game's belongs to the race). A song plays to its end, the short ones
   for at least a minute, as nearly all repeat for ever; then it fades out within two seconds. */
s32 song /* the one of the shuffle now, counted like `tune` */, skip, fading; static s32 left; static u32 luck; static u8 bag[TUNES - 3];
static void songNext(void) {
    s32 i; if (!left) for (; left < TUNES - 3; left++) bag[left] = left + 3;
    luck = (luck + OSGetTick()) * 1664525 + 1013904223; i = (luck >> 8) % left; if (bag[i] == song && left > 1) i = (i + 1) % left;
    song = bag[i]; bag[i] = bag[--left];
}
static s32 songOver(void *a) { /* time to go on? */
    s32 n = 0, per = 1, all, rate; if (fading) return ++fading > 120;
    ADXT_GetTime(a, &n, &per); all = ADXT_GetNumSmpl(a); rate = ADXT_GetSfreq(a); if (per <= 0 || rate <= 0 || all <= 0) return 0;
    n /= per; if (n >= 60 && n >= all / rate) fading = 1; return 0;
}
static void musicStart(u8 course_) { /* the race begins */
    playing = practice() && tune > 1 ? tune : 0; skip = fading = 0; if (!playing || !lbl_1_bss_6EAD0) { fn_1_A1DCC(course_); return; }
    if (playing == SHUFFLE) songNext(); else song = playing;
    sound_bgm_play(lbl_1_bss_6EAD0->bgm, song < PILOTS ? SONG[song - 3].id : lbl_1_rodata_42FC[song - PILOTS]);
}
static void musicLast(void) { if (playing && practice()) lbl_1_bss_6F1E0 = 0; else fn_1_A24CC(); } /* the final lap: a chosen song goes on */
static void musicStep(void) { /* every frame, the menu and standstill too */
    void *a, *b; s32 c = lbl_1_bss_3C30[6], last;
    if (!practice()) { silence(0); return; }
    if (tune != tuneSeen) { tuneSeen = tune; tuneWait = 16; } /* do not start every song that is passed in the list */
    if (tuneWait && --tuneWait) return;
    silence(tune == 1);
    if (lbl_1_bss_3C2A != 0x28 && lbl_1_bss_3C2A != 0x29 || lbl_1_bss_50E8 != -1 || lbl_1_bss_53F4 != -1 || !lbl_1_bss_6EAD0) return;
    a = lbl_1_bss_6EAD0->bgm; b = lbl_1_bss_6EAD0->voice; if (!a || !b) return;
    if (silent != tuneOff) { tuneOff = silent; ADXT_SetOutVol(a, lbl_1_data_2D93C[25]); ADXT_SetOutVol(b, lbl_1_data_2D93C[25]); }
    if (tune != SHUFFLE) skip = fading = 0; else if (playing == SHUFFLE && ADXT_GetStat(a) == 3) { if (songOver(a)) skip = 1; if (fading) ADXT_SetOutVol(a, lbl_1_data_2D93C[25] - fading * 5); }
    if (skip || tune != 1 && tune != playing || lbl_1_bss_6EAC4 == RETIRED || ADXT_GetStat(a) == 5) { /* another song, a state loaded after a crash, a song that does not repeat */
        if (ADXT_GetStat(b) == 3 && !ADXT_GetStatPause(b)) ADXT_Stop(b); /* the final lap's song is on */
        musicStart(c);
    }
    last = c < 46 ? lbl_1_rodata_43B4[c * 4] : 0xFF;
    if (!playing && last != 0xFF && lbl_1_bss_6F1E1 && ADXT_GetStat(a) == 3 && !ADXT_GetStat(b)) { sound_bgm_play(b, last); ADXT_Pause(b, 1); } /* a crash took the final lap's song away */
}
static void tuneName(char *o) { s32 t = tune, i; if (t < 2) { put(o, t ? "Off" : "Track's Own"); return; }
    if (t == SHUFFLE) { if (playing != SHUFFLE) { put(o, "Shuffle All"); return; } o = put(o, "Shuffle: "); t = song; }
    i = t - 3; if (t >= PILOTS) put(o, lbl_1_data_212A8[t - PILOTS]); else if (i < LASTS || i >= 2 * LASTS) put(o, SONG[i].name); else put(put(o, SONG[i - LASTS].name), " Final Lap"); }
static void tuneMove(s32 step, s32 big) { s32 i; if (big > 0) { for (i = 0; i < N(GROUP) && GROUP[i] <= tune; i++); tune = i < N(GROUP) ? GROUP[i] : 0; } else if (big < 0) { for (i = N(GROUP) - 1; i >= 0 && GROUP[i] >= tune; i--); tune = i < 0 ? PILOTS : GROUP[i]; } else tune = step ? (tune + step + TUNES) % TUNES : !tune; }
static s32 toCar, toCourse, toPaint, seeded; static u32 toSeed;
extern s32 __OSCurrHeap; static void point(const f32 *p, u32 c), sceneTo(s32 to), anew(void); static f32 deep(const f32 *m, const f32 *p);
#include "ghost.c"
static s32 settings(s32 port) { /* one frame of the menu; 1: back, 2: on with the race, 3: on with a new race, 4: on with the favorite `pend` */
    static const char *const NAME[] = {"Open This Menu First", "Countdown", "Speed After Load", "Game Speed", "Unlock Everything", "Track", "Machine", "Energy", "Energy After Load", "Boost From Lap 1", "Infinite Boost", "Boost Trainer", "Trainer Lead Time", "Screen Display", "Favorite Saves", "Auto Rewind", "Solid Objects", "Hitbox: Rails", "Machine Color", "Hitbox: Scenery", "Music", "Ghost", "Ghost Trail", "Trail Width", "Trail Opacity", "Trail Stays For", "Layout"};
    static const char CHOOSE[] = "Choose, then A starts a new race with it.";
    static const char *const HELP[] = {"Start opens this menu instead of the pause menu.", "Time to get ready before the race goes on.", "The machine goes on at this speed after loading.",
        "Slow motion for the whole race.", "Your memory card data stays as it is.", CHOOSE, CHOOSE, "What the machine has now.", "The machine goes on with this much after loading.", "You can boost from the start of the race.", "Boosting uses no energy.", "Shows how early or late you let go of A and boost.", "How much of the boost the meter shows before its end.", "Show, hide, move or resize what is on the screen.", "Keeps states until the power is off, for every track.", "Saves by itself every 5 seconds. C stick left loads it.", "Red lines: things off the road that you can hit.", "Green frame: its corners touch the road and rails.", CHOOSE, "Yellow ball: hits solid objects.", "The song of the race. L and R: next group.", "Race or watch Brave, or files of your memory card.", "The ghost leaves its line on the road.", "How wide the line is. A: back to normal.", "How solid the line is. A: back to normal.", "Then that part of the line fades away. A: always.", "Puts everything back to one of two layouts.", "The C stick moves it. Left and right: size, or hidden."};
    static const Color YELLOW = {255, 242, 0, 0};
    Pad *p = &lbl_1_bss_9F8[port]; u32 r = p->repeat.buttons | p->repeat.analog & 15, b = p->pressed.buttons; s32 step = (r & RIGHT ? 1 : 0) - (r & LEFT ? 1 : 0), big = (r & B_R ? 1 : 0) - (r & B_L ? 1 : 0), i, k, rows = rowsOf(), top, car = carNow(), paint = paintNow(), at = lbl_1_bss_3C30[6]; char s[60], *o; f32 *e = energy();
    if (moving) { if (mover(p, port)) moving = byStick = 0; return 0; }
    if (page == 3) return ghostPage(r, b);
    if (r & (UP | DOWN)) { line = (line + (r & UP ? rows - 1 : 1)) % rows; sound_se_play_always(MOVE); }
    item = k = rowItem(line);
    if (k >= PIECES && k < KEEP && cStick(port, &i, &top)) { moving = k - PIECES + 1; byStick = 40; if (!part[k - PIECES].size) part[k - PIECES].size = 100; return 0; }
    if (newCar == car) newCar = -1; if (newCourse == at) newCourse = -1; if (newCar < 0 && newPaint == paint) newPaint = -1; if (newCar >= 0) paint = 0;
    if (r || line != removing - 1) { if (!(b & 1 << 10)) removing = 0; }
    if (k >= FAV && b & 1 << 10) { if (removing == line + 1) { for (i = k - FAV; i < FAVS - 1; i++) fav[i] = fav[i + 1]; fav[FAVS - 1] = 0; removing = 0; rows = rowsOf(); if (line >= rows) line = rows - 1; item = k = rowItem(line); sound_se_play_always(OK); } else { removing = line + 1; sound_se_play_always(MOVE); } }
    if (!(r & (UP | DOWN)) && (step || big || b & B_A)) {
        s32 by = step + big * 5, a = !step && !big, quiet_ = 0;
        if (k == FIRST) openFirst = !openFirst;
        else if (k == EARLY) early = !early;
        else if (k == ENDLESS) endless = !endless;
        else if (k == DELAY) { delay = within(delay + step + big * 10, 0, 100); quiet_ = a; }
        else if (k == LAUNCH) { launch = launch < 0 ? (step + big > 0 ? (big > 0 ? 100 : 0) : -1) : step + big < 0 && !launch ? -1 : within(launch + step * 10 + big * 100, 0, 5000); quiet_ = a; }
        else if (k == RATE) { rate = within(rate + by * 5, 5, 100); quiet_ = a; }
        else if (k == LAYOUT) layoutSet(!layout);
        else if (k == REWIND) { rewinds = !rewinds; if (!rewinds) { jobDrop(); rew[0] = rew[1] = rew[2] = 0; } }
        else if (k == SOLIDS || k == HITBOX || k == BALL) { s32 *z = k == SOLIDS ? &solids : k == HITBOX ? &hitbox : &ball; *z = a ? *z ? 0 : 100 : within(*z + step * 10 + big * 50, 0, 100); }
        else if (k == MUSIC) { if (a && tune == SHUFFLE) skip = 1; else tuneMove(step, big); }
        else if (k == TRAIL) trail = (trail + (step + big < 0 ? 2 : 1)) % 3;
        else if (k == WIDTH) trailWide = a ? 100 : within(trailWide + step * 10 + big * 50, 10, 400);
        else if (k == CLEAR) trailSolid = a ? 75 : within(trailSolid + step * 5 + big * 25, 5, 100);
        else if (k == STAYS) trailStay = a ? 0 : within(trailStay + by, 0, 60);
        else if (k == GHOSTS) { if (a) { page = 3; backTo = line; line = trouble = 0; filesLook(); sound_se_play_always(OK); return 0; } quiet_ = 1; }
        else if (k == FAVORITES) { if (a) { page = 2; backTo = line; line = removing = 0; b = 0; } else quiet_ = 1; }
        else if (k >= FAV) { if (a) { sound_se_play_always(OK); pend = fav[k - FAV]; pendFor = 0; return 4; } quiet_ = 1; }
        else if (k >= KEEP) { i = favorites(); quiet_ = 1; if (a && slot[k - KEEP] && !kept(slot[k - KEEP]) && i < FAVS) { fav[i] = slot[k - KEEP]; sound_se_play_always(OK); } }
        else if (k >= PIECES) {
            Piece *z = &part[k - PIECES]; by = step * 10 + big * 50;
            if (a) { moving = k - PIECES + 1; if (!z->size) z->size = 100; sound_se_play_always(OK); return 0; }
            z->size = !z->size ? (by > 0 ? 100 : 0) : z->size + by < 50 ? (z->size > 50 && big ? 50 : 0) : within(z->size + by, 50, 200);
        } else if (k == UNLOCK) unlockSet(!unlocked);
        else if (k == DISPLAY) { if (a) { page = 1; backTo = line; line = 0; b = 0; } else quiet_ = 1; }
        else if (k == LEAD) { lead = within(lead + by * 5, 20, 90); quiet_ = a; }
        else if (k == TRAIN) train = (train + (step + big < 0 ? 3 : 1)) & 3;
        else if (k == ENERGY) { if (e) *e = a ? 100 : percent(*e + 0.5f, by); else quiet_ = 1; }
        else if (k == CHARGE) { if (a) quiet_ = 1; else charge = charge ? charge == 1 && by < 0 ? 0 : percent(charge, by) : by > 0 ? percent(0, by) : 0; }
        else if (a) { if (chosen()) { sound_se_play_always(OK); return 3; } quiet_ = 1; }
        else if (k == MACHINE) { i = newCar < 0 ? car : newCar; newCar = i < 0 ? (by > 0 ? 0 : CARS - 1) : (i + by + CARS) % CARS; newPaint = -1; }
        else if (k == COLOR) { s32 n = newCar < 0 ? lbl_1_bss_2625C[0] < OWN : newCar < OWN; n = n ? 4 : PAINTS; i = newPaint < 0 ? paint : newPaint; newPaint = i < 0 ? (by > 0 ? 0 : n - 1) : (i + by + 2 * n) % n; }
        else { s32 now = newCourse < 0 ? at : newCourse; for (i = 0; i < 26 && CUPS[i] != now; i++); newCourse = i > 25 ? 1 : CUPS[(i + by + 26) % 26]; }
        if (!quiet_) sound_se_play_always(a && k == DISPLAY ? OK : MOVE);
        rows = rowsOf(); item = k = rowItem(line);
    }
    top = rows > SHOWN ? within(line - SHOWN / 2, 0, rows - SHOWN) : 0;
    for (i = top; i < rows && i < top + SHOWN; i++) {
        const Color *c = i == line ? &YELLOW : &WHITE; f32 y = WY + 72 + (i - top) * 23; s32 q = rowItem(i), v; const char *name = q < PIECES ? NAME[q] : q < KEEP ? PART[q - PIECES].name : 0; char s2[60];
        o = s; *o = 0;
        if (q >= FAV) { const Blob *z = &blob[fav[q - FAV] - 1]; o = number(s2, q - FAV + 1); *o++ = ' '; *o++ = ' '; track(o, z->course); words2(WX - 205, y, c, 0.6f, 8, s2); words2(WX + 205, y, c, 0.6f, 10, carName(z->car, z->parts, s)); continue; }
        if (q >= KEEP) { v = slot[q - KEEP]; words2(WX - 205, y, i != line && (!v || kept(v)) ? &GREY : c, 0.7f, 8, q == KEEP ? "Add Save State 1" : "Add Save State 2"); words2(WX + 205, y, i != line && (!v || kept(v)) ? &GREY : c, 0.7f, 10, !v ? "Not Saved" : kept(v) ? "Added" : favorites() < FAVS ? "Add" : "List Is Full"); continue; }
        if (q == FIRST || q == UNLOCK || q == EARLY || q == ENDLESS) put(o, (q == FIRST ? openFirst : q == EARLY ? early : q == ENDLESS ? endless : unlocked) ? "On" : "Off");
        else if (q == LAYOUT) put(o, layout ? "Original Game" : "Practice");
        else if (q >= PIECES) { v = part[q - PIECES].size; if (v) put(number(o, v), " %"); else put(o, "Hidden"); }
        else if (q == DELAY) { if (delay) { o = number(o, delay / 10); *o++ = '.'; o = number(o, delay % 10); put(o, " s"); } else put(o, "Off"); }
        else if (q == LAUNCH) { if (launch >= 0) put(number(o, launch), " km/h"); else put(o, "As Saved"); }
        else if (q == RATE) put(number(o, rate), " %");
        else if (q == LEAD) put(number(o, lead), " frames");
        else if (q == CHARGE) { if (charge) put(number(o, charge), " %"); else put(o, "As Saved"); }
        else if (q == TRAIN) { static const char *const T[] = {"Off", "Meter", "Color Flash", "Meter and Flash"}; put(o, T[train]); }
        else if (q == ENERGY) { if (e) put(number(o, within(*e + 0.5f, 1, 100)), " %"); else put(o, "---"); }
        else if (q == DISPLAY) put(o, ">");
        else if (q == REWIND) put(o, rewinds ? "On" : "Off");
        else if (q == SOLIDS || q == HITBOX || q == BALL) { v = q == SOLIDS ? solids : q == HITBOX ? hitbox : ball; if (v) put(number(o, v), " %"); else put(o, "Off"); }
        else if (q == MUSIC) tuneName(s);
        else if (q == WIDTH || q == CLEAR) put(number(o, q == WIDTH ? trailWide : trailSolid), " %");
        else if (q == STAYS) { if (trailStay) put(number(o, trailStay), trailStay > 1 ? " seconds" : " second"); else put(o, "Always"); }
        else if (q == TRAIL) put(o, trail ? trail == 1 ? "Behind It" : "Whole Line" : "Off");
        else if (q == GHOSTS) { if (ghost) { const Blob *z = &blob[ghost - 1]; char s3[50]; const char *w = ghostCar(z->car, z->parts, s3); put(put(o, w), "  >"); } else put(o, "None  >"); }
        else if (q == FAVORITES) { v = favorites(); o = v ? number(o, v) : put(o, "None"); put(o, "  >"); }
        else if (q == MACHINE) { const char *w; v = newCar < 0 ? car : newCar; w = carName(v < 0 ? GARAGE : v, v < OWN ? partsNow() : MIXED[v - OWN], s); if (w != s) put(o, w); }
        else if (q == COLOR) { v = newPaint < 0 ? paint : newPaint; if (newCar < 0 ? lbl_1_bss_2625C[0] < OWN : newCar < OWN) put(number(put(o, "Color "), v + 1), ""); else put(o, v < 0 ? "My Own" : PAINT[v].name); }
        else track(o, newCourse < 0 ? at : newCourse);
        words2(WX - 205, y, c, 0.7f, 8, name); words2(WX + 205, y, q == MACHINE && newCar >= 0 || q == TRACK && newCourse >= 0 || q == COLOR && newPaint >= 0 ? &GOLD : c, 0.7f, 10, s);
    }
    depth = 0.0006f; text(WX, WY + 14, &WHITE, 1.0f, 9, "F-ZERO GX"); text(WX, WY + 34, &WHITE, 1.0f, 9, page == 2 ? "[ FAVORITES ]" : page ? "[ DISPLAY ]" : "[ PRACTICE ]"); depth = 0.02f;
    if (k >= FAV) { const Blob *z = &blob[fav[k - FAV] - 1]; put(number(put(put(number(s, z->kmh), " km/h   "), "Energy "), z->energy), " %"); }
    words2(WX, WY + 326, &CYAN, 0.6f, 9, (k == TRACK || k == MACHINE || k == COLOR) && chosen() ? "A starts a new race with your choice." : k >= FAV ? (removing ? "Press X again to remove it." : s) : k == MUSIC && tune == SHUFFLE ? "All songs in random order. A: next song." : k >= KEEP ? "Keeps this state in the list below." : k == GHOSTS && ghost ? ghostText(s) : HELP[k < PIECES ? k : PIECES]);
    if (top) words2(WX + 224, WY + 72, &GOLD, 0.55f, 9, "+"); if (top + SHOWN < rows) words2(WX + 224, WY + 302, &GOLD, 0.55f, 9, "+");
    { static const char *const KEY[][8] = {{"< >", "Change", "L  R", "Big Steps", "B", "Back", "Start", "Race"}, {"< >", "Size", "A  C", "Move", "B", "Back", "Start", "Race"}, {"A", "Load", "X", "Remove", "B", "Back", "Start", "Race"}}; static const s16 AT[][8] = {{-196, -158, -82, -44, 48, 66, 118, 164}, {-196, -158, -86, -48, 28, 46, 118, 164}, {-196, -176, -96, -76, 28, 46, 118, 164}};
      keys(WY + 354, KEY[page], AT[page], viewing() ? 6 : 8); }
    window(WY + 180, 408);
    if (b & START) { sound_se_play_always(BACK); return 2; }
    if (b & B_B) { sound_se_play_always(BACK); if (!page) return 1; if (viewing()) return 2; page = 0; line = backTo; }
    return 0;
}
/* A new race with another machine or on another course: the scene is left the way "Select Course" of the pause menu leaves it, but for itself,
   and before it begins again the race is set up as the selection screens do it for Practice. */
static void anew(void) {
    if (lbl_1_bss_25BA0 || lbl_1_bss_53F4 != -1) return;
    toCar = newCar; toPaint = newPaint; toCourse = newCourse < 0 ? lbl_1_bss_3C30[6] : newCourse; again = 1; anews++;
    lbl_1_bss_53F4 = GAME; fn_1_4A00(0, 30, lbl_1_bss_5100); lbl_1_bss_6EAB4 |= 0x2C; lbl_1_bss_25BA0 = 1; fn_1_8DBA4(0);
}
static s32 here(const Blob *b) { return b->course == lbl_1_bss_3C30[6] && b->ghost == racing && b->car == (u8)lbl_1_bss_2625C[0] && b->racers == lbl_1_bss_3C30[9] && (b->racers < 2 || b->seed == raceSeed) && b->mark == sumOf(lbl_1_bss_5480, sizeof(MachineRecord)); }
static void favoriteRace(void) { /* a favorite of another race: that race begins anew first, with the same machine, rivals and rules */
    const Blob *b = &blob[pend - 1]; State *s; const u8 *r; if (here(b)) return;
    u32 most, n = sizeof(State) + 0xC000; u8 *end;
    jobEnd(); end = largest(&most); if (most < n + 128 || lbl_1_bss_25BA0 || lbl_1_bss_53F4 != -1) { pend = 0; return; }
    if (n > b->size) n = b->size;
    s = (State *)((u32)(end - n - 64) & ~31); carry(1, s, b->at, n); /* only its beginning, to any free place */
    r = unpack(&s->part[0], s->data); unpack(&s->part[1], r); newCar = newPaint = -1; newCourse = b->course; ghost = b->ghost; anew(); toSeed = b->seed; seeded = 1;
}
static void leave(s32 go) { if (go == 5) { newCar = newPaint = -1; newCourse = ghost ? blob[ghost - 1].course : -1; } if (go == 3 || go == 5) anew(); else if (go == 4) favoriteRace(); else if (go == 6) learnGo(); }
static void *recordKeep(void *to, int v, u32 n) { return again && to == lbl_1_bss_5480 ? to : fn_80008BEC(to, v, n); } /* the game forgets the machine when a race is left */
static void setUp(void) {
    Choice *c = &lbl_1_bss_8B3A0; Entrant e = lbl_1_bss_5480[0].e; s32 free = !c->laps;
    if (toCar >= 0) {
        static const char AV[5] = "AV   "; s32 i;
        fn_80008BEC(lbl_1_bss_5480, 0, sizeof(MachineRecord)); fn_80008BEC(&e, 0, sizeof e);
        e.car = toCar; for (i = 0; i < 5; i++) e.name[i] = AV[i];
        if (toCar >= OWN) { /* the record as the garage fills it: in use, made of parts */
            u32 m = MIXED[toCar - OWN]; CarPart *q = lbl_1_bss_5480[0].part; lbl_1_bss_5480[0].flags = 0xC0000000; e.car = GARAGE; e.b = 3; e.color = 1;
            q[0].id = m >> 10; q[1].id = (m >> 5 & 31) + 25; q[2].id = (m & 31) + 50;
        }
        c->player[0].car = e.car; c->player[0].color = 1; /* the selection screens stand on it too */
        if (toPaint < 0) toPaint = 0;
    }
    if (toPaint >= 0) {
        if (e.car < OWN) e.color = c->player[0].color = 1 << toPaint;
        else { s32 i; CarPart *q = lbl_1_bss_5480[0].part; for (i = 0; i < 3; i++) q[i].color = paintOf(toPaint, q[i].id); }
    }
    e.level = c->level[0];
    fn_1_3EF8C(free ? 3 : 6); if (free) fn_1_3FCB0(0x4000010);
    fn_1_3FCD4(0x820000); if (c->restore == 1) fn_1_3FCB0(0x8000); else fn_1_3FCD4(0x8000);
    fn_1_3ED8C(0, c->laps, 1, toCourse, 1, c->rivals + c->players, 0); fn_1_3EC88(1, &e);
}

/* ---------- the race ---------- */
static s32 hush, quiet, credit, late, cBefore;
static void countdown(void) { /* the time left, big, each figure in its own place so that nothing jumps about */
    s32 n = wait * 100 / 60, x = MX - 6; char s[2]; Color c = GOLD; f32 y = 190;
    s[1] = 0; if (n >= 1000) { s[0] = '0' + n / 1000; words2(x - 104, y, &c, 2.6f, 9, s); }
    s[0] = '0' + n / 100 % 10; words2(x - 50, y, &c, 2.6f, 9, s); words2(x - 14, y, &c, 2.6f, 9, ".");
    s[0] = '0' + n / 10 % 10; words2(x + 22, y, &c, 2.6f, 9, s); s[0] = '0' + n % 10; words2(x + 76, y, &c, 2.6f, 9, s);
}
static void energySet(void) { f32 *e = energy(); if (charge && e && practice()) *e = charge; }
static s32 keep; /* frames of the race in which the chosen speed is set again: air resistance would take some of it at once */
static void speedSet(void) { /* the machine goes on where it was heading, or where it looks if it stood still, at the chosen speed */
    u8 *car = fn_1_86254(0); f32 *v, *m, want, now, was, *engine; /* the speed the engine drives to, in km/h / 216: without it the machine falls back to the old speed */
    if (launch < 0 || !practice() || lbl_1_bss_3C2A != 0x29 || !car) return;
    engine = (f32 *)(car + 0x224); v = (f32 *)(car + 0x94); m = (f32 *)(car + 0x14C); want = launch * *(f32 *)(car + 8) / 216.0f; now = v[0] * v[0] + v[1] * v[1] + v[2] * v[2];
    if (now > 100.0f) { f32 r = now > 10000.0f ? now / 200.0f : 50.0f; s32 i; for (i = 0; i < 16; i++) r = (r + now / r) * 0.5f; was = r * 216.0f / *(f32 *)(car + 8); r = want / r; *engine += (launch - was) / 216.0f; v[0] *= r; v[1] *= r; v[2] *= r; }
    else { *engine = launch / 216.0f; v[0] = -m[2] * want; v[1] = -m[6] * want; v[2] = -m[10] * want; }
    if (*engine < 0) *engine = 0; *(f32 *)(car + 0x17C) = launch;
}
/* The rewind: every 5 seconds of the race a state is made by itself. Three are kept, so that one made just before the mishap is no trouble. */
enum { EVERY = 300, YOUNG = 90 };
static s32 rewoundAt;
static s32 rewindNext(void) { /* which one the C stick would load, + 1: the newest that is old enough, and after a load the one before it */
    s32 i = rew[1] && rewoundAt && ran - rewoundAt < YOUNG ? 1 : 0;
    while (i < 2 && rew[i + 1] && ran - blob[rew[i] - 1].born < YOUNG) i++;
    return rew[i] ? i + 1 : 0;
}
static s32 rewindLoad(void) {
    s32 i = rewindNext(), n; if (!i) return EMPTY;
    n = load(rew[i - 1]); if (n == LOADED) { for (; i > 1; i--) { rew[0] = rew[1]; rew[1] = rew[2]; rew[2] = 0; } rewoundAt = ran ? ran : 1; ages = 0; }
    return n;
}
static void rewindStep(void) { /* before a frame of the race */
    s32 k;
    if (!rewinds || !practice() || lbl_1_bss_3C2A != 0x29 || pend) return;
    if (job.stage) { k = jobStep(0x14000); if (k > 0) rewindIn(k); return; }
    if (++ages < EVERY) return;
    ages = 0; note1(); if (jobStart(1) != SAVED && jobStart(0) == SAVED) jobEnd(); /* no room for the copy with many rivals: in one go */
}
static void trainStep(void), trainClear(void);
static void boostRules(void) { /* flag 0x10 of the race lets everyone boost in lap 1 (fn_1_331EC); f32 0x4DC of the machine is how much energy a boost takes (fn_1_26F34), 1 without a handicap */
    u8 *c = fn_1_86254(0); if (!practice()) return;
    if (early) FLAGS |= 0x10; else FLAGS &= ~0x10;
    if (c) *(f32 *)(c + 0x4DC) = endless ? 0.0f : 1.0f;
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
    if (open == PRACTICE_ITEM && !lbl_1_bss_25BF4 && practice() && lbl_1_bss_9F8[lbl_1_bss_3C20].pressed.buttons & B_A) { sound_se_play_always(OK); settingsOpen(1); lbl_1_bss_25C44 = 0; lbl_1_bss_26B50 = 1; return; }
    if (open == -1 && !(FLAGS & 2)) { rewindStep(); if (keep) { keep--; speedSet(); } } boostRules(); fn_1_36B10(); ghostStep(); if (viewing()) taken = lbl_1_bss_A88[0]; if (open == -1 && (practice() || viewing())) trainStep();
    if (open == -1 && lbl_1_bss_5104 != -1) { /* the pause menu has just opened */
        hush = 0;
        if (practice() && FLAGS & 2 && lbl_1_bss_25BEA == 0) {
            lbl_1_bss_25BE6 |= 1 << PRACTICE_ITEM; lbl_1_bss_25C34 += 24; lbl_1_data_5B70 -= 10;
            if (openFirst) settingsOpen(1);
        }
    }
    if (hush && lbl_1_bss_26B50) hush = 0;
}
static void bar(void) { /* under the figures: how much of the wait is left */
    s32 all = delay * 6, w = all ? wait * 240 / all : 0;
    rects();
    rect(MX - 130, 148, 260, 84, 0x000614B4); rect(MX - 130, 148, 260, 2, 0x5ADCFFFF); rect(MX - 130, 230, 260, 2, 0x5ADCFFFF);
    rect(MX - 120, 216, 240, 6, 0x28303CFF); rect(MX - w / 2, 216, w, 6, 0xFFD628FF);
    debug_draw_end();
}
static void resume(s32 *go) { wait = delay * 6; credit = 0; if (!wait) *go = 1; } /* out of the standstill, after the countdown */
static void viewUpdate(s32 phase) { /* the replay viewer: X opens the list of the display, Y hides it all; the game itself uses the other buttons */
    Pad *p = lbl_1_bss_9F8; s32 i;
    if (!frozen) {
        if ((phase == 0x28 || phase == 0x29) && lbl_1_bss_5104 == -1 && !lbl_1_bss_50F8 && lbl_1_bss_50E8 == -1 && lbl_1_bss_53F4 == -1 && !fn_1_4C10()) {
            if (hintFor > 0) hintFor--;
            if (p->pressed.buttons & 1 << 11) { away = !away; sound_se_play_always(OK); }
            else if (p->pressed.buttons & 1 << 10) { away = hintFor = 0; frozen = 1; settingsOpen(2); page = 1; p->pressed.buttons = 0; fn_1_F2EDC(); fn_1_A0C68(); if (!held) ticksKeep(); sound_se_play_always(OK); }
        }
        if (!frozen) { run(0); return; }
    }
    i = settings(0); p->pressed.buttons = p->pressed.analog = p->repeat.buttons = p->repeat.analog = 0; /* cameras and music stay as they are */
    shown = 1; if (i) { frozen = panel = 0; fn_1_F2EFC(); fn_1_A0D20(); } lbl_1_bss_26B50 = 1;
}
static void raceUpdate(void) {
    s32 scene = *(s16 *)lbl_1_bss_960_, phase = lbl_1_bss_3C2A, port = fn_1_86678(0) & 0xFF, hold, press, i, go = 0;
    if (port < 4) lastPort = port; else port = lastPort; /* past the goal the machine drives itself */
    hold = port >= 0 && spin(port); press = hold && !before; before = hold; if (!hold) quiet = 0;
    shown = 0; ticksBack(); musicStep();
    if (learn && watching() && !viewing()) { learnUpdate(); return; }
    if (marked && watching()) text(320, 470, &WHITE, 0.45f, 9, "SAVE STATES USED");
    if (viewing()) { viewUpdate(phase); return; }
    if (course != lbl_1_bss_3C30[6]) { course = lbl_1_bss_3C30[6]; statesDrop(); }
    if (panel == 1) { /* over the pause menu */
        hush = 0; lbl_1_bss_25C44 = 0; lbl_1_bss_26B50 = 1; i = settings(lbl_1_bss_3C20);
        if (!i) return;
        panel = 0;
        if (i == 1) { lbl_1_bss_5104 = PRACTICE_ITEM; return; }
        lbl_1_bss_5104 = 0; lbl_1_bss_9F8[lbl_1_bss_3C20].pressed.buttons = B_A; fn_1_36B10(); leave(i); return; /* "Continue" */
    }
    if (pend && !frozen) { /* a favorite: its race comes up, or is here already */
        const Blob *b = &blob[pend - 1];
        if (phase < 0x28 && port >= 0 && lbl_1_bss_53F4 == -1) lbl_1_bss_9F8[port].pressed.buttons |= B_A; /* past the view of the course */
        if ((phase == 0x28 || phase == 0x29) && !(FLAGS & 0x802) && !lbl_1_bss_50F8 && lbl_1_bss_5104 == -1 && lbl_1_bss_50E8 == -1 && lbl_1_bss_53F4 == -1 && *(s32 *)lbl_1_bss_384C0 == lbl_1_bss_384C4 && !(++pendFor & 3) && here(b)) {
            i = load(pend);
            if (i == LOADED || pendFor > 600) {
                pend = 0; fn_1_A0C68(); if (i == LOADED) fn_1_4CD8(); /* bright at once */ ticksKeep(); frozen = 1; panel = hush = 0; note = i; noteFor = 120; wait = 0;
                if (i == LOADED) { speedSet(); keep = 6; energySet(); trainClear(); resume(&go); }
            }
        } else if (phase == 0x29 && pendFor > 600) pend = 0;
    }
    if (!frozen) {
        s32 ok = press && (scene == GAME || scene == STORY) && (phase == 0x28 || phase == 0x29 || phase == 0x2B) && !(FLAGS & 0x802) && !lbl_1_bss_50F8 && lbl_1_bss_5104 == -1 && lbl_1_bss_50E8 == -1 && lbl_1_bss_53F4 == -1;
        if (!ok) { run(port < 0 ? 0 : port); return; }
        if (FLAGS & 0x800000) fn_1_F2EDC();
        fn_1_A0C68(); if (!held) ticksKeep(); jobEnd(); frozen = 1; cBefore = 1; noteFor = wait = panel = hush = 0;
    } else if (panel == 2) {
        i = settings(port); if (i) panel = 0; if (i == 2) resume(&go); else if (i > 2) go = i;
        press = 0;
    } else {
        u16 b = lbl_1_bss_9F8[port].pressed.buttons, r;
        r = lbl_1_bss_9F8[port].repeat.buttons; i = b & LEFT ? 0 : b & B_L ? 1 : b & RIGHT ? 2 : b & B_R ? 3 : -1;
        { s32 c = lbl_1_bss_A48[port].held.cx < -30; if (c && !cBefore && rewinds && practice()) i = 4; cBefore = c; }
        if (press) { if (wait) wait = 0; else resume(&go); quiet = 1; } /* during the countdown: stay here after all */
        else if (i >= 0) {
            s32 t = OSGetTick();
            wait = 0; note = i == 4 ? rewindLoad() : i > 1 ? load(slot[i & 1]) : phase > 0x29 ? GONE : save(i); noteFor = 60; ticksKeep(); lastTicks = OSGetTick() - t;
            if (note == LOADED) { speedSet(); keep = 6; energySet(); trainClear(); resume(&go); }
        } else if (r & (UP | DOWN) && !wait && practice()) { i = within(rate + (r & UP ? 5 : -5), 5, 100); if (i != rate) sound_se_play_always(MOVE); rate = i; noteFor = 0; }
        else if (b & START && !wait && practice()) { settingsOpen(2); sound_se_play_always(OK); }
    }
    shown = 1;
    if (!go && !panel) { if (wait) { countdown(); if (!--wait) go = 1; } else words(); }
    if (go) { /* one more still frame, then on, as the game's own pause does it */
        frozen = 0;
        if (FLAGS & 0x800000) fn_1_F2EFC();
        fn_1_A0D20(); leave(go);
    }
    lbl_1_bss_26B50 = 1;
}
/* ---------- what is solid ---------- */
/* Off the road the game tests a machine against flat faces of three or four corners: walls (one list for the course) and the shapes of some
   objects. Only their real edges are drawn, not those inside a flat side: `face` holds for each one the edges to draw (bits 0-3) and in which
   views it counts (4-7). Looking for them goes on over many frames. */
enum { FACES = 4096, LOOKS = 60000 };
typedef struct { u32 flags; f32 mid[3], radius; s32 threes, fours; u8 *three, *four; } Shape;
typedef struct { u32 flags, pad; struct { u32 pad[3]; Shape *shape; } *ref; f32 at[3]; s16 rx, ry, rz, pad2; f32 scale[3]; u32 pad3[4]; f32 *mtx; } Thing;
typedef struct { u8 pad[0x24]; u8 *three; s16 **threes[14]; f32 x, z, sx, sz; s32 nx, nz; u8 *four; s16 **fours[14]; } Walls;
static u8 *face /* FACES of them */; s32 walls3, walls4, seekThing, seekFace, seekBase; static Shape wall;
#define COURSE(at, type) (*(type *)(lbl_1_bss_3BE0 + (at)))
static const f32 *faceAt(const Shape *q, s32 i) { return (const f32 *)(i < q->threes ? q->three + i * 0x58 : q->four + (i - q->threes) * 0x70); }
static void wallsOf(s16 **list, s32 cells, u8 *to, s32 most, s32 *count, u32 bits) {
    s32 i; const s16 *p;
    if (list) for (i = 0; i < cells; i++) for (p = list[i]; p && *p >= 0; p++) if (*p < most) { to[*p] |= bits | 15; if (*p >= *count) *count = *p + 1; }
}
static Shape *shapeOf(const Thing *t) { Shape *q = t->ref ? t->ref->shape : 0; return q && q->flags & 0x3800 ? q : 0; }
static void seekStart(void) {
    Walls *w = COURSE(0x1C, Walls *); s32 i;
    fn_80008BEC(face, 0, FACES); sought = 1; walls3 = walls4 = seekFace = seekBase = 0; seekThing = COURSE(0x4C, s32) - 1; if (!w || COURSE(0x18, s32) < 1) return;
    for (i = 9; i < 14; i++) wallsOf(w->threes[i], w->nx * w->nz, face, 3000, &walls3, i == 9 ? 0xF0 : 1 << (i - 6));
    for (i = 9; i < 14; i++) wallsOf(w->fours[i], w->nx * w->nz, face + walls3, 1000, &walls4, i == 9 ? 0xF0 : 1 << (i - 6));
    wall.threes = walls3; wall.fours = walls4; wall.three = w->three; wall.four = w->four; seekBase = 0;
}
static s32 same(const f32 *a, const f32 *b) { const u32 *p = (const u32 *)a, *q = (const u32 *)b; return p[0] == q[0] && p[1] == q[1] && p[2] == q[2]; }
static void seek(void) { /* takes away the edges inside flat sides, and one of two that lie on each other */
    s32 left = LOOKS, i, j, k, m, n, all, first = COURSE(0x4C, s32); Shape *q;
    while (left > 0 && seekThing < COURSE(0x48, s32)) {
        q = seekThing < first ? &wall : shapeOf(&COURSE(0x54, Thing *)[seekThing]); all = q ? q->threes + q->fours : 0;
        if (seekFace >= all || seekBase + all > FACES) { seekBase += all; seekFace = 0; seekThing++; left--; continue; }
        if (seekThing >= first) face[seekBase + seekFace] = 0xFF;
        if (face[seekBase + seekFace]) {
            const f32 *a = faceAt(q, seekFace), *v = a + 4; n = seekFace < q->threes ? 3 : 4;
            for (i = 0; i < all; i++) {
                const f32 *b = faceAt(q, i), *w = b + 4; if (i == seekFace || seekThing < first && face[i] >> 4 != face[seekFace] >> 4) continue;
                m = i < q->threes ? 3 : 4;
                for (j = 0; j < n; j++) for (k = 0; k < m; k++) if (same(v + 3 * j, w + 3 * k)) {
                    const f32 *e = v + 3 * ((j + 1) % n);
                    if ((same(e, w + 3 * ((k + 1) % m)) || same(e, w + 3 * ((k + m - 1) % m))) && (i < seekFace || a[1] * b[1] + a[2] * b[2] + a[3] * b[3] > 0.96f)) face[seekBase + seekFace] &= ~(1 << j);
                }
            }
            left -= all;
        }
        seekFace++;
    }
}
static void point(const f32 *p, u32 c) { FIFO.f = p[0]; FIFO.f = p[1]; FIFO.f = p[2]; FIFO.w = c; }
static void mul(const f32 *a, const f32 *b, f32 *o) { s32 i, j; for (i = 0; i < 3; i++) for (j = 0; j < 4; j++) o[4 * i + j] = a[4 * i] * b[j] + a[4 * i + 1] * b[4 + j] + a[4 * i + 2] * b[8 + j] + (j == 3 ? a[4 * i + 3] : 0); }
static f32 deep(const f32 *m, const f32 *p) { return -(m[8] * p[0] + m[9] * p[1] + m[10] * p[2] + m[11]); } /* how far in front of the camera */
enum { FAR = 1800, MOSTLINES = 4000 }; s32 lines; static u32 red;
static u32 see(u32 color, s32 percent_) { return color << 8 | percent_ * 255 / 100; }
static void shapeDraw(const Shape *q, s32 base, const f32 *view, u32 bits) {
    s32 i, j, n;
    for (i = 0; i < q->threes + q->fours && lines < MOSTLINES; i++) {
        u32 f = face[base + i]; const f32 *v; f32 least = FAR; if (!(f & bits) || !(f & 15)) continue;
        v = faceAt(q, i) + 4; n = i < q->threes ? 3 : 4;
        for (j = 0; j < n; j++) { f32 d = deep(view, v + 3 * j); if (d > 0 && d < least) least = d; }
        if (least < FAR) for (j = 0; j < n; j++) if (f >> j & 1) { GXBegin(0xA8, 0, 2); point(v + 3 * j, red); point(v + 3 * ((j + 1) % n), red); lines++; }
    }
}
static void ring(const f32 *at, f32 radius, const f32 *m, s32 a, s32 b, u32 color) { /* a circle in the plane of two of the machine's axes */
    f32 c = 1, s = 0, t, p[3]; s32 i, k; GXBegin(0xB0, 0, 33);
    for (i = 0; i < 33; i++) { for (k = 0; k < 3; k++) p[k] = at[k] + radius * (c * m[4 * k + a] + s * m[4 * k + b]); point(p, color); t = c * 0.98078528f - s * 0.19509032f; s = s * 0.98078528f + c * 0.19509032f; c = t; }
}
static void sphere(const f32 *at, f32 radius, const f32 *m, u32 color) { ring(at, radius, m, 0, 1, color); ring(at, radius, m, 0, 2, color); ring(at, radius, m, 1, 2, color); }
static void solidDraw(const f32 *view, u32 bits) { /* hidden only by what is clearly in front: the shapes often lie a little inside what is seen */
    f32 near[12], m[12]; s32 i, k, base; for (i = 0; i < 12; i++) near[i] = view[i] * 0.94f; /* closer to the eye: that moves nothing on the screen */
    GXSetLineWidth(20, 0); fn_80074918(1, solids < 100 ? 1 : 3, solids < 100); /* see-through: an edge that two faces share is drawn once */ red = see(0xFF1E1E, solids); GXLoadPosMtxImm(near, 0); bits = 0x10 << (bits == 2 ? 1 : bits == 4 ? 2 : bits == 8 ? 3 : 0);
    shapeDraw(&wall, 0, near, bits); base = walls3 + walls4;
    for (i = COURSE(0x4C, s32); i < COURSE(0x48, s32); i++) {
        Thing *t = &COURSE(0x54, Thing *)[i]; Shape *q = shapeOf(t); f32 e, size = 1; if (!q) continue;
        if (t->flags & fn_1_9D260() && base + q->threes + q->fours <= FACES) {
            lbl_8006DAEC();
            if (t->mtx) lbl_8006DBAC(t->mtx);
            else { lbl_8006D7DC(t->at); if (t->rz) mathutil_mtxA_rotate_z(t->rz); if (t->ry) mathutil_mtxA_rotate_y(t->ry); if (t->rx) mathutil_mtxA_rotate_x(t->rx); lbl_8006E13C(t->scale); }
            mul(near, (f32 *)lbl_801A6D00, m); lbl_8006DB30(); for (k = 0; k < 3; k++) if (t->scale[k] > size) size = t->scale[k];
            e = deep(m, q->mid);
            if (e > -q->radius * size && e < FAR + q->radius * size) { GXLoadPosMtxImm(m, 0); shapeDraw(q, base, m, 0xF0); }
        }
        base += q->threes + q->fours;
    }
}
static void outlines(void) {
    f32 a, b, c, d, view[12]; const f32 *eye = (f32 *)lbl_801A6D00 + 12; s32 i, k; u32 bits = fn_1_9D260();
    if (!display() || !lbl_1_bss_3BE0 || lbl_1_bss_3C2A != 0x28 && lbl_1_bss_3C2A != 0x29 || !solids && !hitbox && !ball) return;
    if (solids) { if (!sought) seekStart(); seek(); }
    get_perspective(&a, &b, &c, &d); for (i = 0; i < 12; i++) view[i] = eye[i];
    rects(); set_perspective(a, b, c, d);
    if (solids) { lines = 0; solidDraw(view, bits); }
    if (hitbox || ball) {
        u8 *car = fn_1_86254(0); f32 p[4][3];
        if (car) { /* over the machine, so that both can be seen */
            const f32 *at = (f32 *)(car + 0x7C), *turn_ = (f32 *)(car + 0xEC) /* the one the game tests with, not the one it draws with */; static const u8 ROUND[5] = {0, 1, 3, 2, 0};
            GXLoadPosMtxImm(view, 0); GXSetLineWidth(9, 0); fn_80074918(0, 7, 0);
            if (ball) { sphere(at, *(f32 *)(car + 0x584), turn_, see(0xFFE61E, ball)); if (lbl_1_bss_3C30[9] > 1) sphere(at, *(f32 *)(car + 0x510), turn_, see(0x3CA0FF, ball)); }
            for (i = 0; i < 4; i++) { const f32 *v = (f32 *)(car + 0x3B4 + 0x30 * i); for (k = 0; k < 3; k++) p[i][k] = turn_[4 * k] * v[0] + turn_[4 * k + 1] * v[1] + turn_[4 * k + 2] * v[2] + at[k]; }
            if (hitbox) { GXSetLineWidth(14, 0); GXBegin(0xB0, 0, 5); for (i = 0; i < 5; i++) point(p[ROUND[i]], see(0x28FF50, hitbox)); }
        }
    }
    GXSetLineWidth(6, 0); debug_draw_end();
}
static void numbers(s32 car);
static void picture(void) { /* the viewer leaves the display out, and every part of it switched off */
    s32 on = viewing() && !away && lbl_1_bss_3C2A >= 0x28 && lbl_1_bss_3C2A <= 0x29;
    if (on && hudHere) { if (part[P_SPEED].size) lbl_1_bss_1160[1] = lbl_1_bss_1160[2] = 0; /* not one speed over the other */ lbl_1_bss_3C10 = 0; *(u32 *)lbl_1_data_3D544 = HUDWORD; fn_1_37AA8(); lbl_1_bss_3C10 = 1; *(u32 *)lbl_1_data_3D544 = 0; }
    else { fn_1_37AA8(); if (on) numbers(0); }
}
static void frameDraw(void) {
    if (!shown) {
        picture(); trailDraw(); outlines();
        if (hush) { ticksKeep(); for (s32 i = 0; i < 3; i++) clock[i]++; lbl_1_bss_26B50 = 1; } /* the next frame stands still: the pads keep what they have for the one after */
        return;
    }
    lbl_1_bss_26B50 = 1; picture(); trailDraw(); outlines(); lbl_1_bss_26B50 = hush; /* 0: the pads are read afresh for the next frame */
    if (frozen && !panel) { if (wait) bar(); else shapes(); }
}
static s32 ours; static void boxes(void);
static void raceDraw(void) { frameDraw(); if (ours) boxes(); ours = 0; }
/* The starting signal's screens show a film. The game drops it from memory when the countdown is over, which would make states from the
   start useless later, so build.py takes that call out and the film goes when the race is left. */
static void raceExit(void) { s32 drop = hudHere; hudHere = 0; if (lbl_1_bss_53F4 != GAME) again = 0; silence(0); filmDrop(); statesDrop(); exits++; fn_1_37E98(); if (drop) fn_1_48140(HUD); racing = 0; learnExit(); }
static void phaseExit(void) { /* from a race back to its start, or on to the next course: the states of this course are of no use on the next */
    s32 to = lbl_1_bss_50E8;
    if (to >= 0x24 && to <= 0x28) {
        filmDrop(); dirty = marked && watching();
        if (to < 0x28) statesDrop();
    }
    lastTo = to; phaseOut[lbl_1_bss_3C2A - 0x28]();
}
static void raceInit(void) { inits++; trainClear(); dirty = marked && watching(); lastPort = -1; statesDrop(); rewoundAt = keep = 0; frozen = before = shown = panel = wait = held = hush = quiet = credit = late = 0; course = -1; learnInit(); if (again) setUp(); else pend = 0; if (again && seeded) lbl_801A63C0 = toSeed; again = seeded = 0; raceSeed = lbl_801A63C0; fn_1_36330(); if (viewing()) { u32 most; hintFor = 300; largest(&most); if (most > HUDROOM && !fn_1_485A8(HUD)) { fn_1_47F74(HUD); hudHere = fn_1_485A8(HUD); } } }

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
/* The boost trainer. After a boost the game waits 0-10 frames, by the speed, before the next one can start; a press in that wait makes it
   longer (fn_1_26F34). Best is: hold A to the last frame of the boost, let go for exactly the wait, then A and boost on the first frame after it.
   0 is the last frame of the boost; the marks are the frames of the three inputs, `off` how far they were from the best ones. */
enum { NOTYET = 999, MISSED = 998, NEEDLESS = 997 };
s32 off[3], tries, wait_, since /* frames from the boost's end */; static s32 mark[3], judging, clockT, endAt, upAt, boostAt, flashFor; static u32 flash; static u8 hadBoost, hadA, hadY, nextY;
static u32 grade(s32 v) { v = v < 0 ? -v : v; return v == 0 ? 0x30F050FF : v <= 2 ? 0xFFE030FF : v < NEEDLESS || v == MISSED ? 0xFF4038FF : 0x767C86FF; }
static void trainClear(void) { judging = hadBoost = hadA = hadY = nextY = flashFor = 0; upAt = boostAt = -NOTYET; for (s32 i = 0; i < 3; i++) off[i] = NOTYET; }
static void judge(s32 i, s32 when, s32 best) { off[i] = when - best; mark[i] = when; flash = grade(off[i]); flashFor = 20; }
static s32 natural(const u8 *c) { return within((*(const f32 *)(c + 0x17C) - 1260.0f) / 60.0f, 0, 10); }
static void trainStep(void) { /* after every frame of the race */
    const u8 *c = fn_1_86254(0); s32 boost, a, y, i, port = viewing() || lastPort < 0 ? 0 : lastPort; if (!c || !train || lbl_1_bss_3C2A != 0x29) { trainClear(); return; }
    boost = c[0x18A]; a = *(const f32 *)(c + 0x200) > 0; y = nextY; nextY = lbl_1_bss_A88[port].requests & 0x40; clockT++; /* what this frame used: the pads read now are the next one's */ if (flashFor) flashFor--;
    if (!a && hadA) upAt = clockT; if (y && !hadY && (hadBoost || !boost)) boostAt = clockT; /* not the press that starts a boost */
    if (hadBoost == 1 && !boost && c[0x217]) { /* the last frame of a boost; one cut short by a crash does not count */
        endAt = clockT; judging = 1; tries++; wait_ = clockT - boostAt > 6 ? *(const s16 *)(c + 0x4C6) : natural(c); for (i = 0; i < 3; i++) off[i] = NOTYET;
        if (!wait_) off[0] = off[1] = NEEDLESS; else if (!a) judge(0, upAt - endAt, 1);
        if (clockT - boostAt < 20) judge(2, boostAt - endAt, wait_ + 1);
    } else if (judging == 1) {
        since = clockT - endAt;
        if (off[0] == NOTYET && !a && hadA) judge(0, since, 1);
        if (off[1] == NOTYET && off[0] != NOTYET && a && !hadA) judge(1, since, wait_ + 1);
        if (off[2] == NOTYET && y && !hadY) judge(2, since, wait_ + 1);
        if (boost) { judging = 2; for (i = 0; i < 2; i++) if (off[i] == NOTYET) { off[i] = MISSED; flash = grade(MISSED); flashFor = 20; } }
        else if (since > 90) judging = 2;
    }
    if (judging == 2 && boost && boost <= lead) judging = 0;
    hadBoost = boost; hadA = a; hadY = y;
}

/* Speed, energy, lap and times: the game puts them into its list of flat pictures; what a part has added is then made bigger or smaller
   towards its corner of the screen, or taken out again. */
static u32 listFrom; static u8 busy[64];
static void partBegin(void) { s32 i; listFrom = lbl_1_bss_646D2; for (i = 0; i < 64; i++) busy[i] = lbl_1_bss_4C688[i].active; }
static void resize(Packet *p, f32 k, f32 x, f32 y, f32 dx, f32 dy) { if (p->flags & 0x2000000) return; /* only the colours of the minimap */ p->x = x + dx + (p->x - x) * k; p->y = y + dy + (p->y - y) * k; p->scale_x *= k; p->scale_y *= k; }
static void partEnd(s32 which) {
    const Piece *q = &part[which]; s32 i, x = PART[which].x, y = PART[which].y; f32 k = q->size * 0.01f;
    if (!display() || q->size == 100 && !q->x && !q->y && layout) return;
    if (!q->size) { lbl_1_bss_646D2 = listFrom; for (i = 0; i < 64; i++) if (!busy[i]) lbl_1_bss_4C688[i].active = 0; return; }
    for (i = listFrom; i < lbl_1_bss_646D2; i++) resize(&lbl_1_data_1C504[i], k, x, y, q->x, q->y);
    for (i = 0; i < 64; i++) if (!busy[i] && lbl_1_bss_4C688[i].active) { resize(&lbl_1_bss_4C688[i].p, k, x, y, q->x, q->y); if (!layout) lean(&lbl_1_bss_4C688[i].p, EDGE[which]); }
    if (!layout) leanFrom(listFrom, EDGE[which]);
}
#define AS(which, call) { partBegin(); call; partEnd(which); }
static void numbers(s32 car);
static void faceDraw(const void *at, u32 n, s32 race) AS(P_FACE, fn_1_C8294(at, n, race))
static void mapDraw(void) {
    s16 *scene = (s16 *)lbl_1_bss_960_, was = *scene; u32 *word = (u32 *)lbl_1_data_3D544;
    if (!viewing()) AS(P_MAP, fn_1_79654())
    else if (hudHere && !away && lbl_1_bss_3C2A >= 0x28) { u8 *cam = lbl_1_bss_F68 + 0x48, way = *cam; partBegin(); *scene = GAME; *word = HUDWORD; *cam = 0; fn_1_79654(); *cam = way; *word = 0; *scene = was; partEnd(P_MAP); } /* it only works in a race */
}
static void speedDraw(s32 a) {
    AS(P_SPEED, fn_1_CADC4(a) ; if (flashFor && train & 2) for (s32 i = listFrom; i < lbl_1_bss_646D2; i++) { lbl_1_data_1C504[i].rest[1] = flash; lbl_1_data_1C504[i].rest[2] = flash & ~0xFF; })
    if (display() && *(u32 *)lbl_1_data_3D544 >> 27 & 1) numbers(a); }
static void energyDraw(s32 a) AS(P_METER, fn_1_C8DC0(a))
static void placeDraw(s32 a) AS(P_PLACE, fn_1_CA2A4(a))
static void lapDraw(s32 a, s32 b, s32 c, s32 d) AS(P_LAP, fn_1_CC280(a, b, c, d))
static void timeDraw(s32 a, s32 b, s32 c, s32 d, s32 f) AS(P_TIME, fn_1_CBC24(a, b, c, d, f))
static void lapTimeDraw(s32 a, s32 b, s32 c) AS(P_TIME, fn_1_CB424(a, b, c))
static void lapTimesDraw(s32 a, s32 b) AS(P_TIME, fn_1_CB028(a, b))
static void starsDraw(s32 a, s32 b, s32 c) AS(P_TIME, fn_1_CAB38(a, b, c)) /* rivals thrown off the track, under the times */

/* Our own parts: what jagg's scripts for BizHawk show, from the same places in the machine's data. */
static const Color GLOW = {16, 72, 255, 0}, GREEN = {40, 235, 70, 0}, YELLOW_ = {255, 235, 60, 0}, OFF = {146, 150, 158, 0}, DARK = {70, 0, 0, 0}, BLACK = {0, 0, 0, 0};
static const Piece *at; static f32 px, py, pk, pe; /* the part being drawn: its place and scale */
static void slant(const Packet *p, f32 *v) { f32 mid = (v[1] + v[7]) * 0.5f; s32 i; for (i = 0; i < 4; i++) v[i * 3] += (mid - v[i * 3 + 1]) * 0.2f; }
static s32 begin(s32 which) { at = &part[which]; if (!at->size) return 0; pe = EDGE[which]; pk = at->size * 0.01f; px = PART[which].x + at->x; py = PART[which].y + at->y; return 1; }
static void look(s32 font, f32 size, f32 z, const Color *c, f32 x, f32 y) { fn_1_49410(); fn_1_494DC(font); if (font == 0x2A) { fn_1_49590(0.4f); fn_1_495B0(0x80000000); } fn_1_4954C(z); fn_1_495C8(8); fn_1_4955C(size, size); fn_1_49514(c); fn_1_496FC(x, y); }
static void label(f32 x, f32 y, f32 size, const Color *c, const Color *edge, s32 font, const char *s) { /* one line of text with an edge; the fonts have no colon: two points */
    u32 from = lbl_1_bss_646D2, i; s32 pass; x = px + x * pk; y = py + y * pk; size *= pk;
    for (pass = 0; pass < 3; pass++) {
        if (pass < 2 && lbl_1_bss_646D2 > 800) continue; /* the list has 1024 places: no edges when it fills up */
        f32 o1 = size < 0.45f ? 0.5f : font == 5 ? 0.75f : 1, off = pass == 0 ? o1 : pass == 1 ? -o1 : 0, tight = *s < 'A' ? -3 * size : 0, z = pass < 2 ? 0.056f : 0.05f, xx = x + off, yy = y + off; const Color *k = pass < 2 ? edge : c; const char *q = s; char t[40], *o;
        while (*q) {
            if (*q == ':') { look(0x2A, size, z, k, xx, yy - size * (font == 5 ? 2 : 0)); fn_1_4A0D8("."); look(0x2A, size, z, k, xx, yy - size * 9); fn_1_4A0D8("."); xx += size * 9; q++; tight = -3 * size; continue; }
            for (o = t; *q && *q != ':';) *o++ = *q++; *o = 0;
            { f32 w; look(font, size, z, k, xx, yy); w = fn_1_4B068(t); look(font, size, z, k, xx, yy); if (font == 0x2A) fn_1_4966C(tight, 0); fn_1_4A0D8(t); xx += w; }
        }
    }
    leanFrom(from, pe);
    if (font == 0x2A) for (i = from; i < lbl_1_bss_646D2; i++) { lbl_1_data_1C504[i].flags |= 0x4000000; lbl_1_data_1C504[i].rest[7] = (u32)slant; }
}
static char *real(char *o, f32 v, s32 digits) { /* a number with a point */
    f32 half = 0.5f; s32 i, n; if (v < 0) { *o++ = '-'; v = -v; } for (i = 0; i < digits; i++) half *= 0.1f; v += half; if (!(v < 1e9f)) return put(o, "---");
    n = v; o = number(o, n); v -= n; *o++ = '.'; for (i = 0; i < digits; i++) { v *= 10; n = v; *o++ = '0' + within(n, 0, 9); v -= n; } *o = 0; return o;
}
static void row(s32 i, const Color *c, const char *name, f32 v, s32 digits) { char s[40], *o = put(s, name); if (digits < 0) { whole(o, v)[0] = 0; } else real(o, v, digits); label(0, 7 + i * 16.4f, 0.55f, c, c == &WHITE ? &GLOW : c == &RED ? &DARK : &BLACK, 0x2A, s); }
static f32 root(f32 v) { f32 r = v > 1.0f ? v * 0.5f : 1.0f; s32 i; for (i = 0; i < 20; i++) r = (r + v / r) * 0.5f; return v > 0 ? r : 0; }
static s32 padPort(void) { return lastPort < 0 ? 0 : lastPort; }
static const PadControl *pressed(void) { return viewing() ? &taken : &lbl_1_bss_A88[padPort()]; }
static s32 stickOf(s32 v) { return v >= 100 ? 75 : v <= -100 ? -75 : v ? v * 63 / 100 + (v > 0 ? 6 : -6) : 0; }
static const PadRaw *rawPad(void) { /* of a replay: 0-100 as the machine took it, back to what the controller gives; both triggers leave only a mark */
    static PadRaw r; s32 side = taken.side; if (!viewing()) return &lbl_1_bss_9C8[padPort()];
    r.x = stickOf(taken.pitch); r.y = stickOf(taken.steer); r.right = side > 0 ? 16 + side * 184 / 100 : 0; r.left = side < 0 ? 16 - side * 184 / 100 : 0; if (taken.requests & 0x10) r.left = r.right = 200;
    return &r;
}
static s32 redPart(const u8 *c, f32 *u, f32 *end) { *u = lead > 40 ? 285.0f / (lead + 17) : 5; *end = 120 - (lead + 17) * *u * 0.5f + (lead + 1) * *u; return judging ? wait_ : c ? natural(c) : 0; } /* the trainer's meter: frames in which A is let go, pixels a frame, where they begin */
static void numbers(s32 car) {
    const u8 *c = fn_1_86254(car); const f32 *f = (const f32 *)c, *g; const u8 *rec; const PadRaw *raw = rawPad(); const PadControl *in = pressed(); char s[40]; u8 air;
    if (!c || lbl_1_bss_3C2A < 0x28 || lbl_1_bss_3C2A > 0x29) return;
    if (hintFor > 0 && viewing()) { px = py = 0; pk = 1; pe = 320; label(200, 440, 0.6f, &WHITE, &BLACK, 0x2A, "X  Screen Display      Y  Hide"); }
    ours = 1; air = c[0x247]; rec = *(const u8 *const *)(c + 0x49C); g = (const f32 *)rec;
    if (begin(O_TRIGGER)) { number(put(s, "L:"), raw->left)[0] = 0; label(0, 8, 0.62f, &WHITE, &BLACK, 5, s); number(put(s, "R:"), raw->right)[0] = 0; label(55, 8, 0.62f, &WHITE, &BLACK, 5, s); }
    if (begin(O_STICK)) { number(put(s, "X:"), raw->x + 128)[0] = 0; label(0, 7, 0.55f, &WHITE, &BLACK, 5, s); number(put(s, "Y:"), raw->y + 128)[0] = 0; label(53, 7, 0.55f, &WHITE, &BLACK, 5, s); }
    if (begin(O_BUTTON)) {
        label(0, 8, 0.82f, in->accel ? &WHITE : &OFF, &BLACK, 5, "ACCEL"); label(0, 23.5f, 0.82f, in->requests & 0x40 ? &WHITE : &OFF, &BLACK, 5, "BOOST");
        label(0, 39, 0.82f, in->requests & 0x80 ? &WHITE : &OFF, &BLACK, 5, "SIDE ATK"); label(0, 54.5f, 0.82f, in->brake ? &WHITE : &OFF, &BLACK, 5, "BRAKE");
    }
    if (begin(O_GRIP)) {
        label(0, 8, 0.62f, air & 4 ? &RED : &GREEN, air & 4 ? &DARK : &BLACK, 0x2A, air & 4 ? "Grip:N" : "Grip:Y"); label(0, 24, 0.62f, (air & 0x14) == 0x14 ? &GREEN : &RED, (air & 0x14) == 0x14 ? &BLACK : &DARK, 0x2A, (air & 0x14) == 0x14 ? "QT:Y" : "QT:N");
        label(0, 40, 0.62f, air & 8 ? &GREEN : air & 2 ? &YELLOW_ : &RED, air & 10 ? &BLACK : &DARK, 0x2A, air & 8 ? "Airborne" : air & 2 ? "1/2 Airborne" : "On ground");
    }
    if (begin(O_BOOST)) {
        s32 wait_ = c[3] & 0x20 && !c[0x18A] ? within((f[0x17C / 4] - 1260.0f) / 60.0f, 0, 10) : 0;
        row(0, &WHITE, "Boost left: ", f[0x184 / 4] * 6.0f, 1); row(1, &WHITE, "Strength: ", f[0x228 / 4], 1); row(2, &WHITE, "Boost dur: ", c[0x18A], -1); row(3, &WHITE, "Boost delay: ", *(const s16 *)(c + 0x4C6), -1);
        if (wait_) { put(number(put(s, "Delay: "), wait_), "f"); label(0, 7 + 4 * 16.4f, 0.55f, &RED, &DARK, 0x2A, s); }
    }
    if (begin(O_224)) { label(0, 9, 0.5f, &WHITE, &GLOW, 0x2A, "Speed 224:"); real(s, f[0x224 / 4], 2); label(94, 6, 0.85f, &WHITE, &GLOW, 0x2A, s); }
    if ((train & 1 || moving == O_TIMING + 1) && begin(O_TIMING)) for (s32 i = 0; i < 3; i++) {
        char *o = s; s32 v = off[i], n = v < 0 ? -v : v; u32 g = grade(v); Color k; k.r = g >> 24; k.g = g >> 16; k.b = g >> 8; k.a = 0;
        if (!i) { f32 u, end; s32 w = redPart(c, &u, &end); if (w) label(end + w * u * 0.5f - 23, 23, 0.36f, &WHITE, &BLACK, 0x2A, "Release A"); } /* under the red part of the meter */
        if (n >= NEEDLESS) put(o, v == MISSED ? "Missed" : "- -"); else if (!v) put(o, "Perfect"); else put(number(o, n), v < 0 ? " early" : " late");
        label(i * 82 + 2, 33, 0.42f, &k, &BLACK, 0x2A, s);
    }
    if (begin(O_ENERGY)) row(0, c[1] & 0x80 ? &RED : c[0x18B] ? &YELLOW_ : &WHITE, "Energy: ", f[0x184 / 4], 3);
    if (begin(O_CHECK) && rec) {
        s32 a1 = *(const s32 *)(rec + 0x9C), a2 = *(const s32 *)(rec + 0xB8); char *o;
        row(0, &WHITE, "G Checkpoint: ", *(const s32 *)(rec + 0x120) + g[0x130 / 4], 3); o = real(put(s, "A Checkpoint: "), a1 + g[0xC8 / 4], 3); real(put(o, " / "), (air & 8 ? a2 : *(const s32 *)(c + 0x1CC)) + g[0xE8 / 4], 3);
        label(0, 23.4f, 0.62f, a1 == a2 ? &WHITE : &RED, a1 == a2 ? &GLOW : &DARK, 0x2A, s);
    }
    if (begin(O_YAW)) { row(0, &WHITE, "Yaw 1: ", f[0x10C / 4], 5); row(1, &WHITE, "Yaw 2: ", f[0x11C / 4], 5); }
    if (begin(O_PACE)) { f32 x = f[31] - f[34], y = f[32] - f[35], z = f[33] - f[36]; row(0, &WHITE, "Hori. Speed: ", root(x * x + z * z), 3); row(1, &WHITE, "Vert. Speed: ", y, 3); row(2, &WHITE, "Total Speed: ", root(x * x + y * y + z * z), 3); }
    if (begin(O_SPOT)) { row(0, &WHITE, "E/W pos: ", f[31], 3); row(1, &WHITE, "S/N pos: ", f[33], 3); row(2, &WHITE, "Height: ", f[32], 3); }
}
static void bar2(f32 x, f32 y, f32 w, f32 h, u32 c) { s32 a = narrow(px + x * pk, pe) + 0.5f, b = py + y * pk + 0.5f, r = narrow(px + (x + w) * pk, pe) + 0.5f, d = py + (y + h) * pk + 0.5f; if (r > a && d > b) rectAt(a, b, r - a, d - b, c); }
static void timeline(void) { /* 5 pixels a frame or fewer: `lead` frames of the boost and 17 after it, around the middle of the part */
    const u8 *c = fn_1_86254(0); s32 i, left = c ? c[0x18A] : 0, w, now = judging == 1 ? since : !judging && left ? -left : NOTYET;
    f32 u, end, go, all, x; w = redPart(c, &u, &end); all = (lead + 17) * u; x = 120 - all * 0.5f; go = end + w * u;
    bar2(x - 4, -5, all + 8, 24, 0x00000090);
    for (i = 0; i < 3; i++) if (off[i] < NEEDLESS || off[i] == MISSED) bar2(i * 82, 35, 76, 4, grade(off[i])); /* seen from the corner of the eye */
    bar2(x, 0, all, 14, 0x1C5A8CFF); bar2(end, 0, go - end, 14, 0x8C2018FF); bar2(go, -3, u, 20, 0x30F050FF); /* hold A, let go, now */
    for (i = 0; i < 3; i++) if (off[i] < NEEDLESS && judging) bar2(x + (within(mark[i], -lead, 16) + lead) * u + 1, i == 2 ? 7 : 0, 3, 7, i == 0 ? 0xFFFFFFFF : i == 1 ? 0xFFE030FF : 0xFF60FFFF);
    if (now >= -lead && now <= 16) bar2(x + (now + lead) * u, -4, 5, 22, 0xFFFFFFFF);
}
static void frame(f32 x, f32 y, f32 w, f32 h) { bar2(x, y, w, h, 0x00000070); bar2(x, y, w, 1.5f, 0xFFFFFFFF); bar2(x, y + h - 1.5f, w, 1.5f, 0xFFFFFFFF); bar2(x, y, 1.5f, h, 0xFFFFFFFF); bar2(x + w - 1.5f, y, 1.5f, h, 0xFFFFFFFF); }
static void boxes(void) {
    const PadRaw *raw = rawPad(); f32 x, y; s32 i; /* full where the game takes it as full (pad_update_axes): triggers 16 to 200, stick 75 */
    rects();
    if (begin(O_TRIGGER)) { frame(0, 17, 50, 15); frame(55, 17, 50, 15); x = within(raw->left - 16, 0, 184) * 47 / 184.0f; bar2(48.5f - x, 18.5f, x, 12, 0x8C9099FF); bar2(56.5f, 18.5f, within(raw->right - 16, 0, 184) * 47 / 184.0f, 12, 0x8C9099FF); }
    if ((train & 1 || moving == O_TIMING + 1) && begin(O_TIMING)) timeline();
    if (begin(O_STICK)) {
        frame(0, 16, 93, 83); bar2(46, 17.5f, 1, 80, 0xB8BCC4C0); bar2(1.5f, 57, 90, 1, 0xB8BCC4C0);
        x = within(raw->x, -75, 75) * 43 / 75.0f; y = within(raw->y, -75, 75) * -38 / 75.0f; for (i = 1; i < 16; i++) bar2(46.5f + x * i / 16 - 1, 57.5f + y * i / 16 - 1, 2, 2, 0xFFFFFFFF); bar2(46.5f + x - 2.2f, 57.5f + y - 2.2f, 4.4f, 4.4f, 0xFFFFFFFF);
    }
    debug_draw_end();
}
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
    turn(fn_1_37E98, 267, fn_80008BEC, recordKeep); DCStoreRange(fn_1_37E98, 0x42C); ICInvalidateRange(fn_1_37E98, 0x42C);
    turn(fn_1_3B11C, 400, fn_1_31C3C, goalRecords);
    turn(fn_1_F3BC0, 600, fn_1_154CD0, replayKeep); turn(fn_1_154D84, 40, fn_80008BA8, replayTake);
    DCStoreRange(fn_1_F3BC0, 2400); ICInvalidateRange(fn_1_F3BC0, 2400); DCStoreRange(fn_1_154D84, 160); ICInvalidateRange(fn_1_154D84, 160);
    DCStoreRange(fn_1_3F038, 160); ICInvalidateRange(fn_1_3F038, 160); DCStoreRange(fn_1_3B11C, 1600); ICInvalidateRange(fn_1_3B11C, 1600);
    turn(fn_1_4017C, 42, fn_1_FA070, masterWon); turn(fn_1_40224, 32, fn_1_F9FEC, diamondWon); DCStoreRange(fn_1_4017C, 0x128); ICInvalidateRange(fn_1_4017C, 0x128);
    turn(fn_1_C6F8C, 166, fn_1_C8294, faceDraw); DCStoreRange(fn_1_C6F8C, 0x298); ICInvalidateRange(fn_1_C6F8C, 0x298);
    { static void *const OWN[][2] = {{fn_1_CADC4, speedDraw}, {fn_1_C8DC0, energyDraw}, {fn_1_CC280, lapDraw}, {fn_1_CBC24, timeDraw}, {fn_1_CB424, lapTimeDraw}, {fn_1_CB028, lapTimesDraw}, {fn_1_CAB38, starsDraw}, {fn_1_CA2A4, placeDraw}};
      for (i = 0; i < N(OWN); i++) turn(fn_1_C72D4, 86, OWN[i][0], OWN[i][1]); DCStoreRange(fn_1_C72D4, 0x158); ICInvalidateRange(fn_1_C72D4, 0x158); }
    { u8 *loop = (u8 *)fn_1_634 - 0x200; turn(loop, 128, fn_1_79654, mapDraw); DCStoreRange(loop, 0x200); ICInvalidateRange(loop, 0x200); } /* the main loop */
    turn(fn_1_395CC, 421, fn_1_A1DCC, musicStart); DCStoreRange(fn_1_395CC, 0x694); ICInvalidateRange(fn_1_395CC, 0x694); turn(fn_1_A0978, 75, fn_1_A24CC, musicLast); DCStoreRange(fn_1_A0978, 0x12C); ICInvalidateRange(fn_1_A0978, 0x12C);
    lbl_1_bss_3DFF4 = ROOM - 1; lbl_1_data_5ED0[PRACTICE_ITEM] = "Practice Settings"; unlockSet(1); layoutSet(0);
    turn(fn_1_36330, 473, fn_1_E9770, ghostStart); DCStoreRange(fn_1_36330, 0x764); ICInvalidateRange(fn_1_36330, 0x764); turn(fn_1_E9770, 270, fn_1_4630, ghostRoom); DCStoreRange(fn_1_E9770, 0x438); ICInvalidateRange(fn_1_E9770, 0x438);
    { static u32 w; jump(fn_1_EB080, ghostMode, &w); }
    { const Module *m = *(const Module **)0x800030C8; u8 *free_; while (m->id != 77) m = m->next; free_ = *(u8 **)((u8 *)m + 0x24); file = (File *)free_; face = free_ + FILES * sizeof(File); } /* the list of this module's links is of no use any more: 29 KB */
    OSReport("GX PRACTICE %d\n", turned);
}
void _epilog(void) {}
void _unresolved(void) {}
