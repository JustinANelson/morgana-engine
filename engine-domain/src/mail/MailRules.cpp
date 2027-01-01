#include "morgana/domain/mail/MailRules.hpp"

#include <cctype>

namespace morgana::domain::mail {

namespace {

bool isBlank(std::string_view sv) noexcept {
    for (unsigned char c : sv) {
        if (std::isspace(c) == 0) return false;
    }
    return true;
}

} // namespace

std::optional<std::string> MailRules::textProblem(std::string_view subject, std::string_view body) {
    if (isBlank(subject)) return "A letter needs a subject.";
    if (static_cast<int>(subject.size()) > kMaxSubject) {
        return "The subject is too long (max " + std::to_string(kMaxSubject) + " characters).";
    }
    if (static_cast<int>(body.size()) > kMaxBody) {
        return "The letter is too long (max " + std::to_string(kMaxBody) + " characters).";
    }
    return std::nullopt;
}

std::optional<std::string> MailRules::attachmentProblem(const item::ItemDefinition* item) {
    if (!item) return "That item does not exist.";
    if (item->boundOnPickup) return item->name + " is bound to you and cannot be mailed.";
    return std::nullopt;
}

std::optional<std::pair<item::Inventory, item::ItemStack>> MailRules::takeAttachment(
    const item::Inventory& bag, int slotIndex, int amount) {
    if (amount <= 0) return std::nullopt;
    return bag.removeFromSlot(slotIndex, amount);
}

bool MailRules::hasRoom(const std::vector<entity::MailMessageDocument>& recipientMail, int maxInbox) noexcept {
    return static_cast<int>(recipientMail.size()) < maxInbox;
}

MailClaimResult MailRules::claim(const entity::MailMessageDocument& message,
                                 const item::Inventory& bag,
                                 const item::ItemDefinition* itemDef) {
    if (!message.attachedItem.has_value()) {
        return {false, bag, message, "This letter has nothing attached."};
    }
    if (message.claimed) {
        return {false, bag, message, "You already took that attachment."};
    }
    if (!itemDef) {
        return {false, bag, message, "The attached item no longer exists."};
    }
    const auto& stack = *message.attachedItem;
    if (bag.roomFor(*itemDef) < stack.amount) {
        return {false, bag, message,
                "Your bag is too full for " + itemDef->name + " x" + std::to_string(stack.amount) + "."};
    }
    auto result = bag.addStack(*itemDef, stack);
    if (result.overflowAmount > 0) {
        return {false, bag, message,
                "Your bag is too full for " + itemDef->name + " x" + std::to_string(stack.amount) + "."};
    }
    auto updated = message;
    updated.claimed = true;
    updated.read = true;
    return {true, std::move(result.updatedInventory), std::move(updated), ""};
}

bool MailRules::canDelete(const entity::MailMessageDocument& message) noexcept {
    return !message.attachedItem.has_value() || message.claimed;
}

} // namespace morgana::domain::mail
