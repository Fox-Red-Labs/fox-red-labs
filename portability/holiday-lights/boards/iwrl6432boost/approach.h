/* Approach decision for the IWRL6432BOOST door radar: pure C, no drivers, so the radar image and the host test compile the same file.
 * Each frame's detected points go in; one flag comes out: someone is near and came toward the radar, or is gone.
 * Frames come at 10 a second (frameCfg period 100 ms in the radar configuration), so the times below are counted in frames. */
#ifndef APPROACH_H
#define APPROACH_H
#include <stdint.h>

/* All thresholds are here. Ranges are meters in the x/y plane, speeds are m/s. */
#define APPROACH_FRAME_MS      100u     /* frame period of the chirp config */
#define APPROACH_NEAR_M        4.0f     /* a point this close and moving toward the radar counts as a hit */
#define APPROACH_CLOSE_M       2.0f     /* a point this close counts as a hit at any speed */
#define APPROACH_TOWARD_MPS    0.5f     /* radial speed toward the radar at or above this is "toward" (Doppler is negative toward the radar) */
#define APPROACH_HIT_FRAMES    3u       /* hits needed ... */
#define APPROACH_WINDOW_FRAMES 5u       /* ... in this many of the latest frames (at most 8) */
#define APPROACH_HOLD_M        5.0f     /* any point inside this range keeps the output on */
#define APPROACH_RELEASE_MS    3000u    /* the output drops after this long with nothing inside APPROACH_HOLD_M */
#define APPROACH_RELEASE_FRAMES (APPROACH_RELEASE_MS / APPROACH_FRAME_MS)

typedef struct { float x, y, z, v; } ApproachPoint;      /* same layout as TI's point cloud */

typedef struct {
    uint8_t near;               /* the output: 1 while someone is near */
    uint8_t hist;               /* one bit per frame, newest in bit 0: 1 = the frame had a hit */
    uint8_t started;
    uint32_t last_frame;        /* the number of the previous frame */
    uint32_t last_hold_frame;  /* the last frame with a point inside APPROACH_HOLD_M */
    float range_m;              /* closest hit range of the frame that raised the output; closest held point range while near */
} Approach;

void approach_init(Approach *a);
/* Call once a frame with that frame's number (a counter that goes up by 1 a frame; a gap counts as empty frames) and its n points (n may be 0).
 * Returns the output after this frame. Sets *changed to 1 when the output changed on this frame. */
int approach_step(Approach *a, uint32_t frame, const ApproachPoint *p, uint32_t n, int *changed);
#endif
