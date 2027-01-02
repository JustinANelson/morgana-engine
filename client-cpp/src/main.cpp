#include "app/AppContext.hpp"
#include <SDL3/SDL_main.h>

#ifdef __EMSCRIPTEN__
void emscriptenTick(void* arg); // app/AppEmscripten.cpp
#endif

void AppContext::shutdown() {
    editorUi.shutdown();
    clientLog.info("Client shutting down cleanly");
    clientLog.close();
    gUiFont = nullptr;
    localHost.stop();
    clearPreview();
    clearMinimap();
    uiFont.reset();
    audioEngine.reset();
    if (textInputActive && window) SDL_StopTextInput(window);
    ws.disconnect();
    offlineHost.reset();
    offlineSessionActive = false;
    if (gamepad) {
        SDL_CloseGamepad(gamepad);
        gamepad = nullptr;
    }
    mapRenderer.reset();
    assets.reset();
    if (renderer) {
        SDL_DestroyRenderer(renderer);
        renderer = nullptr;
    }
    if (window) {
        SDL_DestroyWindow(window);
        window = nullptr;
    }
    SDL_Quit();
}

int main(int argc, char* argv[]) {
#ifdef __EMSCRIPTEN__
    std::string gameDir = "/game";
#else
    std::string gameDir = "../games/blank";
#endif
    int mapId = 0;
    bool smoke = false;
    bool explicitGameDir = false;
    bool startOfflinePlay = false;
#ifdef __EMSCRIPTEN__
    std::string cacheDir = "/cache";
#else
    std::string cacheDir;
#endif
    std::string connectSpec;
    std::string hostLocalSpec;
    std::string workspaceOverride;
    int hostPort = 7002;
    bool useTls = false;
    std::string username = "Admin";
    std::string password = "password";
    std::string ticket;
    std::string preferredChar;
    std::string langOverride;
    int exitAfterFrames = 0;
    int windowW = 1280, windowH = 720;
    bool touchUi = false;
    float mouseX = -1.0f, mouseY = -1.0f;
    std::vector<std::pair<int, SDL_Keycode>> scriptedKeys;
    std::string screenshotPath;
    std::string dumpStatePath;
    std::string dumpUiTelemetryPath;
    std::string weatherOverride;
    int timePermilleOverride = -1;
    int cameraXOverride = -1;
    int cameraYOverride = -1;
    float tiltOverride = -1.0f;
    std::optional<float> yawOverrideRad;
    bool headless = false;
    bool preferGpu = false;

    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];
        if (arg == "--game" && i + 1 < argc) { gameDir = argv[++i]; explicitGameDir = true; }
        else if (arg == "--map" && i + 1 < argc) mapId = std::atoi(argv[++i]);
        else if (arg == "--connect" && i + 1 < argc) connectSpec = argv[++i];
        else if (arg == "--host-local" && i + 1 < argc) hostLocalSpec = argv[++i];
        else if (arg == "--workspace" && i + 1 < argc) workspaceOverride = argv[++i];
        else if (arg == "--host-port" && i + 1 < argc) hostPort = std::atoi(argv[++i]);
        else if (arg == "--tls") useTls = true;
        else if (arg == "--user" && i + 1 < argc) username = argv[++i];
        else if (arg == "--pass" && i + 1 < argc) password = argv[++i];
        else if (arg == "--ticket" && i + 1 < argc) ticket = argv[++i];
        else if (arg == "--char" && i + 1 < argc) preferredChar = argv[++i];
        else if (arg == "--smoke") smoke = true;
        else if (arg == "--offline") startOfflinePlay = true;
        else if (arg == "--cache" && i + 1 < argc) cacheDir = argv[++i];
        else if (arg == "--exit-after-frames" && i + 1 < argc) exitAfterFrames = std::atoi(argv[++i]);
        else if (arg == "--screenshot" && i + 1 < argc) screenshotPath = argv[++i];
        else if (arg == "--size" && i + 1 < argc) {
            const std::string v = argv[++i];
            const auto x = v.find('x');
            if (x != std::string::npos) {
                windowW = std::clamp(std::atoi(v.substr(0, x).c_str()), 320, 7680);
                windowH = std::clamp(std::atoi(v.substr(x + 1).c_str()), 240, 4320);
            }
        }
        else if (arg == "--touch") touchUi = true;
        else if (arg == "--mouse" && i + 1 < argc) {
            const std::string v = argv[++i];
            const auto x = v.find('x');
            if (x != std::string::npos) {
                mouseX = static_cast<float>(std::atof(v.substr(0, x).c_str()));
                mouseY = static_cast<float>(std::atof(v.substr(x + 1).c_str()));
            }
        }
        else if (arg == "--keys" && i + 1 < argc) {
            // "200:I,300:Escape": press that key at that frame (SDL key names).
            std::stringstream list(argv[++i]);
            std::string item;
            while (std::getline(list, item, ',')) {
                const auto c = item.find(':');
                if (c == std::string::npos) continue;
                const SDL_Keycode key = SDL_GetKeyFromName(item.substr(c + 1).c_str());
                if (key != SDLK_UNKNOWN) scriptedKeys.emplace_back(std::atoi(item.substr(0, c).c_str()), key);
            }
        }
        else if (arg == "--dump-state" && i + 1 < argc) dumpStatePath = argv[++i];
        else if (arg == "--dump-ui-telemetry" && i + 1 < argc) dumpUiTelemetryPath = argv[++i];
        else if (arg == "--weather" && i + 1 < argc) weatherOverride = argv[++i];
        else if (arg == "--time-permille" && i + 1 < argc) timePermilleOverride = std::atoi(argv[++i]);
        else if (arg == "--camera-x" && i + 1 < argc) cameraXOverride = std::atoi(argv[++i]);
        else if (arg == "--camera-y" && i + 1 < argc) cameraYOverride = std::atoi(argv[++i]);
        else if (arg == "--tilt" && i + 1 < argc) tiltOverride = static_cast<float>(std::atof(argv[++i]));
        else if (arg == "--yaw" && i + 1 < argc) yawOverrideRad = static_cast<float>(std::atof(argv[++i])) * 0.017453292519943295f; // degrees
        else if (arg == "--lang" && i + 1 < argc) langOverride = argv[++i];
        else if (arg == "--headless") headless = true;
        else if (arg == "--gpu") preferGpu = true;
    }

    if (smoke) return runSmokeCheck(gameDir, mapId);

    auto ctx = std::make_unique<AppContext>();
    ctx->gameDir = gameDir;
#ifdef __EMSCRIPTEN__
    // Downloaded art lives in IndexedDB, so a returning player fetches only what changed.
    EM_ASM({
        Module.morganaCacheReady = false;
        try {
            FS.mkdir('/cache');
            FS.mount(IDBFS, {}, '/cache');
            FS.syncfs(true, function(error) {
                if (error) console.warn('[assets] no saved cache', error);
                Module.morganaCacheReady = true;
            });
        } catch (error) {
            console.warn('[assets] cache is in memory only', error);
            Module.morganaCacheReady = true;
        }
    });
#else
    if (cacheDir.empty()) {
        if (char* pref = SDL_GetPrefPath("Morgana", "RealmsClient")) {
            cacheDir = std::string(pref) + "assets";
            SDL_free(pref);
        }
    }
#endif
    ctx->library.setCacheDir(cacheDir);
    ctx->username = username;
    ctx->preferredChar = preferredChar;
    ctx->newCharName = preferredChar.empty() ? username : preferredChar;
    ctx->exitAfterFrames = exitAfterFrames;
    ctx->scriptedKeys = std::move(scriptedKeys);
    ctx->scriptedMouseX = mouseX;
    ctx->scriptedMouseY = mouseY;
    if (touchUi) {
        ctx->touchControlsVisible = true;
        ctx->touchSeen = true;
    }
    ctx->screenshotPath = screenshotPath;
    ctx->dumpStatePath = dumpStatePath;
    ctx->dumpUiTelemetryPath = dumpUiTelemetryPath;
#ifdef __ANDROID__
    ctx->touchControlsVisible = true;
    ctx->touchSeen = true;
#endif
    if (!connectSpec.empty() || startOfflinePlay) {
        ctx->clearGameContent();
    } else if (explicitGameDir) {
        ctx->loadLocalContent(mapId);
    } else {
#ifdef __ANDROID__
        ctx->clearGameContent();
        ctx->screen = ClientScreen::LOGIN;
#else
        if (!ctx->loadLocalContent(mapId)) {
            ctx->clearGameContent();
            ctx->screen = ClientScreen::LOGIN;
        }
#endif
    }

    if (!weatherOverride.empty()) ctx->map.weather = weatherOverride;
    if (cameraXOverride >= 0) ctx->localTileX = cameraXOverride;
    if (cameraYOverride >= 0) ctx->localTileY = cameraYOverride;
    ctx->yawOverrideRad = yawOverrideRad;
    if (tiltOverride >= 0.0f) {
        ctx->cameraTiltCurrent = tiltOverride;
        ctx->cameraTiltDragTarget = tiltOverride;
    }
    if (timePermilleOverride >= 0) {
        const long long dayLen = std::max(1, ctx->game.clock.def.dayLengthTicks);
        const long long startOff = static_cast<long long>(ctx->game.clock.def.startTimePermille) * dayLen / 1000LL;
        const long long desiredTick = std::max(0LL, static_cast<long long>(std::clamp(timePermilleOverride, 0, 999)) * dayLen / 1000LL - startOff);
        ctx->daylight = static_cast<float>(ctx->game.clock.at(desiredTick).light) / 1000.0f;
    }

    if (!connectSpec.empty()) {
        std::string host;
        int port = 7002;
        if (parseHostPort(connectSpec, host, port) && ctx->ws.connect(host, port, useTls)) {
            ctx->online = true;
            ctx->connectHost = host;
            ctx->connectPort = port;
            ctx->connectTls = useTls;
            ctx->screen = ClientScreen::CONNECTING;
            ctx->statusBanner = ticket.empty() ? (trf("Authenticating as {username}...", {{"username", username}})) : tr("Authenticating with ticket...");
            std::cout << "[net] connected to " << host << ":" << port << "\n";
            if (!ticket.empty()) {
                ctx->ws.sendText(protocol::encodeClientJson(protocol::ResumeSessionPacket{ticket}));
            } else {
                ctx->ws.sendText(protocol::encodeClientJson(protocol::AuthenticatePacket{username, password}));
            }
        } else {
            ctx->online = true;
            ctx->screen = ClientScreen::AUTH_FAILED;
            ctx->statusBanner = trf("Failed to connect to {connectSpec}: {lastError}", {{"connectSpec", connectSpec}, {"lastError", ctx->ws.lastError()}});
            std::cerr << "[net] " << ctx->statusBanner << "\n";
        }
    }

    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMEPAD | SDL_INIT_AUDIO)) {
        std::cerr << "SDL_Init failed: " << SDL_GetError() << "\n";
        return 1;
    }

    {
        int padCount = 0;
        if (SDL_JoystickID* pads = SDL_GetGamepads(&padCount)) {
            if (padCount > 0) {
                ctx->gamepad = SDL_OpenGamepad(pads[0]);
                ctx->gamepadFamily = AppContext::detectGamepadFamily(ctx->gamepad);
            }
            SDL_free(pads);
        }
    }

    ctx->window = SDL_CreateWindow(
        ("Morgana Realms C++ (SDL3) - " + ctx->game.name).c_str(),
        windowW, windowH,
        (headless ? SDL_WINDOW_HIDDEN : SDL_WINDOW_RESIZABLE) | SDL_WINDOW_HIGH_PIXEL_DENSITY
    );
    if (!ctx->window) {
        std::cerr << "SDL_CreateWindow failed: " << SDL_GetError() << "\n";
        SDL_Quit();
        return 1;
    }

#ifndef __EMSCRIPTEN__
    if ((preferGpu || ctx->game.lighting.gpuPreferred) && !headless) {
        ctx->renderer = SDL_CreateRenderer(ctx->window, "gpu");
        if (!ctx->renderer) {
            std::cerr << "SDL_CreateRenderer(\"gpu\") unavailable, falling back: " << SDL_GetError() << "\n";
        }
    }
#endif
    if (!ctx->renderer) ctx->renderer = SDL_CreateRenderer(ctx->window, nullptr);
    if (!ctx->renderer) {
        std::cerr << "SDL_CreateRenderer failed: " << SDL_GetError() << "\n";
        SDL_DestroyWindow(ctx->window);
        SDL_Quit();
        return 1;
    }
    SDL_SetRenderVSync(ctx->renderer, 1);

#ifndef __EMSCRIPTEN__
    if (char* pref = SDL_GetPrefPath("MorganaEngine", "Client")) {
        ctx->clientLog.open(std::filesystem::path(pref) / "morgana_client.log");
        SDL_free(pref);
        const char* plat = SDL_GetPlatform();
        const char* rname = SDL_GetRendererName(ctx->renderer);
        const auto gpuCaps = render::GpuCapabilities::query(ctx->renderer);
        ctx->clientLog.info(
            std::string("Startup v") + MORGANA_CLIENT_VERSION + "-" + MORGANA_BUILD_SHA +
            " platform=" + (plat ? plat : "unknown") +
            " renderer=" + (rname ? rname : "unknown") +
            " gpu=" + (gpuCaps.active ? ("active(" + gpuCaps.driverName + ")") : "fallback")
        );
    }
#endif

    const auto resolveAsset = [library = &ctx->library](const std::string& path) { return library->resolve(path); };
    ctx->assets = std::make_unique<assets::AssetStore>(ctx->renderer, resolveAsset);
    ctx->uiFont = std::make_unique<render::FontRenderer>();
    for (const std::string& fp : {
             gameDir + "/assets/fonts/ui.ttf",
             std::string("/engine_assets/ui_font.ttf"),
             std::string("ui_font.ttf"),
             std::string("assets/ui_font.ttf"),
             std::string("../assets/ui_font.ttf"),
             std::string("client-cpp/assets/ui_font.ttf")
         }) {
        if (ctx->uiFont->load(ctx->renderer, fp, 13.0f)) {
            gUiFont = ctx->uiFont.get();
            ctx->engineFontPath = fp;
            break;
        }
    }
    ctx->audioEngine = std::make_unique<audio::AudioEngine>(resolveAsset);
    ctx->loadPersistedSettings();
    if (!workspaceOverride.empty()) {
        ctx->localHostUi.workspaceRoot = std::filesystem::path(workspaceOverride);
    }
    if (hostPort > 0 && hostPort <= 65535) {
        ctx->localHostUi.wsPort = hostPort;
    }
    if (host::LocalServerHost::isSupported()) {
        ctx->refreshLocalWorlds();
        if (!hostLocalSpec.empty() && connectSpec.empty()) {
            ctx->clearGameContent();
            ctx->screen = ClientScreen::LOGIN;
            ctx->hostAndPlaySpec(hostLocalSpec);
        }
    }
    if (!langOverride.empty()) ctx->languageSetting = langOverride;
    ctx->loadEngineLanguages();
    if (!ctx->online && !ctx->gameDir.empty()) ctx->reloadGameLanguages();
    else ctx->applyLanguage(true);
    if (!ctx->map.bgmTrackId.empty()) {
        ctx->audioEngine->playMusic(ctx->map.bgmTrackId);
    }
    ctx->audioEngine->playAmbient(ctx->resolveAmbientTrack());
    ctx->mapRenderer = std::make_unique<render::MapRenderer>(*ctx->assets);
    ctx->editorUi.init(ctx->window, ctx->renderer);
    if (startOfflinePlay && connectSpec.empty()) {
        ctx->startOffline();
    }

    ctx->lastMs = SDL_GetTicks();
    gApp = ctx.get();

#ifdef __EMSCRIPTEN__
    emscripten_set_main_loop_arg(emscriptenTick, ctx.release(), 0, true);
    return 0;
#else
    while (ctx->running) {
        ctx->tick();
    }
    gApp = nullptr;
    ctx->shutdown();
    return 0;
#endif
}

