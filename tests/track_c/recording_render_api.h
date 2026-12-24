#pragma once

#include "RoxRender/IRoxRenderAPI.h"

#include <cstring>
#include <set>
#include <vector>

namespace rox_track_c_test
{

class RecordingRenderAPI final : public RoxRender::IRoxRenderAPI
{
public:
    struct CreatedTextureCall
    {
        bool isCubemap = false;
        uint width = 0;
        uint height = 0;
        RoxRender::RoxTexture::COLOR_FORMAT inputFormat = RoxRender::RoxTexture::COLOR_RGBA;
        RoxRender::RoxTexture::COLOR_FORMAT outputFormat = RoxRender::RoxTexture::COLOR_RGBA;
        int mipCount = 0;
        std::vector<const void*> dataPtrs;
        std::vector<unsigned char> face0Bytes;
    };

    struct UpdatedTextureCall
    {
        int idx = -1;
        uint x = 0;
        uint y = 0;
        uint width = 0;
        uint height = 0;
        int mip = 0;
        std::vector<unsigned char> bytes;
    };

    struct GetTextureDataCall
    {
        int texture = -1;
        uint x = 0;
        uint y = 0;
        uint w = 0;
        uint h = 0;
        void* data = nullptr;
    };

    struct SetUniformCall
    {
        int uniformBuffer = -1;
        int idx = -1;
        std::vector<float> values;
    };

    struct VertexBufferCall
    {
        int id = -1;
        uint stride = 0;
        uint count = 0;
        RoxRender::RoxVBO::USAGE_HINT usage = RoxRender::RoxVBO::STATIC_DRAW;
    };

    struct IndexBufferCall
    {
        int id = -1;
        RoxRender::RoxVBO::INDEX_SIZE type = RoxRender::RoxVBO::INDEX_2D;
        uint count = 0;
        RoxRender::RoxVBO::USAGE_HINT usage = RoxRender::RoxVBO::STATIC_DRAW;
    };

    bool available = true;
    uint maxTextureDim = 4096;
    bool transformFeedbackSupported = true;
    bool getTextureDataResult = true;
    bool getVertexDataResult = true;
    bool getIndexDataResult = true;
    bool setProgramBinaryResultSuccess = true;
    bool getProgramBinaryResultSuccess = true;
    int nextTexId = 1;
    int nextShaderId = 1;
    int uniformBufferOffset = 100;
    int nextVboId = 1;
    int nextIboId = 1;

    std::set<RoxRender::RoxTexture::COLOR_FORMAT> unsupportedFormats;
    std::vector<RoxRender::RoxShader::Uniform> shaderUniforms;

    std::vector<CreatedTextureCall> createdTextures;
    std::vector<UpdatedTextureCall> updatedTextures;
    std::vector<GetTextureDataCall> getTextureDataCalls;
    std::vector<int> removedTextures;

    std::vector<int> createdShaders;
    std::vector<int> removedShaders;
    std::vector<int> createdUniformBuffers;
    std::vector<int> removedUniformBuffers;
    std::vector<SetUniformCall> setUniformCalls;
    std::vector<int> setBinaryShaderCalls;
    std::vector<int> getBinaryShaderCalls;

    std::vector<VertexBufferCall> createdVertexBuffers;
    std::vector<int> updatedVertexBuffers;
    std::vector<unsigned char> lastUpdatedVboBytes;
    std::vector<int> getVertexDataCalls;
    std::vector<int> removedVertexBuffers;
    std::vector<IndexBufferCall> createdIndexBuffers;
    std::vector<int> updatedIndexBuffers;
    std::vector<int> getIndexDataCalls;
    std::vector<int> removedIndexBuffers;
    std::vector<int> setVertexLayoutCalls;

    std::vector<State> appliedStates;
    std::vector<State> drawCalls;
    std::vector<TfState> tfCalls;

    bool isAvailable() const override { return available; }

    int createShader(const char*, const char*) override
    {
        const int id = nextShaderId++;
        createdShaders.push_back(id);
        return id;
    }

    uint getUniformsCount(int shader) override
    {
        if (shader < 0)
            return 0;
        return static_cast<uint>(shaderUniforms.size());
    }

    RoxRender::RoxShader::Uniform getUniform(int shader, int idx) override
    {
        if (shader < 0 || idx < 0 || idx >= static_cast<int>(shaderUniforms.size()))
            return RoxRender::RoxShader::Uniform();
        return shaderUniforms[static_cast<size_t>(idx)];
    }

    void removeShader(int shader) override
    {
        removedShaders.push_back(shader);
    }

    int createUniformBuffer(int shader) override
    {
        if (shader < 0)
            return -1;
        const int bufId = shader + uniformBufferOffset;
        createdUniformBuffers.push_back(bufId);
        return bufId;
    }

    void setUniform(int uniformBuffer, int idx, const float* buf, uint count) override
    {
        SetUniformCall call;
        call.uniformBuffer = uniformBuffer;
        call.idx = idx;
        if (buf && count > 0)
            call.values.assign(buf, buf + count);
        setUniformCalls.push_back(call);
    }

    void removeUniformBuffer(int uniformBuffer) override
    {
        removedUniformBuffers.push_back(uniformBuffer);
    }

    int createVertexBuffer(const void* data, uint stride, uint count,
                           RoxRender::RoxVBO::USAGE_HINT usage) override
    {
        const int id = nextVboId++;
        createdVertexBuffers.push_back(VertexBufferCall{id, stride, count, usage});
        if (data && stride > 0 && count > 0)
        {
            const unsigned char* bytes = static_cast<const unsigned char*>(data);
            lastUpdatedVboBytes.assign(bytes, bytes + static_cast<size_t>(stride) * static_cast<size_t>(count));
        }
        return id;
    }

    void setVertexLayout(int idx, RoxRender::RoxVBO::Layout) override
    {
        setVertexLayoutCalls.push_back(idx);
    }

    void updateVertexBuffer(int idx, const void* data) override
    {
        updatedVertexBuffers.push_back(idx);
        if (data)
        {
            for (size_t i = 0; i < createdVertexBuffers.size(); ++i)
            {
                if (createdVertexBuffers[i].id == idx)
                {
                    const size_t byteSize = static_cast<size_t>(createdVertexBuffers[i].stride) *
                                            static_cast<size_t>(createdVertexBuffers[i].count);
                    const unsigned char* bytes = static_cast<const unsigned char*>(data);
                    lastUpdatedVboBytes.assign(bytes, bytes + byteSize);
                    break;
                }
            }
        }
    }

    bool getVertexData(int idx, void*) override
    {
        getVertexDataCalls.push_back(idx);
        return getVertexDataResult;
    }

    void removeVertexBuffer(int idx) override
    {
        removedVertexBuffers.push_back(idx);
    }

    int createIndexBuffer(const void*, RoxRender::RoxVBO::INDEX_SIZE type, uint count,
                          RoxRender::RoxVBO::USAGE_HINT usage) override
    {
        const int id = nextIboId++;
        createdIndexBuffers.push_back(IndexBufferCall{id, type, count, usage});
        return id;
    }

    void updateIndexBuffer(int idx, const void*) override
    {
        updatedIndexBuffers.push_back(idx);
    }

    bool getIndexData(int idx, void*) override
    {
        getIndexDataCalls.push_back(idx);
        return getIndexDataResult;
    }

    void removeIndexBuffer(int idx) override
    {
        removedIndexBuffers.push_back(idx);
    }

    int createTexture(const void* data, uint width, uint height,
                      RoxRender::RoxTexture::COLOR_FORMAT& format, int mipCount) override
    {
        CreatedTextureCall call;
        call.isCubemap = false;
        call.width = width;
        call.height = height;
        call.inputFormat = format;
        call.outputFormat = format;
        call.mipCount = mipCount;
        call.dataPtrs.push_back(data);
        if (data && (format == RoxRender::RoxTexture::COLOR_BGRA || format == RoxRender::RoxTexture::COLOR_RGBA) && width > 0 && height > 0)
        {
            const int mips = (mipCount <= 0) ? 1 : mipCount;
            size_t totalBytes = 0;
            uint w = width;
            uint h = height;
            for (int m = 0; m < mips; ++m)
            {
                totalBytes += static_cast<size_t>(w) * static_cast<size_t>(h) * 4u;
                w = w > 1 ? w / 2 : 1;
                h = h > 1 ? h / 2 : 1;
            }
            const unsigned char* bytes = static_cast<const unsigned char*>(data);
            call.face0Bytes.assign(bytes, bytes + totalBytes);
        }
        createdTextures.push_back(call);
        return nextTexId++;
    }

    int createCubemap(const void* data[6], uint width,
                      RoxRender::RoxTexture::COLOR_FORMAT& format, int mipCount) override
    {
        CreatedTextureCall call;
        call.isCubemap = true;
        call.width = width;
        call.height = width;
        call.inputFormat = format;
        call.outputFormat = format;
        call.mipCount = mipCount;
        for (int i = 0; i < 6; ++i)
            call.dataPtrs.push_back(data ? data[i] : nullptr);
        if (data && data[0] && format == RoxRender::RoxTexture::COLOR_BGRA && width > 0)
        {
            const int mips = (mipCount <= 0) ? 1 : mipCount;
            size_t totalBytes = 0;
            uint w = width;
            for (int m = 0; m < mips; ++m)
            {
                totalBytes += static_cast<size_t>(w) * static_cast<size_t>(w) * 4u;
                w = w > 1 ? w / 2 : 1;
            }
            const unsigned char* bytes = static_cast<const unsigned char*>(data[0]);
            call.face0Bytes.assign(bytes, bytes + totalBytes);
        }
        createdTextures.push_back(call);
        return nextTexId++;
    }

    void updateTexture(int idx, const void*, uint x, uint y, uint width, uint height, int mip) override
    {
        UpdatedTextureCall call;
        call.idx = idx;
        call.x = x;
        call.y = y;
        call.width = width;
        call.height = height;
        call.mip = mip;
        updatedTextures.push_back(call);
    }

    bool getTextureData(int texture, uint x, uint y, uint w, uint h, void* data) override
    {
        getTextureDataCalls.push_back(GetTextureDataCall{texture, x, y, w, h, data});
        return getTextureDataResult;
    }

    void removeTexture(int texture) override
    {
        removedTextures.push_back(texture);
    }

    uint getMaxTextureDimension() override { return maxTextureDim; }

    bool isTextureFormatSupported(RoxRender::RoxTexture::COLOR_FORMAT format) override
    {
        return unsupportedFormats.find(format) == unsupportedFormats.end();
    }

    int setProgramBinaryShader(const char*, const char*, RoxRender::RoxCompiledShader&) override
    {
        if (!setProgramBinaryResultSuccess)
            return -1;
        const int id = nextShaderId++;
        setBinaryShaderCalls.push_back(id);
        return id;
    }

    bool getProgramBinaryShader(int idx, RoxRender::RoxCompiledShader&) override
    {
        getBinaryShaderCalls.push_back(idx);
        return getProgramBinaryResultSuccess && idx >= 0;
    }

    void draw(const State& s) override
    {
        drawCalls.push_back(s);
    }

    void transformFeedback(const TfState& s) override
    {
        tfCalls.push_back(s);
    }

    bool isTransformFeedbackSupported() override
    {
        return transformFeedbackSupported;
    }

    void applyState(const State& s) override
    {
        appliedStates.push_back(s);
    }
};

class ScopedRenderAPI
{
public:
    explicit ScopedRenderAPI(RoxRender::IRoxRenderAPI& custom)
        : m_prev(&RoxRender::getAPIInterface()),
          m_prevState(RoxRender::getAPIState())
    {
        RoxRender::getAPIState() = RoxRender::IRoxRenderAPI::State();
        RoxRender::setRenderAPI(&custom);
    }

    ~ScopedRenderAPI()
    {
        RoxRender::setRenderAPI(m_prev);
        RoxRender::getAPIState() = m_prevState;
    }

    ScopedRenderAPI(const ScopedRenderAPI&) = delete;
    ScopedRenderAPI& operator=(const ScopedRenderAPI&) = delete;

private:
    RoxRender::IRoxRenderAPI* m_prev;
    RoxRender::IRoxRenderAPI::State m_prevState;
};

} // namespace rox_track_c_test
