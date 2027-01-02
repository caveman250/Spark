#pragma once
#include "spark.h"

#include <limits>

namespace se::io
{
    struct VFSMount
    {
        std::string fsPath;
        std::string vfsPath;
        bool visibleInEditor;
    };

    struct VFSFile
    {
        std::string dir = {};
        std::string fileName = {};
        std::string extension = {};
        std::string fullPath = {};
        bool isDirectory = false;
    };

    class VFS
    {
    public:
        static VFS& Get();

        void Mount(const std::string& fsPath, const std::string& vfsPath, bool visibleInEditor);
        void Unmount(const std::string& vfsPath);
        bool Exists(const std::string& path);
        std::optional<std::string> ResolveFSPath(const std::string& vfsPath, bool allowMissing);
        std::time_t GetLastModified(const std::string& path);

        std::string ReadText(const std::string& path);
        void WriteText(const std::string& path, const std::string& text);
        char* ReadBinary(const std::string& path, size_t& outSize, size_t maxSize = std::numeric_limits<size_t>::max());
        void WriteBinary(const std::string& path, char* data, size_t size);
        void Copy(const std::string& src, const std::string& dest);
        void Rename(const std::string& src, const std::string& dest);
        bool Delete(const std::string& path);
        void CreateFolder(const std::string& path);
        bool IsFolder(const std::string& path);

        void ForEachFile(const std::string& dirPath, bool recursive, const std::function<void(const VFSFile&)>& func, bool parallel = false, bool sorted = false);

        const std::vector<VFSMount>& GetMounts() const { return m_Mounts; }

    private:
#if SPARK_PLATFORM_WINDOWS
        static void FixWindowsPath(std::string& path);
#endif
        static bool IsMount(const std::string& path, const VFSMount& mount);
        std::string GetFSPath(const std::string& path, const VFSMount& mount);
        std::string GetVFSPath(const std::string& path);

        static VFS* s_Instance;

        std::vector<VFSMount> m_Mounts;
    };
}
