#include "Classes.generated.h"
#include "engine/asset/builder/AssetBuilder.h"

int main(int argc, char* argv[])
{
    if (argc < 2)
    {
        se::debug::Log::Error("No file supplied! aborting.");
        return -1;
    }
    if (argc < 3)
    {
        se::debug::Log::Error("No output path supplied! aborting.");
        return -1;
    }
    se::engine_InitClassReflection();
    if (!se::asset::builder::AssetBuilder::IsRelevantFile(argv[1]))
    {
        se::debug::Log::Error("Unsupported asset type! aborting.");
        return -1;
    }
    se::asset::builder::AssetBuilder::ProcessAsset(argv[1], argv[2]);
}
