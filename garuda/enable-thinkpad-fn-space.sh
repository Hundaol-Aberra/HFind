#!/usr/bin/env bash
set -euo pipefail

# Unmask ThinkPad ACPI hotkey bit 17 (0x00020000 = 0x1012, Fn+Space) so
# thinkpad_acpi forwards Fn+Space to ThinkPad Extra Buttons / Hyprland even on
# non-backlit ThinkPad models where the EC intercepts Fn+Space from PS/2.
MASK_PATH="/sys/devices/platform/thinkpad_acpi/hotkey_mask"
if [[ ! -e "$MASK_PATH" ]]; then
    echo "thinkpad_acpi hotkey_mask not found at $MASK_PATH" >&2
    exit 1
fi

cur="$(cat "$MASK_PATH")"
new="$(printf '0x%08x' $(( cur | 0x00020000 )))"
echo "Current hotkey_mask: $cur -> New hotkey_mask: $new"
echo "$new" | sudo tee "$MASK_PATH" >/dev/null

# Persist across reboots via systemd-tmpfiles.
printf 'w %s - - - - %s\n' "$MASK_PATH" "$new" | sudo tee /etc/tmpfiles.d/thinkpad-fn-space.conf >/dev/null
echo "Persisted in /etc/tmpfiles.d/thinkpad-fn-space.conf"
