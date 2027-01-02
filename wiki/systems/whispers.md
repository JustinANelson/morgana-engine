---
type: Simulation System
title: "Whispers"
description: "Private chat between online characters: /w, /whisper and /tell to send, /r to answer the last whisperer; scripts may take over names nobody online has."
tags: [chat, whisper, social]
code: ["engine-server/include/morgana/server/MorganaWorldCoordinator.hpp", "engine-server/src/MorganaWorldCoordinator.cpp", "engine-server/src/CoordinatorCommands.cpp"]
symbols: ["handleWhisperCommand", "lastWhisperFrom", "ChatChannel"]
generated: { by: claude-code/claude-opus-5-5, at: 2026-12-07T12:00:00Z }
stale_after: 2027-06-07T00:00:00Z
---

# Whispers

Core chat, always on (`handleWhisperCommand` in the coordinator, tried after the other server commands).

- `/w <name> <message>` (also `/whisper`, `/tell`) sends to the online character of that name (case ignored). The recipient
  sees the line as `From <sender>` and the sender as `To <recipient>`, on the `WHISPER` channel, without an overhead bubble.
- `/r <message>` answers whoever whispered to you last (`lastWhisperFrom`, kept in memory, not saved).
- Mutes apply; an [ignored](/systems/ignore.md) sender's whisper is not delivered, and they are not told.
- Plugins hear whispers through `dispatchPlayerChat` with `ChatChannel.WHISPER`.
- **Scripts can take over**: when no character of that name is online (or nobody has whispered yet for `/r`) and the game's Lua
  registers the same command (`register.command("w", ...)`), the line goes to the script instead of the "not online" message.
  A game can use that to let players whisper to its NPCs.

The C++ client shows a whisper like any chat line (sender and message in the whisper colour). It does not yet have a whisper tab
of its own or a channel picker entry for it; players type the command.

Tests: `WhisperServerTest`.
