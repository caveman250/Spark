#pragma once
#include "spark.h"
#include "engine/asset/AssetReference.h"
#include "engine/ecs/SceneSaveData.h"
#include "engine/math/IntVec2.h"
#include "engine/math/Vec3.h"
#include "engine/reflect/Object.h"

namespace se::project
{
    struct ProjectSettings : reflect::ObjectBase
    {
        SPARK_CLASS()

        static ProjectSettings& Get();

        SPARK_MEMBER(Serialized)
        asset::AssetReference<ecs::SceneSaveData> defaultEditorMap = {};

        SPARK_MEMBER(Serialized)
        asset::AssetReference<ecs::SceneSaveData> defaultGameMap = {};

        SPARK_MEMBER(Serialized)
        int simulationTickRate = 60;

        SPARK_MEMBER(Serialized)
        math::Vec3 gravity = { 0.f, -9.81f, 0.f };
    };

    struct MultiplayerSettings : reflect::ObjectBase
    {
        SPARK_CLASS()

        static MultiplayerSettings& Get();

        SPARK_MEMBER(Serialized)
        math::IntVec2 multiplayerClientWindowSize = { 1280, 720 };
    };
}
