#pragma once

#include "ParticleEmitter.h"
#include "engine/asset/Asset.h"

namespace se::particles
{
    class ParticleSystem : public asset::Asset
    {
        SPARK_CLASS()
    public:
        SPARK_MEMBER(Serialized)
        std::vector<ParticleEmitter> m_Emitters = {};
    };
}
