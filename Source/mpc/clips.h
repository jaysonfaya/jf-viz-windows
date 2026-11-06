/* JF VIZ Desktop (JJ DA PLUG): what the MPC engine's visual state needs of a clip. On the desktop a clip is a jv::ClipData
 * (Clip.h); these two functions are implemented in C++ (VizEngine.cpp). The desktop imports clips at 30 fps. */
#pragma once
#include <stdint.h>

#define CLIP_FPS 30.0f
#define NSLICE 16

typedef struct clip clip_t;
#ifdef __cplusplus
extern "C" {
#endif
int clip_frames (const clip_t* c);
/* slices: mode 0 scene cuts, 1 16 equal, 2 8 equal, 3 4 equal */
int clip_slices (const clip_t* c, int mode, int start[NSLICE], int end[NSLICE]);
#ifdef __cplusplus
}
#endif
