#include "morgana/protocol/JsonCbor.hpp"
#include "protocol/ServerPacketParsers.hpp"

namespace morgana::protocol::inline client_wire {

using namespace detail;

bool isCborPayload(const std::string& payload) {
    if (payload.empty()) return false;
    const auto first = static_cast<unsigned char>(payload[0]);
    return first >= 0xA0 && first <= 0xBF;
}

nlohmann::json parseServerPayload(const std::string& payload) {
    if (isCborPayload(payload)) {
        return JsonCbor::decode(reinterpret_cast<const uint8_t*>(payload.data()), payload.size());
    }
    return nlohmann::json::parse(payload);
}

ServerPacket decodeServerJson(const std::string& payload) {
    const auto j = parseServerPayload(payload);
    const std::string pkt = j.value("pkt", "unknown");

    if (pkt == "s_auth_res" || pkt == "s_auth_result") {
        AuthResultPacket p;
        p.success = j.value("success", false);
        p.message = j.value("message", "");
        p.serverProtocolVersion = j.value("serverProtocolVersion", 0);
        if (j.contains("resumeToken") && j["resumeToken"].is_string()) {
            p.resumeToken = j["resumeToken"].get<std::string>();
        }
        if (j.contains("character") && j["character"].is_object()) {
            p.characterId = j["character"].value("id", "");
        } else {
            p.characterId = j.value("characterId", "");
        }
        if (j.contains("gameDefinition") && j["gameDefinition"].is_object()) p.gameDefinition = j["gameDefinition"];
        if (j.contains("catalog") && j["catalog"].is_object()) p.catalog = j["catalog"];
        if (j.contains("assetManifest") && j["assetManifest"].is_object()) p.assetManifest = j["assetManifest"];
        if (j.contains("assetBaseUrl") && j["assetBaseUrl"].is_string()) p.assetBaseUrl = j["assetBaseUrl"].get<std::string>();
        if (j.contains("capabilities") && j["capabilities"].is_array()) {
            for (const auto& capability : j["capabilities"]) p.assetBatch = p.assetBatch || capability == "asset_batch";
        }
        return p;
    }
    if (pkt == "s_session_end") {
        return SessionEndedPacket{j.value("reason", ""), j.value("resumable", false)};
    }
    if (pkt == "s_character_list") {
        CharacterListPacket p;
        p.maxCharacters = j.value("maxCharacters", 3);
        p.message = j.value("message", "");
        p.gameName = j.value("gameName", "");
        p.uiSkin = j.value("uiSkin", "");
        if (j.contains("sprites") && j["sprites"].is_object()) p.sprites = j["sprites"];
        if (j.contains("assetManifest") && j["assetManifest"].is_object()) p.assetManifest = j["assetManifest"];
        if (j.contains("assetBaseUrl") && j["assetBaseUrl"].is_string()) p.assetBaseUrl = j["assetBaseUrl"].get<std::string>();
        p.assetBatch = j.value("assetBatch", false);
        if (j.contains("characters") && j["characters"].is_array()) {
            for (const auto& c : j["characters"]) {
                p.characters.push_back(CharacterSlot{
                    c.value("id", ""),
                    c.value("name", ""),
                    c.value("classId", 1),
                    c.value("className", "Adventurer"),
                    c.value("level", 1),
                    c.value("spriteId", 1)
                });
            }
        }
        if (j.contains("classes") && j["classes"].is_array()) {
            for (const auto& cl : j["classes"]) {
                p.classes.push_back(RealmClassSummary{
                    cl.value("id", 1),
                    cl.value("name", ""),
                    cl.value("description", ""),
                    cl.value("spriteId", 1)
                });
            }
        }
        if (j.contains("appearance") && j["appearance"].is_object()) {
            CharacterAppearanceCatalog cat;
            from_json(j["appearance"], cat);
            p.appearance = std::move(cat);
        }
        return p;
    }
    if (pkt == "s_chat") {
        ChatBroadcastPacket p;
        p.channel = j.value("channel", "MAP");
        p.senderEntityId = j.value("senderEntityId", "");
        p.senderName = j.value("senderName", "");
        p.message = j.value("message", "");
        p.showOverheadBubble = j.value("showOverheadBubble", true);
        p.colorHex = j.value("colorHex", "#e8eefc");
        if (j.contains("notice") && j["notice"].is_string()) {
            p.notice = j["notice"].get<std::string>();
        }
        return p;
    }
    if (pkt == "s_pong") {
        PongPacket p;
        p.clientTimestampMs = j.value("clientTimestampMs", j.value("clientTimeMs", 0LL));
        p.serverTick = j.value("serverTick", j.value("serverTimeMs", 0LL));
        p.healthy = j.value("healthy", true);
        if (j.contains("degradedSystems") && j["degradedSystems"].is_array()) {
            for (const auto& s : j["degradedSystems"]) {
                if (s.is_string()) p.degradedSystems.push_back(s.get<std::string>());
            }
        }
        return p;
    }

    if (pkt == "s_map_snapshot") {
        MapStateSnapshotPacket p;
        if (j.contains("activeMap") && j["activeMap"].is_object()) {
            p.activeMapId = j["activeMap"].value("id", 0);
        } else if (j.contains("mapRefs") && j["mapRefs"].is_array() && !j["mapRefs"].empty()) {
            const auto& mr = j["mapRefs"][0];
            p.activeMapId = mr.value("id", mr.value("mapId", 0));
        }
        p.serverTick = j.value("serverTick", 0LL);
        if (j.contains("activeMap") && j["activeMap"].is_object()) p.maps.push_back(j["activeMap"]);
        if (j.contains("neighborMaps") && j["neighborMaps"].is_object()) {
            for (const auto& [id, neighbor] : j["neighborMaps"].items()) {
                if (neighbor.is_object()) p.maps.push_back(neighbor);
            }
        }
        if (j.contains("neighborOffsets") && j["neighborOffsets"].is_object()) {
            for (const auto& [midStr, jo] : j["neighborOffsets"].items()) {
                if (!jo.is_object()) continue;
                const int mid = std::atoi(midStr.c_str());
                const int ox = jo.contains("x") ? jo.value("x", 0) : jo.value("dx", 0);
                const int oy = jo.contains("y") ? jo.value("y", 0) : jo.value("dy", 0);
                if (mid > 0 && (ox != 0 || oy != 0)) p.neighborOffsets[mid] = TileOffset{ox, oy};
            }
        }
        if (j.contains("players") && j["players"].is_array()) {
            for (const auto& jp : j["players"]) p.players.push_back(parsePublicPlayer(jp));
        }
        if (j.contains("npcs") && j["npcs"].is_array()) {
            for (const auto& jn : j["npcs"]) p.npcs.push_back(parseNpc(jn));
        }
        if (j.contains("groundItems") && j["groundItems"].is_array()) {
            for (const auto& jg : j["groundItems"]) p.groundItems.push_back(parseGroundItem(jg));
        }
        if (j.contains("projectiles") && j["projectiles"].is_array()) {
            for (const auto& jp : j["projectiles"]) p.projectiles.push_back(parseProjectile(jp));
        }
        if (j.contains("resources") && j["resources"].is_array()) {
            for (const auto& jr : j["resources"]) p.resources.push_back(parseResource(jr));
        }
        if (j.contains("worldObjects") && j["worldObjects"].is_array()) {
            for (const auto& jw : j["worldObjects"]) p.worldObjects.push_back(parseWorldObject(jw));
        }
        return p;
    }
    if (pkt == "s_char_sync") {
        CharacterSyncPacket p;
        p.ackMoveSeq = j.value("ackMoveSeq", 0);
        if (j.contains("xpToNext") && j["xpToNext"].is_number_integer()) p.xpToNext = j["xpToNext"].get<long long>();
        if (j.contains("character") && j["character"].is_object()) {
            const auto& c = j["character"];
            p.characterId = c.value("id", "");
            p.name = c.value("name", "");
            p.classId = c.value("classId", 1);
            p.level = c.value("level", 1);
            p.xp = c.value("xp", 0LL);
            p.spriteId = c.value("spriteId", 1);
            if (c.contains("position")) p.position = parsePos(c["position"]);
            if (c.contains("vitals") && c["vitals"].is_object()) {
                for (const auto& [vid, vv] : c["vitals"].items()) {
                    if (!vv.is_object()) continue;
                    VitalValue val;
                    val.cur = vv.value("cur", vv.value("current", 0));
                    val.max = vv.value("max", 0);
                    p.vitals[vid] = val;
                }
                if (c["vitals"].contains("hp")) {
                    const auto& hpv = c["vitals"]["hp"];
                    p.hp = hpv.value("cur", hpv.value("current", 0));
                    p.maxHp = hpv.value("max", 0);
                }
                if (c["vitals"].contains("mp")) {
                    const auto& mpv = c["vitals"]["mp"];
                    p.mp = mpv.value("cur", mpv.value("current", 0));
                    p.maxMp = mpv.value("max", 0);
                }
                if (c["vitals"].contains("stamina")) {
                    const auto& stv = c["vitals"]["stamina"];
                    p.stamina = stv.value("cur", stv.value("current", 0));
                    p.maxStamina = stv.value("max", 0);
                }
            }
            p.unspentStatPoints = c.value("unspentStatPoints", 0);
            p.isGhost = c.value("isGhost", false);
            if (c.contains("variables") && c["variables"].is_object()) {
                for (const auto& [k, v] : c["variables"].items()) if (v.is_number_integer()) p.variables[k] = v.get<int>();
            }
            if (c.contains("switches") && c["switches"].is_object()) {
                for (const auto& [k, v] : c["switches"].items()) if (v.is_boolean()) p.switches[k] = v.get<bool>();
            }
            if (c.contains("stringVariables") && c["stringVariables"].is_object()) {
                for (const auto& [k, v] : c["stringVariables"].items()) if (v.is_string()) p.stringVariables[k] = v.get<std::string>();
            }
            if (c.contains("castingSpellId") && c["castingSpellId"].is_number_integer()) {
                p.castingSpellId = c["castingSpellId"].get<int>();
            }
            p.castTotalTicks = c.value("castTotalTicks", 0);
            p.castFinishTick = c.value("castFinishTick", 0LL);
            if (c.contains("attributes") && c["attributes"].is_object()) {
                for (const auto& [k, v] : c["attributes"].items()) {
                    if (v.is_number_integer()) p.attributes[k] = v.get<int>();
                }
            }
            auto parseInvSlot = [](const nlohmann::json& js) -> InventorySlot {
                InventorySlot slot;
                slot.itemId = js.value("itemId", 0);
                slot.amount = js.value("amount", 1);
                slot.plus = js.value("plus", 0);
                slot.compositionPoints = js.value("compositionPoints", 0);
                if (js.contains("rolls") && js["rolls"].is_object()) {
                    const auto& jr = js["rolls"];
                    if (jr.contains("rarity") && jr["rarity"].is_string()) {
                        slot.rarity = jr["rarity"].get<std::string>();
                    }
                    if (jr.contains("affixes") && jr["affixes"].is_array()) {
                        for (const auto& ja : jr["affixes"]) {
                            if (!ja.is_object()) continue;
                            RolledAffix ra;
                            ra.id = ja.value("id", "");
                            ra.stat = ja.value("stat", "");
                            ra.statId = ja.value("statId", "");
                            ra.value = ja.value("value", 0);
                            if (!ra.stat.empty() && ra.value != 0) slot.affixes.push_back(std::move(ra));
                        }
                    }
                }
                if (js.contains("sockets") && js["sockets"].is_array()) {
                    for (const auto& jso : js["sockets"]) {
                        if (jso.is_number_integer()) slot.sockets.push_back(jso.get<int>());
                    }
                }
                return slot;
            };
            if (c.contains("equipment") && c["equipment"].is_object() &&
                c["equipment"].contains("equipped") && c["equipment"]["equipped"].is_object()) {
                for (const auto& [slotId, js] : c["equipment"]["equipped"].items()) {
                    if (js.is_object()) {
                        p.equipped[slotId] = parseInvSlot(js);
                    }
                }
            }
            if (c.contains("hotbar") && c["hotbar"].is_array()) {
                for (const auto& jh : c["hotbar"]) {
                    if (jh.is_object()) {
                        HotbarSlot hs;
                        hs.index = jh.value("index", 0);
                        hs.type = jh.value("type", "NONE");
                        hs.targetId = jh.value("targetId", 0);
                        p.hotbar.push_back(std::move(hs));
                    }
                }
            }
            if (c.contains("knownSpellIds") && c["knownSpellIds"].is_array()) {
                for (const auto& jid : c["knownSpellIds"]) {
                    if (jid.is_number_integer()) p.knownSpellIds.push_back(jid.get<int>());
                }
            }
            if (c.contains("weaponProficiencyLevels") && c["weaponProficiencyLevels"].is_object()) {
                for (const auto& [k, v] : c["weaponProficiencyLevels"].items()) {
                    if (v.is_number_integer()) p.weaponProficiencyLevels[k] = v.get<int>();
                }
            }
            if (c.contains("equipmentProficiencyLevels") && c["equipmentProficiencyLevels"].is_object()) {
                for (const auto& [k, v] : c["equipmentProficiencyLevels"].items()) {
                    if (v.is_number_integer()) p.equipmentProficiencyLevels[k] = v.get<int>();
                }
            }
            if (c.contains("learnedUltimateSkillIds") && c["learnedUltimateSkillIds"].is_array()) {
                for (const auto& jid : c["learnedUltimateSkillIds"]) {
                    if (jid.is_number_integer()) p.learnedUltimateSkillIds.push_back(jid.get<int>());
                }
            }
            if (c.contains("learnedItemSkillIds") && c["learnedItemSkillIds"].is_array()) {
                for (const auto& jid : c["learnedItemSkillIds"]) {
                    if (jid.is_number_integer()) p.learnedItemSkillIds.push_back(jid.get<int>());
                }
            }
            p.equippedUltimateSkillId = c.value("equippedUltimateSkillId", 0);
            if (c.contains("quests") && c["quests"].is_object()) {
                for (const auto& [qidStr, jq] : c["quests"].items()) {
                    if (!jq.is_object()) continue;
                    PlayerQuestState qs;
                    qs.questId = jq.value("questId", std::atoi(qidStr.c_str()));
                    qs.status = jq.value("status", "IN_PROGRESS");
                    if (jq.contains("objectiveCounts") && jq["objectiveCounts"].is_array()) {
                        for (const auto& jc : jq["objectiveCounts"]) {
                            if (jc.is_number_integer()) qs.objectiveCounts.push_back(jc.get<int>());
                        }
                    }
                    if (qs.questId > 0) p.quests[qs.questId] = std::move(qs);
                }
            }
            if (c.contains("paperdollBaseLayers") && c["paperdollBaseLayers"].is_array()) {
                for (const auto& jl : c["paperdollBaseLayers"]) p.paperdollBaseLayers.push_back(parseLayer(jl));
            } else if (c.contains("paperdollLayers") && c["paperdollLayers"].is_array()) {
                for (const auto& jl : c["paperdollLayers"]) p.paperdollBaseLayers.push_back(parseLayer(jl));
            }
            if (c.contains("inventory") && c["inventory"].is_object() &&
                c["inventory"].contains("slots") && c["inventory"]["slots"].is_array()) {
                for (const auto& js : c["inventory"]["slots"]) {
                    if (js.is_object()) {
                        p.inventorySlots.push_back(parseInvSlot(js));
                    } else {
                        p.inventorySlots.push_back(std::nullopt);
                    }
                }
            }
            if (c.contains("bank") && c["bank"].is_object() &&
                c["bank"].contains("slots") && c["bank"]["slots"].is_array()) {
                for (const auto& js : c["bank"]["slots"]) {
                    if (js.is_object()) {
                        p.bankSlots.push_back(parseInvSlot(js));
                    } else {
                        p.bankSlots.push_back(std::nullopt);
                    }
                }
            }
        }
        return p;
    }
    if (pkt == "s_player_moved") {
        PlayerUpdatedPacket p;
        if (j.contains("player")) p.player = parsePublicPlayer(j["player"]);
        return p;
    }
    if (pkt == "s_player_left") {
        return PlayerLeftMapPacket{j.value("characterId", ""), j.value("mapId", 0)};
    }
    if (pkt == "s_spectate") {
        SpectateTargetPacket p;
        if (j.contains("characterId") && j["characterId"].is_string()) p.characterId = j["characterId"].get<std::string>();
        return p;
    }
    if (pkt == "s_npc_sync") {
        NpcUpdatedPacket p;
        if (j.contains("npc")) p.npc = parseNpc(j["npc"]);
        return p;
    }
    if (pkt == "s_npc_pos") {
        return NpcMovedPacket{parseNpcMoved(j)};
    }
    if (pkt == "s_player_pos") {
        return PlayerMovedPacket{parsePlayerMoved(j)};
    }
    if (pkt == "s_moves") {
        EntityMovesPacket p;
        if (j.contains("n") && j["n"].is_array()) {
            for (const auto& jn : j["n"]) p.npcs.push_back(parseNpcMoved(jn));
        }
        if (j.contains("p") && j["p"].is_array()) {
            for (const auto& jp : j["p"]) p.players.push_back(parsePlayerMoved(jp));
        }
        return p;
    }
    if (pkt == "s_float_text") {
        FloatingTextPacket p;
        p.mapId = j.value("mapId", 0);
        p.tileX = j.value("tileX", 0);
        p.tileY = j.value("tileY", 0);
        p.text = j.value("text", "");
        p.colorHex = j.value("colorHex", "#ff5555");
        return p;
    }
    if (pkt == "s_ground_items") {
        GroundItemsUpdatedPacket p;
        p.mapId = j.value("mapId", 0);
        if (j.contains("items") && j["items"].is_array()) {
            for (const auto& jg : j["items"]) p.items.push_back(parseGroundItem(jg));
        }
        return p;
    }
    if (pkt == "s_projectiles") {
        ProjectilesUpdatedPacket p;
        p.mapId = j.value("mapId", 0);
        if (j.contains("projectiles") && j["projectiles"].is_array()) {
            for (const auto& jp : j["projectiles"]) p.projectiles.push_back(parseProjectile(jp));
        }
        return p;
    }
    if (pkt == "s_proj_delta") {
        ProjectilesDeltaPacket p;
        p.mapId = j.value("mapId", 0);
        if (j.contains("upserted") && j["upserted"].is_array()) {
            for (const auto& jp : j["upserted"]) p.upserted.push_back(parseProjectile(jp));
        }
        if (j.contains("removedIds") && j["removedIds"].is_array()) {
            for (const auto& rid : j["removedIds"]) {
                if (rid.is_string()) p.removedIds.push_back(rid.get<std::string>());
            }
        }
        return p;
    }
    ServerPacket extra;
    if (detail::decodeExtraServerPacket(pkt, j, extra)) return extra;
    return UnknownServerPacket{pkt, payload};
}

} // namespace morgana::protocol::inline client_wire
