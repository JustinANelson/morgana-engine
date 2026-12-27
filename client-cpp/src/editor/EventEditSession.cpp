#include "editor/EventEditSession.hpp"
#include "world/MapData.hpp"

#include <set>

#include <algorithm>
#include <sstream>

namespace morgana::editor {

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
    savePending = false;
    lastSaveError.clear();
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
    savePending = false;
    lastSaveError.clear();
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
    savePending = false;
    lastSaveError.clear();
    undoStack_.clear();
    redoStack_.clear();
}

void EventEditSession::markSaved() {
    if (draft_.has_value()) {
        saved_ = draft_;
    }
    savePending = false;
    lastSaveError.clear();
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

void validateCmdBranch(const nlohmann::json& cmds, const std::vector<std::string>& labels, const world::ContentCatalog* catalog, const std::string& scope, std::vector<std::string>& out) {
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
                        validateCmdBranch(ch["commands"], labels, catalog, tag + " choice " + std::to_string(ci + 1), out);
                    }
                }
            }
        } else if (pkt == "give_item" || pkt == "take_item") {
            const int id = c.value("itemId", 0);
            if (id <= 0) out.push_back(tag + ": itemId must be > 0.");
            else if (catalog && !catalog->items.empty() && !catalog->items.contains(id)) {
                out.push_back(tag + ": unknown itemId " + std::to_string(id) + ".");
            }
            if (c.value("amount", 0) <= 0) out.push_back(tag + ": amount must be > 0.");
        } else if (pkt == "start_quest" || pkt == "complete_quest") {
            const int id = c.value("questId", 0);
            if (id <= 0) out.push_back(tag + ": questId must be > 0.");
            else if (catalog && !catalog->quests.empty() && !catalog->quests.contains(id)) {
                out.push_back(tag + ": unknown questId " + std::to_string(id) + ".");
            }
        } else if (pkt == "open_shop") {
            const int id = c.value("shopId", 0);
            if (id <= 0) out.push_back(tag + ": shopId must be > 0.");
            else if (catalog && !catalog->shops.empty() && !catalog->shops.contains(id)) {
                out.push_back(tag + ": unknown shopId " + std::to_string(id) + ".");
            }
        } else if (pkt == "warp_player") {
            if (c.value("mapId", 0) <= 0) out.push_back(tag + ": mapId must be > 0.");
        } else if (pkt == "teach_spell") {
            const int id = c.value("spellId", 0);
            if (id <= 0) out.push_back(tag + ": spellId must be > 0.");
            else if (catalog && !catalog->spells.empty() && !catalog->spells.contains(id)) {
                out.push_back(tag + ": unknown spellId " + std::to_string(id) + ".");
            }
        } else if (pkt == "run_common_event") {
            const int id = c.value("commonEventId", 0);
            if (id <= 0) out.push_back(tag + ": commonEventId must be > 0.");
            else if (catalog && !catalog->commonEvents.empty() && !catalog->commonEvents.contains(id)) {
                out.push_back(tag + ": unknown commonEventId " + std::to_string(id) + ".");
            }
        } else if (pkt == "jump_to_label") {
            const std::string target = c.value("name", "");
            if (target.empty() || std::find(labels.begin(), labels.end(), target) == labels.end()) {
                out.push_back(tag + ": jump target label '" + target + "' is not defined.");
            }
        } else if (pkt == "if") {
            if (c.contains("then")) validateCmdBranch(c["then"], labels, catalog, tag + " then", out);
            if (c.contains("otherwise")) validateCmdBranch(c["otherwise"], labels, catalog, tag + " otherwise", out);
        } else if (pkt == "loop" && c.contains("commands")) {
            validateCmdBranch(c["commands"], labels, catalog, tag + " loop", out);
        }
    }
}

} // namespace

std::vector<std::string> EventEditSession::validate(const world::ContentCatalog* catalog) const {
    std::vector<std::string> issues;
    if (!draft_.has_value()) return issues;

    if (isCommonEvent_) {
        const nlohmann::json cmds = draft_->contains("commands") ? (*draft_)["commands"] : nlohmann::json::array();
        if (cmds.empty()) issues.push_back("Common Event has no commands.");
        std::vector<std::string> labels;
        collectLabels(cmds, labels);
        validateCmdBranch(cmds, labels, catalog, "Common", issues);
    } else if (draft_->contains("pages") && (*draft_)["pages"].is_array()) {
        const auto& pages = (*draft_)["pages"];
        for (std::size_t pi = 0; pi < pages.size(); ++pi) {
            const auto& p = pages[pi];
            const nlohmann::json cmds = p.contains("commands") ? p["commands"] : nlohmann::json::array();
            const std::string pScope = "Page " + std::to_string(pi + 1);
            if (cmds.empty()) issues.push_back(pScope + " has no commands.");
            std::vector<std::string> labels;
            collectLabels(cmds, labels);
            validateCmdBranch(cmds, labels, catalog, pScope, issues);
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

namespace {
void collectKeysFromCmds(const nlohmann::json& cmds, std::set<std::string>& switches, std::set<std::string>& vars) {
    if (!cmds.is_array()) return;
    for (const auto& c : cmds) {
        if (!c.is_object()) continue;
        if (c.contains("switchId") && c["switchId"].is_string() && !c["switchId"].get<std::string>().empty()) {
            switches.insert(c["switchId"].get<std::string>());
        }
        if (c.contains("variableId") && c["variableId"].is_string() && !c["variableId"].get<std::string>().empty()) {
            vars.insert(c["variableId"].get<std::string>());
        }
        if (c.contains("condition") && c["condition"].is_object()) {
            const auto& cond = c["condition"];
            const std::string t = cond.value("type", "");
            const std::string key = cond.value("key", "");
            if (!key.empty()) {
                if (t == "SWITCH") switches.insert(key);
                else if (t == "VARIABLE") vars.insert(key);
            }
        }
        if (c.contains("extraConditions") && c["extraConditions"].is_array()) {
            for (const auto& ec : c["extraConditions"]) {
                if (!ec.is_object()) continue;
                const std::string t = ec.value("type", "");
                const std::string key = ec.value("key", "");
                if (!key.empty()) {
                    if (t == "SWITCH") switches.insert(key);
                    else if (t == "VARIABLE") vars.insert(key);
                }
            }
        }
        if (c.contains("then")) collectKeysFromCmds(c["then"], switches, vars);
        if (c.contains("otherwise")) collectKeysFromCmds(c["otherwise"], switches, vars);
        if (c.contains("commands")) collectKeysFromCmds(c["commands"], switches, vars);
        if (c.contains("choices") && c["choices"].is_array()) {
            for (const auto& ch : c["choices"]) {
                if (ch.is_object() && ch.contains("commands")) collectKeysFromCmds(ch["commands"], switches, vars);
            }
        }
    }
}
} // namespace

SwitchVarRegistry collectSwitchesAndVariables(const world::ContentCatalog& catalog) {
    std::set<std::string> sw, va;
    for (const auto& [_, ev] : catalog.events) {
        if (!ev.contains("pages") || !ev["pages"].is_array()) continue;
        for (const auto& p : ev["pages"]) {
            if (!p.is_object()) continue;
            if (p.contains("condition") && p["condition"].is_object()) {
                const auto& c = p["condition"];
                if (c.contains("requiredSwitchId") && c["requiredSwitchId"].is_string() && !c["requiredSwitchId"].get<std::string>().empty()) {
                    sw.insert(c["requiredSwitchId"].get<std::string>());
                }
                if (c.contains("variableId") && c["variableId"].is_string() && !c["variableId"].get<std::string>().empty()) {
                    va.insert(c["variableId"].get<std::string>());
                }
            }
            if (p.contains("commands")) collectKeysFromCmds(p["commands"], sw, va);
        }
    }
    for (const auto& [_, ce] : catalog.commonEvents) {
        if (ce.contains("commands")) collectKeysFromCmds(ce["commands"], sw, va);
    }
    return SwitchVarRegistry{
        std::vector<std::string>(sw.begin(), sw.end()),
        std::vector<std::string>(va.begin(), va.end())
    };
}

} // namespace morgana::editor
