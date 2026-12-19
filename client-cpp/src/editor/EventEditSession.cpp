#include "editor/EventEditSession.hpp"
#include "world/MapData.hpp"

#include <algorithm>
#include <sstream>

namespace morgana::editor {

const std::vector<CommandCatalogEntry>& eventCommandCatalog() {
    static const std::vector<CommandCatalogEntry> kCatalog = {
        {"dialogue",          "Show Dialogue",        "Dialogue & UI"},
        {"message",           "Chat Message",         "Dialogue & UI"},
        {"show_picture",      "Show Picture",         "Dialogue & UI"},
        {"text_input",        "Text Input",           "Dialogue & UI"},
        {"play_sound",        "Play Sound",           "Dialogue & UI"},
        {"play_music",        "Play Music",           "Dialogue & UI"},
        {"play_ambient",      "Play Ambient",         "Dialogue & UI"},
        {"play_animation",    "Play Animation",       "Dialogue & UI"},

        {"give_item",         "Give Item",            "Items & Rewards"},
        {"take_item",         "Take Item",            "Items & Rewards"},
        {"give_xp",           "Give XP",              "Items & Rewards"},
        {"teach_spell",       "Teach Spell",          "Items & Rewards"},

        {"start_quest",       "Start Quest",          "Quests & Services"},
        {"complete_quest",    "Complete Quest",       "Quests & Services"},
        {"open_shop",         "Open Shop",            "Quests & Services"},
        {"open_bank",         "Open Bank",            "Quests & Services"},
        {"open_crafting",     "Open Crafting",        "Quests & Services"},
        {"heal_player",       "Heal Player Full",     "Quests & Services"},
        {"warp_player",       "Warp Player",          "Quests & Services"},
        {"move_npc",          "Move NPC",             "Quests & Services"},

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
    } else {
        os << pkt;
    }
    return os.str();
}

nlohmann::json EventEditSession::makeDefaultPage(int pageIndex) {
    return {
        {"pageIndex", pageIndex},
        {"condition", {
            {"requiredSwitchId", nullptr},
            {"requiredSwitchValue", true},
            {"switchScope", "PLAYER"},
            {"variableId", nullptr},
            {"minVariableValue", 0},
            {"variableScope", "PLAYER"},
            {"requiredQuestId", 0},
            {"requiredQuestStatus", nullptr},
            {"requiredItemId", 0},
            {"minPlayerLevel", 1}
        }},
        {"trigger", "ACTION_INTERACT"},
        {"spriteId", 0},
        {"commands", nlohmann::json::array()}
    };
}

nlohmann::json EventEditSession::makeDefaultEvent(int id, int mapId, int tileX, int tileY) {
    return {
        {"id", id},
        {"name", "Event " + std::to_string(id)},
        {"mapId", mapId},
        {"tileX", tileX},
        {"tileY", tileY},
        {"pages", nlohmann::json::array({makeDefaultPage(0)})},
        {"schemaVersion", 2}
    };
}

nlohmann::json EventEditSession::makeDefaultCommonEvent(int id) {
    return {
        {"id", id},
        {"name", "Common Event " + std::to_string(id)},
        {"description", ""},
        {"commands", nlohmann::json::array()},
        {"trigger", "MANUAL"},
        {"intervalTicks", 200},
        {"schemaVersion", 2}
    };
}

void EventEditSession::loadEvent(const nlohmann::json& ev) {
    isCommonEvent_ = false;
    activePageIndex_ = 0;
    draft_ = world::rewriteCommandDiscriminator(ev, "_type", "pkt");
    if (!draft_->contains("pages") || !(*draft_)["pages"].is_array() || (*draft_)["pages"].empty()) {
        (*draft_)["pages"] = nlohmann::json::array({makeDefaultPage(0)});
    }
    saved_ = draft_;
    undoStack_.clear();
    redoStack_.clear();
}

void EventEditSession::loadCommonEvent(const nlohmann::json& ce) {
    isCommonEvent_ = true;
    activePageIndex_ = 0;
    draft_ = world::rewriteCommandDiscriminator(ce, "_type", "pkt");
    if (!draft_->contains("commands") || !(*draft_)["commands"].is_array()) {
        (*draft_)["commands"] = nlohmann::json::array();
    }
    saved_ = draft_;
    undoStack_.clear();
    redoStack_.clear();
}

void EventEditSession::createNewEvent(int id, int mapId, int tileX, int tileY) {
    loadEvent(makeDefaultEvent(id, mapId, tileX, tileY));
    saved_.reset(); // brand new unsaved draft
}

void EventEditSession::createNewCommonEvent(int id) {
    loadCommonEvent(makeDefaultCommonEvent(id));
    saved_.reset();
}

void EventEditSession::clear() {
    isCommonEvent_ = false;
    activePageIndex_ = 0;
    draft_.reset();
    saved_.reset();
    undoStack_.clear();
    redoStack_.clear();
}

void EventEditSession::markSaved() {
    if (draft_.has_value()) {
        saved_ = draft_;
    }
}

bool EventEditSession::revert() {
    if (!saved_.has_value()) return false;
    pushUndoSnapshot();
    draft_ = saved_;
    clampActivePage();
    return true;
}

bool EventEditSession::isDirty() const {
    if (!draft_.has_value()) return false;
    if (!saved_.has_value()) return true;
    return *draft_ != *saved_;
}

int EventEditSession::draftId() const {
    if (!draft_.has_value() || !draft_->is_object()) return 0;
    return draft_->value("id", 0);
}

void EventEditSession::pushUndoSnapshot() {
    if (!draft_.has_value()) return;
    if (!undoStack_.empty() && undoStack_.back() == *draft_) return;
    undoStack_.push_back(*draft_);
    while (static_cast<int>(undoStack_.size()) > MAX_HISTORY) {
        undoStack_.pop_front();
    }
    redoStack_.clear();
}

bool EventEditSession::undo() {
    if (!draft_.has_value() || undoStack_.empty()) return false;
    redoStack_.push_back(*draft_);
    draft_ = std::move(undoStack_.back());
    undoStack_.pop_back();
    clampActivePage();
    return true;
}

bool EventEditSession::redo() {
    if (!draft_.has_value() || redoStack_.empty()) return false;
    undoStack_.push_back(*draft_);
    draft_ = std::move(redoStack_.back());
    redoStack_.pop_back();
    clampActivePage();
    return true;
}

void EventEditSession::clampActivePage() {
    const int n = pageCount();
    if (n <= 0) {
        activePageIndex_ = 0;
    } else {
        activePageIndex_ = std::clamp(activePageIndex_, 0, n - 1);
    }
}

void EventEditSession::renumberPages() {
    if (isCommonEvent_ || !draft_.has_value()) return;
    if (!draft_->contains("pages") || !(*draft_)["pages"].is_array()) return;
    auto& pages = (*draft_)["pages"];
    for (std::size_t i = 0; i < pages.size(); ++i) {
        if (pages[i].is_object()) pages[i]["pageIndex"] = static_cast<int>(i);
    }
}

void EventEditSession::setActivePageIndex(int idx) {
    activePageIndex_ = idx;
    clampActivePage();
}

int EventEditSession::pageCount() const {
    if (isCommonEvent_ || !draft_.has_value()) return 0;
    if (!draft_->contains("pages") || !(*draft_)["pages"].is_array()) return 0;
    return static_cast<int>((*draft_)["pages"].size());
}

int EventEditSession::addPage() {
    if (isCommonEvent_ || !draft_.has_value()) return -1;
    pushUndoSnapshot();
    if (!draft_->contains("pages") || !(*draft_)["pages"].is_array()) {
        (*draft_)["pages"] = nlohmann::json::array();
    }
    auto& pages = (*draft_)["pages"];
    const int newIdx = static_cast<int>(pages.size());
    pages.push_back(makeDefaultPage(newIdx));
    activePageIndex_ = newIdx;
    return newIdx;
}

int EventEditSession::duplicatePage(int pageIndex) {
    if (isCommonEvent_ || !draft_.has_value()) return -1;
    if (!draft_->contains("pages") || !(*draft_)["pages"].is_array()) return -1;
    auto& pages = (*draft_)["pages"];
    if (pageIndex < 0 || pageIndex >= static_cast<int>(pages.size())) return -1;
    pushUndoSnapshot();
    nlohmann::json copy = pages[static_cast<std::size_t>(pageIndex)];
    const int newIdx = pageIndex + 1;
    pages.insert(pages.begin() + newIdx, std::move(copy));
    renumberPages();
    activePageIndex_ = newIdx;
    return newIdx;
}

bool EventEditSession::removePage(int pageIndex) {
    if (isCommonEvent_ || !draft_.has_value()) return false;
    if (!draft_->contains("pages") || !(*draft_)["pages"].is_array()) return false;
    auto& pages = (*draft_)["pages"];
    if (pages.size() <= 1 || pageIndex < 0 || pageIndex >= static_cast<int>(pages.size())) return false;
    pushUndoSnapshot();
    pages.erase(pages.begin() + pageIndex);
    renumberPages();
    clampActivePage();
    return true;
}

const nlohmann::json* EventEditSession::activeRootCommands() const {
    if (!draft_.has_value() || !draft_->is_object()) return nullptr;
    if (isCommonEvent_) {
        if (!draft_->contains("commands") || !(*draft_)["commands"].is_array()) return nullptr;
        return &(*draft_)["commands"];
    }
    if (!draft_->contains("pages") || !(*draft_)["pages"].is_array()) return nullptr;
    const auto& pages = (*draft_)["pages"];
    if (activePageIndex_ < 0 || activePageIndex_ >= static_cast<int>(pages.size())) return nullptr;
    const auto& page = pages[static_cast<std::size_t>(activePageIndex_)];
    if (!page.is_object() || !page.contains("commands") || !page["commands"].is_array()) return nullptr;
    return &page["commands"];
}

nlohmann::json* EventEditSession::activeRootCommandsMut() {
    if (!draft_.has_value() || !draft_->is_object()) return nullptr;
    if (isCommonEvent_) {
        if (!draft_->contains("commands") || !(*draft_)["commands"].is_array()) {
            (*draft_)["commands"] = nlohmann::json::array();
        }
        return &(*draft_)["commands"];
    }
    if (!draft_->contains("pages") || !(*draft_)["pages"].is_array()) return nullptr;
    auto& pages = (*draft_)["pages"];
    if (activePageIndex_ < 0 || activePageIndex_ >= static_cast<int>(pages.size())) return nullptr;
    auto& page = pages[static_cast<std::size_t>(activePageIndex_)];
    if (!page.is_object()) return nullptr;
    if (!page.contains("commands") || !page["commands"].is_array()) {
        page["commands"] = nlohmann::json::array();
    }
    return &page["commands"];
}

const nlohmann::json* EventEditSession::resolveBranch(const BranchPath& path) const {
    const nlohmann::json* arr = activeRootCommands();
    for (const auto& seg : path) {
        if (!arr || !arr->is_array()) return nullptr;
        if (seg.cmdIndex < 0 || seg.cmdIndex >= static_cast<int>(arr->size())) return nullptr;
        const auto& cmd = (*arr)[static_cast<std::size_t>(seg.cmdIndex)];
        if (!cmd.is_object()) return nullptr;
        if (seg.branchKey == "choices") {
            if (!cmd.contains("choices") || !cmd["choices"].is_array()) return nullptr;
            const auto& choices = cmd["choices"];
            if (seg.choiceIndex < 0 || seg.choiceIndex >= static_cast<int>(choices.size())) return nullptr;
            const auto& ch = choices[static_cast<std::size_t>(seg.choiceIndex)];
            if (!ch.is_object() || !ch.contains("commands") || !ch["commands"].is_array()) return nullptr;
            arr = &ch["commands"];
        } else {
            if (!cmd.contains(seg.branchKey) || !cmd[seg.branchKey].is_array()) return nullptr;
            arr = &cmd[seg.branchKey];
        }
    }
    return arr;
}

nlohmann::json* EventEditSession::resolveBranchMut(const BranchPath& path) {
    nlohmann::json* arr = activeRootCommandsMut();
    for (const auto& seg : path) {
        if (!arr || !arr->is_array()) return nullptr;
        if (seg.cmdIndex < 0 || seg.cmdIndex >= static_cast<int>(arr->size())) return nullptr;
        auto& cmd = (*arr)[static_cast<std::size_t>(seg.cmdIndex)];
        if (!cmd.is_object()) return nullptr;
        if (seg.branchKey == "choices") {
            if (!cmd.contains("choices") || !cmd["choices"].is_array()) return nullptr;
            auto& choices = cmd["choices"];
            if (seg.choiceIndex < 0 || seg.choiceIndex >= static_cast<int>(choices.size())) return nullptr;
            auto& ch = choices[static_cast<std::size_t>(seg.choiceIndex)];
            if (!ch.is_object()) return nullptr;
            if (!ch.contains("commands") || !ch["commands"].is_array()) ch["commands"] = nlohmann::json::array();
            arr = &ch["commands"];
        } else {
            if (!cmd.contains(seg.branchKey) || !cmd[seg.branchKey].is_array()) {
                cmd[seg.branchKey] = nlohmann::json::array();
            }
            arr = &cmd[seg.branchKey];
        }
    }
    return arr;
}

bool EventEditSession::addCommand(const BranchPath& branch, const nlohmann::json& cmd, int insertIndex) {
    if (!resolveBranch(branch)) return false;
    pushUndoSnapshot();
    auto* arr = resolveBranchMut(branch);
    if (!arr) return false;
    if (insertIndex < 0 || insertIndex >= static_cast<int>(arr->size())) {
        arr->push_back(cmd);
    } else {
        arr->insert(arr->begin() + insertIndex, cmd);
    }
    return true;
}

bool EventEditSession::removeCommand(const BranchPath& branch, int index) {
    const auto* arrConst = resolveBranch(branch);
    if (!arrConst || index < 0 || index >= static_cast<int>(arrConst->size())) return false;
    pushUndoSnapshot();
    auto* arr = resolveBranchMut(branch);
    if (!arr) return false;
    arr->erase(arr->begin() + index);
    return true;
}

bool EventEditSession::moveCommand(const BranchPath& branch, int index, int delta) {
    const auto* arrConst = resolveBranch(branch);
    if (!arrConst) return false;
    const int n = static_cast<int>(arrConst->size());
    const int target = index + delta;
    if (index < 0 || index >= n || target < 0 || target >= n || delta == 0) return false;
    pushUndoSnapshot();
    auto* arr = resolveBranchMut(branch);
    if (!arr) return false;
    std::swap((*arr)[static_cast<std::size_t>(index)], (*arr)[static_cast<std::size_t>(target)]);
    return true;
}

bool EventEditSession::duplicateCommand(const BranchPath& branch, int index) {
    const auto* arrConst = resolveBranch(branch);
    if (!arrConst || index < 0 || index >= static_cast<int>(arrConst->size())) return false;
    pushUndoSnapshot();
    auto* arr = resolveBranchMut(branch);
    if (!arr) return false;
    nlohmann::json copy = (*arr)[static_cast<std::size_t>(index)];
    arr->insert(arr->begin() + index + 1, std::move(copy));
    return true;
}

bool EventEditSession::replaceCommand(const BranchPath& branch, int index, const nlohmann::json& updated) {
    const auto* arrConst = resolveBranch(branch);
    if (!arrConst || index < 0 || index >= static_cast<int>(arrConst->size())) return false;
    if ((*arrConst)[static_cast<std::size_t>(index)] == updated) return false;
    pushUndoSnapshot();
    auto* arr = resolveBranchMut(branch);
    if (!arr) return false;
    (*arr)[static_cast<std::size_t>(index)] = updated;
    return true;
}

bool EventEditSession::addDialogueChoice(const BranchPath& branch, int cmdIndex, const std::string& label) {
    const auto* arrConst = resolveBranch(branch);
    if (!arrConst || cmdIndex < 0 || cmdIndex >= static_cast<int>(arrConst->size())) return false;
    const auto& cmdConst = (*arrConst)[static_cast<std::size_t>(cmdIndex)];
    if (!cmdConst.is_object() || cmdConst.value("pkt", "") != "dialogue") return false;
    pushUndoSnapshot();
    auto* arr = resolveBranchMut(branch);
    if (!arr) return false;
    auto& cmd = (*arr)[static_cast<std::size_t>(cmdIndex)];
    if (!cmd.contains("choices") || !cmd["choices"].is_array()) {
        cmd["choices"] = nlohmann::json::array();
    }
    cmd["choices"].push_back({{"label", label}, {"commands", nlohmann::json::array()}});
    return true;
}

bool EventEditSession::removeDialogueChoice(const BranchPath& branch, int cmdIndex, int choiceIndex) {
    const auto* arrConst = resolveBranch(branch);
    if (!arrConst || cmdIndex < 0 || cmdIndex >= static_cast<int>(arrConst->size())) return false;
    const auto& cmdConst = (*arrConst)[static_cast<std::size_t>(cmdIndex)];
    if (!cmdConst.is_object() || !cmdConst.contains("choices") || !cmdConst["choices"].is_array()) return false;
    if (choiceIndex < 0 || choiceIndex >= static_cast<int>(cmdConst["choices"].size())) return false;
    pushUndoSnapshot();
    auto* arr = resolveBranchMut(branch);
    if (!arr) return false;
    auto& choices = (*arr)[static_cast<std::size_t>(cmdIndex)]["choices"];
    choices.erase(choices.begin() + choiceIndex);
    return true;
}

bool EventEditSession::applyTemplate(EventTemplateKind kind, int refId) {
    if (!draft_.has_value()) return false;
    auto* cmdsConst = activeRootCommands();
    if (!cmdsConst) return false;

    pushUndoSnapshot();
    auto* cmds = activeRootCommandsMut();
    if (!cmds) return false;

    const int safeRef = std::max(1, refId);
    nlohmann::json out = nlohmann::json::array();

    switch (kind) {
        case EventTemplateKind::SIMPLE_DIALOGUE: {
            nlohmann::json d = makeDefaultCommand("dialogue");
            d["text"] = "Good day! How can I help?";
            d["choices"] = nlohmann::json::array({
                {{"label", "Tell me about this place."}, {"commands", nlohmann::json::array({
                    {{"pkt", "dialogue"}, {"speakerName", "NPC"}, {"text", "It is a peaceful valley."}, {"portraitId", 0}, {"choices", nlohmann::json::array()}}
                })}},
                {{"label", "Goodbye."}, {"commands", nlohmann::json::array()}}
            });
            out.push_back(std::move(d));
            break;
        }
        case EventTemplateKind::SHOPKEEPER: {
            nlohmann::json d = makeDefaultCommand("dialogue");
            d["speakerName"] = "Merchant";
            d["text"] = "Welcome! Care to browse my wares?";
            d["choices"] = nlohmann::json::array({
                {{"label", "Browse wares"}, {"commands", nlohmann::json::array({
                    {{"pkt", "open_shop"}, {"shopId", safeRef}}
                })}},
                {{"label", "Maybe later"}, {"commands", nlohmann::json::array()}}
            });
            out.push_back(std::move(d));
            break;
        }
        case EventTemplateKind::QUEST_GIVER: {
            nlohmann::json ifReady = makeDefaultCommand("if");
            ifReady["condition"] = {{"type", "QUEST"}, {"targetId", safeRef}, {"quest", "READY_TO_COMPLETE"}};
            ifReady["then"] = nlohmann::json::array({
                {{"pkt", "dialogue"}, {"speakerName", "Quest Giver"}, {"text", "Well done! Here is your reward."}, {"portraitId", 0}, {"choices", nlohmann::json::array()}},
                {{"pkt", "complete_quest"}, {"questId", safeRef}},
                {{"pkt", "stop"}}
            });
            out.push_back(std::move(ifReady));

            nlohmann::json ifProg = makeDefaultCommand("if");
            ifProg["condition"] = {{"type", "QUEST"}, {"targetId", safeRef}, {"quest", "IN_PROGRESS"}};
            ifProg["then"] = nlohmann::json::array({
                {{"pkt", "dialogue"}, {"speakerName", "Quest Giver"}, {"text", "How goes the task?"}, {"portraitId", 0}, {"choices", nlohmann::json::array()}},
                {{"pkt", "stop"}}
            });
            out.push_back(std::move(ifProg));

            nlohmann::json ifNew = makeDefaultCommand("if");
            ifNew["condition"] = {{"type", "QUEST"}, {"targetId", safeRef}, {"quest", "NOT_STARTED"}};
            ifNew["then"] = nlohmann::json::array({
                {{"pkt", "dialogue"}, {"speakerName", "Quest Giver"}, {"text", "Could you lend me a hand?"}, {"portraitId", 0}, {"choices", nlohmann::json::array({
                    {{"label", "I will help."}, {"commands", nlohmann::json::array({
                        {{"pkt", "start_quest"}, {"questId", safeRef}}
                    })}},
                    {{"label", "Not now."}, {"commands", nlohmann::json::array()}}
                })}}
            });
            out.push_back(std::move(ifNew));
            break;
        }
        case EventTemplateKind::HEALER_INN: {
            nlohmann::json d = makeDefaultCommand("dialogue");
            d["speakerName"] = "Innkeeper";
            d["text"] = "You look weary. Would you like to rest?";
            d["choices"] = nlohmann::json::array({
                {{"label", "Rest & Heal"}, {"commands", nlohmann::json::array({
                    {{"pkt", "heal_player"}},
                    {{"pkt", "message"}, {"text", "You feel completely refreshed!"}}
                })}},
                {{"label", "No thanks"}, {"commands", nlohmann::json::array()}}
            });
            out.push_back(std::move(d));
            break;
        }
        case EventTemplateKind::TELEPORTER: {
            nlohmann::json d = makeDefaultCommand("dialogue");
            d["speakerName"] = "Ferryman";
            d["text"] = "Ready to travel to the next area?";
            d["choices"] = nlohmann::json::array({
                {{"label", "Travel"}, {"commands", nlohmann::json::array({
                    {{"pkt", "warp_player"}, {"mapId", safeRef}, {"tileX", 5}, {"tileY", 5}}
                })}},
                {{"label", "Stay here"}, {"commands", nlohmann::json::array()}}
            });
            out.push_back(std::move(d));
            break;
        }
    }

    *cmds = std::move(out);
    return true;
}

namespace {

void collectLabels(const nlohmann::json& cmds, std::vector<std::string>& labels) {
    if (!cmds.is_array()) return;
    for (const auto& c : cmds) {
        if (!c.is_object()) continue;
        const std::string pkt = c.value("pkt", "");
        if (pkt == "label") {
            const std::string nm = c.value("name", "");
            if (!nm.empty()) labels.push_back(nm);
        } else if (pkt == "if") {
            if (c.contains("then")) collectLabels(c["then"], labels);
            if (c.contains("otherwise")) collectLabels(c["otherwise"], labels);
        } else if (pkt == "loop" && c.contains("commands")) {
            collectLabels(c["commands"], labels);
        } else if (pkt == "dialogue" && c.contains("choices") && c["choices"].is_array()) {
            for (const auto& ch : c["choices"]) {
                if (ch.is_object() && ch.contains("commands")) collectLabels(ch["commands"], labels);
            }
        }
    }
}

void validateCmdBranch(const nlohmann::json& cmds, const std::vector<std::string>& labels, const std::string& scope, std::vector<std::string>& out) {
    if (!cmds.is_array()) return;
    for (std::size_t i = 0; i < cmds.size(); ++i) {
        const auto& c = cmds[i];
        if (!c.is_object()) continue;
        const std::string pkt = c.value("pkt", "");
        const std::string tag = scope + " #" + std::to_string(i + 1) + " (" + pkt + ")";

        if (pkt == "dialogue") {
            if (c.value("text", "").empty()) out.push_back(tag + ": dialogue text is empty.");
            if (c.contains("choices") && c["choices"].is_array()) {
                for (std::size_t ci = 0; ci < c["choices"].size(); ++ci) {
                    const auto& ch = c["choices"][ci];
                    if (ch.is_object() && ch.contains("commands")) {
                        validateCmdBranch(ch["commands"], labels, tag + " choice " + std::to_string(ci + 1), out);
                    }
                }
            }
        } else if (pkt == "give_item" || pkt == "take_item") {
            if (c.value("itemId", 0) <= 0) out.push_back(tag + ": itemId must be > 0.");
            if (c.value("amount", 0) <= 0) out.push_back(tag + ": amount must be > 0.");
        } else if (pkt == "start_quest" || pkt == "complete_quest") {
            if (c.value("questId", 0) <= 0) out.push_back(tag + ": questId must be > 0.");
        } else if (pkt == "open_shop") {
            if (c.value("shopId", 0) <= 0) out.push_back(tag + ": shopId must be > 0.");
        } else if (pkt == "warp_player") {
            if (c.value("mapId", 0) <= 0) out.push_back(tag + ": mapId must be > 0.");
        } else if (pkt == "teach_spell") {
            if (c.value("spellId", 0) <= 0) out.push_back(tag + ": spellId must be > 0.");
        } else if (pkt == "jump_to_label") {
            const std::string target = c.value("name", "");
            if (target.empty() || std::find(labels.begin(), labels.end(), target) == labels.end()) {
                out.push_back(tag + ": jump target label '" + target + "' is not defined.");
            }
        } else if (pkt == "if") {
            if (c.contains("then")) validateCmdBranch(c["then"], labels, tag + " then", out);
            if (c.contains("otherwise")) validateCmdBranch(c["otherwise"], labels, tag + " otherwise", out);
        } else if (pkt == "loop" && c.contains("commands")) {
            validateCmdBranch(c["commands"], labels, tag + " loop", out);
        }
    }
}

} // namespace

std::vector<std::string> EventEditSession::validate() const {
    std::vector<std::string> issues;
    if (!draft_.has_value()) return issues;

    if (isCommonEvent_) {
        const nlohmann::json cmds = draft_->contains("commands") ? (*draft_)["commands"] : nlohmann::json::array();
        if (cmds.empty()) issues.push_back("Common Event has no commands.");
        std::vector<std::string> labels;
        collectLabels(cmds, labels);
        validateCmdBranch(cmds, labels, "Common", issues);
    } else if (draft_->contains("pages") && (*draft_)["pages"].is_array()) {
        const auto& pages = (*draft_)["pages"];
        for (std::size_t pi = 0; pi < pages.size(); ++pi) {
            const auto& p = pages[pi];
            const nlohmann::json cmds = p.contains("commands") ? p["commands"] : nlohmann::json::array();
            const std::string pScope = "Page " + std::to_string(pi + 1);
            if (cmds.empty()) issues.push_back(pScope + " has no commands.");
            std::vector<std::string> labels;
            collectLabels(cmds, labels);
            validateCmdBranch(cmds, labels, pScope, issues);
        }
    }
    return issues;
}

nlohmann::json EventEditSession::buildSavePacket() const {
    if (!draft_.has_value()) return nlohmann::json::object();
    if (isCommonEvent_) {
        return {
            {"pkt", "c_admin_save_common_event"},
            {"commonEvent", *draft_}
        };
    }
    return {
        {"pkt", "c_admin_save_event"},
        {"event", *draft_}
    };
}

nlohmann::json EventEditSession::buildTestPacket() const {
    if (!draft_.has_value()) return nlohmann::json::object();
    const auto* cmds = activeRootCommands();
    return {
        {"pkt", "c_admin_test_event"},
        {"eventId", draftId()},
        {"commands", cmds ? *cmds : nlohmann::json::array()}
    };
}

nlohmann::json EventEditSession::toDiskJson() const {
    if (!draft_.has_value()) return nlohmann::json::object();
    return world::rewriteCommandDiscriminator(*draft_, "pkt", "_type");
}

} // namespace morgana::editor
