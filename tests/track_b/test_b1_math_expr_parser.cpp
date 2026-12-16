#include "rox_test_framework.h"

#include "RoxFormats/RoxMathExprParser.h"
#include "RoxMath/RoxConstants.h"

#include <cmath>
#include <thread>
#include <vector>

namespace
{

void fnZeroArgsOneRet(float*, float* out)
{
    out[0] = 7.25f;
}

void fnTwoArgsOneRet(float* args, float* out)
{
    out[0] = args[0] * 10.0f + args[1];
}

void fnOneArgThreeRet(float* args, float* out)
{
    out[0] = args[0] + 1.0f;
    out[1] = args[0] + 2.0f;
    out[2] = args[0] + 3.0f;
}

void fnFiveArgsOneRet(float* args, float* out)
{
    out[0] = args[0] + args[1] + args[2] + args[3] + args[4];
}

} // namespace

ROX_TEST(B1_C18_ConstantExpressions)
{
    RoxFormats::RoxMathExprParser p1("42");
    ROX_EXPECT_NEAR(p1.calculate(), 42.0f, 1e-6f);

    RoxFormats::RoxMathExprParser p2;
    ROX_EXPECT_TRUE(p2.parse("pi"));
    ROX_EXPECT_NEAR(p2.calculate(), RoxMath::Constants::pi, 1e-5f);

    const RoxMath::Vector4 v = p1.calculateVec4();
    ROX_EXPECT_NEAR(v.x, 42.0f, 1e-6f);
    ROX_EXPECT_NEAR(v.y, 0.0f, 1e-6f);

    p2.setConstant("my_const", -13.5f);
    ROX_EXPECT_TRUE(p2.parse("my_const"));
    ROX_EXPECT_NEAR(p2.calculate(), -13.5f, 1e-6f);
}

ROX_TEST(B1_C19_ShuntingYardPrecedenceAndAssociativity)
{
    RoxFormats::RoxMathExprParser p;
    ROX_EXPECT_TRUE(p.parse("1 - 2 * 3 + 4"));
    ROX_EXPECT_NEAR(p.calculate(), -1.0f, 1e-5f);

    ROX_EXPECT_TRUE(p.parse("10 / 2 ^ 2 * 3"));
    ROX_EXPECT_NEAR(p.calculate(), 7.5f, 1e-5f);

    ROX_EXPECT_TRUE(p.parse("2 ^ 3 ^ 2"));
    ROX_EXPECT_NEAR(p.calculate(), 512.0f, 1e-4f);

    ROX_EXPECT_TRUE(p.parse("10 - 3 - 2"));
    ROX_EXPECT_NEAR(p.calculate(), 5.0f, 1e-5f);

    ROX_EXPECT_TRUE(p.parse("100 / 10 / 2"));
    ROX_EXPECT_NEAR(p.calculate(), 5.0f, 1e-5f);

    ROX_EXPECT_TRUE(p.parse("2 * -3"));
    ROX_EXPECT_NEAR(p.calculate(), -6.0f, 1e-5f);
}

ROX_TEST(B1_C17_LengthAndNormalizeDispatch)
{
    RoxFormats::RoxMathExprParser p;

    ROX_EXPECT_TRUE(p.parse("length(vec2(3, 4))"));
    ROX_EXPECT_NEAR(p.calculate(), 5.0f, 1e-5f);

    ROX_EXPECT_TRUE(p.parse("length(vec2(3, 4)) + 1"));
    ROX_EXPECT_NEAR(p.calculate(), 6.0f, 1e-5f);

    ROX_EXPECT_TRUE(p.parse("length(vec3(1, 2, 2))"));
    ROX_EXPECT_NEAR(p.calculate(), 3.0f, 1e-5f);

    ROX_EXPECT_TRUE(p.parse("length(vec4(1, 2, 3, 4))"));
    ROX_EXPECT_NEAR(p.calculate(), std::sqrt(30.0f), 1e-5f);

    ROX_EXPECT_TRUE(p.parse("normalize(vec2(3, 4))"));
    RoxMath::Vector4 n2 = p.calculateVec4();
    ROX_EXPECT_NEAR(n2.x, 0.6f, 1e-5f);
    ROX_EXPECT_NEAR(n2.y, 0.8f, 1e-5f);

    ROX_EXPECT_TRUE(p.parse("normalize(vec3(0, 3, 4))"));
    RoxMath::Vector4 n3 = p.calculateVec4();
    ROX_EXPECT_NEAR(n3.x, 0.0f, 1e-5f);
    ROX_EXPECT_NEAR(n3.y, 0.6f, 1e-5f);
    ROX_EXPECT_NEAR(n3.z, 0.8f, 1e-5f);

    ROX_EXPECT_TRUE(p.parse("normalize(vec4(0, 0, 3, 4))"));
    RoxMath::Vector4 n4 = p.calculateVec4();
    ROX_EXPECT_NEAR(n4.x, 0.0f, 1e-5f);
    ROX_EXPECT_NEAR(n4.y, 0.0f, 1e-5f);
    ROX_EXPECT_NEAR(n4.z, 0.6f, 1e-5f);
    ROX_EXPECT_NEAR(n4.w, 0.8f, 1e-5f);

    ROX_EXPECT_FALSE(p.parse("length(5)"));
    ROX_EXPECT_FALSE(p.parse("normalize(5)"));
}

ROX_TEST(B1_H36_SetFunctionValidationAndReregistration)
{
    RoxFormats::RoxMathExprParser p;

    p.setFunction("bad_neg", -1, 1, fnZeroArgsOneRet);
    ROX_EXPECT_FALSE(p.parse("bad_neg()"));

    p.setFunction("bad_large", 200, 1, fnZeroArgsOneRet);
    ROX_EXPECT_FALSE(p.parse("bad_large()"));

    p.setFunction("bad_ret_zero", 0, 0, fnZeroArgsOneRet);
    ROX_EXPECT_FALSE(p.parse("bad_ret_zero()"));

    p.setFunction("bad_ret_large", 0, 33, fnZeroArgsOneRet);
    ROX_EXPECT_FALSE(p.parse("bad_ret_large()"));

    p.setFunction("zero_fn", 0, 1, fnZeroArgsOneRet);
    ROX_EXPECT_TRUE(p.parse("zero_fn()"));
    ROX_EXPECT_NEAR(p.calculate(), 7.25f, 1e-5f);

    p.setFunction("two_fn", 2, 1, fnTwoArgsOneRet);
    ROX_EXPECT_TRUE(p.parse("two_fn(3, 4)"));
    ROX_EXPECT_NEAR(p.calculate(), 34.0f, 1e-5f);

    // Re-registering with updated returnCount must re-validate and resize stack cleanly
    p.setFunction("dyn", 1, 1, fnOneArgThreeRet);
    ROX_EXPECT_TRUE(p.parse("dyn(10)"));
    p.setFunction("dyn", 1, 3, fnOneArgThreeRet);
    RoxMath::Vector4 v = p.calculateVec4();
    ROX_EXPECT_NEAR(v.x, 11.0f, 1e-5f);
    ROX_EXPECT_NEAR(v.y, 12.0f, 1e-5f);
    ROX_EXPECT_NEAR(v.z, 13.0f, 1e-5f);

    // Re-registering with more args than stack provides must invalidate cached ops cleanly
    p.setFunction("dyn", 5, 1, fnFiveArgsOneRet);
    ROX_EXPECT_NEAR(p.calculate(), 0.0f, 1e-6f);
}

ROX_TEST(B1_M15_UnsignedCharCctypeAndUtf8Rejection)
{
    RoxFormats::RoxMathExprParser p;
    ROX_EXPECT_FALSE(p.parse("\xC3\xA9"));
    ROX_EXPECT_FALSE(p.parse("1 + \xC3"));
    ROX_EXPECT_FALSE(p.parse("1 + \xC3\xA9"));
    ROX_EXPECT_NEAR(p.calculate(), 0.0f, 1e-6f);
}

ROX_TEST(B1_M21_UnclosedParensVectorUnaryDivAndGuards)
{
    RoxFormats::RoxMathExprParser p;

    ROX_EXPECT_FALSE(p.parse("(1 + 2"));
    ROX_EXPECT_FALSE(p.parse("sin(1"));
    ROX_EXPECT_FALSE(p.parse("((1 + 2)"));
    ROX_EXPECT_FALSE(p.parse("1 + 2)"));

    ROX_EXPECT_TRUE(p.parse("-vec2(1, 2)"));
    RoxMath::Vector4 nv2 = p.calculateVec4();
    ROX_EXPECT_NEAR(nv2.x, -1.0f, 1e-5f);
    ROX_EXPECT_NEAR(nv2.y, -2.0f, 1e-5f);

    ROX_EXPECT_TRUE(p.parse("-vec3(1, 2, 3)"));
    RoxMath::Vector4 nv3 = p.calculateVec4();
    ROX_EXPECT_NEAR(nv3.x, -1.0f, 1e-5f);
    ROX_EXPECT_NEAR(nv3.y, -2.0f, 1e-5f);
    ROX_EXPECT_NEAR(nv3.z, -3.0f, 1e-5f);

    ROX_EXPECT_TRUE(p.parse("-vec4(1, 2, 3, 4)"));
    RoxMath::Vector4 nv4 = p.calculateVec4();
    ROX_EXPECT_NEAR(nv4.x, -1.0f, 1e-5f);
    ROX_EXPECT_NEAR(nv4.y, -2.0f, 1e-5f);
    ROX_EXPECT_NEAR(nv4.z, -3.0f, 1e-5f);
    ROX_EXPECT_NEAR(nv4.w, -4.0f, 1e-5f);

    ROX_EXPECT_TRUE(p.parse("vec3(1, 2, 3) / 2"));
    RoxMath::Vector4 dv3 = p.calculateVec4();
    ROX_EXPECT_NEAR(dv3.x, 0.5f, 1e-5f);
    ROX_EXPECT_NEAR(dv3.y, 1.0f, 1e-5f);
    ROX_EXPECT_NEAR(dv3.z, 1.5f, 1e-5f);

    ROX_EXPECT_TRUE(p.parse("vec3(1, 2, 3) / 0"));
    RoxMath::Vector4 dv3z = p.calculateVec4();
    ROX_EXPECT_NEAR(dv3z.x, 0.0f, 1e-6f);
    ROX_EXPECT_NEAR(dv3z.y, 0.0f, 1e-6f);
    ROX_EXPECT_NEAR(dv3z.z, 0.0f, 1e-6f);

    ROX_EXPECT_TRUE(p.parse("vec2(4, 6) / vec2(2, 0)"));
    RoxMath::Vector4 dv2v = p.calculateVec4();
    ROX_EXPECT_NEAR(dv2v.x, 2.0f, 1e-5f);
    ROX_EXPECT_NEAR(dv2v.y, 0.0f, 1e-5f);

    ROX_EXPECT_TRUE(p.parse("1 / 0"));
    ROX_EXPECT_NEAR(p.calculate(), 0.0f, 1e-6f);

    ROX_EXPECT_TRUE(p.parse("mod(5, 0)"));
    ROX_EXPECT_NEAR(p.calculate(), 0.0f, 1e-6f);

    ROX_EXPECT_TRUE(p.parse("sqrt(-1)"));
    ROX_EXPECT_NEAR(p.calculate(), 0.0f, 1e-6f);

    ROX_EXPECT_TRUE(p.parse("sqrt(9)"));
    ROX_EXPECT_NEAR(p.calculate(), 3.0f, 1e-5f);
}

ROX_TEST(B1_L06_VectorOpsAndConcurrentParsersTsan)
{
    RoxFormats::RoxMathExprParser p;
    ROX_EXPECT_TRUE(p.parse("(vec4(10, 20, 30, 40) - vec4(1, 2, 3, 4)) * 0.5 + vec4(1, 1, 1, 1)"));
    RoxMath::Vector4 res = p.calculateVec4();
    ROX_EXPECT_NEAR(res.x, 5.5f, 1e-5f);
    ROX_EXPECT_NEAR(res.y, 10.0f, 1e-5f);
    ROX_EXPECT_NEAR(res.z, 14.5f, 1e-5f);
    ROX_EXPECT_NEAR(res.w, 19.0f, 1e-5f);

    std::vector<std::thread> threads;
    for (int t = 0; t < 4; ++t)
    {
        threads.emplace_back([t]() {
            for (int iter = 0; iter < 100; ++iter)
            {
                RoxFormats::RoxMathExprParser lp;
                if (lp.parse("length(vec3(x, 2, 2)) + 1"))
                {
                    lp.setVar("x", static_cast<float>(t + 1));
                    const float val = lp.calculate();
                    const float expected = std::sqrt(static_cast<float>((t + 1) * (t + 1) + 8)) + 1.0f;
                    ROX_EXPECT_NEAR(val, expected, 1e-4f);
                }
            }
        });
    }
    for (auto& th : threads)
        th.join();
}

int main()
{
    return ROX_RUN_ALL_TESTS();
}
