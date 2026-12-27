#pragma once

#include <deque>
#include <nlohmann/json.hpp>
#include <optional>
#include <string>
#include <vector>

namespace morgana::world { struct ContentCatalog; }

namespace morgana::editor {

struct CommandCatalogEntry {
    const char* pktType;
    const char* label;
    const char* category;
};

/** All built-in Morgana EventCommand types grouped for editor step pickers. */
const std::vector<CommandCatalogEntry>& eventCommandCatalog();

/** Constructs a default EventCommand JSON object using "pkt" as its discriminator. */
nlohmann::json makeDefaultCommand(const std::string& pktType);

/** Human-readable one-line summary of an EventCommand JSON object. */
std::string describeCommand(const nlohmann::json& cmd);

/** All switch and variable names referenced across events and common events. */
struct SwitchVarRegistry {
    std::vector<std::string> switches;
    std::vector<std::string> variables;
};
SwitchVarRegistry collectSwitchesAndVariables(const world::ContentCatalog& catalog);

/**
 * Segment along a nested command branch inside an EventPage or CommonEvent:
 * - branchKey == "then" or "otherwise": Conditional branches
 * - branchKey == "commands": Loop body
 * - branchKey == "choices": ShowDialogue.choices[choiceIndex].commands
 */
struct BranchSegment {
    int cmdIndex = 0;
    std::string branchKey;
    int choiceIndex = -1;
    bool operator==(const BranchSegment&) const = default;
};

using BranchPath = std::vector<BranchSegment>;

enum class EventTemplateKind {
    SIMPLE_DIALOGUE = 0,
    SHOPKEEPER,
    QUEST_GIVER,
    HEALER_INN,
    TELEPORTER
};

/**
 * Pure headless editor session for both Map Events (EventDefinition) and
 * Common Events (CommonEventDefinition). Zero SDL or ImGui dependencies.
 */
class EventEditSession {
public:
    static constexpr int MAX_HISTORY = 50;

    static nlohmann::json makeDefaultPage(int pageIndex = 0);
    static nlohmann::json makeDefaultEvent(int id, int mapId, int tileX, int tileY);
    static nlohmann::json makeDefaultCommonEvent(int id);

    void loadEvent(const nlohmann::json& ev);
    void loadCommonEvent(const nlohmann::json& ce);
    void createNewEvent(int id, int mapId, int tileX, int tileY);
    void createNewCommonEvent(int id);
    void clear();

    void markSaved();
    bool revert();

    bool hasDraft() const { return draft_.has_value(); }
    bool isCommonEvent() const { return isCommonEvent_; }
    bool isDirty() const;
    int draftId() const;
    const nlohmann::json& draft() const { return *draft_; }
    nlohmann::json& draftMut() { return *draft_; }

    void pushUndoSnapshot();
    bool canUndo() const { return !undoStack_.empty(); }
    bool canRedo() const { return !redoStack_.empty(); }
    int undoDepth() const { return static_cast<int>(undoStack_.size()); }
    bool undo();
    bool redo();

    // Map Event page management
    int activePageIndex() const { return activePageIndex_; }
    void setActivePageIndex(int idx);
    int pageCount() const;
    int addPage();
    int duplicatePage(int pageIndex);
    bool removePage(int pageIndex);

    // Path-addressed command tree editing
    const nlohmann::json* resolveBranch(const BranchPath& path) const;
    nlohmann::json* resolveBranchMut(const BranchPath& path);

    bool addCommand(const BranchPath& branch, const nlohmann::json& cmd, int insertIndex = -1);
    bool removeCommand(const BranchPath& branch, int index);
    bool moveCommand(const BranchPath& branch, int index, int delta);
    bool duplicateCommand(const BranchPath& branch, int index);
    bool replaceCommand(const BranchPath& branch, int index, const nlohmann::json& updated);

    bool addDialogueChoice(const BranchPath& branch, int cmdIndex, const std::string& label = "Choice");
    bool removeDialogueChoice(const BranchPath& branch, int cmdIndex, int choiceIndex);

    /** Replaces the active page's commands with a no-code starter template (undoable). */
    bool applyTemplate(EventTemplateKind kind, int refId = 1);

    /** Returns human-readable validation issues (empty when the event is valid). */
    std::vector<std::string> validate(const world::ContentCatalog* catalog = nullptr) const;

    bool savePending = false;
    std::string lastSaveError;

    // Wire & disk serialization
    nlohmann::json buildSavePacket() const;
    nlohmann::json buildTestPacket() const;
    nlohmann::json toDiskJson() const;

private:
    const nlohmann::json* activeRootCommands() const;
    nlohmann::json* activeRootCommandsMut();
    void clampActivePage();
    void renumberPages();

    bool isCommonEvent_ = false;
    int activePageIndex_ = 0;
    std::optional<nlohmann::json> draft_;
    std::optional<nlohmann::json> saved_;
    std::deque<nlohmann::json> undoStack_;
    std::deque<nlohmann::json> redoStack_;
};

} // namespace morgana::editor
