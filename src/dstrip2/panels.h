// dstrip2: the pictures' geometry (panels.c). HOST: compiled on a PC, for a renderer there
#pragma once
#ifdef HOST
#include <cstdint>
typedef uint8_t u8; typedef uint16_t u16; typedef int16_t s16; typedef uint32_t u32; typedef int8_t s8;
bool gxp_put(u8 cmd, u32 param);
#else
#include "../common/hwref.h"
#include "../common/gxplay.h"
#endif
typedef struct { const char* name; void (*draw)(void); u16 disp3d; u8 ref, swap; } Panel;
extern const Panel g_panel[];
extern const int g_panels;
void frame_reset(void);
void frame_plain(void);
#define Z23_BANDS 3
typedef struct { u8 h; s8 k; s16 n, o, m; } Z23;              // the red plane: h lines, n steps down; the green one: k lines more, o steps off, m down
extern const Z23 g_z23[Z23_BANDS][32];
