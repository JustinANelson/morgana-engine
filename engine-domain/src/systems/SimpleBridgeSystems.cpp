#include "morgana/domain/systems/BuiltInSystems.hpp"

#include "morgana/domain/sim/MasteryPhysicsSwarmOps.hpp"
#include "morgana/domain/sim/OptionalModules.hpp"

namespace morgana::domain::systems {

namespace {

class LifeskillSystemImpl final : public sim::GameSystem {
public:
    std::string_view key() const noexcept override {
        return sim::optionalModuleKey(sim::OptionalModule::LIFESKILL_MASTERY);
    }
};

class PhysicsSystemImpl final : public sim::TickParticipant, public sim::GameSystem {
public:
    std::string_view key() const noexcept override {
        return sim::optionalModuleKey(sim::OptionalModule::KINEMATIC_PHYSICS);
    }
    sim::TickStage stage() const noexcept override { return sim::TickStage::AFTER_NPCS; }

    void onTick(sim::WorldSimulation& sim, std::vector<sim::WorldSimulationEvent>& out) override {
        sim::stepKinematicPhysics(sim, out);
    }
};

class SwarmSystemImpl final : public sim::TickParticipant, public sim::GameSystem {
public:
    std::string_view key() const noexcept override {
        return sim::optionalModuleKey(sim::OptionalModule::SWARM);
    }
    sim::TickStage stage() const noexcept override { return sim::TickStage::AFTER_NPCS; }

    void onTick(sim::WorldSimulation& sim, std::vector<sim::WorldSimulationEvent>& out) override {
        sim::tickSwarms(sim, out);
    }
};

class TrainingSystemImpl final : public sim::TickParticipant, public sim::GameSystem {
public:
    std::string_view key() const noexcept override {
        return sim::optionalModuleKey(sim::OptionalModule::MASTERY_TRAINING);
    }
    sim::TickStage stage() const noexcept override { return sim::TickStage::AFTER_EVENTS; }

    void onTick(sim::WorldSimulation& sim, std::vector<sim::WorldSimulationEvent>& out) override {
        sim::tickOnlineAfkTraining(sim, out);
    }
};

} // namespace

std::shared_ptr<sim::SystemObject> makeLifeskillSystem() {
    static auto inst = std::make_shared<LifeskillSystemImpl>();
    return inst;
}

std::shared_ptr<sim::SystemObject> makePhysicsSystem() {
    static auto inst = std::make_shared<PhysicsSystemImpl>();
    return inst;
}

std::shared_ptr<sim::SystemObject> makeSwarmSystem() {
    static auto inst = std::make_shared<SwarmSystemImpl>();
    return inst;
}

std::shared_ptr<sim::SystemObject> makeTrainingSystem() {
    static auto inst = std::make_shared<TrainingSystemImpl>();
    return inst;
}

} // namespace morgana::domain::systems
