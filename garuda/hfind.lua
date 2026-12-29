-- HFind (glassfind) launcher — Garuda Hyprland configuration.
-- Full-screen gradient blur overlay radiating from a dark frosted oval search bar,
-- bound to Fn + S (SUPER + code:39, plus ThinkPad Fn+S -> SUPER + ALT + code:107).
local home_dir = os.getenv("HOME") or ""
local local_bin = home_dir .. "/.local/bin"
local glassfind_cmd = string.format(
    'env PATH="%s:$PATH" %q',
    local_bin,
    local_bin .. "/glassfind"
)

-- Full-screen transparent overlay: HFind renders its own GPU radial gradient blur shader
-- so disable compositor blur/shadow/border/animation on the overlay window.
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

hl.unbind("SUPER + S")
hl.unbind("SUPER + s")
hl.unbind("SUPER + code:39")
hl.unbind("SUPER + ALT + code:107")

hl.bind("SUPER + code:39", toggle_hfind, { description = "Toggle HFind (Super+S)", dont_inhibit = true })
-- On ThinkPad keyboards, physical Fn+S reaches Hyprland as Super+Alt+SysRq (code:107).
hl.bind("SUPER + ALT + code:107", toggle_hfind, { description = "Toggle HFind (ThinkPad Fn+S)", dont_inhibit = true })
