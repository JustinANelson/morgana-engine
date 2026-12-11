-- Export or round-trip a 23x4 (1472x256, 64x64 cell) engine hero sprite sheet in Aseprite.
-- Driven by environment variables:
--   ASE_MODE = "import_png" | "export_png"
--   ASE_INPUT_PNG, ASE_OUTPUT_ASE, ASE_PALETTE_HEX (for import_png)
--   ASE_INPUT_ASE, ASE_OUTPUT_PNG (for export_png)

local CELL = 64
local COLS = 23
local ROWS = 4
local ROW_NAMES = { "down", "left", "right", "up" }

local TAGS = {
  { name = "idle",    from = 1,  to = 2,  ms = 250 },
  { name = "walk",    from = 3,  to = 6,  ms = 130 },
  { name = "attack",  from = 7,  to = 10, ms = 90 },
  { name = "cast",    from = 11, to = 14, ms = 120 },
  { name = "harvest", from = 15, to = 18, ms = 140 },
  { name = "jump",    from = 19, to = 21, ms = 120 },
  { name = "hurt",    from = 22, to = 23, ms = 140 },
}

local function load_hex_palette(sprite, hex_path)
  if not hex_path or hex_path == "" then return end
  local f = io.open(hex_path, "r")
  if not f then return end
  local cols = {}
  for line in f:lines() do
    local h = line:match("^%s*#?([0-9a-fA-F]+)%s*$")
    if h and #h == 6 then
      local r = tonumber(h:sub(1, 2), 16)
      local g = tonumber(h:sub(3, 4), 16)
      local b = tonumber(h:sub(5, 6), 16)
      table.insert(cols, Color{ r = r, g = g, b = b, a = 255 })
    end
  end
  f:close()
  if #cols > 0 then
    local pal = Palette(#cols + 1)
    pal:setColor(0, Color{ r = 0, g = 0, b = 0, a = 0 })
    for i, c in ipairs(cols) do
      pal:setColor(i, c)
    end
    sprite:setPalette(pal)
  end
end

local mode = os.getenv("ASE_MODE") or "import_png"

if mode == "import_png" then
  local in_png = os.getenv("ASE_INPUT_PNG")
  local out_ase = os.getenv("ASE_OUTPUT_ASE")
  local pal_hex = os.getenv("ASE_PALETTE_HEX")
  assert(in_png and out_ase, "ASE_INPUT_PNG and ASE_OUTPUT_ASE are required")

  local sheet_img = Image{ fromFile = in_png }
  assert(sheet_img.width == COLS * CELL and sheet_img.height == ROWS * CELL,
    "Expected 1472x256 sheet, got " .. sheet_img.width .. "x" .. sheet_img.height)

  local spr = Sprite(CELL, CELL, ColorMode.RGB)
  for f = 2, COLS do
    spr:newEmptyFrame()
  end

  local layers = {}
  layers[1] = spr.layers[1]
  layers[1].name = ROW_NAMES[1]
  for r = 2, ROWS do
    local lyr = spr:newLayer()
    lyr.name = ROW_NAMES[r]
    layers[r] = lyr
  end

  for r = 1, ROWS do
    for c = 1, COLS do
      local cell = Image(CELL, CELL, ColorMode.RGB)
      cell:drawImage(sheet_img, Point(-(c - 1) * CELL, -(r - 1) * CELL))
      spr:newCel(layers[r], c, cell, Point(0, 0))
    end
  end

  for _, t in ipairs(TAGS) do
    local tag = spr:newTag(t.from, t.to)
    tag.name = t.name
    for f = t.from, t.to do
      spr.frames[f].duration = t.ms / 1000.0
    end
  end

  load_hex_palette(spr, pal_hex)
  spr:saveAs(out_ase)
  spr:close()

elseif mode == "export_png" then
  local in_ase = os.getenv("ASE_INPUT_ASE")
  local out_png = os.getenv("ASE_OUTPUT_PNG")
  assert(in_ase and out_png, "ASE_INPUT_ASE and ASE_OUTPUT_PNG are required")

  local spr = app.open(in_ase)
  local sheet_img = Image(COLS * CELL, ROWS * CELL, ColorMode.RGB)

  for r = 1, ROWS do
    local target_name = ROW_NAMES[r]
    local lyr = nil
    for _, l in ipairs(spr.layers) do
      if l.name == target_name then
        lyr = l
        break
      end
    end
    if lyr then
      for c = 1, math.min(COLS, #spr.frames) do
        local cel = lyr:cel(c)
        if cel then
          sheet_img:drawImage(cel.image, Point((c - 1) * CELL + cel.position.x, (r - 1) * CELL + cel.position.y))
        end
      end
    end
  end

  sheet_img:saveAs(out_png)
  spr:close()
else
  error("Unknown ASE_MODE: " .. tostring(mode))
end
