#include "rox_test_framework.h"

#include "RoxInput/RoxInput.h"
#include "RoxLogger/RoxLogger.h"
#include "RoxMath/RoxAabb.h"
#include "RoxMath/RoxConstants.h"
#include "RoxMath/RoxMatrix.h"
#include "RoxMath/RoxQuaternion.h"
#include "RoxMath/RoxVector.h"
#include "RoxMemory/RoxMemoryReader.h"
#include "RoxMemory/RoxMemoryWriter.h"
#include "RoxScene/RoxCamera.h"

#include <array>
#include <cstdint>
#include <string>

namespace
{

class CaptureInput final : public RoxInput::RoxInput
{
public:
    int mouseX = 0;
    int mouseY = 0;
    ::RoxInput::MOUSE_BOTTON lastButton = ::RoxInput::MOUSE_LEFT;
    bool lastPressed = false;
    unsigned int lastKey = 0;
    bool lastKeyPressed = false;

    void onMouseMove(int x, int y) override
    {
        mouseX = x;
        mouseY = y;
    }

    void onMouseButton(::RoxInput::MOUSE_BOTTON button, bool pressed) override
    {
        lastButton = button;
        lastPressed = pressed;
    }

    void onKeyDown(unsigned int key, bool pressed) override
    {
        lastKey = key;
        lastKeyPressed = pressed;
    }
};

class CaptureLogger final : public RoxLogger::RoxLoggerBase
{
public:
    std::string captured;

protected:
    void output(const char* str) override
    {
        if (str != nullptr)
        {
            captured += str;
        }
    }
};

} // namespace

ROX_TEST(RoxMath_Vector3_BasicOperations)
{
    const RoxMath::Vector3 a(1.0f, 2.0f, 3.0f);
    const RoxMath::Vector3 b(4.0f, -5.0f, 6.0f);

    const RoxMath::Vector3 sum = a + b;
    ROX_EXPECT_NEAR(sum.x, 5.0f, 1e-5f);
    ROX_EXPECT_NEAR(sum.y, -3.0f, 1e-5f);
    ROX_EXPECT_NEAR(sum.z, 9.0f, 1e-5f);

    const float dotVal = a.dot(b);
    ROX_EXPECT_NEAR(dotVal, 12.0f, 1e-5f);

    const RoxMath::Vector3 crossVal = RoxMath::Vector3(1.0f, 0.0f, 0.0f).cross(RoxMath::Vector3(0.0f, 1.0f, 0.0f));
    ROX_EXPECT_NEAR(crossVal.x, 0.0f, 1e-5f);
    ROX_EXPECT_NEAR(crossVal.y, 0.0f, 1e-5f);
    ROX_EXPECT_NEAR(crossVal.z, 1.0f, 1e-5f);

    const RoxMath::Vector3 v(3.0f, 4.0f, 0.0f);
    ROX_EXPECT_NEAR(v.length(), 5.0f, 1e-5f);
    const RoxMath::Vector3 n = RoxMath::Vector3::normalize(v);
    ROX_EXPECT_NEAR(n.length(), 1.0f, 1e-5f);
    ROX_EXPECT_NEAR(n.x, 0.6f, 1e-5f);
    ROX_EXPECT_NEAR(n.y, 0.8f, 1e-5f);
}

ROX_TEST(RoxMath_Matrix4_TransformAndInvert)
{
    RoxMath::Matrix4 m;
    m.identity();
    m.translate(RoxMath::Vector3(3.0f, -2.0f, 5.0f));
    const RoxMath::Vector3 pos = m.get_pos();
    ROX_EXPECT_NEAR(pos.x, 3.0f, 1e-5f);
    ROX_EXPECT_NEAR(pos.y, -2.0f, 1e-5f);
    ROX_EXPECT_NEAR(pos.z, 5.0f, 1e-5f);

    RoxMath::Matrix4 inv = m;
    inv.invert();
    const RoxMath::Matrix4 prod = m * inv;
    for (int r = 0; r < 4; ++r)
    {
        for (int c = 0; c < 4; ++c)
        {
            ROX_EXPECT_NEAR(prod[r][c], r == c ? 1.0f : 0.0f, 1e-4f);
        }
    }
}

ROX_TEST(RoxMath_Quaternion_RotationAndSlerp)
{
    const RoxMath::Quaternion q(RoxMath::Vector3(0.0f, 1.0f, 0.0f), RoxMath::AngleRad(RoxMath::Constants::pi * 0.5f));
    const RoxMath::Vector3 v(1.0f, 0.0f, 0.0f);
    const RoxMath::Vector3 rotated = q.rotate(v);
    ROX_EXPECT_NEAR(rotated.length(), 1.0f, 1e-5f);
    ROX_EXPECT_NEAR(rotated.x, 0.0f, 1e-5f);
    ROX_EXPECT_NEAR(rotated.y, 0.0f, 1e-5f);

    const RoxMath::Vector3 restored = q.rotateInv(rotated);
    ROX_EXPECT_NEAR(restored.x, 1.0f, 1e-5f);
    ROX_EXPECT_NEAR(restored.y, 0.0f, 1e-5f);
    ROX_EXPECT_NEAR(restored.z, 0.0f, 1e-5f);

    const RoxMath::Quaternion mid = RoxMath::Quaternion::slerp(RoxMath::Quaternion(), q, 0.5f);
    const RoxMath::Vector3 doubleHalf = (mid * mid).rotate(v);
    ROX_EXPECT_NEAR(doubleHalf.x, rotated.x, 1e-4f);
    ROX_EXPECT_NEAR(doubleHalf.y, rotated.y, 1e-4f);
    ROX_EXPECT_NEAR(doubleHalf.z, rotated.z, 1e-4f);
}

ROX_TEST(RoxMath_Aabb_Intersection)
{
    const RoxMath::Aabb boxA(RoxMath::Vector3(-1.0f, -1.0f, -1.0f), RoxMath::Vector3(1.0f, 1.0f, 1.0f));
    const RoxMath::Aabb boxB(RoxMath::Vector3(0.5f, 0.5f, 0.5f), RoxMath::Vector3(2.0f, 2.0f, 2.0f));
    const RoxMath::Aabb boxC(RoxMath::Vector3(3.0f, 3.0f, 3.0f), RoxMath::Vector3(4.0f, 4.0f, 4.0f));

    ROX_EXPECT_TRUE(boxA.testIntersect(RoxMath::Vector3(0.0f, 0.0f, 0.0f)));
    ROX_EXPECT_FALSE(boxA.testIntersect(RoxMath::Vector3(2.0f, 0.0f, 0.0f)));
    ROX_EXPECT_TRUE(boxA.testIntersect(boxB));
    ROX_EXPECT_FALSE(boxA.testIntersect(boxC));
}

ROX_TEST(RoxMemory_WriterAndReader_RoundTrip)
{
    std::array<unsigned char, 128> buffer{};
    RoxMemory::RoxMemoryWriter writer(buffer.data(), buffer.size());

    const char magic[4] = {'R', 'O', 'X', '1'};
    ROX_EXPECT_TRUE(writer.write(magic, sizeof(magic)));
    ROX_EXPECT_TRUE(writer.writeInt(-42));
    ROX_EXPECT_TRUE(writer.writeUint(123456U));
    ROX_EXPECT_TRUE(writer.writeFloat(3.5f));
    ROX_EXPECT_TRUE(writer.writeString("rox-engine"));

    const std::size_t writtenBytes = writer.getOffset();
    ROX_EXPECT_TRUE(writtenBytes > 0U);
    ROX_EXPECT_TRUE(writtenBytes <= buffer.size());

    RoxMemory::RoxMemoryReader reader(buffer.data(), writtenBytes);
    ROX_EXPECT_TRUE(reader.test(magic, sizeof(magic)));
    ROX_EXPECT_EQ(reader.read<int>(), -42);
    ROX_EXPECT_EQ(reader.read<unsigned int>(), 123456U);
    ROX_EXPECT_NEAR(reader.read<float>(), 3.5f, 1e-6f);
    ROX_EXPECT_EQ(reader.readString(), std::string("rox-engine"));
    ROX_EXPECT_EQ(reader.getRemained(), static_cast<std::size_t>(0U));
}

ROX_TEST(RoxInput_PolymorphicDispatch)
{
    CaptureInput listener;
    RoxInput::RoxInput* base = &listener;

    base->onMouseMove(640, 360);
    base->onMouseButton(RoxInput::MOUSE_RIGHT, true);
    base->onKeyDown(65U, true);

    ROX_EXPECT_EQ(listener.mouseX, 640);
    ROX_EXPECT_EQ(listener.mouseY, 360);
    ROX_EXPECT_EQ(listener.lastButton, RoxInput::MOUSE_RIGHT);
    ROX_EXPECT_TRUE(listener.lastPressed);
    ROX_EXPECT_EQ(listener.lastKey, 65U);
    ROX_EXPECT_TRUE(listener.lastKeyPressed);
}

ROX_TEST(RoxLogger_CustomLoggerCapture)
{
    RoxLogger::RoxLoggerBase* previous = &RoxLogger::log();
    CaptureLogger capture;

    RoxLogger::setLogger(&capture);
    RoxLogger::log("smoke-%d", 42);
    RoxLogger::setLogger(previous);

    ROX_EXPECT_EQ(capture.captured, std::string("smoke-42"));
}

ROX_TEST(RoxScene_Camera_ProjectionAndFrustum)
{
    RoxScene::RoxCamera camera;
    camera.setProj(RoxMath::AngleDeg(60.0f), 16.0f / 9.0f, 0.1f, 100.0f);
    camera.setPos(0.0f, 0.0f, 5.0f);
    camera.setRot(RoxMath::Vector3(0.0f, 0.0f, -1.0f));

    const RoxMath::Vector3 dir = camera.getDir();
    ROX_EXPECT_NEAR(dir.x, 0.0f, 1e-4f);
    ROX_EXPECT_NEAR(dir.y, 0.0f, 1e-4f);
    ROX_EXPECT_NEAR(dir.z, -1.0f, 1e-4f);

    const RoxMath::Matrix4& view = camera.getViewMatrix();
    ROX_EXPECT_NEAR(view[3][3], 1.0f, 1e-5f);

    const RoxMath::RoxFrustum& frustum = camera.getFrustum();
    const RoxMath::Aabb inFront(RoxMath::Vector3(-1.0f, -1.0f, -6.0f), RoxMath::Vector3(1.0f, 1.0f, -4.0f));
    const RoxMath::Aabb behind(RoxMath::Vector3(-1.0f, -1.0f, 15.0f), RoxMath::Vector3(1.0f, 1.0f, 17.0f));
    ROX_EXPECT_TRUE(frustum.testIntersect(inFront));
    ROX_EXPECT_FALSE(frustum.testIntersect(behind));
}

int main()
{
    return ROX_RUN_ALL_TESTS();
}
