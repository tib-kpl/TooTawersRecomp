#!/bin/bash
# Rebuilds packaging/picker.dex from android/java (the disc image chooser). Needs a JDK's javac, the SDK's android.jar and d8.jar.
# TT_JAVA_HOME, TT_ANDROID_JAR (platforms/android-34/android.jar), TT_D8_JAR (build-tools/<v>/lib/d8.jar)
set -e
HERE=$(cd "$(dirname "$0")" && pwd)
T=$(mktemp -d)
"$TT_JAVA_HOME/bin/javac" --release 8 -cp "$TT_ANDROID_JAR" -d "$T/c" "$HERE/../java/com/twotowers/recomp/PickerActivity.java"
"$TT_JAVA_HOME/bin/java" -cp "$TT_D8_JAR" com.android.tools.r8.D8 --min-api 26 --lib "$TT_ANDROID_JAR" --output "$T/d" "$T/c/com/twotowers/recomp/PickerActivity.class"
cp "$T/d/classes.dex" "$HERE/picker.dex"
rm -rf "$T"
