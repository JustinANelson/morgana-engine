#pragma once

#include <deque>
#include <nlohmann/json.hpp>
#include <optional>
#include <string>
#include <vector>

namespace morgana::editor {

enum class ContentKind : int {
    ITEM = 0,
    NPC,
    SPELL,
    QUEST,
    SHOP,
    RECIPE,
    RESOURCE,
    CLASS,
    ANIMATION,
    ACTION_SKILL,
    WEAPON_SET,
    TILESET,
    GAME_RULES,
    MODULES
};

struct ContentKindMeta {
    ContentKind kind;
    const char* displayName;
    const char* folderKey;
    const char* wireKey;
    const char* filePrefix;
    const char* savePacket;
    const char* payloadKey;
    bool isSingleton;
};

const std::vector<ContentKindMeta>& allContentKinds();
const ContentKindMeta& contentKindMeta(ContentKind kind);

enum class FieldType {
    STRING,
    MULTILINE,
    INT,
    FLOAT,
    BOOL,
    ENUM
};

struct FieldSpec {
    const char* key;
    const char* label;
    FieldType type;
    std::vector<const char*> enumOptions;
    int defaultInt = 0;
    float defaultFloat = 0.0f;
    bool defaultBool = false;
    const char* defaultStr = "";
};

const std::vector<FieldSpec>& fieldsForKind(ContentKind kind);
const std::vector<const char*>& builtinModuleKeys();

/**
 * Pure headless schema-driven editing session for all Morgana Engine content
 * definitions, game rules, and optional server modules. Zero SDL/ImGui dependencies.
 */
class ContentFormSession {
public:
    static constexpr int MAX_HISTORY = 50;

    static nlohmann::json makeDefaultDocument(ContentKind kind, int id);

    void load(ContentKind kind, const nlohmann::json& doc);
    void createNew(ContentKind kind, int id);
    void loadModules(const std::vector<std::string>& disabledModules);
    void clear();

    void markSaved();
    bool revert();

    bool hasDraft() const { return draft_.has_value(); }
    ContentKind kind() const { return kind_; }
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

    bool setField(const std::string& key, const nlohmann::json& value);

    // Module toggles (for ContentKind::MODULES)
    bool isModuleDisabled(const std::string& moduleKey) const;
    bool setModuleDisabled(const std::string& moduleKey, bool disabled);

    bool savePending = false;
    std::string lastSaveError;

    nlohmann::json buildSavePacket() const;
    nlohmann::json toDiskJson() const;
    std::string formatDiskPath(const std::string& gameDir) const;

private:
    ContentKind kind_ = ContentKind::ITEM;
    std::optional<nlohmann::json> draft_;
    std::optional<nlohmann::json> saved_;
    std::deque<nlohmann::json> undoStack_;
    std::deque<nlohmann::json> redoStack_;
};

} // namespace morgana::editor
