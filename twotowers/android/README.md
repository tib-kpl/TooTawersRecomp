# Android

The Android port: a NativeActivity app (no Java) for arm64 phones and tablets, Android 8.0 and newer, OpenGL ES 3.

- `sdl_android.c`: the SDL2 the game is built against, done with EGL / OpenGL ES, AAudio and the activity's input (touch controls, up to 4 controllers)
- `android_main.c`: the activity, the game's files, the first-run screen
- `android_launcher.c`: the screen before the game (mods, textures, graphics, controls)
- `packaging/`: makes and signs the APK without the Android SDK (`build_apk.sh`, `mkapk.py`), the icons and fonts

## Building

Needs llvm-mingw's clang (or the NDK's) and the NDK's sysroot.

```
TT_CLANG_DIR=<clang bin> TT_NDK_SYSROOT=<ndk sysroot> cmake -G Ninja -DCMAKE_BUILD_TYPE=Release -DTT_ANDROID_VERSION=1.0.1 \
  -DCMAKE_TOOLCHAIN_FILE=twotowers/android/android-arm64.toolchain.cmake -DSDL2_DIR=twotowers/android/cmake twotowers
ninja
TT_CLANG_DIR=<clang bin> twotowers/android/packaging/build_apk.sh libtwotowers.so <Linux release folder> TwoTowers.apk 1.0.1 21
```

The APK is signed with `packaging/apk-key.pem` / `apk-cert.der` (not in the repository). Keep the same key for every release, or the app cannot be updated in place.

The game's disc files are not part of the app: they go in `Android/data/com.twotowers.recomp/files/game_files` on the device.

Game storage: by default the game lives in the phone's own storage (the folder above). When an SD card or USB drive is mounted, the app asks once where to put the game (about 5 GB), and the launcher's Game tab has a Game storage row to change it later (files are not moved; the game is set up in the chosen storage, so the disc image goes there). The choice is the one line file `storage_dir` in the app's private files folder; if that volume is not mounted at start, the phone's own storage is used for that run. Code: `android_storage.c` (volumes through `Context.getExternalFilesDirs`, JNI), `tta_storage_screen` in `android_launcher.c`.
