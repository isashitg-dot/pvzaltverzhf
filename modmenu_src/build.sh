#!/usr/bin/env bash
# Rebuild the AltverZ mod menu APK.
#
#   ./build.sh <input.apk> [output_dir]
#
# Requirements: JDK 17, Android SDK (build-tools 34, platforms;android-34),
# Android NDK r26, cmake, ninja, git, python3, apktool.jar and baksmali.jar.
# Override tool paths with ANDROID_HOME, ANDROID_NDK, APKTOOL_JAR, BAKSMALI_JAR.
set -euo pipefail

HERE="$(cd "$(dirname "$0")" && pwd)"
IN_APK="$(realpath "${1:?usage: build.sh <input.apk> [output_dir]}")"
OUT="$(realpath -m "${2:-$HERE/../dist}")"
ANDROID_HOME="${ANDROID_HOME:-/opt/android}"
ANDROID_NDK="${ANDROID_NDK:-$ANDROID_HOME/ndk/26.3.11579264}"
BT="${BUILD_TOOLS:-$ANDROID_HOME/build-tools/34.0.0}"
ANDROID_JAR="${ANDROID_JAR:-$ANDROID_HOME/platforms/android-34/android.jar}"
APKTOOL_JAR="${APKTOOL_JAR:-$ANDROID_HOME/apktool.jar}"
BAKSMALI_JAR="${BAKSMALI_JAR:-$ANDROID_HOME/baksmali.jar}"
WORK="${WORK:-/tmp/altverz_build}"
ABI=arm64-v8a
DOBBY_COMMIT=0932d69c320e786672361ab53825ba8f4245e9d3

mkdir -p "$WORK" "$OUT"

# 1. Dobby (static) ---------------------------------------------------------------------
if [ ! -d "$WORK/dobby/.git" ]; then
  git clone -q https://github.com/jmpews/Dobby.git "$WORK/dobby"
fi
git -C "$WORK/dobby" checkout -q "$DOBBY_COMMIT"

# 2. libAltverZMod.so -------------------------------------------------------------------
cmake -S "$HERE/jni" -B "$WORK/native" -G Ninja \
  -DCMAKE_TOOLCHAIN_FILE="$ANDROID_NDK/build/cmake/android.toolchain.cmake" \
  -DANDROID_ABI=$ABI -DANDROID_PLATFORM=android-21 -DANDROID_STL=c++_static \
  -DCMAKE_BUILD_TYPE=Release -DDOBBY_DIR="$WORK/dobby" >/dev/null
ninja -C "$WORK/native" AltverZMod >/dev/null
"$ANDROID_NDK/toolchains/llvm/prebuilt/linux-x86_64/bin/llvm-strip" --strip-unneeded \
  -o "$WORK/libAltverZMod.so" "$WORK/native/libAltverZMod.so"

# 3. Java UI -> dex -> smali ------------------------------------------------------------
rm -rf "$WORK/classes" "$WORK/dex" "$WORK/smali_mod" && mkdir -p "$WORK/classes" "$WORK/dex"
javac -encoding UTF-8 -source 8 -target 8 -nowarn -bootclasspath "$ANDROID_JAR" -d "$WORK/classes" \
  $(find "$HERE/java" -name '*.java')
"$BT/d8" --release --min-api 19 --lib "$ANDROID_JAR" --output "$WORK/dex" \
  $(find "$WORK/classes" -name '*.class')
java -jar "$BAKSMALI_JAR" d "$WORK/dex/classes.dex" -o "$WORK/smali_mod"

# 4. Decode, inject, rebuild ------------------------------------------------------------
rm -rf "$WORK/work_apk"
java -jar "$APKTOOL_JAR" d -f --only-main-classes "$IN_APK" -o "$WORK/work_apk" >/dev/null
W="$WORK/work_apk"
N=2; while [ -d "$W/smali_classes$N" ]; do N=$((N+1)); done
mkdir -p "$W/smali_classes$N" && cp -r "$WORK/smali_mod/." "$W/smali_classes$N/"
cp "$WORK/libAltverZMod.so" "$W/lib/$ABI/libAltverZMod.so"
python3 "$HERE/tools/inject_smali.py" "$W"
# apktool >= 2.10 uses aapt2 by default; the old --use-aapt2 flag no longer exists.
java -jar "$APKTOOL_JAR" b "$W" -o "$WORK/altverz_unsigned.apk" >/dev/null

# 5. Align + sign -----------------------------------------------------------------------
KS="${KEYSTORE:-$WORK/altverz_mod.keystore}"
if [ ! -f "$KS" ]; then
  keytool -genkeypair -keystore "$KS" -storepass android -keypass android -alias altverzmod \
    -keyalg RSA -keysize 2048 -validity 10000 -dname "CN=AltverZ Mod, O=Mod, C=US" >/dev/null 2>&1
fi
"$BT/zipalign" -p -f 4 "$WORK/altverz_unsigned.apk" "$WORK/altverz_aligned.apk"
"$BT/apksigner" sign --ks "$KS" --ks-pass pass:android --ks-key-alias altverzmod \
  --v1-signing-enabled true --v2-signing-enabled true --v3-signing-enabled true \
  --out "$OUT/altverz_modmenu_signed.apk" "$WORK/altverz_aligned.apk"
"$BT/apksigner" verify --verbose "$OUT/altverz_modmenu_signed.apk"
echo "Built $OUT/altverz_modmenu_signed.apk"
