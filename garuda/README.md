# HFind — Garuda Hyprland Edition

This branch adapts HFind for Garuda Linux with Hyprland's native Lua (`hl.*`) configuration:

- **Minimal transparent oval search bar**: Long extended pill (`radius = height / 2`) with no icons or placeholder words inside the search bar.
- **Gradient backdrop blur**: Captures the focused Wayland output via `grim` and renders a GPU fragment shader (`src/shaders/gradient_blur.frag`) that keeps the interior of the oval search bar crisp and transparent while radiating a smooth gradient blur outward across the rest of the screen, matching the screenshot selection blur intensity (`decoration.blur` `size = 5`, `passes = 2` with a subtle `#080a0f` veil).
- **Garuda Hyprland Lua integration**:
  - `garuda/hfind.lua` — copy to `~/.config/hypr/settings/hfind.lua` and load with `require("settings.hfind")` in `~/.config/hypr/hyprland.lua`.
  - `garuda/folio` — install as `~/.local/bin/folio` so opening folders and `Ctrl+Enter` open in Thunar.
  - `CMakeLists.txt` installs `glassfind-focus.service` to `${CMAKE_INSTALL_DATADIR}/systemd/user` so `systemctl --user enable --now glassfind-focus.service` works directly with `--prefix "$HOME/.local"`.
- **Fn + Space binding**: Configured via `SUPER + space` (for `keyd` `wakeup = leftmeta`) along with `code:236` / `code:380` for ThinkPad Extra Buttons.
