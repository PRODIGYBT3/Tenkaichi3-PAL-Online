#ifndef TYPES_H
#define TYPES_H

typedef signed char s8;
typedef unsigned char u8;
typedef short s16;
typedef unsigned short u16;
typedef int s32;
typedef unsigned int u32;
typedef long s64;
typedef unsigned long u64;
typedef float f32;

/* (PAL port) The European program's numbers. The European program (SLES-54945) counts 25 game steps a second (a PAL
   PS2 at 50 Hz) where the USA one, which this code is, counts 30: its per-second rates divide by 25, its speeds per
   step are 6/5 of the USA ones, its durations in steps about 5/6 (docs/port/pal_vs_ntsc_code.md). PALV(usa, pal) is
   the number of the rules in force: gPortPal 1 the European ones (the default), 0 the USA ones (replays recorded
   before, a host that plays them). It does not change during a session (port/src/plat_stub.c, gs/net.c). */
#ifdef PORT
#ifdef __cplusplus
extern "C" int gPortPal;
#else
extern int gPortPal;
#endif
#define PALV(usa, pal) (gPortPal ? (pal) : (usa))
#else
#define PALV(usa, pal) (usa)
#endif
#define PAL_FPS PALV(30, 25)          /* game steps a second */
#define PAL_FPSF PALV(30.0f, 25.0f)

#endif
