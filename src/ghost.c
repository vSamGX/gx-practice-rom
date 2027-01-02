/* ---------- a ghost in Practice ---------- */
/* The game can race ghosts only in Time Attack, where the selection screens put them at 0xF24000 in the sound memory. fn_1_E9770 takes them from there
   when a race begins; with the number 2 (Time Attack) for the kind of race it does so in Practice too, and draws and moves them by itself.
   Ghost files hold places (16 bytes each, 1000 at most). Replay files hold buttons: such a replay is played once at high speed in the
   game's own viewer (scene 12), and the way of its first machine is written down in the form of a ghost file.
   fz.brave.pak on the disc (tools/make_brave.py): replays of the player Brave, each with its ghost ready made. 0x400 bytes: the list; the ghosts; the replays. */
typedef struct { u32 at, size; u8 course, car; u16 parts; u32 ms; } Packed;
enum { FILES = 60, GHOSTSIZE = 0x3EC0, GHOSTAT = 0xF24000, NOTES = 1000, K_STAFF = 1, K_GHOST, K_REPLAY, K_BRAVE, PACKED = 0x400 };
typedef struct { u8 car, course, a[2], own, part[3], name[16]; u16 count, b; u8 c[8], min, sec; u16 ms; } GhostHead;
typedef struct { u8 frames; s8 lap; u8 ry, rx; s16 rz; u16 way; u32 at[2]; } GhostNote;
typedef struct { s32 chan, no, at, size; u32 block[2]; } CardFile; typedef struct { char name[32]; u32 size, time; u8 rest[0x50]; } CardStat;
s32 CARDMount(s32, void *, void *), CARDUnmount(s32), CARDOpen(s32, const char *, CardFile *), CARDClose(CardFile *), CARDRead(CardFile *, void *, s32, s32), CARDGetStatus(s32, s32, CardStat *);
typedef struct { u8 kind, slot, no, course; s16 car; u16 parts; u32 ms; } File; static File *file; s32 files, racing /* the ghost that runs in this race */, trail = 1, trailWide = 100, trailSolid = 75 /* % */, trailStay /* seconds after the ghost went by, 0: for ever */, learn /* 1 to the viewer, 2 there, 3 back */, learnt, learnFrom; static s32 backCourse, trouble, watch /* only look at the replay */;
static s32 courseOk(s32 c) { s32 i; for (i = 0; i < 26 && CUPS[i] != c; i++); return i < 26; }
static s32 ghostOk(const GhostHead *h) { return h->count > 1 && h->count <= NOTES && courseOk(h->course) && (h->own ? h->part[0] < 25 && h->part[1] >= 25 && h->part[1] < 50 && h->part[2] >= 50 && h->part[2] < 75 : h->car < OWN); }
static s32 cardOn(s32 chan, void *work) { s32 r, t = OSGetTick(); do r = CARDMount(chan, work, 0); while (r == -1 && OSGetTick() - t < 81000000); if (!r) return 1; CARDUnmount(chan); return 0; }
static u32 cardRead(CardFile *f, void *to, s32 n, s32 at_) { s32 r, t = OSGetTick(); do r = CARDRead(f, to, n, at_); while (r == -1 && OSGetTick() - t < 81000000); return !r; }
static s32 packRead(void *to, u32 n, u32 at_) { u32 disc[32]; if (!fn_1_45730("fz.brave.pak", disc)) return 0; DCFlushRange(to, n); fn_1_458A0(disc, to, n, at_); fn_1_45850(disc); return 1; }
static void fileNew(s32 *n) { File x = file[files]; s32 i = files++; if (x.course == lbl_1_bss_3C30[6]) { for (; i > *n; i--) file[i] = file[i - 1]; file[(*n)++] = x; } } /* those of this track first */
static void filesLook(void) { /* the ghosts and replays on both memory cards, those of this track first. The end of the free memory serves for it */
    u32 most; u8 *work = largest(&most), *b; s32 c, no, i, n = 0;
    files = 0; if (most < 0x10000) return; work = (u8 *)((u32)(work - 0xB000) & ~31); b = work + 0xA000;
    if (packRead(b, PACKED, 0)) { const Packed *q = (const Packed *)b; for (; q->size; q++) { File *f = &file[files]; f->kind = K_BRAVE; f->no = files; f->course = q->course; f->car = q->car; f->parts = q->parts; f->ms = q->ms; fileNew(&n); } }
    for (c = 0; c < 2; c++) {
        if (!cardOn(c, work)) continue;
        for (no = 0; no < 127 && files < FILES; no++) {
            CardStat s; CardFile f; s32 kind; const u8 *d = b + 0x60; u32 p = 8 + 7; const GhostHead *h = (const GhostHead *)d;
            if (CARDGetStatus(c, no, &s) || s.name[0] != 'f' || s.name[1] != 'z') continue;
            kind = s.name[2] == 'g' ? K_GHOST : s.name[2] == 'r' ? K_REPLAY : 0; if (!kind || s.size < 0x4000 || CARDOpen(c, s.name, &f)) continue;
            i = cardRead(&f, b, 0x200, 0x2000); CARDClose(&f); if (!i) continue;
            i = files; file[i].kind = kind; file[i].slot = c; file[i].no = no; file[i].parts = 0; file[i].ms = 0;
            if (kind == K_GHOST) {
                if (!ghostOk(h)) continue;
                file[i].course = h->course; file[i].car = h->own ? GARAGE : h->car; if (h->own) file[i].parts = MIX(h->part[0], h->part[1], h->part[2]); file[i].ms = h->min * 60000 + h->sec * 1000 + h->ms;
            } else { file[i].course = fn_1_F453C(d, &p, 6); p += 32 + 32 + 5 + 3 + 2 + 1 + 7 + 1; file[i].car = fn_1_F453C(d, &p, 6); if (!courseOk(file[i].course)) continue; }
            fileNew(&n);
        }
        CARDUnmount(c);
    }
}
static u32 timeOf(const GhostHead *h) { return h->min * 60000 + h->sec * 1000 + h->ms; }
static s32 ghostKeep(const u8 *d) { /* a ghost file's data goes into the sound memory; the number of its place */
    const GhostHead *h = (const GhostHead *)d; s32 k; if (!ghostOk(h)) return 0;
    k = place(GHOSTSIZE); if (!k) return 0;
    carry(0, (void *)d, blob[k - 1].at, GHOSTSIZE); blob[k - 1].course = h->course; blob[k - 1].car = h->own ? GARAGE : h->car; blob[k - 1].parts = h->own ? MIX(h->part[0], h->part[1], h->part[2]) : 0; blob[k - 1].seed = timeOf(h); return k;
}
static s32 ghostPick(s32 i) { /* 1: the ghost is here, 2: the replay is here and has to be played, 0: it did not work */
    u32 most; u8 *end, *work; s32 ok = 0, k = 0; jobDrop(); end = (u8 *)((u32)largest(&most) & ~31);
    if (i < 0) { /* the game's own staff ghost of this track, from the disc */
        char path[40], *o = put(path, "staff_ghost/ghost"); u32 disc[32]; put(number(o, newCourse < 0 ? lbl_1_bss_3C30[6] : newCourse), ".dat"); if (most < 0x5000) return 0; work = end - 0x4000;
        if (!fn_1_45730(path, disc)) return 0;
        DCFlushRange(work, 0x4000); fn_1_458A0(disc, work, 0x3EC0, 0); fn_1_45850(disc); k = ghostKeep(work);
    } else if (file[i].kind == K_BRAVE) {
        const Packed *q; u32 n; if (most < 0x10000) return 0; work = end - 0x4000;
        if (!watch) { if (packRead(work, GHOSTSIZE, PACKED + file[i].no * GHOSTSIZE)) k = ghostKeep(work); }
        else if (packRead(work, PACKED, 0)) { q = (const Packed *)work + file[i].no; n = q->size; if (n + 0x5000 < most && packRead(work - n, n, q->at) && (k = place(n))) { carry(0, work - n, blob[k - 1].at, n); tape = k; return 2; } return 0; }
    } else {
        CardStat s; CardFile f; u32 n;
        if (most < 0x10000) return 0;
        work = end - 0xA040; if (!cardOn(file[i].slot, work)) return 0;
        if (!CARDGetStatus(file[i].slot, file[i].no, &s) && !CARDOpen(file[i].slot, s.name, &f)) {
            n = file[i].kind == K_GHOST ? 0x4000 : s.size - 0x2000;
            if (n <= 0x80000 && n + 0xB000 < most) { u8 *to = work - n; DCInvalidateRange(to, n); ok = cardRead(&f, to, n, 0x2000);
                if (ok && file[i].kind == K_GHOST) k = ghostKeep(to + 0x60);
                else if (ok && (k = place(n - 0x60))) { carry(0, to + 0x60, blob[k - 1].at, n - 0x60); tape = k; CARDClose(&f); CARDUnmount(file[i].slot); return 2; } }
            CARDClose(&f);
        }
        CARDUnmount(file[i].slot);
    }
    if (!k) return 0;
    ghost = k; return 1;
}
static char *timeText(char *o, u32 ms) { u32 s = ms / 1000, r = ms % 1000; o = put(number(o, s / 60), "m "); s %= 60; *o++ = '0' + s / 10; *o++ = '0' + s % 10; *o++ = '.'; *o++ = '0' + r / 100; *o++ = '0' + r / 10 % 10; *o++ = '0' + r % 10; return put(o, "s"); }
static const char *ghostCar(s32 car, u32 parts, char *o) { return car < OWN ? carName(car, 0, o) : parts ? carName(GARAGE, parts, o) : "Garage Machine"; }
static char *ghostText(char *o) { const Blob *z = &blob[ghost - 1]; char *e = track(o, z->course); timeText(put(e, "   "), z->seed); return o; }
static s32 ghostPage(u32 r, u32 b) { /* the list of ghosts. 1: back, 2: on with the race, 5: a new race with what was chosen, 6: play the replay first */
    static const Color YELLOW = {255, 242, 0, 0}; static const char *const KEY[] = {"A", "Race It", "X", "Watch", "B", "Back", "Start", "Race"}; static const s16 AT[] = {-196, -176, -96, -76, 28, 46, 118, 164};
    s32 rows = 2 + files, i, top; char s[60]; const char *help;
    if (r & (UP | DOWN)) { line = (line + (r & UP ? rows - 1 : 1)) % rows; sound_se_play_always(MOVE); trouble = 0; }
    if (r & (B_L | B_R)) { line = within(line + (r & B_L ? -8 : 8), 0, rows - 1); sound_se_play_always(MOVE); trouble = 0; }
    watch = b & 1 << 10 && line > 1 && file[line - 2].kind != K_GHOST;
    if (b & B_A || watch) {
        sound_se_play_always(OK);
        if (!line) { ghost = 0; if (racing) return 5; page = 0; line = backTo; return 0; }
        i = ghostPick(line - 2); if (i) return 4 + i; trouble = 1;
    }
    top = rows > SHOWN ? within(line - SHOWN / 2, 0, rows - SHOWN) : 0;
    for (i = top; i < rows && i < top + SHOWN; i++) {
        const Color *c = i == line ? &YELLOW : &WHITE; f32 y = WY + 72 + (i - top) * 23; s32 f = i - 2; s[0] = 0;
        if (i < 2) { words2(WX - 205, y, c, 0.7f, 8, i ? "Staff Ghost" : "No Ghost"); if (i) track(s, newCourse < 0 ? lbl_1_bss_3C30[6] : newCourse); }
        else { track(s, file[f].course); words2(WX - 205, y, c, 0.54f, 8, s); if (file[f].kind != K_REPLAY) timeText(put(s, file[f].kind == K_GHOST ? "Ghost  " : "Brave  "), file[f].ms); else put(s, "Replay"); }
        words2(WX + 205, y, c, i < 2 ? 0.6f : 0.54f, 10, s);
    }
    depth = 0.0006f; text(WX, WY + 14, &WHITE, 1.0f, 9, "F-ZERO GX"); text(WX, WY + 34, &WHITE, 1.0f, 9, "[ GHOST ]"); depth = 0.02f;
    help = trouble ? "This file cannot be used." : !line ? "Race without a ghost." : line == 1 ? "The ghost of the makers for this track." : ghostCar(file[line - 2].car, file[line - 2].parts, s);
    words2(WX, WY + 308 + 18, trouble ? &RED : &CYAN, 0.6f, 9, help);
    if (top) words2(WX + 224, WY + 72, &GOLD, 0.55f, 9, "+"); if (top + SHOWN < rows) words2(WX + 224, WY + 302, &GOLD, 0.55f, 9, "+");
    keys(WY + 354, KEY, AT, 8); window(WY + 180, 408);
    if (b & START) { sound_se_play_always(BACK); return 2; }
    if (b & B_B) { sound_se_play_always(BACK); page = 0; line = backTo; }
    return 0;
}
/* the ghost comes into the race */
static void *ghostRoom(s32 heap, u32 size, const char *name, int line_) { /* the game keeps 1.2 MB to write down the player's own run for Time Attack; here a small part is enough (ghostStep) */
    return fn_1_4630(heap, racing ? size == 0x119400 ? (NOTES + 100) * 16 : NOTES + 100 : size, name, line_);
}
static void ghostStart(u32 a, u32 b, u8 type, u8 c) {
    u32 most; u8 *q = (u8 *)((u32)(largest(&most) - GHOSTSIZE) & ~31); racing = 0;
    if (ghost && practice() && blob[ghost - 1].course == c && most > 0x80000) {
        const GhostHead *h = (const GhostHead *)q; carry(1, q, blob[ghost - 1].at, GHOSTSIZE); carry(0, q, GHOSTAT, GHOSTSIZE);
        racing = ghost; type = 2; lbl_1_bss_7C8CE = 1; lbl_1_bss_7C8D4 = 1; lbl_1_bss_7C84C = 0xFF;
        lbl_1_bss_7C950[0] = h->car; lbl_1_bss_7C95C[0] = h->own != 0; lbl_1_bss_7C970[0] = h->part[0]; lbl_1_bss_7C970[1] = h->part[1]; lbl_1_bss_7C970[2] = h->part[2];
    }
    fn_1_E9770(a, b, type, c);
    if (racing) { fn_80008BEC(lbl_1_bss_7C864, 0, (NOTES + 100) * 16); fn_80008BEC(lbl_1_bss_7C868, 0, NOTES + 100); }
}
static void ghostMode(s32 mode) { /* fn_1_EB080, but at the goal or after a crash the ghost's model stays, or states could not be loaded after it */
    if (!lbl_1_bss_7B188 || racing && mode == 4 && practice()) return;
    if (mode == 11) lbl_1_data_3E52C[3] = lbl_1_data_3E52C[0];
    lbl_1_data_3E52C[1] = mode;
}
static s32 ghostFixed(const void *p) { s32 i; if (racing) for (i = 0; i < 14; i++) if (p == (i < 10 ? lbl_1_bss_7C780 + i * 5 : lbl_1_bss_7C86C + (i - 10) * 5)[0]) return 1; return 0; } /* its way never changes */
static s32 ghostOver(void) { return lbl_1_bss_7C980[0] >= lbl_1_bss_7C780[0][lbl_1_bss_7C9A4[0] - 1]; }
static void ghostStep(void) { /* after a frame of the race */
    u32 i, n = lbl_1_bss_7C9A0, k = 0, sum = 0, all = 0, each; GhostNote *q = (GhostNote *)lbl_1_bss_7C864; s32 over;
    if (!racing || lbl_1_data_3E52C[0] != 2 || !practice()) return;
    over = ghostOver(); lbl_1_bss_7C948 = !(over && !lbl_1_bss_8B3A0.laps); /* without a goal the difference would go on growing */
    if (n < NOTES) return;
    for (i = 0; i < n; i++) all += q[i].frames;
    each = all / 400 + 1; if (each > 250) each = 250;
    for (i = 0; i < n; i++) { u32 f = q[i].frames; if (sum + f > 255) sum = 255 - f; sum += f; if (!i || sum >= each || i == n - 1) { q[k] = q[i]; q[k].frames = sum; k++; sum = 0; } }
    if (k > NOTES - 100) k = 1;
    fn_80008BEC(lbl_1_bss_7C868, 0, NOTES + 100); lbl_1_bss_7C9A0 = k; lbl_1_bss_7EA2C = (u32)(q + k); lbl_1_bss_7EA30 = (u32)(lbl_1_bss_7C868 + k); lbl_1_bss_7EA34 = 0; lbl_1_bss_7B184 = k - 1; runFrames = k;
}
/* ---------- the trail: the ghost's line, a band on the road ---------- */
enum { TRAILFAR = 1500 }; s32 bands;
static void axis(const f32 *q, s32 k, f32 *o) { /* one axis of a turn (x, y, z, w) */
    f32 x = q[0], y = q[1], z = q[2], w = q[3];
    if (!k) { o[0] = 1 - 2 * (y * y + z * z); o[1] = 2 * (x * y + w * z); o[2] = 2 * (x * z - w * y); } else { o[0] = 2 * (x * y - w * z); o[1] = 1 - 2 * (x * x + z * z); o[2] = 2 * (y * z + w * x); }
}
static void trailDraw(void) {
    f32 a, b, c, d, near[12], here_, end, now; const f32 *eye = (f32 *)lbl_801A6D00 + 12, *T, *P[3], *Q; const s8 *lap; const u16 *way; s32 i, j, k, n, last, steps;
    if (!trail || !racing || !practice() || lbl_1_bss_3C2A != 0x28 && lbl_1_bss_3C2A != 0x29 || !lbl_1_bss_7C8A8[0]) return;
    n = lbl_1_bss_7C9A4[0]; T = lbl_1_bss_7C780[0]; P[0] = lbl_1_bss_7C794[0]; P[1] = lbl_1_bss_7C7A8[0]; P[2] = lbl_1_bss_7C7BC[0]; Q = lbl_1_bss_7C8A8[0]; lap = lbl_1_bss_7C80C[0]; way = lbl_1_bss_7C820[0];
    last = lap[n - 2] + 1; here_ = lbl_1_bss_7EA20 + lbl_1_bss_7EA24; while (here_ >= last && here_ >= 1) here_ -= 1; /* past its last lap: that one again */
    now = lbl_1_bss_7C980[0]; end = trail == 1 ? now - 1 : 1e9f; bands = 0;
    get_perspective(&a, &b, &c, &d); for (i = 0; i < 12; i++) near[i] = eye[i] * 0.97f;
    rects(); set_perspective(a, b, c, d); GXLoadPosMtxImm(near, 0); fn_80074918(1, 3, 0);
    for (i = 0; i < n - 1 && T[i] < end; i++) {
        f32 off = lap[i] + way[i] * (1 / 65535.0f) - here_, p[4][3], side[2][3], up[2][3], far, stop = 1, all = T[i + 1] - T[i];
        if (off < -0.5f || off > 0.5f || all <= 0 || trailStay && now - T[i + 1] > trailStay * 60 + 60) continue;
        for (j = 0; j < 4; j++) { k = within(i - 1 + j, 0, n - 1); for (s32 m = 0; m < 3; m++) p[j][m] = P[m][k]; }
        far = deep(near, p[1]); if (far < -300 || far > TRAILFAR) continue;
        if (T[i + 1] > end) stop = (end - T[i]) / all;
        for (j = 0; j < 2; j++) { axis(Q + 4 * (i + j), 0, side[j]); axis(Q + 4 * (i + j), 1, up[j]); }
        steps = far > 500 ? 1 : all > 8 ? 6 : 3; GXBegin(0x98, 0, 2 * steps + 2); bands++;
        for (j = 0; j <= steps; j++) {
            f32 s = stop * j / steps, s2 = s * s, s3 = s2 * s, v[3], l[3], r[3], fade; u32 color;
            for (k = 0; k < 3; k++) {
                f32 x = 0.5f * (2 * p[1][k] + (p[2][k] - p[0][k]) * s + (2 * p[0][k] - 5 * p[1][k] + 4 * p[2][k] - p[3][k]) * s2 + (3 * p[1][k] - p[0][k] - 3 * p[2][k] + p[3][k]) * s3);
                f32 w = (side[0][k] + (side[1][k] - side[0][k]) * s) * 0.009f * trailWide; v[k] = x - (up[0][k] + (up[1][k] - up[0][k]) * s) * 0.2f; l[k] = v[k] - w; r[k] = v[k] + w;
            }
            fade = deep(near, v); fade = fade < 300 ? 1 : fade > TRAILFAR ? 0 : (TRAILFAR - fade) / (TRAILFAR - 300); if (trailStay) { f32 old = now - T[i] - s * all - trailStay * 60; if (old > 0) fade = old < 60 ? fade * (1 - old / 60) : 0; } color = 0x32C8FF00 | (u32)(2.55f * trailSolid * fade); point(l, color); point(r, color);
        }
    }
    debug_draw_end();
}
/* ---------- a replay becomes a ghost ---------- */
static u8 *tapeNotes; static s32 gap, gapped; static f32 wayBefore; static s8 lapNow; static u32 entry[2];
static void jump(void *at_, void *to, u32 *was) { u32 *p = at_; if (to && !*was) *was = *p; if (!*was) return; *p = to ? 0x48000000 | ((u32)to - (u32)p & 0x3FFFFFC) : *was; DCStoreRange(p, 4); ICInvalidateRange(p, 4); if (!to) *was = 0; }
static void tapeIn(u32 tasks) { /* in place of the viewer's list of files: the chosen one is "loaded" already */
    const Blob *b = &blob[tape - 1]; u8 *d = fn_1_45D0(__OSCurrHeap, b->size, "practice", 1); carry(1, d, b->at, b->size);
    lbl_1_bss_8ED90 = d; lbl_1_bss_8ED94 = b->size; lbl_1_bss_8EDA0 = 0; lbl_1_data_49AB0 = lbl_1_data_49AB4 = -1;
}
static void tapeNo(s32 state) {}
static void sceneTo(s32 to) { lbl_1_bss_53F4 = to; fn_1_4A00(0, 30, lbl_1_bss_5100); lbl_1_bss_6EAB4 |= 0x2C; lbl_1_bss_25BA0 = 1; fn_1_8DBA4(0); }
static void learnGo(void) { /* leave the race for the viewer; what the selection screens chose is kept */
    u32 most; u8 *q = largest(&most); if (lbl_1_bss_25BA0 || lbl_1_bss_53F4 != -1 || most < 0x10000 || !(back = place(0x8800))) { tape = 0; return; }
    q = (u8 *)((u32)(q - 0x8800) & ~31); fn_80008BA8(q, lbl_1_bss_5480, sizeof(MachineRecord)); fn_80008BA8(q + sizeof(MachineRecord), &lbl_1_bss_8B3A0, sizeof(Choice)); carry(0, q, blob[back - 1].at, 0x8800);
    backCourse = lbl_1_bss_3C30[6]; learn = watch ? WATCH : 1; learnt = 0; jump(fn_1_154708, tapeIn, &entry[0]); jump(fn_1_154CC4, tapeNo, &entry[1]); sceneTo(12);
}
static void learnInit(void) { /* when a race begins */
    jump(fn_1_154708, 0, &entry[0]); jump(fn_1_154CC4, 0, &entry[1]);
    if (learn == 1 && watching()) { learn = 2; tape = 0; learnt = gapped = learnFrom = 0; gap = 4; lapNow = 0; wayBefore = 0; tapeNotes = 0; }
    else if (learn == WATCH && watching()) tape = 0;
    else if (learn) { /* back in Practice, as it was before */
        u32 most; u8 *q = (u8 *)((u32)(largest(&most) - 0x8800) & ~31); carry(1, q, blob[back - 1].at, 0x8800);
        fn_80008BA8(lbl_1_bss_5480, q, sizeof(MachineRecord)); fn_80008BA8(&lbl_1_bss_8B3A0, q + sizeof(MachineRecord), sizeof(Choice));
        toCar = toPaint = -1; toCourse = learnt && ghost ? blob[ghost - 1].course : backCourse; again = 1; learn = back = tape = 0;
        lbl_1_bss_96A = 36; /* the viewer asked for its own next screen, whose program is gone */
    }
}
static void learnNote(s32 end) {
    f32 m[12]; GhostNote *q = (GhostNote *)(tapeNotes + sizeof(GhostHead)); u32 x, y, z; s16 a, b, c; s32 i, k = 0;
    if (learnt == NOTES - 1) { for (i = 0; i < learnt; i += 2) { u32 f = q[i].frames + (i ? q[i - 1].frames : 0); q[k] = q[i]; q[k++].frames = f; } learnt = k; gap *= 2; if (gapped < gap && !end) return; }
    q += learnt++; fn_1_8645C(0, m); x = fn_1_F17B4(&m[3]); y = fn_1_F17B4(&m[7]); z = fn_1_F17B4(&m[11]); ghost_pack_bits(q->at, &x, &y, &z);
    lbl_8006DAEC(); lbl_8006DBAC(m); fn_8006F5C4(&a, &b, &c); lbl_8006DB30(); q->ry = c >> 8; q->rx = a >> 8; q->rz = b;
    q->frames = gapped; q->lap = end ? fn_1_3F114() : lapNow; q->way = end ? 0 : 65535.0f * wayBefore; gapped = 0;
}
static void learnEnd(void) {
    GhostHead *h = (GhostHead *)tapeNotes; s32 i; const MachineRecord *r = lbl_1_bss_5480;
    if (h && learnt > 30) {
        f32 v; u8 f; const u8 *t = fn_1_3F0D8(0, &v, &f); u32 ms = 0; const GhostNote *q = (const GhostNote *)(h + 1);
        h->car = lbl_1_bss_2625C[0]; h->course = lbl_1_bss_3C30[6]; h->a[1] = 1; h->own = h->car >= OWN; for (i = 0; i < 3 && h->own; i++) h->part[i] = r->part[i].id;
        h->count = learnt; for (i = 0; i < learnt; i++) ms += q[i].frames;
        ms = ms * 50 / 3; h->min = ms / 60000; h->sec = ms / 1000 % 60; h->ms = ms % 1000;
        if (q[learnt - 1].lap == fn_1_3F114() && t[0x1E0] * 60000 + t[0x1E1] * 1000 + 3000 > ms) { h->min = t[0x1E0]; h->sec = t[0x1E1]; h->ms = *(const u16 *)(t + 0x1E2); }
        i = ghostKeep(tapeNotes); if (i) ghost = i; else learnt = 0;
    } else learnt = 0;
    learn = 3; fn_1_A0D20(); sceneTo(GAME);
}
static s32 learnTick(void) { /* after each frame of the race in the viewer. 1: it is over */
    static s32 idle; static u32 was; u32 now; const u8 *c = fn_1_8627C(0); f32 w = c ? *(const f32 *)(c + 0x100) / *(const f32 *)(c + 0xFC) : 0;
    if (!tapeNotes) {
        tapeNotes = fn_1_45D0(__OSCurrHeap, 0x4000, "practice", 2); if (!tapeNotes) { learnEnd(); return 1; }
        fn_80008BEC(tapeNotes, 0, 0x4000); learnFrom = lbl_1_bss_7EFD8[1]; idle = 0; fn_1_A0C68();
    } else gapped++;
    if (w > 0.8f && wayBefore < 0.2f) lapNow--; else if (wayBefore > 0.8f && w < 0.2f) lapNow++;
    wayBefore = w;
    if (lapNow >= fn_1_3F114()) { learnNote(1); learnEnd(); return 1; }
    if (!learnt || gapped >= gap) learnNote(0);
    now = *(u16 *)((u8 *)lbl_1_bss_7EFD8[16] + 0xA0) << 8 | *(u8 *)(lbl_1_bss_7EFD8 + 7); /* which entry of the replay, and for how many frames already: both stand still once it is over */
    if (now == was && (now >> 8) + 1 >= lbl_1_bss_7F01C) idle++; else idle = 0;
    was = now; if (idle > 30) { learnEnd(); return 1; }
    return 0;
}
static void learnUpdate(void) { /* in the viewer: as many frames of the replay as there is time for, done as the game does it when it winds a replay forward (fn_1_37AA8) */
    s32 i, t = OSGetTick(), stop = 0, on = lbl_1_bss_3C2A == 0x29 && lbl_1_bss_53F4 == -1; static s32 ran1; u32 old;
    for (i = 0; i < 4; i++) { Pad *p = &lbl_1_bss_9F8[i]; if (p->pressed.buttons & B_B) stop = 1; p->pressed.buttons = p->repeat.buttons = 0; }
    if (lbl_1_bss_53F4 == -1 && lbl_1_bss_3C2A < 0x28) lbl_1_bss_9F8[0].pressed.buttons = B_A;
    if (!on) ran1 = 0;
    if (learn == 2 && stop && lbl_1_bss_53F4 == -1) { learnt = 0; learnEnd(); }
    if (learn == 2 && tapeNotes && lbl_1_bss_3C2A > 0x29) learnEnd();
    if (learn == 2 && ran1) learnTick(); /* the frame the last picture made */
    fn_1_36B10(); ran1 = on && learn == 2;
    for (i = 0; i < 60 && learn == 2 && tapeNotes && on && lbl_1_bss_3C2A == 0x29 && lbl_1_bss_50E8 == -1 && lbl_1_bss_53F4 == -1 && OSGetTick() - t < 405000; i++) {
        fn_1_435C((u32)lbl_1_bss_5100); fn_1_407C(); /* what fn_1_37AA8 does before it draws */
        fn_1_435C(lbl_1_bss_25B88); old = fn_1_4338(); fn_1_4324(1); /* only tasks that do not draw */ debug_print_disable(); fn_1_407C(); debug_print_enable(); fn_1_4324(old);
        ++*(s32 *)(lbl_1_bss_3C30 + 0x1474); lbl_801A66A0++; lbl_801A66A4++; lbl_801A66A8++;
        if (learnTick()) break;
        pad_update_connections(); for (old = 0; old < 4; old++) lbl_1_bss_9F8[old].pressed.buttons = lbl_1_bss_9F8[old].repeat.buttons = 0;
        fn_1_36B10();
    }
    if (learn == 2) { char s[40], *o = put(s, "Learning the line of the replay"); if (tapeNotes && lbl_1_bss_7F01C) { o = put(o, "   "); put(number(o, *(u16 *)((u8 *)lbl_1_bss_7EFD8[16] + 0xA0) * 100 / lbl_1_bss_7F01C), " %"); } words2(WX, 420, &CYAN, 0.7f, 9, s); words2(WX, 444, &WHITE, 0.55f, 9, "B: stop"); }
}
static void learnExit(void) { if (watching() && learn == WATCH) learn = 3; if (watching() && learn == 3) { if (tapeNotes) fn_1_46B4(__OSCurrHeap, tapeNotes, "practice", 3); tapeNotes = 0; lbl_1_bss_968 = GAME; } }
