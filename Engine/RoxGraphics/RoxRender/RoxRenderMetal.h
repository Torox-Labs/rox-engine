#pragma once

#include "IRoxRenderAPI.h"

namespace RoxRender
{

class RoxRenderMetal : public IRoxRenderAPI
{
public:
    bool isAvailable() const override;

public:
    bool beginFrame() override;
    void endFrame() override;
    void onResize(uint width, uint height) override;

    void invalidateCachedState() override;
    void applyState(const State& s) override;

public:
    int createShader(const char* vertex_code, const char* fragment_code) override;
    uint getUniformsCount(int shader) override;
    RoxShader::Uniform getUniform(int shader, int idx) override;
    void removeShader(int shader) override;

    int createUniformBuffer(int shader) override;
    void setUniform(int uniform_buffer, int idx, const float* buf, uint count) override;
    void removeUniformBuffer(int uniform_buffer) override;

public:
    int createVertexBuffer(const void* data, uint stride, uint count, RoxVBO::USAGE_HINT usage) override;
    void setVertexLayout(int idx, RoxVBO::Layout layout) override;
    void updateVertexBuffer(int idx, const void* data) override;
    bool getVertexData(int idx, void* data) override;
    void removeVertexBuffer(int idx) override;

    int createIndexBuffer(const void* data, RoxVBO::INDEX_SIZE size, uint indices_count,
                          RoxVBO::USAGE_HINT usage) override;
    void updateIndexBuffer(int idx, const void* data) override;
    bool getIndexData(int idx, void* data) override;
    void removeIndexBuffer(int idx) override;

public:
    int createTexture(const void* data, uint width, uint height, RoxTexture::COLOR_FORMAT& format,
                      int mip_count) override;
    int createCubemap(const void* data[6], uint width, RoxTexture::COLOR_FORMAT& format, int mip_count) override;
    void updateTexture(int idx, const void* data, uint x, uint y, uint width, uint height, int mip) override;
    void setTextureWrap(int idx, RoxTexture::WRAP s, RoxTexture::WRAP t) override;
    void setTextureFilter(int idx, RoxTexture::FILTER minification, RoxTexture::FILTER magnification,
                          RoxTexture::FILTER mipmap, uint aniso) override;
    bool getTextureData(int texture, uint x, uint y, uint w, uint h, void* data) override;
    void removeTexture(int texture) override;
    uint getMaxTextureDimension() override;
    bool isTextureFormatSupported(RoxTexture::COLOR_FORMAT format) override;

public:
    int createTarget(uint width, uint height, uint samples, const int* attachment_textures,
                     const int* attachment_sides, uint attachment_count, int depth_texture) override;
    void resolveTarget(int idx) override;
    void removeTarget(int idx) override;
    uint getMaxTargetAttachments() override;
    uint getMaxTargetMsaa() override;

public:
    void setCamera(const RoxMath::Matrix4& modelview, const RoxMath::Matrix4& projection) override;
    void clear(const ViewportState& s, bool color, bool depth, bool stencil) override;
    void draw(const State& s) override;
    bool isTransformFeedbackSupported() override;

public:
    // Surface bridge for RoxMacAdapter (caMetalLayer is a CAMetalLayer*)
    void setMetalLayer(void* caMetalLayer, uint width, uint height, int antialiasing);
    void* getMetalDevice() const;
    void* getMetalCommandQueue() const;
    void* getActiveCommandBuffer() const;
    void* getActiveRenderCommandEncoder();
    void* getActiveRenderPassDescriptor();
    void waitIdle();
    bool isUnifiedMemory() const;

public:
    static RoxRenderMetal& get();

private:
    RoxRenderMetal() = default;
};

} // namespace RoxRender
