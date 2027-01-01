/* What the mod uses from the game. Names are the decomp's; tools/build.py finds their addresses in the Japanese version. */
typedef unsigned char u8; typedef signed char s8; typedef unsigned short u16; typedef short s16; typedef unsigned int u32; typedef int s32; typedef float f32;
typedef struct { u8 r, g, b, a; } Color;
typedef struct { u16 buttons, analog; } PadWord;
typedef struct { PadWord held, prev, pressed, released, repeat; } Pad;
typedef struct { u16 button[4]; u32 stick[5]; } PadConfig; /* stick[2] side attack, [3] spin attack, [4] boost */
typedef struct { char name[32]; void (*init)(void), (*update)(void), (*draw)(void), (*exit)(void); } Scene;
enum { LEFT = 1, RIGHT = 2, DOWN = 4, UP = 8 };
/* scenes and the race */
extern Scene lbl_1_data_460[18]; extern s16 lbl_1_bss_3C2A; extern u8 lbl_1_bss_3C30[]; extern s32 lbl_1_bss_50F8, lbl_1_bss_26B50, lbl_1_bss_26C30; extern s8 lbl_1_bss_5104; extern s16 lbl_1_bss_50E8, lbl_1_bss_53F4;
extern u8 *lbl_1_bss_3BE0, *lbl_1_bss_6D828, *lbl_1_bss_6EA04, *lbl_1_bss_6D85C[2], *lbl_1_bss_7AC58, *lbl_1_bss_85280, *lbl_1_bss_85284, *lbl_1_data_3F284[2], lbl_1_bss_854C8[], lbl_1_bss_85EC0[];
void fn_1_36330(void), fn_1_36B10(void), fn_1_37AA8(void), fn_1_F2EDC(void), fn_1_F2EFC(void), fn_1_A0C68(void), fn_1_A0D20(void); s32 fn_1_86678(s32);
/* pads */
extern Pad lbl_1_bss_9F8[4]; extern PadConfig lbl_1_bss_AA0[4][3]; extern const PadConfig lbl_1_rodata_80; u8 pad_get_port_map(u32);
/* memory */
extern void *lbl_801A6744; void *fn_1_45D0(s32 heap, s32 size, const char *file, int line); void GXDrawDone(void), GXInvalidateVtxCache(void), DCFlushRange(void *, u32); u32 OSGetTick(void); int OSReport(const char *, ...);
extern u32 lbl_801A63C0, lbl_801A66A0, lbl_801A66A4, lbl_801A66A8; extern u8 *lbl_801A66CC;
#define lbl_1_bss_960_ ((u8 *)&lbl_1_bss_960)
extern s16 lbl_1_bss_960;
extern u8 lbl_1_bss_4[], lbl_1_bss_9C[], lbl_1_bss_978[], lbl_1_bss_D70[], lbl_1_bss_384C0[], lbl_1_bss_3E000[], lbl_1_bss_3E058[], lbl_1_bss_4BB9C[], lbl_1_bss_4E688[], lbl_1_bss_646E0[], lbl_1_bss_64710[], lbl_1_bss_6C710[], lbl_1_bss_6EA98[], lbl_1_bss_6F524[], lbl_1_bss_6F5C0[], lbl_1_bss_6F5F0[], lbl_1_bss_6F648[], lbl_1_bss_71690[], lbl_1_bss_7F028[], lbl_1_bss_7F0C0[];
extern u8 lbl_1_data_2C70[], lbl_1_data_2ECC[], lbl_1_data_44F4[], lbl_1_data_5B6C[], lbl_1_data_644B[], lbl_1_data_6CA0[], lbl_1_data_FCD4[], lbl_1_data_1D628[], lbl_1_data_1DFA4[], lbl_1_data_20664[], lbl_1_data_2A7E0[], lbl_1_data_2C8D0[], lbl_1_data_2CC2C[], lbl_1_data_3C1E4[], lbl_1_data_3D230[], lbl_1_data_3D544[];
/* text and flat drawing */
void fn_1_49410(void), fn_1_494DC(s16 font), fn_1_49514(const Color *), fn_1_495C8(int align), fn_1_495FC(void), fn_1_4955C(f32, f32), fn_1_496FC(f32 x, f32 y), fn_1_4954C(f32 z), fn_1_4A0D8(const char *);
void debug_draw_begin(void), debug_draw_end(void), debug_draw_rect_fill(s16 x, s16 y, s16 w, s16 h, Color), fn_800728A8(s32 type, s32 source, s32 dest, s32 op);

extern s32 lbl_1_bss_25E80; void fn_1_105724(void), fn_1_37E98(void);
typedef struct { void (*init)(void), (*update)(void), (*exit)(void); const char *name; } Phase; extern Phase lbl_1_data_5ABC[11]; void fn_1_46B4(s32 heap, void *, const char *file, int line);
void fn_1_3F038(void), DCStoreRange(void *, u32), ICInvalidateRange(void *, u32);
void fn_1_3B11C(void), fn_1_31C3C(u32 player);
void fn_1_F3BC0(void), fn_1_154CD0(void *, u32), fn_1_154D84(void *), *fn_80008BA8(void *, const void *, u32), fn_1_495A0(f32 alpha);
/* the game's own pause menu, its window and sounds */
extern char *lbl_1_data_5ED0[14]; extern u16 lbl_1_bss_25BE6; extern u8 lbl_1_bss_25BEA, lbl_1_bss_3C20; extern s32 lbl_1_bss_25BF4, lbl_1_bss_25C44; extern f32 lbl_1_bss_25BF8, lbl_1_bss_25C34, lbl_1_data_5B70;
typedef struct { u8 requests; s8 pitch, steer, side; u8 accel, brake; } PadControl; /* 0-100; seen in the running game: A accel, B brake, L and R side */ extern PadControl lbl_1_bss_A88[4]; extern u8 lbl_1_bss_CC0[4]; u8 *fn_1_86254(s32 player);
typedef struct { u32 image; f32 x, y, z, scale_x, scale_y, u0, v0, u1, v1; s16 rotation_z, rotation_y; f32 alpha; u32 flags; u32 rest[9]; } Packet; extern const Packet lbl_1_rodata_26F8;
void fn_1_50A90(Packet *, s32, s32, s32 w, s32 h), sound_se_play_always(u32), fn_1_49590(f32), fn_1_495B0(u32);
/* what is unlocked */
extern u8 *lbl_1_bss_84420; s32 fn_1_FA180(s32 index, s32 bit);
void fn_1_F7BE4(void), fn_1_F809C(void), fn_1_F89E4(void), fn_1_F8CF0(void), fn_1_F9CA0(void), fn_1_F9FEC(void), fn_1_FA070(void), fn_1_FA0BC(void), fn_1_FA69C(void), fn_1_F21B8(void), fn_1_4017C(void), fn_1_40224(void);
/* two parts of the race's display: the pilot's face, the map */
void fn_1_C6F8C(void), fn_1_C8294(const void *, u32, s32), fn_1_79654(void), *fn_1_634(void);
void fn_1_C72D4(void), fn_1_C8DC0(s32), fn_1_CADC4(s32), fn_1_CC280(s32, s32, s32, s32), fn_1_CBC24(s32, s32, s32, s32, s32), fn_1_CB424(s32, s32, s32), fn_1_CB028(s32, s32), fn_1_CAB38(s32, s32, s32);
typedef struct { u8 active, a[7]; Packet p; u32 b[8]; } Sprite; extern Sprite lbl_1_bss_4C688[64]; extern Packet *lbl_1_data_1C504; extern u16 lbl_1_bss_646D2; /* what is drawn flat this frame */
/* music: two streams, `bgm` and the one the final lap's song waits in */
extern struct { void *bgm, *voice; } *lbl_1_bss_6EAD0; extern u8 lbl_1_bss_6EAC4, lbl_1_bss_6F1E0, lbl_1_bss_6F1E1; extern s16 lbl_1_data_2D93C[98]; extern const u8 lbl_1_rodata_42FC[42], lbl_1_rodata_43B4[184]; extern char *lbl_1_data_212A8[45];
void sound_bgm_play(void *, u8), fn_1_A1DCC(u8), fn_1_A24CC(void), fn_1_395CC(void), fn_1_A0978(void), ADXT_SetOutVol(void *, s32), ADXT_Stop(void *), ADXT_Pause(void *, s32); s32 ADXT_GetStat(void *), ADXT_GetStatPause(void *), ADXT_GetNumSmpl(void *), ADXT_GetSfreq(void *); void ADXT_GetTime(void *, s32 *, s32 *);
/* which machine and course a race has, and starting one anew */
typedef struct { u8 a, car, color, emblems, b, c; char name[5]; u8 level; } Entrant;
typedef struct { u8 id, a[3]; u32 color; } CarPart; typedef struct { u32 flags; Entrant e; u8 rest[0x81A4 - 16]; CarPart part[3]; u8 z[4]; } MachineRecord; /* parts: body, cockpit, booster */ char *fn_1_14FEAC(s16 body, s16 cockpit, s16 booster, char *name, s16 language); u32 fn_1_151BE8(s16 part, s16 column); extern MachineRecord lbl_1_bss_5480[4];
typedef struct { s16 mode, a, players; u8 b[6]; struct { s16 a, car; u8 b[4], color, c[23]; } player[4]; u8 c[8]; u32 flags; u8 d[7], level[4]; u8 e[0x12C - 0xA3]; s16 rivals, f[4], restore, g, laps; } Choice; extern Choice lbl_1_bss_8B3A0;
extern s8 lbl_1_bss_2625C[32]; extern u32 lbl_1_bss_25BA0, lbl_1_bss_6EAB4; extern void *lbl_1_bss_5100; void fn_1_4A00(s32, u8, void *), fn_1_8DBA4(u8);
void fn_1_3EF8C(u8), fn_1_3FCB0(s32), fn_1_3FCD4(u32), fn_1_3ED8C(void *, u8 laps, u8, u8 course, u8, u8 racers, u32), fn_1_3EC88(u8, Entrant *), *fn_80008BEC(void *, int, u32);
extern struct { const char *name; u32 rest[44]; } lbl_1_data_28060[41]; extern char *lbl_1_data_2AA24[22], *lbl_1_data_2B2B8[111]; extern u8 lbl_1_data_2B0D4[111];
/* the display parts of our own */
typedef struct { u16 button; s8 x, y, cx, cy; u8 left, right, a, b; s8 err; } PadRaw; extern PadRaw lbl_1_bss_9C8[4]; f32 fn_1_4B068(const char *); void fn_1_CA2A4(s32);
void fn_1_4966C(f32, f32);
void fn_80072864(s32), fn_80072AB0(s32, s32, s32), fn_80072B28(u8); /* cull mode, swap mode, color update */
/* the pads after the clamping: main stick to 72, C stick to 59, 0 in the middle; is the screen wide (1, 2) */
typedef struct { s8 x, y, cx, cy; u8 left, right, a, b; } PadAxes; extern struct { PadAxes held, prev; } lbl_1_bss_A48[4]; u32 fn_1_A6F1C(void);
/* the sound memory: moving things there and back; the end of the store of files in it, the queue of files being loaded; brightness back to normal */
typedef struct { u32 a[8]; } ARQRequest; void ARQPostRequest(ARQRequest *, u32 owner, u32 type, u32 priority, u32 from, u32 to, u32 size, void (*done)(u32)), DCInvalidateRange(void *, u32), fn_1_4CD8(void); extern u32 lbl_1_bss_3DFF4; extern s32 lbl_1_bss_384C4;
extern volatile u8 lbl_801A6CB4; /* 1: the chip has drawn the picture given to it last */
/* lines in the world: the picture's queue, the view (matrix A for turning, 48 bytes on the camera's), depth */
#define FIFO (*(volatile union { f32 f; u32 w; } *)0xCC008000)
extern u8 *lbl_801A6D00; void GXBegin(s32 kind, s32 format, u16 points), GXSetLineWidth(u8 width, s32 offsets), GXLoadPosMtxImm(const f32 *, u32), fn_80074918(s32 on, s32 test, s32 write);
void get_perspective(f32 *, f32 *, f32 *, f32 *), set_perspective(f32, f32, f32, f32), lbl_8006DAEC(void), lbl_8006DB30(void), lbl_8006DBAC(const f32 *), lbl_8006D7DC(const f32 *), lbl_8006E13C(const f32 *), mathutil_mtxA_rotate_x(s16), mathutil_mtxA_rotate_y(s16), mathutil_mtxA_rotate_z(s16); u32 fn_1_9D260(void);
/* ghosts: their tables (five ghosts each: times, places, turns), how far they are, what the game notes of the player's run. All reached from one address, which saves room */
extern u8 lbl_1_bss_7B180[];
#define GB(at, type) (*(__typeof__(type) *)(lbl_1_bss_7B180 + 0x##at - 0x7B180))
#define lbl_1_bss_7C780 GB(7C780, f32 *[5])
#define lbl_1_bss_7C794 GB(7C794, f32 *[5])
#define lbl_1_bss_7C7A8 GB(7C7A8, f32 *[5])
#define lbl_1_bss_7C7BC GB(7C7BC, f32 *[5])
#define lbl_1_bss_7C8A8 GB(7C8A8, f32 *[5])
#define lbl_1_bss_7C86C GB(7C86C, f32 *[5])
#define lbl_1_bss_7C80C GB(7C80C, s8 *[5])
#define lbl_1_bss_7C820 GB(7C820, u16 *[5])
#define lbl_1_bss_7C980 GB(7C980, u16 [6])
#define lbl_1_bss_7C9A4 GB(7C9A4, s32 [5])
#define lbl_1_bss_7C95C GB(7C95C, s32 [5])
#define lbl_1_bss_7EA20 GB(7EA20, f32)
#define lbl_1_bss_7EA24 GB(7EA24, s8)
#define lbl_1_bss_7C8CE GB(7C8CE, u8)
#define lbl_1_bss_7C84C GB(7C84C, u8)
#define lbl_1_bss_7C970 GB(7C970, u8 [16])
#define lbl_1_bss_7C864 GB(7C864, u8 *)
#define lbl_1_bss_7C868 GB(7C868, u8 *)
#define lbl_1_bss_7C950 GB(7C950, s16 [6])
#define lbl_1_bss_7C8D4 GB(7C8D4, u8)
#define lbl_1_bss_7C948 GB(7C948, s32)
#define lbl_1_bss_7B188 GB(7B188, s32)
#define lbl_1_bss_7C9A0 GB(7C9A0, u32)
#define lbl_1_bss_7EA2C GB(7EA2C, u32)
#define lbl_1_bss_7EA30 GB(7EA30, u32)
#define lbl_1_bss_7EA34 GB(7EA34, u32)
#define lbl_1_bss_7B184 GB(7B184, u32)
#define runFrames GB(7B180, u32)
extern s32 lbl_1_data_3E52C[4]; /* [0] what the ghosts do, [1] what they do next, [3] kept */ void fn_1_E9770(u32, u32, u8 type, u8 course), fn_1_EB080(s32), *fn_1_4630(s32 heap, u32 size, const char *, int);
u32 fn_1_F453C(const u8 *, u32 *at, s32 bits), fn_1_F17B4(const f32 *); void ghost_pack_bits(u32 *, const u32 *, const u32 *, const u32 *), fn_1_8645C(s32, f32 *), fn_8006F5C4(s16 *, s16 *, s16 *); u8 *fn_1_8627C(s32), fn_1_3F114(void); const u8 *fn_1_3F0D8(u32, f32 *, u8 *);
/* files on the disc; the replay viewer's file, its way to the next scene, the replay being played ([1] frame, [16] its buttons) */
s32 fn_1_45730(const char *, void *); void fn_1_458A0(void *, void *, u32, u32), fn_1_45850(void *), fn_1_154708(u32), fn_1_154CC4(s32); extern u8 *lbl_1_bss_8ED90, lbl_1_bss_8EDA0; extern s32 lbl_1_bss_8ED94, lbl_1_data_49AB0, lbl_1_data_49AB4; extern s16 lbl_1_bss_968, lbl_1_bss_96A; extern u32 lbl_1_bss_7EFD8[17]; extern u16 lbl_1_bss_7F01C;
u32 fn_1_4338(void); void fn_1_435C(u32), fn_1_407C(void), fn_1_4324(u32), debug_print_disable(void), debug_print_enable(void), pad_update_connections(void);
extern u32 lbl_1_bss_25B88; /* the tasks of the race */
void fn_1_47F74(s32 set), fn_1_48140(s32 set); u32 fn_1_485A8(s32 set); extern u8 lbl_1_bss_3C10; /* 1: no display */ extern u8 *lbl_1_bss_F68; /* the cameras; +0x48: how the screen is split */ extern f32 lbl_1_bss_1160[3]; /* how clear the viewer's own words are: camera, speed, its picture */ /* a set of pictures: load, drop, is it there */ int fn_1_4C10(void); /* fading */
