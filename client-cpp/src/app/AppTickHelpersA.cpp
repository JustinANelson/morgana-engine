#include "app/TickFrame.hpp"

float AppContext::tf_createColX(TickFrame& tf, int row) const {
    auto& rightRect = tf.rightRect; (void)rightRect;
    auto& createRowsPerCol = tf.createRowsPerCol; (void)createRowsPerCol;

            return rightRect.x + 16.0f + static_cast<float>(row / createRowsPerCol) * kCreateColW;
        
}

float AppContext::tf_createRowY(TickFrame& tf, int row) const {
    auto& compactForm = tf.compactForm; (void)compactForm;
    auto& rightRect = tf.rightRect; (void)rightRect;
    auto& createRowsPerCol = tf.createRowsPerCol; (void)createRowsPerCol;
    auto& createRowH = tf.createRowH; (void)createRowH;

            return rightRect.y + (compactForm ? 72.0f : 76.0f) + static_cast<float>(row % createRowsPerCol) * createRowH;
        
}

SDL_FRect AppContext::tf_createPrevRect(TickFrame& tf, int row) const {
    auto& createBtnH = tf.createBtnH; (void)createBtnH;
    auto createColX = [&](int row) -> float { return tf_createColX(tf, row); };
    auto createRowY = [&](int row) -> float { return tf_createRowY(tf, row); };
 return SDL_FRect{createColX(row) + 92.0f, createRowY(row), 26.0f, createBtnH}; 
}

SDL_FRect AppContext::tf_createNextRect(TickFrame& tf, int row) const {
    auto& createBtnH = tf.createBtnH; (void)createBtnH;
    auto createColX = [&](int row) -> float { return tf_createColX(tf, row); };
    auto createRowY = [&](int row) -> float { return tf_createRowY(tf, row); };
 return SDL_FRect{createColX(row) + 234.0f, createRowY(row), 26.0f, createBtnH}; 
}

SDL_FRect AppContext::tf_createPreviewRect(TickFrame& tf, float cellW, float cellH) const {
    auto& compactForm = tf.compactForm; (void)compactForm;
    auto& rightRect = tf.rightRect; (void)rightRect;
    auto& createOptionsRight = tf.createOptionsRight; (void)createOptionsRight;

            const float right = rightRect.x + rightRect.w - 12.0f;
            float scale = compactForm ? 1.5f : 2.0f;
            const float topY = rightRect.y + (compactForm ? 34.0f : 76.0f);
            const float maxH = std::max(cellH, (rightRect.y + rightRect.h - 24.0f) - topY);
            if (cellH * scale > maxH) scale = std::max(1.0f, std::floor((maxH / std::max(1.0f, cellH)) * 2.0f) * 0.5f);
            if (createOptionsRight + 8.0f + cellW * scale <= right) {
                const float x = std::max(createOptionsRight + 8.0f, right - cellW * scale - 4.0f);
                return SDL_FRect{x, topY, cellW * scale, cellH * scale};
            }
            const float smallScale = std::min(1.0f, 56.0f / std::max(1.0f, cellH));
            const float w = cellW * smallScale;
            const float h = cellH * smallScale;
            return SDL_FRect{right - w, rightRect.y + 8.0f, w, h};
        
}

SDL_FRect AppContext::tf_dlgChoiceRect(TickFrame& tf, int i) const {
    auto& dlgTwoCols = tf.dlgTwoCols; (void)dlgTwoCols;
    auto& dlgChoiceRows = tf.dlgChoiceRows; (void)dlgChoiceRows;
    auto& dlgChoiceH = tf.dlgChoiceH; (void)dlgChoiceH;
    auto& dlgChoiceStep = tf.dlgChoiceStep; (void)dlgChoiceStep;
    auto& dlgRect = tf.dlgRect; (void)dlgRect;

            if (!dlgTwoCols) {
                return SDL_FRect{dlgRect.x + 16.0f, dlgRect.y + 92.0f + static_cast<float>(i) * dlgChoiceStep, dlgRect.w - 32.0f, dlgChoiceH};
            }
            const float colW = (dlgRect.w - 40.0f) * 0.5f;
            const int col = i / dlgChoiceRows;
            const int row = i % dlgChoiceRows;
            return SDL_FRect{dlgRect.x + 16.0f + static_cast<float>(col) * (colW + 8.0f), dlgRect.y + 92.0f + static_cast<float>(row) * dlgChoiceStep, colW, dlgChoiceH};
        
}

std::vector<ShopSellEntry> AppContext::tf_buildSellableEntries(TickFrame& tf, int shopCurrencyId, int sellRatePercent) const {


            std::vector<ShopSellEntry> out;
            for (std::size_t i = 0; i < worldState.inventorySlots.size(); ++i) {
                const auto& opt = worldState.inventorySlots[i];
                if (!opt.has_value() || opt->itemId <= 0 || opt->amount <= 0) continue;
                if (opt->itemId == shopCurrencyId) continue;
                auto iit = itemCatalog.find(opt->itemId);
                const world::ItemSummary* def = (iit != itemCatalog.end()) ? &iit->second : nullptr;
                const int basePrice = def ? def->price : 1;
                const int payout = std::max(1, (basePrice * sellRatePercent) / 100);
                const bool bound = def ? def->boundOnPickup : false;
                out.push_back({static_cast<int>(i), *opt, def, payout, bound});
            }
            return out;
        
}

SDL_FRect AppContext::tf_dockSlotRect(TickFrame& tf, int i) const {
    auto& dockX = tf.dockX; (void)dockX;
    auto& dockY = tf.dockY; (void)dockY;

            // i: 0 ATK, 1-3 skills, 4 ULT, 5 Dash, 6 Pot, 7 Use, 8 Target
            float x = dockX + 12.0f;
            if (i == 0) return SDL_FRect{x, dockY + 6.0f, kDockBig, kDockBig};
            x += kDockBig + kDockGap;
            const float y = dockY + 6.0f + (kDockBig - kDockSlot);
            if (i <= 4) return SDL_FRect{x + static_cast<float>(i - 1) * (kDockSlot + kDockGap), y, kDockSlot, kDockSlot};
            x += 4.0f * (kDockSlot + kDockGap) - kDockGap + kDockGroupGap;
            if (i <= 6) return SDL_FRect{x + static_cast<float>(i - 5) * (kDockSlot + kDockGap), y, kDockSlot, kDockSlot};
            x += 2.0f * (kDockSlot + kDockGap) - kDockGap + kDockGroupGap;
            return SDL_FRect{x + static_cast<float>(i - 7) * (kDockSlot + kDockGap), y, kDockSlot, kDockSlot};
        
}

SDL_FRect AppContext::tf_hotbarSlotRect(TickFrame& tf, int idx) const {
    auto& hotbarFirst = tf.hotbarFirst; (void)hotbarFirst;
    auto& hotbarSlotSize = tf.hotbarSlotSize; (void)hotbarSlotSize;
    auto& hotbarGap = tf.hotbarGap; (void)hotbarGap;
    auto& hotbarX = tf.hotbarX; (void)hotbarX;
    auto& hotbarY = tf.hotbarY; (void)hotbarY;

            return SDL_FRect{hotbarX + 6.0f + static_cast<float>(idx - hotbarFirst) * (hotbarSlotSize + hotbarGap), hotbarY + 6.0f, hotbarSlotSize, hotbarSlotSize};
        
}

std::pair<std::string, int> AppContext::tf_dockSkill(TickFrame& tf, int i) const {


            const auto* wset = activeWeaponSet();
            if (i == 0) {
                if (wset) for (const auto& e : wset->entries) if (e.input == "LMB") return {"LMB", e.skillId};
                return {"LMB", 0};
            }
            if (i >= 1 && i <= 5) {
                const auto bar = skillBarSlots();
                const auto& bs = bar[static_cast<std::size_t>(i - 1)];
                return {bs.token, bs.skillId};
            }
            return {"", 0};
        
}
