/* exe_hle.c — the exe's hot routines run natively (game_hle.h; rules.md
 * « Game HLE »; the list, what each computes and its proofs: README.md).
 * Written from what each routine computes, observed in our analysis; no
 * instruction of the game is copied here, only addresses and offsets.
 *
 * Every routine leaves the machine as its lifted code does: the registers,
 * the flags (pcrecomp's lazy flags as the last instruction left them), the
 * guest memory it writes (its frame, its callees' frames, its arguments'
 * slots) and the x87 window. The x87 arithmetic is the lifted code's: `double`
 * operations in the same order (rules.md « Floating point »), so the results
 * are the same bits.
 *
 * SR2_GAME_HLE_CHECK: each call checked against the lifted code (hle_common.h). */
#include <math.h>
/* run natively only by the check build (src/hle/hle_dispatch.h hle_trace_only): their native
 * code calls lifted code whose writes the check cannot undo (the terrain's caller); the race
 * frame's relays (exe/raceframe.c), because checking them would run every routine under them
 * lifted (the check's nested calls decline) and the frame's tasks twice; the course's
 * collection reset (exe/course.c 0x47b470), which deletes last frame's nodes: twice, a double free;
 * the collection 0x47b8b0: run twice, the lifted pass loops on the nodes the native one linked
 * (SALU and champ10_1 hung there, 2026-11-13, once the check build's lift was rebuilt); the
 * wheels' effects 0x449db0: its lifted callees (the wheels' matrices 0x47dc10, the car's effect
 * methods: particles, the RNG) write state the check cannot name (the wheels touched whole still
 * left 40 % of SALU's calls different, 2026-11-17) */
#define HLE_TRACE_ONLY_VAS 0x004784B0u, 0x00477830u, 0x00479040u, 0x00418B00u, 0x0041B290u, 0x0045F1A0u, 0x0047C280u, 0x0047B470u, 0x0047BDB0u, 0x0047B8B0u, 0x0047AF90u, 0x0047B530u, 0x00449DB0u
#include "hle_common.h"
#include "gfx_native.h"
#include "work.h"
#include "../game/globals.h"             /* the named data addresses (generated) */

/* the routines, by subsystem (src/hle/README.md « Files »); the order is the
 * order of their dependencies */
#include "exe/exe_shim.h"
#include "exe/terrain.c"
#include "exe/matrix.c"
#include "exe/visibility.c"
#include "exe/scene.c"
#include "exe/bg.c"
#include "exe/crt.c"
#include "exe/grid.c"
#include "exe/crowd.c"
#include "exe/objects.c"
#include "exe/fade.c"
#include "exe/sprites.c"
#include "exe/particles.c"
#include "exe/collide.c"
#include "exe/objview.c"
#include "exe/objloop.c"
#include "exe/cardraw.c"
#include "exe/view.c"
#include "exe/raceframe.c"
#include "exe/sky.c"
#include "exe/course.c"
#include "exe/weather.c"
#include "exe/depthsort.c"
#include "exe/writers.c"
#include "exe/vector.c"
#include "exe/wheelfx.c"
#include "exe/secwalk.c"
#include "exe/carparts.c"
#include "exe/cardraws.c"
#include "exe/careffects.c"
#include "exe/hud.c"
#ifndef SR2_GAME_HLE_CHECK
#include "exe/textentry.c"
#endif

static const hle_entry hle_table[] = {
#ifdef SR2_NATIVE_BG
    {0x0063B030u, bg_63b030, sub_0063B030},
#endif
#ifndef SR2_GAME_HLE_CHECK
    {0x0047ECD0u, text_47ecd0, sub_0047ECD0},  /* [[outside]]: a text field is open (exe/textentry.c) */
    {0x00454310u, wx_join_454310, sub_00454310},   /* [[outside]]: the weather's update joined (exe/weather.c) */
    {0x00453C20u, wx_join_453c20, sub_00453C20},
#ifdef SR2_HLE_DIRECT
    {0x004527C0u, vis_mark_4527c0, sub_004527C0},  /* [[outside]]: a scene list entry rewritten (exe/visibility.c) */
#endif
#endif
    {0x0046B660u, hle_46b660, sub_0046B660},
    {0x0046B730u, hle_46b730, sub_0046B730},
    {0x0046B4F0u, hle_46b4f0, sub_0046B4F0},
    {0x0046B580u, hle_46b580, sub_0046B580},
    {0x0046B670u, hle_46b670, sub_0046B670},
    {0x0046B6F0u, hle_46b6f0, sub_0046B6F0},
    {0x0046B7A0u, hle_46b7a0, sub_0046B7A0},
    {0x0046B820u, hle_46b820, sub_0046B820},
    {0x0046B880u, hle_46b880, sub_0046B880},
    {0x0046B770u, hle_46b770, sub_0046B770},
    {0x0046B5A0u, hle_46b5a0, sub_0046B5A0},
    {0x00449DB0u, hle_449db0, sub_00449DB0},
    {0x0047BB00u, hle_47bb00, sub_0047BB00},
    {0x0044C3F0u, hle_44c3f0, sub_0044C3F0},
    {0x0046CE90u, hle_46ce90, sub_0046CE90},
    {0x0046CF70u, hle_46cf70, sub_0046CF70},
    {0x0044C320u, hle_44c320, sub_0044C320},
    {0x00443720u, hle_443720, sub_00443720},
    {0x00413E30u, hle_413e30, sub_00413E30},
    {0x00442B30u, hle_442b30, sub_00442B30},
    {0x004855F0u, hle_4855f0, sub_004855F0},
    {0x004856A0u, hle_4856a0, sub_004856A0},
    {0x004436B0u, hle_4436b0, sub_004436B0},
    {0x0044BEB0u, hle_44beb0, sub_0044BEB0},
    {0x0044BA10u, hle_44ba10, sub_0044BA10},
    {0x0044BAB0u, hle_44bab0, sub_0044BAB0},
    {0x0044BBA0u, hle_44bba0, sub_0044BBA0},
    {0x00452570u, hle_452570, sub_00452570},
    {0x00454360u, hle_454360, sub_00454360},
    {0x00454500u, hle_454500, sub_00454500},
    {0x004562A0u, hle_4562a0, sub_004562A0},
    {0x00456710u, hle_456710, sub_00456710},
    {0x00456F90u, hle_456f90, sub_00456F90},
    {0x004547B0u, hle_4547b0, sub_004547B0},
    {0x0045D4A0u, hle_45d4a0, sub_0045D4A0},
    {0x00488A77u, hle_488a77, sub_00488A77},
    {0x00452AF0u, hle_452af0, sub_00452AF0},
    {0x00477700u, hle_477700, sub_00477700},
    {0x00478390u, hle_478390, sub_00478390},
    {0x004785A0u, hle_4785a0, sub_004785A0},
    {0x004784B0u, hle_4784b0, sub_004784B0},
    {0x00477830u, hle_477830, sub_00477830},
    {0x00479040u, hle_479040, sub_00479040},
    {0x004797B0u, hle_4797b0, sub_004797B0},
    {0x00479850u, hle_479850, sub_00479850},
    {0x004798F0u, hle_4798f0, sub_004798F0},
    {0x00479990u, hle_479990, sub_00479990},
    {0x0046CFC0u, hle_46cfc0, sub_0046CFC0},
    {0x0045E2F0u, hle_45e2f0, sub_0045E2F0},
    {0x0046D240u, hle_46d240, sub_0046D240},
    {0x0047BED0u, hle_47bed0, sub_0047BED0},
    {0x0047B610u, hle_47b610, sub_0047B610},
    {0x00418B00u, hle_418b00, sub_00418B00},
    {0x00462F50u, hle_462f50, sub_00462F50},
    {0x004811E0u, hle_4811e0, sub_004811E0},
    {0x004804C0u, hle_4804c0, sub_004804C0},
    {0x004807B0u, hle_4807b0, sub_004807B0},
    {0x00480D00u, hle_480d00, sub_00480D00},
    {0x0041B290u, hle_41b290, sub_0041B290},
    {0x0045F1A0u, hle_45f1a0, sub_0045F1A0},
    {0x0047C280u, hle_47c280, sub_0047C280},
    {0x0046D050u, hle_46d050, sub_0046D050},
    {0x0047B170u, hle_47b170, sub_0047B170},
    {0x0046CEC0u, hle_46cec0, sub_0046CEC0},
    {0x0046CDD0u, hle_46cdd0, sub_0046CDD0},
    {0x0046CEF0u, hle_46cef0, sub_0046CEF0},
    {0x0046D8F0u, hle_46d8f0, sub_0046D8F0},
    {0x0047B470u, hle_47b470, sub_0047B470},
    {0x0047BDB0u, hle_47bdb0, sub_0047BDB0},
    {0x0047B8B0u, hle_47b8b0, sub_0047B8B0},
    {0x0047C050u, hle_47c050, sub_0047C050},
    {0x00485210u, hle_485210, sub_00485210},
    {0x00477600u, hle_477600, sub_00477600},
    {0x0045A310u, hle_45a310, sub_0045A310},
    {0x0047AF90u, hle_47af90, sub_0047AF90},
    {0x0047B530u, hle_47b530, sub_0047B530},
    {0x0047B030u, hle_47b030, sub_0047B030},
    {0x00459FF0u, hle_459ff0, sub_00459FF0},
    {0x0045A4E0u, hle_45a4e0, sub_0045A4E0},
    {0x0046D560u, hle_46d560, sub_0046D560},
    {0x00485920u, hle_485920, sub_00485920},
    {0x00429D70u, hle_429d70, sub_00429D70},
    {0x0042D5D0u, hle_42d5d0, sub_0042D5D0},
    {0x0047E450u, hle_47e450, sub_0047E450},
    {0x00458780u, hle_458780, sub_00458780},
    {0x00457200u, hle_457200, sub_00457200},
    {0x00458DB0u, hle_458db0, sub_00458DB0},
    {0x00491670u, hle_491670, sub_00491670},
    {0x004810B0u, hle_4810b0, sub_004810B0},
    {0x00454CF0u, hle_454cf0, sub_00454CF0},
    {0x00425170u, hle_425170, sub_00425170},
    {0x00424E90u, hle_424e90, sub_00424E90},
    {0x00453D20u, hle_453d20, sub_00453D20},
    {0x0044C430u, hle_44c430, sub_0044C430},
    {0x00418F30u, hle_418f30, sub_00418F30},
    {0x0046C510u, hle_46c510, sub_0046C510},
    {0x00482080u, hle_482080, sub_00482080},
    {0x00414840u, hle_414840, sub_00414840},
    {0x00484A50u, hle_484a50, sub_00484A50},
    {0x00459610u, hle_459610, sub_00459610},
    {0x004579D0u, hle_4579d0, sub_004579D0},
    {0x00480460u, hle_480460, sub_00480460},
    {0x00480790u, hle_480790, sub_00480790},
    {0x00480C60u, hle_480c60, sub_00480C60},
};

HLE_DISPATCH(sr2_hle_exe, "exe")
