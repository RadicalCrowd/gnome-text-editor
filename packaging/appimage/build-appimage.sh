#!/usr/bin/env bash
set -euo pipefail

# Build a self-contained AppImage for GNOME Text Editor Extended.
# Requires: meson, ninja, patchelf, glib-compile-schemas, appimagetool (or APPIMAGETOOL env var).

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
OUT_DIR="${1:-$ROOT_DIR/dist}"
VERSION="${VERSION:-$(git -C "$ROOT_DIR" describe --tags --abbrev=0 2>/dev/null | sed 's/^v//' || echo "51.0-extended")}"
ARCH="${ARCH:-x86_64}"
APPIMAGETOOL="${APPIMAGETOOL:-appimagetool}"

WORK_DIR="$(mktemp -d)"
trap 'rm -rf "$WORK_DIR"' EXIT

BUILD_DIR="$WORK_DIR/build"
APPDIR="$WORK_DIR/AppDir"
OUT_APPIMAGE="$OUT_DIR/GNOME-Text-Editor-Extended-${VERSION}-${ARCH}.AppImage"

mkdir -p "$OUT_DIR" "$APPDIR"

meson setup "$BUILD_DIR" "$ROOT_DIR" \
  --prefix=/usr \
  --buildtype=release \
  -Dmarkdown_preview=enabled \
  -Deditorconfig=enabled \
  -Dbugreport_url="https://github.com/RadicalCrowd/gnome-text-editor-extended/issues"

meson compile -C "$BUILD_DIR"
DESTDIR="$APPDIR" meson install -C "$BUILD_DIR" --no-rebuild

# AppImage root desktop entry and icon
cp "$APPDIR/usr/share/applications/org.gnome.TextEditor.desktop" "$APPDIR/org.gnome.TextEditor.desktop"
cp "$APPDIR/usr/share/icons/hicolor/scalable/apps/org.gnome.TextEditor.svg" "$APPDIR/org.gnome.TextEditor.svg"
ln -sf "org.gnome.TextEditor.svg" "$APPDIR/.DirIcon"

# Bundle GtkSourceView language specs and style schemes
if [ -d /usr/share/gtksourceview-5 ]; then
  mkdir -p "$APPDIR/usr/share"
  cp -a /usr/share/gtksourceview-5 "$APPDIR/usr/share/"
fi

# Bundle WebKitGTK 6.0 helper processes if present
if [ -d /usr/lib/webkitgtk-6.0 ]; then
  mkdir -p "$APPDIR/usr/lib/webkitgtk-6.0"
  cp -a /usr/lib/webkitgtk-6.0/. "$APPDIR/usr/lib/webkitgtk-6.0/"
fi

# Compile GSettings schemas inside AppDir
if [ -d "$APPDIR/usr/share/glib-2.0/schemas" ]; then
  glib-compile-schemas "$APPDIR/usr/share/glib-2.0/schemas"
fi

# Collect non-base shared libraries (excluding glibc, core runtime, and host GPU/display libs)
mkdir -p "$APPDIR/usr/lib"
EXCLUDE_REGEX='^(ld-linux|linux-vdso|libc\.so|libm\.so|libpthread\.so|libdl\.so|librt\.so|libresolv\.so|libutil\.so|libnsl\.so|libanl\.so|libcrypt\.so|libgcc_s\.so|libstdc\+\+\.so|libGL|libEGL|libGLES|libGLX|libGLdispatch|libOpenGL|libdrm|libgbm|libvulkan|libwayland-|libX11|libXau|libXdmcp|libXext|libXfixes|libXi|libXrandr|libXrender|libxcb|libxshmfence|libfontconfig|libfreetype|libharfbuzz|libexpat|libz\.so|libgmp\.so|libhogweed|libnettle|libp11-kit|libtasn1|libgpg-error|libgcrypt|libsystemd|libudev|libdbus-1|libcap\.so|libattr\.so|libacl\.so|libaudit|libpam|libmount|libblkid|libuuid|libffi|libpcre2-8|libthai|libdatrie|libfribidi|libgraphite2|libpixman-1)'

collect_deps() {
  local target="$1"
  ldd "$target" 2>/dev/null | awk '/=> \// {print $3}' | while IFS= read -r lib; do
    [ -f "$lib" ] || continue
    local base
    base="$(basename "$lib")"
    if printf '%s\n' "$base" | grep -Eq "$EXCLUDE_REGEX"; then
      continue
    fi
    if [ ! -e "$APPDIR/usr/lib/$base" ]; then
      cp -L "$lib" "$APPDIR/usr/lib/$base"
    fi
  done
}

collect_deps "$APPDIR/usr/bin/gnome-text-editor"
for bin in "$APPDIR/usr/lib/webkitgtk-6.0/"*; do
  [ -f "$bin" ] && [ -x "$bin" ] && collect_deps "$bin" || true
done

# Patch RPATH on binaries and bundled libraries
patchelf --set-rpath '$ORIGIN/../lib' "$APPDIR/usr/bin/gnome-text-editor"
for bin in "$APPDIR/usr/lib/webkitgtk-6.0/"*; do
  if [ -f "$bin" ] && [ -x "$bin" ]; then
    patchelf --set-rpath '$ORIGIN/..' "$bin" 2>/dev/null || true
  fi
done
for lib in "$APPDIR/usr/lib/"*.so*; do
  if [ -f "$lib" ]; then
    patchelf --set-rpath '$ORIGIN' "$lib" 2>/dev/null || true
  fi
done

cat > "$APPDIR/AppRun" <<'EOF'
#!/usr/bin/env bash
HERE="$(dirname "$(readlink -f "$0")")"
export LD_LIBRARY_PATH="$HERE/usr/lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
export GSETTINGS_SCHEMA_DIR="$HERE/usr/share/glib-2.0/schemas${GSETTINGS_SCHEMA_DIR:+:$GSETTINGS_SCHEMA_DIR}"
export XDG_DATA_DIRS="$HERE/usr/share${XDG_DATA_DIRS:+:$XDG_DATA_DIRS}"
export WEBKIT_EXEC_PATH="$HERE/usr/lib/webkitgtk-6.0"
exec "$HERE/usr/bin/gnome-text-editor" "$@"
EOF
chmod 0755 "$APPDIR/AppRun"

ARCH="$ARCH" "$APPIMAGETOOL" --no-appstream "$APPDIR" "$OUT_APPIMAGE"
chmod 0755 "$OUT_APPIMAGE"
printf 'Built AppImage: %s\n' "$OUT_APPIMAGE"
