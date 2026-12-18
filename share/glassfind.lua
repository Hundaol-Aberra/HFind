-- Keep the default centered position if there is no usable saved position.
local path = os.getenv("HOME") .. "/.local/state/glassfind-position"
hl.on("window.close", function(w)
  if w.class ~= "glassfind" or not w.floating or (w.fullscreen or 0) ~= 0 then return end
  local pos = w.at
  local file = io.open(path, "w")
  if file then
    file:write(string.format("%.0f %.0f\n", pos.x, pos.y))
    file:close()
  end
end)

hl.on("window.open", function(w)
  if w.class ~= "glassfind" or not w.floating then return end
  local file = io.open(path, "r")
  if not file then return end
  local x, y = file:read("*n", "*n")
  file:close()
  if not x or not y then return end
  for _, m in ipairs(hl.get_monitors()) do
    local right = m.x + m.width / m.scale
    local bottom = m.y + m.height / m.scale
    if x >= m.x and x < right and y >= m.y and y < bottom then
      hl.dispatch(hl.dsp.window.move({
        window = w, relative = false,
        x = math.max(m.x, math.min(x, right - w.size.x)),
        y = math.max(m.y, math.min(y, bottom - w.size.y)),
      }))
      return
    end
  end
end)

-- Hunda Find opens as a standalone search field.
if hl.plugin and hl.plugin.hyprbars then
  hl.window_rule({ match = { class = "^glassfind$" }, ["hyprbars:no_bar"] = true })
end
