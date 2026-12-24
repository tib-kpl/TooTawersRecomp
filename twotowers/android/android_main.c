/* android_main.c -- (Android) the activity: a NativeActivity with no Java of its own.
 *
 * The game's folder is the app's files folder on the shared storage
 * (Android/data/com.twotowers.recomp/files): the game's own files (fonts, languages, heroes ...) are put there
 * from the app at the first start of each version; the disc's files go in its game_files folder, copied there
 * from a PC (the app says so until they are there). Then the game's main() runs on a thread of its own. */
#include <android/asset_manager.h>
#include <android/configuration.h>
#include <android/looper.h>
#include <android/native_activity.h>
#include <android/window.h>
#include <jni.h>
#include <malloc.h>
#include <math.h>
#include <dirent.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>
#include "tt_android.h"

#ifndef TT_ANDROID_VERSION
#define TT_ANDROID_VERSION "dev"
#endif

ANativeActivity *g_tta_act;
char g_tta_dir[512];
static AInputQueue *s_queue;
static int s_started;

extern int main(int argc, char **argv);

/* ---------------- the system's bars hidden (immersive), the screen kept on ---------------- */

static void jni_clear(JNIEnv *env) { if ((*env)->ExceptionCheck(env)) (*env)->ExceptionClear(env); }
static void immersive(ANativeActivity *a)
{
    JNIEnv *env = a->env;
    jobject act = a->clazz, win, dv, lp;
    jclass c;
    jmethodID m;
    c = (*env)->GetObjectClass(env, act);
    m = (*env)->GetMethodID(env, c, "getWindow", "()Landroid/view/Window;");
    if (!m) { jni_clear(env); return; }
    win = (*env)->CallObjectMethod(env, act, m);
    jni_clear(env);
    if (!win) return;
    c = (*env)->GetObjectClass(env, win);
    /* the picture also beside a camera hole in the screen (Android 9+: layoutInDisplayCutoutMode SHORT_EDGES) */
    m = (*env)->GetMethodID(env, c, "getAttributes", "()Landroid/view/WindowManager$LayoutParams;");
    if (m && (lp = (*env)->CallObjectMethod(env, win, m)) != NULL) {
        jclass lc = (*env)->GetObjectClass(env, lp);
        jfieldID f = (*env)->GetFieldID(env, lc, "layoutInDisplayCutoutMode", "I");
        if (f) {
            jmethodID sa = (*env)->GetMethodID(env, c, "setAttributes", "(Landroid/view/WindowManager$LayoutParams;)V");
            (*env)->SetIntField(env, lp, f, 1);
            if (sa) (*env)->CallVoidMethod(env, win, sa, lp);
        }
    }
    jni_clear(env);
    m = (*env)->GetMethodID(env, c, "getDecorView", "()Landroid/view/View;");
    if (!m) { jni_clear(env); return; }
    dv = (*env)->CallObjectMethod(env, win, m);
    jni_clear(env);
    if (!dv) return;
    c = (*env)->GetObjectClass(env, dv);
    m = (*env)->GetMethodID(env, c, "setSystemUiVisibility", "(I)V");
    /* HIDE_NAVIGATION | FULLSCREEN | LAYOUT_STABLE | LAYOUT_HIDE_NAVIGATION | LAYOUT_FULLSCREEN | IMMERSIVE_STICKY */
    if (m) (*env)->CallVoidMethod(env, dv, m, (jint)0x1706);
    jni_clear(env);
}

/* ---------------- the game's own files, from the app ---------------- */

static int mkdirs(const char *path)
{
    char b[600];
    size_t i;
    snprintf(b, sizeof b, "%s", path);
    for (i = 1; b[i]; i++) if (b[i] == '/') { b[i] = 0; mkdir(b, 0775); b[i] = '/'; }
    return mkdir(b, 0775) == 0 || errno == EEXIST;
}
/* assets/files.txt lists the files (a path a line); assets/version.txt is the version, kept in the folder once done */
static void extract_assets(void)
{
    AAssetManager *am = g_tta_act->assetManager;
    AAsset *a;
    char vpath[600], have[64] = "", want[64] = "";
    FILE *f;
    char *list, *line, *save;
    size_t n;
    int done = 0;
    a = AAssetManager_open(am, "version.txt", AASSET_MODE_BUFFER);
    if (a) { int k = AAsset_read(a, want, sizeof want - 1); if (k > 0) want[k] = 0; AAsset_close(a); }
    snprintf(vpath, sizeof vpath, "%s/android_version.txt", g_tta_dir);
    if ((f = fopen(vpath, "r"))) { if (!fgets(have, sizeof have, f)) have[0] = 0; fclose(f); }
    if (want[0] && !strcmp(have, want)) return;
    a = AAssetManager_open(am, "files.txt", AASSET_MODE_BUFFER);
    if (!a) { tta_log("no file list in the app"); return; }
    n = (size_t)AAsset_getLength(a);
    list = (char *)malloc(n + 1);
    if (!list) { AAsset_close(a); return; }
    memcpy(list, AAsset_getBuffer(a), n); list[n] = 0;
    AAsset_close(a);
    tta_log("putting the game's files in %s (version %s)", g_tta_dir, want);
    for (line = strtok_r(list, "\n", &save); line; line = strtok_r(NULL, "\n", &save)) {
        char dst[700], *sl;
        AAsset *src;
        FILE *o;
        char buf[1 << 16];
        int k;
        size_t len = strlen(line);
        if (len && line[len - 1] == '\r') line[--len] = 0;
        if (!len) continue;
        snprintf(dst, sizeof dst, "%s/%s", g_tta_dir, line);
        if ((sl = strrchr(dst, '/'))) { *sl = 0; mkdirs(dst); *sl = '/'; }
        {   /* (g/<path> in the app: the folder's own files, under a name the build tools keep as they are) */
            char an[700];
            snprintf(an, sizeof an, "g/%s", line);
            src = AAssetManager_open(am, an, AASSET_MODE_STREAMING);
        }
        if (!src) { tta_log("missing in the app: %s", line); continue; }
        if (!(o = fopen(dst, "wb"))) { tta_log("cannot write %s: %s", dst, strerror(errno)); AAsset_close(src); continue; }
        while ((k = AAsset_read(src, buf, sizeof buf)) > 0) fwrite(buf, 1, (size_t)k, o);
        fclose(o);
        AAsset_close(src);
        done++;
    }
    free(list);
    if ((f = fopen(vpath, "w"))) { fputs(want, f); fclose(f); }
    tta_log("%d files put in place", done);
}

/* the disc's files: game_files/default.xbe (any case) */
static int have_game_files(void)
{
    char d[600];
    DIR *dd;
    struct dirent *de;
    int ok = 0;
    snprintf(d, sizeof d, "%s/game_files", g_tta_dir);
    if (!(dd = opendir(d))) return 0;
    while ((de = readdir(dd)) != NULL) if (!strcasecmp(de->d_name, "default.xbe")) { ok = 1; break; }
    closedir(dd);
    return ok;
}

int tta_game_files_there(void) { return have_game_files(); }

/* (1.0) the game's files from a disc image put in the app's folder (the picker's way is in android_launcher.c): installed with
 * the same progress, Cancel and checks (tta_install_flow); 1 when the game files are there afterwards. A failed one is not
 * tried again and again. */
extern int tt_android_iso_find(const char *game, char *out, int n);
extern int tta_install_flow(const char *iso, const char *label, char *note, size_t nn);
extern int tta_ui_fr(void);
extern int tt_android_xbe_ok(const char *game);
static char s_iso[600];
static int install_from_iso(void)
{
    static char tried[600], note[900];
    const char *name;
    int r;
    if (!tt_android_iso_find(g_tta_dir, s_iso, sizeof s_iso)) return 0;
    if (!strcmp(tried, s_iso)) return 0;
    snprintf(tried, sizeof tried, "%s", s_iso);
    name = strrchr(s_iso, '/'); name = name ? name + 1 : s_iso;
    r = tta_install_flow(s_iso, name, note, sizeof note);
    if (r == 0) {
        char m[900];
        snprintf(m, sizeof m, tta_ui_fr() ? "Le jeu est installé depuis %s.\n\nVous pouvez supprimer l'image disque du téléphone pour libérer sa place." :
                 "The game is installed from %s.\n\nYou can delete the disc image from the phone now to free its space.", name);
        tt_android_message(0, "The Two Towers Recompiled", m, NULL);
        return 1;
    }
    if (r != 2) {
        char m[1200];
        snprintf(m, sizeof m, tta_ui_fr() ? "Le jeu n'a pas pu être installé depuis %s :\n\n%s" : "The game could not be installed from %s:\n\n%s", name, note);
        tt_android_message(0, "The Two Towers Recompiled", m, NULL);
    }
    return 0;
}

/* the language, the first time: the device's, when the app has tables for it (lang/<code>), else English; written to the ini's
 * Language setting, which the launcher's Language row shows and changes, and which the game takes as the console's language */
extern unsigned int GetPrivateProfileStringA(const char *sec, const char *key, const char *def, char *out, unsigned int n, const char *file);
extern int WritePrivateProfileStringA(const char *sec, const char *key, const char *val, const char *file);
static int default_language(void)
{
    { extern void tta_i18n_init(void); tta_i18n_init(); }
    char ini[600], v[32] = "", lang[3] = "", cty[3] = "", d[640];
    struct stat st;
    AConfiguration *c;
    snprintf(ini, sizeof ini, "%s/twotowers_recomp.ini", g_tta_dir);
    GetPrivateProfileStringA("Language", "language", "", v, sizeof v, ini);
    if (v[0]) return 0;
    c = AConfiguration_new();
    AConfiguration_fromAssetManager(c, g_tta_act->assetManager);
    AConfiguration_getLanguage(c, lang);
    AConfiguration_getCountry(c, cty);
    AConfiguration_delete(c);
    snprintf(v, sizeof v, "%s", lang[0] ? lang : "en");
    if (!strcmp(v, "pt")) snprintf(v, sizeof v, "pt-%s", !strcmp(cty, "PT") ? "PT" : "BR");
    if (!strcmp(v, "zh")) snprintf(v, sizeof v, "zh-%s", (!strcmp(cty, "TW") || !strcmp(cty, "HK")) ? "Hant" : "Hans");
    if (!strcmp(v, "nb") || !strcmp(v, "no")) snprintf(v, sizeof v, "nb");
    snprintf(d, sizeof d, "%s/lang/%s", g_tta_dir, v);
    if (stat(d, &st) != 0) snprintf(v, sizeof v, "en");
    WritePrivateProfileStringA("Language", "language", v, ini);
    tta_log("language: %s (the device's)", v);
    return 1;
}

/* the game's folder (the phone's own storage, or the SD card / USB drive chosen in "Game storage"): made, its files put in */
static void setup_dir(void)
{
    char gf[600];
    tta_storage_init();
    mkdirs(g_tta_dir);
    setenv("TT_ANDROID_DIR", g_tta_dir, 1);
    if (chdir(g_tta_dir) != 0) tta_log("chdir %s: %s", g_tta_dir, strerror(errno));
    snprintf(gf, sizeof gf, "%s/game_files", g_tta_dir);   /* (made, so it is there to copy into) */
    mkdirs(gf);
    extract_assets();
}

static void *game_thread(void *arg)
{
    { extern void tta_i18n_init(void); tta_i18n_init(); }
    static char *argv[] = { "twotowers_recomp", NULL };
    (void)arg;
    /* (no PC launcher to start for the GLOS69 pack -- the app's own launcher makes it ready -- and textures_custom read once
     * as the game starts, not looked through again every two seconds on the drawing thread: a phone's storage is slow) */
    if (!getenv("RECOMP_ULTRA_BUILDER")) setenv("RECOMP_ULTRA_BUILDER", "", 1);
    if (!getenv("RECOMP_ULTRA_CUSTOM_NOWATCH")) setenv("RECOMP_ULTRA_CUSTOM_NOWATCH", "1", 1);
    if (g_tta_act && g_tta_act->internalDataPath && !getenv("RECOMP_DISK_IMAGE_DIR")) {   /* the Xbox disk images (5 GB at full size): in the app's own storage, an SD card's exFAT has no sparse files */
        char di[600];
        snprintf(di, sizeof di, "%s/disk", g_tta_act->internalDataPath);
        setenv("RECOMP_DISK_IMAGE_DIR", di, 1);
    }
    {   /* (testing) <game folder>/env.txt: lines NAME=VALUE put in the environment, for the runtime's RECOMP_* switches and the TT_* ones */
        char ep[640]; FILE *ef;
        tta_storage_init();
        snprintf(ep, sizeof ep, "%s/env.txt", g_tta_dir);
        if ((ef = fopen(ep, "r")) != NULL) {
            char ln[256];
            while (fgets(ln, sizeof ln, ef)) {
                char *eq = strchr(ln, '='), *nlp;
                if (ln[0] == '#' || !eq) continue;
                *eq++ = 0; if ((nlp = strpbrk(eq, "\r\n")) != NULL) *nlp = 0;
                setenv(ln, eq, 1);
            }
            fclose(ef);
        }
    }
    tta_storage_init();
    if (!tta_storage_chosen()) {   /* first start with a card in: where should the game (4 GB or more) live? */
        TtaVol v[8];
        char gf[600];
        struct stat st;
        if (tta_storage_list(v, 8) > 1) {
            snprintf(gf, sizeof gf, "%s/game_files", v[0].path);
            if (stat(gf, &st) != 0) tta_storage_screen(1);   /* (a game already set up in the phone's own storage is kept there) */
        }
    }
    for (;;) {
        int r, first_run;
        setup_dir();
        first_run = default_language();
        while (!have_game_files() || !tt_android_xbe_ok(g_tta_dir)) {
            static char note[900];
            if (have_game_files() && !note[0]) snprintf(note, sizeof note, "%s", tta_ui_fr() ? "Les fichiers du jeu installés ne sont pas ceux d'un disque pris en charge : choisissez de nouveau l'image disque." : "The installed game files are not those of a supported disc: choose the disc image again.");
            extern int tta_setup_screen(const char *note);
            extern int tta_choose_disc(char *path, size_t pn, char *label, size_t ln, char *note, size_t nn);
            int sr;
            if (install_from_iso()) break;   /* (an .iso put in the app's folder: installed at once) */
            sr = tta_setup_screen(note);
            if (sr == 2) { note[0] = 0; setup_dir(); continue; }   /* another storage: the folder is made there */
            if (sr == 1) {
                char path[64], label[400];
                note[0] = 0;
                if (tta_choose_disc(path, sizeof path, label, sizeof label, note, sizeof note)) {
                    int ir = tta_install_flow(path, label, note, sizeof note);
                    if (ir == 0) {
                        tt_android_message(0, "The Two Towers Recompiled", tta_ui_fr() ? "Le jeu est installé.\n\nL'image disque n'est pas copiée : elle reste où vous l'avez choisie." :
                                           "The game is installed.\n\nThe disc image itself is not copied: it stays where you chose it.", NULL);
                        break;
                    }
                    if (ir == 2) note[0] = 0;
                }
            }
        }
        {   /* the launcher (Play, the mods, the textures, the settings, the storage) only when it is wanted: the first start, the game's
             * files missing or not accepted (above), or the in-game menu asked to come back to it (show_setup). Otherwise the game starts. */
            extern int tt_android_launcher(void);
            char sp[640];
            int show = first_run;
            snprintf(sp, sizeof sp, "%s/show_setup", g_tta_dir);
            if (access(sp, F_OK) == 0) { show = 1; unlink(sp); }
            if (show) r = tt_android_launcher();
            else { extern void tta_game_env(void); tta_game_env(); r = 1; }
        }
        if (r != 2) break;
    }
    { extern void tta_skip_start(void); tta_skip_start(); }
    { extern void tta_gfx_action_install(void); tta_gfx_action_install(); }
    tta_log("starting the game in %s", g_tta_dir);
    main(1, argv);
    tta_log("the game ended");
    ANativeActivity_finish(g_tta_act);
    return NULL;
}

/* ---------------- the activity's callbacks (its main thread) ---------------- */

static int input_cb(int fd, int events, void *data)
{
    AInputQueue *q = (AInputQueue *)data;
    AInputEvent *e = NULL;
    (void)fd; (void)events;
    while (AInputQueue_getEvent(q, &e) >= 0) {
        int h;
        if (AInputQueue_preDispatchEvent(q, e)) continue;
        h = tta_input_event(e);
        AInputQueue_finishEvent(q, e, h);
    }
    return 1;
}
static void on_queue_created(ANativeActivity *a, AInputQueue *q)
{
    (void)a;
    s_queue = q;
    AInputQueue_attachLooper(q, ALooper_forThread(), 1, input_cb, q);
}
static void on_queue_destroyed(ANativeActivity *a, AInputQueue *q)
{
    (void)a;
    AInputQueue_detachLooper(q);
    if (s_queue == q) s_queue = NULL;
}
static void on_window_created(ANativeActivity *a, ANativeWindow *w) { (void)a; tta_window_created(w); }
static void on_window_destroyed(ANativeActivity *a, ANativeWindow *w) { (void)a; tta_window_destroyed(w); }
static void on_window_resized(ANativeActivity *a, ANativeWindow *w) { (void)a; tta_window_created(w); }
static void on_focus(ANativeActivity *a, int on) { if (on) immersive(a); }
static void on_pause(ANativeActivity *a) { (void)a; tta_paused(1); }
static void on_resume(ANativeActivity *a) { (void)a; tta_paused(0); immersive(a); }
static void on_destroy(ANativeActivity *a) { (void)a; tta_log("the app closed"); _exit(0); }

JNIEXPORT jint JNI_OnLoad(JavaVM *vm, void *r) { (void)vm; (void)r; return JNI_VERSION_1_6; }

JNIEXPORT void ANativeActivity_onCreate(ANativeActivity *a, void *saved, size_t n)
{
    (void)saved; (void)n;
    /* (Android 11+) no tags in the top byte of the heap's pointers: the recompiled code keeps host pointers as plain numbers */
    mallopt(-204 /* M_BIONIC_SET_HEAP_TAGGING_LEVEL */, 0 /* M_HEAP_TAGGING_LEVEL_NONE */);
    g_tta_act = a;
    a->callbacks->onNativeWindowCreated = on_window_created;
    a->callbacks->onNativeWindowDestroyed = on_window_destroyed;
    a->callbacks->onNativeWindowResized = on_window_resized;
    a->callbacks->onInputQueueCreated = on_queue_created;
    a->callbacks->onInputQueueDestroyed = on_queue_destroyed;
    a->callbacks->onWindowFocusChanged = on_focus;
    a->callbacks->onPause = on_pause;
    a->callbacks->onResume = on_resume;
    a->callbacks->onDestroy = on_destroy;
    ANativeActivity_setWindowFlags(a, AWINDOW_FLAG_KEEP_SCREEN_ON | AWINDOW_FLAG_FULLSCREEN, 0);
    immersive(a);
    if (!s_started) {
        pthread_t th;
        pthread_attr_t at;
        s_started = 1;
        pthread_attr_init(&at);
        pthread_attr_setstacksize(&at, 8u << 20);
        pthread_attr_setdetachstate(&at, PTHREAD_CREATE_DETACHED);
        pthread_create(&th, &at, game_thread, NULL);
    }
}
