# Source from the repository root. Uses an SDL2_ttf unpacked into tools/sysroot
# when there is one (no root needed); otherwise the system's libraries.
S="$PWD/tools/sysroot/usr"
if [ -d "$S" ]; then
    export CPATH="$S/include" LIBRARY_PATH="$S/lib/x86_64-linux-gnu" \
        LD_LIBRARY_PATH="$S/lib/x86_64-linux-gnu" PKG_CONFIG_PATH="$S/lib/x86_64-linux-gnu/pkgconfig"
fi
