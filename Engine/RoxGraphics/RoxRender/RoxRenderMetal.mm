#include "RoxRenderMetal.h"
#include "RoxRenderObjects.h"
#include "RoxShaderTranspiler.h"
#include "RoxFBO.h"
#include "RoxTexture.h"

#import <Foundation/Foundation.h>
#import <Metal/Metal.h>
#import <QuartzCore/CAMetalLayer.h>

#include <algorithm>
#include <array>
#include <cstring>
#include <limits>
#include <map>
#include <string>
#include <vector>

namespace RoxRender
{

namespace
{

constexpr int kMaxFramesInFlight = 3;
constexpr size_t kInlineBytesThreshold = 4096;
constexpr size_t kRingAlignment = 256;
constexpr size_t kDefaultRingSize = 1 * 1024 * 1024; // 1 MB per frame, grows as needed
constexpr NSUInteger kDefaultAttribBufferIndex = 30;
constexpr unsigned int kMaxColorAttachments = 8;

inline size_t alignUp(size_t value, size_t alignment)
{
    return (value + alignment - 1) & ~(alignment - 1);
}

// ============================================================================
// Device & Frame State
// ============================================================================

struct RingArena
{
    id<MTLBuffer> buffer = nil;
    size_t capacity = 0;
    size_t offset = 0;

    void reset() { offset = 0; }

    bool allocate(id<MTLDevice> device, size_t size, id<MTLBuffer> __strong& outBuf, size_t& outOffset)
    {
        if (size == 0)
            return false;

        const size_t aligned_offset = alignUp(offset, kRingAlignment);
        const size_t needed = aligned_offset + size;
        if (!buffer || needed > capacity)
        {
            const size_t new_cap = std::max({kDefaultRingSize, capacity * 2, alignUp(needed, kRingAlignment)});
            buffer = [device newBufferWithLength:new_cap options:MTLResourceStorageModeShared];
            if (!buffer)
                return false;
            capacity = new_cap;
            offset = 0;
            outBuf = buffer;
            outOffset = 0;
            offset = size;
            return true;
        }

        outBuf = buffer;
        outOffset = aligned_offset;
        offset = needed;
        return true;
    }
};

struct SamplerKey
{
    RoxTexture::WRAP wrap_s = RoxTexture::WRAP_REPEAT;
    RoxTexture::WRAP wrap_t = RoxTexture::WRAP_REPEAT;
    RoxTexture::FILTER min_filter = RoxTexture::FILTER_LINEAR;
    RoxTexture::FILTER mag_filter = RoxTexture::FILTER_LINEAR;
    RoxTexture::FILTER mip_filter = RoxTexture::FILTER_LINEAR;
    bool has_mip = false;
    unsigned int aniso = 1;

    bool operator<(const SamplerKey& o) const
    {
        if (wrap_s != o.wrap_s) return wrap_s < o.wrap_s;
        if (wrap_t != o.wrap_t) return wrap_t < o.wrap_t;
        if (min_filter != o.min_filter) return min_filter < o.min_filter;
        if (mag_filter != o.mag_filter) return mag_filter < o.mag_filter;
        if (mip_filter != o.mip_filter) return mip_filter < o.mip_filter;
        if (has_mip != o.has_mip) return has_mip < o.has_mip;
        return aniso < o.aniso;
    }
};

struct DepthStencilKey
{
    bool depth_test = true;
    DepthTest::COMPARISON depth_comparison = DepthTest::NOT_GREATER;
    bool zwrite = true;

    bool operator<(const DepthStencilKey& o) const
    {
        if (depth_test != o.depth_test) return depth_test < o.depth_test;
        if (depth_test && depth_comparison != o.depth_comparison)
            return depth_comparison < o.depth_comparison;
        return zwrite < o.zwrite;
    }
};

struct PipelineKey
{
    int shader = -1;
    uint32_t vdesc_id = 0;
    uint32_t color_count = 0;
    std::array<uint32_t, kMaxColorAttachments> color_formats = {};
    uint32_t depth_format = 0;
    uint32_t stencil_format = 0;
    uint32_t sample_count = 1;
    bool blend = false;
    Blend::MODE blend_src = Blend::ONE;
    Blend::MODE blend_dst = Blend::ZERO;
    bool color_write = true;

    bool operator<(const PipelineKey& o) const
    {
        if (shader != o.shader) return shader < o.shader;
        if (vdesc_id != o.vdesc_id) return vdesc_id < o.vdesc_id;
        if (color_count != o.color_count) return color_count < o.color_count;
        if (color_formats != o.color_formats) return color_formats < o.color_formats;
        if (depth_format != o.depth_format) return depth_format < o.depth_format;
        if (stencil_format != o.stencil_format) return stencil_format < o.stencil_format;
        if (sample_count != o.sample_count) return sample_count < o.sample_count;
        if (blend != o.blend) return blend < o.blend;
        if (blend && blend_src != o.blend_src) return blend_src < o.blend_src;
        if (blend && blend_dst != o.blend_dst) return blend_dst < o.blend_dst;
        return color_write < o.color_write;
    }
};

struct VertexDescEntry
{
    RoxVBO::Layout layout;
    unsigned int stride = 0;

    bool operator==(const VertexDescEntry& o) const
    {
        if (stride != o.stride)
            return false;
        return std::memcmp(&layout, &o.layout, sizeof(RoxVBO::Layout)) == 0;
    }
};

struct MetalContext
{
    id<MTLDevice> device = nil;
    id<MTLCommandQueue> command_queue = nil;
    CAMetalLayer* layer = nil;

    bool device_initialized = false;
    bool unified_memory = false;
    bool supports_bc = false;

    uint32_t swap_width = 0;
    uint32_t swap_height = 0;
    uint32_t swap_samples = 1;
    id<MTLTexture> swap_depth = nil;
    id<MTLTexture> swap_msaa_color = nil;

    // Frame sync & transient ring arenas
    dispatch_semaphore_t frame_semaphore = nil;
    int frame_index = 0;
    RingArena rings[kMaxFramesInFlight];

    // Active frame state
    bool in_frame = false;
    bool headless_cmd = false;
    id<CAMetalDrawable> current_drawable = nil;
    id<MTLCommandBuffer> current_cmd_buffer = nil;
    id<MTLRenderCommandEncoder> current_encoder = nil;
    MTLRenderPassDescriptor* current_render_pass_desc = nil;
    int active_target = -2; // -2 = none, -1 = swapchain, >= 0 = fbo idx

    // Shared fallback attribute buffer (0, 0, 0, 1) at buffer(30)
    id<MTLBuffer> default_attrib_buffer = nil;

    // Internal scissored clear pipeline
    id<MTLFunction> clear_vs = nil;
    id<MTLFunction> clear_fs = nil;
    std::map<uint64_t, id<MTLRenderPipelineState>> clear_pipelines;

    // Cached camera matrices
    RoxMath::Matrix4 modelview;
    RoxMath::Matrix4 projection;

    // State caches
    std::map<SamplerKey, id<MTLSamplerState>> sampler_cache;
    std::map<DepthStencilKey, id<MTLDepthStencilState>> depth_stencil_cache;
    std::map<PipelineKey, id<MTLRenderPipelineState>> pipeline_cache;
    std::vector<VertexDescEntry> vdescs;

    IRoxRenderAPI::State applied_state;

    void ensureDevice()
    {
        if (device_initialized)
            return;
        device_initialized = true;

        device = MTLCreateSystemDefaultDevice();
        if (!device)
            return;

        unified_memory = [device hasUnifiedMemory] == YES;
        supports_bc = [device supportsBCTextureCompression] == YES;

        command_queue = [device newCommandQueue];
        frame_semaphore = dispatch_semaphore_create(kMaxFramesInFlight);

        const float default_attr[4] = {0.0f, 0.0f, 0.0f, 1.0f};
        default_attrib_buffer = [device newBufferWithBytes:default_attr
                                                    length:sizeof(default_attr)
                                                   options:MTLResourceStorageModeShared];

        // Build internal clear shader for scissored clears
        static NSString* const kClearMsl =
            @"#include <metal_stdlib>\n"
             "using namespace metal;\n"
             "struct ClearOut { float4 pos [[position]]; };\n"
             "struct ClearColor { float4 color; float depth; };\n"
             "vertex ClearOut clear_vs(uint vid [[vertex_id]], constant ClearColor& cc [[buffer(0)]]) {\n"
             "    float2 positions[4] = { float2(-1.0, -1.0), float2(1.0, -1.0), float2(-1.0, 1.0), float2(1.0, 1.0) };\n"
             "    ClearOut out;\n"
             "    out.pos = float4(positions[vid], cc.depth, 1.0);\n"
             "    return out;\n"
             "}\n"
             "fragment float4 clear_fs(constant ClearColor& cc [[buffer(0)]]) {\n"
             "    return cc.color;\n"
             "}\n";

        NSError* err = nil;
        id<MTLLibrary> lib = [device newLibraryWithSource:kClearMsl options:nil error:&err];
        if (lib)
        {
            clear_vs = [lib newFunctionWithName:@"clear_vs"];
            clear_fs = [lib newFunctionWithName:@"clear_fs"];
        }
    }

    uint32_t clampSampleCount(uint32_t requested) const
    {
        if (!device || requested <= 1)
            return 1;
        uint32_t s = 1;
        while (s * 2 <= requested)
            s *= 2;
        while (s > 1)
        {
            if ([device supportsTextureSampleCount:s])
                return s;
            s /= 2;
        }
        return 1;
    }

    void recreateSwapchainAttachments()
    {
        swap_depth = nil;
        swap_msaa_color = nil;

        if (!device || swap_width == 0 || swap_height == 0)
            return;

        MTLTextureDescriptor* depth_desc =
            [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatDepth32Float_Stencil8
                                                               width:swap_width
                                                              height:swap_height
                                                           mipmapped:NO];
        depth_desc.storageMode = MTLStorageModePrivate;
        depth_desc.usage = MTLTextureUsageRenderTarget;
        if (swap_samples > 1)
        {
            depth_desc.textureType = MTLTextureType2DMultisample;
            depth_desc.sampleCount = swap_samples;
        }
        swap_depth = [device newTextureWithDescriptor:depth_desc];

        if (swap_samples > 1)
        {
            MTLTextureDescriptor* msaa_desc =
                [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatBGRA8Unorm
                                                                   width:swap_width
                                                                  height:swap_height
                                                               mipmapped:NO];
            msaa_desc.textureType = MTLTextureType2DMultisample;
            msaa_desc.sampleCount = swap_samples;
            msaa_desc.storageMode = MTLStorageModePrivate;
            msaa_desc.usage = MTLTextureUsageRenderTarget;
            swap_msaa_color = [device newTextureWithDescriptor:msaa_desc];
        }
    }

    void endEncoder()
    {
        if (current_encoder)
        {
            [current_encoder endEncoding];
            current_encoder = nil;
        }
        current_render_pass_desc = nil;
        active_target = -2;
    }

    void ensureCommandBuffer()
    {
        if (!current_cmd_buffer && command_queue)
        {
            current_cmd_buffer = [command_queue commandBuffer];
            headless_cmd = !in_frame;
        }
    }

    void flushHeadlessCommandBuffer()
    {
        endEncoder();
        if (headless_cmd && current_cmd_buffer)
        {
            id<MTLCommandBuffer> cb = current_cmd_buffer;
            current_cmd_buffer = nil;
            headless_cmd = false;
            [cb commit];
            [cb waitUntilCompleted];
        }
    }

    void runImmediateBlit(void (^recordBlock)(id<MTLBlitCommandEncoder> blit))
    {
        if (!command_queue)
            return;
        endEncoder();
        if (current_cmd_buffer)
        {
            id<MTLBlitCommandEncoder> blit = [current_cmd_buffer blitCommandEncoder];
            recordBlock(blit);
            [blit endEncoding];
            if (headless_cmd)
                flushHeadlessCommandBuffer();
        }
        else
        {
            id<MTLCommandBuffer> cb = [command_queue commandBuffer];
            id<MTLBlitCommandEncoder> blit = [cb blitCommandEncoder];
            recordBlock(blit);
            [blit endEncoding];
            [cb commit];
            [cb waitUntilCompleted];
        }
    }

    uint32_t internVertexDesc(const RoxVBO::Layout& layout, unsigned int stride)
    {
        VertexDescEntry entry{layout, stride};
        for (size_t i = 0; i < vdescs.size(); ++i)
        {
            if (vdescs[i] == entry)
                return static_cast<uint32_t>(i);
        }
        vdescs.push_back(entry);
        return static_cast<uint32_t>(vdescs.size() - 1);
    }

    void evictPipelinesForShader(int shader)
    {
        for (auto it = pipeline_cache.begin(); it != pipeline_cache.end();)
        {
            if (it->first.shader == shader)
                it = pipeline_cache.erase(it);
            else
                ++it;
        }
    }
};

MetalContext& ctx()
{
    static MetalContext s_ctx;
    return s_ctx;
}

// ============================================================================
// Resource Pools
// ============================================================================

struct MetalShaderObj
{
    id<MTLFunction> vertex_fn = nil;
    id<MTLFunction> fragment_fn = nil;
    std::vector<int> vertex_attributes;
    std::vector<MetalUniformBinding> uniforms;
    unsigned int vs_ubo_size = 0;
    unsigned int fs_ubo_size = 0;
    int vs_flip_y_offset = -1;
    int mat_mvp_offset = -1;
    int mat_mv_offset = -1;
    int mat_p_offset = -1;

    void release()
    {
        vertex_fn = nil;
        fragment_fn = nil;
        vertex_attributes.clear();
        uniforms.clear();
        vs_ubo_size = 0;
        fs_ubo_size = 0;
        vs_flip_y_offset = -1;
        mat_mvp_offset = -1;
        mat_mv_offset = -1;
        mat_p_offset = -1;
    }
};

struct MetalUniformBufObj
{
    int shader_idx = -1;
    std::vector<uint8_t> vs_data;
    std::vector<uint8_t> fs_data;

    void release()
    {
        shader_idx = -1;
        vs_data.clear();
        fs_data.clear();
    }
};

struct MetalVertexBufObj
{
    id<MTLBuffer> gpu_buffer = nil;
    std::vector<uint8_t> shadow;
    RoxVBO::Layout layout;
    unsigned int stride = 0;
    unsigned int count = 0;
    RoxVBO::USAGE_HINT usage = RoxVBO::STATIC_DRAW;
    uint32_t vdesc_id = 0;
    bool is_dynamic = false;
    bool vdesc_valid = false;

    void release()
    {
        gpu_buffer = nil;
        shadow.clear();
        stride = 0;
        count = 0;
        vdesc_id = 0;
        is_dynamic = false;
        vdesc_valid = false;
    }
};

struct MetalIndexBufObj
{
    id<MTLBuffer> gpu_buffer = nil;
    std::vector<uint8_t> shadow;
    RoxVBO::INDEX_SIZE type = RoxVBO::INDEX_2D;
    unsigned int count = 0;
    RoxVBO::USAGE_HINT usage = RoxVBO::STATIC_DRAW;
    bool is_dynamic = false;

    void release()
    {
        gpu_buffer = nil;
        shadow.clear();
        count = 0;
        is_dynamic = false;
    }
};

struct MetalTexObj
{
    id<MTLTexture> texture = nil;
    MTLPixelFormat pixel_format = MTLPixelFormatInvalid;
    RoxTexture::COLOR_FORMAT rox_format = RoxTexture::COLOR_RGBA;
    unsigned int width = 0;
    unsigned int height = 0;
    bool is_cubemap = false;
    bool has_mip = false;
    int mip_count = 1;
    bool expand_rgb32f = false;

    SamplerKey sampler_key;
    id<MTLSamplerState> sampler = nil;

    void release()
    {
        texture = nil;
        sampler = nil;
        pixel_format = MTLPixelFormatInvalid;
        width = 0;
        height = 0;
        is_cubemap = false;
        has_mip = false;
        mip_count = 1;
        expand_rgb32f = false;
    }
};

struct MetalFboObj
{
    struct Attachment
    {
        int tex_idx = -1;
        int cubemap_side = -1;
        id<MTLTexture> msaa_texture = nil;
    };

    unsigned int width = 0;
    unsigned int height = 0;
    unsigned int samples = 1;
    std::vector<Attachment> color_attachments;
    int depth_tex_idx = -1;
    id<MTLTexture> msaa_depth_texture = nil;
    bool depth_only = false;

    void release()
    {
        color_attachments.clear();
        msaa_depth_texture = nil;
        depth_tex_idx = -1;
        width = 0;
        height = 0;
        samples = 1;
        depth_only = false;
    }
};

RoxRenderObjects<MetalShaderObj> s_shaders;
RoxRenderObjects<MetalUniformBufObj> s_ubufs;
RoxRenderObjects<MetalVertexBufObj> s_vbufs;
RoxRenderObjects<MetalIndexBufObj> s_ibufs;
RoxRenderObjects<MetalTexObj> s_textures;
RoxRenderObjects<MetalFboObj> s_fbos;

// ============================================================================
// Enum Conversions & Helpers
// ============================================================================

MTLBlendFactor toMtlBlendFactor(Blend::MODE m)
{
    switch (m)
    {
    case Blend::ZERO: return MTLBlendFactorZero;
    case Blend::ONE: return MTLBlendFactorOne;
    case Blend::SRC_COLOR: return MTLBlendFactorSourceColor;
    case Blend::INV_SRC_COLOR: return MTLBlendFactorOneMinusSourceColor;
    case Blend::SRC_ALPHA: return MTLBlendFactorSourceAlpha;
    case Blend::INV_SRC_ALPHA: return MTLBlendFactorOneMinusSourceAlpha;
    case Blend::DST_COLOR: return MTLBlendFactorDestinationColor;
    case Blend::INV_DST_COLOR: return MTLBlendFactorOneMinusDestinationColor;
    case Blend::DST_ALPHA: return MTLBlendFactorDestinationAlpha;
    case Blend::INV_DST_ALPHA: return MTLBlendFactorOneMinusDestinationAlpha;
    }
    return MTLBlendFactorOne;
}

MTLCompareFunction toMtlCompare(DepthTest::COMPARISON c)
{
    switch (c)
    {
    case DepthTest::NEVER: return MTLCompareFunctionNever;
    case DepthTest::LESS: return MTLCompareFunctionLess;
    case DepthTest::EQUAL: return MTLCompareFunctionEqual;
    case DepthTest::GREATER: return MTLCompareFunctionGreater;
    case DepthTest::NOT_LESS: return MTLCompareFunctionGreaterEqual;
    case DepthTest::NOT_EQUAL: return MTLCompareFunctionNotEqual;
    case DepthTest::NOT_GREATER: return MTLCompareFunctionLessEqual;
    case DepthTest::ALLWAYS: return MTLCompareFunctionAlways;
    }
    return MTLCompareFunctionLessEqual;
}

MTLSamplerAddressMode toMtlAddressMode(RoxTexture::WRAP w)
{
    switch (w)
    {
    case RoxTexture::WRAP_CLAMP: return MTLSamplerAddressModeClampToEdge;
    case RoxTexture::WRAP_REPEAT: return MTLSamplerAddressModeRepeat;
    case RoxTexture::WRAP_REPEAT_MIRROR: return MTLSamplerAddressModeMirrorRepeat;
    }
    return MTLSamplerAddressModeRepeat;
}

MTLPrimitiveType toMtlPrimitive(RoxVBO::ELEMENT_TYPE e)
{
    switch (e)
    {
    case RoxVBO::TRIANGLES: return MTLPrimitiveTypeTriangle;
    case RoxVBO::TRIANGLE_STRIP: return MTLPrimitiveTypeTriangleStrip;
    case RoxVBO::POINTS: return MTLPrimitiveTypePoint;
    case RoxVBO::LINES: return MTLPrimitiveTypeLine;
    case RoxVBO::LINE_STRIP: return MTLPrimitiveTypeLineStrip;
    }
    return MTLPrimitiveTypeTriangle;
}

MTLVertexFormat toMtlVertexFormat(RoxVBO::VERTEX_ATRIB_TYPE type, unsigned int dim)
{
    if (dim == 0) dim = 1;
    if (dim > 4) dim = 4;
    switch (type)
    {
    case RoxVBO::FLOAT_32:
        switch (dim)
        {
        case 1: return MTLVertexFormatFloat;
        case 2: return MTLVertexFormatFloat2;
        case 3: return MTLVertexFormatFloat3;
        case 4: return MTLVertexFormatFloat4;
        }
        break;
    case RoxVBO::FLOAT_16:
        switch (dim)
        {
        case 1: return MTLVertexFormatHalf;
        case 2: return MTLVertexFormatHalf2;
        case 3: return MTLVertexFormatHalf3;
        case 4: return MTLVertexFormatHalf4;
        }
        break;
    case RoxVBO::UINT_8:
        switch (dim)
        {
        case 1: return MTLVertexFormatUCharNormalized;
        case 2: return MTLVertexFormatUChar2Normalized;
        case 3: return MTLVertexFormatUChar3Normalized;
        case 4: return MTLVertexFormatUChar4Normalized;
        }
        break;
    }
    return MTLVertexFormatFloat4;
}

bool toMtlPixelFormat(RoxTexture::COLOR_FORMAT fmt, bool supports_bc, MTLPixelFormat& out_fmt, bool& out_expand_rgb32f)
{
    out_expand_rgb32f = false;
    switch (fmt)
    {
    case RoxTexture::COLOR_RGBA:
        out_fmt = MTLPixelFormatRGBA8Unorm;
        return true;
    case RoxTexture::COLOR_BGRA:
        out_fmt = MTLPixelFormatBGRA8Unorm;
        return true;
    case RoxTexture::GREYSCALE:
        out_fmt = MTLPixelFormatR8Unorm;
        return true;
    case RoxTexture::COLOR_R32F:
        out_fmt = MTLPixelFormatR32Float;
        return true;
    case RoxTexture::COLOR_RGB32F:
        out_fmt = MTLPixelFormatRGBA32Float;
        out_expand_rgb32f = true;
        return true;
    case RoxTexture::COLOR_RGBA32F:
        out_fmt = MTLPixelFormatRGBA32Float;
        return true;
    case RoxTexture::DEPTH16:
        out_fmt = MTLPixelFormatDepth16Unorm;
        return true;
    case RoxTexture::DEPTH32:
        out_fmt = MTLPixelFormatDepth32Float;
        return true;
    case RoxTexture::DXT1:
        if (!supports_bc) return false;
        out_fmt = MTLPixelFormatBC1_RGBA;
        return true;
    case RoxTexture::DXT3:
        if (!supports_bc) return false;
        out_fmt = MTLPixelFormatBC2_RGBA;
        return true;
    case RoxTexture::DXT5:
        if (!supports_bc) return false;
        out_fmt = MTLPixelFormatBC3_RGBA;
        return true;
    default:
        // COLOR_RGB auto-converts to COLOR_BGRA in RoxTexture::buildTexture
        // DEPTH24 auto-upgrades to DEPTH32 in RoxTexture::buildTexture
        return false;
    }
}

size_t bytesPerPixelUncompressed(MTLPixelFormat fmt)
{
    switch (fmt)
    {
    case MTLPixelFormatR8Unorm: return 1;
    case MTLPixelFormatDepth16Unorm: return 2;
    case MTLPixelFormatRGBA8Unorm:
    case MTLPixelFormatBGRA8Unorm:
    case MTLPixelFormatR32Float:
    case MTLPixelFormatDepth32Float:
        return 4;
    case MTLPixelFormatRGBA32Float:
        return 16;
    default:
        return 0;
    }
}

size_t bytesPerPixelRoxUncompressed(RoxTexture::COLOR_FORMAT fmt)
{
    switch (fmt)
    {
    case RoxTexture::GREYSCALE: return 1;
    case RoxTexture::DEPTH16: return 2;
    case RoxTexture::COLOR_RGBA:
    case RoxTexture::COLOR_BGRA:
    case RoxTexture::COLOR_R32F:
    case RoxTexture::DEPTH32:
        return 4;
    case RoxTexture::COLOR_RGB32F: return 12;
    case RoxTexture::COLOR_RGBA32F: return 16;
    default: return 0;
    }
}

size_t compressedMipBytes(RoxTexture::COLOR_FORMAT fmt, unsigned int w, unsigned int h)
{
    const size_t bx = (static_cast<size_t>(w) + 3u) / 4u;
    const size_t by = (static_cast<size_t>(h) + 3u) / 4u;
    const size_t block_bytes = (fmt == RoxTexture::DXT1) ? 8u : 16u;
    return bx * by * block_bytes;
}

unsigned int computeMaxMipLevels(unsigned int w, unsigned int h)
{
    unsigned int levels = 1;
    unsigned int d = std::max(w, h);
    while (d > 1)
    {
        d >>= 1;
        ++levels;
    }
    return levels;
}

id<MTLSamplerState> getOrCreateSampler(const SamplerKey& key)
{
    MetalContext& c = ctx();
    auto it = c.sampler_cache.find(key);
    if (it != c.sampler_cache.end())
        return it->second;

    MTLSamplerDescriptor* desc = [[MTLSamplerDescriptor alloc] init];
    desc.sAddressMode = toMtlAddressMode(key.wrap_s);
    desc.tAddressMode = toMtlAddressMode(key.wrap_t);
    desc.rAddressMode = MTLSamplerAddressModeClampToEdge;
    desc.minFilter = (key.min_filter == RoxTexture::FILTER_NEAREST)
                         ? MTLSamplerMinMagFilterNearest
                         : MTLSamplerMinMagFilterLinear;
    desc.magFilter = (key.mag_filter == RoxTexture::FILTER_NEAREST)
                         ? MTLSamplerMinMagFilterNearest
                         : MTLSamplerMinMagFilterLinear;
    if (key.has_mip)
    {
        desc.mipFilter = (key.mip_filter == RoxTexture::FILTER_NEAREST)
                             ? MTLSamplerMipFilterNearest
                             : MTLSamplerMipFilterLinear;
    }
    else
    {
        desc.mipFilter = MTLSamplerMipFilterNotMipmapped;
    }
    desc.maxAnisotropy = static_cast<NSUInteger>(std::clamp(key.aniso, 1u, 16u));

    id<MTLSamplerState> state = [c.device newSamplerStateWithDescriptor:desc];
    if (state)
        c.sampler_cache[key] = state;
    return state;
}

id<MTLDepthStencilState> getOrCreateDepthStencil(const DepthStencilKey& key)
{
    MetalContext& c = ctx();
    auto it = c.depth_stencil_cache.find(key);
    if (it != c.depth_stencil_cache.end())
        return it->second;

    MTLDepthStencilDescriptor* desc = [[MTLDepthStencilDescriptor alloc] init];
    desc.depthWriteEnabled = key.zwrite ? YES : NO;
    desc.depthCompareFunction = key.depth_test ? toMtlCompare(key.depth_comparison) : MTLCompareFunctionAlways;

    id<MTLDepthStencilState> state = [c.device newDepthStencilStateWithDescriptor:desc];
    if (state)
        c.depth_stencil_cache[key] = state;
    return state;
}

struct TargetInfo
{
    bool valid = false;
    unsigned int width = 0;
    unsigned int height = 0;
    unsigned int sample_count = 1;
    unsigned int color_count = 0;
    std::array<MTLPixelFormat, kMaxColorAttachments> color_formats = {};
    MTLPixelFormat depth_format = MTLPixelFormatInvalid;
    MTLPixelFormat stencil_format = MTLPixelFormatInvalid;
};

TargetInfo queryTargetInfo(int target)
{
    MetalContext& c = ctx();
    TargetInfo info;

    if (target < 0)
    {
        if (!c.current_drawable || !c.current_drawable.texture)
            return info;
        info.valid = true;
        info.width = static_cast<unsigned int>(c.current_drawable.texture.width);
        info.height = static_cast<unsigned int>(c.current_drawable.texture.height);
        info.sample_count = c.swap_msaa_color ? c.swap_samples : 1;
        info.color_count = 1;
        info.color_formats[0] = c.current_drawable.texture.pixelFormat;
        if (c.swap_depth)
        {
            info.depth_format = c.swap_depth.pixelFormat;
            info.stencil_format = c.swap_depth.pixelFormat;
        }
        return info;
    }

    if (!s_fbos.isValid(target))
        return info;

    const MetalFboObj& f = s_fbos.get(target);
    info.valid = (f.width > 0 && f.height > 0);
    info.width = f.width;
    info.height = f.height;
    info.sample_count = f.samples;
    info.color_count = static_cast<unsigned int>(std::min<size_t>(f.color_attachments.size(), kMaxColorAttachments));

    for (unsigned int i = 0; i < info.color_count; ++i)
    {
        const int tidx = f.color_attachments[i].tex_idx;
        if (tidx >= 0 && s_textures.isValid(tidx))
            info.color_formats[i] = s_textures.get(tidx).pixel_format;
        else
            info.color_formats[i] = MTLPixelFormatInvalid;
    }

    if (f.depth_tex_idx >= 0 && s_textures.isValid(f.depth_tex_idx))
        info.depth_format = s_textures.get(f.depth_tex_idx).pixel_format;
    else if (f.msaa_depth_texture)
        info.depth_format = f.msaa_depth_texture.pixelFormat;

    return info;
}

MTLRenderPassDescriptor* buildRenderPassDesc(int target,
                                             bool clear_color,
                                             bool clear_depth,
                                             bool clear_stencil,
                                             const float rgba[4],
                                             float depth_val,
                                             uint32_t stencil_val)
{
    MetalContext& c = ctx();
    MTLRenderPassDescriptor* rp = [MTLRenderPassDescriptor renderPassDescriptor];

    if (target < 0)
    {
        if (!c.current_drawable || !c.current_drawable.texture)
            return nil;

        MTLRenderPassColorAttachmentDescriptor* ca = rp.colorAttachments[0];
        if (c.swap_msaa_color)
        {
            ca.texture = c.swap_msaa_color;
            ca.resolveTexture = c.current_drawable.texture;
            ca.storeAction = MTLStoreActionMultisampleResolve;
        }
        else
        {
            ca.texture = c.current_drawable.texture;
            ca.storeAction = MTLStoreActionStore;
        }
        ca.loadAction = clear_color ? MTLLoadActionClear : MTLLoadActionLoad;
        ca.clearColor = MTLClearColorMake(rgba[0], rgba[1], rgba[2], rgba[3]);

        if (c.swap_depth)
        {
            rp.depthAttachment.texture = c.swap_depth;
            rp.depthAttachment.loadAction = clear_depth ? MTLLoadActionClear : MTLLoadActionLoad;
            rp.depthAttachment.storeAction = MTLStoreActionStore;
            rp.depthAttachment.clearDepth = depth_val;

            rp.stencilAttachment.texture = c.swap_depth;
            rp.stencilAttachment.loadAction = clear_stencil ? MTLLoadActionClear : MTLLoadActionLoad;
            rp.stencilAttachment.storeAction = MTLStoreActionStore;
            rp.stencilAttachment.clearStencil = stencil_val;
        }
        return rp;
    }

    if (!s_fbos.isValid(target))
        return nil;

    const MetalFboObj& f = s_fbos.get(target);
    const unsigned int count = static_cast<unsigned int>(std::min<size_t>(f.color_attachments.size(), kMaxColorAttachments));
    for (unsigned int i = 0; i < count; ++i)
    {
        const MetalFboObj::Attachment& a = f.color_attachments[i];
        if (a.tex_idx < 0 || !s_textures.isValid(a.tex_idx))
            continue;
        const MetalTexObj& tex = s_textures.get(a.tex_idx);
        MTLRenderPassColorAttachmentDescriptor* ca = rp.colorAttachments[i];
        if (a.msaa_texture)
        {
            ca.texture = a.msaa_texture;
            ca.resolveTexture = tex.texture;
            ca.resolveSlice = (a.cubemap_side >= 0 && tex.is_cubemap) ? static_cast<NSUInteger>(a.cubemap_side) : 0;
            ca.storeAction = MTLStoreActionMultisampleResolve;
        }
        else
        {
            ca.texture = tex.texture;
            ca.slice = (a.cubemap_side >= 0 && tex.is_cubemap) ? static_cast<NSUInteger>(a.cubemap_side) : 0;
            ca.storeAction = MTLStoreActionStore;
        }
        ca.loadAction = clear_color ? MTLLoadActionClear : MTLLoadActionLoad;
        ca.clearColor = MTLClearColorMake(rgba[0], rgba[1], rgba[2], rgba[3]);
    }

    if (f.msaa_depth_texture)
    {
        rp.depthAttachment.texture = f.msaa_depth_texture;
        rp.depthAttachment.loadAction = clear_depth ? MTLLoadActionClear : MTLLoadActionLoad;
        rp.depthAttachment.storeAction = MTLStoreActionDontCare;
        rp.depthAttachment.clearDepth = depth_val;
    }
    else if (f.depth_tex_idx >= 0 && s_textures.isValid(f.depth_tex_idx))
    {
        const MetalTexObj& dt = s_textures.get(f.depth_tex_idx);
        rp.depthAttachment.texture = dt.texture;
        rp.depthAttachment.loadAction = clear_depth ? MTLLoadActionClear : MTLLoadActionLoad;
        rp.depthAttachment.storeAction = MTLStoreActionStore;
        rp.depthAttachment.clearDepth = depth_val;
    }

    return rp;
}

id<MTLRenderPipelineState> getOrCreatePipeline(const MetalShaderObj& sh,
                                               const MetalVertexBufObj& vb,
                                               const TargetInfo& target,
                                               const IRoxRenderAPI::State& s)
{
    MetalContext& c = ctx();

    PipelineKey key;
    key.shader = s.shader;
    key.vdesc_id = vb.vdesc_id;
    key.color_count = target.color_count;
    for (unsigned int i = 0; i < target.color_count; ++i)
        key.color_formats[i] = static_cast<uint32_t>(target.color_formats[i]);
    key.depth_format = static_cast<uint32_t>(target.depth_format);
    key.stencil_format = static_cast<uint32_t>(target.stencil_format);
    key.sample_count = target.sample_count;
    key.blend = s.blend;
    key.blend_src = s.blend_src;
    key.blend_dst = s.blend_dst;
    key.color_write = s.color_write;

    auto it = c.pipeline_cache.find(key);
    if (it != c.pipeline_cache.end())
        return it->second;

    MTLRenderPipelineDescriptor* desc = [[MTLRenderPipelineDescriptor alloc] init];
    desc.vertexFunction = sh.vertex_fn;
    desc.fragmentFunction = sh.fragment_fn;
    desc.rasterSampleCount = target.sample_count;

    for (unsigned int i = 0; i < target.color_count; ++i)
    {
        if (target.color_formats[i] == MTLPixelFormatInvalid)
            continue;
        MTLRenderPipelineColorAttachmentDescriptor* ca = desc.colorAttachments[i];
        ca.pixelFormat = target.color_formats[i];
        ca.writeMask = s.color_write ? MTLColorWriteMaskAll : MTLColorWriteMaskNone;
        if (s.blend)
        {
            ca.blendingEnabled = YES;
            ca.rgbBlendOperation = MTLBlendOperationAdd;
            ca.alphaBlendOperation = MTLBlendOperationAdd;
            ca.sourceRGBBlendFactor = toMtlBlendFactor(s.blend_src);
            ca.destinationRGBBlendFactor = toMtlBlendFactor(s.blend_dst);
            ca.sourceAlphaBlendFactor = toMtlBlendFactor(s.blend_src);
            ca.destinationAlphaBlendFactor = toMtlBlendFactor(s.blend_dst);
        }
        else
        {
            ca.blendingEnabled = NO;
        }
    }

    desc.depthAttachmentPixelFormat = target.depth_format;
    desc.stencilAttachmentPixelFormat = target.stencil_format;

    // Build vertex descriptor matching shader's declared attribute locations
    MTLVertexDescriptor* vd = [MTLVertexDescriptor vertexDescriptor];
    bool uses_vbo = false;
    bool uses_fallback = false;
    for (int loc : sh.vertex_attributes)
    {
        if (loc < 0 || loc >= 30)
            continue;

        const RoxVBO::Layout::Attribute* attr = nullptr;
        switch (loc)
        {
        case 0: attr = &vb.layout.pos; break;
        case 1: attr = &vb.layout.normal; break;
        case 2: attr = &vb.layout.color; break;
        default:
            if (static_cast<unsigned int>(loc - 3) < RoxVBO::max_tex_coord)
                attr = &vb.layout.tex_coord[loc - 3];
            break;
        }

        if (attr && attr->dimension > 0)
        {
            vd.attributes[loc].bufferIndex = 0;
            vd.attributes[loc].offset = attr->offset;
            vd.attributes[loc].format = toMtlVertexFormat(attr->type, attr->dimension);
            uses_vbo = true;
        }
        else
        {
            // Constant (0,0,0,1) fallback so Metal validation never flags missing vertex attributes
            vd.attributes[loc].bufferIndex = kDefaultAttribBufferIndex;
            vd.attributes[loc].offset = 0;
            vd.attributes[loc].format = MTLVertexFormatFloat4;
            uses_fallback = true;
        }
    }

    if (uses_vbo && vb.stride > 0)
    {
        vd.layouts[0].stride = vb.stride;
        vd.layouts[0].stepFunction = MTLVertexStepFunctionPerVertex;
        vd.layouts[0].stepRate = 1;
    }
    if (uses_fallback)
    {
        vd.layouts[kDefaultAttribBufferIndex].stride = sizeof(float) * 4;
        vd.layouts[kDefaultAttribBufferIndex].stepFunction = MTLVertexStepFunctionConstant;
        vd.layouts[kDefaultAttribBufferIndex].stepRate = 0;
    }
    desc.vertexDescriptor = vd;

    NSError* err = nil;
    id<MTLRenderPipelineState> pso = [c.device newRenderPipelineStateWithDescriptor:desc error:&err];
    if (!pso)
    {
        log() << "RoxRenderMetal: Failed to create render pipeline state: "
              << (err ? [[err localizedDescription] UTF8String] : "unknown") << "\n";
        return nil;
    }

    c.pipeline_cache[key] = pso;
    return pso;
}

id<MTLBuffer> createStaticBufferWithData(const void* data, size_t byte_size)
{
    MetalContext& c = ctx();
    if (!c.device || byte_size == 0)
        return nil;

    if (c.unified_memory)
    {
        if (data)
            return [c.device newBufferWithBytes:data length:byte_size options:MTLResourceStorageModeShared];
        return [c.device newBufferWithLength:byte_size options:MTLResourceStorageModeShared];
    }

    // Discrete GPU (Intel): allocate Private buffer + upload via Shared staging blit
    id<MTLBuffer> dst = [c.device newBufferWithLength:byte_size options:MTLResourceStorageModePrivate];
    if (!dst)
        return nil;

    if (data)
    {
        id<MTLBuffer> staging = [c.device newBufferWithBytes:data length:byte_size options:MTLResourceStorageModeShared];
        if (!staging)
            return nil;
        c.runImmediateBlit(^(id<MTLBlitCommandEncoder> blit) {
            [blit copyFromBuffer:staging sourceOffset:0 toBuffer:dst destinationOffset:0 size:byte_size];
        });
    }
    return dst;
}

bool readBackBuffer(id<MTLBuffer> buf, const std::vector<uint8_t>& shadow, bool is_dynamic, size_t byte_size, void* out_data)
{
    if (!out_data || byte_size == 0)
        return false;

    if (is_dynamic)
    {
        if (shadow.size() < byte_size)
            return false;
        std::memcpy(out_data, shadow.data(), byte_size);
        return true;
    }

    if (!buf)
        return false;

    if (buf.storageMode == MTLStorageModeShared)
    {
        std::memcpy(out_data, [buf contents], byte_size);
        return true;
    }

    MetalContext& c = ctx();
    id<MTLBuffer> staging = [c.device newBufferWithLength:byte_size options:MTLResourceStorageModeShared];
    if (!staging)
        return false;
    c.runImmediateBlit(^(id<MTLBlitCommandEncoder> blit) {
        [blit copyFromBuffer:buf sourceOffset:0 toBuffer:staging destinationOffset:0 size:byte_size];
    });
    std::memcpy(out_data, [staging contents], byte_size);
    return true;
}

void packUniformBytes(std::vector<uint8_t>& dst,
                      int base_offset,
                      unsigned int array_stride,
                      unsigned int matrix_stride,
                      RoxShader::UNIFORM_TYPE type,
                      unsigned int max_elems,
                      const float* src,
                      unsigned int float_count)
{
    if (base_offset < 0 || static_cast<size_t>(base_offset) >= dst.size())
        return;

    if (type == RoxShader::UNIFORM_FLOAT || type == RoxShader::UNIFORM_VEC2 ||
        type == RoxShader::UNIFORM_VEC3 || type == RoxShader::UNIFORM_VEC4)
    {
        const unsigned int elem_floats = (type == RoxShader::UNIFORM_FLOAT) ? 1u :
                                         (type == RoxShader::UNIFORM_VEC2)  ? 2u :
                                         (type == RoxShader::UNIFORM_VEC3)  ? 3u : 4u;
        const unsigned int elem_bytes = elem_floats * sizeof(float);
        const unsigned int stride = (array_stride > 0) ? array_stride : elem_bytes;
        const unsigned int count = std::min(float_count / elem_floats, std::max(1u, max_elems));

        for (unsigned int i = 0; i < count; ++i)
        {
            const size_t off = static_cast<size_t>(base_offset) + static_cast<size_t>(i) * stride;
            if (off + elem_bytes <= dst.size())
                std::memcpy(dst.data() + off, src + i * elem_floats, elem_bytes);
        }
    }
    else if (type == RoxShader::UNIFORM_MAT4)
    {
        const unsigned int mat_stride = (matrix_stride > 0) ? matrix_stride : 16u;
        const unsigned int arr_stride = (array_stride > 0) ? array_stride : (mat_stride * 4u);
        const unsigned int count = std::min(float_count / 16u, std::max(1u, max_elems));

        for (unsigned int i = 0; i < count; ++i)
        {
            const size_t mat_off = static_cast<size_t>(base_offset) + static_cast<size_t>(i) * arr_stride;
            for (unsigned int col = 0; col < 4u; ++col)
            {
                const size_t col_off = mat_off + static_cast<size_t>(col) * mat_stride;
                if (col_off + 16u <= dst.size())
                    std::memcpy(dst.data() + col_off, src + i * 16u + col * 4u, 16u);
            }
        }
    }
}

void expandRgb32fToRgba32f(const float* src, unsigned int w, unsigned int h, std::vector<float>& out)
{
    const size_t pixels = static_cast<size_t>(w) * static_cast<size_t>(h);
    out.resize(pixels * 4u);
    for (size_t p = 0; p < pixels; ++p)
    {
        out[p * 4u + 0u] = src[p * 3u + 0u];
        out[p * 4u + 1u] = src[p * 3u + 1u];
        out[p * 4u + 2u] = src[p * 3u + 2u];
        out[p * 4u + 3u] = 1.0f;
    }
}

void applyViewportAndScissor(id<MTLRenderCommandEncoder> enc,
                             const IRoxRenderAPI::State& s,
                             const TargetInfo& target,
                             bool is_offscreen)
{
    const double tw = static_cast<double>(target.width);
    const double th = static_cast<double>(target.height);

    double vx = static_cast<double>(s.viewport.x);
    double vw = static_cast<double>(s.viewport.width);
    double vh = static_cast<double>(s.viewport.height);
    double vy = is_offscreen
                    ? static_cast<double>(s.viewport.y)
                    : (th - static_cast<double>(s.viewport.y + s.viewport.height));

    if (vw <= 0.0 || vh <= 0.0)
    {
        vx = 0.0;
        vy = 0.0;
        vw = tw;
        vh = th;
    }
    else
    {
        if (vx < 0.0) { vw += vx; vx = 0.0; }
        if (vy < 0.0) { vh += vy; vy = 0.0; }
        if (vx + vw > tw) vw = std::max(0.0, tw - vx);
        if (vy + vh > th) vh = std::max(0.0, th - vy);
        if (vw <= 0.0 || vh <= 0.0)
        {
            vx = 0.0; vy = 0.0; vw = tw; vh = th;
        }
    }

    MTLViewport vp = {vx, vy, vw, vh, 0.0, 1.0};
    [enc setViewport:vp];

    if (s.scissor_enabled)
    {
        int sx = s.scissor.x;
        int sw = s.scissor.width;
        int sh = s.scissor.height;
        int sy = is_offscreen
                     ? s.scissor.y
                     : (static_cast<int>(target.height) - (s.scissor.y + s.scissor.height));

        const int x0 = std::clamp(sx, 0, static_cast<int>(target.width));
        const int y0 = std::clamp(sy, 0, static_cast<int>(target.height));
        const int x1 = std::clamp(sx + sw, x0, static_cast<int>(target.width));
        const int y1 = std::clamp(sy + sh, y0, static_cast<int>(target.height));
        MTLScissorRect sr = {
            static_cast<NSUInteger>(x0),
            static_cast<NSUInteger>(y0),
            static_cast<NSUInteger>(std::max(0, x1 - x0)),
            static_cast<NSUInteger>(std::max(0, y1 - y0))
        };
        [enc setScissorRect:sr];
    }
    else
    {
        MTLScissorRect sr = {0, 0, target.width, target.height};
        [enc setScissorRect:sr];
    }
}

void drawScissoredClear(id<MTLRenderCommandEncoder> enc,
                        const TargetInfo& target,
                        const IRoxRenderAPI::ViewportState& s,
                        bool color,
                        bool depth,
                        bool is_offscreen)
{
    MetalContext& c = ctx();
    if (!c.clear_vs || !c.clear_fs || target.color_count == 0)
        return;

    const uint64_t pkey =
        (static_cast<uint64_t>(target.color_formats[0]) & 0xFFFFULL) |
        ((static_cast<uint64_t>(target.depth_format) & 0xFFFFULL) << 16) |
        ((static_cast<uint64_t>(target.sample_count) & 0xFFULL) << 32) |
        (color ? (1ULL << 40) : 0ULL);

    id<MTLRenderPipelineState> pso = nil;
    auto it = c.clear_pipelines.find(pkey);
    if (it != c.clear_pipelines.end())
    {
        pso = it->second;
    }
    else
    {
        MTLRenderPipelineDescriptor* desc = [[MTLRenderPipelineDescriptor alloc] init];
        desc.vertexFunction = c.clear_vs;
        desc.fragmentFunction = c.clear_fs;
        desc.rasterSampleCount = target.sample_count;
        desc.colorAttachments[0].pixelFormat = target.color_formats[0];
        desc.colorAttachments[0].writeMask = color ? MTLColorWriteMaskAll : MTLColorWriteMaskNone;
        desc.depthAttachmentPixelFormat = target.depth_format;
        desc.stencilAttachmentPixelFormat = target.stencil_format;
        NSError* err = nil;
        pso = [c.device newRenderPipelineStateWithDescriptor:desc error:&err];
        if (pso)
            c.clear_pipelines[pkey] = pso;
    }

    if (!pso)
        return;

    IRoxRenderAPI::State tmp;
    static_cast<IRoxRenderAPI::ViewportState&>(tmp) = s;
    applyViewportAndScissor(enc, tmp, target, is_offscreen);

    DepthStencilKey dsk;
    dsk.depth_test = false;
    dsk.depth_comparison = DepthTest::ALLWAYS;
    dsk.zwrite = depth;

    [enc setRenderPipelineState:pso];
    [enc setDepthStencilState:getOrCreateDepthStencil(dsk)];
    [enc setCullMode:MTLCullModeNone];

    struct ClearUniform { float rgba[4]; float depth; float pad[3]; };
    ClearUniform cu = {{s.clear_color[0], s.clear_color[1], s.clear_color[2], s.clear_color[3]},
                       s.clear_depth, {0.0f, 0.0f, 0.0f}};
    [enc setVertexBytes:&cu length:sizeof(cu) atIndex:0];
    [enc setFragmentBytes:&cu length:sizeof(cu) atIndex:0];
    [enc drawPrimitives:MTLPrimitiveTypeTriangleStrip vertexStart:0 vertexCount:4];
}

int createTextureInternal(const void* data_a[6],
                          bool is_cubemap,
                          unsigned int width,
                          unsigned int height,
                          RoxTexture::COLOR_FORMAT& format,
                          int mip_count)
{
    MetalContext& c = ctx();
    c.ensureDevice();
    if (!c.device || width == 0 || height == 0)
        return -1;
    if (is_cubemap && width != height)
        return -1;

    MTLPixelFormat mtl_fmt = MTLPixelFormatInvalid;
    bool expand_rgb32f = false;
    if (!toMtlPixelFormat(format, c.supports_bc, mtl_fmt, expand_rgb32f))
        return -1;

    const bool is_depth = (format == RoxTexture::DEPTH16 || format == RoxTexture::DEPTH32);
    const bool is_compressed = (format >= RoxTexture::DXT1);
    const bool has_data = (data_a != nullptr && data_a[0] != nullptr);
    const unsigned int max_mips = computeMaxMipLevels(width, height);
    const bool wants_auto_mips = (mip_count < 0 && has_data && !is_depth && !is_compressed && max_mips > 1);
    const unsigned int actual_mips = wants_auto_mips ? max_mips :
                                     (mip_count > 1 ? std::min<unsigned int>(static_cast<unsigned int>(mip_count), max_mips) : 1u);

    MTLTextureDescriptor* desc = [[MTLTextureDescriptor alloc] init];
    desc.textureType = is_cubemap ? MTLTextureTypeCube : MTLTextureType2D;
    desc.pixelFormat = mtl_fmt;
    desc.width = width;
    desc.height = height;
    desc.mipmapLevelCount = actual_mips;

    if (format == RoxTexture::GREYSCALE)
    {
        desc.swizzle = MTLTextureSwizzleChannelsMake(
            MTLTextureSwizzleRed, MTLTextureSwizzleRed, MTLTextureSwizzleRed, MTLTextureSwizzleOne);
    }

    // Use Private for render targets/depth/compressed/discrete GPUs; Shared for unified-memory sampled textures
    const bool use_private = is_depth || is_compressed || !c.unified_memory || !has_data;
    desc.storageMode = use_private ? MTLStorageModePrivate : MTLStorageModeShared;

    MTLTextureUsage usage = MTLTextureUsageShaderRead;
    if (!is_compressed)
        usage |= MTLTextureUsageRenderTarget;
    desc.usage = usage;

    id<MTLTexture> tex = [c.device newTextureWithDescriptor:desc];
    if (!tex)
        return -1;

    if (has_data && !is_depth)
    {
        const unsigned int faces = is_cubemap ? 6u : 1u;
        const unsigned int upload_mips = wants_auto_mips ? 1u : actual_mips;
        const size_t bpp_mtl = bytesPerPixelUncompressed(mtl_fmt);
        const size_t bpp_src = bytesPerPixelRoxUncompressed(format);

        if (use_private)
        {
            // Upload each face/mip via staging buffer blit (works on both Intel discrete & Apple Silicon)
            std::vector<float> rgb_tmp;
            c.runImmediateBlit(^(id<MTLBlitCommandEncoder> blit) {
                for (unsigned int face = 0; face < faces; ++face)
                {
                    const uint8_t* ptr = static_cast<const uint8_t*>(data_a[face]);
                    if (!ptr)
                        continue;

                    unsigned int mw = width;
                    unsigned int mh = height;
                    for (unsigned int mip = 0; mip < upload_mips; ++mip)
                    {
                        const void* upload_ptr = ptr;
                        size_t row_bytes = 0;
                        size_t img_bytes = 0;
                        size_t src_advance = 0;

                        if (is_compressed)
                        {
                            const size_t bx = (static_cast<size_t>(mw) + 3u) / 4u;
                            const size_t block_bytes = (format == RoxTexture::DXT1) ? 8u : 16u;
                            row_bytes = bx * block_bytes;
                            img_bytes = compressedMipBytes(format, mw, mh);
                            src_advance = img_bytes;
                        }
                        else if (expand_rgb32f)
                        {
                            std::vector<float> local_tmp;
                            expandRgb32fToRgba32f(reinterpret_cast<const float*>(ptr), mw, mh, local_tmp);
                            row_bytes = static_cast<size_t>(mw) * bpp_mtl;
                            img_bytes = row_bytes * static_cast<size_t>(mh);
                            src_advance = static_cast<size_t>(mw) * static_cast<size_t>(mh) * bpp_src;

                            id<MTLBuffer> st = [c.device newBufferWithBytes:local_tmp.data()
                                                                     length:img_bytes
                                                                    options:MTLResourceStorageModeShared];
                            if (st)
                            {
                                [blit copyFromBuffer:st
                                        sourceOffset:0
                                   sourceBytesPerRow:row_bytes
                                 sourceBytesPerImage:img_bytes
                                          sourceSize:MTLSizeMake(mw, mh, 1)
                                           toTexture:tex
                                    destinationSlice:face
                                    destinationLevel:mip
                                   destinationOrigin:MTLOriginMake(0, 0, 0)];
                            }
                            ptr += src_advance;
                            mw = (mw > 1) ? (mw / 2) : 1;
                            mh = (mh > 1) ? (mh / 2) : 1;
                            continue;
                        }
                        else
                        {
                            row_bytes = static_cast<size_t>(mw) * bpp_mtl;
                            img_bytes = row_bytes * static_cast<size_t>(mh);
                            src_advance = img_bytes;
                        }

                        id<MTLBuffer> st = [c.device newBufferWithBytes:upload_ptr
                                                                 length:img_bytes
                                                                options:MTLResourceStorageModeShared];
                        if (st)
                        {
                            [blit copyFromBuffer:st
                                    sourceOffset:0
                               sourceBytesPerRow:row_bytes
                             sourceBytesPerImage:img_bytes
                                      sourceSize:MTLSizeMake(mw, mh, 1)
                                       toTexture:tex
                                destinationSlice:face
                                destinationLevel:mip
                               destinationOrigin:MTLOriginMake(0, 0, 0)];
                        }

                        ptr += src_advance;
                        mw = (mw > 1) ? (mw / 2) : 1;
                        mh = (mh > 1) ? (mh / 2) : 1;
                    }
                }
                if (wants_auto_mips)
                    [blit generateMipmapsForTexture:tex];
            });
        }
        else
        {
            // Unified memory direct upload
            std::vector<float> rgb_tmp;
            for (unsigned int face = 0; face < faces; ++face)
            {
                const uint8_t* ptr = static_cast<const uint8_t*>(data_a[face]);
                if (!ptr)
                    continue;

                unsigned int mw = width;
                unsigned int mh = height;
                for (unsigned int mip = 0; mip < upload_mips; ++mip)
                {
                    const void* upload_ptr = ptr;
                    size_t row_bytes = static_cast<size_t>(mw) * bpp_mtl;
                    size_t src_advance = static_cast<size_t>(mw) * static_cast<size_t>(mh) * bpp_src;

                    if (expand_rgb32f)
                    {
                        expandRgb32fToRgba32f(reinterpret_cast<const float*>(ptr), mw, mh, rgb_tmp);
                        upload_ptr = rgb_tmp.data();
                    }

                    [tex replaceRegion:MTLRegionMake2D(0, 0, mw, mh)
                           mipmapLevel:mip
                                 slice:face
                             withBytes:upload_ptr
                           bytesPerRow:row_bytes
                         bytesPerImage:0];

                    ptr += src_advance;
                    mw = (mw > 1) ? (mw / 2) : 1;
                    mh = (mh > 1) ? (mh / 2) : 1;
                }
            }

            if (wants_auto_mips)
            {
                c.runImmediateBlit(^(id<MTLBlitCommandEncoder> blit) {
                    [blit generateMipmapsForTexture:tex];
                });
            }
        }
    }

    const int idx = s_textures.add();
    MetalTexObj& obj = s_textures.get(idx);
    obj.texture = tex;
    obj.pixel_format = mtl_fmt;
    obj.rox_format = format;
    obj.width = width;
    obj.height = height;
    obj.is_cubemap = is_cubemap;
    obj.has_mip = (actual_mips > 1);
    obj.mip_count = static_cast<int>(actual_mips);
    obj.expand_rgb32f = expand_rgb32f;
    obj.sampler_key = SamplerKey();
    obj.sampler_key.has_mip = obj.has_mip;
    obj.sampler = getOrCreateSampler(obj.sampler_key);
    return idx;
}

} // namespace

// ============================================================================
// RoxRenderMetal Implementation
// ============================================================================

bool RoxRenderMetal::isAvailable() const
{
    MetalContext& c = ctx();
    c.ensureDevice();
    return c.device != nil && c.command_queue != nil;
}

void RoxRenderMetal::setMetalLayer(void* caMetalLayer, uint width, uint height, int antialiasing)
{
    MetalContext& c = ctx();
    c.ensureDevice();
    c.layer = (__bridge CAMetalLayer*)caMetalLayer;
    if (c.layer && c.device)
    {
        c.layer.device = c.device;
        c.layer.pixelFormat = MTLPixelFormatBGRA8Unorm;
        c.layer.framebufferOnly = YES;
        c.swap_samples = c.clampSampleCount(antialiasing > 1 ? static_cast<uint32_t>(antialiasing) : 1u);
        onResize(width, height);
    }
    else
    {
        c.swap_depth = nil;
        c.swap_msaa_color = nil;
        c.swap_width = 0;
        c.swap_height = 0;
    }
}

void* RoxRenderMetal::getMetalDevice() const
{
    MetalContext& c = ctx();
    c.ensureDevice();
    return (__bridge void*)c.device;
}

void* RoxRenderMetal::getMetalCommandQueue() const
{
    MetalContext& c = ctx();
    c.ensureDevice();
    return (__bridge void*)c.command_queue;
}

void* RoxRenderMetal::getActiveCommandBuffer() const
{
    MetalContext& c = ctx();
    return (__bridge void*)c.current_cmd_buffer;
}

void* RoxRenderMetal::getActiveRenderCommandEncoder()
{
    MetalContext& c = ctx();
    if (!c.in_frame || !c.current_cmd_buffer)
        return nullptr;

    if (!c.current_encoder || c.active_target != -1)
    {
        c.endEncoder();
        const float zero_rgba[4] = {0.0f, 0.0f, 0.0f, 1.0f};
        MTLRenderPassDescriptor* rp = buildRenderPassDesc(-1, false, false, false, zero_rgba, 1.0f, 0);
        if (!rp)
            return nullptr;
        c.current_render_pass_desc = rp;
        c.current_encoder = [c.current_cmd_buffer renderCommandEncoderWithDescriptor:rp];
        c.active_target = -1;
    }
    return (__bridge void*)c.current_encoder;
}

void* RoxRenderMetal::getActiveRenderPassDescriptor()
{
    MetalContext& c = ctx();
    if (!c.in_frame || !c.current_cmd_buffer)
        return nullptr;

    if (!c.current_render_pass_desc || c.active_target != -1)
    {
        if (!getActiveRenderCommandEncoder())
            return nullptr;
    }
    return (__bridge void*)c.current_render_pass_desc;
}

bool RoxRenderMetal::isUnifiedMemory() const
{
    MetalContext& c = ctx();
    c.ensureDevice();
    return c.unified_memory;
}

void RoxRenderMetal::waitIdle()
{
    MetalContext& c = ctx();
    if (!c.command_queue)
        return;

    c.flushHeadlessCommandBuffer();
    if (c.in_frame && c.current_cmd_buffer)
        endFrame();

    // Wait for all in-flight frames to finish
    for (int i = 0; i < kMaxFramesInFlight; ++i)
        dispatch_semaphore_wait(c.frame_semaphore, DISPATCH_TIME_FOREVER);
    for (int i = 0; i < kMaxFramesInFlight; ++i)
        dispatch_semaphore_signal(c.frame_semaphore);
}

void RoxRenderMetal::onResize(uint width, uint height)
{
    MetalContext& c = ctx();
    c.ensureDevice();
    if (width == 0 || height == 0)
        return;
    if (c.swap_width == width && c.swap_height == height && c.swap_depth != nil)
        return;

    c.swap_width = width;
    c.swap_height = height;
    if (c.layer)
        c.layer.drawableSize = CGSizeMake(width, height);
    c.recreateSwapchainAttachments();
}

bool RoxRenderMetal::beginFrame()
{
    MetalContext& c = ctx();
    c.ensureDevice();
    if (!c.device || !c.command_queue || !c.layer)
        return false;

    if (c.in_frame)
        return true;

    dispatch_semaphore_wait(c.frame_semaphore, DISPATCH_TIME_FOREVER);
    c.rings[c.frame_index].reset();

    id<CAMetalDrawable> drawable = [c.layer nextDrawable];
    if (!drawable)
    {
        dispatch_semaphore_signal(c.frame_semaphore);
        return false;
    }

    const uint32_t dw = static_cast<uint32_t>(drawable.texture.width);
    const uint32_t dh = static_cast<uint32_t>(drawable.texture.height);
    if (dw != c.swap_width || dh != c.swap_height || !c.swap_depth)
    {
        c.swap_width = dw;
        c.swap_height = dh;
        c.recreateSwapchainAttachments();
    }

    c.current_drawable = drawable;
    c.current_cmd_buffer = [c.command_queue commandBuffer];
    c.current_encoder = nil;
    c.current_render_pass_desc = nil;
    c.active_target = -2;
    c.headless_cmd = false;
    c.in_frame = true;
    return true;
}

void RoxRenderMetal::endFrame()
{
    MetalContext& c = ctx();
    if (!c.in_frame)
        return;

    c.endEncoder();

    id<MTLCommandBuffer> cb = c.current_cmd_buffer;
    id<CAMetalDrawable> drawable = c.current_drawable;
    dispatch_semaphore_t sem = c.frame_semaphore;

    c.current_cmd_buffer = nil;
    c.current_drawable = nil;
    c.current_render_pass_desc = nil;
    c.in_frame = false;
    c.frame_index = (c.frame_index + 1) % kMaxFramesInFlight;

    if (cb)
    {
        if (drawable)
            [cb presentDrawable:drawable];
        [cb addCompletedHandler:^(id<MTLCommandBuffer>) {
            dispatch_semaphore_signal(sem);
        }];
        [cb commit];
    }
    else
    {
        dispatch_semaphore_signal(sem);
    }
}

void RoxRenderMetal::invalidateCachedState()
{
    ctx().applied_state = State();
}

void RoxRenderMetal::applyState(const State& s)
{
    ctx().applied_state = s;
}

// ============================================================================
// Shaders & Uniform Buffers
// ============================================================================

int RoxRenderMetal::createShader(const char* vertex_code, const char* fragment_code)
{
    MetalContext& c = ctx();
    c.ensureDevice();
    if (!c.device || !vertex_code || !fragment_code)
        return -1;

    MetalTranspileResult tr;
    if (!transpileGlslToMetal(vertex_code, fragment_code, tr))
    {
        log() << "RoxRenderMetal: Shader transpilation failed:\n" << tr.error << "\n";
        return -1;
    }

    MTLCompileOptions* opts = [[MTLCompileOptions alloc] init];
    opts.languageVersion = MTLLanguageVersion2_1;

    NSError* err = nil;
    NSString* vs_src = [NSString stringWithUTF8String:tr.vertex_msl.c_str()];
    id<MTLLibrary> vs_lib = [c.device newLibraryWithSource:vs_src options:opts error:&err];
    if (!vs_lib)
    {
        log() << "RoxRenderMetal: Metal vertex shader compile failed: "
              << (err ? [[err localizedDescription] UTF8String] : "unknown") << "\n"
              << tr.vertex_msl << "\n";
        return -1;
    }

    err = nil;
    NSString* fs_src = [NSString stringWithUTF8String:tr.fragment_msl.c_str()];
    id<MTLLibrary> fs_lib = [c.device newLibraryWithSource:fs_src options:opts error:&err];
    if (!fs_lib)
    {
        log() << "RoxRenderMetal: Metal fragment shader compile failed: "
              << (err ? [[err localizedDescription] UTF8String] : "unknown") << "\n"
              << tr.fragment_msl << "\n";
        return -1;
    }

    NSString* vs_entry = [NSString stringWithUTF8String:tr.vertex_entry.c_str()];
    NSString* fs_entry = [NSString stringWithUTF8String:tr.fragment_entry.c_str()];
    id<MTLFunction> vs_fn = [vs_lib newFunctionWithName:vs_entry];
    id<MTLFunction> fs_fn = [fs_lib newFunctionWithName:fs_entry];
    if (!vs_fn || !fs_fn)
    {
        log() << "RoxRenderMetal: Missing MSL entry point function ("
              << tr.vertex_entry << " / " << tr.fragment_entry << ")\n";
        return -1;
    }

    const int idx = s_shaders.add();
    MetalShaderObj& obj = s_shaders.get(idx);
    obj.vertex_fn = vs_fn;
    obj.fragment_fn = fs_fn;
    obj.vertex_attributes = std::move(tr.vertex_attributes);
    obj.uniforms = std::move(tr.uniforms);
    obj.vs_ubo_size = tr.vs_ubo_size;
    obj.fs_ubo_size = tr.fs_ubo_size;
    obj.vs_flip_y_offset = tr.vs_flip_y_offset;
    obj.mat_mvp_offset = tr.mat_mvp_offset;
    obj.mat_mv_offset = tr.mat_mv_offset;
    obj.mat_p_offset = tr.mat_p_offset;
    return idx;
}

RoxRenderMetal::uint RoxRenderMetal::getUniformsCount(int shader)
{
    if (!s_shaders.isValid(shader))
        return 0;
    return static_cast<uint>(s_shaders.get(shader).uniforms.size());
}

RoxShader::Uniform RoxRenderMetal::getUniform(int shader, int idx)
{
    if (!s_shaders.isValid(shader))
        return RoxShader::Uniform();
    const MetalShaderObj& sh = s_shaders.get(shader);
    if (idx < 0 || idx >= static_cast<int>(sh.uniforms.size()))
        return RoxShader::Uniform();
    RoxShader::Uniform u;
    u.name = sh.uniforms[idx].name;
    u.type = sh.uniforms[idx].type;
    u.array_size = sh.uniforms[idx].array_size;
    return u;
}

void RoxRenderMetal::removeShader(int shader)
{
    if (!s_shaders.isValid(shader))
        return;
    ctx().evictPipelinesForShader(shader);
    s_shaders.remove(shader);
}

int RoxRenderMetal::createUniformBuffer(int shader)
{
    if (!s_shaders.isValid(shader))
        return -1;
    const MetalShaderObj& sh = s_shaders.get(shader);
    const int idx = s_ubufs.add();
    MetalUniformBufObj& u = s_ubufs.get(idx);
    u.shader_idx = shader;
    u.vs_data.assign(sh.vs_ubo_size, 0);
    u.fs_data.assign(sh.fs_ubo_size, 0);
    return idx;
}

void RoxRenderMetal::setUniform(int uniform_buffer, int idx, const float* buf, uint count)
{
    if (!buf || count == 0 || !s_ubufs.isValid(uniform_buffer))
        return;
    MetalUniformBufObj& ubuf = s_ubufs.get(uniform_buffer);
    if (!s_shaders.isValid(ubuf.shader_idx))
        return;
    const MetalShaderObj& sh = s_shaders.get(ubuf.shader_idx);
    if (idx < 0 || idx >= static_cast<int>(sh.uniforms.size()))
        return;

    const MetalUniformBinding& b = sh.uniforms[idx];
    if (b.vs_byte_offset >= 0)
        packUniformBytes(ubuf.vs_data, b.vs_byte_offset, b.vs_array_stride, b.vs_matrix_stride,
                         b.type, b.array_size, buf, count);
    if (b.fs_byte_offset >= 0)
        packUniformBytes(ubuf.fs_data, b.fs_byte_offset, b.fs_array_stride, b.fs_matrix_stride,
                         b.type, b.array_size, buf, count);
}

void RoxRenderMetal::removeUniformBuffer(int uniform_buffer)
{
    if (!s_ubufs.isValid(uniform_buffer))
        return;
    s_ubufs.remove(uniform_buffer);
}

// ============================================================================
// Vertex & Index Buffers
// ============================================================================

int RoxRenderMetal::createVertexBuffer(const void* data, uint stride, uint count, RoxVBO::USAGE_HINT usage)
{
    MetalContext& c = ctx();
    c.ensureDevice();
    if (!c.device || stride == 0 || count == 0)
        return -1;

    const size_t byte_size = static_cast<size_t>(stride) * static_cast<size_t>(count);
    const bool is_dynamic = (usage != RoxVBO::STATIC_DRAW);

    const int idx = s_vbufs.add();
    MetalVertexBufObj& v = s_vbufs.get(idx);
    v.stride = stride;
    v.count = count;
    v.usage = usage;
    v.is_dynamic = is_dynamic;
    v.vdesc_id = c.internVertexDesc(v.layout, stride);
    v.vdesc_valid = true;

    if (is_dynamic)
    {
        v.shadow.resize(byte_size);
        if (data)
            std::memcpy(v.shadow.data(), data, byte_size);
    }
    else
    {
        v.gpu_buffer = createStaticBufferWithData(data, byte_size);
        if (!v.gpu_buffer)
        {
            s_vbufs.remove(idx);
            return -1;
        }
    }
    return idx;
}

void RoxRenderMetal::setVertexLayout(int idx, RoxVBO::Layout layout)
{
    if (!s_vbufs.isValid(idx))
        return;
    MetalVertexBufObj& v = s_vbufs.get(idx);
    v.layout = layout;
    v.vdesc_id = ctx().internVertexDesc(layout, v.stride);
    v.vdesc_valid = true;
}

void RoxRenderMetal::updateVertexBuffer(int idx, const void* data)
{
    if (!data || !s_vbufs.isValid(idx))
        return;
    MetalVertexBufObj& v = s_vbufs.get(idx);
    const size_t byte_size = static_cast<size_t>(v.stride) * static_cast<size_t>(v.count);
    if (byte_size == 0)
        return;

    if (v.is_dynamic)
    {
        if (v.shadow.size() != byte_size)
            v.shadow.resize(byte_size);
        std::memcpy(v.shadow.data(), data, byte_size);
    }
    else if (v.gpu_buffer)
    {
        if (v.gpu_buffer.storageMode == MTLStorageModeShared)
        {
            std::memcpy([v.gpu_buffer contents], data, byte_size);
        }
        else
        {
            MetalContext& c = ctx();
            id<MTLBuffer> staging = [c.device newBufferWithBytes:data length:byte_size options:MTLResourceStorageModeShared];
            if (staging)
            {
                c.runImmediateBlit(^(id<MTLBlitCommandEncoder> blit) {
                    [blit copyFromBuffer:staging sourceOffset:0 toBuffer:v.gpu_buffer destinationOffset:0 size:byte_size];
                });
            }
        }
    }
}

bool RoxRenderMetal::getVertexData(int idx, void* data)
{
    if (!data || !s_vbufs.isValid(idx))
        return false;
    const MetalVertexBufObj& v = s_vbufs.get(idx);
    return readBackBuffer(v.gpu_buffer, v.shadow, v.is_dynamic,
                          static_cast<size_t>(v.stride) * static_cast<size_t>(v.count), data);
}

void RoxRenderMetal::removeVertexBuffer(int idx)
{
    if (!s_vbufs.isValid(idx))
        return;
    s_vbufs.remove(idx);
}

int RoxRenderMetal::createIndexBuffer(const void* data, RoxVBO::INDEX_SIZE size, uint indices_count,
                                      RoxVBO::USAGE_HINT usage)
{
    MetalContext& c = ctx();
    c.ensureDevice();
    if (!c.device || indices_count == 0)
        return -1;

    const size_t byte_size = static_cast<size_t>(size) * static_cast<size_t>(indices_count);
    const bool is_dynamic = (usage != RoxVBO::STATIC_DRAW);

    const int idx = s_ibufs.add();
    MetalIndexBufObj& ib = s_ibufs.get(idx);
    ib.type = size;
    ib.count = indices_count;
    ib.usage = usage;
    ib.is_dynamic = is_dynamic;

    if (is_dynamic)
    {
        ib.shadow.resize(byte_size);
        if (data)
            std::memcpy(ib.shadow.data(), data, byte_size);
    }
    else
    {
        ib.gpu_buffer = createStaticBufferWithData(data, byte_size);
        if (!ib.gpu_buffer)
        {
            s_ibufs.remove(idx);
            return -1;
        }
    }
    return idx;
}

void RoxRenderMetal::updateIndexBuffer(int idx, const void* data)
{
    if (!data || !s_ibufs.isValid(idx))
        return;
    MetalIndexBufObj& ib = s_ibufs.get(idx);
    const size_t byte_size = static_cast<size_t>(ib.type) * static_cast<size_t>(ib.count);
    if (byte_size == 0)
        return;

    if (ib.is_dynamic)
    {
        if (ib.shadow.size() != byte_size)
            ib.shadow.resize(byte_size);
        std::memcpy(ib.shadow.data(), data, byte_size);
    }
    else if (ib.gpu_buffer)
    {
        if (ib.gpu_buffer.storageMode == MTLStorageModeShared)
        {
            std::memcpy([ib.gpu_buffer contents], data, byte_size);
        }
        else
        {
            MetalContext& c = ctx();
            id<MTLBuffer> staging = [c.device newBufferWithBytes:data length:byte_size options:MTLResourceStorageModeShared];
            if (staging)
            {
                c.runImmediateBlit(^(id<MTLBlitCommandEncoder> blit) {
                    [blit copyFromBuffer:staging sourceOffset:0 toBuffer:ib.gpu_buffer destinationOffset:0 size:byte_size];
                });
            }
        }
    }
}

bool RoxRenderMetal::getIndexData(int idx, void* data)
{
    if (!data || !s_ibufs.isValid(idx))
        return false;
    const MetalIndexBufObj& ib = s_ibufs.get(idx);
    return readBackBuffer(ib.gpu_buffer, ib.shadow, ib.is_dynamic,
                          static_cast<size_t>(ib.type) * static_cast<size_t>(ib.count), data);
}

void RoxRenderMetal::removeIndexBuffer(int idx)
{
    if (!s_ibufs.isValid(idx))
        return;
    s_ibufs.remove(idx);
}

// ============================================================================
// Textures & Samplers
// ============================================================================

int RoxRenderMetal::createTexture(const void* data, uint width, uint height, RoxTexture::COLOR_FORMAT& format,
                                  int mip_count)
{
    const void* faces[6] = {data, nullptr, nullptr, nullptr, nullptr, nullptr};
    return createTextureInternal(faces, false, width, height, format, mip_count);
}

int RoxRenderMetal::createCubemap(const void* data[6], uint width, RoxTexture::COLOR_FORMAT& format, int mip_count)
{
    return createTextureInternal(data, true, width, width, format, mip_count);
}

void RoxRenderMetal::updateTexture(int idx, const void* data, uint x, uint y, uint width, uint height, int mip)
{
    if (!data || !s_textures.isValid(idx) || width == 0 || height == 0)
        return;

    MetalTexObj& t = s_textures.get(idx);
    if (!t.texture || t.rox_format >= RoxTexture::DEPTH16)
        return;

    const int target_mip = (mip < 0) ? 0 : mip;
    if (target_mip >= t.mip_count)
        return;

    const size_t bpp_mtl = bytesPerPixelUncompressed(t.pixel_format);
    if (bpp_mtl == 0)
        return;

    std::vector<float> rgb_tmp;
    const void* upload_ptr = data;
    if (t.expand_rgb32f)
    {
        expandRgb32fToRgba32f(static_cast<const float*>(data), width, height, rgb_tmp);
        upload_ptr = rgb_tmp.data();
    }

    const size_t row_bytes = static_cast<size_t>(width) * bpp_mtl;
    const size_t img_bytes = row_bytes * static_cast<size_t>(height);

    MetalContext& c = ctx();
    if (t.texture.storageMode == MTLStorageModeShared)
    {
        [t.texture replaceRegion:MTLRegionMake2D(x, y, width, height)
                     mipmapLevel:static_cast<NSUInteger>(target_mip)
                       withBytes:upload_ptr
                     bytesPerRow:row_bytes];
        if (t.has_mip && mip < 0 && t.texture.mipmapLevelCount > 1)
        {
            c.runImmediateBlit(^(id<MTLBlitCommandEncoder> blit) {
                [blit generateMipmapsForTexture:t.texture];
            });
        }
    }
    else
    {
        id<MTLBuffer> staging = [c.device newBufferWithBytes:upload_ptr
                                                      length:img_bytes
                                                     options:MTLResourceStorageModeShared];
        if (staging)
        {
            c.runImmediateBlit(^(id<MTLBlitCommandEncoder> blit) {
                [blit copyFromBuffer:staging
                        sourceOffset:0
                   sourceBytesPerRow:row_bytes
                 sourceBytesPerImage:img_bytes
                          sourceSize:MTLSizeMake(width, height, 1)
                           toTexture:t.texture
                    destinationSlice:0
                    destinationLevel:static_cast<NSUInteger>(target_mip)
                   destinationOrigin:MTLOriginMake(x, y, 0)];
                if (t.has_mip && mip < 0 && t.texture.mipmapLevelCount > 1)
                    [blit generateMipmapsForTexture:t.texture];
            });
        }
    }
}

void RoxRenderMetal::setTextureWrap(int idx, RoxTexture::WRAP s, RoxTexture::WRAP t)
{
    if (!s_textures.isValid(idx))
        return;
    MetalTexObj& tex = s_textures.get(idx);
    tex.sampler_key.wrap_s = s;
    tex.sampler_key.wrap_t = t;
    tex.sampler = getOrCreateSampler(tex.sampler_key);
}

void RoxRenderMetal::setTextureFilter(int idx, RoxTexture::FILTER minification, RoxTexture::FILTER magnification,
                                      RoxTexture::FILTER mipmap, uint aniso)
{
    if (!s_textures.isValid(idx))
        return;
    MetalTexObj& tex = s_textures.get(idx);
    tex.sampler_key.min_filter = minification;
    tex.sampler_key.mag_filter = magnification;
    tex.sampler_key.mip_filter = mipmap;
    tex.sampler_key.has_mip = tex.has_mip;
    tex.sampler_key.aniso = std::max(1u, aniso);
    tex.sampler = getOrCreateSampler(tex.sampler_key);
}

bool RoxRenderMetal::getTextureData(int texture, uint x, uint y, uint w, uint h, void* data)
{
    if (!data || w == 0 || h == 0 || !s_textures.isValid(texture))
        return false;
    if (x > std::numeric_limits<uint>::max() - w || y > std::numeric_limits<uint>::max() - h)
        return false;

    const MetalTexObj& t = s_textures.get(texture);
    if (!t.texture || t.rox_format >= RoxTexture::DXT1)
        return false;

    const size_t bpp_mtl = bytesPerPixelUncompressed(t.pixel_format);
    const size_t bpp_out = bytesPerPixelRoxUncompressed(t.rox_format);
    if (bpp_mtl == 0 || bpp_out == 0)
        return false;

    MetalContext& c = ctx();
    c.flushHeadlessCommandBuffer();
    if (c.in_frame && c.current_cmd_buffer)
    {
        c.endEncoder();
        // Commit/wait so readback sees all pending writes in this frame
    }

    const size_t row_bytes = static_cast<size_t>(w) * bpp_mtl;
    const size_t face_bytes = row_bytes * static_cast<size_t>(h);
    const unsigned int faces = t.is_cubemap ? 6u : 1u;

    id<MTLBuffer> staging = [c.device newBufferWithLength:face_bytes * faces options:MTLResourceStorageModeShared];
    if (!staging)
        return false;

    c.runImmediateBlit(^(id<MTLBlitCommandEncoder> blit) {
        for (unsigned int face = 0; face < faces; ++face)
        {
            [blit copyFromTexture:t.texture
                      sourceSlice:face
                      sourceLevel:0
                     sourceOrigin:MTLOriginMake(x, y, 0)
                       sourceSize:MTLSizeMake(w, h, 1)
                         toBuffer:staging
                destinationOffset:face_bytes * face
           destinationBytesPerRow:row_bytes
         destinationBytesPerImage:face_bytes];
        }
    });

    const uint8_t* src = static_cast<const uint8_t*>([staging contents]);
    if (t.expand_rgb32f)
    {
        const size_t out_face_pixels = static_cast<size_t>(w) * static_cast<size_t>(h);
        const float* fsrc = reinterpret_cast<const float*>(src);
        float* fdst = static_cast<float*>(data);
        for (size_t p = 0; p < out_face_pixels * faces; ++p)
        {
            fdst[p * 3u + 0u] = fsrc[p * 4u + 0u];
            fdst[p * 3u + 1u] = fsrc[p * 4u + 1u];
            fdst[p * 3u + 2u] = fsrc[p * 4u + 2u];
        }
    }
    else
    {
        std::memcpy(data, src, face_bytes * faces);
    }

    return true;
}

void RoxRenderMetal::removeTexture(int texture)
{
    if (!s_textures.isValid(texture))
        return;
    s_textures.remove(texture);
}

RoxRenderMetal::uint RoxRenderMetal::getMaxTextureDimension()
{
    MetalContext& c = ctx();
    c.ensureDevice();
    if (!c.device)
        return 0;
    return 16384u;
}

bool RoxRenderMetal::isTextureFormatSupported(RoxTexture::COLOR_FORMAT format)
{
    MetalContext& c = ctx();
    c.ensureDevice();
    MTLPixelFormat unused_fmt = MTLPixelFormatInvalid;
    bool unused_expand = false;
    return toMtlPixelFormat(format, c.supports_bc, unused_fmt, unused_expand);
}

// ============================================================================
// Render Targets (FBOs)
// ============================================================================

int RoxRenderMetal::createTarget(uint width, uint height, uint samples, const int* attachment_textures,
                                 const int* attachment_sides, uint attachment_count, int depth_texture)
{
    MetalContext& c = ctx();
    c.ensureDevice();
    if (!c.device || width == 0 || height == 0)
        return -1;

    const uint32_t actual_samples = c.clampSampleCount(samples > 1 ? samples : 1u);
    const unsigned int count = std::min<unsigned int>(attachment_count, kMaxColorAttachments);

    const int idx = s_fbos.add();
    MetalFboObj& f = s_fbos.get(idx);
    f.width = width;
    f.height = height;
    f.samples = actual_samples;
    f.color_attachments.resize(count);

    bool has_color = false;
    for (unsigned int i = 0; i < count; ++i)
    {
        const int tidx = attachment_textures ? attachment_textures[i] : -1;
        if (tidx < 0 || !s_textures.isValid(tidx))
            continue;

        has_color = true;
        f.color_attachments[i].tex_idx = tidx;
        f.color_attachments[i].cubemap_side = attachment_sides ? attachment_sides[i] : -1;

        if (actual_samples > 1)
        {
            const MetalTexObj& tex = s_textures.get(tidx);
            MTLTextureDescriptor* desc =
                [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:tex.pixel_format
                                                                   width:width
                                                                  height:height
                                                               mipmapped:NO];
            desc.textureType = MTLTextureType2DMultisample;
            desc.sampleCount = actual_samples;
            desc.storageMode = MTLStorageModePrivate;
            desc.usage = MTLTextureUsageRenderTarget;
            f.color_attachments[i].msaa_texture = [c.device newTextureWithDescriptor:desc];
        }
    }

    if (depth_texture >= 0 && s_textures.isValid(depth_texture))
    {
        f.depth_tex_idx = depth_texture;
        if (actual_samples > 1)
        {
            const MetalTexObj& dt = s_textures.get(depth_texture);
            MTLTextureDescriptor* desc =
                [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:dt.pixel_format
                                                                   width:width
                                                                  height:height
                                                               mipmapped:NO];
            desc.textureType = MTLTextureType2DMultisample;
            desc.sampleCount = actual_samples;
            desc.storageMode = MTLStorageModePrivate;
            desc.usage = MTLTextureUsageRenderTarget;
            f.msaa_depth_texture = [c.device newTextureWithDescriptor:desc];
        }
    }
    else if (actual_samples > 1)
    {
        MTLTextureDescriptor* desc =
            [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatDepth32Float
                                                               width:width
                                                              height:height
                                                           mipmapped:NO];
        desc.textureType = MTLTextureType2DMultisample;
        desc.sampleCount = actual_samples;
        desc.storageMode = MTLStorageModePrivate;
        desc.usage = MTLTextureUsageRenderTarget;
        f.msaa_depth_texture = [c.device newTextureWithDescriptor:desc];
    }

    f.depth_only = !has_color && f.depth_tex_idx >= 0;
    return idx;
}

void RoxRenderMetal::resolveTarget(int idx)
{
    if (!s_fbos.isValid(idx))
        return;

    MetalContext& c = ctx();
    if (c.active_target == idx)
        c.endEncoder(); // Ending the encoder executes MSAA resolve

    const MetalFboObj& f = s_fbos.get(idx);
    for (const auto& a : f.color_attachments)
    {
        if (a.tex_idx < 0 || !s_textures.isValid(a.tex_idx))
            continue;
        const MetalTexObj& tex = s_textures.get(a.tex_idx);
        if (tex.has_mip && tex.texture && tex.texture.mipmapLevelCount > 1)
        {
            c.runImmediateBlit(^(id<MTLBlitCommandEncoder> blit) {
                [blit generateMipmapsForTexture:tex.texture];
            });
        }
    }

    if (c.headless_cmd)
        c.flushHeadlessCommandBuffer();
}

void RoxRenderMetal::removeTarget(int idx)
{
    if (!s_fbos.isValid(idx))
        return;
    MetalContext& c = ctx();
    if (c.active_target == idx)
        c.endEncoder();
    s_fbos.remove(idx);
}

RoxRenderMetal::uint RoxRenderMetal::getMaxTargetAttachments()
{
    return kMaxColorAttachments;
}

RoxRenderMetal::uint RoxRenderMetal::getMaxTargetMsaa()
{
    MetalContext& c = ctx();
    c.ensureDevice();
    if (!c.device)
        return 1;
    if ([c.device supportsTextureSampleCount:8]) return 8;
    if ([c.device supportsTextureSampleCount:4]) return 4;
    if ([c.device supportsTextureSampleCount:2]) return 2;
    return 1;
}

// ============================================================================
// Camera, Clear & Draw
// ============================================================================

void RoxRenderMetal::setCamera(const RoxMath::Matrix4& modelview, const RoxMath::Matrix4& projection)
{
    MetalContext& c = ctx();
    c.modelview = modelview;
    c.projection = projection;
}

void RoxRenderMetal::clear(const ViewportState& s, bool color, bool depth, bool stencil)
{
    if (!color && !depth && !stencil)
        return;

    MetalContext& c = ctx();
    c.ensureDevice();
    if (!c.device || !c.command_queue)
        return;

    if (s.target < 0 && !c.in_frame)
        return;

    c.ensureCommandBuffer();
    if (!c.current_cmd_buffer)
        return;

    const TargetInfo target = queryTargetInfo(s.target);
    if (!target.valid)
        return;

    const bool is_offscreen = (s.target >= 0);

    c.endEncoder();

    if (!s.scissor_enabled)
    {
        MTLRenderPassDescriptor* rp = buildRenderPassDesc(
            s.target, color, depth, stencil, s.clear_color, s.clear_depth, s.clear_stencil);
        if (!rp)
            return;
        if (s.target < 0)
            c.current_render_pass_desc = rp;
        c.current_encoder = [c.current_cmd_buffer renderCommandEncoderWithDescriptor:rp];
        c.active_target = s.target;
    }
    else
    {
        MTLRenderPassDescriptor* rp = buildRenderPassDesc(
            s.target, false, false, false, s.clear_color, s.clear_depth, s.clear_stencil);
        if (!rp)
            return;
        if (s.target < 0)
            c.current_render_pass_desc = rp;
        c.current_encoder = [c.current_cmd_buffer renderCommandEncoderWithDescriptor:rp];
        c.active_target = s.target;
        drawScissoredClear(c.current_encoder, target, s, color, depth, is_offscreen);
    }
}

void RoxRenderMetal::draw(const State& s)
{
    MetalContext& c = ctx();
    c.ensureDevice();
    if (!c.device || !c.command_queue)
        return;

    if (s.target < 0 && !c.in_frame)
        return;

    if (!s_vbufs.isValid(s.vertex_buffer) || !s_shaders.isValid(s.shader) || s.index_count == 0)
        return;

    const TargetInfo target = queryTargetInfo(s.target);
    if (!target.valid)
        return;

    c.ensureCommandBuffer();
    if (!c.current_cmd_buffer)
        return;

    if (!c.current_encoder || c.active_target != s.target)
    {
        c.endEncoder();
        MTLRenderPassDescriptor* rp = buildRenderPassDesc(
            s.target, false, false, false, s.clear_color, s.clear_depth, s.clear_stencil);
        if (!rp)
            return;
        if (s.target < 0)
            c.current_render_pass_desc = rp;
        c.current_encoder = [c.current_cmd_buffer renderCommandEncoderWithDescriptor:rp];
        c.active_target = s.target;
    }

    const MetalShaderObj& sh = s_shaders.get(s.shader);
    const MetalVertexBufObj& vb = s_vbufs.get(s.vertex_buffer);
    const bool is_offscreen = (s.target >= 0);

    id<MTLRenderPipelineState> pso = getOrCreatePipeline(sh, vb, target, s);
    if (!pso)
        return;

    id<MTLRenderCommandEncoder> enc = c.current_encoder;
    applyViewportAndScissor(enc, s, target, is_offscreen);

    [enc setRenderPipelineState:pso];

    DepthStencilKey dsk;
    dsk.depth_test = s.depth_test;
    dsk.depth_comparison = s.depth_comparison;
    dsk.zwrite = s.zwrite;
    [enc setDepthStencilState:getOrCreateDepthStencil(dsk)];

    // Match OpenGL front-face culling; invert winding on offscreen FBOs where _rox_flip_y = -1
    if (s.cull_face)
    {
        const bool is_ccw = (s.cull_order == CullFace::CCW);
        const bool flip_winding = is_offscreen;
        const bool effective_ccw = flip_winding ? !is_ccw : is_ccw;
        [enc setFrontFacingWinding:effective_ccw ? MTLWindingCounterClockwise : MTLWindingClockwise];
        [enc setCullMode:MTLCullModeBack];
    }
    else
    {
        [enc setCullMode:MTLCullModeNone];
    }

    // Bind vertex buffer at slot 0 (dynamic buffers stream from current frame's ring arena)
    RingArena& ring = c.rings[c.frame_index];
    if (vb.is_dynamic)
    {
        if (vb.shadow.empty())
            return;
        id<MTLBuffer> rbuf = nil;
        size_t roff = 0;
        if (!ring.allocate(c.device, vb.shadow.size(), rbuf, roff))
            return;
        std::memcpy(static_cast<uint8_t*>([rbuf contents]) + roff, vb.shadow.data(), vb.shadow.size());
        [enc setVertexBuffer:rbuf offset:roff atIndex:0];
    }
    else
    {
        if (!vb.gpu_buffer)
            return;
        [enc setVertexBuffer:vb.gpu_buffer offset:0 atIndex:0];
    }

    // Bind constant (0,0,0,1) fallback attribute buffer at slot 30
    [enc setVertexBuffer:c.default_attrib_buffer offset:0 atIndex:kDefaultAttribBufferIndex];

    // Prepare & bind VS/FS uniform buffers
    const bool valid_ubuf = (s.uniform_buffer >= 0 && s_ubufs.isValid(s.uniform_buffer));
    if (sh.vs_ubo_size > 0)
    {
        static thread_local std::vector<uint8_t> s_vs_scratch;
        if (valid_ubuf)
        {
            const auto& ubuf = s_ubufs.get(s.uniform_buffer);
            s_vs_scratch = ubuf.vs_data;
            if (s_vs_scratch.size() < sh.vs_ubo_size)
                s_vs_scratch.resize(sh.vs_ubo_size, 0);
        }
        else
        {
            s_vs_scratch.assign(sh.vs_ubo_size, 0);
        }

        if (sh.vs_flip_y_offset >= 0 &&
            static_cast<size_t>(sh.vs_flip_y_offset) + sizeof(float) <= s_vs_scratch.size())
        {
            const float flip_y = is_offscreen ? -1.0f : 1.0f;
            std::memcpy(s_vs_scratch.data() + sh.vs_flip_y_offset, &flip_y, sizeof(float));
        }

        if (sh.mat_mvp_offset >= 0 &&
            static_cast<size_t>(sh.mat_mvp_offset) + 64u <= s_vs_scratch.size())
        {
            const RoxMath::Matrix4 mvp = c.modelview * c.projection;
            std::memcpy(s_vs_scratch.data() + sh.mat_mvp_offset, mvp[0], 64u);
        }
        if (sh.mat_mv_offset >= 0 &&
            static_cast<size_t>(sh.mat_mv_offset) + 64u <= s_vs_scratch.size())
        {
            std::memcpy(s_vs_scratch.data() + sh.mat_mv_offset, c.modelview[0], 64u);
        }
        if (sh.mat_p_offset >= 0 &&
            static_cast<size_t>(sh.mat_p_offset) + 64u <= s_vs_scratch.size())
        {
            std::memcpy(s_vs_scratch.data() + sh.mat_p_offset, c.projection[0], 64u);
        }

        if (s_vs_scratch.size() <= kInlineBytesThreshold)
        {
            [enc setVertexBytes:s_vs_scratch.data() length:s_vs_scratch.size() atIndex:1];
        }
        else
        {
            id<MTLBuffer> rbuf = nil;
            size_t roff = 0;
            if (ring.allocate(c.device, s_vs_scratch.size(), rbuf, roff))
            {
                std::memcpy(static_cast<uint8_t*>([rbuf contents]) + roff,
                            s_vs_scratch.data(), s_vs_scratch.size());
                [enc setVertexBuffer:rbuf offset:roff atIndex:1];
            }
        }
    }

    if (sh.fs_ubo_size > 0 && valid_ubuf)
    {
        const auto& ubuf = s_ubufs.get(s.uniform_buffer);
        if (!ubuf.fs_data.empty())
        {
            if (ubuf.fs_data.size() <= kInlineBytesThreshold)
            {
                [enc setFragmentBytes:ubuf.fs_data.data() length:ubuf.fs_data.size() atIndex:0];
            }
            else
            {
                id<MTLBuffer> rbuf = nil;
                size_t roff = 0;
                if (ring.allocate(c.device, ubuf.fs_data.size(), rbuf, roff))
                {
                    std::memcpy(static_cast<uint8_t*>([rbuf contents]) + roff,
                                ubuf.fs_data.data(), ubuf.fs_data.size());
                    [enc setFragmentBuffer:rbuf offset:roff atIndex:0];
                }
            }
        }
    }

    // Bind textures & samplers matching reflected sampler slots
    for (const auto& u : sh.uniforms)
    {
        if (u.sampler_slot < 0 || u.sampler_slot >= static_cast<int>(State::max_layers))
            continue;
        const int tidx = s.textures[u.sampler_slot];
        if (tidx < 0 || !s_textures.isValid(tidx))
            continue;
        const MetalTexObj& tex = s_textures.get(tidx);
        if (!tex.texture)
            continue;
        if (u.sampler_in_fs)
        {
            [enc setFragmentTexture:tex.texture atIndex:static_cast<NSUInteger>(u.sampler_slot)];
            if (tex.sampler)
                [enc setFragmentSamplerState:tex.sampler atIndex:static_cast<NSUInteger>(u.sampler_slot)];
        }
        if (u.sampler_in_vs)
        {
            [enc setVertexTexture:tex.texture atIndex:static_cast<NSUInteger>(u.sampler_slot)];
            if (tex.sampler)
                [enc setVertexSamplerState:tex.sampler atIndex:static_cast<NSUInteger>(u.sampler_slot)];
        }
    }

    const MTLPrimitiveType prim = toMtlPrimitive(s.primitive);
    const NSUInteger instances = (s.instances_count > 1) ? s.instances_count : 1;

    if (s.index_buffer >= 0)
    {
        if (!s_ibufs.isValid(s.index_buffer))
            return;
        const MetalIndexBufObj& ib = s_ibufs.get(s.index_buffer);
        const MTLIndexType itype = (ib.type == RoxVBO::INDEX_4D) ? MTLIndexTypeUInt32 : MTLIndexTypeUInt16;
        const size_t base_offset = static_cast<size_t>(s.index_offset) * static_cast<size_t>(ib.type);

        id<MTLBuffer> bound_ib = nil;
        size_t bound_off = base_offset;
        if (ib.is_dynamic)
        {
            if (ib.shadow.empty())
                return;
            if (!ring.allocate(c.device, ib.shadow.size(), bound_ib, bound_off))
                return;
            std::memcpy(static_cast<uint8_t*>([bound_ib contents]) + bound_off,
                        ib.shadow.data(), ib.shadow.size());
            bound_off += base_offset;
        }
        else
        {
            bound_ib = ib.gpu_buffer;
        }

        if (!bound_ib)
            return;

        [enc drawIndexedPrimitives:prim
                        indexCount:s.index_count
                         indexType:itype
                       indexBuffer:bound_ib
                 indexBufferOffset:bound_off
                     instanceCount:instances];
    }
    else
    {
        [enc drawPrimitives:prim
                vertexStart:s.index_offset
                vertexCount:s.index_count
              instanceCount:instances];
    }
}

bool RoxRenderMetal::isTransformFeedbackSupported()
{
    return false;
}

RoxRenderMetal& RoxRenderMetal::get()
{
    static RoxRenderMetal s_instance;
    return s_instance;
}

} // namespace RoxRender
