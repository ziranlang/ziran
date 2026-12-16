local cui = require("ziran.cui.cui")
local surface = cui.create("lua-sampling-console")
local value = 30
local name = ""
local samples = {20, 45, 36, 30}

local function draw()
  cui.column(surface, 24, 12, function()
    cui.heading(surface, "Lua sampling console")
    name = cui.input(surface, "series", "Name this series", name)
    value = cui.slider(surface, "target", "Target", value, 0, 100)
    if cui.button(surface, "record", "Record sample") then
      if #samples == 24 then
        table.remove(samples, 1)
      end
      samples[#samples + 1] = math.floor(value + 0.5)
    end
    cui.text(surface, #samples .. " samples")
    cui.lineChart(surface, "samples", name, samples, 140)
  end)
end

return cui.view(surface, draw)
