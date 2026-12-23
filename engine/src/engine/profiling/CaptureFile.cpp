#include "spark.h"

#include "CaptureFile.h"

#include "engine/profiling/ProfilerProtocol.h"

#include <cstring>
#include <filesystem>
#include <iterator>

namespace se::profiling
{
    namespace
    {
        constexpr char FileMagic[4] = { 'S', 'P', 'R', 'F' };

        std::filesystem::path ToPath(const std::string& utf8)
        {
            return std::filesystem::path(std::u8string(utf8.begin(), utf8.end()));
        }
    }

    bool SaveCaptureFile(const std::string& path, const ProfilerSnapshot& snapshot)
    {
        CaptureUpdate capture;
        capture.durationNanoseconds = snapshot.durationNanoseconds;
        capture.frames = snapshot.frames;
        capture.events = snapshot.events;
        capture.threads = snapshot.threads;
        const auto payload = protocol::EncodeCaptureUpdate(capture);

        std::ofstream file(ToPath(path), std::ios::binary | std::ios::trunc);
        file.write(FileMagic, sizeof(FileMagic));
        file.write(reinterpret_cast<const char*>(&protocol::Version), sizeof(protocol::Version));
        file.write(reinterpret_cast<const char*>(payload.data()), static_cast<std::streamsize>(payload.size()));
        file.close();
        return !file.fail();
    }

    std::optional<ProfilerSnapshot> LoadCaptureFile(const std::string& path)
    {
        std::ifstream file(ToPath(path), std::ios::binary);
        char magic[sizeof(FileMagic)] = {};
        uint32_t version = 0;
        if (!file.read(magic, sizeof(magic)) || std::memcmp(magic, FileMagic, sizeof(magic)) != 0 ||
            !file.read(reinterpret_cast<char*>(&version), sizeof(version)) || version != protocol::Version)
        {
            return std::nullopt;
        }

        const std::string contents{ std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>() };
        CaptureUpdate capture;
        if (!protocol::DecodeCaptureUpdate(std::as_bytes(std::span(contents.data(), contents.size())), capture))
        {
            return std::nullopt;
        }

        return ProfilerSnapshot{ std::move(capture.events), std::move(capture.frames), std::move(capture.threads),
                                 capture.durationNanoseconds, true };
    }
}
