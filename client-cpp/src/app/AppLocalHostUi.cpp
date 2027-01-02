#include "app/TickFrame.hpp"

#include <chrono>

namespace {

std::int64_t currentEpochMillis() {
    const auto now = std::chrono::system_clock::now().time_since_epoch();
    return std::chrono::duration_cast<std::chrono::milliseconds>(now).count();
}

std::vector<const host::LocalWorldEntry*> templateEntriesOf(const std::vector<host::LocalWorldEntry>& all) {
    std::vector<const host::LocalWorldEntry*> out;
    for (const auto& e : all) {
        if (e.kind == host::LocalEntryKind::GAME_TEMPLATE) out.push_back(&e);
    }
    return out;
}

std::string clipUiLabel(const std::string& raw, std::size_t maxChars) {
    if (raw.size() <= maxChars) return raw;
    if (maxChars <= 3) return raw.substr(0, maxChars);
    return raw.substr(0, maxChars - 3) + "...";
}

struct LocalTabLayout {
    SDL_FRect statusStrip{};
    SDL_FRect listPane{};
    SDL_FRect detailPane{};
    SDL_FRect hostPlayBtn{};
    SDL_FRect stopBtn{};
    SDL_FRect newWorldBtn{};
    SDL_FRect deleteBtn{};
    SDL_FRect nameBox{};
    SDL_FRect tplPrevBtn{};
    SDL_FRect tplNextBtn{};
    SDL_FRect genrePrevBtn{};
    SDL_FRect genreNextBtn{};
    SDL_FRect openFolderBtn{};
    SDL_FRect createPlayBtn{};
    SDL_FRect cancelCreateBtn{};
    int visibleRows = 0;
    float rowH = 44.0f;
};

LocalTabLayout computeLocalTabLayout(const TickFrame& tf) {
    LocalTabLayout L;
    const float pad = 16.0f;
    const float top = tf.loginY + 76.0f;
    const float innerW = tf.loginW - pad * 2.0f;
    const float bottom = tf.loginY + tf.loginH - 34.0f;

    L.statusStrip = SDL_FRect{tf.loginX + pad, top, innerW, 28.0f};
    const float bodyTop = L.statusStrip.y + L.statusStrip.h + 10.0f;
    const float bodyH = std::max(120.0f, bottom - bodyTop);
    const float leftW = std::clamp(innerW * 0.44f, 190.0f, 270.0f);

    L.listPane = SDL_FRect{tf.loginX + pad, bodyTop, leftW, bodyH - 38.0f};
    L.newWorldBtn = SDL_FRect{L.listPane.x, L.listPane.y + L.listPane.h + 8.0f, L.listPane.w, 30.0f};
    L.detailPane = SDL_FRect{L.listPane.x + leftW + 12.0f, bodyTop, innerW - leftW - 12.0f, bodyH};
    L.visibleRows = std::max(1, static_cast<int>((L.listPane.h - 8.0f) / L.rowH));

    const float dx = L.detailPane.x + 12.0f;
    const float dw = std::max(120.0f, L.detailPane.w - 24.0f);
    const float btnY = L.detailPane.y + L.detailPane.h - 46.0f;
    L.hostPlayBtn = SDL_FRect{dx, btnY, dw, 34.0f};
    L.stopBtn = SDL_FRect{dx, btnY - 38.0f, std::max(90.0f, dw * 0.48f - 4.0f), 30.0f};
    L.deleteBtn = SDL_FRect{dx + dw * 0.52f, btnY - 38.0f, std::max(90.0f, dw * 0.48f), 30.0f};

    L.nameBox = SDL_FRect{dx, L.detailPane.y + 56.0f, dw, 30.0f};
    const float tplY = L.detailPane.y + 114.0f;
    L.tplPrevBtn = SDL_FRect{dx, tplY, 30.0f, 28.0f};
    L.tplNextBtn = SDL_FRect{dx + dw - 30.0f, tplY, 30.0f, 28.0f};
    const float genY = tplY + 52.0f;
    L.genrePrevBtn = SDL_FRect{dx, genY, 30.0f, 28.0f};
    L.genreNextBtn = SDL_FRect{dx + dw - 30.0f, genY, 30.0f, 28.0f};
    L.openFolderBtn = SDL_FRect{dx, btnY - 72.0f, dw, 28.0f};
    L.createPlayBtn = SDL_FRect{dx, btnY, std::max(90.0f, dw * 0.62f - 4.0f), 34.0f};
    L.cancelCreateBtn = SDL_FRect{dx + dw * 0.62f + 4.0f, btnY, std::max(60.0f, dw * 0.38f - 4.0f), 34.0f};
    return L;
}

} // namespace

void AppContext::refreshLocalWorlds() {
    if (localHostUi.workspaceRoot.empty()) {
        std::filesystem::path startDir;
        if (const char* base = SDL_GetBasePath()) {
            startDir = std::filesystem::path(base);
        }
        localHostUi.workspaceRoot = host::detectWorkspaceRoot(startDir);
    }
    const std::string prevId =
        (localHostUi.selectedIdx >= 0 && localHostUi.selectedIdx < static_cast<int>(localHostUi.entries.size()))
            ? localHostUi.entries[static_cast<std::size_t>(localHostUi.selectedIdx)].id
            : std::string{};
    localHostUi.entries = host::scanLocalWorlds(localHostUi.workspaceRoot);
    if (localHostUi.entries.empty()) {
        localHostUi.selectedIdx = 0;
        localHostUi.scrollOffset = 0;
        return;
    }
    int found = 0;
    for (int i = 0; i < static_cast<int>(localHostUi.entries.size()); ++i) {
        if (localHostUi.entries[static_cast<std::size_t>(i)].id == prevId) {
            found = i;
            break;
        }
    }
    localHostUi.selectedIdx = std::clamp(found, 0, static_cast<int>(localHostUi.entries.size()) - 1);
    const auto tpls = templateEntriesOf(localHostUi.entries);
    if (tpls.empty()) localHostUi.templateIdx = 0;
    else localHostUi.templateIdx = std::clamp(localHostUi.templateIdx, 0, static_cast<int>(tpls.size()) - 1);
}

void AppContext::hostAndPlayEntry(const host::LocalWorldEntry& entry) {
    if (!host::LocalServerHost::isSupported()) {
        statusBanner = tr("Local hosting is only supported on desktop builds.");
        return;
    }
    std::error_code ec;
    if (!entry.dataDir.empty()) {
        std::filesystem::create_directories(entry.dataDir, ec);
    }
    std::filesystem::path clientExeDir;
    if (const char* base = SDL_GetBasePath()) {
        clientExeDir = std::filesystem::path(base);
    }
    const auto plan = host::resolveServerLaunchPlan(
        localHostUi.workspaceRoot,
        entry,
        localHostUi.tcpPort,
        localHostUi.wsPort,
#ifdef _WIN32
        true,
#else
        false,
#endif
        clientExeDir
    );
    if (!plan.valid) {
        localHostUi.pendingAutoConnect = false;
        statusBanner = plan.error;
        clientLog.error("Local host launch plan failed: " + plan.error);
        return;
    }
    if (!localHost.start(plan, entry.name, entry.id, SDL_GetTicks())) {
        localHostUi.pendingAutoConnect = false;
        statusBanner = localHost.lastError();
        clientLog.error("Local host failed to start: " + statusBanner);
        return;
    }
    localHostUi.pendingAutoConnect = true;
    localHostUi.confirmDeleteId.clear();
    statusBanner = trf("Starting local server for {name}...", {{"name", entry.name}});
    clientLog.info("Starting local server for " + entry.name + " on ws://127.0.0.1:" + std::to_string(plan.wsPort));
}

void AppContext::hostAndPlaySpec(const std::string& spec) {
    if (!host::LocalServerHost::isSupported() || spec.empty()) return;
    refreshLocalWorlds();
    for (int i = 0; i < static_cast<int>(localHostUi.entries.size()); ++i) {
        const auto& e = localHostUi.entries[static_cast<std::size_t>(i)];
        if (e.id == spec || e.name == spec) {
            localHostUi.selectedIdx = i;
            localHostUi.loginTab = 1;
            hostAndPlayEntry(e);
            return;
        }
    }
    std::error_code ec;
    std::filesystem::path p(spec);
    if (!p.is_absolute()) p = localHostUi.workspaceRoot / p;
    if (std::filesystem::is_regular_file(p / "game.json", ec)) {
        host::LocalWorldEntry entry;
        entry.id = p.filename().string();
        entry.name = entry.id;
        entry.origin = "game:" + entry.id;
        entry.kind = host::LocalEntryKind::GAME_TEMPLATE;
        entry.gameDir = p;
        entry.dataDir = localHostUi.workspaceRoot / "worlds" / ("local-" + host::slugifyWorldName(entry.id));
        localHostUi.loginTab = 1;
        hostAndPlayEntry(entry);
        return;
    }
    if (std::filesystem::is_directory(p, ec)) {
        host::LocalWorldEntry entry;
        entry.id = p.filename().string();
        entry.name = entry.id;
        entry.origin = "server-data";
        entry.kind = host::LocalEntryKind::SAVED_WORLD;
        entry.dataDir = p;
        localHostUi.loginTab = 1;
        hostAndPlayEntry(entry);
        return;
    }
    screen = ClientScreen::LOGIN;
    localHostUi.loginTab = 1;
    statusBanner = trf("Local world or game not found: {spec}", {{"spec", spec}});
}

void AppContext::tickLocalHost(std::uint64_t nowMs) {
    if (!host::LocalServerHost::isSupported()) return;
    const auto prevState = localHost.state();
    localHost.poll(nowMs);
    const auto curState = localHost.state();
    if (curState == host::HostState::READY && localHostUi.pendingAutoConnect) {
        localHostUi.pendingAutoConnect = false;
        for (const auto& e : localHostUi.entries) {
            if (e.id == localHost.worldId()) {
                host::touchWorldLastPlayed(e.dataDir, currentEpochMillis());
                break;
            }
        }
        loginServer = "127.0.0.1:" + std::to_string(localHost.wsPort());
        loginTls = false;
        if (trimCopy(loginUser).empty()) loginUser = tr("Admin");
        savePersistedSettings();
        connectOnline(loginServer, false, loginUser, loginPass);
    } else if (curState == host::HostState::FAILED && prevState != host::HostState::FAILED) {
        localHostUi.pendingAutoConnect = false;
        statusBanner = localHost.lastError();
        clientLog.error("Local server error: " + statusBanner);
    }
}

void AppContext::renderLocalWorldsTab(TickFrame& tf) {
    const LocalTabLayout L = computeLocalTabLayout(tf);
    const auto hState = localHost.state();
    const bool hostingActive = (hState == host::HostState::STARTING || hState == host::HostState::READY);

    // Status strip
    if (hState == host::HostState::READY) {
        drawPanel(renderer, L.statusStrip, 22, 62, 46, 240);
        SDL_SetRenderDrawColor(renderer, 165, 248, 196, 255);
        drawScaledDebugText(
            renderer, L.statusStrip.x + 10.0f, L.statusStrip.y + 8.0f, 1.0f,
            trf("Hosting {name} on 127.0.0.1:{port}", {
                {"name", localHost.worldName()},
                {"port", std::to_string(localHost.wsPort())}
            })
        );
    } else if (hState == host::HostState::STARTING) {
        drawPanel(renderer, L.statusStrip, 66, 56, 24, 240);
        SDL_SetRenderDrawColor(renderer, 255, 232, 164, 255);
        drawScaledDebugText(
            renderer, L.statusStrip.x + 10.0f, L.statusStrip.y + 8.0f, 1.0f,
            trf("Starting {name}...", {{"name", localHost.worldName()}})
        );
    } else {
        drawPanel(renderer, L.statusStrip, 16, 22, 34, 240);
        SDL_SetRenderDrawColor(renderer, 165, 185, 215, 255);
        drawScaledDebugText(renderer, L.statusStrip.x + 10.0f, L.statusStrip.y + 8.0f, 1.0f, tr("Not hosting a local world"));
    }

    // Left list pane
    drawPanel(renderer, L.listPane, 14, 18, 28, 235);
    if (localHostUi.entries.empty()) {
        SDL_SetRenderDrawColor(renderer, 155, 175, 205, 255);
        drawScaledDebugText(renderer, L.listPane.x + 10.0f, L.listPane.y + 14.0f, 1.0f, tr("No local worlds found."));
    } else {
        const int total = static_cast<int>(localHostUi.entries.size());
        const int maxScroll = std::max(0, total - L.visibleRows);
        localHostUi.scrollOffset = std::clamp(localHostUi.scrollOffset, 0, maxScroll);
        for (int r = 0; r < L.visibleRows; ++r) {
            const int idx = localHostUi.scrollOffset + r;
            if (idx >= total) break;
            const auto& e = localHostUi.entries[static_cast<std::size_t>(idx)];
            const bool sel = (!localHostUi.creatingWorld && idx == localHostUi.selectedIdx);
            SDL_FRect rowRect{L.listPane.x + 4.0f, L.listPane.y + 4.0f + r * L.rowH, L.listPane.w - 8.0f, L.rowH - 4.0f};
            drawPanel(renderer, rowRect, sel ? 46 : 24, sel ? 68 : 30, sel ? 104 : 44, 240);
            SDL_SetRenderDrawColor(renderer, 240, 246, 255, 255);
            drawScaledDebugText(renderer, rowRect.x + 8.0f, rowRect.y + 6.0f, 1.0f, clipUiLabel(e.name, 22));
            const std::string kindLbl = (e.kind == host::LocalEntryKind::GAME_TEMPLATE) ? tr("Template") : tr("Saved");
            SDL_SetRenderDrawColor(renderer, e.kind == host::LocalEntryKind::GAME_TEMPLATE ? 132 : 148, 206, 248, 255);
            drawScaledDebugText(
                renderer, rowRect.x + 8.0f, rowRect.y + 22.0f, 0.9f,
                trf("{kind} - {maps} maps", {{"kind", kindLbl}, {"maps", std::to_string(e.mapCount)}})
            );
        }
    }

    // + New World button
    drawPanel(renderer, L.newWorldBtn, localHostUi.creatingWorld ? 62 : 42, localHostUi.creatingWorld ? 82 : 62, localHostUi.creatingWorld ? 120 : 94, 245);
    SDL_SetRenderDrawColor(renderer, 236, 244, 255, 255);
    const std::string newLbl = localHostUi.creatingWorld ? tr("Cancel") : tr("+ New World");
    drawScaledDebugText(renderer, L.newWorldBtn.x + (L.newWorldBtn.w - measureUiText(newLbl)) * 0.5f, L.newWorldBtn.y + 8.0f, 1.0f, newLbl);

    // Right details / create pane
    drawPanel(renderer, L.detailPane, 14, 18, 28, 235);
    const float dx = L.detailPane.x + 12.0f;

    if (localHostUi.creatingWorld) {
        SDL_SetRenderDrawColor(renderer, 242, 248, 255, 255);
        drawScaledDebugText(renderer, dx, L.detailPane.y + 12.0f, 1.1f, tr("Create New World"));
        SDL_SetRenderDrawColor(renderer, 175, 195, 225, 255);
        drawScaledDebugText(renderer, dx, L.nameBox.y - 16.0f, 1.0f, tr("World Name"));
        if (localHostUi.nameFocused) {
            drawPanel(renderer, SDL_FRect{L.nameBox.x - 2.0f, L.nameBox.y - 2.0f, L.nameBox.w + 4.0f, L.nameBox.h + 4.0f}, 90, 140, 220, 255);
        }
        drawPanel(renderer, L.nameBox, 10, 14, 22, 255);
        const bool caretOn = localHostUi.nameFocused && ((SDL_GetTicks() / 500) % 2 == 0);
        if (localHostUi.newWorldName.empty() && !localHostUi.nameFocused) {
            SDL_SetRenderDrawColor(renderer, 130, 145, 170, 255);
            drawScaledDebugText(renderer, L.nameBox.x + 8.0f, L.nameBox.y + 9.0f, 1.0f, tr("My Realm"));
        } else {
            SDL_SetRenderDrawColor(renderer, 245, 248, 255, 255);
            drawScaledDebugText(renderer, L.nameBox.x + 8.0f, L.nameBox.y + 9.0f, 1.0f, localHostUi.newWorldName + (caretOn ? "_" : ""));
        }

        SDL_SetRenderDrawColor(renderer, 175, 195, 225, 255);
        drawScaledDebugText(renderer, dx, L.tplPrevBtn.y - 16.0f, 1.0f, tr("Template"));
        const auto tpls = templateEntriesOf(localHostUi.entries);
        const std::string tplName = tpls.empty()
            ? tr("None")
            : clipUiLabel(tpls[static_cast<std::size_t>(std::clamp(localHostUi.templateIdx, 0, static_cast<int>(tpls.size()) - 1))]->name, 22);
        drawPanel(renderer, L.tplPrevBtn, 36, 52, 82, 240);
        drawPanel(renderer, L.tplNextBtn, 36, 52, 82, 240);
        SDL_SetRenderDrawColor(renderer, 240, 246, 255, 255);
        drawScaledDebugText(renderer, L.tplPrevBtn.x + 10.0f, L.tplPrevBtn.y + 7.0f, 1.0f, "<");
        drawScaledDebugText(renderer, L.tplNextBtn.x + 10.0f, L.tplNextBtn.y + 7.0f, 1.0f, ">");
        const float midW = L.tplNextBtn.x - (L.tplPrevBtn.x + L.tplPrevBtn.w);
        drawScaledDebugText(renderer, L.tplPrevBtn.x + L.tplPrevBtn.w + (midW - measureUiText(tplName)) * 0.5f, L.tplPrevBtn.y + 7.0f, 1.0f, tplName);

        SDL_SetRenderDrawColor(renderer, 175, 195, 225, 255);
        drawScaledDebugText(renderer, dx, L.genrePrevBtn.y - 16.0f, 1.0f, tr("Genre Preset"));
        const std::string genreLabels[6] = {tr("All Systems"), tr("Online RPG"), tr("Roguelike"), tr("Farming"), tr("Action"), tr("Role-play")};
        const std::string genLbl = genreLabels[std::clamp(localHostUi.genreIdx, 0, 5)];
        drawPanel(renderer, L.genrePrevBtn, 36, 52, 82, 240);
        drawPanel(renderer, L.genreNextBtn, 36, 52, 82, 240);
        SDL_SetRenderDrawColor(renderer, 240, 246, 255, 255);
        drawScaledDebugText(renderer, L.genrePrevBtn.x + 10.0f, L.genrePrevBtn.y + 7.0f, 1.0f, "<");
        drawScaledDebugText(renderer, L.genreNextBtn.x + 10.0f, L.genreNextBtn.y + 7.0f, 1.0f, ">");
        drawScaledDebugText(renderer, L.genrePrevBtn.x + L.genrePrevBtn.w + (midW - measureUiText(genLbl)) * 0.5f, L.genrePrevBtn.y + 7.0f, 1.0f, genLbl);

        drawPanel(renderer, L.createPlayBtn, 40, 118, 76, 245);
        SDL_SetRenderDrawColor(renderer, 240, 255, 245, 255);
        const std::string cpLbl = tr("Create & Play");
        drawScaledDebugText(renderer, L.createPlayBtn.x + (L.createPlayBtn.w - measureUiText(cpLbl)) * 0.5f, L.createPlayBtn.y + 10.0f, 1.0f, cpLbl);

        drawPanel(renderer, L.cancelCreateBtn, 48, 56, 74, 245);
        SDL_SetRenderDrawColor(renderer, 232, 240, 252, 255);
        const std::string ccLbl = tr("Cancel");
        drawScaledDebugText(renderer, L.cancelCreateBtn.x + (L.cancelCreateBtn.w - measureUiText(ccLbl)) * 0.5f, L.cancelCreateBtn.y + 10.0f, 1.0f, ccLbl);
    } else if (!localHostUi.entries.empty()) {
        const auto& e = localHostUi.entries[static_cast<std::size_t>(std::clamp(localHostUi.selectedIdx, 0, static_cast<int>(localHostUi.entries.size()) - 1))];
        SDL_SetRenderDrawColor(renderer, 246, 250, 255, 255);
        drawScaledDebugText(renderer, dx, L.detailPane.y + 14.0f, 1.25f, clipUiLabel(e.name, 26));
        SDL_SetRenderDrawColor(renderer, 162, 190, 224, 255);
        drawScaledDebugText(renderer, dx, L.detailPane.y + 42.0f, 1.0f, trf("Origin: {origin}", {{"origin", e.origin}}));
        drawScaledDebugText(renderer, dx, L.detailPane.y + 62.0f, 1.0f, trf("Maps: {count}", {{"count", std::to_string(e.mapCount)}}));
        SDL_SetRenderDrawColor(renderer, 142, 162, 190, 255);
        drawScaledDebugText(renderer, dx, L.detailPane.y + 84.0f, 0.9f, trf("Folder: {path}", {{"path", clipUiLabel(e.dataDir.filename().string(), 26)}}));
        if (!e.description.empty()) {
            SDL_SetRenderDrawColor(renderer, 190, 206, 228, 255);
            drawScaledDebugText(renderer, dx, L.detailPane.y + 112.0f, 0.95f, clipUiLabel(e.description, 38));
        }

        if (hostingActive) {
            drawPanel(renderer, L.stopBtn, 118, 48, 48, 245);
            SDL_SetRenderDrawColor(renderer, 255, 232, 232, 255);
            const std::string stopLbl = tr("Stop Server");
            drawScaledDebugText(renderer, L.stopBtn.x + (L.stopBtn.w - measureUiText(stopLbl)) * 0.5f, L.stopBtn.y + 8.0f, 1.0f, stopLbl);
        }

        drawPanel(renderer, L.openFolderBtn, 36, 48, 74, 245);
        SDL_SetRenderDrawColor(renderer, 224, 236, 252, 255);
        const std::string foldLbl = tr("Open Folder");
        drawScaledDebugText(renderer, L.openFolderBtn.x + (L.openFolderBtn.w - measureUiText(foldLbl)) * 0.5f, L.openFolderBtn.y + 7.0f, 1.0f, foldLbl);

        if (e.kind == host::LocalEntryKind::SAVED_WORLD && !e.isDefault) {
            const bool confirming = (localHostUi.confirmDeleteId == e.id);
            drawPanel(renderer, L.deleteBtn, confirming ? 178 : 88, confirming ? 38 : 34, confirming ? 48 : 42, 245);
            SDL_SetRenderDrawColor(renderer, 255, 228, 228, 255);
            const std::string delLbl = confirming ? tr("Confirm Del?") : tr("Delete");
            drawScaledDebugText(renderer, L.deleteBtn.x + (L.deleteBtn.w - measureUiText(delLbl)) * 0.5f, L.deleteBtn.y + 8.0f, 1.0f, delLbl);
        }

        drawPanel(renderer, L.hostPlayBtn, 40, 118, 76, 245);
        SDL_SetRenderDrawColor(renderer, 240, 255, 245, 255);
        const std::string hpLbl = (hState == host::HostState::READY && localHost.worldId() == e.id)
            ? tr("Join Hosted World")
            : tr("Host & Play");
        drawScaledDebugText(renderer, L.hostPlayBtn.x + (L.hostPlayBtn.w - measureUiText(hpLbl)) * 0.5f, L.hostPlayBtn.y + 10.0f, 1.0f, hpLbl);
    }

    if (!statusBanner.empty()) {
        SDL_SetRenderDrawColor(renderer, 255, 178, 132, 255);
        drawScaledDebugText(renderer, tf.loginX + 16.0f, tf.loginY + tf.loginH - 22.0f, 1.0f, clipUiLabel(statusBanner, 70));
    }
}

void AppContext::handleLocalWorldsTap(TickFrame& tf, float mx, float my) {
    const LocalTabLayout L = computeLocalTabLayout(tf);

    if (pointInRect(mx, my, L.newWorldBtn)) {
        localHostUi.creatingWorld = !localHostUi.creatingWorld;
        localHostUi.nameFocused = localHostUi.creatingWorld;
        localHostUi.confirmDeleteId.clear();
        if (localHostUi.creatingWorld && localHostUi.newWorldName.empty()) {
            localHostUi.newWorldName = tr("My Realm");
        }
        return;
    }

    if (localHostUi.creatingWorld) {
        if (pointInRect(mx, my, L.nameBox)) {
            localHostUi.nameFocused = true;
            return;
        }
        localHostUi.nameFocused = false;
        const auto tpls = templateEntriesOf(localHostUi.entries);
        if (!tpls.empty() && pointInRect(mx, my, L.tplPrevBtn)) {
            const int n = static_cast<int>(tpls.size());
            localHostUi.templateIdx = (localHostUi.templateIdx + n - 1) % n;
            return;
        }
        if (!tpls.empty() && pointInRect(mx, my, L.tplNextBtn)) {
            const int n = static_cast<int>(tpls.size());
            localHostUi.templateIdx = (localHostUi.templateIdx + 1) % n;
            return;
        }
        if (pointInRect(mx, my, L.genrePrevBtn)) {
            localHostUi.genreIdx = (localHostUi.genreIdx + 5) % 6;
            return;
        }
        if (pointInRect(mx, my, L.genreNextBtn)) {
            localHostUi.genreIdx = (localHostUi.genreIdx + 1) % 6;
            return;
        }
        if (pointInRect(mx, my, L.cancelCreateBtn)) {
            localHostUi.creatingWorld = false;
            return;
        }
        if (pointInRect(mx, my, L.createPlayBtn)) {
            if (tpls.empty()) {
                statusBanner = tr("No game templates found.");
                return;
            }
            const auto* tpl = tpls[static_cast<std::size_t>(std::clamp(localHostUi.templateIdx, 0, static_cast<int>(tpls.size()) - 1))];
            const auto created = host::createLocalWorldFromTemplate(
                localHostUi.workspaceRoot,
                localHostUi.newWorldName,
                tpl->gameDir,
                currentEpochMillis()
            );
            if (!created.ok) {
                statusBanner = created.error;
                return;
            }
            static constexpr const char* kGenreTags[6] = {"all", "rpg", "roguelike", "farming", "action", "roleplay"};
            std::string genreErr;
            host::applyGenreModulesToWorld(created.entry.dataDir, kGenreTags[std::clamp(localHostUi.genreIdx, 0, 5)], genreErr);
            localHostUi.creatingWorld = false;
            localHostUi.newWorldName.clear();
            refreshLocalWorlds();
            for (int i = 0; i < static_cast<int>(localHostUi.entries.size()); ++i) {
                if (localHostUi.entries[static_cast<std::size_t>(i)].id == created.entry.id) {
                    localHostUi.selectedIdx = i;
                    break;
                }
            }
            hostAndPlayEntry(created.entry);
            return;
        }
        return;
    }

    // List row selection
    if (pointInRect(mx, my, L.listPane)) {
        const int row = static_cast<int>((my - (L.listPane.y + 4.0f)) / L.rowH);
        const int idx = localHostUi.scrollOffset + row;
        if (row >= 0 && row < L.visibleRows && idx >= 0 && idx < static_cast<int>(localHostUi.entries.size())) {
            if (localHostUi.selectedIdx != idx) localHostUi.confirmDeleteId.clear();
            localHostUi.selectedIdx = idx;
        }
        return;
    }

    const auto hState = localHost.state();
    const bool hostingActive = (hState == host::HostState::STARTING || hState == host::HostState::READY);
    if (hostingActive && pointInRect(mx, my, L.stopBtn)) {
        localHostUi.pendingAutoConnect = false;
        localHost.stop();
        statusBanner = tr("Local server stopped.");
        return;
    }

    if (localHostUi.entries.empty()) return;
    const auto e = localHostUi.entries[static_cast<std::size_t>(std::clamp(localHostUi.selectedIdx, 0, static_cast<int>(localHostUi.entries.size()) - 1))];

    if (pointInRect(mx, my, L.openFolderBtn) && !e.dataDir.empty()) {
        SDL_OpenURL(("file://" + e.dataDir.generic_string()).c_str());
        return;
    }

    if (e.kind == host::LocalEntryKind::SAVED_WORLD && !e.isDefault && pointInRect(mx, my, L.deleteBtn)) {
        if (localHostUi.confirmDeleteId == e.id) {
            if (localHost.worldId() == e.id) localHost.stop();
            std::string err;
            if (host::deleteLocalWorld(localHostUi.workspaceRoot, e.id, err)) {
                localHostUi.confirmDeleteId.clear();
                statusBanner = trf("Deleted world {name}.", {{"name", e.name}});
                refreshLocalWorlds();
            } else {
                statusBanner = err;
            }
        } else {
            localHostUi.confirmDeleteId = e.id;
            statusBanner = trf("Click Confirm Del? again to delete {name} permanently.", {{"name", e.name}});
        }
        return;
    }

    if (pointInRect(mx, my, L.hostPlayBtn)) {
        if (hState == host::HostState::READY && localHost.worldId() == e.id) {
            loginServer = "127.0.0.1:" + std::to_string(localHost.wsPort());
            loginTls = false;
            connectOnline(loginServer, false, loginUser, loginPass);
        } else {
            hostAndPlayEntry(e);
        }
    }
}

void AppContext::handleLocalWorldsKey(SDL_Keycode key, bool repeat) {
    if (localHostUi.creatingWorld && localHostUi.nameFocused) {
        if (key == SDLK_BACKSPACE && !localHostUi.newWorldName.empty()) {
            i18n::utf8::popBack(localHostUi.newWorldName);
        } else if (!repeat && (key == SDLK_ESCAPE || key == SDLK_AC_BACK)) {
            localHostUi.nameFocused = false;
        }
        return;
    }
    if (repeat) return;
    if (key == SDLK_UP && !localHostUi.entries.empty()) {
        localHostUi.selectedIdx = (localHostUi.selectedIdx + static_cast<int>(localHostUi.entries.size()) - 1) %
                                  static_cast<int>(localHostUi.entries.size());
        if (localHostUi.selectedIdx < localHostUi.scrollOffset) localHostUi.scrollOffset = localHostUi.selectedIdx;
        localHostUi.confirmDeleteId.clear();
    } else if (key == SDLK_DOWN && !localHostUi.entries.empty()) {
        localHostUi.selectedIdx = (localHostUi.selectedIdx + 1) % static_cast<int>(localHostUi.entries.size());
        localHostUi.confirmDeleteId.clear();
    } else if ((key == SDLK_RETURN || key == SDLK_KP_ENTER) && !localHostUi.entries.empty() && !localHostUi.creatingWorld) {
        hostAndPlayEntry(localHostUi.entries[static_cast<std::size_t>(std::clamp(localHostUi.selectedIdx, 0, static_cast<int>(localHostUi.entries.size()) - 1))]);
    } else if (key == SDLK_ESCAPE || key == SDLK_AC_BACK) {
        if (localHostUi.creatingWorld) localHostUi.creatingWorld = false;
        else running = false;
    }
}

void AppContext::handleLocalWorldsText(const std::string& text) {
    if (!localHostUi.creatingWorld || !localHostUi.nameFocused) return;
    for (char ch : text) {
        if (ch >= 32 && ch < 127 && localHostUi.newWorldName.size() < 48) {
            localHostUi.newWorldName.push_back(ch);
        }
    }
}
