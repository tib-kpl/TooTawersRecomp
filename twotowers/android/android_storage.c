/* android_storage.c -- (Android) where the game's folder is: the phone's own storage (Android/data/<app>/files, the
 * default) or a removable volume (an SD card, a USB drive) when one is mounted.
 *
 * The volumes come from Context.getExternalFilesDirs(null) (index 0 is the phone's own storage); only the ones whose
 * Environment.getExternalStorageState is "mounted" are offered. The choice is a small private file, storage_dir, in the
 * app's internal files folder (a path on a line), readable here without any Java. When the saved volume is not there
 * (card out), the phone's own storage is used for that run and the choice is kept. */
#include <errno.h>
#include <jni.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <unistd.h>
#include "tt_android.h"

static void jclr(JNIEnv *env) { if ((*env)->ExceptionCheck(env)) (*env)->ExceptionClear(env); }

static void vol_space(TtaVol *v)
{
    struct statvfs sv;
    v->free_b = v->total_b = 0;
    if (statvfs(v->path, &sv) == 0) {
        v->free_b = (uint64_t)sv.f_bavail * (uint64_t)sv.f_frsize;
        v->total_b = (uint64_t)sv.f_blocks * (uint64_t)sv.f_frsize;
    }
}

static void vol_name(TtaVol *v)
{
    /* /storage/<uuid>/Android/data/... -> "SD card / USB (<uuid>)" */
    const char *p = strstr(v->path, "/storage/");
    if (!v->removable) { snprintf(v->name, sizeof v->name, "Internal storage"); return; }
    if (p && strncmp(p, "/storage/emulated", 17) != 0) {
        char id[32];
        size_t n = strcspn(p + 9, "/");
        if (n >= sizeof id) n = sizeof id - 1;
        memcpy(id, p + 9, n); id[n] = 0;
        snprintf(v->name, sizeof v->name, "SD card / USB (%s)", id);
    } else snprintf(v->name, sizeof v->name, "SD card / USB");
}

static void mkdirs_(const char *path)
{
    char b[600];
    size_t i;
    snprintf(b, sizeof b, "%s", path);
    for (i = 1; b[i]; i++) if (b[i] == '/') { b[i] = 0; mkdir(b, 0775); b[i] = '/'; }
    mkdir(b, 0775);
}

/* the volumes, the phone's own first; returns how many (>= 1). Needs the activity (g_tta_act) */
int tta_storage_list(TtaVol *out, int max)
{
    int n = 0, k;
    JavaVM *vm = g_tta_act ? g_tta_act->vm : NULL;
    JNIEnv *env = NULL;
    int attached = 0;
    if (max < 1) return 0;
    if (vm) {
        if ((*vm)->GetEnv(vm, (void **)&env, JNI_VERSION_1_6) != JNI_OK) {
            if ((*vm)->AttachCurrentThread(vm, &env, NULL) != JNI_OK) env = NULL; else attached = 1;
        }
    }
    if (env) {
        jobject ctx = g_tta_act->clazz;
        jclass cc = (*env)->GetObjectClass(env, ctx);
        jmethodID gd = (*env)->GetMethodID(env, cc, "getExternalFilesDirs", "(Ljava/lang/String;)[Ljava/io/File;");
        jclass fc = (*env)->FindClass(env, "java/io/File");
        jclass ec = (*env)->FindClass(env, "android/os/Environment");
        jmethodID gp = fc ? (*env)->GetMethodID(env, fc, "getAbsolutePath", "()Ljava/lang/String;") : NULL;
        jmethodID gs = ec ? (*env)->GetStaticMethodID(env, ec, "getExternalStorageState", "(Ljava/io/File;)Ljava/lang/String;") : NULL;
        jclr(env);
        if (gd && gp && gs) {
            jobjectArray arr = (jobjectArray)(*env)->CallObjectMethod(env, ctx, gd, (jstring)NULL);
            jclr(env);
            if (arr) {
                jsize len = (*env)->GetArrayLength(env, arr), i;
                for (i = 0; i < len && n < max; i++) {
                    jobject f = (*env)->GetObjectArrayElement(env, arr, i);
                    jstring ps, ss;
                    const char *pc, *sc;
                    int mounted = 0;
                    if (!f) { jclr(env); continue; }
                    ss = (jstring)(*env)->CallStaticObjectMethod(env, ec, gs, f);
                    jclr(env);
                    if (ss) {
                        sc = (*env)->GetStringUTFChars(env, ss, NULL);
                        if (sc) { mounted = !strcmp(sc, "mounted"); (*env)->ReleaseStringUTFChars(env, ss, sc); }
                        (*env)->DeleteLocalRef(env, ss);
                    }
                    ps = (jstring)(*env)->CallObjectMethod(env, f, gp);
                    jclr(env);
                    if (ps && (mounted || i == 0)) {
                        pc = (*env)->GetStringUTFChars(env, ps, NULL);
                        if (pc) {
                            snprintf(out[n].path, sizeof out[n].path, "%s", pc);
                            out[n].removable = (i != 0);
                            n++;
                            (*env)->ReleaseStringUTFChars(env, ps, pc);
                        }
                    }
                    if (ps) (*env)->DeleteLocalRef(env, ps);
                    (*env)->DeleteLocalRef(env, f);
                }
                (*env)->DeleteLocalRef(env, arr);
            }
        }
        jclr(env);
    }
    if (attached) (*vm)->DetachCurrentThread(vm);
    if (n == 0 || out[0].removable) {
        /* (no phone's-own entry from Java: the plain external files folder is it) */
        const char *b = g_tta_act->externalDataPath ? g_tta_act->externalDataPath : g_tta_act->internalDataPath;
        if (n >= max) n = max - 1;
        for (k = n; k > 0; k--) out[k] = out[k - 1];
        n++;
        snprintf(out[0].path, sizeof out[0].path, "%s", b ? b : "/sdcard/TwoTowers");
        out[0].removable = 0;
    }
    for (k = 0; k < n; k++) {
        mkdirs_(out[k].path);
        vol_name(&out[k]);
        vol_space(&out[k]);
    }
    return n;
}

static void saved_path(char *out, size_t n)
{
    char f[600];
    FILE *fp;
    out[0] = 0;
    if (!g_tta_act || !g_tta_act->internalDataPath) return;
    snprintf(f, sizeof f, "%s/storage_dir", g_tta_act->internalDataPath);
    if ((fp = fopen(f, "r"))) {
        if (fgets(out, (int)n, fp)) {
            size_t l = strlen(out);
            while (l && (out[l - 1] == '\n' || out[l - 1] == '\r' || out[l - 1] == ' ')) out[--l] = 0;
        } else out[0] = 0;
        fclose(fp);
    }
}

/* the chosen volume's folder, written to g_tta_dir (the phone's own storage when nothing is chosen, or the chosen one
 * is not mounted now); returns 1 when it is a removable volume */
int tta_storage_init(void)
{
    TtaVol v[8];
    char sv[512];
    int n = tta_storage_list(v, 8), i;
    saved_path(sv, sizeof sv);
    snprintf(g_tta_dir, sizeof g_tta_dir, "%s", v[0].path);
    if (sv[0] && strcmp(sv, v[0].path) != 0) {
        for (i = 1; i < n; i++) if (!strcmp(sv, v[i].path)) { snprintf(g_tta_dir, sizeof g_tta_dir, "%s", sv); return 1; }
        tta_log("the chosen storage %s is not there: using the phone's own storage this time", sv);
    }
    return 0;
}

/* 1 when a choice was ever saved */
int tta_storage_chosen(void)
{
    char sv[512];
    saved_path(sv, sizeof sv);
    return sv[0] != 0;
}

/* remembers the volume (its folder) the game lives in; 1 when written */
int tta_storage_save(const char *path)
{
    char f[600], t[610];
    FILE *fp;
    if (!g_tta_act || !g_tta_act->internalDataPath || !path) return 0;
    mkdirs_(g_tta_act->internalDataPath);
    snprintf(f, sizeof f, "%s/storage_dir", g_tta_act->internalDataPath);
    snprintf(t, sizeof t, "%s.tmp", f);
    if (!(fp = fopen(t, "w"))) return 0;
    fprintf(fp, "%s\n", path);
    if (fclose(fp) != 0) return 0;
    return rename(t, f) == 0;
}

/* "12.3 GB" */
void tta_fmt_size(uint64_t b, char *o, size_t n)
{
    if (b >= (1ull << 30)) snprintf(o, n, "%.1f GB", (double)b / (double)(1ull << 30));
    else snprintf(o, n, "%.0f MB", (double)b / (double)(1ull << 20));
}
