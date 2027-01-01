#include "ProjectSettings.h"

#include "engine/io/VFS.h"
#include "engine/reflect/Util.h"

namespace se::project
{
    ProjectSettings& ProjectSettings::Get()
    {
        static ProjectSettings ret = {};
        static bool init = false;
        if (!init)
        {
            if (io::VFS::Get().Exists("/config/project_settings.sass"))
            {
                auto db = asset::binary::Database::Load("/config/project_settings.sass", true);
                ret = reflect::DeserialiseType<ProjectSettings>(db);
            }
            init = true;
        }
        return ret;
    }

    MultiplayerSettings& MultiplayerSettings::Get()
    {
        static MultiplayerSettings ret = {};
        static bool init = false;
        if (!init)
        {
            if (io::VFS::Get().Exists("/config/multiplayer_settings.sass"))
            {
                auto db = asset::binary::Database::Load("/config/multiplayer_settings.sass", true);
                ret = reflect::DeserialiseType<MultiplayerSettings>(db);
            }
            init = true;
        }
        return ret;
    }
}
