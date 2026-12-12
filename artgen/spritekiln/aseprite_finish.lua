-- Headless Aseprite finisher for Morgana Engine's 23x4 sprite sheets.
-- Usage:
--   aseprite -b --script-param input=<sheet.png> --script-param ase_out=<out.aseprite> \
--     [--script-param png_out=<out.png>] [--script-param palette=<pal.gpl|pal.png>] \
--     [--script-param max_colors=<int>] --script aseprite_finish.lua

local inputPath = app.params["input"]
local aseOut = app.params["ase_out"]
local pngOut = app.params["png_out"]
local palettePath = app.params["palette"]
local maxColorsStr = app.params["max_colors"]

if not inputPath or inputPath == "" then
  error("aseprite_finish.lua: missing --script-param input=<path>")
end

local spr = app.open(inputPath)
if not spr then
  error("aseprite_finish.lua: failed to open " .. inputPath)
end

local frameW = math.floor(spr.width / 23)
local frameH = math.floor(spr.height / 4)

-- Optional palette load or color quantization on the full sheet before slicing
if palettePath and palettePath ~= "" then
  spr:loadPalette(palettePath)
elseif maxColorsStr and maxColorsStr ~= "" then
  local maxColors = tonumber(maxColorsStr)
  if maxColors and maxColors > 1 then
    app.command.ColorQuantization{
      ui = false,
      withAlpha = true,
      maxColors = maxColors,
      algorithm = 0
    }
  end
end

if pngOut and pngOut ~= "" then
  spr:saveCopyAs(pngOut)
end

-- Build a 4-layer (down, left, right, up), 23-frame tagged .aseprite source file
if aseOut and aseOut ~= "" and frameW > 0 and frameH > 0 then
  local outSpr = Sprite(frameW, frameH, spr.colorMode)
  if palettePath and palettePath ~= "" then
    outSpr:loadPalette(palettePath)
  elseif spr.palettes[1] then
    outSpr:setPalette(spr.palettes[1])
  end

  -- Create 23 frames total
  for f = 2, 23 do
    outSpr:newEmptyFrame(f)
  end

  local dirNames = {"down", "left", "right", "up"}
  local baseLayer = outSpr.layers[1]
  baseLayer.name = dirNames[1]
  local layers = {baseLayer}
  for r = 2, 4 do
    local lyr = outSpr:newLayer()
    lyr.name = dirNames[r]
    layers[r] = lyr
  end

  local srcImg = Image(spr.spec)
  srcImg:drawSprite(spr, 1)

  for r = 1, 4 do
    for c = 1, 23 do
      local celImg = Image(frameW, frameH, spr.colorMode)
      local sx = (c - 1) * frameW
      local sy = (r - 1) * frameH
      for y = 0, frameH - 1 do
        for x = 0, frameW - 1 do
          celImg:drawPixel(x, y, srcImg:getPixel(sx + x, sy + y))
        end
      end
      outSpr:newCel(layers[r], c, celImg, Point(0, 0))
    end
  end

  local tags = {
    {name = "idle",    from = 1,  to = 2},
    {name = "walk",    from = 3,  to = 6},
    {name = "attack",  from = 7,  to = 10},
    {name = "cast",    from = 11, to = 14},
    {name = "harvest", from = 15, to = 18},
    {name = "jump",    from = 19, to = 21},
    {name = "hurt",    from = 22, to = 23},
  }
  for _, t in ipairs(tags) do
    local tag = outSpr:newTag(t.from, t.to)
    tag.name = t.name
  end

  outSpr:saveAs(aseOut)
  outSpr:close()
end

spr:close()
