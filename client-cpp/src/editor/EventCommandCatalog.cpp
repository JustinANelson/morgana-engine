#include "editor/EventEditSession.hpp"

#include <algorithm>
#include <sstream>

namespace morgana::editor {

const std::vector<CommandCatalogEntry>& eventCommandCatalog() {
    static const std::vector<CommandCatalogEntry> kCatalog = {
        {"dialogue",          "Show Dialogue",        "Dialogue & UI"},
        {"message",           "Chat Message",         "Dialogue & UI"},
        {"show_picture",      "Show Picture",         "Dialogue & UI"},
        {"floating_text",     "Floating Text",        "Dialogue & UI"},
        {"text_input",        "Text Input",           "Dialogue & UI"},
        {"play_sound",        "Play Sound",           "Dialogue & UI"},
        {"play_music",        "Play Music",           "Dialogue & UI"},
        {"play_ambient",      "Play Ambient",         "Dialogue & UI"},
        {"play_animation",    "Play Animation",       "Dialogue & UI"},

        {"give_item",         "Give Item",            "Items & Rewards"},
        {"take_item",         "Take Item",            "Items & Rewards"},
        {"give_xp",           "Give XP",              "Items & Rewards"},
        {"teach_spell",       "Teach Spell",          "Items & Rewards"},
        {"damage_player",     "Damage Player",        "Items & Rewards"},
        {"consume_vital",     "Consume Vital",        "Items & Rewards"},

        {"start_quest",       "Start Quest",          "Quests & Services"},
        {"complete_quest",    "Complete Quest",       "Quests & Services"},
        {"open_shop",         "Open Shop",            "Quests & Services"},
        {"open_bank",         "Open Bank",            "Quests & Services"},
        {"open_crafting",     "Open Crafting",        "Quests & Services"},
        {"heal_player",       "Heal Player Full",     "Quests & Services"},
        {"warp_player",       "Warp Player",          "Quests & Services"},
        {"move_npc",          "Move NPC",             "Quests & Services"},
        {"set_tile",          "Set Tile",             "Quests & Services"},
        {"restore_tile",      "Restore Tile",         "Quests & Services"},

        {"set_switch",        "Set Switch",           "State & Flow"},
        {"set_variable",      "Set Variable",         "State & Flow"},
        {"add_variable",      "Add Variable",         "State & Flow"},
        {"if",                "Conditional (If)",     "State & Flow"},
        {"loop",              "Loop",                 "State & Flow"},
        {"break_loop",        "Break Loop",           "State & Flow"},
        {"label",             "Label",                "State & Flow"},
        {"jump_to_label",     "Jump To Label",        "State & Flow"},
        {"wait",              "Wait Ticks",           "State & Flow"},
        {"run_common_event",  "Run Common Event",     "State & Flow"},
        {"stop",              "Stop Event",           "State & Flow"},

        {"upgrade_gear",      "Upgrade Gear",         "Systems & Hooks"},
        {"repair_gear",       "Repair Gear",          "Systems & Hooks"},
        {"respec_attributes", "Respec Attributes",    "Systems & Hooks"},
        {"rebirth",           "Rebirth",              "Systems & Hooks"},
        {"promote",           "Promote",              "Systems & Hooks"},
        {"guild_donate",      "Guild Donate",         "Systems & Hooks"},
        {"guild_contributions","Guild Contributions", "Systems & Hooks"},
        {"arena_queue",       "Arena Queue",          "Systems & Hooks"},
        {"kotlin_hook",       "Kotlin Hook",          "Systems & Hooks"},
    };
    return kCatalog;
}

nlohmann::json makeDefaultCommand(const std::string& pktType) {
    nlohmann::json c = {{"pkt", pktType}};
    if (pktType == "dialogue") {
        c["speakerName"] = "NPC";
        c["text"] = "Hello, traveler.";
        c["portraitId"] = 0;
        c["choices"] = nlohmann::json::array();
    } else if (pktType == "message") {
        c["text"] = "Notice.";
    } else if (pktType == "show_picture") {
        c["pictureId"] = "icon:1";
        c["title"] = "";
        c["durationTicks"] = 0;
    } else if (pktType == "text_input") {
        c["prompt"] = "Enter text:";
        c["variableId"] = "input_text";
        c["scope"] = "PLAYER";
        c["isNumeric"] = false;
        c["defaultValue"] = "";
        c["maxLength"] = 64;
    } else if (pktType == "play_sound") {
        c["soundId"] = "click";
    } else if (pktType == "play_music") {
        c["trackId"] = "town_theme";
        c["fadeMs"] = 1200;
        c["restoreDefault"] = false;
    } else if (pktType == "play_ambient") {
        c["trackId"] = "birdsong";
        c["fadeMs"] = 1200;
        c["restoreDefault"] = false;
    } else if (pktType == "play_animation") {
        c["animationId"] = 1;
    } else if (pktType == "give_item" || pktType == "take_item") {
        c["itemId"] = 1;
        c["amount"] = 1;
    } else if (pktType == "give_xp") {
        c["amount"] = 50;
    } else if (pktType == "teach_spell") {
        c["spellId"] = 1;
    } else if (pktType == "start_quest" || pktType == "complete_quest") {
        c["questId"] = 1;
    } else if (pktType == "open_shop") {
        c["shopId"] = 1;
    } else if (pktType == "open_crafting") {
        c["stationType"] = "ANVIL";
    } else if (pktType == "warp_player") {
        c["mapId"] = 1;
        c["tileX"] = 10;
        c["tileY"] = 10;
    } else if (pktType == "move_npc") {
        c["npcId"] = 1;
        c["direction"] = "DOWN";
        c["steps"] = 1;
        c["faceOnly"] = false;
    } else if (pktType == "set_switch") {
        c["switchId"] = "flag_1";
        c["value"] = true;
        c["scope"] = "PLAYER";
    } else if (pktType == "set_variable") {
        c["variableId"] = "var_1";
        c["value"] = 0;
        c["scope"] = "PLAYER";
    } else if (pktType == "add_variable") {
        c["variableId"] = "var_1";
        c["delta"] = 1;
        c["scope"] = "PLAYER";
    } else if (pktType == "if") {
        c["condition"] = {
            {"type", "SWITCH"},
            {"key", "flag_1"},
            {"targetId", 0},
            {"comparison", "AT_LEAST"},
            {"value", 1},
            {"quest", "COMPLETED"},
            {"scope", "PLAYER"}
        };
        c["then"] = nlohmann::json::array();
        c["otherwise"] = nlohmann::json::array();
        c["extraConditions"] = nlohmann::json::array();
        c["matchMode"] = "ALL";
    } else if (pktType == "loop") {
        c["commands"] = nlohmann::json::array();
    } else if (pktType == "label" || pktType == "jump_to_label") {
        c["name"] = "start";
    } else if (pktType == "wait") {
        c["ticks"] = 20;
    } else if (pktType == "run_common_event") {
        c["commonEventId"] = 1;
    } else if (pktType == "upgrade_gear") {
        c["kind"] = "ADD_SOCKET";
        c["slot"] = "WEAPON";
        c["materialItemId"] = 0;
        c["amount"] = 1;
        c["successPercent"] = 100;
    } else if (pktType == "repair_gear") {
        c["currencyItemId"] = 1;
    } else if (pktType == "respec_attributes") {
        c["currencyItemId"] = 1;
        c["pricePerPoint"] = 0;
    } else if (pktType == "rebirth") {
        c["classId"] = 0;
    } else if (pktType == "guild_donate") {
        c["itemId"] = 0;
        c["amount"] = 0;
    } else if (pktType == "arena_queue") {
        c["action"] = "JOIN";
        c["size"] = 0;
    } else if (pktType == "kotlin_hook") {
        c["hookId"] = "custom_hook";
        c["payload"] = nlohmann::json::object();
    } else if (pktType == "floating_text") {
        c["text"] = "Alert!";
        c["category"] = "INFO";
    } else if (pktType == "damage_player") {
        c["amount"] = 10;
        c["source"] = "Hazard";
    } else if (pktType == "consume_vital") {
        c["vitalId"] = "mp";
        c["amount"] = 10;
    } else if (pktType == "set_tile") {
        c["mapId"] = 0;
        c["x"] = 0;
        c["y"] = 0;
        c["layer"] = "MASK_1";
        c["tilesetId"] = 1;
        c["srcX"] = 0;
        c["srcY"] = 0;
    } else if (pktType == "restore_tile") {
        c["mapId"] = 0;
        c["x"] = 0;
        c["y"] = 0;
    }
    return c;
}

static std::string truncatePreview(const std::string& s, std::size_t maxLen = 42) {
    if (s.size() <= maxLen) return s;
    return s.substr(0, maxLen - 3) + "...";
}

std::string describeCommand(const nlohmann::json& cmd) {
    if (!cmd.is_object()) return "<invalid>";
    const std::string pkt = cmd.contains("pkt") && cmd["pkt"].is_string()
        ? cmd["pkt"].get<std::string>()
        : (cmd.contains("_type") && cmd["_type"].is_string() ? cmd["_type"].get<std::string>() : "unknown");

    std::ostringstream os;
    if (pkt == "dialogue") {
        os << cmd.value("speakerName", "NPC") << ": \"" << truncatePreview(cmd.value("text", ""), 34) << "\"";
        if (cmd.contains("choices") && cmd["choices"].is_array() && !cmd["choices"].empty()) {
            os << " (" << cmd["choices"].size() << " choices)";
        }
    } else if (pkt == "message") {
        os << "\"" << truncatePreview(cmd.value("text", ""), 40) << "\"";
    } else if (pkt == "give_item" || pkt == "take_item") {
        os << "Item #" << cmd.value("itemId", 0) << " x" << cmd.value("amount", 1);
    } else if (pkt == "give_xp") {
        os << "+" << cmd.value("amount", 0) << " XP";
    } else if (pkt == "start_quest" || pkt == "complete_quest") {
        os << "Quest #" << cmd.value("questId", 0);
    } else if (pkt == "warp_player") {
        os << "Map " << cmd.value("mapId", 0) << " (" << cmd.value("tileX", 0) << ", " << cmd.value("tileY", 0) << ")";
    } else if (pkt == "open_shop") {
        os << "Shop #" << cmd.value("shopId", 0);
    } else if (pkt == "open_crafting") {
        os << cmd.value("stationType", "ANVIL");
    } else if (pkt == "set_switch") {
        os << cmd.value("switchId", "") << " = " << (cmd.value("value", true) ? "ON" : "OFF");
    } else if (pkt == "set_variable") {
        os << cmd.value("variableId", "") << " = " << cmd.value("value", 0);
    } else if (pkt == "add_variable") {
        const int d = cmd.value("delta", 0);
        os << cmd.value("variableId", "") << (d >= 0 ? " += " : " -= ") << std::abs(d);
    } else if (pkt == "if") {
        const auto& cond = cmd.contains("condition") && cmd["condition"].is_object() ? cmd["condition"] : nlohmann::json::object();
        const std::string t = cond.value("type", "SWITCH");
        os << t;
        if (t == "SWITCH" || t == "VARIABLE") os << " " << cond.value("key", "");
        else if (t == "HAS_ITEM" || t == "QUEST" || t == "CLASS" || t == "KNOWS_SPELL") os << " #" << cond.value("targetId", 0);
        if (t == "QUEST") os << " " << cond.value("quest", "COMPLETED");
        else if (t != "SWITCH") os << " " << cond.value("comparison", "AT_LEAST") << " " << cond.value("value", 1);
    } else if (pkt == "loop") {
        const std::size_t n = (cmd.contains("commands") && cmd["commands"].is_array()) ? cmd["commands"].size() : 0;
        os << n << " steps";
    } else if (pkt == "label" || pkt == "jump_to_label") {
        os << cmd.value("name", "start");
    } else if (pkt == "wait") {
        os << cmd.value("ticks", 20) << " ticks";
    } else if (pkt == "run_common_event") {
        os << "Common Event #" << cmd.value("commonEventId", 1);
    } else if (pkt == "play_sound") {
        os << cmd.value("soundId", "click");
    } else if (pkt == "play_music" || pkt == "play_ambient") {
        if (cmd.value("restoreDefault", false)) os << "(restore default)";
        else os << cmd.value("trackId", "") << " (" << cmd.value("fadeMs", 1200) << "ms)";
    } else if (pkt == "play_animation") {
        os << "Anim #" << cmd.value("animationId", 1);
    } else if (pkt == "teach_spell") {
        os << "Spell #" << cmd.value("spellId", 1);
    } else if (pkt == "move_npc") {
        os << "NPC #" << cmd.value("npcId", 1) << " " << cmd.value("direction", "DOWN") << " x" << cmd.value("steps", 1);
    } else if (pkt == "kotlin_hook") {
        os << cmd.value("hookId", "");
    } else if (pkt == "floating_text") {
        os << "\"" << truncatePreview(cmd.value("text", ""), 34) << "\"";
    } else if (pkt == "damage_player") {
        os << "-" << cmd.value("amount", 0) << " (" << cmd.value("source", "Hazard") << ")";
    } else if (pkt == "consume_vital") {
        os << "-" << cmd.value("amount", 0) << " " << cmd.value("vitalId", "mp");
    } else if (pkt == "set_tile") {
        os << "(" << cmd.value("x", 0) << "," << cmd.value("y", 0) << ") " << cmd.value("layer", "MASK_1");
    } else if (pkt == "restore_tile") {
        os << "(" << cmd.value("x", 0) << "," << cmd.value("y", 0) << ")";
    } else {
        os << pkt;
    }
    return os.str();
}

} // namespace morgana::editor
