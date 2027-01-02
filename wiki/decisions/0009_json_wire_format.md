---
type: Decision
title: "ADR 0009: JSON Text Frames on the Wire (CBOR Frames Negotiated)"
description: "JSON is the wire format; since 2026-12-20 a WebSocket client may ask for the same JSON tree as binary CBOR frames."
tags: [adr, protocol]
status: draft
code: ["engine-protocol/include/morgana/protocol/PacketCodec.hpp", "engine-protocol/src/PacketCodec.cpp"]
symbols: ["encodeClientJson", "encodeClientCbor"]
generated: { by: claude-code/claude-sonnet-5-5, at: 2026-11-07T12:00:00Z }
stale_after: 2027-05-06T00:00:00Z
---

# ADR 0009: JSON Text Frames on the Wire

**Status**: Provisional.

**Observed decision**: client and server both use `PacketCodec` JSON with a 4-byte length prefix ([wire format](/protocol/wire_format.md)). CBOR support was added to the codec but never wired in.

**Why it is acceptable now**: debuggable by eye, trivial for headless bots/agents, adequate at hobby scale.
**Update 2026-12-20**: JSON stays the format of record, but a WebSocket client that advertises `cbor_frames` receives the same JSON tree encoded as CBOR in binary frames ([wire format](/protocol/wire_format.md)). Writing the JSON tree rather than kotlinx's own CBOR layout keeps one packet shape on both ends, so the C++ client needs only `nlohmann::json::from_cbor`, and needed no `PROTOCOL_VERSION` bump because it is negotiated.

**Revisit when**: bandwidth or CPU for large map snapshots matters. Switching is localized to the Netty pipeline plus the two `PacketCodec` call sites; bump `PROTOCOL_VERSION` when you switch ([wire format](/protocol/wire_format.md)).

> Rationale source: reconstructed from the code, design docs, and roadmap; confirm with the original author and then add a `verified` entry.
