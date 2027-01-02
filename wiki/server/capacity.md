---
type: Reference
title: "Server Capacity (Players per Server)"
description: "The published players-per-server figure from :server-app:stressTest: how it is measured, the 2026-12-20 results per wire format and cap, and the known limits."
tags: [performance, scaling, server, networking]
code: ["engine-server/include/morgana/server/ServerStressTool.hpp", "engine-server/src/ServerStressTool.cpp", "engine-server/include/morgana/server/AreaOfInterest.hpp", "engine-server/src/AreaOfInterest.cpp", "engine-server/include/morgana/server/MorganaTcpServer.hpp", "engine-server/src/MorganaTcpServer.cpp", "engine-protocol/include/morgana/protocol/JsonCbor.hpp", "engine-protocol/src/JsonCbor.cpp"]
symbols: ["StressWire", "StressStageResult", "stressCapacityLine", "pickVisible", "transcode"]
generated: { by: claude-code/claude-opus-5-5, at: 2026-12-20T22:00:00Z }
stale_after: 2027-03-20T00:00:00Z
---

# Server Capacity (Players per Server)

**The figure (2026-12-20)**: one Morgana server holds **750 concurrent players at 20 TPS** with CBOR frames and a visible-player cap of 64, sending each about **40 KB/s**. At 1,000 players it still averages 26 ms a tick (p95 42 ms), but a few ticks go past the 50 ms budget, so it is marked WARN. Without the cap the limit is **500 players** (JSON or CBOR). Spread over the maps, and with everyone on one map, the limit is the same.

**How it is measured** (`:server-app:stressTest`, `ServerStressTool.kt`): bots log in through the real `MorganaWorldCoordinator` with SQLite persistence. Every other tick they move and every eighth tick they attack. Each stage then times 200 ticks after a 10-tick warm-up. Every packet a bot is sent is really encoded (`--wire json|cbor`), and the bytes are counted. As on the Netty server, broadcasts are encoded once (`SharedFrame`), and a CBOR session's per-viewer packets are transcoded off the tick thread (a worker pool stands in for the event loops). A tick counts as over budget (`>50ms`) if the tick thread or those writes ran past 50 ms. A stage is **OK** when the average is under 25 ms and the p95 is under 50 ms, which leaves headroom; `stressCapacityLine` prints the largest OK stage. The run used the blank game on an AMD Ryzen 7 5800H (8 cores) with JDK 17:

```powershell
.\gradlew.bat :server-app:stressTest "-PstressArgs=--counts 250,500,750,1000,1500 --ticks 200 --sqlite --wire cbor --cap 64"
```

| Players | JSON, AOI (avg / p95 ms, KB/s each) | CBOR, AOI | CBOR, AOI, cap 64 | CBOR, cap 64, one map |
|---|---|---|---|---|
| 250 | 5.1 / 11.6, 51 — OK | 5.5 / 12.5, 37 — OK | 5.6 / 12.7, 37 — OK | 7.3 / 27.3, 40 — OK |
| 500 | 12.4 / 27.6, 96 — OK | 13.7 / 29.4, 71 — OK | 10.5 / 20.8, 39 — OK | 16.6 / 21.0, 42 — OK |
| 750 | 27.2 / 58.9, 142 — WARN | 29.6 / 63.5, 104 — WARN | **17.2 / 31.7, 40 — OK** | 32.3 / 31.1, 45 — WARN |
| 1000 | 47.3 / 103, 187 — WARN | 51.1 / 109, 138 — OVER | 25.9 / 41.9, 41 — WARN | 49.8 / 40.6, 47 — WARN |
| 1500 | 96.9 / 229, 278 — OVER | 109 / 246, 205 — OVER | 46.8 / 66.8, 44 — WARN | 107 / 68.0, 53 — OVER |

**Reading it**:
- Without a cap, the bandwidth each player is sent grows with the number of players near them. The cap holds it at about 40 KB/s whatever the crowd.
- CBOR costs the tick about what JSON does. It sends about 26% fewer bytes, and more where `permessage-deflate` is missing (the native Windows client).
- On one map, exactly 10 ticks per stage run long, with a high maximum. That matches the half of the first 20-tick re-pick cycle that falls after the 10 warm-up ticks. When everyone logs in at once, each viewer drops hundreds of players from view in that cycle. Steady play does not hit it, but a mass login into one hub does.

**Known limits**:
- One coordinator lock runs the whole world on one thread (item 12 of the design review). Past about 1,000 players, the simulation itself is the cost, not the wire.
- The blank game's maps are small (20×20) and the bots never stop moving, so this is close to a worst case for crowding. Game content (scripts, many monsters) costs more ticks.
- Re-measure after engine changes that touch the tick or the wire, and update this page.

See [network scaling plan](../../docs/NETWORK_SCALING_PLAN.md) for the work that led here, [wire format](/protocol/wire_format.md) for CBOR frames and [optional modules](/server/optional_modules.md) for `areaOfInterest`.
