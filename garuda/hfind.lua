-- HFind (glassfind) launcher — Garuda Hyprland configuration.
-- Full-screen gradient blur overlay radiating from a pure transparent oval search bar,
-- bound to Fn + Space (keyd maps Fn/wakeup -> SUPER, plus ThinkPad Extra Buttons keycodes).
local home_dir = os.getenv("HOME") or ""
local local_bin = home_dir .. "/.local/bin"
local glassfind_cmd = string.format(
    'env PATH="%s:$PATH" %q',
    local_bin,
    local_bin .. "/glassfind"
)

-- Full-screen transparent overlay: HFind renders its own GPU radial gradient blur shader
-- matching the screenshot blur intensity (Kawase size=5, passes=2), so disable compositor
-- blur/shadow/border/animation on the overlay window.
hl.window_rule({
    name = "hfind-overlay",
    match = { class = "^glassfind$" },
    float = true,
    fullscreen = true,
    no_anim = true,
    no_blur = true,
    border_size = 0,
    no_shadow = true,
    opacity = "1 override 1 override",
})

local function toggle_hfind()
    local special = hl.get_active_special_workspace()
    local scratchpad = special and special.name == "special:scratchpad"
    local active = scratchpad and special or hl.get_active_workspace()
    for _, window in ipairs(hl.get_windows()) do
        if window.class == "glassfind" and active and window.workspace and window.workspace.id == active.id then
            hl.dispatch(hl.dsp.window.close({ window = window }))
            return
        end
    end
    if scratchpad then
        hl.exec_cmd(glassfind_cmd, { workspace = "special:scratchpad silent" })
    else
        hl.exec_cmd(glassfind_cmd)
    end
end

-- Bind Fn + Space (via keyd wakeup -> SUPER + space, and ThinkPad Extra Buttons codes).
local trigger_binds = {
    "SUPER + space",
    "code:236",
    "SUPER + code:236",
    "code:380",
    "SUPER + code:380",
}

hl.unbind("SUPER + SPACE")
hl.unbind("SUPER + code:65")
for _, keys in ipairs(trigger_binds) do
    hl.unbind(keys)
    hl.bind(keys, toggle_hfind, { description = "Toggle HFind (Fn+Space)", dont_inhibit = true })
end
