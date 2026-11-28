# GNOME Text Editor Extended

A dedicated fork of GNOME Text Editor (`51.0`) adding native directory workspace browsing, recursive asynchronous folder tree management, and a dual-mode Markdown hybrid viewer while preserving upstream Libadwaita ergonomics, syntax theme recoloring, and session persistence.

---

## Features

### Native Directory Workspaces
- **Folder Tree Sidebar:** Embedded `AdwOverlaySplitView` sidebar backed by asynchronous `GtkDirectoryList` and `GtkTreeListModel`, sorted directories-first and filtered in real time with a case-folded search bar (`GtkCustomFilter`) that keeps matching ancestor folders visible.
- **Responsive Narrow Drawer:** Automatically collapses into a slide-over drawer at narrow viewport widths (`<= 650sp` and `<= 400sp`), with mutual exclusion against the narrow properties sheet and automatic dismissal when opening a file.
- **Context Menu File Operations:** Right-click or press `Menu` / `Shift+F10` on any row or empty sidebar space for **New File**, **New Folder**, **Rename** (UTF-8 stem pre-selected), and reversible **Move to Trash** (`g_file_trash_async`) with async conflict checks and cross-window tab/draft/root synchronization.
- **Multi-Vector Invocation & Window Isolation:** Open folders via CLI (`gnome-text-editor /path/to/dir`), file manager "Open With", the Open popover ("Open Folder..."), or `Ctrl+Shift+O`. Opening a folder when the active window already has tabs or an open folder spawns a dedicated workspace window.
- **Session & Dialog Integration:** Restores active workspace folder path and sidebar visibility in `session.gvariant`, and defaults `Open` / `Save As` dialogs to the active workspace folder.

### Dual-Mode Markdown Hybrid Preview
- **Default Rendered Preview:** Markdown files (`.md`, `.markdown`) open in clean read-only rendered view by default (configurable in Preferences via **Open Markdown in Preview by default**).
- **Instant Toggle & Sync:** Press `Ctrl+E`, click the headerbar Preview/Edit button, or double-click non-link preview content to switch seamlessly between rendered preview and native GtkSourceView editing without losing cursor position, selection, or undo history. Switching back to Preview renders the in-memory buffer immediately without requiring a save.
- **GitHub Flavored Markdown & Adaptive Theme:** Uses `cmark-gfm` (tables, strikethrough, autolinks, task lists, tagfilter, `CMARK_OPT_SAFE`) inside a lazy-loaded, ephemeral `WebKitWebView` styled with live Libadwaita light, dark, high-contrast, and accent tokens.
- **Link Routing & Heading Anchors:** Clicking `#heading` anchors scrolls smoothly in-place via deterministic GFM heading IDs; relative `.md` links open in editor tabs; external `http://`, `https://`, and `mailto:` links launch the system browser via `GtkUriLauncher`.
- **Sandboxed & Optional:** JavaScript, plugins, media, WebAudio, WebGL, clipboard access, and file-URL traversal are strictly disabled inside WebKitGTK. Plain-text editing never spawns a WebKit process. Can also be compiled out cleanly with `-Dmarkdown_preview=disabled`.

### Preserved Upstream Capabilities
- Session and unsaved draft persistence across restarts
- Syntax highlighting via GtkSourceView 5, `.editorconfig`, and modelines
- PCRE2 regex search and replace, inline spell checking (`libspelling`), Vim keybindings, and printing

---

## Keyboard Shortcuts

| Shortcut | Action |
|---|---|
| `Ctrl+Shift+O` | Open Folder |
| `Ctrl+Shift+E` | Toggle Folder Sidebar |
| `Ctrl+E` | Toggle Markdown Preview / Edit |
| `Menu` / `Shift+F10` | Open Folder Sidebar Context Menu |
| Double-click (in Preview) | Switch to Edit Mode |

---

## Installation

### Option 1: AppImage (Prebuilt Portable Binary)

Download the latest `.AppImage` from [GitHub Releases](https://github.com/RadicalCrowd/gnome-text-editor-extended/releases/latest), make it executable, and run:

```bash
chmod +x GNOME-Text-Editor-Extended-*-x86_64.AppImage
./GNOME-Text-Editor-Extended-*-x86_64.AppImage
```

### Option 2: Arch Linux (`PKGBUILD` / `makepkg`)

`gnome-text-editor-extended-git` declares `provides=('gnome-text-editor')` and `conflicts=('gnome-text-editor')`, cleanly replacing the stock `gnome-text-editor` package via `pacman`.

```bash
git clone https://github.com/RadicalCrowd/gnome-text-editor-extended.git
cd gnome-text-editor-extended/packaging/arch
makepkg -si
```

Or download only the [`PKGBUILD`](packaging/arch/PKGBUILD) into a clean directory and run `makepkg -si`:

```bash
mkdir -p gnome-text-editor-extended-git && cd gnome-text-editor-extended-git
curl -fsSLO https://raw.githubusercontent.com/RadicalCrowd/gnome-text-editor-extended/main/packaging/arch/PKGBUILD
makepkg -si
```

### Option 3: Build from Source (Meson & Ninja)

#### Dependencies
- **Required:** `meson >= 0.60.0`, `ninja`, `glib-2.0 / gio-2.0 >= 2.80`, `gtk4 >= 4.19.4`, `gtksourceview-5 >= 5.15.0`, `libadwaita-1 >= 1.8.rc`, `libspelling-1 >= 0.4.0`, `editorconfig-core-c`, `yelp-tools`, `glib2` development tools (`glib-mkenums`, `glib-compile-resources`, `glib-compile-schemas`)
- **Optional (Markdown Preview, `markdown_preview=auto`):** `libcmark-gfm` (falls back to `subprojects/cmark-gfm.wrap` if not installed) and `webkitgtk-6.0 >= 2.44`
- **Test / Metadata Validation:** `desktop-file-utils`, `appstream` (`appstreamcli`)

On Arch Linux, install all build, runtime, and check dependencies with:

```bash
sudo pacman -S --needed \
  git meson ninja glib2-devel gtk4 gtksourceview5 libadwaita libspelling \
  editorconfig-core-c cmark-gfm webkitgtk-6.0 yelp-tools \
  desktop-file-utils appstream dconf hicolor-icon-theme pango
```

Clone, build, test, and install:

```bash
git clone https://github.com/RadicalCrowd/gnome-text-editor-extended.git
cd gnome-text-editor-extended
meson setup build --prefix=/usr --buildtype=release
ninja -C build
meson test -C build --print-errorlogs
sudo ninja -C build install
```

To build without WebKitGTK or `cmark-gfm` (Markdown preview UI hidden gracefully at runtime):

```bash
meson setup build --prefix=/usr --buildtype=release -Dmarkdown_preview=disabled
ninja -C build
meson test -C build --print-errorlogs
sudo ninja -C build install
```

### Option 4: Flatpak

Two manifests are maintained in the repository:
- [`packaging/flatpak/org.gnome.TextEditor.json`](packaging/flatpak/org.gnome.TextEditor.json) — stable GNOME `51` runtime (`org.gnome.Platform//51`) with pinned `libeditorconfig`, `libspelling`, and `cmark-gfm`.
- [`org.gnome.TextEditor.Devel.json`](org.gnome.TextEditor.Devel.json) — development runtime (`org.gnome.Platform//master`, app ID `org.gnome.TextEditor.Devel`).

Build and install locally with `flatpak-builder` (`org.gnome.Sdk//51` required):

```bash
git clone https://github.com/RadicalCrowd/gnome-text-editor-extended.git
cd gnome-text-editor-extended
flatpak-builder --user --install --force-clean build-flatpak packaging/flatpak/org.gnome.TextEditor.json
flatpak run org.gnome.TextEditor
```

Both manifests omit `--share=network` and `--socket=pulseaudio` so Markdown preview remains offline and sandboxed while retaining `--filesystem=host` (matching upstream) for directory browsing, `.editorconfig` ancestor lookup, relative links, and `g_file_trash_async()`.

---

## Contributing & Issue Reporting

- Report fork-specific bugs, packaging issues, or feature discussions on [GitHub Issues](https://github.com/RadicalCrowd/gnome-text-editor-extended/issues).
- See [CONTRIBUTING.md](CONTRIBUTING.md) for GNOME C coding style and build/test requirements.
- Licensed under **GPL-3.0-or-later** (see [COPYING](COPYING)). Based on upstream [GNOME Text Editor](https://gitlab.gnome.org/GNOME/gnome-text-editor).
