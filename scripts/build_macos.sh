#!/usr/bin/env bash
#
# build_macos.sh -- one-shot macOS build, bundle, sign and package for uProbeX.
#
# Does what the manual procedure did, in the same order:
#
#   1. build XRF-Maps            (cmake --build ../XRF-Maps/build)
#   2. build uProbeX             (cmake --build ./build -> bin/uProbeX.app)
#   3. copy libxrf_io / libxrf_fit / xrf_maps into the bundle's Frameworks dir
#   4. copy reference/ and colormaps/ next to Contents/ (where main.cpp looks)
#   5. rewrite install names     (what bin/change_rpath.sh used to do, but with
#                                 the paths read out of the dylibs instead of
#                                 hard coded, so a moved checkout still works)
#   6. macdeployqt6              (Qt frameworks + plugins)
#   7. codesign inside-out, applying entitlements.plist to the app bundle
#   8. build and sign bin/uProbeX.dmg
#
# Signing is done here rather than through macdeployqt's -sign-for-notarization
# because that flag signs without entitlements, and an entitlement can only be
# attached at signing time. Steps 6 and 7 are therefore split: deploy first,
# sign afterwards, then make the dmg from the already-signed bundle.
#
# Usage: scripts/build_macos.sh [options]   (see --help)

set -euo pipefail

#------------------------------------------------------------------------------
# Defaults (every one can be overridden by a flag or an environment variable)
#------------------------------------------------------------------------------

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
UPROBEX_SRC="$(cd "$SCRIPT_DIR/.." && pwd)"

XRF_SRC="${XRF_MAPS_SRC:-$UPROBEX_SRC/../XRF-Maps}"
BUILD_TYPE="${BUILD_TYPE:-RelWithDebInfo}"
SIGN_IDENTITY="${SIGN_IDENTITY:-Mac Developer: Arthur Glowacki (X8A4DQ24YL)}"
ENTITLEMENTS="${ENTITLEMENTS:-$UPROBEX_SRC/entitlements.plist}"
QT_DIR="${QT_DIR:-}"
JOBS="${JOBS:-$(sysctl -n hw.ncpu)}"
VOLNAME="${VOLNAME:-uProbeX}"

DO_XRF=1
DO_BUILD=1
DO_DEPLOY=1
DO_SIGN=1
DO_ENTITLEMENTS=1
DO_DMG=1
RECONFIGURE=0
CLEAN=0
EXTRA_CMAKE_ARGS=()

#------------------------------------------------------------------------------
# Output helpers
#------------------------------------------------------------------------------

if [[ -t 1 ]]; then
    C_STEP=$'\033[1;36m'; C_WARN=$'\033[1;33m'; C_ERR=$'\033[1;31m'
    C_OK=$'\033[1;32m';   C_OFF=$'\033[0m'
else
    C_STEP=''; C_WARN=''; C_ERR=''; C_OK=''; C_OFF=''
fi

step() { printf '\n%s==> %s%s\n' "$C_STEP" "$*" "$C_OFF"; }
info() { printf '    %s\n' "$*"; }
warn() { printf '%sWARNING: %s%s\n' "$C_WARN" "$*" "$C_OFF" >&2; }
die()  { printf '%sERROR: %s%s\n' "$C_ERR" "$*" "$C_OFF" >&2; exit 1; }

usage() {
    cat <<EOF
Usage: ${BASH_SOURCE[0]##*/} [options]

Build XRF-Maps and uProbeX, assemble bin/uProbeX.app, sign it with
entitlements.plist and package bin/uProbeX.dmg.

Steps:
  --skip-xrf            Do not rebuild XRF-Maps (use whatever is in its bin/)
  --skip-build          Do not rebuild uProbeX (re-bundle the existing .app)
  --no-deploy           Skip macdeployqt (Qt frameworks must already be there)
  --no-sign             Skip code signing entirely
  --no-entitlements     Sign, but without entitlements.plist
  --no-dmg              Stop after the signed .app, do not build a dmg
  --app-only            Shorthand for --skip-xrf --no-dmg

Configuration:
  -j N, --jobs N        Parallel compile jobs            (default: $JOBS)
  --build-type TYPE     CMake build type                 (default: $BUILD_TYPE)
  --identity NAME       codesign identity                (default: $SIGN_IDENTITY)
  --entitlements PATH   Entitlements plist               (default: ./entitlements.plist)
  --qt-dir PATH         Qt prefix holding bin/macdeployqt6
  --xrf-maps PATH       XRF-Maps checkout                (default: ../XRF-Maps)
  --reconfigure         Re-run cmake configure even if a cache exists
  --clean               Delete both build trees first (implies --reconfigure)
  -D<var>=<value>       Passed through to cmake configure
  -h, --help            This message

Environment equivalents: XRF_MAPS_SRC, BUILD_TYPE, SIGN_IDENTITY, ENTITLEMENTS,
QT_DIR, JOBS, VOLNAME.
EOF
}

while [[ $# -gt 0 ]]; do
    case "$1" in
        --skip-xrf)        DO_XRF=0 ;;
        --skip-build)      DO_BUILD=0 ;;
        --no-deploy)       DO_DEPLOY=0 ;;
        --no-sign)         DO_SIGN=0 ;;
        --no-entitlements) DO_ENTITLEMENTS=0 ;;
        --no-dmg)          DO_DMG=0 ;;
        --app-only)        DO_XRF=0; DO_DMG=0 ;;
        --reconfigure)     RECONFIGURE=1 ;;
        --clean)           CLEAN=1; RECONFIGURE=1 ;;
        -j|--jobs)         JOBS="${2:?-j needs a value}"; shift ;;
        --build-type)      BUILD_TYPE="${2:?--build-type needs a value}"; shift ;;
        --identity)        SIGN_IDENTITY="${2:?--identity needs a value}"; shift ;;
        --entitlements)    ENTITLEMENTS="${2:?--entitlements needs a value}"; shift ;;
        --qt-dir)          QT_DIR="${2:?--qt-dir needs a value}"; shift ;;
        --xrf-maps)        XRF_SRC="${2:?--xrf-maps needs a value}"; shift ;;
        -D*)               EXTRA_CMAKE_ARGS+=("$1") ;;
        -h|--help)         usage; exit 0 ;;
        *)                 usage >&2; die "unknown option: $1" ;;
    esac
    shift
done

[[ "$(uname -s)" == "Darwin" ]] || die "this script is macOS only"

#------------------------------------------------------------------------------
# Derived paths
#------------------------------------------------------------------------------

[[ -d "$XRF_SRC" ]] || die "XRF-Maps checkout not found: $XRF_SRC"
XRF_SRC="$(cd "$XRF_SRC" && pwd)"
XRF_BUILD="$XRF_SRC/build"
XRF_BIN="$XRF_SRC/bin"
VCPKG_TOOLCHAIN="$XRF_SRC/vcpkg/scripts/buildsystems/vcpkg.cmake"

BUILD_DIR="$UPROBEX_SRC/build"
OUT_DIR="$UPROBEX_SRC/bin"
APP="$OUT_DIR/uProbeX.app"
CONTENTS="$APP/Contents"
FRAMEWORKS="$CONTENTS/Frameworks"
DMG="$OUT_DIR/uProbeX.dmg"

# Libraries and the command line tool that get copied out of XRF-Maps.
XRF_LIBS=(libxrf_io.dylib libxrf_fit.dylib)
XRF_TOOL=xrf_maps

#------------------------------------------------------------------------------
# Locate cmake
#------------------------------------------------------------------------------
# The CMake.app install is not on PATH in a non-interactive shell, so fall back
# to it rather than failing with "cmake: command not found".

if [[ -z "${CMAKE:-}" ]]; then
    if command -v cmake >/dev/null 2>&1; then
        CMAKE="$(command -v cmake)"
    elif [[ -x /Applications/CMake.app/Contents/bin/cmake ]]; then
        CMAKE=/Applications/CMake.app/Contents/bin/cmake
    else
        die "cmake not found; put it on PATH or set CMAKE=/path/to/cmake"
    fi
fi
[[ -x "$CMAKE" ]] || die "not executable: $CMAKE"

#------------------------------------------------------------------------------
# Locate Qt
#------------------------------------------------------------------------------

find_qt() {
    # 1. explicit --qt-dir / $QT_DIR
    if [[ -n "$QT_DIR" ]]; then
        return
    fi
    # 2. whatever the existing uProbeX build tree was configured against
    if [[ -f "$BUILD_DIR/CMakeCache.txt" ]]; then
        local cached
        cached="$(awk -F= '/^Qt6_DIR:PATH=/ {print $2}' "$BUILD_DIR/CMakeCache.txt")"
        if [[ -n "$cached" && -d "${cached%/lib/cmake/Qt6}" ]]; then
            QT_DIR="${cached%/lib/cmake/Qt6}"
            return
        fi
    fi
    # 3. newest ~/Qt/<version>/macos
    local candidate
    candidate="$(/bin/ls -d "$HOME"/Qt/*/macos 2>/dev/null | sort -V | tail -1 || true)"
    [[ -n "$candidate" ]] && QT_DIR="$candidate"
}

find_qt
[[ -n "$QT_DIR" && -d "$QT_DIR" ]] || die "Qt not found; pass --qt-dir <path to Qt/<ver>/macos>"

MACDEPLOYQT="$QT_DIR/bin/macdeployqt6"
[[ -x "$MACDEPLOYQT" ]] || MACDEPLOYQT="$QT_DIR/bin/macdeployqt"
if (( DO_DEPLOY )) && [[ ! -x "$MACDEPLOYQT" ]]; then
    die "macdeployqt not found under $QT_DIR/bin"
fi

#------------------------------------------------------------------------------
# 0. Preflight
#------------------------------------------------------------------------------

step "Configuration"
info "uProbeX source : $UPROBEX_SRC"
info "XRF-Maps source: $XRF_SRC"
info "Qt             : $QT_DIR"
info "cmake          : $CMAKE"
info "Build type     : $BUILD_TYPE  (-j $JOBS)"
if (( DO_SIGN )); then
    info "Sign identity  : $SIGN_IDENTITY"
    if (( DO_ENTITLEMENTS )); then
        info "Entitlements   : $ENTITLEMENTS"
    else
        info "Entitlements   : (disabled)"
    fi
else
    info "Signing        : (disabled)"
fi

if (( DO_SIGN )); then
    if ! security find-identity -v -p codesigning | grep -qF "$SIGN_IDENTITY"; then
        die "codesign identity not in the keychain: $SIGN_IDENTITY
    Available identities:
$(security find-identity -v -p codesigning | sed 's/^/    /')"
    fi
    if (( DO_ENTITLEMENTS )); then
        [[ -f "$ENTITLEMENTS" ]] || die "entitlements file not found: $ENTITLEMENTS"
        plutil -lint "$ENTITLEMENTS" >/dev/null || die "entitlements plist is malformed"
    fi
fi

if (( CLEAN )); then
    step "Cleaning build trees"
    rm -rf "$BUILD_DIR" "$XRF_BUILD"
fi

#------------------------------------------------------------------------------
# 1. XRF-Maps
#------------------------------------------------------------------------------

if (( DO_XRF )); then
    step "Building XRF-Maps"
    if (( RECONFIGURE )) || [[ ! -f "$XRF_BUILD/CMakeCache.txt" ]]; then
        cmake_args=(-S "$XRF_SRC" -B "$XRF_BUILD" -DCMAKE_BUILD_TYPE="$BUILD_TYPE")
        [[ -f "$VCPKG_TOOLCHAIN" ]] && cmake_args+=(-DCMAKE_TOOLCHAIN_FILE="$VCPKG_TOOLCHAIN")
        cmake_args+=(-DCMAKE_PREFIX_PATH="$QT_DIR" "${EXTRA_CMAKE_ARGS[@]+"${EXTRA_CMAKE_ARGS[@]}"}")
        "$CMAKE" "${cmake_args[@]}"
    fi
    "$CMAKE" --build "$XRF_BUILD" -j "$JOBS"
else
    step "Skipping XRF-Maps build"
fi

for lib in "${XRF_LIBS[@]}" "$XRF_TOOL"; do
    [[ -e "$XRF_BIN/$lib" ]] || die "missing XRF-Maps artifact: $XRF_BIN/$lib
    Build XRF-Maps first, or drop --skip-xrf."
done

#------------------------------------------------------------------------------
# 2. uProbeX
#------------------------------------------------------------------------------

if (( DO_BUILD )); then
    step "Building uProbeX"
    if (( RECONFIGURE )) || [[ ! -f "$BUILD_DIR/CMakeCache.txt" ]]; then
        cmake_args=(-S "$UPROBEX_SRC" -B "$BUILD_DIR"
                    -DCMAKE_BUILD_TYPE="$BUILD_TYPE"
                    -DCMAKE_PREFIX_PATH="$QT_DIR"
                    -DXRF_Maps_DIR="$XRF_BUILD")
        [[ -f "$VCPKG_TOOLCHAIN" ]] && cmake_args+=(-DCMAKE_TOOLCHAIN_FILE="$VCPKG_TOOLCHAIN")
        cmake_args+=("${EXTRA_CMAKE_ARGS[@]+"${EXTRA_CMAKE_ARGS[@]}"}")
        "$CMAKE" "${cmake_args[@]}"
    fi

    # Start from a clean bundle. macdeployqt and codesign are both happiest on a
    # bundle nothing has been deployed into yet, and leftovers from an older run
    # (stale Qt frameworks, an old _CodeSignature) would otherwise be shipped.
    # Guarded so a mistyped path can never turn this into a wild rm -rf.
    if [[ -d "$APP" ]]; then
        case "$APP" in
            */uProbeX.app) rm -rf "$APP" ;;
            *) die "refusing to delete unexpected bundle path: $APP" ;;
        esac
    fi

    "$CMAKE" --build "$BUILD_DIR" -j "$JOBS"
else
    step "Skipping uProbeX build"
fi

[[ -x "$CONTENTS/MacOS/uProbeX" ]] || die "app bundle not found: $APP"

#------------------------------------------------------------------------------
# 3. XRF-Maps artifacts into the bundle
#------------------------------------------------------------------------------

step "Copying XRF-Maps libraries into the bundle"
mkdir -p "$FRAMEWORKS"
for lib in "${XRF_LIBS[@]}" "$XRF_TOOL"; do
    cp -f "$XRF_BIN/$lib" "$FRAMEWORKS/$lib"
    info "$lib"
done
# .dSYM bundles are deliberately not copied: they double the dmg size and are
# not needed at run time. Symbolicate from $XRF_BIN instead.

#------------------------------------------------------------------------------
# 4. Data directories
#------------------------------------------------------------------------------
# main.cpp strips "MacOS/uProbeX" off argv[0] and looks for ./reference/, and
# ColorMap.cpp does applicationDirPath() + "/../colormaps", so both live
# directly under Contents/. The CMake build already places them; this re-syncs
# in case the bundle was assembled by hand or the data changed since.

step "Syncing reference/ and colormaps/"
for dir in reference colormaps; do
    if [[ -d "$UPROBEX_SRC/$dir" ]]; then
        rsync -a --delete "$UPROBEX_SRC/$dir/" "$CONTENTS/$dir/"
        info "$dir ($(/bin/ls -1 "$CONTENTS/$dir" | wc -l | tr -d ' ') files)"
    else
        warn "no $dir/ directory in the source tree"
    fi
done

#------------------------------------------------------------------------------
# 5. Install names
#------------------------------------------------------------------------------
# The XRF-Maps dylibs are built with an absolute install name pointing into the
# developer's checkout. Everything that links them has to be rewritten to a
# bundle relative path, otherwise the app silently loads the libraries from
# ~/src/XRF-Maps on this machine and fails to launch on any other one.
#
# @executable_path is the directory of the *process* executable, so:
#   - Contents/MacOS/uProbeX   -> @executable_path/../Frameworks/<lib>
#   - Contents/Frameworks/xrf_maps (its own process) -> @executable_path/<lib>

step "Rewriting install names"

# The id each dylib was built with, read from the source copy rather than
# hard coded, so this keeps working if the XRF-Maps checkout moves.
declare -a OLD_IDS=()
for lib in "${XRF_LIBS[@]}"; do
    OLD_IDS+=("$(otool -D "$XRF_BIN/$lib" | tail -1)")
done

retarget() {
    # retarget <mach-o file> <replacement prefix>
    local target="$1" prefix="$2" i old new
    for i in "${!XRF_LIBS[@]}"; do
        old="${OLD_IDS[$i]}"
        new="${prefix}${XRF_LIBS[$i]}"
        if otool -L "$target" | grep -qF "$old"; then
            install_name_tool -change "$old" "$new" "$target"
        fi
    done
}

# The bundled dylibs: give them a bundle relative id and fix the reference
# libxrf_io holds to libxrf_fit.
for i in "${!XRF_LIBS[@]}"; do
    lib="${XRF_LIBS[$i]}"
    install_name_tool -id "@executable_path/../Frameworks/$lib" "$FRAMEWORKS/$lib"
    retarget "$FRAMEWORKS/$lib" "@executable_path/../Frameworks/"
    info "$lib -> @executable_path/../Frameworks/$lib"
done

# The main executable.
retarget "$CONTENTS/MacOS/uProbeX" "@executable_path/../Frameworks/"
info "MacOS/uProbeX"

# The xrf_maps command line tool, which sits next to the libraries it loads and
# needs an rpath of its own to find the Qt frameworks beside it.
retarget "$FRAMEWORKS/$XRF_TOOL" "@executable_path/"
if ! otool -l "$FRAMEWORKS/$XRF_TOOL" | grep -A2 LC_RPATH | grep -q 'path @executable_path (offset'; then
    install_name_tool -add_rpath "@executable_path" "$FRAMEWORKS/$XRF_TOOL"
fi
info "Frameworks/$XRF_TOOL"

#------------------------------------------------------------------------------
# 6. macdeployqt
#------------------------------------------------------------------------------

if (( DO_DEPLOY )); then
    step "Running macdeployqt"
    # -executable= lets macdeployqt fix the Qt references inside the xrf_maps
    # tool too; it only scans Contents/MacOS on its own.
    # No -sign-for-notarization here: signing happens below so that
    # entitlements.plist can be attached.
    "$MACDEPLOYQT" "$APP" \
        -executable="$FRAMEWORKS/$XRF_TOOL" \
        -always-overwrite
else
    step "Skipping macdeployqt"
fi

#------------------------------------------------------------------------------
# 7. Code signing
#------------------------------------------------------------------------------

if (( DO_SIGN )); then
    step "Code signing"

    if (( DO_ENTITLEMENTS )) && \
       /usr/libexec/PlistBuddy -c "Print :com.apple.security.app-sandbox" \
            "$ENTITLEMENTS" 2>/dev/null | grep -qi true; then
        warn "entitlements.plist enables the App Sandbox. A sandboxed uProbeX can only
         reach files the user picked in an open/save panel plus its own
         container -- paths restored from Preferences, QProcess calls in
         ShellRegionCaller, and the Python framework loaded from
         /Applications/Xcode.app will all be denied. Pass --no-entitlements
         to produce an unsandboxed build for comparison."
    fi

    sign_one() {
        codesign --force --timestamp --options runtime \
                 --sign "$SIGN_IDENTITY" "$@" >/dev/null
    }

    # Inside-out: nested code first, the bundle itself last. Apple's --deep is
    # not used; it cannot attach entitlements to nested code and is unsupported
    # for anything destined for notarization.
    while IFS= read -r -d '' f; do
        sign_one "$f"
    done < <(find "$CONTENTS" \( -name '*.dylib' -o -name '*.so' \) -type f -print0)
    info "dylibs and plugins signed"

    for fw in "$FRAMEWORKS"/*.framework; do
        [[ -d "$fw" ]] || continue
        if [[ -d "$fw/Versions/A" ]]; then
            sign_one "$fw/Versions/A"
        else
            sign_one "$fw"
        fi
    done
    info "frameworks signed"

    sign_one "$FRAMEWORKS/$XRF_TOOL"
    info "xrf_maps signed"

    if (( DO_ENTITLEMENTS )); then
        codesign --force --timestamp --options runtime \
                 --entitlements "$ENTITLEMENTS" \
                 --sign "$SIGN_IDENTITY" "$APP" >/dev/null
        info "app bundle signed with $(basename "$ENTITLEMENTS")"
    else
        sign_one "$APP"
        info "app bundle signed"
    fi

    step "Verifying signature"
    codesign --verify --deep --strict --verbose=2 "$APP"
    if (( DO_ENTITLEMENTS )); then
        # Informational only -- the exact output format of --entitlements has
        # changed between macOS releases, so never fail the build over it.
        codesign --display --entitlements - "$APP" 2>/dev/null \
            | sed 's/^/    /' || true
    fi

    case "$SIGN_IDENTITY" in
        "Developer ID Application"*) ;;
        *) warn "signed with '$SIGN_IDENTITY'. Gatekeeper on another Mac will
         reject this; notarization needs a 'Developer ID Application'
         certificate. Fine for local testing and for machines where this
         development certificate is trusted." ;;
    esac
else
    step "Skipping code signing"
fi

#------------------------------------------------------------------------------
# 8. Disk image
#------------------------------------------------------------------------------

if (( DO_DMG )); then
    step "Building $DMG"
    STAGE="$(mktemp -d "${TMPDIR:-/tmp}/uProbeX-dmg.XXXXXX")"
    trap 'rm -rf "$STAGE"' EXIT
    # ditto, not cp: it preserves the symlinks and extended attributes inside
    # the Qt frameworks, which a plain cp -R would flatten and invalidate the
    # signature.
    ditto "$APP" "$STAGE/uProbeX.app"
    ln -s /Applications "$STAGE/Applications"

    rm -f "$DMG"
    hdiutil create -volname "$VOLNAME" -srcfolder "$STAGE" \
                   -format UDZO -ov -quiet "$DMG"

    if (( DO_SIGN )); then
        codesign --force --timestamp --sign "$SIGN_IDENTITY" "$DMG" >/dev/null
        info "dmg signed"
    fi
    info "$(du -h "$DMG" | cut -f1) $DMG"
fi

#------------------------------------------------------------------------------

printf '\n%sDone.%s  %s\n' "$C_OK" "$C_OFF" "$APP"
(( DO_DMG )) && printf '       %s\n' "$DMG"
exit 0
