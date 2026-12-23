#pragma once

#include "spark.h"

namespace se::render
{
    class Material;
}

namespace se::render::util
{
    bool MaterialUsesSkinning(Material& material);
}
