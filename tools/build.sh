#!/bin/bash
# Filza-Crack (iOS 27 / roothide) build script - cross-compiles the arm64
# Filza tweak + arm64e control helper and packages them as a roothide .deb.
#
# Requirements (Windows Git Bash / MSYS2, or any host with LLVM 20):
#   clang (arm64/arm64e iOS targets), ld.lld (Mach-O ld64 flavor), python 3
# Override tool locations with:  CL=/path/to/clang LD=/path/to/ld.lld
set -e

# MSYS/Git Bash must not rewrite "/usr/lib/..." link arguments into C:/... paths
export MSYS2_ARG_CONV_EXCL='*'
export MSYS_NO_PATHCONV=1

cd "$(dirname "$0")/.."
CL="${CL:-/c/Program Files/Windhawk/Compiler/bin/clang-20.exe}"
LD="${LD:-/c/Program Files/Windhawk/Compiler/bin/ld.lld.exe}"
BUILD=".build"
STUBS64="$BUILD/stubs64"
STUBS64E="$BUILD/stubs64e"
PKG="$BUILD/pkgroot"

rm -rf "$BUILD"
mkdir -p "$STUBS64" "$STUBS64E" "$PKG"

# ---------------------------------------------------------------- stub dylibs
# Tiny Mach-O dylibs used only to give the linker LC_LOAD_DYLIB entries with the
# real install names; symbols resolve at runtime through -undefined dynamic_lookup.
mkstub() {
  # $1 = arch, $2 = stub path, $3 = install name
  local arch="$1" out="$2" name="$3"
  local obj="$out.o"
  "$CL" -target "${arch}-apple-ios27.0" -O2 -c -fno-stack-protector -o "$obj" tools/empty.c
  "$LD" -flavor darwin -arch "$arch" -platform_version ios 27.0 27.0 -dylib \
    -adhoc_codesign -undefined dynamic_lookup -install_name "$name" \
    -o "$out" "$obj"
}

# arm64 stubs: the Filza process is arm64, so the tweak dylib must be arm64.
mkstub arm64 "$STUBS64/libSystem.B.dylib" /usr/lib/libSystem.B.dylib
mkstub arm64 "$STUBS64/CoreFoundation" /System/Library/Frameworks/CoreFoundation.framework/CoreFoundation

# arm64e stubs: the control helper runs natively on the arm64e host.
mkstub arm64e "$STUBS64E/libSystem.B.dylib" /usr/lib/libSystem.B.dylib
mkstub arm64e "$STUBS64E/CoreFoundation" /System/Library/Frameworks/CoreFoundation.framework/CoreFoundation

# ---------------------------------------------------------------- helper tool
"$CL" -target arm64e-apple-ios27.0 -O2 -c -fno-stack-protector -o "$BUILD/ctl.o" src/filzacrackctl.c
"$LD" -flavor darwin -arch arm64e -platform_version ios 27.0 27.0 -execute \
  -no_adhoc_codesign -undefined dynamic_lookup -e _main \
  -o "$BUILD/filzacrackctl" "$BUILD/ctl.o" \
  "$STUBS64E/libSystem.B.dylib" "$STUBS64E/CoreFoundation"
python tools/sign.py "$BUILD/filzacrackctl" src/entitlements.plist

# ---------------------------------------------------------------- Filza tweak
# min OS 15.0: Filza 5.0.1 declares MinimumOSVersion 15.0; the dylib still runs
# on iOS 27 (iDroid). arm64 (not arm64e): Filza's main binary is arm64.
"$CL" -target arm64-apple-ios15.0 -O2 -c -fno-stack-protector -o "$BUILD/filzacrack.o" src/filzacrack.c
"$LD" -flavor darwin -arch arm64 -platform_version ios 15.0 27.0 -dylib \
  -no_adhoc_codesign -undefined dynamic_lookup \
  -install_name /usr/lib/TweakInject/Filza-Crack.dylib \
  -o "$BUILD/Filza-Crack.dylib" "$BUILD/filzacrack.o" \
  "$STUBS64/libSystem.B.dylib" "$STUBS64/CoreFoundation"
python tools/sign.py "$BUILD/Filza-Crack.dylib"

# ---------------------------------------------------------------- stage + pack
cp -a package/. "$PKG/"
mkdir -p "$PKG/usr/libexec/filzacrack" "$PKG/usr/lib/TweakInject" "$PKG/usr/share/doc/filzacrack"
cp "$BUILD/filzacrackctl" "$PKG/usr/libexec/filzacrack/filzacrackctl"
cp "$BUILD/Filza-Crack.dylib" "$PKG/usr/lib/TweakInject/Filza-Crack.dylib"
[ -f README.md ] && cp README.md "$PKG/usr/share/doc/filzacrack/README.md"
[ -f LICENSE ] && cp LICENSE "$PKG/usr/share/doc/filzacrack/LICENSE"

chmod 755 "$PKG/usr/libexec/filzacrack/filzacrackctl" "$PKG/usr/lib/TweakInject/Filza-Crack.dylib"
chmod 644 "$PKG/usr/lib/TweakInject/Filza-Crack.plist"
chmod 755 "$PKG/DEBIAN/postinst" "$PKG/DEBIAN/prerm" "$PKG/DEBIAN/postrm"

VERSION="$(awk '/^Version:/{print $2}' package/DEBIAN/control)"
ARCH="$(awk '/^Architecture:/{print $2}' package/DEBIAN/control)"
SIZE_KB="$(du -sk "$PKG" | awk '{print $1}')"
if grep -q '^Installed-Size:' "$PKG/DEBIAN/control"; then
  sed -i "s/^Installed-Size:.*/Installed-Size: $SIZE_KB/" "$PKG/DEBIAN/control"
else
  printf 'Installed-Size: %s\n' "$SIZE_KB" >> "$PKG/DEBIAN/control"
fi

OUT="dist/Filza-Crack_${VERSION}_${ARCH}.deb"
python tools/mkdeb.py "$PKG" "$OUT"
echo "Package: $OUT"