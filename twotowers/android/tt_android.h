/* tt_android.h -- (Android) what android_main.c (the activity) and sdl_android.c (the SDL2 the game is built
 * against, done here with EGL, AAudio and the activity's input) share. */
#ifndef TT_ANDROID_H
#define TT_ANDROID_H
#include <android/native_activity.h>
#include <android/native_window.h>
#include <android/input.h>
#include <pthread.h>
#include <stdint.h>

extern ANativeActivity *g_tta_act;
extern char g_tta_dir[512];          /* the game's folder: the app's files folder on the shared storage */

/* the window, from the activity's callbacks (the main thread) to the drawing thread */
void tta_window_created(ANativeWindow *w);
void tta_window_destroyed(ANativeWindow *w);
void tta_focus(int on);
void tta_paused(int on);

/* the activity's input events; 1 when used */
int tta_input_event(AInputEvent *e);

/* a message on the screen with a button; returns when it is tapped (or a pad's A / Start is pressed).
 * Drawn on the calling thread (with a context of its own) when the game is not drawing yet. */
int tt_android_message(unsigned flags, const char *title, const char *msg, void *win);

void tta_log(const char *fmt, ...);

/* android_storage.c: where the game's folder is (the phone's own storage or a mounted SD card / USB drive) */
typedef struct { char path[512]; char name[64]; int removable; uint64_t free_b, total_b; } TtaVol;
int tta_storage_list(TtaVol *out, int max);   /* [0] is the phone's own storage */
int tta_storage_init(void);                   /* g_tta_dir from the saved choice; 1 when it is a removable volume */
int tta_storage_chosen(void);
int tta_storage_save(const char *path);
void tta_fmt_size(uint64_t b, char *o, size_t n);
/* android_launcher.c: the "Game storage" screen; 1 when another volume was chosen (saved) */
int tta_storage_screen(int first_run);
#endif
