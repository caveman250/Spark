#pragma once

#if SPARK_EDITOR

#include "Blueprint.h"

namespace se::asset::builder
{
    class GraphShaderBlueprint : public Blueprint
    {
    public:
        std::regex GetFilePattern() const override;
        std::vector<BuiltAsset> BuildAsset(const std::string& path, const std::string& outputPath) const override;
    };
}

#endif
