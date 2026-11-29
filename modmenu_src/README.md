# AltverZ Mod Menu — sources

Floating mod menu for PvZ 2: AltverZ 1.8.3f (`com.ea.game.pvz2_auz`, arm64-v8a).

```
jni/main.cpp        hooks, feature table, JNI bridge (Dobby inline hooks)
jni/offsets.h       libPVZ2.so offsets + expected GNU build-id
jni/CMakeLists.txt  NDK build; links Dobby (jmpews/Dobby @ 0932d69) statically
java/.../ModMenu.java  UI attached to the Activity DecorView (no overlay permission)
tools/inject_smali.py  adds ModMenu.start(this) after super.onCreate in PvZ2GameActivity
tools/re/           reverse-engineering scripts used to find the offsets
build.sh            full pipeline: Dobby -> .so -> dex -> smali -> apktool b -> zipalign -> apksigner
```

## Build

```sh
./build.sh path/to/altverz.apk ../dist
```

Needs JDK 17, Android SDK build-tools 34 + platform 34, NDK r26, cmake, ninja, git,
`apktool.jar` (2.10) and `baksmali.jar` (see variables at the top of `build.sh`).
The original APK is decoded with `--only-main-classes`, so the root `assets.dex` stays byte-identical.
`apktool b` uses aapt2 by default since apktool 2.10 (build.sh passes no aapt flag).

## Runtime behaviour

1. `PvZ2GameActivity.<clinit>` loads `libPVZ2.so` and `libSnowie.so` (unchanged).
2. `onCreate` calls `ModMenu.start(activity)`, which loads `libAltverZMod.so`.
3. A background thread waits for `dlopen("libPVZ2.so", RTLD_NOLOAD)` and `libSnowie.so`, then sleeps 3 s.
4. It resolves the load bias with `dl_iterate_phdr`, checks the GNU build-id and installs Dobby hooks.
   On a build-id mismatch no hook is installed and the menu shows the reason.
5. The UI only writes atomics. Game calls (add coins, kill all, …) run on the game thread inside `Board::Update`.
6. The floating button is drawn on a Canvas at runtime (PvZ sun on a lawn-green badge, no packaged
   resources) and carries a live status dot: green = hooks active, amber = waiting for libraries,
   red = failure / build-id mismatch. The panel header reuses the badge and adds a version line
   ("AltverZ 1.8.3f · Mod Menu v1.1") and a "Reset all to defaults" button.

## Porting to a new AltverZ build

Set `PVZ2_SO=/path/libPVZ2.so RE_WORKDIR=/tmp/re` and run:

```sh
python3 tools/re/rtti.py $PVZ2_SO 5Board 6Zombie 5Plant   # writes rtti.json (RE_WORKDIR = cwd)
python3 tools/re/index.py                               # xref + call index (index.pkl)
python3 tools/re/reflall.py                             # reflection field/method map (reflall.pkl)
python3 tools/re/fieldw.py 0x184 str w                  # writers of a field offset
```

Then re-check every row of `dist/OFFSETS_REPORT.md` and update `jni/offsets.h` (including `kBuildId`).
