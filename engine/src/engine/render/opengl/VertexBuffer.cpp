#include "VertexBuffer.h"
#if OPENGL_RENDERER
#include "DeferredOpenGLOperations.h"
#include "engine/math/Vec3.h"

namespace se::render
{
    std::shared_ptr<VertexBuffer> VertexBuffer::CreateVertexBuffer(const asset::StaticMesh& mesh)
    {
        return std::make_shared<opengl::VertexBuffer>(mesh);
    }

    std::shared_ptr<VertexBuffer> VertexBuffer::CreateVertexBuffer(const std::vector<debug::Line>& lines)
    {
        return std::make_shared<opengl::VertexBuffer>(lines);
    }
}

namespace se::render::opengl
{
    VertexBuffer::VertexBuffer(const asset::StaticMesh& mesh)
    : render::VertexBuffer(mesh)
    {

    }

    VertexBuffer::VertexBuffer(const std::vector<debug::Line>& lines)
    : render::VertexBuffer(lines)
    {

    }

    VertexBuffer::~VertexBuffer()
    {
        Cleanup();
    }

    void VertexBuffer::CreatePlatformResource()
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

    void VertexBuffer::CreateBuffers()
    {
        SPARK_PROFILE_FUNCTION();
        Cleanup();

        glGenVertexArrays(1, &m_VertexArrayID);
        GL_CHECK_ERROR()
        glBindVertexArray(m_VertexArrayID);
        GL_CHECK_ERROR()

        GLuint loc = 0;
        for (const auto& [usage, stream] : m_VertexStreams)
        {
            glGenBuffers(1, &m_GlResources[usage]);
            GL_CHECK_ERROR()
            glBindBuffer(GL_ARRAY_BUFFER, m_GlResources[usage]);
            GL_CHECK_ERROR()
            glBufferData(GL_ARRAY_BUFFER, stream.GetElementCount() * sizeof(float), stream.GetData(), GL_STATIC_DRAW);
            GL_CHECK_ERROR()

            glEnableVertexAttribArray(loc);
            GL_CHECK_ERROR()
            if (stream.IsInteger())
            {
                glVertexAttribIPointer(loc, stream.stride, GL_INT, 0, nullptr);
            }
            else
            {
                glVertexAttribPointer(loc, stream.stride, GL_FLOAT, GL_FALSE, 0, nullptr);
            }
            GL_CHECK_ERROR()
            ++loc;
        }
    }

    void VertexBuffer::Bind()
    {
        glBindVertexArray(m_VertexArrayID);
        GL_CHECK_ERROR()
    }

    void VertexBuffer::Unbind()
    {
    }

    void VertexBuffer::Cleanup()
    {
        std::vector<GLuint> resources = {};
        resources.reserve(m_GlResources.size());
        for (const auto& resource : m_GlResources | std::views::values)
        {
            resources.push_back(resource);
        }

        // may run after this is destroyed.
        DeferredOpenGLOperations::Get()->RunOrDefer([vertexArrayId = m_VertexArrayID, resources]()
        {
            Cleanup(vertexArrayId, resources);
        });
        m_VertexArrayID = GL_INVALID_VALUE;
        m_GlResources.clear();
    }

    void VertexBuffer::Cleanup(GLuint vertexArrayId,
        const std::vector<GLuint>& resources)
    {
        if (vertexArrayId != GL_INVALID_VALUE)
        {
            glDeleteVertexArrays(1, &vertexArrayId);
            GL_CHECK_ERROR()
        }
        for (const auto& resource : resources)
        {
            glDeleteBuffers(1, &resource);
            GL_CHECK_ERROR()
        }
    }
}
#endif
