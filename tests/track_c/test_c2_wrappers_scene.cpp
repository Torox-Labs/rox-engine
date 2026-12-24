#include "rox_test_framework.h"
#include "recording_render_api.h"

#include "RoxFormats/RoxMesh.h"
#include "RoxMemory/RoxTmpBuffers.h"
#include "RoxRender/RoxDebugDraw.h"
#include "RoxRender/RoxRender.h"
#include "RoxRender/RoxShader.h"
#include "RoxRender/RoxStatistics.h"
#include "RoxRender/RoxTexture.h"
#include "RoxRender/RoxVBO.h"
#include "RoxResources/RoxMemoryResourcesProvider.h"
#include "RoxResources/RoxResources.h"
#include "RoxResources/RoxSharedResources.h"
#include "RoxScene/RoxMaterial.h"
#include "RoxScene/RoxMesh.h"
#include "RoxScene/RoxShader.h"
#include "RoxScene/RoxTexture.h"

#include <cstring>
#include <limits>
#include <string>
#include <vector>

namespace
{

size_t expectedBytesForFormat(RoxRender::RoxTexture::COLOR_FORMAT fmt, unsigned int w, unsigned int h, bool cubemap)
{
    size_t bpp = 4;
    switch (fmt)
    {
    case RoxRender::RoxTexture::GREYSCALE: bpp = 1; break;
    case RoxRender::RoxTexture::COLOR_RGB: bpp = 3; break;
    case RoxRender::RoxTexture::COLOR_R32F: bpp = sizeof(float); break;
    case RoxRender::RoxTexture::COLOR_RGB32F: bpp = 3 * sizeof(float); break;
    case RoxRender::RoxTexture::COLOR_RGBA32F: bpp = 4 * sizeof(float); break;
    case RoxRender::RoxTexture::DEPTH16: bpp = 2; break;
    case RoxRender::RoxTexture::DEPTH24: bpp = 3; break;
    default: bpp = 4; break;
    }
    return static_cast<size_t>(w) * static_cast<size_t>(h) * bpp * (cubemap ? 6u : 1u);
}

RoxRender::RoxShader::Uniform makeUniform(const char* name,
                                          RoxRender::RoxShader::UNIFORM_TYPE type,
                                          unsigned int arraySize = 1)
{
    RoxRender::RoxShader::Uniform u;
    u.name = name;
    u.type = type;
    u.array_size = arraySize;
    return u;
}

} // namespace

ROX_TEST(C2_C03_TextureGetDataSizingAndCubemap)
{
    rox_track_c_test::RecordingRenderAPI api;
    rox_track_c_test::ScopedRenderAPI guard(api);

    const RoxRender::RoxTexture::COLOR_FORMAT formats[] = {
        RoxRender::RoxTexture::GREYSCALE,
        RoxRender::RoxTexture::COLOR_RGB,
        RoxRender::RoxTexture::COLOR_RGBA,
        RoxRender::RoxTexture::COLOR_R32F,
        RoxRender::RoxTexture::COLOR_RGB32F,
        RoxRender::RoxTexture::COLOR_RGBA32F,
        RoxRender::RoxTexture::DEPTH16,
        RoxRender::RoxTexture::DEPTH24,
        RoxRender::RoxTexture::DEPTH32,
    };

    const unsigned int w = 5;
    const unsigned int h = 3;
    std::vector<unsigned char> dummyUpload(w * h * 16, 0xAB);

    for (RoxRender::RoxTexture::COLOR_FORMAT fmt : formats)
    {
        RoxRender::RoxTexture tex;
        ROX_EXPECT_TRUE(tex.buildTexture(dummyUpload.data(), w, h, fmt, 1));

        RoxMemory::RoxTmpBufferRef out;
        ROX_EXPECT_TRUE(tex.getData(out));
        ROX_EXPECT_EQ(out.getSize(), expectedBytesForFormat(fmt, w, h, false));

        // Sub-rect and wraparound bounds
        RoxMemory::RoxTmpBufferRef subOut;
        ROX_EXPECT_TRUE(tex.getData(subOut, 1, 1, 2, 2));
        ROX_EXPECT_EQ(subOut.getSize(), expectedBytesForFormat(fmt, 2, 2, false));

        RoxMemory::RoxTmpBufferRef badOut;
        ROX_EXPECT_FALSE(tex.getData(badOut, std::numeric_limits<unsigned int>::max(), 0, 2, 1));
        ROX_EXPECT_FALSE(tex.getData(badOut, 0, std::numeric_limits<unsigned int>::max(), 1, 2));

        tex.release();
    }

    // Cubemap readback must multiply buffer size by 6
    const void* faces[6] = {
        dummyUpload.data(), dummyUpload.data(), dummyUpload.data(),
        dummyUpload.data(), dummyUpload.data(), dummyUpload.data()
    };
    RoxRender::RoxTexture cube;
    ROX_EXPECT_TRUE(cube.buildCubemap(faces, 4, 4, RoxRender::RoxTexture::COLOR_RGBA, 1));
    RoxMemory::RoxTmpBufferRef cubeOut;
    ROX_EXPECT_TRUE(cube.getData(cubeOut));
    ROX_EXPECT_EQ(cubeOut.getSize(), static_cast<size_t>(4 * 4 * 4 * 6));

    RoxMemory::RoxTmpBufferRef cubeSubOut;
    ROX_EXPECT_TRUE(cube.getData(cubeSubOut, 1, 1, 2, 2));
    ROX_EXPECT_EQ(cubeSubOut.getSize(), static_cast<size_t>(2 * 2 * 4 * 6));

    // API readback failure frees buffer and returns false
    api.getTextureDataResult = false;
    RoxMemory::RoxTmpBufferRef failOut;
    ROX_EXPECT_FALSE(cube.getData(failOut));
    ROX_EXPECT_EQ(failOut.getSize(), static_cast<size_t>(0));
    ROX_EXPECT_TRUE(failOut.getData() == nullptr);

    cube.release();
}

ROX_TEST(C2_H09_TextureFallbackConversionAndUpdateRegion)
{
    rox_track_c_test::RecordingRenderAPI api;
    rox_track_c_test::ScopedRenderAPI guard(api);

    api.unsupportedFormats.insert(RoxRender::RoxTexture::COLOR_RGBA);
    api.unsupportedFormats.insert(RoxRender::RoxTexture::COLOR_RGB);

    // 4x4 with 3 mips: 4x4 (16 px) + 2x2 (4 px) + 1x1 (1 px) = 21 pixels
    // Exact-sized heap vector ensures ASan catches any width*height*4 over-read
    std::vector<unsigned char> rgbaMips(21 * 4, 0);
    for (size_t i = 0; i < 21; ++i)
    {
        rgbaMips[i * 4 + 0] = static_cast<unsigned char>(10 + i); // R
        rgbaMips[i * 4 + 1] = static_cast<unsigned char>(40 + i); // G
        rgbaMips[i * 4 + 2] = static_cast<unsigned char>(70 + i); // B
        rgbaMips[i * 4 + 3] = static_cast<unsigned char>(200 + (i % 50)); // A
    }

    RoxRender::RoxTexture texRgba;
    ROX_EXPECT_TRUE(texRgba.buildTexture(rgbaMips.data(), 4, 4, RoxRender::RoxTexture::COLOR_RGBA, 3));
    ROX_EXPECT_EQ(texRgba.getColorFormat(), RoxRender::RoxTexture::COLOR_BGRA);
    ROX_EXPECT_EQ(api.createdTextures.size(), static_cast<size_t>(1));
    ROX_EXPECT_EQ(api.createdTextures.back().face0Bytes.size(), static_cast<size_t>(21 * 4));
    for (size_t i = 0; i < 21; ++i)
    {
        ROX_EXPECT_EQ(api.createdTextures.back().face0Bytes[i * 4 + 0], rgbaMips[i * 4 + 2]);
        ROX_EXPECT_EQ(api.createdTextures.back().face0Bytes[i * 4 + 1], rgbaMips[i * 4 + 1]);
        ROX_EXPECT_EQ(api.createdTextures.back().face0Bytes[i * 4 + 2], rgbaMips[i * 4 + 0]);
        ROX_EXPECT_EQ(api.createdTextures.back().face0Bytes[i * 4 + 3], rgbaMips[i * 4 + 3]);
    }
    texRgba.release();

    // COLOR_RGB fallback with 3 mips (21 * 3 = 63 bytes) -> BGRA (21 * 4 bytes)
    std::vector<unsigned char> rgbMips(21 * 3, 0);
    for (size_t i = 0; i < 21; ++i)
    {
        rgbMips[i * 3 + 0] = static_cast<unsigned char>(1 + i);
        rgbMips[i * 3 + 1] = static_cast<unsigned char>(2 + i);
        rgbMips[i * 3 + 2] = static_cast<unsigned char>(3 + i);
    }

    RoxRender::RoxTexture texRgb;
    ROX_EXPECT_TRUE(texRgb.buildTexture(rgbMips.data(), 4, 4, RoxRender::RoxTexture::COLOR_RGB, 3));
    ROX_EXPECT_EQ(texRgb.getColorFormat(), RoxRender::RoxTexture::COLOR_BGRA);
    ROX_EXPECT_EQ(api.createdTextures.back().face0Bytes.size(), static_cast<size_t>(21 * 4));
    for (size_t i = 0; i < 21; ++i)
    {
        ROX_EXPECT_EQ(api.createdTextures.back().face0Bytes[i * 4 + 0], rgbMips[i * 3 + 2]);
        ROX_EXPECT_EQ(api.createdTextures.back().face0Bytes[i * 4 + 1], rgbMips[i * 3 + 1]);
        ROX_EXPECT_EQ(api.createdTextures.back().face0Bytes[i * 4 + 2], rgbMips[i * 3 + 0]);
        ROX_EXPECT_EQ(api.createdTextures.back().face0Bytes[i * 4 + 3], static_cast<unsigned char>(255));
    }
    texRgb.release();

    // Cubemap fallback conversion must NOT overwrite caller's data_a[] pointers
    std::vector<unsigned char> faceData(5 * 4, 0); // 2x2 + 1x1 = 5 pixels
    faceData[0] = 11; faceData[1] = 22; faceData[2] = 33; faceData[3] = 44;
    const void* callerFaces[6] = {
        faceData.data(), faceData.data(), faceData.data(),
        faceData.data(), faceData.data(), faceData.data()
    };
    RoxRender::RoxTexture cubeTex;
    ROX_EXPECT_TRUE(cubeTex.buildCubemap(callerFaces, 2, 2, RoxRender::RoxTexture::COLOR_RGBA, 2));
    for (int f = 0; f < 6; ++f)
        ROX_EXPECT_EQ(callerFaces[f], static_cast<const void*>(faceData.data()));

    // RoxRender::RoxTexture::updateRegion guards & mip forwarding
    RoxRender::RoxTexture unbuilt;
    ROX_EXPECT_FALSE(unbuilt.updateRegion(faceData.data(), 0, 0, 1, 1, 0)); // m_tex < 0
    ROX_EXPECT_FALSE(cubeTex.updateRegion(faceData.data(), 0, 0, 1, 1, 0)); // m_is_cubemap
    cubeTex.release();

    api.unsupportedFormats.clear();
    // 8x8 with 4 mips: 8x8 (64) + 4x4 (16) + 2x2 (4) + 1x1 (1) = 85 pixels
    std::vector<unsigned char> tex8x8((8 * 8 + 4 * 4 + 2 * 2 + 1 * 1) * 4, 0x55);
    RoxRender::RoxTexture tex2d;
    ROX_EXPECT_TRUE(tex2d.buildTexture(tex8x8.data(), 8, 8, RoxRender::RoxTexture::COLOR_RGBA, 4));
    ROX_EXPECT_FALSE(tex2d.updateRegion(nullptr, 0, 0, 1, 1, 0));
    ROX_EXPECT_FALSE(tex2d.updateRegion(tex8x8.data(), 0, 0, 1, 1, 32)); // mip >= 32 UB guard
    ROX_EXPECT_FALSE(tex2d.updateRegion(tex8x8.data(), std::numeric_limits<unsigned int>::max(), 0, 2, 1, 0));
    ROX_EXPECT_TRUE(tex2d.updateRegion(tex8x8.data(), 0, 0, 2, 2, 2)); // 8>>2 == 2
    ROX_EXPECT_EQ(api.updatedTextures.size(), static_cast<size_t>(1));
    ROX_EXPECT_EQ(api.updatedTextures.back().mip, 2);
    tex2d.release();

    // RoxScene::RoxTexture::updateRegion must forward mip too
    RoxScene::RoxTexture sceneTex;
    ROX_EXPECT_TRUE(sceneTex.build(tex8x8.data(), 8, 8, RoxRender::RoxTexture::COLOR_RGBA));
    ROX_EXPECT_TRUE(sceneTex.updateRegion(tex8x8.data(), 0, 0, 2, 2, 1));
    ROX_EXPECT_EQ(api.updatedTextures.back().mip, 1);
    sceneTex.unload();
}

ROX_TEST(C2_C04_H01_ShaderUniformCountsBufferAndBinary)
{
    rox_track_c_test::RecordingRenderAPI api;
    rox_track_c_test::ScopedRenderAPI guard(api);

    api.shaderUniforms = {
        makeUniform("u_float", RoxRender::RoxShader::UNIFORM_FLOAT, 1),
        makeUniform("u_vec2", RoxRender::RoxShader::UNIFORM_VEC2, 1),
        makeUniform("u_vec3", RoxRender::RoxShader::UNIFORM_VEC3, 2),
        makeUniform("u_vec4", RoxRender::RoxShader::UNIFORM_VEC4, 2),
        makeUniform("u_mat4", RoxRender::RoxShader::UNIFORM_MAT4, 2),
        makeUniform("u_tex2d", RoxRender::RoxShader::UNIFORM_SAMPLER2D, 1),
        makeUniform("u_texCube", RoxRender::RoxShader::UNIFORM_SAMPLER_CUBE, 1),
    };

    RoxRender::RoxShader shader;
    ROX_EXPECT_TRUE(shader.addProgram(RoxRender::RoxShader::VERTEX, "void main() { gl_Position = vec4(0.0); }"));
    ROX_EXPECT_TRUE(shader.addProgram(RoxRender::RoxShader::PIXEL, "void main() { gl_FragColor = vec4(1.0); }"));
    ROX_EXPECT_EQ(api.createdUniformBuffers.size(), static_cast<size_t>(1));
    const int expectedBufId = api.createdUniformBuffers.back();

    shader.setUniform(0, 1.5f);
    shader.setUniform(1, 2.0f, 3.0f);
    shader.setUniform(2, 4.0f, 5.0f, 6.0f);
    shader.setUniform(3, 7.0f, 8.0f, 9.0f, 10.0f);
    ROX_EXPECT_EQ(api.setUniformCalls.size(), static_cast<size_t>(4));
    ROX_EXPECT_EQ(api.setUniformCalls[0].uniformBuffer, expectedBufId);
    ROX_EXPECT_EQ(api.setUniformCalls[0].values.size(), static_cast<size_t>(1));
    ROX_EXPECT_EQ(api.setUniformCalls[1].uniformBuffer, expectedBufId);
    ROX_EXPECT_EQ(api.setUniformCalls[1].values.size(), static_cast<size_t>(2));
    ROX_EXPECT_EQ(api.setUniformCalls[2].uniformBuffer, expectedBufId);
    ROX_EXPECT_EQ(api.setUniformCalls[2].values.size(), static_cast<size_t>(3));
    ROX_EXPECT_EQ(api.setUniformCalls[3].uniformBuffer, expectedBufId);
    ROX_EXPECT_EQ(api.setUniformCalls[3].values.size(), static_cast<size_t>(4));

    // Reject samplers, mat4 in scalar setUniform, and OOB indices
    shader.setUniform(4, 1.0f, 2.0f, 3.0f, 4.0f);
    shader.setUniform(5, 0.0f);
    shader.setUniform(6, 0.0f);
    shader.setUniform(-1, 1.0f);
    shader.setUniform(99, 1.0f);
    ROX_EXPECT_EQ(api.setUniformCalls.size(), static_cast<size_t>(4));

    // Array setters validate type, clamp to array_size, and pass m_buf
    const float arr3[9] = {1, 2, 3, 4, 5, 6, 7, 8, 9};
    shader.setUniform3Array(2, arr3, 3);
    ROX_EXPECT_EQ(api.setUniformCalls.size(), static_cast<size_t>(5));
    ROX_EXPECT_EQ(api.setUniformCalls.back().uniformBuffer, expectedBufId);
    ROX_EXPECT_EQ(api.setUniformCalls.back().values.size(), static_cast<size_t>(6));
    shader.setUniform3Array(3, arr3, 1); // wrong type
    shader.setUniform3Array(5, arr3, 1); // sampler
    ROX_EXPECT_EQ(api.setUniformCalls.size(), static_cast<size_t>(5));

    const float arr16[32] = {};
    shader.setUniform4Array(3, arr16, 3); // vec4[2] clamped to 2 -> 8 floats
    ROX_EXPECT_EQ(api.setUniformCalls.back().values.size(), static_cast<size_t>(8));
    shader.setUniform4Array(4, arr16, 8); // mat4[2] passed as 8 vec4s -> 32 floats
    ROX_EXPECT_EQ(api.setUniformCalls.back().values.size(), static_cast<size_t>(32));
    shader.setUniform16Array(4, arr16, 5); // mat4[2] clamped to 2 -> 32 floats
    ROX_EXPECT_EQ(api.setUniformCalls.back().values.size(), static_cast<size_t>(32));
    shader.setUniform16Array(3, arr16, 1); // vec4 rejected
    ROX_EXPECT_EQ(api.setUniformCalls.size(), static_cast<size_t>(8));

    shader.release();

    // H-01: getProgramBinaryShader returns false when uninitialized
    RoxRender::RoxCompiledShader bin(16);
    ROX_EXPECT_FALSE(shader.getProgramBinaryShader(bin));

    // setProgramBinaryShader failure returns false
    api.setProgramBinaryResultSuccess = false;
    ROX_EXPECT_FALSE(shader.setProgramBinaryShader("v", "p", bin));

    // setProgramBinaryShader success populates m_buf and m_uniforms
    api.setProgramBinaryResultSuccess = true;
    ROX_EXPECT_TRUE(shader.setProgramBinaryShader("v", "p", bin));
    ROX_EXPECT_EQ(shader.getUniformsCount(), 7);
    ROX_EXPECT_EQ(shader.findUniform("u_vec2"), 1);
    ROX_EXPECT_EQ(shader.getSamplerLayer("u_texCube"), 1);

    const size_t beforeCalls = api.setUniformCalls.size();
    shader.setUniform(1, 9.0f, 8.0f);
    ROX_EXPECT_EQ(api.setUniformCalls.size(), beforeCalls + 1);
    ROX_EXPECT_EQ(api.setUniformCalls.back().uniformBuffer, api.createdUniformBuffers.back());
    ROX_EXPECT_EQ(api.setUniformCalls.back().values.size(), static_cast<size_t>(2));

    ROX_EXPECT_TRUE(shader.getProgramBinaryShader(bin));
    shader.release();
}

ROX_TEST(C2_M07_L07_VboAndDebugDraw)
{
    rox_track_c_test::RecordingRenderAPI api;
    rox_track_c_test::ScopedRenderAPI guard(api);

    // L-07: RoxVBO::setVertexData forwards usage hint
    const float verts[9] = {0, 0, 0, 1, 0, 0, 0, 1, 0};
    const unsigned short inds[6] = {0, 1, 2, 0, 2, 1};
    RoxRender::RoxVBO vbo;
    ROX_EXPECT_TRUE(vbo.setVertexData(verts, sizeof(float) * 3, 3, RoxRender::RoxVBO::STREAM_DRAW));
    ROX_EXPECT_EQ(api.createdVertexBuffers.size(), static_cast<size_t>(1));
    ROX_EXPECT_EQ(api.createdVertexBuffers.back().usage, RoxRender::RoxVBO::STREAM_DRAW);
    ROX_EXPECT_TRUE(vbo.setIndexData(inds, RoxRender::RoxVBO::INDEX_2D, 6, RoxRender::RoxVBO::DYNAMIC_DRAW));

    // M-07: wraparound guard and TRIANGLE_STRIP count=1 statistics underflow guard
    vbo.bind();
    RoxRender::RoxVBO::draw(std::numeric_limits<unsigned int>::max(), 2, RoxRender::RoxVBO::TRIANGLES, 1);
    ROX_EXPECT_EQ(api.drawCalls.size(), static_cast<size_t>(0));

    RoxRender::Statistics::beginFrame();
    RoxRender::RoxVBO::draw(0, 1, RoxRender::RoxVBO::TRIANGLE_STRIP, 1);
    ROX_EXPECT_EQ(RoxRender::Statistics::get().draw_count, 1U);
    ROX_EXPECT_EQ(RoxRender::Statistics::get().verts_count, 1U);
    ROX_EXPECT_EQ(RoxRender::Statistics::get().opaque_poly_count, 0U);
    ROX_EXPECT_EQ(RoxRender::Statistics::get().transparent_poly_count, 0U);
    ROX_EXPECT_EQ(api.drawCalls.size(), static_cast<size_t>(1));

    // M-07: transformFeedback checks active_ind_count (6) when IBO is bound, not active_vert_count (3)
    RoxRender::RoxVBO tfOut;
    const float tfVerts[18] = {};
    ROX_EXPECT_TRUE(tfOut.setVertexData(tfVerts, sizeof(float) * 3, 6, RoxRender::RoxVBO::DYNAMIC_DRAW));
    RoxRender::RoxVBO::transformFeedback(tfOut, 0, 0, 5, RoxRender::RoxVBO::POINTS);
    ROX_EXPECT_EQ(api.tfCalls.size(), static_cast<size_t>(1));
    ROX_EXPECT_EQ(api.tfCalls.back().index_count, 5U);

    // Wraparound rejected
    RoxRender::RoxVBO::transformFeedback(tfOut, std::numeric_limits<unsigned int>::max(), 0, 2, RoxRender::RoxVBO::POINTS);
    ROX_EXPECT_EQ(api.tfCalls.size(), static_cast<size_t>(1));

    RoxRender::RoxVBO::unbind();

    // M-07: getVertexData / getIndexData size_t checks
    RoxMemory::RoxTmpBufferRef vOut;
    RoxMemory::RoxTmpBufferRef iOut;
    ROX_EXPECT_TRUE(vbo.getVertexData(vOut));
    ROX_EXPECT_EQ(vOut.getSize(), static_cast<size_t>(sizeof(verts)));
    ROX_EXPECT_TRUE(vbo.getIndexData(iOut));
    ROX_EXPECT_EQ(iOut.getSize(), static_cast<size_t>(sizeof(inds)));

    vbo.release();
    tfOut.release();

    // L-07: RoxDebugDraw capacity reuse and RAII ~RoxDebugDraw()
    api.createdVertexBuffers.clear();
    api.updatedVertexBuffers.clear();
    api.setVertexLayoutCalls.clear();
    api.drawCalls.clear();
    api.removedVertexBuffers.clear();
    api.removedShaders.clear();

    {
        RoxRender::RoxDebugDraw dd;
        dd.addPoint(RoxMath::Vector3(0, 0, 0));
        dd.addPoint(RoxMath::Vector3(1, 0, 0));
        dd.addLine(RoxMath::Vector3(0, 0, 0), RoxMath::Vector3(0, 1, 0));
        dd.addTri(RoxMath::Vector3(0, 0, 0), RoxMath::Vector3(1, 0, 0), RoxMath::Vector3(0, 1, 0));

        dd.draw(); // total = 2 + 2 + 3 = 7 vertices
        ROX_EXPECT_EQ(api.createdVertexBuffers.size(), static_cast<size_t>(1));
        ROX_EXPECT_EQ(api.createdVertexBuffers.back().usage, RoxRender::RoxVBO::DYNAMIC_DRAW);
        ROX_EXPECT_EQ(api.createdVertexBuffers.back().count, 7U);
        ROX_EXPECT_EQ(api.setVertexLayoutCalls.size(), static_cast<size_t>(1));
        ROX_EXPECT_EQ(api.drawCalls.size(), static_cast<size_t>(3));
        ROX_EXPECT_EQ(api.drawCalls[0].primitive, RoxRender::RoxVBO::POINTS);
        ROX_EXPECT_EQ(api.drawCalls[0].index_offset, 0U);
        ROX_EXPECT_EQ(api.drawCalls[0].index_count, 2U);
        ROX_EXPECT_EQ(api.drawCalls[1].primitive, RoxRender::RoxVBO::LINES);
        ROX_EXPECT_EQ(api.drawCalls[1].index_offset, 2U);
        ROX_EXPECT_EQ(api.drawCalls[1].index_count, 2U);
        ROX_EXPECT_EQ(api.drawCalls[2].primitive, RoxRender::RoxVBO::TRIANGLES);
        ROX_EXPECT_EQ(api.drawCalls[2].index_offset, 4U);
        ROX_EXPECT_EQ(api.drawCalls[2].index_count, 3U);

        // Smaller subsequent frame reuses VBO via updateVertexBuffer without recreating VBO/VAO
        dd.clear();
        dd.addLine(RoxMath::Vector3(0, 0, 0), RoxMath::Vector3(2, 2, 2)); // 2 <= 7
        dd.draw();
        ROX_EXPECT_EQ(api.createdVertexBuffers.size(), static_cast<size_t>(1));
        ROX_EXPECT_EQ(api.updatedVertexBuffers.size(), static_cast<size_t>(1));
        ROX_EXPECT_EQ(api.setVertexLayoutCalls.size(), static_cast<size_t>(1));
        ROX_EXPECT_EQ(api.drawCalls.size(), static_cast<size_t>(4));
        ROX_EXPECT_EQ(api.lastUpdatedVboBytes.size(), static_cast<size_t>(7 * 28));

        // Larger frame grows capacity cleanly
        dd.clear();
        for (int t = 0; t < 3; ++t)
            dd.addTri(RoxMath::Vector3(0, 0, 0), RoxMath::Vector3(1, 0, 0), RoxMath::Vector3(0, 1, 0)); // 9 > 7
        dd.draw();
        ROX_EXPECT_EQ(api.createdVertexBuffers.size(), static_cast<size_t>(2));
        ROX_EXPECT_TRUE(api.createdVertexBuffers.back().count >= 9U);
    }

    // Destructor freed VBO and shader cleanly
    ROX_EXPECT_EQ(api.removedVertexBuffers.size(), static_cast<size_t>(2));
    ROX_EXPECT_EQ(api.removedShaders.size(), static_cast<size_t>(1));

    // Explicit release() followed by ~RoxDebugDraw() does not double-release
    {
        RoxRender::RoxDebugDraw dd2;
        dd2.addPoint(RoxMath::Vector3(0, 0, 0));
        dd2.draw();
        dd2.release();
        ROX_EXPECT_EQ(api.removedVertexBuffers.size(), static_cast<size_t>(3));
        ROX_EXPECT_EQ(api.removedShaders.size(), static_cast<size_t>(2));
    }
    ROX_EXPECT_EQ(api.removedVertexBuffers.size(), static_cast<size_t>(3));
    ROX_EXPECT_EQ(api.removedShaders.size(), static_cast<size_t>(2));
}

ROX_TEST(C2_H10_M05_MaterialPassBoundsStateAndUnset)
{
    rox_track_c_test::RecordingRenderAPI api;
    rox_track_c_test::ScopedRenderAPI guard(api);

    RoxScene::RoxMaterial::highlightMissingTextures(true);

    api.shaderUniforms = {
        makeUniform("s_diff", RoxRender::RoxShader::UNIFORM_SAMPLER2D, 1),
        makeUniform("s_cube", RoxRender::RoxShader::UNIFORM_SAMPLER_CUBE, 1),
        makeUniform("u_tint", RoxRender::RoxShader::UNIFORM_VEC4, 1),
    };

    const char* shaderText =
        "@sampler s_diff diffuse\n"
        "@sampler s_cube env\n"
        "@uniform u_tint tint = 1,1,1,1\n"
        "@vertex\n"
        "void main() { gl_Position = vec4(0.0); }\n"
        "@fragment\n"
        "void main() { gl_FragColor = vec4(1.0); }\n";

    RoxScene::RoxShader sceneShader;
    ROX_EXPECT_TRUE(sceneShader.build(shaderText));

    RoxScene::RoxMaterial mat;
    ROX_EXPECT_EQ(std::string(mat.getPassName(-1)), std::string(""));
    ROX_EXPECT_EQ(std::string(mat.getPassName(0)), std::string(""));

    const int p0 = mat.addPass("p0");
    const int p1 = mat.addPass("p1");
    const int p2 = mat.addPass("p2");
    ROX_EXPECT_EQ(p0, 0);
    ROX_EXPECT_EQ(p1, 1);
    ROX_EXPECT_EQ(p2, 2);
    ROX_EXPECT_EQ(std::string(mat.getPassName(1)), std::string("p1"));
    ROX_EXPECT_EQ(std::string(mat.getPassName(99)), std::string(""));

    RoxScene::RoxMaterial::Pass& pass1 = mat.getPass(p1);
    pass1.setShader(sceneShader);
    pass1.getState().setBlend(true, RoxRender::Blend::SRC_ALPHA, RoxRender::Blend::INV_SRC_ALPHA);
    pass1.getState().setCullFace(true, RoxRender::CullFace::CW);
    pass1.getState().depth_test = false;
    pass1.getState().depth_comparison = RoxRender::DepthTest::ALLWAYS;
    pass1.getState().zwrite = false;
    pass1.getState().color_write = false;

    // Missing/invalid texture proxy for "env" (cubemap sampler) & global replacement for "diffuse"
    mat.setTexture("env", RoxScene::RoxTextureProxy());
    const unsigned char replBytes[4] = {1, 2, 3, 4};
    RoxScene::RoxTextureProxy replTex;
    replTex.create();
    ROX_EXPECT_TRUE(replTex->build(replBytes, 1, 1, RoxRender::RoxTexture::COLOR_RGBA));
    RoxScene::RoxMaterial::globalTextureReplace("diffuse", replTex);

    mat.internal().set("p1");

    // H-10: missingTexture(true) must have called createCubemap (not createTexture)
    bool sawCubemap = false;
    for (size_t i = 0; i < api.createdTextures.size(); ++i)
    {
        if (api.createdTextures[i].isCubemap)
            sawCubemap = true;
    }
    ROX_EXPECT_TRUE(sawCubemap);

    // Slot 0 ("diffuse") and slot 1 ("env") are bound
    ROX_EXPECT_TRUE(RoxRender::getAPIState().textures[0] >= 0);
    ROX_EXPECT_TRUE(RoxRender::getAPIState().textures[1] >= 0);
    ROX_EXPECT_FALSE(RoxRender::getState().depth_test);
    ROX_EXPECT_TRUE(RoxRender::getState().cull_face);

    // H-10: removePass("p0") while "p1" is set decrements m_last_set_pass_idx from 1 to 0
    mat.removePass("p0");
    ROX_EXPECT_EQ(mat.getPassesCount(), 2);

    // M-05: unset() must not OOB after p0 removal, must restore full default state and unbind both texture slots
    mat.internal().unset();
    const RoxRender::State defState;
    const RoxRender::State& curState = RoxRender::getState();
    ROX_EXPECT_EQ(curState.blend, defState.blend);
    ROX_EXPECT_EQ(curState.cull_face, defState.cull_face);
    ROX_EXPECT_EQ(curState.cull_order, defState.cull_order);
    ROX_EXPECT_EQ(curState.depth_test, defState.depth_test);
    ROX_EXPECT_EQ(curState.depth_comparison, defState.depth_comparison);
    ROX_EXPECT_EQ(curState.zwrite, defState.zwrite);
    ROX_EXPECT_EQ(curState.color_write, defState.color_write);
    ROX_EXPECT_EQ(RoxRender::getAPIState().textures[0], -1);
    ROX_EXPECT_EQ(RoxRender::getAPIState().textures[1], -1);

    // Removing the currently bound pass resets m_last_set_pass_idx = -1
    mat.internal().set("p1");
    mat.removePass("p1");
    mat.internal().unset();

    // Clean up global texture replacement before ScopedRenderAPI restores OpenGL API
    RoxScene::RoxMaterial::globalTextureReplace("diffuse", RoxScene::RoxTextureProxy());
    replTex.free();
    mat.unload();
    sceneShader.unload();
}

ROX_TEST(C2_L10_SceneTextureCropAndShaderBuild)
{
    rox_track_c_test::RecordingRenderAPI api;
    rox_track_c_test::ScopedRenderAPI guard(api);

    // L-10: RoxScene::RoxTexture::crop() returns false safely when getData() fails
    const unsigned char px[16] = {};
    RoxScene::RoxTexture tex;
    ROX_EXPECT_TRUE(tex.build(px, 2, 2, RoxRender::RoxTexture::COLOR_RGBA));
    api.getTextureDataResult = false;
    ROX_EXPECT_FALSE(tex.crop(0, 0, 1, 1));
    tex.unload();

    // L-10: RoxScene::RoxShader::build() failure preserves previously built valid shader
    api.shaderUniforms = { makeUniform("u_keep", RoxRender::RoxShader::UNIFORM_FLOAT, 1) };
    const char* validShader =
        "@uniform u_keep keep = 1,0,0,0\n"
        "@vertex\n"
        "void main() { gl_Position = vec4(0.0); }\n"
        "@fragment\n"
        "void main() { gl_FragColor = vec4(1.0); }\n";

    RoxScene::RoxShader sh;
    ROX_EXPECT_TRUE(sh.build(validShader));
    const int beforeUniforms = sh.internal().getUniformsCount();
    ROX_EXPECT_EQ(beforeUniforms, 1);

    ROX_EXPECT_FALSE(sh.build("@vertex\nvoid main() {}\n")); // missing pixel shader fails
    ROX_EXPECT_EQ(sh.internal().getUniformsCount(), beforeUniforms);
    sh.unload();
}

namespace
{

class ScopedResourcesProvider
{
public:
    explicit ScopedResourcesProvider(RoxResources::IRoxResourcesProvider* next)
        : m_prev(&RoxResources::getResourcesProvider())
    {
        RoxResources::setResourcesProvider(next);
    }

    ~ScopedResourcesProvider()
    {
        RoxResources::setResourcesProvider(m_prev);
    }

private:
    RoxResources::IRoxResourcesProvider* m_prev;
};

std::vector<unsigned char> buildUncompressedTga32(unsigned short w,
                                                  unsigned short h,
                                                  const std::vector<unsigned char>& bgra,
                                                  unsigned char descriptor = 0x08)
{
    std::vector<unsigned char> out(18 + bgra.size(), 0);
    out[2] = 2; // uncompressed true-color
    out[12] = static_cast<unsigned char>(w & 0xFF);
    out[13] = static_cast<unsigned char>((w >> 8) & 0xFF);
    out[14] = static_cast<unsigned char>(h & 0xFF);
    out[15] = static_cast<unsigned char>((h >> 8) & 0xFF);
    out[16] = 32;
    out[17] = descriptor;
    std::memcpy(out.data() + 18, bgra.data(), bgra.size());
    return out;
}

std::vector<unsigned char> buildSimpleRmsWithMaterial(const RoxFormats::RmsMaterialChunk::MaterialInfo& matInfo)
{
    const float verts[9] = {
        0.0f, 0.0f, 0.0f,
        1.0f, 0.0f, 0.0f,
        0.0f, 1.0f, 0.0f
    };

    RoxFormats::RmsMeshChunk meshChunk;
    meshChunk.aabb_min = RoxMath::Vector3(0.0f, 0.0f, 0.0f);
    meshChunk.aabb_max = RoxMath::Vector3(1.0f, 1.0f, 0.0f);
    RoxFormats::RmsMeshChunk::Element posElem;
    posElem.type = RoxFormats::RmsMeshChunk::pos;
    posElem.dimension = 3;
    posElem.offset = 0;
    posElem.data_type = RoxFormats::RmsMeshChunk::float32;
    posElem.semantics = "pos";
    meshChunk.elements.push_back(posElem);
    meshChunk.verts_count = 3;
    meshChunk.vertex_stride = 12;
    meshChunk.vertices_data = verts;
    meshChunk.index_size = RoxFormats::RmsMeshChunk::no_indices;
    RoxFormats::RmsMeshChunk::Lod lod;
    RoxFormats::RmsMeshChunk::Group grp;
    grp.name = "tri";
    grp.material_idx = 0;
    grp.offset = 0;
    grp.count = 3;
    grp.element_type = RoxFormats::RmsMeshChunk::triangles;
    lod.groups.push_back(grp);
    meshChunk.lods.push_back(lod);

    std::vector<unsigned char> meshBytes(meshChunk.getChunkSize(), 0);
    meshChunk.writeToBuf(meshBytes.data(), meshBytes.size());

    RoxFormats::RmsMaterialChunk matChunk;
    matChunk.materials.push_back(matInfo);
    std::vector<unsigned char> matBytes(matChunk.getChunkSize(), 0);
    matChunk.writeToBuf(matBytes.data(), matBytes.size());

    RoxFormats::Rms rms;
    rms.version = RoxFormats::Rms::latest_version;
    rms.chunks.push_back({ RoxFormats::Rms::mesh_data, static_cast<unsigned int>(meshBytes.size()), meshBytes.data() });
    rms.chunks.push_back({ RoxFormats::Rms::materials, static_cast<unsigned int>(matBytes.size()), matBytes.data() });

    std::vector<unsigned char> out(rms.getRmsSize(), 0);
    rms.writeToBuf(out.data(), out.size());
    return out;
}

class TrackingSharedResources final : public RoxResources::RoxSharedResources<int, 4>
{
public:
    bool shouldFail = false;
    int releaseCount = 0;
    std::vector<std::string> seenNames;

private:
    bool fillResource(const char* name, int& res) override
    {
        seenNames.emplace_back(name ? name : "");
        if (shouldFail)
            return false;
        res = static_cast<int>(seenNames.size());
        return true;
    }

    bool releaseResource(int& res) override
    {
        ++releaseCount;
        res = 0;
        return true;
    }
};

} // namespace

ROX_TEST(Scene_SubfolderRmsResolvesSiblingShaderAndTexture)
{
    rox_track_c_test::RecordingRenderAPI api;
    rox_track_c_test::ScopedRenderAPI apiGuard(api);
    api.shaderUniforms = {
        makeUniform("base_map", RoxRender::RoxShader::UNIFORM_SAMPLER2D, 1),
        makeUniform("u_kd", RoxRender::RoxShader::UNIFORM_VEC4, 1),
    };

    RoxResources::RoxMemoryResourcesProvider mem;
    ScopedResourcesProvider resGuard(&mem);

    const std::string rshSrc =
        "@sampler base_map \"diffuse\"\n"
        "@uniform u_kd \"Kd\" =0.8,0.2,0.1,1.0\n"
        "@vertex\nvoid main() { gl_Position = vec4(0.0); }\n"
        "@fragment\nvoid main() { gl_FragColor = vec4(1.0); }\n";
    const std::vector<unsigned char> tgaBytes = buildUncompressedTga32(1, 1, { 255, 0, 0, 255 });

    RoxFormats::RmsMaterialChunk::MaterialInfo matInfo;
    matInfo.name = "CarMat";
    matInfo.addStringParam("rox_shader", "car_Mat.rsh");
    matInfo.addTextureInfo("diffuse", "paint.tga");
    const std::vector<unsigned char> rmsBytes = buildSimpleRmsWithMaterial(matInfo);

    ROX_EXPECT_TRUE(mem.add("sub/car.rms", rmsBytes.data(), rmsBytes.size()));
    ROX_EXPECT_TRUE(mem.add("sub/car_Mat.rsh", rshSrc.data(), rshSrc.size()));
    ROX_EXPECT_TRUE(mem.add("sub/paint.tga", tgaBytes.data(), tgaBytes.size()));

    RoxScene::RoxMesh mesh;
    ROX_EXPECT_TRUE(mesh.load("sub/car.rms"));
    ROX_EXPECT_EQ(mesh.getGroupsCount(), 1);

    const RoxScene::RoxMaterial& mat = mesh.getMaterial(0);
    const int passIdx = mat.getPassIdx(RoxScene::RoxMaterial::default_pass);
    ROX_EXPECT_TRUE(passIdx >= 0);
    if (passIdx >= 0)
        ROX_EXPECT_TRUE(mat.getPass(passIdx).getShader().internal().getSharedData().isValid());

    ROX_EXPECT_TRUE(mat.getParamIdx("Kd") >= 0);
    const RoxScene::RoxTextureProxy& tex = mat.getTexture("diffuse");
    ROX_EXPECT_TRUE(tex.isValid() && tex->getWidth() == 1 && tex->getHeight() == 1);

    mesh.unload();
}

ROX_TEST(Scene_SubfolderMaterialTxtAndLegacyFallback)
{
    rox_track_c_test::RecordingRenderAPI api;
    rox_track_c_test::ScopedRenderAPI apiGuard(api);
    api.shaderUniforms = {
        makeUniform("u_kd", RoxRender::RoxShader::UNIFORM_VEC4, 1),
    };

    RoxResources::RoxMemoryResourcesProvider mem;
    ScopedResourcesProvider resGuard(&mem);

    const std::string rshSrc =
        "@uniform u_kd \"Kd\" =0.5,0.5,0.5,1.0\n"
        "@vertex\nvoid main() { gl_Position = vec4(0.0); }\n"
        "@fragment\nvoid main() { gl_FragColor = vec4(1.0); }\n";

    // Case A: sub/model.rms -> root obj.txt -> root obj.rsh
    const std::string rootTxt = "@pass \"default\"\nshader=\"obj.rsh\"\nzwrite=true\n";
    ROX_EXPECT_TRUE(mem.add("obj.rsh", rshSrc.data(), rshSrc.size()));
    ROX_EXPECT_TRUE(mem.add("obj.txt", rootTxt.data(), rootTxt.size()));
    RoxFormats::RmsMaterialChunk::MaterialInfo matA;
    matA.name = "RootFallbackMat";
    matA.addStringParam("rox_material", "obj.txt");
    const std::vector<unsigned char> rmsA = buildSimpleRmsWithMaterial(matA);
    ROX_EXPECT_TRUE(mem.add("sub/model.rms", rmsA.data(), rmsA.size()));

    RoxScene::RoxMesh meshA;
    ROX_EXPECT_TRUE(meshA.load("sub/model.rms"));
    const int passA = meshA.getMaterial(0).getPassIdx(RoxScene::RoxMaterial::default_pass);
    ROX_EXPECT_TRUE(passA >= 0);
    if (passA >= 0)
        ROX_EXPECT_TRUE(meshA.getMaterial(0).getPass(passA).getShader().internal().getSharedData().isValid());
    meshA.unload();

    // Case B: sub/m2.rms -> sub/shaders/m2.txt -> sub/shaders/m2.rsh
    const std::string siblingTxt = "@pass \"default\"\nshader=\"m2.rsh\"\nzwrite=true\n";
    ROX_EXPECT_TRUE(mem.add("sub/shaders/m2.rsh", rshSrc.data(), rshSrc.size()));
    ROX_EXPECT_TRUE(mem.add("sub/shaders/m2.txt", siblingTxt.data(), siblingTxt.size()));
    RoxFormats::RmsMaterialChunk::MaterialInfo matB;
    matB.name = "SiblingTxtMat";
    matB.addStringParam("rox_material", "shaders/m2.txt");
    const std::vector<unsigned char> rmsB = buildSimpleRmsWithMaterial(matB);
    ROX_EXPECT_TRUE(mem.add("sub/m2.rms", rmsB.data(), rmsB.size()));

    RoxScene::RoxMesh meshB;
    ROX_EXPECT_TRUE(meshB.load("sub/m2.rms"));
    const int passB = meshB.getMaterial(0).getPassIdx(RoxScene::RoxMaterial::default_pass);
    ROX_EXPECT_TRUE(passB >= 0);
    if (passB >= 0)
        ROX_EXPECT_TRUE(meshB.getMaterial(0).getPass(passB).getShader().internal().getSharedData().isValid());
    meshB.unload();

    // Case C: legacy sub/shaders/legacy.txt referencing "shaders/legacy.rsh" -> sub/shaders/legacy.rsh
    const std::string legacyTxt = "@pass \"default\"\nshader=\"shaders/legacy.rsh\"\nzwrite=true\n";
    ROX_EXPECT_TRUE(mem.add("sub/shaders/legacy.rsh", rshSrc.data(), rshSrc.size()));
    ROX_EXPECT_TRUE(mem.add("sub/shaders/legacy.txt", legacyTxt.data(), legacyTxt.size()));
    RoxScene::RoxMaterial legacyMat;
    ROX_EXPECT_TRUE(legacyMat.load("sub/shaders/legacy.txt"));
    const int passC = legacyMat.getPassIdx(RoxScene::RoxMaterial::default_pass);
    ROX_EXPECT_TRUE(passC >= 0);
    if (passC >= 0)
        ROX_EXPECT_TRUE(legacyMat.getPass(passC).getShader().internal().getSharedData().isValid());
    legacyMat.unload();
}

ROX_TEST(Scene_Tga32BgraSwapAndCombinedFlip)
{
    rox_track_c_test::RecordingRenderAPI api;
    rox_track_c_test::ScopedRenderAPI apiGuard(api);

    // 1x1 BGRA swap check: (B=255, G=10, R=20, A=180) -> RGBA (20, 10, 255, 180)
    const std::vector<unsigned char> tga1x1 = buildUncompressedTga32(1, 1, { 255, 10, 20, 180 }, 0x08);
    RoxMemory::RoxTmpBufferRef buf1(tga1x1.size());
    buf1.copyFrom(tga1x1.data(), tga1x1.size());
    RoxScene::SharedTexture tex1;
    ROX_EXPECT_TRUE(RoxScene::RoxTexture::loadTga(tex1, buf1, "bgra.tga"));
    buf1.free();
    ROX_EXPECT_EQ(api.createdTextures.size(), static_cast<size_t>(1));
    const auto& px1 = api.createdTextures.back().face0Bytes;
    ROX_EXPECT_EQ(px1.size(), static_cast<size_t>(4));
    if (px1.size() == 4)
    {
        ROX_EXPECT_EQ(px1[0], static_cast<unsigned char>(20));
        ROX_EXPECT_EQ(px1[1], static_cast<unsigned char>(10));
        ROX_EXPECT_EQ(px1[2], static_cast<unsigned char>(255));
        ROX_EXPECT_EQ(px1[3], static_cast<unsigned char>(180));
    }
    tex1.release();

    // 2x2 combined horizontal + vertical flip (descriptor bits 0x10 | 0x20 = 0x30)
    // Input pixels (B,G,R,A): p0=(0,0,10,255), p1=(0,0,20,255), p2=(0,0,30,255), p3=(0,0,40,255)
    // After H flip + V flip, order is [p3, p2, p1, p0] with R/B swapped
    const std::vector<unsigned char> tgaFlip = buildUncompressedTga32(
        2, 2,
        {
            0, 0, 10, 255,  0, 0, 20, 255,
            0, 0, 30, 255,  0, 0, 40, 255
        },
        0x08 | 0x10 | 0x20);
    RoxMemory::RoxTmpBufferRef buf2(tgaFlip.size());
    buf2.copyFrom(tgaFlip.data(), tgaFlip.size());
    RoxScene::SharedTexture tex2;
    ROX_EXPECT_TRUE(RoxScene::RoxTexture::loadTga(tex2, buf2, "flip.tga"));
    buf2.free();
    ROX_EXPECT_EQ(api.createdTextures.size(), static_cast<size_t>(2));
    const auto& px = api.createdTextures.back().face0Bytes;
    ROX_EXPECT_EQ(px.size(), static_cast<size_t>(16));
    if (px.size() == 16)
    {
        ROX_EXPECT_EQ(px[0], static_cast<unsigned char>(40));
        ROX_EXPECT_EQ(px[4], static_cast<unsigned char>(30));
        ROX_EXPECT_EQ(px[8], static_cast<unsigned char>(20));
        ROX_EXPECT_EQ(px[12], static_cast<unsigned char>(10));
    }
    tex2.release();
}

ROX_TEST(Resources_SharedFailureCleanupAndReloadCasing)
{
    TrackingSharedResources shared;
    shared.forceLowercase(true);

    // Failed loads must release/free pool slots so repeated failures never exhaust capacity (block_count=4)
    shared.shouldFail = true;
    for (int i = 0; i < 6; ++i)
    {
        const std::string key = "Missing_" + std::to_string(i) + ".rsh";
        ROX_EXPECT_FALSE(shared.access(key.c_str()).isValid());
    }
    ROX_EXPECT_EQ(shared.releaseCount, 6);

    // Reloading preserves original mixed-case filename
    shared.shouldFail = false;
    shared.seenNames.clear();
    {
        TrackingSharedResources::RoxSharedResourceRef ref = shared.access("Sub/MyModel_Mat.RSH");
        ROX_EXPECT_TRUE(ref.isValid());
        ROX_EXPECT_EQ(shared.seenNames.size(), static_cast<size_t>(1));
        ROX_EXPECT_EQ(shared.seenNames.back(), std::string("Sub/MyModel_Mat.RSH"));

        ROX_EXPECT_TRUE(shared.reloadResource("sub/mymodel_mat.rsh"));
        ROX_EXPECT_EQ(shared.seenNames.size(), static_cast<size_t>(2));
        ROX_EXPECT_EQ(shared.seenNames.back(), std::string("Sub/MyModel_Mat.RSH"));

        ROX_EXPECT_EQ(shared.reloadResources(), 1);
        ROX_EXPECT_EQ(shared.seenNames.size(), static_cast<size_t>(3));
        ROX_EXPECT_EQ(shared.seenNames.back(), std::string("Sub/MyModel_Mat.RSH"));
    }
}

int main()
{
    return ROX_RUN_ALL_TESTS();
}
