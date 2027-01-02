#pragma once

#include "spark.h"
#include "engine/asset/texture/Texture.h"
#include "engine/render/preview/SceneCapture.h"

#include <deque>

namespace se::editor::thumbnails
{
    class ThumbnailCache
    {
    public:
        std::shared_ptr<asset::Texture> Get(const std::string& path) const;
        bool Contains(const std::string& path) const;
        void Request(const std::string& path);
        void Invalidate(const std::string& path);
        void CancelPending();
        void Render();

    private:
        struct Entry
        {
            std::shared_ptr<asset::Texture> texture = nullptr;
            std::vector<std::string> dependencies = {};
            std::time_t stamp = 0;
            bool queued = false;
            bool forced = false;
        };

        void Enqueue(const std::string& path, Entry& entry);
        void FinishCapture();
        bool StartCapture(const std::string& path, Entry& entry);

        std::unordered_map<std::string, Entry> m_Entries = {};
        std::deque<std::string> m_Queue = {};
        render::preview::SceneCapture m_Capture = render::preview::SceneCapture({ 256, 256 });
        std::shared_ptr<render::FrameBufferReadback> m_Readback = nullptr;
        std::string m_CapturePath = {};
        math::Vec4 m_CaptureBackground = {};
    };
}
