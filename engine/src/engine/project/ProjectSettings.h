#pragma once
#include "spark.h"
#include "engine/asset/AssetReference.h"
#include "engine/ecs/SceneSaveData.h"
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
    };
}
