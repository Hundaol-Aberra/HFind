# HFind — Garuda Hyprland Edition

This branch adapts HFind for Garuda Linux with Hyprland's native Lua (`hl.*`) configuration:

- **Minimal transparent oval search bar**: Long extended pill (`radius = height / 2`) with no icons or placeholder words inside the search bar.
- **Gradient backdrop blur**: Captures the focused Wayland output via `grim` and renders a GPU fragment shader (`src/shaders/gradient_blur.frag`) that keeps the interior of the oval search bar crisp and transparent while radiating a smooth gradient blur outward across the rest of the screen, matching the screenshot selection blur intensity (`decoration.blur` `size = 5`, `passes = 2` with a subtle `#080a0f` veil).
- **`agy` as default AI for `hai`**: `hai` uses Antigravity CLI (`agy --output-format json --disable-slash-commands --dangerously-skip-permissions --print ...`) by default when `agy` is on `PATH` (set `HFIND_AI_BACKEND=codex` to switch back to Codex).
- **Garuda Hyprland Lua integration**:
  - `garuda/hfind.lua` — copy to `~/.config/hypr/settings/hfind.lua` and load with `require("settings.hfind")` in `~/.config/hypr/hyprland.lua`.
  - `garuda/folio` — install as `~/.local/bin/folio` so opening folders and `Ctrl+Enter` open in Thunar.
  - `garuda/enable-thinkpad-fn-space.sh` — unmasks bit 17 (`0x00020000`, hotkey `0x1012` = `Fn+Space`) in `/sys/devices/platform/thinkpad_acpi/hotkey_mask` and persists it via `/etc/tmpfiles.d/thinkpad-fn-space.conf`.
  - `CMakeLists.txt` installs `glassfind-focus.service` to `${CMAKE_INSTALL_DATADIR}/systemd/user` so `systemctl --user enable --now glassfind-focus.service` works directly with `--prefix "$HOME/.local"`.
- **Fn + Space binding**: Configured via `SUPER + space` (for `keyd` `wakeup = leftmeta`) along with `code:236` / `code:380` for ThinkPad Extra Buttons.
