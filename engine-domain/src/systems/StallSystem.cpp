#include "morgana/domain/systems/BuiltInSystems.hpp"

#include "morgana/domain/sim/OptionalModules.hpp"

#include <algorithm>
#include <cctype>
#include <limits>
#include <string>
#include <vector>

namespace morgana::domain::systems {

namespace {

constexpr int kMaxStallPrice = 100'000'000;
constexpr size_t kMaxStallTitle = 24;

std::string lowerCopy(std::string_view s) {
    std::string out(s);
    for (auto& ch : out) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    return out;
}

bool equalsIgnoreCase(std::string_view a, std::string_view b) noexcept {
    if (a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); ++i) {
        if (std::tolower(static_cast<unsigned char>(a[i])) != std::tolower(static_cast<unsigned char>(b[i]))) return false;
    }
    return true;
}

std::optional<int> parseIntStrict(std::string_view s) {
    if (s.empty()) return std::nullopt;
    size_t i = 0;
    if (s[0] == '-' || s[0] == '+') { if (s.size() == 1) return std::nullopt; i = 1; }
    int64_t val = 0;
    for (; i < s.size(); ++i) {
        if (s[i] < '0' || s[i] > '9') return std::nullopt;
        val = val * 10 + (s[i] - '0');
        if (val > static_cast<int64_t>(std::numeric_limits<int>::max()) + 1) return std::nullopt;
    }
    if (s[0] == '-') val = -val;
    return static_cast<int>(val);
}

game::StallView stallViewOf(std::string_view viewerId, const entity::CharacterState& owner, const sim::Stall& stall) {
    game::StallView v;
    v.ownerName = owner.name;
    v.title = stall.title;
    v.own = (owner.id == viewerId);
    v.open = stall.open;
    for (size_t i = 0; i < stall.listings.size(); ++i) {
        const auto& l = stall.listings[i];
        v.goods.push_back(game::StallGood{static_cast<int>(i + 1), l.stack.itemId, l.stack.plus, l.stack.amount, l.unitPrice});
    }
    return v;
}

void showOwnStall(sim::WorldSimulation& sim, const entity::CharacterState& player, std::vector<sim::WorldSimulationEvent>& out) {
    auto sit = sim.stalls.find(player.id);
    if (sit == sim.stalls.end()) return;
    auto pit = sim.players.find(player.id);
    const auto& owner = pit != sim.players.end() ? pit->second : player;
    out.push_back(sim::ev::StallViewed{player.id, stallViewOf(player.id, owner, sit->second)});
}

void closeStall(sim::WorldSimulation& sim, std::string_view characterId, std::vector<sim::WorldSimulationEvent>& out) {
    const std::string cid(characterId);
    auto sit = sim.stalls.find(cid);
    if (sit == sim.stalls.end()) return;
    const auto stall = sit->second;
    sim.stalls.erase(sit);
    auto pit = sim.players.find(cid);
    if (pit != sim.players.end()) {
        if (stall.open) out.push_back(sim::ev::CharacterUpdated{pit->second});
        out.push_back(sim::ev::StallViewed{cid, game::StallView{pit->second.name, stall.title, true, false, {}}});
    }
}

const entity::CharacterState* stallOwnerFor(
    const sim::WorldSimulation& sim, const entity::CharacterState& buyer,
    std::string_view name, const game::StallDefinition& rules
) {
    if (name.empty()) return nullptr;
    const entity::CharacterState* owner = nullptr;
    for (const auto& [_, p] : sim.players) {
        if (equalsIgnoreCase(p.name, name)) { owner = &p; break; }
    }
    if (!owner || owner->id == buyer.id || !isStalled(sim, owner->id)) return nullptr;
    const auto dist = sim.tileDistanceAcross(buyer, *owner);
    return (dist.has_value() && *dist <= rules.rangeTiles) ? owner : nullptr;
}

void describeListings(
    const sim::WorldSimulation& sim, const sim::Stall& stall,
    const entity::CharacterState& to, std::vector<sim::WorldSimulationEvent>& out
) {
    for (size_t i = 0; i < stall.listings.size(); ++i) {
        const auto& l = stall.listings[i];
        auto dit = sim.items.find(l.stack.itemId);
        const std::string name = dit != sim.items.end() ? dit->second.name : ("item " + std::to_string(l.stack.itemId));
        const std::string plus = l.stack.plus > 0 ? (" +" + std::to_string(l.stack.plus)) : "";
        out.push_back(sim.tellPlayer(
            to, std::to_string(i + 1) + ". " + std::to_string(l.stack.amount) + " x " + name + plus +
                " at " + std::to_string(l.unitPrice) + " each", "INFO"
        ));
    }
}

void buyFromStall(
    sim::WorldSimulation& sim, const entity::CharacterState& buyer,
    const std::vector<std::string>& parts, const game::StallDefinition& rules,
    std::vector<sim::WorldSimulationEvent>& out
) {
    auto say = [&](std::string text, std::string cat = "WARN") { out.push_back(sim.tellPlayer(buyer, std::move(text), std::move(cat))); };
    if (buyer.isGhost || isStalled(sim, buyer.id)) { say("You cannot buy right now."); return; }
    const std::string sellerName = parts.size() >= 3 ? parts[2] : "";
    const auto* sellerPtr = stallOwnerFor(sim, buyer, sellerName, rules);
    if (!sellerPtr) { say("No open stall by that name is within reach."); return; }
    auto seller = *sellerPtr;
    auto& stall = sim.stalls.at(seller.id);
    if (parts.size() < 4) { say("Usage: /stall buy <player> <number> [units]"); return; }
    const auto numOpt = parseIntStrict(parts[3]);
    if (!numOpt.has_value()) { say("Usage: /stall buy <player> <number> [units]"); return; }
    const int idx = *numOpt - 1;
    if (idx < 0 || static_cast<size_t>(idx) >= stall.listings.size()) { say("That stall has no such listing."); return; }
    auto listing = stall.listings[static_cast<size_t>(idx)];
    const int units = std::max(1, parts.size() >= 5 ? parseIntStrict(parts[4]).value_or(1) : 1);
    auto dit = sim.items.find(listing.stack.itemId);
    if (dit == sim.items.end()) return;
    const auto& def = dit->second;

    const auto held = seller.inventory.getSlot(listing.slotIndex);
    if (!held.has_value() || held->itemId != listing.stack.itemId || held->amount < listing.stack.amount) {
        stall.listings.erase(stall.listings.begin() + idx);
        say("That listing is no longer available.");
        return;
    }
    if (units > listing.stack.amount) { say("Only " + std::to_string(listing.stack.amount) + " are for sale."); return; }
    const int64_t total = static_cast<int64_t>(listing.unitPrice) * units;
    if (total > kMaxStallPrice) { say("That is too much to buy at once."); return; }
    auto cit = sim.items.find(rules.currencyItemId);
    if (cit == sim.items.end()) return;
    const auto& currency = cit->second;
    auto afterPay = buyer.inventory.removeByItemId(currency.id, static_cast<int>(total));
    if (!afterPay.has_value()) { say("You need " + std::to_string(total) + " " + currency.name + " for that."); return; }
    auto sellerRem = seller.inventory.removeFromSlot(listing.slotIndex, units);
    if (!sellerRem.has_value()) { say("That listing is no longer available."); return; }
    const auto received = afterPay->addStack(def, sellerRem->second);
    if (received.overflowAmount > 0) { say("Your bag is too full for that."); return; }
    const auto paid = sellerRem->first.addItem(currency, static_cast<int>(total));
    if (paid.overflowAmount > 0) { say("The seller's bag is too full to take payment."); return; }

    auto newBuyer = buyer;
    newBuyer.inventory = received.updatedInventory;
    seller.inventory = paid.updatedInventory;
    sim.players[newBuyer.id] = newBuyer;
    sim.players[seller.id] = seller;
    const int left = listing.stack.amount - units;
    if (left <= 0) stall.listings.erase(stall.listings.begin() + idx);
    else stall.listings[static_cast<size_t>(idx)].stack.amount = left;
    out.push_back(sim::ev::CharacterUpdated{newBuyer});
    out.push_back(sim::ev::CharacterUpdated{seller});
    out.push_back(sim::ev::StallViewed{newBuyer.id, stallViewOf(newBuyer.id, seller, stall)});
    out.push_back(sim::ev::StallViewed{seller.id, stallViewOf(seller.id, seller, stall)});
    out.push_back(sim.tellPlayer(newBuyer, "Bought " + std::to_string(units) + " x " + def.name + " from " + seller.name + " for " + std::to_string(total) + " " + currency.name + ".", "GOOD"));
    out.push_back(sim.tellPlayer(seller, newBuyer.name + " bought " + std::to_string(units) + " x " + def.name + " for " + std::to_string(total) + " " + currency.name + ".", "GOOD"));
}

class StallSystemImpl final
    : public sim::ActionGate, public sim::ActivityInterrupter, public sim::ChatCommandHandler, public sim::GameSystem {
public:
    std::string_view key() const noexcept override { return sim::optionalModuleKey(sim::OptionalModule::STALLS); }

    bool blocks(sim::WorldSimulation& sim, std::string_view characterId, sim::PlayerActivity) override {
        return isStalled(sim, characterId);
    }

    void interrupt(sim::WorldSimulation& sim, std::string_view characterId, std::vector<sim::WorldSimulationEvent>& out) override {
        closeStall(sim, characterId, out);
    }

    bool handle(
        sim::WorldSimulation& sim, const entity::CharacterState& player,
        const std::vector<std::string>& parts, std::vector<sim::WorldSimulationEvent>& out
    ) override {
        if (parts.empty() || lowerCopy(parts[0]) != "stall") return false;
        const auto& rulesOpt = sim.game.definition().stall;
        if (!rulesOpt.has_value() || !rulesOpt->enabled) {
            out.push_back(sim.tellPlayer(player, "Stalls are not available here.", "WARN"));
            return true;
        }
        const auto& rules = *rulesOpt;
        auto say = [&](std::string text, std::string cat = "INFO") { out.push_back(sim.tellPlayer(player, std::move(text), std::move(cat))); };
        if (!player.isAlive(sim.game.lifeVitalId())) return true;
        const std::string sub = parts.size() >= 2 ? lowerCopy(parts[1]) : "";
        auto sit = sim.stalls.find(player.id);
        if (sub == "add") {
            if (sit != sim.stalls.end() && sit->second.open) { say("Close your stall before changing it.", "WARN"); return true; }
            if (parts.size() < 4) { say("Usage: /stall add <bag slot> <price each> [units]", "WARN"); return true; }
            const auto slotOpt = parseIntStrict(parts[2]);
            const auto priceOpt = parseIntStrict(parts[3]);
            if (!slotOpt.has_value() || !priceOpt.has_value()) { say("Usage: /stall add <bag slot> <price each> [units]", "WARN"); return true; }
            const int slot = *slotOpt - 1;
            const int price = *priceOpt;
            const auto held = player.inventory.getSlot(slot);
            if (!held.has_value()) { say("There is nothing in that bag slot.", "WARN"); return true; }
            auto dit = sim.items.find(held->itemId);
            if (dit == sim.items.end()) return true;
            const int units = std::clamp(parts.size() >= 5 ? parseIntStrict(parts[4]).value_or(held->amount) : held->amount, 1, held->amount);
            auto& stall = sim.stalls[player.id];
            if (stall.title.empty()) stall.title = player.name + "'s Stall";
            bool dup = false;
            for (const auto& l : stall.listings) { if (l.slotIndex == slot) { dup = true; break; } }
            if (price < 1 || price > kMaxStallPrice) say("The price must be 1 to " + std::to_string(kMaxStallPrice) + ".", "WARN");
            else if (dit->second.boundOnPickup) say(dit->second.name + " is bound to you and cannot be sold.", "WARN");
            else if (dup) say("That bag slot is already on your stall.", "WARN");
            else if (static_cast<int>(stall.listings.size()) >= rules.maxListings) say("A stall holds at most " + std::to_string(rules.maxListings) + " goods.", "WARN");
            else {
                auto copyStack = *held;
                copyStack.amount = units;
                stall.listings.push_back(sim::StallListing{slot, copyStack, price});
                say("Listed " + std::to_string(units) + " x " + dit->second.name + " at " + std::to_string(price) + " each (" +
                    std::to_string(stall.listings.size()) + "/" + std::to_string(rules.maxListings) + ").", "GOOD");
                showOwnStall(sim, player, out);
            }
        } else if (sub == "remove") {
            if (sit != sim.stalls.end() && sit->second.open) { say("Close your stall before changing it.", "WARN"); return true; }
            const int idx = (parts.size() >= 3 ? parseIntStrict(parts[2]).value_or(0) : 0) - 1;
            if (sit == sim.stalls.end() || idx < 0 || static_cast<size_t>(idx) >= sit->second.listings.size()) { say("You have no such listing.", "WARN"); return true; }
            sit->second.listings.erase(sit->second.listings.begin() + idx);
            say("Listing removed.");
            showOwnStall(sim, player, out);
        } else if (sub == "list") {
            if (sit == sim.stalls.end() || sit->second.listings.empty()) { say("Your stall is empty. Use /stall add <bag slot> <price each>."); return true; }
            say(std::string("Your stall (") + (sit->second.open ? "open" : "closed") + "):");
            describeListings(sim, sit->second, player, out);
            showOwnStall(sim, player, out);
        } else if (sub == "open") {
            if (sit == sim.stalls.end() || sit->second.listings.empty()) { say("Add goods first with /stall add <bag slot> <price each>.", "WARN"); return true; }
            if (sit->second.open) { say("Your stall is already open.", "WARN"); return true; }
            if (!rules.mapIds.empty() && !rules.mapIds.contains(player.position.mapId)) { say("You cannot open a stall on this map.", "WARN"); return true; }
            if (player.isGhost || player.isCasting()) return true;
            std::string typed;
            for (size_t i = 2; i < parts.size(); ++i) { if (!typed.empty()) typed.push_back(' '); typed += parts[i]; }
            if (typed.size() > kMaxStallTitle) typed.resize(kMaxStallTitle);
            if (!typed.empty()) sit->second.title = typed;
            sit->second.open = true;
            out.push_back(sim::ev::CharacterUpdated{player});
            say("Your stall \"" + sit->second.title + "\" is open. You cannot move until you /stall close.", "GOOD");
            showOwnStall(sim, player, out);
        } else if (sub == "close") {
            if (sit == sim.stalls.end()) say("You have no stall.", "WARN");
            else { closeStall(sim, player.id, out); say("Your stall is closed."); }
        } else if (sub == "view") {
            const auto* target = stallOwnerFor(sim, player, parts.size() >= 3 ? parts[2] : "", rules);
            if (!target) { say("No open stall by that name is within reach.", "WARN"); return true; }
            const auto& theirs = sim.stalls.at(target->id);
            out.push_back(sim::ev::StallViewed{player.id, stallViewOf(player.id, *target, theirs)});
            say(theirs.title + " (" + target->name + "):");
            describeListings(sim, theirs, player, out);
            say("Buy with /stall buy " + target->name + " <number> [units].");
        } else if (sub == "buy") {
            buyFromStall(sim, player, parts, rules, out);
        } else {
            say("Stall commands: add, remove, list, open, close, view <player>, buy <player> <number> [units].");
        }
        return true;
    }
};

} // namespace

bool isStalled(const sim::WorldSimulation& sim, std::string_view characterId) {
    auto it = sim.stalls.find(std::string(characterId));
    return it != sim.stalls.end() && it->second.open;
}

std::shared_ptr<sim::SystemObject> makeStallSystem() {
    static auto inst = std::make_shared<StallSystemImpl>();
    return inst;
}

} // namespace morgana::domain::systems
