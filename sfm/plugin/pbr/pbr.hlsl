// ficool2's PBR shader with fewer versions of itself: those SFM never asks for are left out
#ifdef VERTEX
#define DOWATERFOG 0
#define NUM_LIGHTS 4
#define WORLD_NORMAL 1
#include "pbr_vs30.fxc"
#else
#define FLASHLIGHT (PASS == 1)
#define WORLD_NORMAL (PASS == 2)
#define LIGHTWARPTEXTURE (WARP == 1)
#define SUBSURFACESCATTERING (WARP == 2)
#define WRITEWATERFOGTODESTALPHA 0
#define WRITE_DEPTH_TO_DESTALPHA 0
#define PIXELFOGTYPE 0
#include "pbr_ps30.fxc"
#endif
