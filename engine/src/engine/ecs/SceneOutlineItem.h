#pragma once

#include "spark.h"
#include "engine/reflect/Object.h"

namespace se::ecs
{
    struct SceneOutlineItem : reflect::ObjectBase
    {
        SPARK_CLASS()

        SPARK_MEMBER(Serialized)
        uint64_t entity = {};

        SPARK_MEMBER(Serialized)
        bool isPrefab = false;

        SPARK_MEMBER(Serialized)
        bool isFolder = false;

        SPARK_MEMBER(Serialized)
        std::string folderName = {};

        SPARK_MEMBER(Serialized)
        bool collapsed = false;

        SPARK_MEMBER(Serialized)
        int32_t parent = -1;
    };
}
