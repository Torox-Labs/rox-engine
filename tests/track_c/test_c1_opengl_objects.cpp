#include "rox_test_framework.h"

#include "RoxRender/RoxRenderObjects.h"
#include "RoxRender/RoxRenderOpengl.h"
#include "RoxRender/RoxShader.h"

namespace
{

struct PoolItem
{
    int handle = 0;
    int releaseCount = 0;

    void release()
    {
        handle = 0;
        ++releaseCount;
    }
};

struct CountApplier
{
    int visited = 0;
    int sumHandles = 0;

    void apply(PoolItem& item)
    {
        ++visited;
        sumHandles += item.handle;
    }
};

} // namespace

ROX_TEST(C1_C04_RoxRenderObjectsBoundsAndLifecycle)
{
    RoxRender::RoxRenderObjects<PoolItem> pool;

    ROX_EXPECT_EQ(pool.getCount(), 0);
    ROX_EXPECT_EQ(pool.getCapacity(), 0);
    ROX_EXPECT_FALSE(pool.isValid(-1));
    ROX_EXPECT_FALSE(pool.isValid(0));
    ROX_EXPECT_FALSE(pool.isValid(42));

    // OOB get/remove must not crash or corrupt memory
    PoolItem& invalidNeg = pool.get(-1);
    ROX_EXPECT_EQ(invalidNeg.handle, 0);
    invalidNeg.handle = 777;
    PoolItem& invalidOob = pool.get(99);
    ROX_EXPECT_EQ(invalidOob.handle, 0);

    pool.remove(-1);
    pool.remove(0);
    pool.remove(99);

    const int i0 = pool.add();
    const int i1 = pool.add();
    ROX_EXPECT_EQ(i0, 0);
    ROX_EXPECT_EQ(i1, 1);
    ROX_EXPECT_TRUE(pool.isValid(i0));
    ROX_EXPECT_TRUE(pool.isValid(i1));
    ROX_EXPECT_EQ(pool.getCount(), 2);
    ROX_EXPECT_EQ(pool.getCapacity(), 2);

    pool.get(i0).handle = 10;
    pool.get(i1).handle = 20;

    CountApplier applier;
    ROX_EXPECT_EQ(pool.applyToAll(applier), 2);
    ROX_EXPECT_EQ(applier.visited, 2);
    ROX_EXPECT_EQ(applier.sumHandles, 30);

    // Removing i0 makes it invalid and triggers release() once
    pool.remove(i0);
    ROX_EXPECT_FALSE(pool.isValid(i0));
    ROX_EXPECT_EQ(pool.getCount(), 1);
    ROX_EXPECT_EQ(pool.get(i0).handle, 0);

    // Double remove must be a safe no-op
    pool.remove(i0);
    ROX_EXPECT_EQ(pool.getCount(), 1);

    // Reusing freed slot returns i0 again
    const int reused = pool.add();
    ROX_EXPECT_EQ(reused, i0);
    ROX_EXPECT_TRUE(pool.isValid(reused));
    ROX_EXPECT_EQ(pool.getCount(), 2);
    ROX_EXPECT_EQ(pool.getCapacity(), 2);

    pool.remove(reused);
    pool.remove(i1);
    ROX_EXPECT_EQ(pool.getCount(), 0);
}

ROX_TEST(C1_OpenGLBackend_HeadlessErrorPathsAreGuarded)
{
    RoxRender::RoxRenderOpengl& gl = RoxRender::RoxRenderOpengl::get();

    // C-04 / H-01 shader bounds & null pointer guards
    ROX_EXPECT_EQ(gl.getUniformsCount(-1), 0U);
    ROX_EXPECT_EQ(gl.getUniformsCount(0), 0U);
    ROX_EXPECT_EQ(gl.getUniformsCount(999), 0U);

    const RoxRender::RoxShader::Uniform invalidUniform = gl.getUniform(-1, 0);
    ROX_EXPECT_EQ(invalidUniform.type, RoxRender::RoxShader::UNIFORM_NOT_FOUND);
    ROX_EXPECT_EQ(invalidUniform.array_size, 0U);

    const float dummyUniform[4] = {1.0f, 2.0f, 3.0f, 4.0f};
    gl.setUniform(-1, 0, dummyUniform, 4);
    gl.setUniform(0, 0, nullptr, 4);
    gl.setUniform(0, 0, dummyUniform, 0);
    gl.removeShader(-1);
    gl.removeShader(123);

    ROX_EXPECT_EQ(gl.createShader(nullptr, "void main(){}"), -1);
    ROX_EXPECT_EQ(gl.createShader("void main(){}", nullptr), -1);

    RoxRender::RoxCompiledShader bin(16);
    ROX_EXPECT_EQ(gl.setProgramBinaryShader(nullptr, "void main(){}", bin), -1);
    ROX_EXPECT_EQ(gl.setProgramBinaryShader("void main(){}", nullptr, bin), -1);
    ROX_EXPECT_EQ(gl.setProgramBinaryShader("void main(){}", "void main(){}", bin), -1);
    ROX_EXPECT_FALSE(gl.getProgramBinaryShader(-1, bin));
    ROX_EXPECT_FALSE(gl.getProgramBinaryShader(99, bin));

    // H-04 / M-01 / M-07 VBO & IBO invalid handle guards
    unsigned char buf[16] = {};
    gl.setVertexLayout(-1, RoxRender::RoxVBO::Layout());
    gl.updateVertexBuffer(-1, buf);
    ROX_EXPECT_FALSE(gl.getVertexData(-1, buf));
    ROX_EXPECT_FALSE(gl.getVertexData(0, nullptr));
    gl.removeVertexBuffer(-1);
    gl.removeVertexBuffer(99);

    gl.updateIndexBuffer(-1, buf);
    ROX_EXPECT_FALSE(gl.getIndexData(-1, buf));
    ROX_EXPECT_FALSE(gl.getIndexData(0, nullptr));
    gl.removeIndexBuffer(-1);
    gl.removeIndexBuffer(99);

    // C-03 / M-02 / M-03 / M-04 texture guards
    gl.updateTexture(-1, buf, 0, 0, 1, 1, 0);
    gl.setTextureWrap(-1, RoxRender::RoxTexture::WRAP_CLAMP, RoxRender::RoxTexture::WRAP_CLAMP);
    gl.setTextureFilter(-1, RoxRender::RoxTexture::FILTER_LINEAR,
                        RoxRender::RoxTexture::FILTER_LINEAR,
                        RoxRender::RoxTexture::FILTER_LINEAR, 1);
    gl.removeTexture(-1);
    ROX_EXPECT_EQ(gl.getGlTextureId(-1), 0U);
    ROX_EXPECT_FALSE(gl.getTextureData(-1, 0, 0, 1, 1, buf));
    ROX_EXPECT_FALSE(gl.getTextureData(0, 0, 0, 1, 1, nullptr));
    ROX_EXPECT_FALSE(gl.getTextureData(0, 0, 0, 0, 1, buf));
    ROX_EXPECT_FALSE(gl.getTextureData(0, 0, 0, 1, 0, buf));
    gl.rglBindTexture(0, 0, 999);

    ROX_EXPECT_TRUE(gl.isTextureFormatSupported(RoxRender::RoxTexture::COLOR_RGBA));
    ROX_EXPECT_TRUE(gl.isTextureFormatSupported(RoxRender::RoxTexture::COLOR_R32F));
    ROX_EXPECT_TRUE(gl.isTextureFormatSupported(RoxRender::RoxTexture::DXT1));
    ROX_EXPECT_FALSE(gl.isTextureFormatSupported(RoxRender::RoxTexture::ETC1));

    // M-07 transform feedback guards without GL context
    ROX_EXPECT_FALSE(gl.isTransformFeedbackSupported());
    RoxRender::IRoxRenderAPI::TfState tf;
    tf.primitive = RoxRender::RoxVBO::TRIANGLE_STRIP;
    gl.transformFeedback(tf);
    tf.primitive = RoxRender::RoxVBO::TRIANGLES;
    gl.transformFeedback(tf);
}

int main()
{
    return ROX_RUN_ALL_TESTS();
}
