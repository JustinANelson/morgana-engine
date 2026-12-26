# Morgana Farms changelog

## 2026-12-24: Multi-Tile FarmProps Pack & Cozy Village Dressing (Maps 1, 2, 4)
- **Append-only `03_farm.json` AssetForge pack (`art-specs/03_farm.json`, `art-specs/order.txt`, `assets/tilesets/125.png`, `assets/tilesets/127.png`, `tilesets.index.json`)**: generated all 8 multi-tile `FarmProps` structures (`farm_house_small` 4×3, `farm_house_large` 5×4, `farm_barn` 5×4, `farm_silo` 2×4, `farm_windmill` 3×5, `farm_bakery_oven` 2×2, `farm_livestock_pen` 4×3, `farm_fishing_pier` 3×3) plus `farm_wildflowers`, `farm_rose_bush`, and `farm_sun_bush` under owned tileset IDs `120+` without shifting existing `100..118` indices.
- **Thistledown Square (`data/maps/map_001.json`)**: placed outdoor `farm_bakery_oven` beside Hazel's shop, `farm_house_large` framing the SW lawn, `farm_house_small` on the east green, `farm_fishing_pier` on Wren's pond, plus wooden fences, rose/sunflower/berry bushes, and 34 walkable wildflowers & tufts.
- **Homestead Row (`data/maps/map_002.json`)**: framed the arrival road with `farm_house_small`, anchored the northern horizon with a red `farm_barn` + galvanized `farm_silo`, added `farm_fishing_pier` on the SE pond, plus perimeter fences, bushes, and 32 walkable wildflowers & tufts — keeping central, eastern, and southern claimable farmland wide open.
- **Millbrook Green (`data/maps/map_004.json`)**: placed the towering `farm_windmill` beside the Old Mill, `farm_bakery_oven` near the smithy, `farm_barn` + `farm_silo` anchoring the Festival Green, fenced `farm_livestock_pen` below the grazing animals, `farm_fishing_pier` on the NE pond, plus fences, blooming bushes, and 36 walkable wildflowers & tufts.

## 2026-12-24: Stardew Valley Visual Makeover — Flat Camera, Warm Meadow Palette, Golden Sunlight & Cozy UI
- **Camera & clean cozy HUD (`game.json`)**: switched from tilted 30° camera back to razor-sharp flat 3/4 top-down (`camera: "flat"`, `cameraYawDeg: 0`, `zoom: "2x"`), hid empty RPG hotbar (`hotbar: false`), tightened entity nameplates (`nameRangeTiles: 4`), and hid unused RPG menu entries (`skills`, `quests`, `social`).
- **Warm Stardew meadow palette & calm sandstone paths (`art-specs/01_valley.json`, `art-specs/02_town.json`, regenerated `tilesets/100..118.png`)**: replaced neon lime greens, cold grey stones, and noisy cobblestone with warm sunlit olive/meadow greens, soft sandy dirt, calm cream sandstone flagstones (`SANDSTONE_FLAGS`), golden cedar, and teal-cerulean ponds.
- **Golden sunlight & floating pollen (`data/maps/map_001..004.json`, `map_009.json`)**: added warm northwest sunlight `grade` and subtle golden floating motes across outdoor maps; redesigned **Valley Greenhouse (`map_009.json`)** with warm timber borders and sunlit glow; moved its Homestead Row entrance to open grass `(14, 13)` (`scripts/94_greenhouse.lua`).
- **Typography fix (`scripts/*.lua`)**: replaced em-dash (`—`) characters with ASCII ` - ` across 12 Lua scripts to eliminate missing-glyph dotted blocks in the bitmap font.
- **Engine Cozy UI polish (`Morgana Engine` `main` `6e687205`)**: warmer chestnut-and-cream-gold `SkinMode::Cozy` panels (`UiSkin.cpp`) and soft chestnut nameplate pills (`MapRendererFlatEntityUi.cpp`).

## 2026-12-24: Full Onboarding, QoL, Paperdoll v2, Greenhouse, Star Crops, Tool Upgrades, Travelling Cart & Pastoral Audio
- **Pastoral audio & per-map ambience (`assets/sounds/{birdsong,creek,hearth,dungeon_drip}.ogg`, `assets/music/indoors.ogg`, `data/maps/map_001..009.json`)**: generated seamless `-22 LUFS` Ogg Vorbis ambient beds and a `cozy_farm` indoor track via AssetForge; wired `ambientTrackId` and `bgmTrackId: "indoors"` across maps 1–9.
- **Cozy Paperdoll v2 customization (`assets/paperdolls/100..120.png`, `game.json`)**: exported 21 tintable `23x4` `64x64` cozy appearance sheets (body, eyes, hairstyles, sweaters, overalls, sundresses, shorts/trousers, straw hat, apron) via AssetForge and wired the `appearance` catalog cleanly in `game.json`.
- **Valley Greenhouse & native farming upgrades (`data/maps/map_009.json`, `assets/tilesets/95.png`, `game.json`, `scripts/94_greenhouse.lua`, `scripts/96_mill_and_fertilizer.lua`, `scripts/92_collection.lua`)**: added `map_009.json` (**Valley Greenhouse**, `greenhouseMapIds: [9]`) with a glasshouse arch entrance on Homestead Row `(10,13)`, enabled `rainWatersSoil: true`, wired native **Rich Compost** (`128`: `+25%` growth speed, `+20%` Silver/Gold chance), and added Silver/Gold star crops (`148..155`) for Parsnip, Strawberry, Melon, and Pumpkin (recognized in Valley Collection).
- **Onboarding & QoL (`scripts/12_onboarding.lua`, `scripts/15_journal.lua`, `scripts/20_shipping.lua`, `scripts/30_homestead.lua`, `scripts/90_ranch.lua`, `scripts/50_villagers.lua`, `scripts/80_gazette.lua`, `game.json`)**:
  - **First Week Starter Guide (`/guide` + HUD `Guide` button)**: 6 auto-tracked milestones with rewards + friendly Hoe hint outside tillable maps.
  - **Morning Farm Ledger (`/ledger`)**: category breakdown (Crops, Forage & Fish, Ranch & Artisan, Kitchen & Mine) shown at dawn; protected new tools/collars from accidental shipping.
  - **Journal upgrades**: one-tap **Warp Home** (`/home`) & **Warp Square** (`/square`) with 30s cooldown, live `My Farm: X growing · Y dry · Z ready` status, next starter/collection goal, birthday countdown, Starter Guide, and Last Ledger buttons.
  - **Quick-Stack Matching** in Farm Chests, **Pet All** + **Fill Hay** in Coops/Barns, villager **location/birthday/known-likes** summary, and 2-day birthday heads-up in the Gazette.
- **Gameplay & Cozy Depth (`data/items/item_144..156.json`, `assets/icons/144..156.png`, `scripts/91_tools_and_cart.lua`, `scripts/95_housing.lua`, `scripts/97_festivals.lua`, `scripts/99_homestead_pets.lua`)**:
  - **Tool Upgrades**: Bram forges **Copper Hoe/Can** (`144/146`, 1×3 line) and **Iron Hoe/Can** (`145/147`, 3×2 patch).
  - **Sunday Travelling Cart (`/cart`)**: rotating rare finds every Sunday (Days 7, 14, 21, 28) plus the **Homestead Puppy Collar** (`156`).
  - **Festival Community Potluck & Star Bonus**: shared Potluck cauldron (tiers 3/6/10 award coins, +50 friendship & watered fields) + `+250c` bonus for Silver/Gold Blossom Fair / Harvest Fair entries.
  - **Adoptable Homestead Puppy**: use item `156` on Homestead Row to adopt a loyal puppy persisted across restarts that digs up daily cozy gifts when petted.

## 2026-12-24 (Own Interface)

* **Change**: `game.json` `ui` now states what the engine client used to assume for every game: combat controls in the wilds, chat, tap-to-walk and the market in town, 9 tiles of minimap sight. It plays as before.

## 2026-12-21: Cozy Multiplayer FarmVille Pass — Neighbours Hub, Co-op Drive, Pastoral BGM & Bug Fixes
- **Bug fixes & SFX cues (`scripts/main.lua`, `scripts/96_mill_and_fertilizer.lua`, `scripts/92_collection.lua`, `scripts/95_housing.lua`, `scripts/99_homestead_pets.lua`, `scripts/30_homestead.lua`)**:
  - Fixed Winter Welcome Basket item IDs (`75`/`76` fish -> `66` Woodsman's Hatchet & `67` Willow Fishing Rod).
  - Fixed swapped `register.item_use` parameter order for **Rich Compost** (`(item, player, slot, world)`) and resolved live facing coordinates via `world.get_player`.
  - Added gentle `world.play_sound(...)` SFX cues across welcome gifts, milling, Rich Compost, discoveries, milestones, farmhouse doors, cooking, bed rest, upgrades, pet interactions, and farmstand sales.
- **Neighbours Social System & Farm Welcome Hub (`scripts/35_neighbours.lua`, `scripts/30_homestead.lua`, `scripts/90_ranch.lua`, `game.json`)**:
  - **Neighbours Directory (`/neighbours`, `/neighbors`, HUD `Neighbours` button, Journal)**: lists every claimed homestead on Homestead Row (online/offline status, custom name, dry plot counts, stocked farmstand badge) with one-tap warp visiting and `"My Farm"` return.
  - **Interactive Homestead Deed Post Hub**: custom farm naming (`/farmname <name>`), **Help Water Dry Plots** (+25c, +15 XP, +1 Good Neighbour pt, waters up to 12 dry plots), **Send Daily Seasonal Gift** (+10c, +10 XP, +1 pt, mailed care basket), **Guestbook** (5 cozy one-tap notes persisted on the farm), **Co-op Helpers** picker (directly updates `data.allow` for `TerritorySystem`), and **Lot Expansion to 15x15** (1,500c + 20 Timber with claim-spacing verification).
  - **Neighbourly Animal Petting (`90_ranch.lua`)**: petting a friend's unpetted animal grants +15c, +10 XP, +1 Good Neighbour pt, and notifies/logs `"While You Were Away"` for the owner.
  - **Cozy Emotes**: `/wave`, `/heart`, `/cheer` (with quick buttons inside `/neighbours`).
- **Daily Valley Co-op Harvest Drive (`scripts/65_coop_drive.lua`, `scripts/60_requests.lua`, `scripts/80_gazette.lua`, `scripts/15_journal.lua`)**:
  - Deterministic daily server-wide seasonal goal paying 120% item value + 15 XP per item; finishing together rewards every contributor (online or by mail) with +150 Coins, +2 Rich Compost, +30 friendship with all 5 villagers, and a Gazette headline.
  - Added live Good Neighbour score & Co-op Drive progress to the **Thistledown Journal** and **Gazette**, plus a `Co-op Drive` button on the **Request Board**.
- **Cozy Pastoral BGM & Rain Ambience (`tools/audio/generate_cozy_audio.py`, `game/assets/music/*.ogg`, `game/assets/sounds/rain.ogg`)**:
  - Generated warm, seamlessly looping Ogg Vorbis tracks matching maps 1–8 `bgmTrackId` values (`town_theme.ogg`, `overworld.ogg`, `dungeon.ogg`) and gentle rainfall ambience (`rain.ogg`).
- **Playtest**: added `playtests/f9_cozy_coop.json` verifying dual co-op tester provisioning, maps 1 & 2, and zero server errors.

## 2026-12-19: Valley Collection, Directional Signposts, SFX Folder Fix & Farm Juice
- **Audio SFX loading fix (`assets/sounds/*.ogg`)**: moved all 10 procedural SFX from `assets/audio/sfx/*.wav` to `assets/sounds/*.ogg` (Ogg Vorbis, removing `.wav` sources and empty `assets/audio/`), eliminating the `GameAssets` startup warning and enabling in-game SFX playback via `stb_vorbis`.
- **Directional wooden signposts (`assets/tilesets/95.png`, `game.json`, `scripts/93_signposts.lua`)**: expanded `tilesets/95.png` (`224x32` -> `256x32`) with a wooden signpost tile at `(7,0)`, registered `signpost` in `worldObjects.kinds`, and placed 4 non-blocking roadside signposts across Thistledown Square and Homestead Row.
- **Valley Collection & Milestones (`scripts/92_collection.lua`, `game.json`)**: tracks 24 iconic items across Crops (12), Forage & Fish (4), Ranch & Artisan (4), and Kitchen & Mine (4), scans bags periodically with floating discovery alerts, adds a `Found ` readout (`var:collection_count`) to the `almanac` HUD panel, and offers `/collection` milestones at 5 (300c + 3 Rich Compost), 12 (750c + Quality Sprinkler), and 20 (2,000c + Festival Trophy).
- **Journal goal guidance (`scripts/15_journal.lua`, `scripts/main.lua`)**: added a live `"Next Cozy Goal"` line plus `Collection` and `Welcome Guide` buttons to the Thistledown Journal (`shared.open_welcome`).
- **Engine tactile farm juice (`Morgana Engine` `agent/gemini-f7-housing`)**: soil till dust, watering droplets, crop sprout, and harvest sparkle particles on `WorldObjectsUpdatedPacket`, plus gentle horizontal crop breeze sway on overlaid crop layers (respecting `reducedMotion`).

## 2026-12-19: Cozy Polish, Friendly Onboarding, Tilled Soil Overhaul & Full NPC Interactivity
- **Removed template leftovers (`game.json`, `data/classes/class_001.json`)**: removed Bronze Sword from starting gear and disabled leftover RPG stat allocation (`statPointsPerLevel: 0`, `allocatable: false`).
- **Tilled soil graphic overhaul (`assets/tilesets/95.png`, `game.json`)**: painted a warm, rounded plowed garden-bed soil tile at `95 (6,0)` with soft edges and gentle furrows, replacing the harsh striped tile.
- **Season-proof starter farming (`game.json`, `data/items/item_020.json`)**: Parsnip now grows in `Spring`, `Summer`, and `Fall` so starter seeds work right away; updated item description. All `economy_sim.py` budgets pass.
- **Warm welcoming onboarding (`scripts/main.lua`, `game.json`)**: replaced template `/hello`/`scout` with a seasonal Welcome Basket gift, a friendly `"Welcome to Thistledown Valley!"` window from Elder Maud & Barnaby (reopenable with `/welcome`), and updated welcome tip referencing the ground tile highlight and golden `!` ready bubbles.
- **All NPCs spawned & interactable (`scripts/98_mine_and_farmhands.lua`, `scripts/99_homestead_pets.lua`)**: spawned Farmhand Pip (`npc_013`) in Thistledown Square with direct `register.npc_talk` opening the hire menu, reduced Barnaby/Pig spawn delay to 1s, and added cheerful seasonal tips when petting Barnaby.
- **Engine fixes (`Morgana Engine` `agent/gemini-f7-housing`)**: toast deduplication, pulsing ground target tile highlight (`green`/`blue`/`gold`/`coral`), fixed HUD overlaps (landscape touch chat & top-center toasts no longer cover the player), fixed default `30°` yaw + `CAM` pill visibility, and screen-space upright NPC tap picking under tilted cameras.

## 2026-12-18: Cozy UI Makeover, Tilted 30° Camera, Ready Bubbles, Tap-to-Interact & Homestead Pets
- **Cozy skin & tilted storybook camera (`game.json`)**: switched `ui.skin` to `"cozy"`, `ui.camera` to `"tilted"`, and `ui.cameraYawDeg` to `30` (player can still orbit/tilt or press `HOME` to snap back to 30°).
- **Brighter spring palette (`art-specs/01_valley.json`, `art-specs/02_town.json`, regenerated `tilesets/100+`)**: lifted grass, foliage, pond/sea water, dirt, stone, and wood ramps toward lush sunlit storybook hues.
- **Barnaby the Farm Dog & Pig (`sprites/15.png`, `sprites/16.png`, `npc_014.json`, `npc_015.json`, `scripts/99_homestead_pets.lua`)**: spawned Barnaby (golden collie) right by Thistledown Square's arrival spot and a plump pink Pig in Millbrook Livestock's pen, both pettable with floating heart feedback.
- **Engine features (Morgana Engine `agent/gemini-f7-housing`)**: `ui.skin = "cozy"`, `ui.cameraYawDeg` / `ui.cameraLock`, bobbing golden ready bubbles over mature crops and `"ready"` artisan machines, and tap-to-walk / tap-to-interact on non-combat maps.

## 2026-12-18: Full Polish Pass & F8 — Safety, Mobile Journal, Weather, Audio, Cooking, Old Mill, Festivals, The Old Mine & Farmhands
- **Bug & Safety Fixes (`20_shipping.lua`, `30_homestead.lua`, `95_housing.lua`, `icons/1.png`)**:
  - **Shipping bin**: protected tools, seeds (`20-31`), deeds, kits, placeables, furniture, hay, and young animals from `"Ship everything"`, and added `"Take Back All"` before dawn.
  - **Farm Chest & Roadside Farmstand**: enforced owner/`/claim allow` checks on `farm_chest` and owner checks on `farm_stand` `take:`/`put:`, verified bag counts server-side, and mailed stored/stocked items back if removed with `/object remove`.
  - **Farmhouse safety**: engine auto-places a non-owned `home_exit` doormat inside every home instance (excluded from `maxObjects` and saved objects), and removing a farmhouse shell mails the `Farmhouse Kit` (`113`) back.
  - Generated missing `icons/1.png` (Bronze Sword) so `game-dev check` reports **0 errors, 0 warnings**.
- **Mobile UX, Weather & Audio (`game.json`, `15_journal.lua`, `game/assets/audio/sfx/`)**:
  - Added **Thistledown Journal** (`/journal` + HUD **Journal** button in `almanac`) giving one-tap mobile access to the Gazette, Requests, Villagers, Ranch & Animals, Festival Calendar, and Farmhand Pip.
  - Added cozy `ui` profile (`spells: false`, `fade` map transition, `xpOrbs: true`), conditional touch `build` buttons for F6–F8 placeables (`79, 80, 90-92, 113, 124, 136`), and all 10 procedural WAV SFX (`ui_click`, `ui_confirm`, `coin`, `hoe`, `water`, `harvest`, `level_up`, `door`, `footstep`, `hit`).
  - Enabled valley `weather` (`NONE`/`RAIN`/`FOG`, indoor maps `5-8` marked `isIndoors: true`); **Rain** automatically waters all tilled soil on Homestead Row!
  - Added `Canvas Satchel` (`125`, +8 bag slots) and `Traveler's Pack` (`126`, +8 bag slots) to Pell's shop, and prefixed seed descriptions with `[Spring]`/`[Summer]`/`[Fall]`/`[Summer & Fall]` tags (plus Pell announces in-season crops).
- **Living World, Cooking, Old Mill & Ranch Co-op (`90_ranch.lua`, `95_housing.lua`, `96_mill_and_fertilizer.lua`, `game.json`)**:
  - Added `NpcRoutine.requiresFlag` in the engine so Bram and Hazel visit Millbrook Green (`millbrook_road`) and Wren fishes at Whisperwood Pond (`whisperwood_bridge`).
  - Added **Kitchen Stove** (`124`, 6 cooking recipes `129-134`), **Bed Rest** (once-a-day heal + 50 XP on `furn_bed`), **The Old Mill** (`old_mill` on Millbrook Green: Corn -> Flour `127` / Hay `81`, Crops/Forage -> **Rich Compost** `128` 2-day fertilizer), **Quality Sprinkler** (`136`, waters 5x5), `/claim allow` farmhand coop/barn access, and `/renameanimal <slot> <name>`.
- **F8 — Festivals, The Old Mine & Hireable Farmhand (`97_festivals.lua`, `98_mine_and_farmhands.lua`, `map_008.json`, `npc_010..013.json`, `tilesets/95.png`, `sprites/6,11-14.png`)**:
  - **Seasonal Festivals** on Day 14 of each season at the Millbrook Green Festival Booth (`Blossom Fair`, `Fishing Derby`, `Harvest Fair`, `Hearth Feast`) awarding 500c, **Festival Trophy** (`142`), and +100 friendship with all 5 villagers.
  - **The Old Mine** (`map_008.json`, instanced party `BSP_DUNGEON` entered via `mine_gate` in Whisperwood): Cave Slime, Cavern Bat, and Stone Beetle dropping Copper/Iron/Gold Ore and Quartz/Amethyst (`137-141`); Bram forges `Copper Blade` (`143`) and `Quality Sprinkler` (`136`).
  - **Farmhand Pip** (`npc_013.json`, `/farmhand`): hireable companion (`200c`) who follows you, auto-waters nearby unwatered crops on Homestead Row, and fights beside you in The Old Mine.
  - Updated Baker Hazel (`sprites/6.png`) with apron & chef toque; generated `tilesets/95.png`, `icons/124-143.png`, and `sprites/11-14.png`.
- **Playtests**: fixed Windows `spawn EINVAL` in `tools/morgana-ctl/playtest.mjs`, and added `playtests/f7_housing.json` and `playtests/f8_full.json`.

## 2026-12-17: F7 — House upgrades, persisted interiors, and decorating
- **Engine (`housing` module, `HousingSystem`, `HomeRepository`, commit `aaecb3f6`)**: added per-owner persisted home interiors (`homes/<ownerId>.json`) backed by `"home:<ownerId>"` instanced maps, `OWNER_ONLY`/`FRIENDS`/`PUBLIC` access policies (reusing `/claim allow` + `/house invite`), owner-only indoor decorating with per-tier `maxObjects` caps, `/house` commands, and `world.*_home` Lua bindings.
- **Interior template maps (`map_005`..`map_007`, `map-recipes/map_005..007_*.json`)**: 3 instanced tiers — Starter Cabin (`10x8`, 20 slots), Expanded Farmhouse (`14x10`, 40 slots), and Grand Homestead (`18x12`, 70 slots) — preserving the inner floor layout across upgrades so placed furniture stays in place.
- **Farmhouse & furniture (`scripts/95_housing.lua`, `scripts/50_villagers.lua`, items `113-123`, `shops/shop_002.json`, `tilesets/94.png`)**: Bram's Workshop (`House & Upgrades`) sells the Farmhouse Kit (1,500 Coins + 20 Timber Log) and upgrades to Tier 2 (4,000c + 40 Timber + 5 Heartwood) and Tier 3 (10,000c + 60 Timber + 15 Heartwood), updating the exterior `farmhouse` look (`tier2`/`tier3`). Bram also stocks 10 furniture pieces (`114-123`); interacting with placed furniture lets the owner pick it back up into their bag. Level 7 onboarding tip added.

## 2026-12-17: In-house dev tooling (`lua-types`, `optimize-art`, `sfx`, `atlas`, `dialogue`, `economy`, `graph`, `world-map`, `i18n`, `watch`, `coop`, `refs`, `balance-sim`, `format`)
- **`scripts/farms.ps1`**: wired `lua-types`, `optimize-art`, `sfx`, `atlas`, `dialogue`, `economy`, `graph`, `world-map`, `i18n`, `watch`, `coop`, `refs`, `balance-sim`, and `format` commands backed by `Morgana Engine/tools/game-dev/`.
- **`game/types/morgana.lua` & `game/.luarc.json`**: generated LuaLS type definitions directly from `script-luak` Kotlin sources (`22` `register.*` hooks, `78` `world.*` members).
- **`game/assets/`**: losslessly optimized `99/101` PNG files (`-59,847` bytes total) via `.\scripts\farms.ps1 optimize-art`.

## 2026-12-16: F6 — Animals and artisan goods
- **Homes and animals (`scripts/90_ranch.lua`, items 79-85, NPCs 6-9, `sprites/7-10.png`)**: Bram now sells a Chicken Coop (800) and a Barn (2,000) (`data/shops/shop_002.json`, his talk window's shop button). Place one on your Homestead Row lot, then use a Chick, Duckling, Calf or Lamb next to it. Each home holds 4. Animals wander near their home; talking to one pets it once a day (mood) and shows how it is doing. At dawn every grown animal that has eaten may leave an Egg, Duck Egg, Milk or Wool (items 86-89) in its home: chickens and cows every day, ducks every 2 days, sheep every 3, with a chance of 60% plus up to 40% from mood. They graze from Spring to Fall and eat one Hay (item 81) a day from their home in Winter; unpetted or hungry animals get sad slowly, never sick. The home's window collects products and takes hay. A home taken down with `/object remove` mails its animals (as their young items), products and hay back. `/animals` lists your animals and machines.
- **Millbrook Livestock (`data/shops/shop_003.json`, kind `livestock_pen` at Millbrook Green 31,13)**: sells chicks (400), ducklings (600), calves (1,200), lambs (1,300) and hay (15). A chicken, duck, cow and sheep wander by the pen.
- **Artisan machines (items 90-92, kinds `preserves_jar`, `cheese_press`, `loom`)**: Bram also sells a Preserves Jar (600: a crop or Wild Blackberry into pickles or jam, 3 game days), a Cheese Press (900: Milk into Cheese, 1 day) and a Loom (1,400: Wool into Cloth, 2 days). Load one from its window; it shows a "working" and then a "ready" sprite through the kinds' new `looks`, and the owner takes the good out. Items 94 Cheese, 95 Cloth and 100-112 preserves (1.75 x the produce's price + 25).
- **Economy sim (`tools/economy_sim.py`)**: reads item prices, crops, shops and the ranch tables in `90_ranch.lua` and checks the F6 budgets: animal payback 10-30 days when petted (under 45 when never petted), artisan goods 1.6-2.8 x their input, machine payback 3-30 days, a full ranch earning 0.3-1.0 x a 40-tile farm from Spring to Fall, a winter day at least 0.2 of a growing day, and no buy-and-ship profit at any shop. All pass; the first draft failed (the ranch out-earned the farm 1.4-1.6 x and the cheese press paid back in under 3 days), which this pass rebalanced.
- **Also**: the Millbrook market can now ask for Eggs, Milk, Cheese and Cloth; villagers like the new goods (Hazel loves eggs and milk, Maud cheese, Wren duck eggs; Bram and Pell like some); a level 6 tip; tileset 93 and the icons are drawn by `tools/art/draw_f6.py` (placeholders).
- Needs engine e3549845 (world object `looks`; machines show their idle sprite on an older client, and still work).
- Tested on a scratch server with a bot and fast clocks: building a lot, settling animals (and the refusal away from your home), animals spawning by their homes, hay, the dawn products and collecting them, all three machines working, ready and collected, the livestock shop, everything kept over a restart, and a removed coop mailing its animals and hay back. Not checked in a client: how the new sprites and machine looks draw.

## 2026-12-16: Fix stocking a Roadside Farmstand
- **`scripts/30_homestead.lua`**: the farmstand's "put" button used a Lua pattern with 4 quantifiers, over the sandbox's limit of 3, so stocking a stand failed every time. It now matches the stand id and splits the numbers. Engine e5472f28 makes `farms.ps1 validate` catch such patterns.

## 2026-12-16: F5 — Request board, the Gazette and the Millbrook Road
- **Request board (`scripts/60_requests.lua`, `game.json` kind `request_board`, `tilesets/92.png` col 0)**: a board by the inn in Thistledown Square (22,9). Each morning three villagers pin a request worked out from the day number (crops only in their season). Every farmer can fill each once a day for coins and 60 friendship with that villager. `/requests` lists them.
- **Millbrook Road project (`scripts/70_millbrook.lua`, kind `road_fund`)**: a fence closes the south road out of the square. The Road Fund crate beside it takes coins (1,500), timber (40, Heartwood counts 3) and forage (30), and the town's filled requests count too (12). Quarter milestones are announced; when it is full the `millbrook_road` flag opens the road for everyone and givers get a thank-you letter.
- **Millbrook Green (`map-recipes/map_004_millbrook_green.json`, new `data/maps/map_004.json`)**: the town area south of the square: the Market Hall, Bram's workshop, the old mill and millpond, an orchard and a festival green. The Millbrook Market counter (kind `market_counter`, `tilesets/92.png` col 1, at 15,12) buys three goods a day at 150%, up to 30 items per farmer a day.
- **Thistledown Square (`map-recipes/map_001_thistledown_square.json`, rebuilt `data/maps/map_001.json`)**: the south path runs to the map edge with warps at (19-20, 29) to Millbrook Green; the tree in the way is gone.
- **The Thistledown Gazette (`scripts/80_gazette.lua`)**: the daily paper at the board or `/gazette`: headlines (`news:<day>:<topic>` world text), project progress, today's requests, yesterday's helpers, birthdays, crops in season, the market's goods and a line of gossip. Everyone online is told when the morning paper is out.
- **World flags (`game.json` `worldFlags`)**: `whisperwood_bridge` and `millbrook_road`, with their map areas. `scripts/40_bridge.lua` now sets the bridge flag instead of hiding and restoring tiles itself, and gives a bridge built before this change its flag. Needs engine 864cf008.
- **Tip (`game.json` `onboarding`)**: level 2 tip about the request board.
- Tested on a scratch server with bots (lowered goals, short days): the fence blocks the road, requests pay once, the Gazette, the fund opening the road and the walk into Millbrook Green, the market, the bridge closing and opening by its flag, both staying open after a restart, and new requests and "yesterday" lines on the next day.

## 2026-12-16: F4 — Villagers, schedules and friendship
- **Villagers (`data/npcs/npc_001..005.json`, `assets/sprites/6.png`)**: Maud (Elder of Thistledown), Pell (Seed Merchant), and new Bram (Carpenter), Wren (Fisher) and Hazel (Baker). Sprite 6 is a recolor of sprite 2 as a baker placeholder. Maud and Pell left Thistledown Square's `npcSpawns` (`map_001.json` and its recipe): the schedule places them now.
- **Daily routes (`game.json` `npcSchedules`)**: each villager walks a day of stops across Thistledown Square and Homestead Row (warps included); Maud keeps a different seventh day.
- **Friendship (`game.json` `relationships`)**: 250 points a heart, 10 hearts; talking gives 20 once a day; one gift a day and two a week; loved/liked/neutral/disliked/hated tastes per villager; birthdays give 8x.
- **`scripts/50_villagers.lua`**: a talk window with lines that warm up with hearts, gift rows from the bag, Pell's shop button, heart events at 2, 5 and 8 hearts, letters with a gift at 5 and 8, tastes remembered once seen, and `/villagers`.
- **Tip (`game.json` `onboarding`)**: level 2 tip about villagers.
- Needs engine b4fc0ebf (systems) and engine 3ff377d4, where a carried hoe no longer swallows talking to someone.
- Tested on a scratch server with bots: talk, gifts and tastes, the gift limit, the shop, heart events, letters, and all five villagers walking their routes between maps.

## 2026-12-16: F3 — Whisperwood, Foraging, Woodcutting, Fishing & Professions
- **Lifeskill Mastery & Sweet-Spot Tuning (`game.json`)**: Enabled `lifeskillMastery` with 4 Apprentice → Journeyman → Grandmaster tracks (`farming`, `foraging`, `woodcutting`, `fishing`, 2 specialization branches each, `actionsPerLevel: 8`), wired `farming.lifeskillId` into the engine's `FarmingSystem.harvest` (engine `f4d28040`), enabled gathering sweet-spot tuning (`gatherSweetSpotTicks: 6`, `gatherSweetSpotPowerBonus: 1`, `gatherSweetSpotXpPercent: 150`), and added a level-5 onboarding tip (`whisperwood_skills`).
- **F3 Items, Shop Stock & Icons (`data/items/item_066..078.json`, `data/shops/shop_001.json`, `assets/icons/66..78.png`)**: Added `66` Woodsman's Hatchet, `67` Willow Fishing Rod (both stocked in Pell's Seeds & Sundries), forageables (`68` Wild Blackberry, `69` Chanterelle Mushroom, `70` Sweet Clover, `71` Forest Truffle), timber (`72` Timber Log, `73` Heartwood), and pond fish (`74` Creek Minnow, `75` Willow Perch, `76` Speckled Trout, `77` Silver Carp, `78` Golden Koi) with 32×32 Nano Banana pixel-art icons.
- **Whisperwood Resources (`data/resources/resource_001..006.json`, `map-recipes/map_003_whisperwood.json`, rebuilt `data/maps/map_003.json`)**: Added 6 gathering/fishing resource nodes (`Wild Berry Bush`, `Mushroom & Herb Patch`, `Whisperwood Oak`, `Fallen Timber`, `Pond Shallows`, `Deep Pond Dock`) across Whisperwood's woods, meadow, and pond shoreline.

## 2026-12-14: F2.5 — Rebuild the Whisperwood Bridge
- **Willow Creek (`map-recipes/map_002_homestead_row.json`, rebuilt `data/maps/map_002.json`)**: the road now runs east across Homestead Row to a creek at x 42-44 (into the pond), with a bridge deck at y 16-17, a signpost, and a gap in the east tree line (oak at 45,15 and boulders at 44,14 removed). Lots end at x 41 (`reserve` narrowed). A warp at x 47 leads to Whisperwood.
- **Whisperwood (`map-recipes/map_003_whisperwood.json`, new `data/maps/map_003.json`)**: a 40x30 safe wood with a meadow clearing, a pond and a road from the west; a stub for F3 forage and fishing.
- **Bridge Fund (`scripts/40_bridge.lua`, `game.json` kind `bridge_fund`)**: a crate by the creek (40,18) where everyone gives coins (50/250/1000) and harvested crops (`harvest_of`, not seeds) toward 2,500 coins and 50 crops. Until full, the script hides the deck and blocks the crossing each server run; at 25/50/75% it announces progress, and when full it rebuilds the bridge for everyone, broadcasts, and mails each giver a thank-you. The fund, shares and top givers are kept in world text. Needs engine f70ecf75.
- **Tip (`game.json` `onboarding`)**: level 4 tip pointing to the Bridge Fund.
- Tested with a headless phone run on a scratch copy (goal lowered): crossing blocked, gifts credited, milestones, rebuild, walk into Whisperwood, still open after a restart.

## 2026-12-14: F2 exit gate — Roadside Farmstand & "While You Were Away" summary
- **Roadside Farmstand (`item_065.json`, `game.json`, `tilesets/91.png` col 5, `icons/65.png`, `shops/shop_001.json`)**: Players can place a Roadside Farmstand on Homestead Row to list up to 6 stacks of goods for passing neighbours to buy directly (online owners are paid immediately; offline owners receive mail + a `"While You Were Away"` login summary).
- **Script & gate fixes (`scripts/30_homestead.lua`)**: Fixed `register.object_gate` callback signature (`check(info, world)`), added `"While You Were Away"` delivery tick, and updated `docs/gdd/README.md` with F2 marked **Done** plus a full handoff section for F2.5 / F3.

## 2026-12-14: F2 — Homestead lots, placeables, and dawn sprinklers
- **`territory` & placeables (`game.json`, `items/item_060..064.json`, `shops/shop_001.json`, `classes/class_001.json`)**: Added `homestead_post` (11×11 level-1 lot claim, 15×15 level-2, `safeZone: true`), `wood_fence`, `farm_chest`, `scarecrow`, and `sprinkler` (`tilesets/91.png`, `icons/60..64.png` generated via Nano Banana). New Homesteader characters start with 1 Homestead Deed; all 5 placeables are stocked in Pell's Seeds & Sundries.
- **Touch build bar (`game.json`)**: Added a touch-only `build` HUD panel (`bottom_left`) with round buttons for placing deeds, fences, chests, scarecrows, and sprinklers.
- **Homestead script (`scripts/30_homestead.lua`)**: Restricts homestead placeables to Homestead Row (map 2); waters all 8 adjacent soil tiles around every sprinkler each dawn via `world.water_soil`; opens lot info on `homestead_post`, crop/sprinkler counts on `scarecrow`, and shared `world_text`-persisted storage on `farm_chest`.

## 2026-12-14: Nano Banana crop art, icons, and F1 exit gate
- **Crop & icon art**: Replaced placeholder `tilesets/90.png` (5x12 crop stages across all 12 seasonal crops) and item icons (`2.png` coin, `10.png` hoe, `11.png` watering can, `40-51.png` produce, and matching `20-31.png` seed packets) with Nano Banana 32x32 pixel art.
- **F1 exit gate**: Added mid-growth save/load persistence test (`WorldStatePersistenceTest`) in the engine alongside the existing replay determinism test (`FarmingTest`). Marked F1 **Done** in `docs/gdd/README.md` (crop quality deferred to F2/F3).

## 2026-12-14: Almanac HUD and farm tips
- `hud`: hides the built-in HP/MP status and shows an almanac panel at top left: farmer name, season and day (`clock:date`), time, coins (`item:2`). Needs engine 27b038af.
- `onboarding`: built-in combat tips off; a Thistledown welcome (how to till, sow, water) and a level 2 tip about the shipping bin.

## 2026-12-14: Phone farming
- `hud`: a touch-only column of seed buttons on the right edge, one per crop, shown only while the bag holds that seed, with the count on it. Tapping one sows in the tilled soil in front of you. Keyboard play keeps using the bag and hotbar.
- With the engine's touch change (2026-12-14), the phone's Use button now tills, waters, harvests and opens the shipping bin. Checked in headless Chrome as a phone: sign in from the web client's world list, walk from Thistledown Square to Homestead Row, till, sow, water.

## 2026-12-14: F1 art, maps and the shipping bin
- **Art (the game now ships all its own art).** Once a game has any art the server sends only the game's own files, so this pass covers everything on screen:
  - Tilesets 100 to 119 from two artgen packs in `art-specs/` (`01_valley.json`, prefix `val_`: grass, meadow, dirt, path, pond, soil, trees, bushes, fences, cottages, well; `02_town.json`, prefix `town_`: shop, inn, chapel, cottages, market stalls, flags), regenerated with `farms.ps1 tilesets`, indexed in `tilesets.index.json`.
  - Placeholder crop sheet `tilesets/90.png` (12 crops x seed, sprout, growing, ripe, withered) and icons for the coin, hoe, can, seeds and produce (`icons/<item id>.png`, items now use their own id as `iconId`), drawn by a one-off pixel script. To be replaced by Nano Banana art (`art-specs/CROP_PROMPTS.md`).
  - Character sprites 1 to 5 copied from Trevena's generated villagers (1 is the Homesteader, 2 the elder, 3 Pell); `sprites` profile 64x64 like Trevena.
  - Soil draws as the valley's furrowed soil tile (104: 2,0).
- **Maps** built from `map-recipes/` with the new `farms.ps1 maps` (the builder never overwrites a map edited in F1, revision above 1):
  - Map 1 **Thistledown Square** (40x30): cobbled square and roads, Pell's shop, the inn, the chapel, two cottages, market stalls, a well, a pond. The road east leads to Homestead Row. Characters start at (20, 16).
  - Map 2 **Homestead Row** (48x36): a dirt lane from town, two cottages, a large open field, a pond with reeds, an orchard corner. Tilling now happens here only (`tillableMapIds` [2]).
- **Shipping bin** (`scripts/20_shipping.lua`, world object kind `shipping_bin` at Homestead Row 10,18, placed by the script if missing): face it and interact to open a window listing what you carry that it takes (materials and consumables with a price); ship one stack or everything. The bin pays the item price in coins at the next dawn (06:00): in your bag if you are online, by mail ("Thistledown Shipping") if not. What is owed is kept in world text, so a restart neither loses nor repeats a payout. Uses the new engine queries `world.get_item` and `world.bag`.
- Checked over the wire: a new Homesteader walked from the square through the road warp to the bin, shipped 15 parsnip seeds for 300 coins, and the window then showed them waiting for dawn. The dawn payout to an offline farmer was dropped by the engine (script mail only reached online players); fixed in the engine, see below.

## 2026-12-14: F1 crops (first slice)
- `farming` and `worldObjects` in `game.json` (engine farming system, ADR 0019): soil kind `soil`, Hoe (item 10) tills any free ground on map 1, Watering Can (item 11) waters for one game day at 150% growth.
- 12 crops, 4 stages each, sprites reserved on tileset 90 (row = crop, columns: seed, sprout, growing, ripe, withered): Spring parsnip, potato, cauliflower, strawberry (regrows); Summer tomato, blueberry, melon (all regrowing except melon) and corn (Summer and Fall); Fall pumpkin, cranberry, yam, eggplant. Seeds are items 20 to 31, produce 40 to 51. Out of season they wither.
- Coin (item 2). Pell's Seeds & Sundries (shop 1, buys produce at full price for now) run by Pell (npc 2) in Thistledown Square.
- The class is now the Homesteader: starts with a hoe, a can, 15 parsnip seeds and 500 coin.
- Checked over the wire on a local server: till, sow, water, look ("next stage in 16h 0m"), soil objects reach clients with their stage ticks.
- Not yet: crop art (tileset 90 does not exist, so soil draws as a box), shipping bin, a farm map with tillable tags.

## 2026-12-14: F0 scaffold
- Created with the engine's `newGame` tool. Town map renamed Thistledown Square; the starter elder, class and script greet Thistledown.
- `clock`: 72000-tick (one real hour) days, 28-day seasons, Spring to Winter, day and night on, starting at dawn.
- Combat stays `realtime` for the later mine; every surface map is a safe zone.
