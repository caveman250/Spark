#pragma once

#include "spark.h"
#include "DirLight.h"
#include "PointLight.h"
#include "SpotLight.h"
#include "RectLight.h"

namespace se
{
    struct LightSetup
    {
        std::vector<render::DirLight> dirLights;
        std::vector<render::PointLight> pointLights;
        std::vector<render::SpotLight> spotLights;
        std::vector<render::RectLight> rectLights;

        void Reset()
        {
            dirLights.clear();
            pointLights.clear();
            spotLights.clear();
            rectLights.clear();
        }

        bool operator==(const LightSetup& rhs) const
        {
            return dirLights.size() == rhs.dirLights.size() && pointLights.size() == rhs.pointLights.size()
                && spotLights.size() == rhs.spotLights.size() && rectLights.size() == rhs.rectLights.size();
        }
    };
}
