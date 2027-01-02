#pragma once

#include "spark.h"
#include "engine/asset/AssetReference.h"
#include "engine/ecs/Prefab.h"
#include "engine/ecs/SceneOutlineItem.h"

namespace se::ecs
{
    struct PrefabRecord
    {
        asset::AssetReference<Prefab> prefab;
        Id entity;
        std::vector<Id> entities = {};
    };
    struct SceneRecord
    {
        std::string path = {};
        std::vector<Id> entities = {};
        std::vector<PrefabRecord> prefabs = {};
        std::vector<SceneOutlineItem> outline = {};
    };
}
