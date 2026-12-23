/* android_disc.c -- (Android) the disc image chooser: the system's document picker, started through the small Java activity in the
 * APK (java/com/twotowers/recomp/PickerActivity.java: the app itself is native, a NativeActivity with no Java of its own).
 * The activity answers with a file, picker_result.txt in the game's folder: "ok", the file descriptor of the chosen document
 * (the app owns it from then on), its name and size; or "cancel"; or "error" and a reason. No storage permission is needed:
 * the picker hands over the one file the person chose, wherever it is (the phone, an SD card, Download ...). */
#include <jni.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include "tt_android.h"

static void result_path(char *o, size_t n) { snprintf(o, n, "%s/picker_result.txt", g_tta_dir); }

/* starts the picker; 1 when it was started */
int tta_disc_pick_start(void)
{
    JavaVM *vm = g_tta_act ? g_tta_act->vm : NULL;
    JNIEnv *env = NULL;
    int attached = 0, ok = 0;
    char rp[600];
    if (!vm) return 0;
    result_path(rp, sizeof rp);
    unlink(rp);
    if ((*vm)->GetEnv(vm, (void **)&env, JNI_VERSION_1_6) != JNI_OK) {
        if ((*vm)->AttachCurrentThread(vm, &env, NULL) != JNI_OK) return 0;
        attached = 1;
    }
    {
        jobject ctx = g_tta_act->clazz;
        jclass ic = (*env)->FindClass(env, "android/content/Intent");
        jmethodID ctor = (*env)->GetMethodID(env, ic, "<init>", "()V");
        jmethodID setcn = (*env)->GetMethodID(env, ic, "setClassName", "(Landroid/content/Context;Ljava/lang/String;)Landroid/content/Intent;");
        jmethodID put = (*env)->GetMethodID(env, ic, "putExtra", "(Ljava/lang/String;Ljava/lang/String;)Landroid/content/Intent;");
        jclass cc = (*env)->GetObjectClass(env, ctx);
        jmethodID start = (*env)->GetMethodID(env, cc, "startActivity", "(Landroid/content/Intent;)V");
        jobject in = (*env)->NewObject(env, ic, ctor);
        jstring cn = (*env)->NewStringUTF(env, "com.twotowers.recomp.PickerActivity"), k = (*env)->NewStringUTF(env, "result"), v = (*env)->NewStringUTF(env, rp);
        (*env)->CallObjectMethod(env, in, setcn, ctx, cn);
        (*env)->CallObjectMethod(env, in, put, k, v);
        (*env)->CallVoidMethod(env, ctx, start, in);
        if ((*env)->ExceptionCheck(env)) { (*env)->ExceptionDescribe(env); (*env)->ExceptionClear(env); }
        else ok = 1;
    }
    if (attached) (*vm)->DetachCurrentThread(vm);
    tta_log("disc picker %s", ok ? "started" : "could not be started");
    return ok;
}

/* 0 nothing yet; 1 a file was chosen (*fd, name, *size); 2 cancelled; 3 failed (name holds the reason) */
int tta_disc_pick_poll(int *fd, char *name, size_t n, long long *size)
{
    char rp[600], line[600], st[16];
    FILE *f;
    result_path(rp, sizeof rp);
    if (!(f = fopen(rp, "r"))) return 0;
    if (!fgets(st, sizeof st, f)) { fclose(f); return 0; }
    st[strcspn(st, "\r\n")] = 0;
    if (!strcmp(st, "ok")) {
        int r = 0;
        if (fgets(line, sizeof line, f)) { *fd = atoi(line); r++; }
        if (fgets(line, sizeof line, f)) { line[strcspn(line, "\r\n")] = 0; snprintf(name, n, "%s", line); r++; }
        if (fgets(line, sizeof line, f)) { *size = atoll(line); r++; }
        fclose(f); unlink(rp);
        return r == 3 ? 1 : 3;
    }
    if (!strcmp(st, "error")) {
        name[0] = 0;
        if (fgets(line, sizeof line, f)) { line[strcspn(line, "\r\n")] = 0; snprintf(name, n, "%s", line); }
        fclose(f); unlink(rp);
        return 3;
    }
    fclose(f); unlink(rp);
    return 2;
}
