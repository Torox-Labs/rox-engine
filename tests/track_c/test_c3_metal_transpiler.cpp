#include "rox_test_framework.h"

#include "RoxRender/RoxDebugDraw.h"
#include "RoxRender/RoxFBO.h"
#include "RoxRender/RoxRender.h"
#include "RoxRender/RoxRenderMetal.h"
#include "RoxRender/RoxShaderTranspiler.h"
#include "RoxRender/RoxTexture.h"
#include "RoxMemory/RoxTmpBuffers.h"

#include <cmath>
#include <cstring>
#include <vector>

namespace
{

const RoxRender::MetalUniformBinding* findBinding(const RoxRender::MetalTranspileResult& res,
                                                  const char* name)
{
    for (const auto& u : res.uniforms)
    {
        if (u.name == name)
            return &u;
    }
    return nullptr;
}

} // namespace

ROX_TEST(C3_MetalTranspiler_Glsl120AndEngineInlineShaders)
{
    // 1. default.rsh style (legacy GLSL 120 with varying, texture2D, rox_FragColor)
    {
        const char* vs = R"(
            varying vec2 tc;
            void main()
            {
                tc = rox_MultiTexCoord0.xy;
                gl_Position = rox_ModelViewProjectionMatrix * rox_Vertex;
            }
        )";
        const char* fs = R"(
            varying vec2 tc;
            uniform sampler2D base_map;
            void main()
            {
                rox_FragColor = texture2D(base_map, tc);
            }
        )";

        RoxRender::MetalTranspileResult res;
        ROX_EXPECT_TRUE(RoxRender::transpileGlslToMetal(vs, fs, res));
        ROX_EXPECT_TRUE(res.error.empty());
        ROX_EXPECT_TRUE(res.vs_flip_y_offset >= 0);
        ROX_EXPECT_TRUE(res.mat_mvp_offset >= 0);
        ROX_EXPECT_EQ(res.vertex_attributes.size(), 2U); // pos (0) and tc0 (3)
        const auto* base_map = findBinding(res, "base_map");
        ROX_EXPECT_TRUE(base_map != nullptr);
        ROX_EXPECT_EQ(base_map->sampler_slot, 0);
        ROX_EXPECT_TRUE(base_map->sampler_in_fs);
        ROX_EXPECT_FALSE(res.vertex_msl.empty());
        ROX_EXPECT_FALSE(res.fragment_msl.empty());
    }

    // 2. RoxDebugDraw inline shader
    {
        const char* vs = "varying vec4 color; void main() { color=gl_Color; gl_Position=gl_ModelViewProjectionMatrix*gl_Vertex; }";
        const char* fs = "varying vec4 color; void main() { gl_FragColor=color; }";
        RoxRender::MetalTranspileResult res;
        ROX_EXPECT_TRUE(RoxRender::transpileGlslToMetal(vs, fs, res));
        ROX_EXPECT_TRUE(res.mat_mvp_offset >= 0);
        ROX_EXPECT_TRUE(res.vs_flip_y_offset >= 0);
        ROX_EXPECT_TRUE(res.vertex_msl.find("point_size") != std::string::npos);
    }

    // 3. SkeletonBlitClass inline shader (vec3 array indexed in FS)
    {
        const char* vs = R"(
            varying float idx;
            void main() {
                idx = rox_MultiTexCoord0.x * 17.0;
                gl_Position = rox_Vertex;
            }
        )";
        const char* fs = R"(
            uniform vec3 data[17];
            varying float idx;
            void main() {
                gl_FragColor = vec4(data[int(idx)], 0.0);
            }
        )";
        RoxRender::MetalTranspileResult res;
        ROX_EXPECT_TRUE(RoxRender::transpileGlslToMetal(vs, fs, res));
        const auto* data = findBinding(res, "data");
        ROX_EXPECT_TRUE(data != nullptr);
        ROX_EXPECT_EQ(data->array_size, 17U);
        ROX_EXPECT_TRUE(data->fs_byte_offset >= 0);
        ROX_EXPECT_EQ(data->fs_array_stride, 16U); // std140 vec3 array stride
    }
}

ROX_TEST(C3_MetalTranspiler_Glsl330CoreSampleShaders)
{
    // 1. obj.rsh / static_lit.rsh style (in/out, dFdx/dFdy/fwidth, inverse(mat3), gl_FrontFacing)
    {
        const char* vs = R"(
            out vec2 outTexCoord;
            out vec3 outViewPos;
            out vec3 outNormal;
            void main()
            {
                vec4 viewVertex = rox_ModelViewMatrix * rox_Vertex;
                outViewPos = viewVertex.xyz;
                mat3 normalMat = transpose(inverse(mat3(rox_ModelViewMatrix)));
                outNormal = normalMat * rox_Normal;
                outTexCoord = rox_MultiTexCoord.xy;
                gl_Position = rox_ProjectionMatrix * viewVertex;
            }
        )";
        const char* fs = R"(
            in vec2 outTexCoord;
            in vec3 outViewPos;
            in vec3 outNormal;
            uniform sampler2D base_map;
            uniform vec4 u_kd;
            uniform vec4 u_grid;
            out vec4 FragColor;
            void main()
            {
                vec3 N = outNormal;
                float nLenSq = dot(N, N);
                if (nLenSq > 1e-6)
                    N = N * inversesqrt(nLenSq);
                else
                {
                    vec3 faceN = cross(dFdx(outViewPos), dFdy(outViewPos));
                    N = normalize(faceN + vec3(0.0, 0.0, 1e-5));
                }
                if (!gl_FrontFacing) N = -N;
                vec2 fw = max(fwidth(outTexCoord), vec2(0.001));
                vec3 tc = texture(base_map, outTexCoord).rgb;
                FragColor = vec4(mix(u_kd.rgb, tc, u_grid.x) + vec3(fw.x * 0.0 + abs(N.z)), 1.0);
            }
        )";
        RoxRender::MetalTranspileResult res;
        ROX_EXPECT_TRUE(RoxRender::transpileGlslToMetal(vs, fs, res));
        ROX_EXPECT_TRUE(res.mat_mv_offset >= 0);
        ROX_EXPECT_TRUE(res.mat_p_offset >= 0);
        const auto* u_kd = findBinding(res, "u_kd");
        ROX_EXPECT_TRUE(u_kd != nullptr);
        ROX_EXPECT_TRUE(u_kd->fs_byte_offset >= 0);
    }

    // 2. Glass.rsh style (struct + helper function + shared uniform across VS & FS)
    {
        const char* vs = R"(
            uniform vec4 dir;
            out vec3 outNormal;
            void main()
            {
                outNormal = normalize(rox_Normal + dir.xyz);
                gl_Position = rox_ModelViewProjectionMatrix * rox_Vertex;
            }
        )";
        const char* fs = R"(
            in vec3 outNormal;
            uniform vec4 dir;
            out vec4 FragColor;
            struct Material { vec3 Kd; float Ns; };
            Material getMaterial(int id)
            {
                Material m;
                m.Kd = (id == 0) ? vec3(0.2, 0.3, 0.8) : vec3(0.8);
                m.Ns = 32.0;
                return m;
            }
            void main()
            {
                Material m = getMaterial(0);
                float d = max(dot(normalize(outNormal), normalize(dir.xyz)), 0.0);
                FragColor = vec4(m.Kd * d, 1.0);
            }
        )";
        RoxRender::MetalTranspileResult res;
        ROX_EXPECT_TRUE(RoxRender::transpileGlslToMetal(vs, fs, res));
        if (!res.error.empty()) std::printf("Glass err: %s\n", res.error.c_str());
        const auto* dir = findBinding(res, "dir");
        ROX_EXPECT_TRUE(dir != nullptr);
        if (dir)
        {
            ROX_EXPECT_TRUE(dir->vs_byte_offset >= 0);
            ROX_EXPECT_TRUE(dir->fs_byte_offset >= 0);
        }
    }

    // 3. skinned.rsh style (bones_pos vec3[32] + bones_rot vec4[32])
    {
        const char* vs = R"(
            uniform vec3 bones_pos[32];
            uniform vec4 bones_rot[32];
            out vec3 outNrm;
            vec3 qrot(vec4 q, vec3 v) { return v + 2.0 * cross(q.xyz, cross(q.xyz, v) + q.w * v); }
            void main()
            {
                int i0 = clamp(int(rox_MultiTexCoord2.x + 0.5), 0, 31);
                vec3 p = bones_pos[i0] + qrot(bones_rot[i0], rox_Vertex.xyz);
                outNrm = qrot(bones_rot[i0], rox_Normal);
                gl_Position = rox_ModelViewProjectionMatrix * vec4(p, 1.0);
            }
        )";
        const char* fs = R"(
            in vec3 outNrm;
            out vec4 FragColor;
            void main() { FragColor = vec4(normalize(outNrm) * 0.5 + 0.5, 1.0); }
        )";
        RoxRender::MetalTranspileResult res;
        ROX_EXPECT_TRUE(RoxRender::transpileGlslToMetal(vs, fs, res));
        const auto* bp = findBinding(res, "bones_pos");
        const auto* br = findBinding(res, "bones_rot");
        ROX_EXPECT_TRUE(bp != nullptr);
        ROX_EXPECT_TRUE(br != nullptr);
        if (bp && br)
        {
            ROX_EXPECT_EQ(bp->array_size, 32U);
            ROX_EXPECT_EQ(br->array_size, 32U);
            ROX_EXPECT_EQ(bp->vs_array_stride, 16U); // std140 pads vec3 elements to 16 bytes
            ROX_EXPECT_EQ(br->vs_array_stride, 16U);
        }
    }
}

ROX_TEST(C3_MetalTranspiler_MalformedShaderReturnsError)
{
    RoxRender::MetalTranspileResult res;
    ROX_EXPECT_FALSE(RoxRender::transpileGlslToMetal(nullptr, "void main(){}", res));
    ROX_EXPECT_FALSE(res.error.empty());

    ROX_EXPECT_FALSE(RoxRender::transpileGlslToMetal("void main() { BROKEN SYNTAX !!!", "void main() {}", res));
    ROX_EXPECT_FALSE(res.error.empty());
}

ROX_TEST(C3_MetalBackend_OffscreenRenderAndGuards)
{
    RoxRender::RoxRenderMetal& mtl = RoxRender::RoxRenderMetal::get();

    // Invalid handle guards (must never crash even headless)
    ROX_EXPECT_EQ(mtl.getUniformsCount(-1), 0U);
    ROX_EXPECT_EQ(mtl.getUniform(-1, 0).type, RoxRender::RoxShader::UNIFORM_NOT_FOUND);
    const float dummy[4] = {1.0f, 0.0f, 0.0f, 1.0f};
    mtl.setUniform(-1, 0, dummy, 4);
    mtl.removeShader(-1);
    mtl.removeUniformBuffer(-1);
    mtl.removeVertexBuffer(-1);
    mtl.removeIndexBuffer(-1);
    mtl.removeTexture(-1);
    mtl.removeTarget(-1);
    ROX_EXPECT_FALSE(mtl.isTextureFormatSupported(RoxRender::RoxTexture::COLOR_RGB));
    ROX_EXPECT_FALSE(mtl.isTextureFormatSupported(RoxRender::RoxTexture::DEPTH24));
    ROX_EXPECT_TRUE(mtl.isTextureFormatSupported(RoxRender::RoxTexture::COLOR_RGBA));
    ROX_EXPECT_TRUE(mtl.isTextureFormatSupported(RoxRender::RoxTexture::DEPTH32));
    ROX_EXPECT_FALSE(mtl.isTransformFeedbackSupported());

    if (!mtl.isAvailable())
        return;

    // Render a solid green fullscreen quad onto an offscreen RGBA8 FBO and verify readback
    RoxRender::IRoxRenderAPI* prev_api = &RoxRender::getAPIInterface();
    RoxRender::setRenderAPI(&mtl);

    constexpr unsigned int kW = 16;
    constexpr unsigned int kH = 16;
    RoxRender::RoxTexture colorTex;
    ROX_EXPECT_TRUE(colorTex.buildTexture(nullptr, kW, kH, RoxRender::RoxTexture::COLOR_RGBA, 1));

    RoxRender::RoxFBO fbo;
    fbo.setColorTarget(colorTex);
    fbo.bind();

    RoxRender::setViewport(0, 0, kW, kH);
    RoxRender::setClearColor(1.0f, 0.0f, 0.0f, 1.0f);
    RoxRender::clear(true, false);

    RoxRender::State st;
    st.depth_test = false;
    st.zwrite = false;
    st.blend = false;
    st.cull_face = false;
    RoxRender::setState(st);

    RoxMath::Matrix4 identity;
    identity.identity();
    RoxRender::setProjectionMatrix(identity);
    RoxRender::setModelViewMatrix(identity);

    RoxRender::RoxDebugDraw dbg;
    dbg.addQuad(RoxMath::Vector3(-1.0f, -1.0f, 0.0f),
                RoxMath::Vector3( 1.0f, -1.0f, 0.0f),
                RoxMath::Vector3( 1.0f,  1.0f, 0.0f),
                RoxMath::Vector3(-1.0f,  1.0f, 0.0f),
                RoxMath::Vector4(0.0f, 1.0f, 0.0f, 1.0f));
    dbg.draw();

    RoxRender::RoxFBO::unbind();

    RoxMemory::RoxTmpBufferRef pixels;
    ROX_EXPECT_TRUE(colorTex.getData(pixels));
    ROX_EXPECT_EQ(pixels.getSize(), static_cast<size_t>(kW * kH * 4));

    const unsigned char* p = static_cast<const unsigned char*>(pixels.getData());
    const size_t center = ((kH / 2) * kW + (kW / 2)) * 4;
    ROX_EXPECT_TRUE(p[center + 0] < 10);   // R ~ 0
    ROX_EXPECT_TRUE(p[center + 1] > 245);  // G ~ 255
    ROX_EXPECT_TRUE(p[center + 2] < 10);   // B ~ 0
    ROX_EXPECT_TRUE(p[center + 3] > 245);  // A ~ 255

    pixels.free();
    dbg.release();
    fbo.release();
    colorTex.release();
    mtl.waitIdle();

    RoxRender::setRenderAPI(prev_api);
}

int main()
{
    return ROX_RUN_ALL_TESTS();
}
