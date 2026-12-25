#!/bin/sh
# Build work/android/nfspu.apk (debug-signed, for your own devices; no game data).
#   tools/android/build_apk.sh [abi ...]     default: arm64-v8a x86_64
set -e
cd "$(dirname "$0")/../.."
ROOT=$PWD
SDK=${ANDROID_SDK:-$HOME/Android/Sdk}
NDK=${NDK:-$SDK/ndk/27.2.12479018}
BT=$SDK/build-tools/35.0.0
JAR=$SDK/platforms/android-35/android.jar
SDL2_SRC=${SDL2_SRC:-$HOME/r36s/android/SDL2-2.32.10}
TTF_SRC=${TTF_SRC:-$ROOT/work/android/SDL2_ttf-2.22.0}
CMAKE=$SDK/cmake/3.22.1/bin
W=$ROOT/work/android
A=$ROOT/tools/android
rm -rf $W/apk && mkdir -p $W/apk/lib $W/apk/classes $W/apk/dex $W/apk/assets/fonts
for abi in ${@:-arm64-v8a x86_64}; do
    $CMAKE/cmake -S $A -B $W/build-$abi -G Ninja -DCMAKE_MAKE_PROGRAM=$CMAKE/ninja \
        -DCMAKE_TOOLCHAIN_FILE=$NDK/build/cmake/android.toolchain.cmake -DANDROID_ABI=$abi \
        -DANDROID_PLATFORM=android-29 -DCMAKE_BUILD_TYPE=Release -DSDL2_SRC=$SDL2_SRC -DTTF_SRC=$TTF_SRC \
        "-DCMAKE_C_FLAGS=-ffile-prefix-map=$SDL2_SRC=SDL2 -ffile-prefix-map=$TTF_SRC=SDL_ttf -ffile-prefix-map=$ROOT=." >/dev/null
    $CMAKE/cmake --build $W/build-$abi --target main SDL2
    mkdir -p $W/apk/lib/$abi
    for so in $(find $W/build-$abi -name libmain.so -o -name libSDL2.so); do
        $NDK/toolchains/llvm/prebuilt/linux-x86_64/bin/llvm-strip --strip-unneeded -o $W/apk/lib/$abi/$(basename $so) $so
    done
done
# Sans Narrow is left out: the game does not ask for it and its licence differs
for f in Sans Serif Mono; do cp /usr/share/fonts/truetype/liberation/Liberation$f-*.ttf $W/apk/assets/fonts/; done
L=$W/apk/assets/licenses
mkdir -p $L
cp LICENSE $L/nfspu.txt
cp NOTICE $L/NOTICE.txt
cp tools/pcrecomp/LICENSE $L/pcrecomp.txt
cp tools/r36s/port/licenses/blast-zlib.txt $L/
cp $SDL2_SRC/LICENSE.txt $L/SDL2.txt
cp $TTF_SRC/LICENSE.txt $L/SDL_ttf.txt
cp $TTF_SRC/external/freetype/docs/FTL.TXT $L/FreeType-FTL.txt
cp /usr/share/doc/fonts-liberation/copyright $L/Liberation-fonts.txt
$BT/aapt2 compile --dir $A/res -o $W/apk/res.zip
$BT/aapt2 link -o $W/apk/base.apk -I $JAR --manifest $A/AndroidManifest.xml -A $W/apk/assets $W/apk/res.zip
javac --release 17 -nowarn -classpath $JAR -d $W/apk/classes \
    $SDL2_SRC/android-project/app/src/main/java/org/libsdl/app/*.java $A/java/local/nfspu/*.java
$BT/d8 --min-api 29 --lib $JAR --output $W/apk/dex $(find $W/apk/classes -name '*.class')
(cd $W/apk/dex && zip -q ../base.apk classes.dex)
(cd $W/apk && zip -qr -0 base.apk lib)
$BT/zipalign -f -P 16 4 $W/apk/base.apk $W/apk/aligned.apk
[ -f $W/debug.keystore ] || keytool -genkeypair -keystore $W/debug.keystore -storepass android -keypass android \
    -alias debug -keyalg RSA -validity 10000 -dname CN=Debug
$BT/apksigner sign --ks $W/debug.keystore --ks-pass pass:android --out $W/nfspu.apk $W/apk/aligned.apk
ls -l $W/nfspu.apk

mkdir -p "$ROOT/dist/android" && cp "$ROOT/work/android/nfspu.apk" "$ROOT/dist/android/"
