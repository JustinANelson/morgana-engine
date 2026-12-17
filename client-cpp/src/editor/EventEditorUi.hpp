#pragma once

#include "editor/EventEditSession.hpp"
#include "world/MapData.hpp"

#include <string>

namespace morgana::editor {

struct EventEditorActions {
    bool saveServer = false;
    bool saveLocal = false;
    bool testRun = false;
    bool revert = false;
    int selectEventId = 0;
    int selectCommonEventId = 0;
    bool createEventAtMap = false;
    bool createCommonEvent = false;
};

/**
 * Dear ImGui Event & Common Event Editor window.
 * Must be called inside an active ImGui frame (between ImGui::NewFrame and ImGui::Render).
 */
class EventEditorUi {
public:
    EventEditorActions render(
        bool* pOpen,
        EventEditSession& session,
        const world::ContentCatalog& catalog,
        int currentMapId,
        bool online
    );

    void clearSelection();

private:
    void renderCommandBranch(
        EventEditSession& session,
        const BranchPath& path,
        const char* branchId,
        int depth
    );
    void renderSelectedCommandInspector(
        EventEditSession& session,
        const world::ContentCatalog& catalog
    );

    bool currentMapOnly_ = true;
    std::string filterText_;

    bool hasSelection_ = false;
    BranchPath selectedBranch_;
    int selectedIndex_ = -1;
    int addStepCatalogIdx_ = 0;
    int templateIdx_ = 0;
    int templateRefId_ = 1;

    // Raw JSON editor buffer synced when selection changes
    std::string rawJsonBuf_;
    std::string rawJsonError_;
    BranchPath rawJsonBranch_;
    int rawJsonIndex_ = -1;
};

} // namespace morgana::editor
