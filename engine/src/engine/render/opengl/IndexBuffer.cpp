#include "IndexBuffer.h"

#include "DeferredOpenGLOperations.h"
#include "engine/profiling/Profiler.h"

#if OPENGL_RENDERER

namespace se::render
{
    std::shared_ptr<IndexBuffer> IndexBuffer::CreateIndexBuffer(const asset::StaticMesh& mesh)
    {
        return std::make_shared<opengl::IndexBuffer>(mesh);
    }
}
namespace se::render::opengl
{
    IndexBuffer::IndexBuffer(const asset::StaticMesh& mesh)
        : render::IndexBuffer(mesh)
    {
    }

    IndexBuffer::~IndexBuffer()
    {
        Cleanup();
    }

    void IndexBuffer::CreatePlatformResource()
    {
        // may be released again before the deferred operation runs.
        DeferredOpenGLOperations::Get()->RunOrDefer([weak = weak_from_this()]()
        {
            if (const auto self = weak.lock())
            {
                self->CreateBuffers();
            }
        });
    }

    void IndexBuffer::CreateBuffers()
    {
        SPARK_PROFILE_FUNCTION();
        glGenBuffers(1, &m_Resource);
        GL_CHECK_ERROR()
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, m_Resource);
        GL_CHECK_ERROR()
        glBufferData(GL_ELEMENT_ARRAY_BUFFER, m_Indices.size() * sizeof(uint32_t), &m_Indices[0], GL_STATIC_DRAW);
        GL_CHECK_ERROR()
    }

    void IndexBuffer::Bind()
    {
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, m_Resource);
        GL_CHECK_ERROR()
    }

    void IndexBuffer::Cleanup()
    {
        // may run after this is destroyed.
        DeferredOpenGLOperations::Get()->RunOrDefer([resource = m_Resource]()
        {
            Cleanup(resource);
        });
        m_Resource = GL_INVALID_VALUE;
    }

    void IndexBuffer::Cleanup(GLuint resource)
    {
        if (resource != GL_INVALID_VALUE)
        {
            glDeleteBuffers(1, &resource);
            GL_CHECK_ERROR()
        }
    }
}

#endif
