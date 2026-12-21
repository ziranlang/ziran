--!view
local react = require("../../modules/react")
local cui = require("../../modules/cui/cui.c")
local surface = cui.create("sampling-console")
local target, name = 45, ""
local dark, reset = false, false
local samples = {34, 49, 37, 58, 45, 72, 54}

local function actions()
  if cui.button(surface, "record", "Record sample") then
    if #samples == 24 then table.remove(samples, 1) end
    samples[#samples + 1] = math.floor(target + 0.5)
  end
  if cui.button(surface, "reset", "Clear history") then reset = true end
  if cui.button(surface, "theme", "Switch theme") then dark = not dark end
end

local function confirm()
  cui.text(surface, "Remove every recorded sample from this session.")
  if cui.button(surface, "confirm", "Clear samples") then
    samples = {}
    return false
  end
  if cui.button(surface, "cancel", "Cancel") then return false end
end

local function draw()
  cui.column(surface, 24, 12, function()
    cui.heading(surface, "Sampling console")
    cui.text(surface, "Set a target and add it to the sample history.")
    name = cui.input(surface, "series", "Name this series", name)
    target = cui.slider(surface, "target", "Target", target, 0, 100)
    cui.text(surface, "Target " .. math.floor(target + 0.5) .. " · " .. #samples .. " samples")
    cui.row(surface, 0, 8, actions)
    cui.text(surface, name ~= "" and name or "Sample history")
    cui.lineChart(surface, "samples", name ~= "" and name or "Sample", samples, 140)
    reset = cui.dialog(surface, "Clear history?", reset, confirm)
  end)
end

local content = cui.view(surface, draw, function() return dark end)
local main = react.createElement("main", table.torecord({ style = "width:100%;height:100vh" }), content)
return react.createElement("window", table.torecord({
  title = "CUI Sampling Console", w = 640, h = 480, style = "margin:0"
}), main)
