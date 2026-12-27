#include "app/TickFrame.hpp"

void AppContext::tickComputeLayout(TickFrame& tf) {
    auto& gateLayout = tf.gateLayout; (void)gateLayout;
    auto& forgeLayout = tf.forgeLayout; (void)forgeLayout;
    auto& nowMs = tf.nowMs; (void)nowMs;
    auto& rawSw = tf.rawSw; (void)rawSw;
    auto& rawSh = tf.rawSh; (void)rawSh;
    auto& pw = tf.pw; (void)pw;
    auto& ph = tf.ph; (void)ph;
    auto& sw = tf.sw; (void)sw;
    auto& sh = tf.sh; (void)sh;
    auto& mouseToLogicalX = tf.mouseToLogicalX; (void)mouseToLogicalX;
    auto& mouseToLogicalY = tf.mouseToLogicalY; (void)mouseToLogicalY;
    auto& loginW = tf.loginW; (void)loginW;
    auto& loginH = tf.loginH; (void)loginH;
    auto& loginX = tf.loginX; (void)loginX;
    auto& loginY = tf.loginY; (void)loginY;
    auto& loginInnerW = tf.loginInnerW; (void)loginInnerW;
    auto& tlsW = tf.tlsW; (void)tlsW;
    auto& serverBoxRect = tf.serverBoxRect; (void)serverBoxRect;
    auto& tlsBtnRect = tf.tlsBtnRect; (void)tlsBtnRect;
    auto& userBoxRect = tf.userBoxRect; (void)userBoxRect;
    auto& passBoxRect = tf.passBoxRect; (void)passBoxRect;
    auto& connectBtnRect = tf.connectBtnRect; (void)connectBtnRect;
    auto& statusBoxW = tf.statusBoxW; (void)statusBoxW;
    auto& statusBoxH = tf.statusBoxH; (void)statusBoxH;
    auto& statusBoxRect = tf.statusBoxRect; (void)statusBoxRect;
    auto& statusBackBtnRect = tf.statusBackBtnRect; (void)statusBackBtnRect;
    auto& panelW = tf.panelW; (void)panelW;
    auto& createForm = tf.createForm; (void)createForm;
    auto& panelH = tf.panelH; (void)panelH;
    auto& panelX = tf.panelX; (void)panelX;
    auto& panelY = tf.panelY; (void)panelY;
    auto& innerH = tf.innerH; (void)innerH;
    auto& compactForm = tf.compactForm; (void)compactForm;
    auto& leftW = tf.leftW; (void)leftW;
    auto& rightW = tf.rightW; (void)rightW;
    auto& leftRect = tf.leftRect; (void)leftRect;
    auto& rightRect = tf.rightRect; (void)rightRect;
    auto& btnY = tf.btnY; (void)btnY;
    auto& halfBtnW = tf.halfBtnW; (void)halfBtnW;
    auto& playBtnRect = tf.playBtnRect; (void)playBtnRect;
    auto& showCancel = tf.showCancel; (void)showCancel;
    auto& newBtnRect = tf.newBtnRect; (void)newBtnRect;
    auto& deleteBtnRect = tf.deleteBtnRect; (void)deleteBtnRect;
    auto& createBtnX = tf.createBtnX; (void)createBtnX;
    auto& createBtnRect = tf.createBtnRect; (void)createBtnRect;
    auto& nameBoxRect = tf.nameBoxRect; (void)nameBoxRect;
    auto& createRowsPerCol = tf.createRowsPerCol; (void)createRowsPerCol;
    auto& createRowH = tf.createRowH; (void)createRowH;
    auto& createBtnH = tf.createBtnH; (void)createBtnH;
    auto& createOptionsRight = tf.createOptionsRight; (void)createOptionsRight;
    auto& randomizeBtnRect = tf.randomizeBtnRect; (void)randomizeBtnRect;
    auto& closeW = tf.closeW; (void)closeW;
    auto& closeH = tf.closeH; (void)closeH;
    auto& dlgW = tf.dlgW; (void)dlgW;
    auto& dlgChoiceCount = tf.dlgChoiceCount; (void)dlgChoiceCount;
    auto& dlgTwoCols = tf.dlgTwoCols; (void)dlgTwoCols;
    auto& dlgChoiceRows = tf.dlgChoiceRows; (void)dlgChoiceRows;
    auto& dlgChoiceH = tf.dlgChoiceH; (void)dlgChoiceH;
    auto& dlgChoiceStep = tf.dlgChoiceStep; (void)dlgChoiceStep;
    auto& dlgH = tf.dlgH; (void)dlgH;
    auto& dlgRect = tf.dlgRect; (void)dlgRect;
    auto& invW = tf.invW; (void)invW;
    auto& invH = tf.invH; (void)invH;
    auto& portraitModal = tf.portraitModal; (void)portraitModal;
    auto& invX = tf.invX; (void)invX;
    auto& invY = tf.invY; (void)invY;
    auto& invRect = tf.invRect; (void)invRect;
    auto& invCloseRect = tf.invCloseRect; (void)invCloseRect;
    auto& invSortRect = tf.invSortRect; (void)invSortRect;
    auto& totalInvPages = tf.totalInvPages; (void)totalInvPages;
    auto& pageBtnW = tf.pageBtnW; (void)pageBtnW;
    auto& invPrevPageRect = tf.invPrevPageRect; (void)invPrevPageRect;
    auto& invNextPageRect = tf.invNextPageRect; (void)invNextPageRect;
    auto& shopOpen = tf.shopOpen; (void)shopOpen;
    auto& bankOpen = tf.bankOpen; (void)bankOpen;
    auto& guildBankOpen = tf.guildBankOpen; (void)guildBankOpen;
    auto& invActionSplit = tf.invActionSplit; (void)invActionSplit;
    auto& invUseRect = tf.invUseRect; (void)invUseRect;
    auto& invSellRect = tf.invSellRect; (void)invSellRect;
    auto& invComposeRect = tf.invComposeRect; (void)invComposeRect;
    auto& invDropRect = tf.invDropRect; (void)invDropRect;
    auto& charW = tf.charW; (void)charW;
    auto& charH = tf.charH; (void)charH;
    auto& charX = tf.charX; (void)charX;
    auto& charY = tf.charY; (void)charY;
    auto& charRect = tf.charRect; (void)charRect;
    auto& charCloseRect = tf.charCloseRect; (void)charCloseRect;
    auto& charUnequipRect = tf.charUnequipRect; (void)charUnequipRect;
    auto& shopW = tf.shopW; (void)shopW;
    auto& shopH = tf.shopH; (void)shopH;
    auto& shopY = tf.shopY; (void)shopY;
    auto& shopRect = tf.shopRect; (void)shopRect;
    auto& shopCloseRect = tf.shopCloseRect; (void)shopCloseRect;
    auto& shopBagRect = tf.shopBagRect; (void)shopBagRect;
    auto& shopBuyTabRect = tf.shopBuyTabRect; (void)shopBuyTabRect;
    auto& shopSellTabRect = tf.shopSellTabRect; (void)shopSellTabRect;
    auto& shopBuybackTabRect = tf.shopBuybackTabRect; (void)shopBuybackTabRect;
    auto& shopPageSize = tf.shopPageSize; (void)shopPageSize;
    auto& shopPrevRect = tf.shopPrevRect; (void)shopPrevRect;
    auto& shopNextRect = tf.shopNextRect; (void)shopNextRect;
    auto& desktopDock = tf.desktopDock; (void)desktopDock;
    auto& dockW = tf.dockW; (void)dockW;
    auto& dockH = tf.dockH; (void)dockH;
    auto& dockX = tf.dockX; (void)dockX;
    auto& dockY = tf.dockY; (void)dockY;
    auto& hotbarFirst = tf.hotbarFirst; (void)hotbarFirst;
    auto& hotbarSlotSize = tf.hotbarSlotSize; (void)hotbarSlotSize;
    auto& hotbarGap = tf.hotbarGap; (void)hotbarGap;
    auto& hotbarW = tf.hotbarW; (void)hotbarW;
    auto& hotbarX = tf.hotbarX; (void)hotbarX;
    auto& hotbarY = tf.hotbarY; (void)hotbarY;
    auto& craftOpen = tf.craftOpen; (void)craftOpen;
    auto& modalOpen = tf.modalOpen; (void)modalOpen;
    auto& modalT = tf.modalT; (void)modalT;
    auto& modalEase = tf.modalEase; (void)modalEase;
    auto& showHotbar = tf.showHotbar; (void)showHotbar;
    auto& showActionBar = tf.showActionBar; (void)showActionBar;
    auto& anyTouchModalOpen = tf.anyTouchModalOpen; (void)anyTouchModalOpen;
    auto& touchBarSlots = tf.touchBarSlots; (void)touchBarSlots;
    auto& touchCtx = tf.touchCtx; (void)touchCtx;
    auto& touchCombatMap = tf.touchCombatMap; (void)touchCombatMap;
    auto& touchLayout = tf.touchLayout; (void)touchLayout;
    auto& touchMenuRows = tf.touchMenuRows; (void)touchMenuRows;
    auto& wMapW = tf.wMapW; (void)wMapW;
    auto& wMapH = tf.wMapH; (void)wMapH;
    auto& wMapRect = tf.wMapRect; (void)wMapRect;
    auto& wMapCloseRect = tf.wMapCloseRect; (void)wMapCloseRect;
    auto& socW = tf.socW; (void)socW;
    auto& socH = tf.socH; (void)socH;
    auto& socialRect = tf.socialRect; (void)socialRect;
    auto& socialCloseRect = tf.socialCloseRect; (void)socialCloseRect;
    auto& tradeW = tf.tradeW; (void)tradeW;
    auto& tradeH = tf.tradeH; (void)tradeH;
    auto& tradeRect = tf.tradeRect; (void)tradeRect;
    auto& mktW = tf.mktW; (void)mktW;
    auto& mktH = tf.mktH; (void)mktH;
    auto& marketRect = tf.marketRect; (void)marketRect;
    auto& marketCloseRect = tf.marketCloseRect; (void)marketCloseRect;
    auto& marketRefreshRect = tf.marketRefreshRect; (void)marketRefreshRect;
    auto& marketPrevRect = tf.marketPrevRect; (void)marketPrevRect;
    auto& marketNextRect = tf.marketNextRect; (void)marketNextRect;
    auto& stlW = tf.stlW; (void)stlW;
    auto& stlH = tf.stlH; (void)stlH;
    auto& stallRect = tf.stallRect; (void)stallRect;
    auto& stallCloseRect = tf.stallCloseRect; (void)stallCloseRect;
    auto& textInW = tf.textInW; (void)textInW;
    auto& textInH = tf.textInH; (void)textInH;
    auto& textInRect = tf.textInRect; (void)textInRect;
    auto& plugLayout = tf.plugLayout; (void)plugLayout;
    auto& isGateUi = tf.isGateUi; (void)isGateUi;
    auto& isForgeUi = tf.isForgeUi; (void)isForgeUi;
    auto& plugRect = tf.plugRect; (void)plugRect;
    auto& trW = tf.trW; (void)trW;
    auto& trH = tf.trH; (void)trH;
    auto& trainRepRect = tf.trainRepRect; (void)trainRepRect;
    auto& hasUltimates = tf.hasUltimates; (void)hasUltimates;
    auto& hasPassives = tf.hasPassives; (void)hasPassives;
    auto& skW = tf.skW; (void)skW;
    auto& desiredSkH = tf.desiredSkH; (void)desiredSkH;
    auto& skH = tf.skH; (void)skH;
    auto& skY = tf.skY; (void)skY;
    auto& skillsRect = tf.skillsRect; (void)skillsRect;
    auto& skillsCloseRect = tf.skillsCloseRect; (void)skillsCloseRect;
    auto& setW = tf.setW; (void)setW;
    auto& setH = tf.setH; (void)setH;
    auto& setRect = tf.setRect; (void)setRect;
    auto& setCloseRect = tf.setCloseRect; (void)setCloseRect;
    auto& ctlW = tf.ctlW; (void)ctlW;
    auto& ctlH = tf.ctlH; (void)ctlH;
    auto& controlsRect = tf.controlsRect; (void)controlsRect;
    auto& controlsCloseRect = tf.controlsCloseRect; (void)controlsCloseRect;
    auto& appW = tf.appW; (void)appW;
    auto& appH = tf.appH; (void)appH;
    auto& appRect = tf.appRect; (void)appRect;
    auto& appCloseRect = tf.appCloseRect; (void)appCloseRect;
    auto& bankW = tf.bankW; (void)bankW;
    auto& bankH = tf.bankH; (void)bankH;
    auto& bankRect = tf.bankRect; (void)bankRect;
    auto& bankCloseRect = tf.bankCloseRect; (void)bankCloseRect;
    auto& bankBagRect = tf.bankBagRect; (void)bankBagRect;
    auto& bankWithdrawRect = tf.bankWithdrawRect; (void)bankWithdrawRect;
    auto& craftW = tf.craftW; (void)craftW;
    auto& craftH = tf.craftH; (void)craftH;
    auto& craftRect = tf.craftRect; (void)craftRect;
    auto& craftCloseRect = tf.craftCloseRect; (void)craftCloseRect;
    auto& craftPrevRect = tf.craftPrevRect; (void)craftPrevRect;
    auto& craftNextRect = tf.craftNextRect; (void)craftNextRect;
    auto& questW = tf.questW; (void)questW;
    auto& questH = tf.questH; (void)questH;
    auto& questX = tf.questX; (void)questX;
    auto& questY = tf.questY; (void)questY;
    auto& questRect = tf.questRect; (void)questRect;
    auto& questCloseRect = tf.questCloseRect; (void)questCloseRect;
    auto layoutGateUi = [&](const protocol::PluginWindowDto& pw) -> GateUiLayout { return tf_layoutGateUi(tf, pw); };
    auto layoutForgeUi = [&](const protocol::PluginWindowDto& pw) -> ForgeUiLayout { return tf_layoutForgeUi(tf, pw); };
        rawSw = 1280; rawSh = 720;
        SDL_GetWindowSize(window, &rawSw, &rawSh);
#ifdef __EMSCRIPTEN__
        {
            double cssW = 0.0, cssH = 0.0;
            if (emscripten_get_element_css_size("#app", &cssW, &cssH) == EMSCRIPTEN_RESULT_SUCCESS &&
                cssW > 1.0 && cssH > 1.0) {
                const int targetW = std::max(1, static_cast<int>(std::lround(cssW)));
                const int targetH = std::max(1, static_cast<int>(std::lround(cssH)));
                if (targetW != rawSw || targetH != rawSh) {
                    SDL_SetWindowSize(window, targetW, targetH);
                    SDL_GetWindowSize(window, &rawSw, &rawSh);
                }
            }
        }
#endif
        pw = rawSw; ph = rawSh;
        SDL_GetWindowSizeInPixels(window, &pw, &ph);
        sw = rawSw; sh = rawSh;
#ifdef __ANDROID__
        if (pw == rawSw && ph == rawSh) {
            const float ds = std::max(1.0f, SDL_GetWindowDisplayScale(window));
            if (ds > 1.01f) {
                sw = std::max(1, static_cast<int>(std::lround(static_cast<float>(pw) / ds)));
                sh = std::max(1, static_cast<int>(std::lround(static_cast<float>(ph) / ds)));
            }
        }
#endif
        // Large touch viewports (unfolded foldables, tablets): scale logical UI up 1.22x to match the web shell's
        // tablet media query so HUD frames, minimap, fonts, and custom HUD buttons stay proportional to folded phones.
        if (touchControlsVisible && sw >= 660 && sh >= 600) {
            constexpr float kTabletTouchScale = 1.22f;
            sw = std::max(1, static_cast<int>(std::lround(static_cast<float>(sw) / kTabletTouchScale)));
            sh = std::max(1, static_cast<int>(std::lround(static_cast<float>(sh) / kTabletTouchScale)));
        }
        mouseToLogicalX = static_cast<float>(sw) / static_cast<float>(std::max(1, rawSw));
        mouseToLogicalY = static_cast<float>(sh) / static_cast<float>(std::max(1, rawSh));

        const bool showLocalTab = host::LocalServerHost::isSupported() && !touchControlsVisible;
        loginW = std::min(showLocalTab ? 620.0f : 460.0f, static_cast<float>(sw) - 24.0f);
        loginH = std::min(showLocalTab ? 430.0f : 308.0f, static_cast<float>(sh) - 24.0f);
        loginX = std::max(12.0f, (static_cast<float>(sw) - loginW) * 0.5f);
        loginY = (touchControlsVisible || sh < 460)
            ? 12.0f
            : std::max(12.0f, (static_cast<float>(sh) - loginH) * 0.5f);
        loginInnerW = loginW - 36.0f;
        tlsW = 112.0f;
        const float loginFieldsOffset = showLocalTab ? 38.0f : 0.0f;
        if (showLocalTab) {
            const float tabW = std::max(110.0f, (loginW - 44.0f) * 0.5f);
            tf.loginTabConnectRect = SDL_FRect{loginX + 18.0f, loginY + 46.0f, tabW, 24.0f};
            tf.loginTabLocalRect = SDL_FRect{loginX + 26.0f + tabW, loginY + 46.0f, tabW, 24.0f};
        } else {
            tf.loginTabConnectRect = SDL_FRect{};
            tf.loginTabLocalRect = SDL_FRect{};
        }
        serverBoxRect = SDL_FRect{loginX + 18.0f, loginY + 70.0f + loginFieldsOffset, std::max(120.0f, loginInnerW - tlsW - 8.0f), 32.0f};
        tlsBtnRect = SDL_FRect{serverBoxRect.x + serverBoxRect.w + 8.0f, serverBoxRect.y, tlsW, 32.0f};
        userBoxRect = SDL_FRect{loginX + 18.0f, loginY + 128.0f + loginFieldsOffset, loginInnerW, 32.0f};
        passBoxRect = SDL_FRect{loginX + 18.0f, loginY + 186.0f + loginFieldsOffset, loginInnerW, 32.0f};
        connectBtnRect = SDL_FRect{loginX + 18.0f, loginY + 234.0f + loginFieldsOffset, loginInnerW, 38.0f};
        statusBoxW = std::min(640.0f, static_cast<float>(sw) - 24.0f);
        statusBoxH = 192.0f;
        statusBoxRect = SDL_FRect{(static_cast<float>(sw) - statusBoxW) * 0.5f, (static_cast<float>(sh) - statusBoxH) * 0.5f, statusBoxW, statusBoxH};
        statusBackBtnRect = SDL_FRect{statusBoxRect.x + statusBoxRect.w - 172.0f, statusBoxRect.y + statusBoxRect.h - 48.0f, 150.0f, 34.0f};

        panelW = std::min(780.0f, static_cast<float>(sw) - 24.0f);
        createForm = screen == ClientScreen::CHARACTER_SELECT && creatingChar;
        // A phone held upright: too narrow for the list beside the options, but tall, so the buttons take two rows.
        const bool narrowSelect = screen == ClientScreen::CHARACTER_SELECT && panelW < 560.0f && sh >= 560;
        const float extraRowH = narrowSelect ? 52.0f : 0.0f;
        panelH = std::min((createForm ? 520.0f : 440.0f) + extraRowH, static_cast<float>(sh) - 24.0f);
        panelX = std::max(12.0f, (static_cast<float>(sw) - panelW) * 0.5f);
        panelY = std::max(12.0f, (static_cast<float>(sh) - panelH) * 0.5f);
        tf.charSelectBackBtnRect = SDL_FRect{panelX + panelW - 96.0f, panelY + 10.0f, 72.0f, 28.0f};
        innerH = std::max(160.0f, panelH - 150.0f - extraRowH);
        // The creation form needs about 340 px of height for one column of options. On a short screen (a phone
        // held sideways) it hides the character list and puts the options in two columns instead; on a narrow one
        // (held upright) it hides the list and keeps one column.
        compactForm = createForm && (narrowSelect || innerH < 76.0f + kCreateRows * 30.0f + 24.0f);
        leftW = compactForm ? 0.0f
                          : createForm ? std::clamp((panelW - 64.0f) * 0.3f, 150.0f, 220.0f)
                                       : std::clamp((panelW - 64.0f) * 0.46f, 150.0f, 340.0f);
        rightW = compactForm ? panelW - 48.0f : std::max(140.0f, panelW - 64.0f - leftW);
        leftRect = SDL_FRect{panelX + 24.0f, panelY + 76.0f, leftW, innerH};
        rightRect = SDL_FRect{compactForm ? panelX + 24.0f : panelX + 40.0f + leftW, panelY + 76.0f, rightW, innerH};
        btnY = panelY + panelH - 58.0f;
        halfBtnW = std::max(100.0f, (leftW - 12.0f) * 0.5f);
        playBtnRect = SDL_FRect{panelX + 24.0f, btnY, halfBtnW, 44.0f};
        // While creating, the buttons form one row under both panels: [Cancel] [Create Character] [Randomize].
        showCancel = createForm && !charList.characters.empty();
        newBtnRect = createForm
            ? SDL_FRect{panelX + 24.0f, btnY, 110.0f, 44.0f}
            : SDL_FRect{panelX + 24.0f + halfBtnW + 12.0f, btnY, halfBtnW, 44.0f};
        deleteBtnRect = SDL_FRect{rightRect.x + rightRect.w - 138.0f, btnY - extraRowH, 138.0f, 44.0f};
        createBtnX = createForm ? (showCancel ? newBtnRect.x + newBtnRect.w + 12.0f : panelX + 24.0f) : rightRect.x + 12.0f;
        createBtnRect = SDL_FRect{std::max(createBtnX, compactForm ? createBtnX : rightRect.x + 12.0f), btnY, 180.0f, 44.0f};
        if (narrowSelect) createBtnRect.w = std::min(180.0f, panelX + panelW - 24.0f - createBtnRect.x);
        // The creation form (inside rightRect): a name box, then rows of "Label  <  value  >" (class, then the look).
        nameBoxRect = SDL_FRect{rightRect.x + 16.0f, rightRect.y + 34.0f, std::min(300.0f, rightW - 32.0f), 30.0f};
        if (createForm && narrowSelect) nameBoxRect.w = std::max(120.0f, rightW - 32.0f - std::min(56.0f, static_cast<float>(game.sprites.cellWidth)) - 12.0f); // the preview stands beside it
        createRowsPerCol = compactForm && !narrowSelect ? (kCreateRows + 1) / 2 : kCreateRows;
        createRowH = compactForm
            ? std::clamp((innerH - 80.0f) / static_cast<float>(createRowsPerCol), 22.0f, 30.0f)
            : 30.0f;
        createBtnH = std::min(24.0f, createRowH - 2.0f);
        // The look preview sits to the right of the options, smaller in the compact form.
        createOptionsRight = rightRect.x + 16.0f + (compactForm && !narrowSelect ? 2.0f : 1.0f) * kCreateColW;
        // cellW/cellH: one sprite cell. Right of the options when there is room (2x, or 1.5x compact); on a
        // narrow screen 1x in the top-right corner beside the name box, above the options.
        randomizeBtnRect = narrowSelect
            ? SDL_FRect{panelX + 24.0f, btnY - extraRowH, 140.0f, 44.0f}
            : SDL_FRect{createBtnRect.x + createBtnRect.w + 12.0f, btnY, 140.0f, 44.0f};

        // Precompute In-World Dialogue, Inventory, Character, Shop & Hotbar rects for click/tap hit-testing
        closeW = touchControlsVisible ? 74.0f : 60.0f;
        closeH = touchControlsVisible ? 36.0f : 26.0f;
        dlgW = std::min(640.0f, static_cast<float>(sw) - 24.0f);
        // Up to kMaxDialogueChoices choices; more than four (or three on touch) go in two columns on a wide enough box.
        dlgChoiceCount = worldState.activeDialogue.has_value()
            ? std::min(kMaxDialogueChoices, static_cast<int>(worldState.activeDialogue->choiceLabels.size())) : 0;
        dlgTwoCols = dlgChoiceCount > (touchControlsVisible ? 3 : 4) && dlgW >= 440.0f;
        dlgChoiceRows = dlgTwoCols ? (dlgChoiceCount + 1) / 2 : dlgChoiceCount;
        dlgChoiceH = touchControlsVisible ? 42.0f : 32.0f;
        dlgChoiceStep = dlgChoiceH + 6.0f;
        dlgH = std::min(static_cast<float>(sh) - 16.0f,
                                    std::max(196.0f, 108.0f + static_cast<float>(dlgChoiceRows) * dlgChoiceStep));
        dlgRect = SDL_FRect{(static_cast<float>(sw) - dlgW) * 0.5f, std::max(8.0f, static_cast<float>(sh) - dlgH - 18.0f), dlgW, dlgH};

        invW = std::min(290.0f, static_cast<float>(sw) - 20.0f);
        invH = std::min(330.0f, static_cast<float>(sh) - 24.0f);
        portraitModal = portraitTouchLayout(sw, sh);
        invX = portraitModal ? ((static_cast<float>(sw) - invW) * 0.5f) : (static_cast<float>(sw) - invW - 12.0f);
        invY = portraitModal
            ? std::clamp((static_cast<float>(sh) - invH) * 0.5f, 16.0f, std::max(16.0f, static_cast<float>(sh) - invH - 16.0f))
            : std::clamp(touchControlsVisible ? 16.0f : 52.0f, 12.0f, std::max(12.0f, static_cast<float>(sh) - invH - 12.0f));
        invRect = SDL_FRect{invX, invY, invW, invH};
        invCloseRect = SDL_FRect{invRect.x + invRect.w - closeW - 8.0f, invRect.y + 6.0f, closeW, closeH};
        invSortRect = SDL_FRect{invCloseRect.x - 56.0f, invRect.y + 6.0f, 50.0f, closeH};
        totalInvPages = std::max(1, (static_cast<int>(worldState.inventorySlots.size()) + 19) / 20);
        invPage = std::clamp(invPage, 0, totalInvPages - 1);
        pageBtnW = touchControlsVisible ? 32.0f : 22.0f;
        invPrevPageRect = SDL_FRect{invSortRect.x - pageBtnW * 2.0f - 34.0f, invRect.y + 6.0f, pageBtnW, closeH};
        invNextPageRect = SDL_FRect{invSortRect.x - pageBtnW - 6.0f, invRect.y + 6.0f, pageBtnW, closeH};
        shopOpen = (worldState.activeShopId > 0);
        bankOpen = worldState.bankOpen;
        guildBankOpen = worldState.guildBankOpen;
        invActionSplit = (shopOpen || bankOpen || guildBankOpen);
        invUseRect = SDL_FRect{invRect.x + 12.0f, invRect.y + invRect.h - 46.0f, 88.0f, 40.0f};
        invSellRect = SDL_FRect{invRect.x + 106.0f, invRect.y + invRect.h - 46.0f, 80.0f, 40.0f};
        invComposeRect = SDL_FRect{invRect.x + 106.0f, invRect.y + invRect.h - 46.0f, 88.0f, 40.0f};
        invDropRect = SDL_FRect{invRect.x + (invActionSplit ? 192.0f : 200.0f), invRect.y + invRect.h - 46.0f, invActionSplit ? 82.0f : 76.0f, 40.0f};

        charW = std::min(320.0f, static_cast<float>(sw) - 20.0f);
        charH = std::min(310.0f, static_cast<float>(sh) - (touchControlsVisible ? 86.0f : 24.0f));
        charX = portraitModal ? ((static_cast<float>(sw) - charW) * 0.5f) : 12.0f;
        charY = portraitModal
            ? std::clamp((static_cast<float>(sh) - charH) * 0.5f, 16.0f, std::max(16.0f, static_cast<float>(sh) - charH - 16.0f))
            : std::clamp(touchControlsVisible ? 74.0f : (static_cast<float>(sh) - charH) * 0.5f, 12.0f, std::max(12.0f, static_cast<float>(sh) - charH - 12.0f));
        charRect = SDL_FRect{charX, charY, charW, charH};
        charCloseRect = SDL_FRect{charRect.x + charRect.w - closeW - 8.0f, charRect.y + 6.0f, closeW, closeH};
        charUnequipRect = SDL_FRect{charRect.x + charRect.w - 108.0f, charRect.y + charRect.h - 44.0f, 94.0f, 38.0f};

        if (worldState.activeShopId != lastActiveShopId) {
            shopTab = 0;
            shopScrollOffset = 0;
            focusedShopRow = 0;
            lastActiveShopId = worldState.activeShopId;
        }
        shopW = std::min(430.0f, static_cast<float>(sw) - 24.0f);
        shopH = std::min(392.0f, static_cast<float>(sh) - 20.0f);
        shopY = std::clamp(50.0f, 10.0f, std::max(10.0f, static_cast<float>(sh) - shopH - 10.0f));
        shopRect = SDL_FRect{std::max(12.0f, (static_cast<float>(sw) - shopW) * 0.5f - (inventoryOpen && sw > 780 ? 130.0f : 0.0f)), shopY, shopW, shopH};
        shopCloseRect = SDL_FRect{shopRect.x + shopRect.w - closeW - 8.0f, shopRect.y + 6.0f, closeW, closeH};
        shopBagRect = SDL_FRect{shopCloseRect.x - 56.0f, shopRect.y + 6.0f, 50.0f, closeH};
        shopBuyTabRect = SDL_FRect{shopRect.x + 12.0f, shopRect.y + 36.0f, 58.0f, 24.0f};
        shopSellTabRect = SDL_FRect{shopBuyTabRect.x + shopBuyTabRect.w + 4.0f, shopRect.y + 36.0f, 58.0f, 24.0f};
        shopBuybackTabRect = SDL_FRect{shopSellTabRect.x + shopSellTabRect.w + 4.0f, shopRect.y + 36.0f, 74.0f, 24.0f};
        shopPageSize = std::max(3, static_cast<int>((shopH - 152.0f) / 40.0f));
        shopPrevRect = SDL_FRect{shopRect.x + 12.0f, shopRect.y + shopRect.h - 46.0f, 66.0f, 26.0f};
        shopNextRect = SDL_FRect{shopRect.x + 84.0f, shopRect.y + shopRect.h - 46.0f, 66.0f, 26.0f};

        // Desktop combat dock (action combat, no touch controls): the touch cluster's buttons in the same order and
        // colours, in one row: [ATK S1 S2 S3 ULT] [Dash Pot] [Use Target]. Hotbar slot 1 is the Pot button, so the
        // item bar above the dock shows slots 2-10 (keys 5-0 reach slots 5-10; 1-4 are skill keys).
        desktopDock = game.actionCombat && !touchControlsVisible;
        dockW = 12.0f + kDockBig + 4.0f * (kDockGap + kDockSlot) + kDockGroupGap + kDockSlot + kDockGap + kDockSlot
                          + kDockGroupGap + kDockSlot + kDockGap + kDockSlot + 12.0f;
        dockH = kDockBig + 12.0f;
        dockX = (static_cast<float>(sw) - dockW) * 0.5f;
        dockY = static_cast<float>(sh) - dockH - 10.0f;
        hotbarFirst = desktopDock ? 1 : 0;
        hotbarSlotSize = desktopDock ? 36.0f : 42.0f;
        hotbarGap = 4.0f;
        hotbarW = static_cast<float>(10 - hotbarFirst) * (hotbarSlotSize + hotbarGap) - hotbarGap + 12.0f;
        hotbarX = (static_cast<float>(sw) - hotbarW) * 0.5f;
        hotbarY = desktopDock ? (dockY - hotbarSlotSize - 12.0f - 6.0f) : (static_cast<float>(sh) - 58.0f);
        craftOpen = !worldState.activeCraftingStation.empty();
        modalOpen = controllerMenuOpen || quickChatOpen || worldState.activeDialogue.has_value() || shopOpen || craftOpen || bankOpen || guildBankOpen || settingsOpen || controlsOpen || appearanceOpen || worldMapOpen || socialOpen || marketOpen || skillsOpen || worldState.tradeSession.has_value() || worldState.activeStall.has_value() || worldState.activeTextInput.has_value() || worldState.activePluginWindow.has_value() || worldState.offlineTrainingReport.has_value();
        if (modalOpen != prevModalOpen) {
            if (modalOpen) modalOpenMs = nowMs;
            fingers.clear();
            fingerLastMs.clear();
            pinchStartDist = 0.0f;
        }
        prevModalOpen = modalOpen;
        modalT = modalOpen ? std::clamp(static_cast<float>(nowMs - modalOpenMs) / 140.0f, 0.0f, 1.0f) : 0.0f;
        modalEase = 1.0f - (1.0f - modalT) * (1.0f - modalT) * (1.0f - modalT);
        updateEnemyNear(nowMs);
        if (touchState.cmdWheelOpen && !commandWheelShown()) touchState.cmdWheelOpen = false;
        if (!game.ui.menuShows("commands")) quickChatTab = 1;
        showHotbar = game.ui.sceneMode != "ui_only" && game.ui.hotbar && !game.hud.hides("hotbar") && !modalOpen && !touchControlsVisible && (sw >= static_cast<int>(hotbarW) + 20);
        if (showHotbar && game.ui.twinStickAim && !inventoryOpen) {
            // Twin-stick games fight in the middle of the screen: no row of empty slots there. It returns with the bag
            // open, which is when something is put on it.
            const bool bound = std::any_of(
                worldState.hotbar.begin() + std::min<std::ptrdiff_t>(hotbarFirst, std::ssize(worldState.hotbar)), worldState.hotbar.end(),
                [](const auto& hs) { return hs.targetId > 0; });
            if (!bound) showHotbar = false;
        }
        showActionBar = game.ui.sceneMode != "ui_only" && desktopDock && !modalOpen && fightingAllowed() && !game.hud.hides("action_ring") && (sw >= static_cast<int>(dockW) + 20);
        anyTouchModalOpen = modalOpen || inventoryOpen || characterOpen || questsOpen;
        if (anyTouchModalOpen && (touchState.joyActive || touchState.camJoyPending || touchState.camJoyActive || touchState.atkHeld || touchState.menuOpen)) {
            touchState.resetAll();
            touchDx = 0.0f;
            touchDy = 0.0f;
            touchCamActive = false;
            endCameraTiltDrag();
        }
        // The skill a dock slot fires (0 when empty), with its token: same mapping as the touch buttons.

#ifndef __EMSCRIPTEN__
        touchBarSlots = skillBarSlots();
        touchCtx = touchContextAction();
        const bool touchButtonsHidden = game.hud.hides("touch_buttons");
        if (touchButtonsHidden) touchCtx = "idle";
        touchCombatMap = fightingAllowed() && !touchButtonsHidden;
        touchLayout = ui::TouchLayout{};
        if (screen == ClientScreen::IN_WORLD && touchControlsVisible) {
            float safeTop = 0.0f, safeRight = 0.0f, safeBottom = 0.0f, safeLeft = 0.0f;
            SDL_Rect safeRect{};
            if (SDL_GetWindowSafeArea(window, &safeRect) && safeRect.w > 0 && safeRect.h > 0) {
                safeLeft = std::max(0.0f, static_cast<float>(safeRect.x) * mouseToLogicalX);
                safeTop = std::max(0.0f, static_cast<float>(safeRect.y) * mouseToLogicalY);
                safeRight = std::max(0.0f, static_cast<float>(rawSw - (safeRect.x + safeRect.w)) * mouseToLogicalX);
                safeBottom = std::max(0.0f, static_cast<float>(rawSh - (safeRect.y + safeRect.h)) * mouseToLogicalY);
            }
            ui::TouchLayoutInput tIn;
            tIn.screenW = static_cast<float>(sw);
            tIn.screenH = static_cast<float>(sh);
            tIn.safeTop = safeTop;
            tIn.safeRight = safeRight;
            tIn.safeBottom = safeBottom;
            tIn.safeLeft = safeLeft;
            lastSafeLeft = safeLeft;
            lastSafeTop = safeTop;
            lastSafeRight = safeRight;
            lastSafeBottom = safeBottom;
            tIn.combatMap = touchCombatMap;
            tIn.portraitLayout = portraitTouchLayout(sw, sh);
            tIn.contextAction = touchCtx;
            if (game.actionCombat) {
                for (int s = 0; s < 5; ++s) {
                    tIn.skillVisible[static_cast<std::size_t>(s)] = (s < 4 && !game.ui.twinStickAim) || (touchBarSlots[static_cast<std::size_t>(s)].skillId > 0);
                }
            }
            tIn.hasPotion = game.ui.hotbar && resolveQuickSlot(0, nowMs).iconId > 0;
            tIn.hasPotion2 = game.ui.hotbar && resolveQuickSlot(1, nowMs).iconId > 0;
            tIn.cmdCount = !touchButtonsHidden && commandWheelShown() ? static_cast<int>(game.ui.commandWheel.commands.size()) : 0;
            tIn.showMenuButton = !game.hud.hides("menu_button");
            tIn.showMoveStick = !game.hud.hides("movement_stick");
            tIn.cmdWheelOpen = touchState.cmdWheelOpen;
            touchLayout = ui::computeTouchLayout(tIn);

            if (touchState.menuOpen) {
                touchMenuRows = buildMenuRows(false);
            }
        }
#endif

        // A window is never taller than the screen, and never starts or ends off it.
        const float screenH = static_cast<float>(sh);
        auto fitH = [&](float want) { return std::min(want, screenH - 16.0f); };
        auto fitY = [&](float y, float h) { return std::clamp(y, 8.0f, std::max(8.0f, screenH - h - 8.0f)); };

        wMapW = std::min(660.0f, static_cast<float>(sw) - 24.0f);
        wMapH = std::min(420.0f, static_cast<float>(sh) - 24.0f);
        wMapRect = SDL_FRect{(static_cast<float>(sw) - wMapW) * 0.5f, (static_cast<float>(sh) - wMapH) * 0.5f, wMapW, wMapH};
        wMapCloseRect = SDL_FRect{wMapRect.x + wMapRect.w - closeW - 8.0f, wMapRect.y + 6.0f, closeW, closeH};

        socW = std::min(460.0f, static_cast<float>(sw) - 24.0f);
        socH = fitH(360.0f);
        socialRect = SDL_FRect{(static_cast<float>(sw) - socW) * 0.5f, (static_cast<float>(sh) - socH) * 0.5f, socW, socH};
        socialCloseRect = SDL_FRect{socialRect.x + socialRect.w - closeW - 8.0f, socialRect.y + 6.0f, closeW, closeH};

        tradeW = std::min(440.0f, static_cast<float>(sw) - 24.0f);
        tradeH = fitH(320.0f);
        tradeRect = SDL_FRect{(static_cast<float>(sw) - tradeW) * 0.5f, (static_cast<float>(sh) - tradeH) * 0.5f, tradeW, tradeH};

        mktW = std::min(480.0f, static_cast<float>(sw) - 24.0f);
        mktH = fitH(360.0f);
        marketRect = SDL_FRect{(static_cast<float>(sw) - mktW) * 0.5f, (static_cast<float>(sh) - mktH) * 0.5f, mktW, mktH};
        marketCloseRect = SDL_FRect{marketRect.x + marketRect.w - closeW - 8.0f, marketRect.y + 6.0f, closeW, closeH};
        marketRefreshRect = SDL_FRect{marketCloseRect.x - 80.0f, marketRect.y + 6.0f, 74.0f, closeH};
        marketPrevRect = SDL_FRect{marketRect.x + 16.0f, marketRect.y + marketRect.h - 44.0f, 74.0f, 38.0f};
        marketNextRect = SDL_FRect{marketRect.x + 98.0f, marketRect.y + marketRect.h - 44.0f, 74.0f, 38.0f};

        stlW = std::min(420.0f, static_cast<float>(sw) - 24.0f);
        stlH = fitH(320.0f);
        stallRect = SDL_FRect{(static_cast<float>(sw) - stlW) * 0.5f, (static_cast<float>(sh) - stlH) * 0.5f, stlW, stlH};
        stallCloseRect = SDL_FRect{stallRect.x + stallRect.w - closeW - 8.0f, stallRect.y + 6.0f, closeW, closeH};

        textInW = std::min(400.0f, static_cast<float>(sw) - 24.0f);
        textInH = 170.0f;
        textInRect = SDL_FRect{(static_cast<float>(sw) - textInW) * 0.5f, (static_cast<float>(sh) - textInH) * 0.5f, textInW, textInH};



        isGateUi = worldState.activePluginWindow.has_value() &&
            (worldState.activePluginWindow->id == "gate" || worldState.activePluginWindow->id == "script:gate");
        isForgeUi = worldState.activePluginWindow.has_value() &&
            (worldState.activePluginWindow->id == "forge" || worldState.activePluginWindow->id == "script:forge");
        if (isForgeUi && !prevForgeUiOpen) {
            forgeStep = 0;
            forgeGearIdx = 0;
            forgeTypeIdx = 0;
            forgeBtnIdx = 0;
        }
        prevForgeUiOpen = isForgeUi;
        if (worldState.activePluginWindow.has_value()) {
            const auto& pwin = *worldState.activePluginWindow;
            if (worldState.pluginWindowSerial != pluginWindowSeen) {
                pluginWindowSeen = worldState.pluginWindowSerial;
                const std::string key = pwin.id + "\n" + pwin.title;
                if (key != pluginViewKey) {
                    pluginScroll = 0.0f;
                    gateWordScroll = 0.0f;
                    forgeGearScroll = 0.0f;
                    gateActivePart = 0;
                    focusedPluginButton = 0;
                }
                pluginViewKey = key;
                activePluginInputIdx = 0;
            }
            if (isGateUi) {
                gateLayout = layoutGateUi(pwin);
                gateWordScroll = std::clamp(gateWordScroll, 0.0f, gateLayout.maxScroll);
            } else if (isForgeUi) {
                forgeLayout = layoutForgeUi(pwin);
                forgeGearScroll = std::clamp(forgeGearScroll, 0.0f, forgeLayout.maxScroll);
            } else {
                plugLayout = ui::layoutPluginWindow(pwin, static_cast<float>(sw), static_cast<float>(sh), pluginScroll, measureUiText);
                pluginScroll = plugLayout.scroll;
            }
        } else {
            pluginViewKey.clear();
        }
        plugRect = SDL_FRect{plugLayout.window.x, plugLayout.window.y, plugLayout.window.w, plugLayout.window.h};

        trW = std::min(380.0f, static_cast<float>(sw) - 24.0f);
        trH = 210.0f;
        trainRepRect = SDL_FRect{(static_cast<float>(sw) - trW) * 0.5f, (static_cast<float>(sh) - trH) * 0.5f, trW, trH};

        hasUltimates = !worldState.learnedUltimateSkillIds.empty();
        if (!hasUltimates) {
            for (const auto& [_, sk] : actionSkillCatalog) {
                if (!sk.ultimateStyle.empty()) { hasUltimates = true; break; }
            }
        }
        hasPassives = !game.equipmentPassives.empty();
        skW = std::min(500.0f, static_cast<float>(sw) - 24.0f);
        desiredSkH = 210.0f + (hasUltimates ? 104.0f : 0.0f) + (hasPassives ? 126.0f : 0.0f);
        {
            // Below the weapon's skills (and ultimates and passives, where the game has them): what the character can cast,
            // and what the selected entry does.
            const auto* wset = activeWeaponSet();
            const int kitRows = std::max(1, wset ? (std::min(6, static_cast<int>(wset->entries.size())) + 1) / 2 : 1);
            const int abilityRows = (std::min(6, static_cast<int>(worldState.knownSpellIds.size())) + 1) / 2;
            tf.skAbilityY = (hasUltimates || hasPassives) ? desiredSkH - 8.0f : 64.0f + static_cast<float>(kitRows) * 44.0f;
            desiredSkH = tf.skAbilityY + (abilityRows > 0 ? 20.0f + static_cast<float>(abilityRows) * 44.0f : 0.0f) + 62.0f;
        }
        skH = std::min(desiredSkH, screenH - 24.0f);
        skY = std::max(12.0f, (screenH - skH) * 0.5f);
        skillsRect = SDL_FRect{(static_cast<float>(sw) - skW) * 0.5f, skY, skW, skH};
        skillsCloseRect = SDL_FRect{skillsRect.x + skillsRect.w - closeW - 8.0f, skillsRect.y + 6.0f, closeW, closeH};

        tf.setLayout = ui::layoutSettings(static_cast<float>(sw), screenH);
        setW = tf.setLayout.window.w;
        setH = tf.setLayout.window.h;
        setRect = SDL_FRect{tf.setLayout.window.x, tf.setLayout.window.y, setW, setH};
        setCloseRect = SDL_FRect{setRect.x + setRect.w - closeW - 8.0f, setRect.y + 6.0f, closeW, closeH};

        ctlW = std::min(560.0f, static_cast<float>(sw) - 24.0f);
        ctlH = std::min(430.0f, static_cast<float>(sh) - 16.0f);
        controlsRect = SDL_FRect{(static_cast<float>(sw) - ctlW) * 0.5f, std::max(8.0f, (static_cast<float>(sh) - ctlH) * 0.5f), ctlW, ctlH};
        controlsCloseRect = SDL_FRect{controlsRect.x + controlsRect.w - closeW - 8.0f, controlsRect.y + 6.0f, closeW, closeH};

        appW = std::min(420.0f, static_cast<float>(sw) - 24.0f);
        appH = std::min(356.0f, static_cast<float>(sh) - 16.0f);
        appRect = SDL_FRect{(static_cast<float>(sw) - appW) * 0.5f, (static_cast<float>(sh) - appH) * 0.5f, appW, appH};
        appCloseRect = SDL_FRect{appRect.x + appRect.w - closeW - 8.0f, appRect.y + 6.0f, closeW, closeH};

        bankW = std::min(290.0f, static_cast<float>(sw) - 20.0f);
        bankH = fitH(330.0f);
        bankRect = SDL_FRect{std::max(12.0f, (static_cast<float>(sw) - bankW) * 0.5f - (inventoryOpen && sw > 720 ? 155.0f : 0.0f)), fitY(58.0f, bankH), bankW, bankH};
        bankCloseRect = SDL_FRect{bankRect.x + bankRect.w - closeW - 8.0f, bankRect.y + 6.0f, closeW, closeH};
        bankBagRect = SDL_FRect{bankCloseRect.x - 56.0f, bankRect.y + 6.0f, 50.0f, closeH};
        bankWithdrawRect = SDL_FRect{bankRect.x + 12.0f, bankRect.y + bankRect.h - 46.0f, 128.0f, 40.0f};

        craftW = std::min(390.0f, static_cast<float>(sw) - 24.0f);
        craftH = fitH(340.0f);
        tf.craftPageSize = std::clamp(static_cast<int>((craftH - 92.0f) / 48.0f), 2, 5);
        craftRect = SDL_FRect{std::max(12.0f, (static_cast<float>(sw) - craftW) * 0.5f), fitY(58.0f, craftH), craftW, craftH};
        craftCloseRect = SDL_FRect{craftRect.x + craftRect.w - closeW - 8.0f, craftRect.y + 6.0f, closeW, closeH};
        craftPrevRect = SDL_FRect{craftRect.x + 14.0f, craftRect.y + craftRect.h - 44.0f, 74.0f, 38.0f};
        craftNextRect = SDL_FRect{craftRect.x + 96.0f, craftRect.y + craftRect.h - 44.0f, 74.0f, 38.0f};

        questW = std::min(340.0f, static_cast<float>(sw) - 24.0f);
        questH = fitH(300.0f);
        questX = portraitModal ? ((static_cast<float>(sw) - questW) * 0.5f) : 12.0f;
        questY = portraitModal
            ? std::clamp((static_cast<float>(sh) - questH) * 0.5f, 16.0f, std::max(16.0f, static_cast<float>(sh) - questH - 16.0f))
            : fitY(128.0f, questH);
        questRect = SDL_FRect{questX, questY, questW, questH};
        questCloseRect = SDL_FRect{questRect.x + questRect.w - closeW - 8.0f, questRect.y + 6.0f, closeW, closeH};



}
