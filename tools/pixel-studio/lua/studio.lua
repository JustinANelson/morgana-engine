-- Pixel studio <-> Aseprite bridge, run headless: aseprite -b --script-param op=<op> ... --script studio.lua
-- Every op prints one JSON line starting with "STUDIO " so the caller can read the result.
--
-- op=review     pngs=<a;b;...> labels=<a;b;...> out=<file.aseprite> [palette=<file.gpl>]
--               one frame and one tag per candidate on a "candidates" layer
-- op=sketch     out=<file.aseprite> w=<px> h=<px> [palette=<file.gpl>]
--               a blank file with a "sketch" layer and a translucent "mask" layer
-- op=extract    file=<file.aseprite> frame=<n> sketch=<out.png> mask=<out.png>
--               the visible layers except "mask" and "rd ..." layers, flattened; the "mask" layer's alpha as white
-- op=writeback  file=<file.aseprite> out=<file.aseprite> pngs=<a;b;...> labels=<a;b;...> frame=<n>
--               each png as a new layer "rd <label>" (only the first visible)

local p = app.params
local op = p["op"]

local function split(s)
  local out = {}
  if not s or s == "" then return out end
  for part in string.gmatch(s, "([^;]+)") do table.insert(out, part) end
  return out
end

local function esc(s) return (tostring(s):gsub("\\", "\\\\"):gsub('"', '\\"')) end

local function result(tbl)
  local parts = {}
  for k, v in pairs(tbl) do
    if type(v) == "number" or type(v) == "boolean" then
      table.insert(parts, '"' .. k .. '":' .. tostring(v))
    else
      table.insert(parts, '"' .. k .. '":"' .. esc(v) .. '"')
    end
  end
  print("STUDIO {" .. table.concat(parts, ",") .. "}")
end

local function fail(msg)
  result({ ok = false, error = msg })
end

local function set_palette(spr)
  if p["palette"] and p["palette"] ~= "" then
    spr:setPalette(Palette{ fromFile = p["palette"] })
  end
end

if op == "review" then
  local pngs, labels = split(p["pngs"]), split(p["labels"])
  if #pngs == 0 then return fail("no pngs") end
  local first = Image{ fromFile = pngs[1] }
  local spr = Sprite(first.width, first.height, ColorMode.RGB)
  set_palette(spr)
  local layer = spr.layers[1]
  layer.name = "candidates"
  for i, f in ipairs(pngs) do
    if i > 1 then spr:newEmptyFrame() end
    local img = Image{ fromFile = f }
    spr:newCel(layer, i, img, Point((spr.width - img.width) // 2, (spr.height - img.height) // 2))
    local tag = spr:newTag(i, i)
    tag.name = labels[i] or ("c" .. (i - 1))
  end
  spr:saveAs(p["out"])
  result({ ok = true, out = p["out"], frames = #spr.frames })

elseif op == "sketch" then
  local w, h = tonumber(p["w"] or "64"), tonumber(p["h"] or "64")
  local spr = Sprite(w, h, ColorMode.RGB)
  set_palette(spr)
  spr.layers[1].name = "sketch"
  local mask = spr:newLayer()
  mask.name = "mask"
  mask.opacity = 110
  spr:saveAs(p["out"])
  result({ ok = true, out = p["out"], w = w, h = h })

elseif op == "extract" then
  local spr = app.open(p["file"])
  if not spr then return fail("cannot open " .. tostring(p["file"])) end
  local frame = tonumber(p["frame"] or "1")
  if frame < 1 or frame > #spr.frames then return fail("no frame " .. frame) end
  local hidden, maskLayer = {}, nil
  for _, layer in ipairs(spr.layers) do
    local lname = string.lower(layer.name)
    if lname == "mask" then maskLayer = layer end
    if layer.isVisible and (lname == "mask" or string.sub(lname, 1, 3) == "rd ") then
      layer.isVisible = false
      table.insert(hidden, layer)
    end
  end
  local flat = Image(spr.spec)
  flat:drawSprite(spr, frame)
  flat:saveAs(p["sketch"])
  local hasMask = false
  if maskLayer and p["mask"] and p["mask"] ~= "" then
    local m = Image(spr.width, spr.height, ColorMode.RGB)
    m:clear(Color{ r = 0, g = 0, b = 0, a = 255 })
    local cel = maskLayer:cel(frame)
    if cel then
      local src = cel.image
      for it in src:pixels() do
        local a = app.pixelColor.rgbaA(it())
        if a >= 128 then
          local x, y = it.x + cel.position.x, it.y + cel.position.y
          if x >= 0 and y >= 0 and x < spr.width and y < spr.height then
            m:drawPixel(x, y, Color{ r = 255, g = 255, b = 255, a = 255 })
            hasMask = true
          end
        end
      end
    end
    if hasMask then m:saveAs(p["mask"]) end
  end
  for _, layer in ipairs(hidden) do layer.isVisible = true end
  result({ ok = true, w = spr.width, h = spr.height, mask = hasMask, frames = #spr.frames })

elseif op == "writeback" then
  local spr = app.open(p["file"])
  if not spr then return fail("cannot open " .. tostring(p["file"])) end
  local frame = tonumber(p["frame"] or "1")
  local pngs, labels = split(p["pngs"]), split(p["labels"])
  for i, f in ipairs(pngs) do
    local img = Image{ fromFile = f }
    local layer = spr:newLayer()
    layer.name = "rd " .. (labels[i] or tostring(i - 1))
    layer.isVisible = (i == 1)
    spr:newCel(layer, frame, img, Point((spr.width - img.width) // 2, (spr.height - img.height) // 2))
  end
  spr:saveAs(p["out"])
  result({ ok = true, out = p["out"], layers = #spr.layers })

else
  fail("unknown op " .. tostring(op))
end
