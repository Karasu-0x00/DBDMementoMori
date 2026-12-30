#!/usr/bin/env bash
# Builds out/DBDMementoMori.asi on Linux.      ./build.sh [release|debug|clean]
# Needs clang and lld. Once, for the Windows SDK:  xwin --accept-license splat --output ~/.xwin   (other folder: XWIN_DIR)
set -euo pipefail
cd "$(dirname "$(readlink -f "$0")")"
XWIN_DIR="${XWIN_DIR:-$HOME/.xwin}"; CONFIG="${1:-release}"; OBJ="build/$CONFIG"

FLAGS=(/MD /EHsc /utf-8 /D_CONSOLE -w -Wno-c++11-narrowing); LFLAGS=()
case "$CONFIG" in
	clean)   rm -rf build out; echo "Cleaned."; exit 0 ;;
	release) FLAGS+=(/O2 /DNDEBUG) ;;
	debug)   FLAGS+=(/Od /Zi /D_DEBUG); LFLAGS+=(/DEBUG) ;;
	*)       echo "Unknown option '$CONFIG' (use: release | debug | clean)" >&2; exit 1 ;;
esac
for tool in clang-cl lld-link; do command -v "$tool" >/dev/null || { echo "error: $tool not found (install clang and lld)" >&2; exit 1; }; done
[[ -d "$XWIN_DIR/crt/include" ]] || { echo "error: no Windows SDK in $XWIN_DIR. Run once: xwin --accept-license splat --output ~/.xwin" >&2; exit 1; }

SOURCES=(DBDMementoMori/*.cpp CppSDK/SDK/{Basic,CoreUObject_functions,DeadByDaylight_functions,Engine_functions}.cpp MinHook/src/{hook,buffer,trampoline}.c MinHook/src/hde/hde64.c)
INCLUDES=(/imsvc "$XWIN_DIR/crt/include" /imsvc "$XWIN_DIR/sdk/include/ucrt" /imsvc "$XWIN_DIR/sdk/include/um" /imsvc "$XWIN_DIR/sdk/include/shared"
	/I DBDMementoMori /I CppSDK /I MinHook/include)

echo "Building DBDMementoMori ($CONFIG)"
mkdir -p "$OBJ" out; OBJECTS=(); JOBS=()
for source in "${SOURCES[@]}"; do
	name="$(basename "$source")"; object="$OBJ/${name%.*}.obj"; OBJECTS+=("$object")
	standard=(/std:c++20); [[ "$source" == *.c ]] && standard=()
	clang-cl --target=x86_64-pc-windows-msvc /nologo "${FLAGS[@]}" "${INCLUDES[@]}" "${standard[@]}" /c "$source" "/Fo$object" & JOBS+=($!)
done
for job in "${JOBS[@]}"; do wait "$job" || { echo "Build failed." >&2; exit 1; }; done

lld-link /nologo /DLL /Brepro /MACHINE:X64 "${LFLAGS[@]}" /OUT:out/DBDMementoMori.asi "/LIBPATH:$XWIN_DIR/crt/lib/x86_64" "/LIBPATH:$XWIN_DIR/sdk/lib/um/x86_64" \
	"/LIBPATH:$XWIN_DIR/sdk/lib/ucrt/x86_64" "${OBJECTS[@]}" kernel32.lib user32.lib
rm -f out/DBDMementoMori.{lib,exp}
echo "Done: $PWD/out/DBDMementoMori.asi"
