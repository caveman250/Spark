#pragma once

#include "spark.h"
#include "engine/ecs/Component.h"
#include "engine/geo/OBB.h"
#include "engine/geo/Sphere.h"

#include <set>

namespace se::geo::singleton_components
{
    enum class ColliderShape
    {
        Box,
        Sphere
    };

    enum class ColliderBody
    {
        None,
        Kinematic,
        Dynamic
    };

    struct ColliderRecord
    {
        bool dynamic = false;
        bool isStatic = true;
        ColliderShape shape = ColliderShape::Box;
        ColliderBody body = ColliderBody::None;
        OBB obb = {};
        Sphere sphere = {};
        math::Vec3 pos = {};
        math::Mat4 worldTransform = {};
        math::Mat4 parentWorldTransform = {};
        string::Symbol channel = {};
        std::vector<ecs::Id> collisions = {};
        std::vector<ecs::Id> entered = {};
        bool pushed = false;
    };

    struct ColliderPair
    {
        ecs::Id entityA = {};
        ecs::Id entityB = {};
        ColliderRecord* a = nullptr;
        ColliderRecord* b = nullptr;
    };

    using ContactKey = std::array<uint64_t, 4>;

    struct CollisionComponent : ecs::Component
    {
        SPARK_SINGLETON_COMPONENT()

        std::map<ecs::Id, ColliderRecord> colliders = {};
        std::vector<ColliderPair> pairs = {};
        std::set<ContactKey> previousContacts = {};
        std::set<ContactKey> contacts = {};
        std::mutex mutex = {};
    };
}
