/* android_skip.c -- (Android) skipping the films (the logos, the intro, the cutscenes) with START / A or a tap.
 *
 * The game plays a film through the Bink library in its own code, a loop that ends when the film's frame number reaches its last
 * frame. The runtime knows when a film is open (xbox_MoviePlaying); a press (tta_skip_press, from the input) after the film's
 * first 0.6 s finds the film's Bink structure in the guest's memory (width, height, frames, frame number, last frame, rate and
 * divisor together: the library's own layout, the same in every build) and puts its frame number at the last frame: the game ends
 * the film as it does at its natural end. A thread of its own looks every 30 ms; Android / skip_videos (the launcher, default on). */
#include <pthread.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include "tt_android.h"

extern int xbox_MoviePlaying(void);
extern ptrdiff_t xbox_GetMemoryOffset(void);
extern unsigned int GetPrivateProfileStringA(const char *sec, const char *key, const char *def, char *out, unsigned int n, const char *file);

static volatile long long s_press_ms;
static long long now_ms(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (long long)t.tv_sec * 1000 + t.tv_nsec / 1000000; }
void tta_skip_press(void) { s_press_ms = now_ms(); }

static uint32_t bink_find(void)
{
    const uint8_t *m = (const uint8_t *)(uintptr_t)xbox_GetMemoryOffset();
    uint32_t a;
    for (a = 0x10000u; a < 0x88000000u - 0x40u; a += 4) {
        const uint32_t *q;
        uint32_t w, h, fr, fn, rate, div;
        if (a == 0x04000000u) a = 0x80010000u;
        q = (const uint32_t *)(m + a);
        w = q[0];
        if (w < 160 || w > 1280) continue;
        h = q[1]; if (h < 120 || h > 720) continue;
        fr = q[2]; if (fr < 2 || fr > 200000) continue;
        fn = q[3]; if (fn < 1 || fn > fr) continue;
        if (q[4] > fr) continue;
        rate = q[5]; div = q[6];
        if (!div || rate / div < 10 || rate / div > 61) continue;
        return a;
    }
    return 0;
}

static void *skip_thread(void *arg)
{
    int was = 0;
    long long start = 0, last = 0;
    (void)arg;
    for (;;) {
        int playing = xbox_MoviePlaying();
        long long now = now_ms();
        usleep(30000);
        if (playing && !was) start = now;
        was = playing;
        if (playing && s_press_ms > start + 600 && s_press_ms > last && now - start > 600) {
            uint32_t b = bink_find();
            last = now_ms();
            if (b) {
                uint32_t *q = (uint32_t *)((uintptr_t)xbox_GetMemoryOffset() + b);
                tta_log("film skipped (frame %u of %u)", q[3], q[2]);
                q[3] = q[2] - 1;   /* (the game's film loop ends at frame == frames - 1) */
            } else tta_log("a press on a film: its Bink structure was not found");
        }
    }
    return NULL;
}

void tta_skip_start(void)
{
    char ini[600], v[16] = "1";
    pthread_t th;
    snprintf(ini, sizeof ini, "%s/twotowers_recomp.ini", g_tta_dir);
    GetPrivateProfileStringA("Android", "skip_videos", "1", v, sizeof v, ini);
    if (v[0] == '0') return;
    if (pthread_create(&th, NULL, skip_thread, NULL) == 0) pthread_detach(th);
}
