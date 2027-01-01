#pragma once

#include "morgana/domain/SchemaReflect.hpp"

#include <tuple>

namespace morgana::domain::sim {

struct KinematicBody {
    static constexpr const char* schemaDefName() noexcept { return "com.morgana.domain.sim.KinematicBody"; }

    float vx = 0.0f;
    float vy = 0.0f;
    float altitudePx = 0.0f;
    bool grounded = true;
    bool onLadder = false;
    int coyoteTicksLeft = 0;
    int jumpBufferTicksLeft = 0;
    int airJumpsUsed = 0;
    int dropThroughTicks = 0;
    float inputX = 0.0f;
    float inputY = 0.0f;
    int inputHoldTicks = 0;

    bool operator==(const KinematicBody&) const = default;

    static constexpr auto schemaFields() noexcept {
        return std::make_tuple(
            schema::field("vx", &KinematicBody::vx),
            schema::field("vy", &KinematicBody::vy),
            schema::field("altitudePx", &KinematicBody::altitudePx),
            schema::field("grounded", &KinematicBody::grounded),
            schema::field("onLadder", &KinematicBody::onLadder),
            schema::field("coyoteTicksLeft", &KinematicBody::coyoteTicksLeft),
            schema::field("jumpBufferTicksLeft", &KinematicBody::jumpBufferTicksLeft),
            schema::field("airJumpsUsed", &KinematicBody::airJumpsUsed),
            schema::field("dropThroughTicks", &KinematicBody::dropThroughTicks),
            schema::field("inputX", &KinematicBody::inputX),
            schema::field("inputY", &KinematicBody::inputY),
            schema::field("inputHoldTicks", &KinematicBody::inputHoldTicks)
        );
    }
};

} // namespace morgana::domain::sim
