#include "protocol/ServerPacketParsers.hpp"

namespace morgana::protocol::inline client_wire::detail {

bool decodeExtraServerPacket(const std::string& pkt, const nlohmann::json& j, ServerPacket& out) {
    if (pkt == "s_open_ui") {
        OpenUiWindowPacket p;
        p.windowType = j.value("windowType", "");
        p.shopId = j.value("shopId", 0);
        p.stationType = j.value("stationType", "ANYWHERE");
        p.eventId = j.value("eventId", 0);
        p.speakerName = j.value("speakerName", "");
        p.dialogueText = j.value("dialogueText", "");
        if (j.contains("choiceLabels") && j["choiceLabels"].is_array()) {
            for (const auto& lbl : j["choiceLabels"]) {
                if (lbl.is_string()) p.choiceLabels.push_back(lbl.get<std::string>());
            }
        }
        out = p; return true;
    }
    if (pkt == "s_spell_cooldown") {
        SpellCooldownPacket p;
        p.spellId = j.value("spellId", 0);
        p.durationTicks = j.value("durationTicks", 0);
        out = p; return true;
    }
    if (pkt == "s_play_sound") {
        out = PlaySoundPacket{j.value("soundId", "")}; return true;
    }
    if (pkt == "s_play_music") {
        PlayMusicPacket p;
        p.trackId = j.value("trackId", "");
        p.fadeMs = j.value("fadeMs", 1200);
        p.restoreDefault = j.value("restoreDefault", false);
        out = p; return true;
    }
    if (pkt == "s_play_ambient") {
        PlayAmbientPacket p;
        p.trackId = j.value("trackId", "");
        p.fadeMs = j.value("fadeMs", 1200);
        p.restoreDefault = j.value("restoreDefault", false);
        out = p; return true;
    }
    if (pkt == "s_play_anim") {
        TriggerAnimationPacket p;
        p.mapId = j.value("mapId", 0);
        p.tileX = j.value("tileX", 0);
        p.tileY = j.value("tileY", 0);
        p.animationId = j.value("animationId", 0);
        p.soundId = j.value("soundId", "");
        if (j.contains("casterEntityId") && j["casterEntityId"].is_string()) {
            p.casterEntityId = j["casterEntityId"].get<std::string>();
        }
        out = p; return true;
    }
    if (pkt == "s_boss_telegraph") {
        BossTelegraphPacket p;
        p.mapId = j.value("mapId", 0);
        p.centerX = j.value("centerX", 0);
        p.centerY = j.value("centerY", 0);
        p.radius = j.value("radius", 0);
        p.windUpTicks = j.value("windUpTicks", 0);
        p.label = j.value("label", "");
        out = p; return true;
    }
    if (pkt == "s_skill_fx") {
        SkillEffectPacket p;
        p.mapId = j.value("mapId", 0);
        p.effect = j.value("effect", "");
        p.fromX = j.value("fromX", 0.0f);
        p.fromY = j.value("fromY", 0.0f);
        p.toX = j.value("toX", 0.0f);
        p.toY = j.value("toY", 0.0f);
        p.radius = j.value("radius", 0.0f);
        p.spanTicks = j.value("spanTicks", 10);
        out = p; return true;
    }
    if (pkt == "s_momentum") {
        out = MomentumPacket{j.value("momentum", 0), j.value("empoweredTicks", 0)}; return true;
    }
    if (pkt == "s_orbs") {
        HealthOrbsUpdatedPacket p;
        p.mapId = j.value("mapId", 0);
        if (j.contains("orbs") && j["orbs"].is_array()) {
            for (const auto& jo : j["orbs"]) p.orbs.push_back(parseOrb(jo));
        }
        out = p; return true;
    }
    if (pkt == "s_resource_sync") {
        ResourceNodeUpdatedPacket p;
        if (j.contains("resource") && j["resource"].is_object()) {
            p.resource = parseResource(j["resource"]);
        }
        out = p; return true;
    }
    if (pkt == "s_tip") {
        out = TipPacket{j.value("id", ""), j.value("title", ""), j.value("text", "")}; return true;
    }
    if (pkt == "s_world_objects") {
        WorldObjectsUpdatedPacket p;
        p.mapId = j.value("mapId", 0);
        if (j.contains("upserted") && j["upserted"].is_array()) {
            for (const auto& jw : j["upserted"]) p.upserted.push_back(parseWorldObject(jw));
        }
        if (j.contains("removedIds") && j["removedIds"].is_array()) {
            for (const auto& rid : j["removedIds"]) {
                if (rid.is_string()) p.removedIds.push_back(rid.get<std::string>());
            }
        }
        out = p; return true;
    }
    if (pkt == "s_shop_buyback") {
        ShopBuybackUpdatedPacket p;
        p.shopId = j.value("shopId", 0);
        if (j.contains("entries") && j["entries"].is_array()) {
            for (const auto& je : j["entries"]) {
                ShopBuybackEntry be;
                if (je.contains("stack") && je["stack"].is_object()) {
                    const auto& js = je["stack"];
                    be.stack.itemId = js.value("itemId", 0);
                    be.stack.amount = js.value("amount", 1);
                    be.stack.plus = js.value("plus", 0);
                }
                be.price = je.value("price", 0);
                p.entries.push_back(be);
            }
        }
        out = p; return true;
    }
    if (pkt == "s_admin_map_updated" && j.contains("map")) {
        out = MapDefinitionUpdatedPacket{j["map"]}; return true;
    }
    if (pkt == "s_admin_catalog_updated" && j.contains("catalog")) {
        out = ContentCatalogUpdatedPacket{j["catalog"]}; return true;
    }
    if (pkt == "s_admin_art_updated" && j.contains("manifest") && j.contains("entry")) {
        out = GameArtUpdatedPacket{j["manifest"], j["entry"].value("path", ""), j.value("pngBase64", "")}; return true;
    }
    if (pkt == "s_map_tiles") {
        MapTilesChangedPacket p;
        p.mapId = j.value("mapId", 0);
        if (j.contains("changes") && j["changes"].is_array()) {
            static const char* kLayerKeys[5] = {"GROUND", "MASK_1", "MASK_2", "FRINGE_1", "FRINGE_2"};
            for (const auto& jc : j["changes"]) {
                TileChange tc;
                tc.x = jc.value("x", 0);
                tc.y = jc.value("y", 0);
                if (jc.contains("cell") && jc["cell"].is_object()) {
                    const auto& cell = jc["cell"];
                    const auto blocks = [](const nlohmann::json& attr) {
                        if (!attr.is_object()) return false;
                        const std::string t = attr.value("pkt", attr.value("_type", attr.value("type", "none")));
                        return t == "blocked" || t == "resource_node";
                    };
                    if (cell.contains("attribute")) tc.blocked = blocks(cell["attribute"]);
                    if (cell.contains("extraAttributes") && cell["extraAttributes"].is_array()) {
                        for (const auto& extra : cell["extraAttributes"]) tc.blocked = tc.blocked || blocks(extra);
                    }
                    if (cell.contains("layers") && cell["layers"].is_object()) {
                        const auto& ls = cell["layers"];
                        for (int li = 0; li < 5; ++li) {
                            if (ls.contains(kLayerKeys[li]) && ls[kLayerKeys[li]].is_object()) {
                                const auto& jt = ls[kLayerKeys[li]];
                                const int tid = jt.value("tilesetId", 1);
                                if (tid > 0) {
                                    tc.layers[static_cast<std::size_t>(li)] = TileLayerRef{
                                        tid, jt.value("srcTileX", 0), jt.value("srcTileY", 0)
                                    };
                                }
                            }
                        }
                    }
                }
                p.changes.push_back(std::move(tc));
            }
        }
        out = p; return true;
    }
    if (pkt == "s_quest_guides") {
        QuestGuidesPacket p;
        if (j.contains("guides") && j["guides"].is_array()) {
            for (const auto& jg : j["guides"]) {
                QuestGuide qg;
                qg.questId = jg.value("questId", 0);
                qg.objectiveIndex = jg.value("objectiveIndex", 0);
                qg.mapId = jg.value("mapId", 0);
                qg.tileX = jg.value("tileX", 0);
                qg.tileY = jg.value("tileY", 0);
                qg.targetMapName = jg.value("targetMapName", "");
                qg.viaMapName = jg.value("viaMapName", "");
                qg.kind = jg.value("kind", "OBJECTIVE");
                qg.label = jg.value("label", "");
                p.guides.push_back(std::move(qg));
            }
        }
        if (j.contains("npcMarkers") && j["npcMarkers"].is_object()) {
            for (const auto& [k, v] : j["npcMarkers"].items()) {
                if (v.is_string()) {
                    try {
                        p.npcMarkers[std::stoi(k)] = v.get<std::string>();
                    } catch (...) {}
                }
            }
        }
        out = p; return true;
    }
    if (pkt == "s_world_map") {
        WorldMapDetailPacket p;
        if (j.contains("maps") && j["maps"].is_array()) {
            for (const auto& jm : j["maps"]) {
                const int mid = jm.value("mapId", 0);
                if (mid > 0) p.exploredMapIds.push_back(mid);
            }
        }
        if (j.contains("overview") && j["overview"].is_array()) {
            for (const auto& jo : j["overview"]) {
                WorldMapOverviewEntry oe;
                oe.mapId = jo.value("mapId", 0);
                oe.name = jo.value("name", "");
                oe.gridX = jo.value("gridX", 0);
                oe.gridY = jo.value("gridY", 0);
                oe.minLevel = jo.value("minLevel", 0);
                oe.maxLevel = jo.value("maxLevel", 0);
                if (jo.contains("hubName") && jo["hubName"].is_string()) {
                    oe.hubName = jo["hubName"].get<std::string>();
                }
                p.overview.push_back(std::move(oe));
            }
        }
        out = p; return true;
    }
    if (pkt == "s_explored") {
        ExplorationPacket p;
        if (j.contains("maps") && j["maps"].is_array()) {
            for (const auto& jm : j["maps"]) {
                const int mid = jm.value("mapId", 0);
                if (mid > 0) p.exploredMapIds.push_back(mid);
            }
        }
        out = p; return true;
    }
    if (pkt == "s_explored_map") {
        ExplorationUpdatePacket p;
        if (j.contains("map") && j["map"].is_object()) {
            p.mapId = j["map"].value("mapId", 0);
        }
        out = p; return true;
    }
    if (pkt == "s_skill_cooldown") {
        out = ActionSkillCooldownPacket{j.value("skillId", 0), j.value("durationTicks", 0)}; return true;
    }
    if (pkt == "s_seam_view") {
        SeamViewPacket p;
        if (j.contains("maps") && j["maps"].is_array()) {
            for (const auto& jm : j["maps"]) {
                NeighborMapEntities nme;
                nme.mapId = jm.value("mapId", 0);
                if (jm.contains("npcs") && jm["npcs"].is_array()) {
                    for (const auto& jn : jm["npcs"]) nme.npcs.push_back(parseNpc(jn));
                }
                if (jm.contains("players") && jm["players"].is_array()) {
                    for (const auto& jp : jm["players"]) nme.players.push_back(parsePublicPlayer(jp));
                }
                if (jm.contains("groundItems") && jm["groundItems"].is_array()) {
                    for (const auto& jg : jm["groundItems"]) nme.groundItems.push_back(parseGroundItem(jg));
                }
                if (jm.contains("resources") && jm["resources"].is_array()) {
                    for (const auto& jr : jm["resources"]) nme.resources.push_back(parseResource(jr));
                }
                p.maps.push_back(std::move(nme));
            }
        }
        out = p; return true;
    }
    if (pkt == "s_party_sync") {
        PartyUpdatedPacket p;
        if (j.contains("party") && j["party"].is_object()) {
            const auto& jp = j["party"];
            PartyState ps;
            ps.partyId = jp.value("partyId", "");
            ps.leaderCharacterId = jp.value("leaderCharacterId", "");
            ps.shareXp = jp.value("shareXp", true);
            if (jp.contains("memberCharacterIds") && jp["memberCharacterIds"].is_array()) {
                for (const auto& mid : jp["memberCharacterIds"]) {
                    if (mid.is_string()) ps.memberCharacterIds.push_back(mid.get<std::string>());
                }
            }
            p.party = std::move(ps);
        }
        out = p; return true;
    }
    if (pkt == "s_guild_sync") {
        GuildUpdatedPacket p;
        if (j.contains("guild") && j["guild"].is_object()) {
            const auto& jg = j["guild"];
            GuildSummary gs;
            gs.id = jg.value("id", "");
            gs.name = jg.value("name", "");
            gs.tag = jg.value("tag", "");
            gs.founderCharacterId = jg.value("founderCharacterId", "");
            gs.motd = jg.value("motd", "");
            gs.holdsGuildArea = jg.value("holdsGuildArea", false);
            if (jg.contains("memberRanks") && jg["memberRanks"].is_object()) {
                for (const auto& [cid, r] : jg["memberRanks"].items()) {
                    if (r.is_string()) gs.memberRanks[cid] = r.get<std::string>();
                }
            }
            gs.bankWithdrawRank = jg.value("bankWithdrawRank", "");
            if (jg.contains("bank") && jg["bank"].is_object() &&
                jg["bank"].contains("slots") && jg["bank"]["slots"].is_array()) {
                for (const auto& js : jg["bank"]["slots"]) {
                    if (js.is_object()) {
                        InventorySlot slot;
                        slot.itemId = js.value("itemId", 0);
                        slot.amount = js.value("amount", 1);
                        slot.plus = js.value("plus", 0);
                        gs.bankSlots.push_back(slot);
                    } else {
                        gs.bankSlots.push_back(std::nullopt);
                    }
                }
            }
            if (jg.contains("bankLog") && jg["bankLog"].is_array()) {
                for (const auto& jl : jg["bankLog"]) {
                    if (jl.is_string()) gs.bankLog.push_back(jl.get<std::string>());
                }
            }
            p.guild = std::move(gs);
        }
        out = p; return true;
    }
    if (pkt == "s_guild_roster") {
        GuildRosterPacket p;
        if (j.contains("members") && j["members"].is_array()) {
            for (const auto& jm : j["members"]) {
                GuildMemberEntry gm;
                gm.name = jm.value("name", "");
                gm.rank = jm.value("rank", "MEMBER");
                gm.online = jm.value("online", false);
                gm.level = jm.value("level", 1);
                p.members.push_back(std::move(gm));
            }
        }
        out = p; return true;
    }
    if (pkt == "s_friends") {
        FriendListPacket p;
        if (j.contains("friends") && j["friends"].is_array()) {
            for (const auto& jf : j["friends"]) {
                FriendEntry fe;
                fe.name = jf.value("name", "");
                fe.online = jf.value("online", false);
                fe.level = jf.value("level", 1);
                fe.mapId = jf.value("mapId", 0);
                p.friends.push_back(std::move(fe));
            }
        }
        out = p; return true;
    }
    if (pkt == "s_ignore") {
        IgnoreListPacket p;
        if (j.contains("names") && j["names"].is_array()) {
            for (const auto& jn : j["names"]) {
                if (jn.is_string()) p.names.push_back(jn.get<std::string>());
            }
        }
        out = p; return true;
    }
    if (pkt == "s_mail_inbox") {
        MailInboxPacket p;
        if (j.contains("messages") && j["messages"].is_array()) {
            for (const auto& jm : j["messages"]) {
                MailMessage mm;
                mm.id = jm.value("id", "");
                mm.senderName = jm.value("senderName", "");
                mm.recipientCharacterId = jm.value("recipientCharacterId", "");
                mm.subject = jm.value("subject", "");
                mm.body = jm.value("body", "");
                if (jm.contains("attachedItem") && jm["attachedItem"].is_object()) {
                    const auto& ji = jm["attachedItem"];
                    InventorySlot slot;
                    slot.itemId = ji.value("itemId", 0);
                    slot.amount = ji.value("amount", 1);
                    slot.plus = ji.value("plus", 0);
                    mm.attachedItem = slot;
                }
                mm.read = jm.value("read", false);
                mm.claimed = jm.value("claimed", false);
                mm.sentAtTick = jm.value("sentAtTick", 0LL);
                p.messages.push_back(std::move(mm));
            }
        }
        out = p; return true;
    }
    if (pkt == "s_trade_sync") {
        TradeUpdatedPacket p;
        if (j.contains("session") && j["session"].is_object()) {
            const auto& js = j["session"];
            TradeSessionState ts;
            ts.sessionId = js.value("sessionId", "");
            ts.initiatorId = js.value("initiatorId", "");
            ts.partnerId = js.value("partnerId", "");
            ts.initiatorLocked = js.value("initiatorLocked", false);
            ts.partnerLocked = js.value("partnerLocked", false);
            ts.initiatorConfirmed = js.value("initiatorConfirmed", false);
            ts.partnerConfirmed = js.value("partnerConfirmed", false);
            auto parseOffer = [](const nlohmann::json& arr, std::vector<InventorySlot>& out) {
                if (!arr.is_array()) return;
                for (const auto& ji : arr) {
                    if (ji.is_object()) {
                        out.push_back(InventorySlot{ji.value("itemId", 0), ji.value("amount", 1), ji.value("plus", 0)});
                    }
                }
            };
            if (js.contains("initiatorOffer")) parseOffer(js["initiatorOffer"], ts.initiatorOffer);
            if (js.contains("partnerOffer")) parseOffer(js["partnerOffer"], ts.partnerOffer);
            p.session = std::move(ts);
        }
        out = p; return true;
    }
    if (pkt == "s_market") {
        MarketListingsPacket p;
        if (j.contains("listings") && j["listings"].is_array()) {
            for (const auto& jl : j["listings"]) {
                MarketListing ml;
                ml.id = jl.value("id", "");
                ml.sellerCharacterId = jl.value("sellerCharacterId", "");
                ml.sellerName = jl.value("sellerName", "");
                ml.priceCurrencyAmount = jl.value("priceCurrencyAmount", 0);
                ml.createdAtTick = jl.value("createdAtTick", 0LL);
                if (jl.contains("item") && jl["item"].is_object()) {
                    const auto& ji = jl["item"];
                    ml.item = InventorySlot{ji.value("itemId", 0), ji.value("amount", 1), ji.value("plus", 0)};
                }
                p.listings.push_back(std::move(ml));
            }
        }
        out = p; return true;
    }
    if (pkt == "s_stall_view") {
        StallViewedPacket p;
        if (j.contains("view") && j["view"].is_object()) {
            const auto& jv = j["view"];
            p.view.ownerName = jv.value("ownerName", "");
            p.view.title = jv.value("title", "");
            p.view.own = jv.value("own", false);
            p.view.open = jv.value("open", false);
            if (jv.contains("goods") && jv["goods"].is_array()) {
                for (const auto& jg : jv["goods"]) {
                    StallGood sg;
                    sg.number = jg.value("number", 0);
                    sg.itemId = jg.value("itemId", 0);
                    sg.plus = jg.value("plus", 0);
                    sg.amount = jg.value("amount", 1);
                    sg.unitPrice = jg.value("unitPrice", 0);
                    p.view.goods.push_back(sg);
                }
            }
        }
        out = p; return true;
    }
    if (pkt == "s_text_input") {
        TextInputPromptPacket p;
        p.eventId = j.value("eventId", 0);
        p.prompt = j.value("prompt", "");
        p.isNumeric = j.value("isNumeric", false);
        p.defaultValue = j.value("defaultValue", "");
        p.maxLength = j.value("maxLength", 64);
        out = p; return true;
    }
    if (pkt == "s_plugin_window") {
        PluginWindowPacket p;
        if (j.contains("window") && j["window"].is_object()) {
            const auto& jw = j["window"];
            p.window.id = jw.value("id", "");
            p.window.title = jw.value("title", "");
            p.window.layout = jw.value("layout", "modal");
            p.window.closable = jw.value("closable", true);
            p.window.cardColumns = jw.value("cardColumns", 0);
            if (jw.contains("lines") && jw["lines"].is_array()) {
                for (const auto& jl : jw["lines"]) {
                    if (jl.is_string()) p.window.lines.push_back(jl.get<std::string>());
                }
            }
            if (jw.contains("rows") && jw["rows"].is_array()) {
                for (const auto& jr : jw["rows"]) {
                    PluginWindowRow row;
                    row.label = jr.value("label", "");
                    row.value = jr.value("value", "");
                    row.action = jr.value("action", "");
                    row.iconId = jr.value("iconId", 0);
                    row.spriteId = jr.value("spriteId", 0);
                    row.barValue = jr.value("barValue", -1);
                    row.barMax = jr.value("barMax", 0);
                    row.barColor = jr.value("barColor", "");
                    row.badge = jr.value("badge", "");
                    row.badgeColor = jr.value("badgeColor", "");
                    row.color = jr.value("color", "");
                    p.window.rows.push_back(std::move(row));
                }
            }
            if (jw.contains("buttons") && jw["buttons"].is_array()) {
                for (const auto& jb : jw["buttons"]) {
                    PluginWindowButton btn;
                    btn.id = jb.value("id", "");
                    btn.label = jb.value("label", "");
                    btn.enabled = jb.value("enabled", true);
                    btn.color = jb.value("color", "");
                    btn.iconId = jb.value("iconId", 0);
                    p.window.buttons.push_back(std::move(btn));
                }
            }
            if (jw.contains("inputs") && jw["inputs"].is_array()) {
                for (const auto& ji : jw["inputs"]) {
                    p.window.inputs.push_back(PluginWindowInput{
                        ji.value("id", ""),
                        ji.value("label", ""),
                        ji.value("hint", ""),
                        ji.value("initial", ""),
                        ji.value("maxLength", 100)
                    });
                }
            }
            if (jw.contains("tabs") && jw["tabs"].is_array()) {
                for (const auto& jt : jw["tabs"]) {
                    p.window.tabs.push_back(PluginWindowTab{jt.value("id", ""), jt.value("label", ""), jt.value("active", false)});
                }
            }
            if (jw.contains("bars") && jw["bars"].is_array()) {
                for (const auto& jbr : jw["bars"]) {
                    p.window.bars.push_back(PluginWindowBar{
                        jbr.value("label", ""), jbr.value("value", 0), jbr.value("max", 100),
                        jbr.value("color", ""), jbr.value("text", "")
                    });
                }
            }
            if (jw.contains("cards") && jw["cards"].is_array()) {
                for (const auto& jc : jw["cards"]) {
                    PluginWindowCard card;
                    card.id = jc.value("id", "");
                    card.title = jc.value("title", "");
                    card.subtitle = jc.value("subtitle", "");
                    card.badge = jc.value("badge", "");
                    card.badgeColor = jc.value("badgeColor", "");
                    card.iconId = jc.value("iconId", 0);
                    card.spriteId = jc.value("spriteId", 0);
                    card.barValue = jc.value("barValue", -1);
                    card.barMax = jc.value("barMax", 0);
                    card.barColor = jc.value("barColor", "");
                    card.color = jc.value("color", "");
                    card.action = jc.value("action", "");
                    card.selected = jc.value("selected", false);
                    card.enabled = jc.value("enabled", true);
                    p.window.cards.push_back(std::move(card));
                }
            }
            p.window.canvasWidth = jw.value("canvasWidth", 1000);
            p.window.canvasHeight = jw.value("canvasHeight", 600);
            p.window.backdrop = jw.value("backdrop", "window");
            if (jw.contains("canvasNodes") && jw["canvasNodes"].is_array()) {
                for (const auto& jn : jw["canvasNodes"]) {
                    PluginWindowCanvasNode node;
                    node.id = jn.value("id", "");
                    node.kind = jn.value("kind", "panel");
                    node.x = jn.value("x", 0.0f);
                    node.y = jn.value("y", 0.0f);
                    node.w = jn.value("w", 120.0f);
                    node.h = jn.value("h", 80.0f);
                    node.zIndex = jn.value("zIndex", 0);
                    node.alpha = jn.value("alpha", 1.0f);
                    node.rotationDeg = jn.value("rotationDeg", 0.0f);
                    node.text = jn.value("text", "");
                    node.subtitle = jn.value("subtitle", "");
                    node.color = jn.value("color", "");
                    node.bgColor = jn.value("bgColor", "");
                    node.picture = jn.value("picture", "");
                    node.iconId = jn.value("iconId", 0);
                    node.spriteId = jn.value("spriteId", 0);
                    node.barValue = jn.value("barValue", -1);
                    node.barMax = jn.value("barMax", 0);
                    node.badge = jn.value("badge", "");
                    node.badgeColor = jn.value("badgeColor", "");
                    node.action = jn.value("action", "");
                    node.draggable = jn.value("draggable", false);
                    node.dragGroup = jn.value("dragGroup", "");
                    node.dropTarget = jn.value("dropTarget", false);
                    node.acceptGroup = jn.value("acceptGroup", "");
                    node.dropAction = jn.value("dropAction", "");
                    node.tweenMs = jn.value("tweenMs", 0);
                    node.easing = jn.value("easing", "ease_out");
                    node.hoverScale = jn.value("hoverScale", 1.0f);
                    node.enabled = jn.value("enabled", true);
                    node.selected = jn.value("selected", false);
                    p.window.canvasNodes.push_back(std::move(node));
                }
            }
        }
        out = p; return true;
    }
    if (pkt == "s_plugin_window_close") {
        out = PluginWindowClosePacket{j.value("windowId", "")}; return true;
    }
    if (pkt == "s_show_picture") {
        out = ShowPicturePacket{j.value("pictureId", ""), j.value("title", ""), j.value("durationTicks", 0)}; return true;
    }
    if (pkt == "s_screen_effect") {
        ScreenEffectPacket p;
        p.kind = j.value("kind", "flash");
        p.colorHex = j.value("colorHex", "#ffffff");
        p.alpha = j.value("alpha", 0.6f);
        p.durationTicks = j.value("durationTicks", 20);
        p.intensity = j.value("intensity", 0.5f);
        p.hold = j.value("hold", false);
        out = p; return true;
    }
    if (pkt == "s_camera_cmd") {
        CameraCommandPacket p;
        p.mode = j.value("mode", "follow");
        p.tileX = j.value("tileX", 0.0f);
        p.tileY = j.value("tileY", 0.0f);
        p.targetEntityId = j.value("targetEntityId", "");
        p.zoom = j.value("zoom", 0.0f);
        p.durationTicks = j.value("durationTicks", 0);
        if (j.contains("rail") && j["rail"].is_array()) {
            for (const auto& w : j["rail"]) {
                if (!w.is_object()) continue;
                p.rail.push_back(CameraWaypoint{
                    w.value("tileX", 0.0f),
                    w.value("tileY", 0.0f),
                    w.value("durationTicks", 20),
                    w.value("zoom", 0.0f)
                });
            }
        }
        out = p; return true;
    }
    if (pkt == "s_turn_state") {
        TurnStateUpdatePacket p;
        p.mapId = j.value("mapId", 0);
        p.active = j.value("active", false);
        p.round = j.value("round", 1);
        p.phase = j.value("phase", "");
        p.activeParticipantId = j.value("activeParticipantId", "");
        p.ticksRemaining = j.value("ticksRemaining", 0);
        out = p; return true;
    }
    if (pkt == "s_tile_highlights") {
        TileHighlightsPacket p;
        p.mapId = j.value("mapId", 0);
        p.group = j.value("group", std::string("default"));
        if (j.contains("tiles") && j["tiles"].is_array()) {
            for (const auto& t : j["tiles"]) {
                if (!t.is_object()) continue;
                p.tiles.push_back(TileHighlightDto{
                    t.value("x", 0),
                    t.value("y", 0),
                    t.value("colorHex", std::string("#38bdf8")),
                    t.value("alpha", 0.35f),
                    t.value("label", std::string(""))
                });
            }
        }
        out = p; return true;
    }
    if (pkt == "s_offline_training_report") {
        OfflineTrainingReportPacket p;
        p.minutesTrained = j.value("minutesTrained", 0);
        p.focusKind = j.value("focusKind", "");
        p.focusId = j.value("focusId", "");
        p.focusName = j.value("focusName", "");
        p.hitsAwarded = j.value("hitsAwarded", 0);
        p.startLevel = j.value("startLevel", 0);
        p.endLevel = j.value("endLevel", 0);
        p.remainingFuelSeconds = j.value("remainingFuelSeconds", 0);
        out = p; return true;
    }
    if (pkt == "s_realm_info") {
        RealmInfoPacket p;
        p.gameId = j.value("gameId", "");
        p.gameName = j.value("gameName", "");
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
        out = p; return true;
    }
    if (pkt == "s_plugin_msg") {
        ServerPluginMessagePacket p;
        p.channel = j.value("channel", "");
        if (j.contains("payload") && j["payload"].is_object()) {
            for (const auto& [k, v] : j["payload"].items()) {
                if (v.is_string()) p.payload[k] = v.get<std::string>();
            }
        }
        out = p; return true;
    }
    if (pkt == "s_swarm") {
        SwarmSnapshotPacket p;
        p.mapId = j.value("mapId", 0);
        if (j.contains("entities") && j["entities"].is_array()) {
            p.entities.reserve(j["entities"].size());
            for (const auto& e : j["entities"]) {
                p.entities.push_back(SwarmEntityDto{
                    e.value("id", 0),
                    e.value("kind", std::string("")),
                    e.value("spriteId", 0),
                    e.value("x", 0.0f),
                    e.value("y", 0.0f),
                    e.value("hp", 1),
                    e.value("maxHp", 1),
                    e.value("radiusTiles", 0.35f)
                });
            }
        }
        out = p; return true;
    }
    return false;
}

} // namespace morgana::protocol::inline client_wire::detail
