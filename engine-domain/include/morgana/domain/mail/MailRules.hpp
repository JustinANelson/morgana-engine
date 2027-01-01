#pragma once

#include "morgana/domain/entity/WorldDocuments.hpp"
#include "morgana/domain/item/ItemAndInventory.hpp"

#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace morgana::domain::mail {

struct MailClaimResult {
    bool taken = false;
    item::Inventory bag;
    entity::MailMessageDocument message;
    std::string reason;
};

// Pure rules for player mail matching MailRules.kt.
struct MailRules {
    static constexpr int kMaxSubject = 60;
    static constexpr int kMaxBody = 500;
    static constexpr int kMaxInbox = 50;

    static std::optional<std::string> textProblem(std::string_view subject, std::string_view body);
    static std::optional<std::string> attachmentProblem(const item::ItemDefinition* item);

    static std::optional<std::pair<item::Inventory, item::ItemStack>> takeAttachment(
        const item::Inventory& bag, int slotIndex, int amount);

    static bool hasRoom(const std::vector<entity::MailMessageDocument>& recipientMail,
                        int maxInbox = kMaxInbox) noexcept;

    static MailClaimResult claim(const entity::MailMessageDocument& message,
                                 const item::Inventory& bag,
                                 const item::ItemDefinition* itemDef);

    static bool canDelete(const entity::MailMessageDocument& message) noexcept;
};

} // namespace morgana::domain::mail
