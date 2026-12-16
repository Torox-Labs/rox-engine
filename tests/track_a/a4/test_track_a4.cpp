#include "rox_test_framework.h"

#include "RoxMath/RoxConstants.h"
#include "RoxMath/RoxQuaternion.h"
#include "RoxMath/RoxVector.h"
#include "RoxRender/RoxBitmap.h"
#include "RoxRender/RoxShaderCodeParser.h"
#include "RoxRender/RoxSkeleton.h"
#include "RoxRender/RoxTexture.h"
#include "RoxScene/RoxTags.h"

#include <array>
#include <cstdint>
#include <cstring>
#include <new>
#include <string>
#include <vector>

// C-10: RoxSkeleton addIk/addBound allow_invalid OOB writes and updateBone/updateIk bounds
ROX_TEST(C10_RoxSkeleton_InvalidIkAndBoundGuards)
{
    {
        RoxRender::RoxSkeleton skel;
        const int root = skel.addBone("root", RoxMath::Vector3(0.0f, 0.0f, 0.0f), RoxMath::Quaternion(), -1);
        const int child = skel.addBone("child", RoxMath::Vector3(0.0f, 1.0f, 0.0f), RoxMath::Quaternion(), root);
        ROX_EXPECT_EQ(root, 0);
        ROX_EXPECT_EQ(child, 1);

        // allow_invalid == true with OOB target / bone indices must NOT write m_bones[99]
        const int badIk = skel.addIk(99, child, 2, 0.5f, true);
        ROX_EXPECT_TRUE(badIk >= 0);
        ROX_EXPECT_TRUE(skel.addBound(99, root, 0.5f, true, true, true));

        // allow_invalid == true with OOB src / eff / links on valid bones must NOT read/write OOB in update()
        ROX_EXPECT_TRUE(skel.addBound(child, 99, 0.5f, true, true, true));
        const int badEffIk = skel.addIk(root, 99, 2, 0.5f, true);
        ROX_EXPECT_TRUE(badEffIk >= 0);

        const int badLinkIk = skel.addIk(child, child, 2, 0.5f, true);
        ROX_EXPECT_TRUE(badLinkIk >= 0);
        ROX_EXPECT_TRUE(skel.addIkLink(badLinkIk, 99, true));

        // 2-link analytical branch with OOB second link
        const int twoLinkIk = skel.addIk(root, child, 2, 0.5f, true);
        ROX_EXPECT_TRUE(twoLinkIk >= 0);
        ROX_EXPECT_TRUE(skel.addIkLink(twoLinkIk, root, RoxMath::Vector3(-1.0f, 0.0f, 0.0f), RoxMath::Vector3(1.0f, 0.0f, 0.0f), false));
        ROX_EXPECT_TRUE(skel.addIkLink(twoLinkIk, 99, true));

        skel.update();
    }

    // Valid skeleton + bound + IK sanity check
    {
        RoxRender::RoxSkeleton skel;
        const int b0 = skel.addBone("b0", RoxMath::Vector3(0.0f, 0.0f, 0.0f), RoxMath::Quaternion(), -1);
        const int b1 = skel.addBone("b1", RoxMath::Vector3(0.0f, 1.0f, 0.0f), RoxMath::Quaternion(), b0);
        const int b2 = skel.addBone("b2", RoxMath::Vector3(0.0f, 2.0f, 0.0f), RoxMath::Quaternion(), b1);
        const int tgt = skel.addBone("target", RoxMath::Vector3(1.0f, 1.0f, 0.0f), RoxMath::Quaternion(), -1);
        const int boundBone = skel.addBone("bound", RoxMath::Vector3(0.0f, 0.0f, 0.0f), RoxMath::Quaternion(), -1);

        ROX_EXPECT_TRUE(skel.addBound(boundBone, tgt, 0.5f, true, false, false));
        const int ikIdx = skel.addIk(tgt, b2, 4, 0.25f, false);
        ROX_EXPECT_TRUE(ikIdx >= 0);
        ROX_EXPECT_TRUE(skel.addIkLink(ikIdx, b1, false));
        ROX_EXPECT_TRUE(skel.addIkLink(ikIdx, b0, false));

        skel.setBoneTransform(tgt, RoxMath::Vector3(2.0f, 0.0f, 0.0f), RoxMath::Quaternion());
        skel.update();
        ROX_EXPECT_NEAR(skel.getBonePos(boundBone).x, 1.0f, 1e-4f);
    }
}

// H-12 & M-15 (shader parser): EOF bounds in parseVars, removeComments hang, convertToMetal underflow, high-bit cctype
ROX_TEST(H12_M15_RoxShaderCodeParser_SafetyAndHighBit)
{
    // 1) EOF-truncated variable declarations in parseVars (uniform / varying)
    const char* truncatedUniforms[] = {
        "uniform",
        "uniform ",
        "uniform vec4",
        "uniform vec4 ",
        "uniform vec4 u_pos",
        "uniform vec4 u_arr[2",
        "varying",
        "varying vec2 ",
        "varying vec2 v_uv"
    };
    for (const char* src : truncatedUniforms)
    {
        RoxRender::RoxShaderCodeParser parser(src);
        (void)parser.convertToHlsl();
        (void)parser.convertToGlsl();
        (void)parser.convertToMetal();
        (void)parser.getUniformsCount();
    }

    // 2) Unclosed comments must terminate immediately (no infinite loop)
    {
        RoxRender::RoxShaderCodeParser p1("a/*unclosed");
        ROX_EXPECT_EQ(std::string(p1.getCode()), std::string("a"));

        RoxRender::RoxShaderCodeParser p2("/*unclosed");
        ROX_EXPECT_EQ(std::string(p2.getCode()), std::string(""));

        RoxRender::RoxShaderCodeParser p3("float x = 1.0;//eof");
        ROX_EXPECT_EQ(std::string(p3.getCode()), std::string("float x = 1.0;"));

        RoxRender::RoxShaderCodeParser p4("float x = 1.0;/*mid*/float y = 2.0;");
        ROX_EXPECT_EQ(std::string(p4.getCode()), std::string("float x = 1.0;float y = 2.0;"));
    }

    // 3) convertToMetal with arg_start == 0 / name_end == 0 must fail cleanly without SIZE_MAX underflow
    {
        RoxRender::RoxShaderCodeParser pEmptyArg("() {}");
        ROX_EXPECT_FALSE(pEmptyArg.convertToMetal());

        RoxRender::RoxShaderCodeParser pSpacesArg("   () {}");
        ROX_EXPECT_FALSE(pSpacesArg.convertToMetal());
    }

    // 4) Valid Metal conversion including helper function and main()
    {
        const char* validShader =
            "uniform vec4 u_color;\n"
            "varying vec2 v_uv;\n"
            "vec4 helper(vec4 c) { return c; }\n"
            "void main() { gl_FragColor = helper(u_color); }\n";
        RoxRender::RoxShaderCodeParser pValid(validShader);
        ROX_EXPECT_TRUE(pValid.convertToMetal());
        ROX_EXPECT_TRUE(std::string(pValid.getCode()).find("helper") != std::string::npos);
    }

    // 5) M-15: high-bit non-ASCII chars passed into isNameChar / isNumericOnlyVar
    {
        const std::string nonAsciiShader =
            std::string("void fn\xFF\x80() { float v = 1.0\xC3; }\n"
                        "void main() { fn\xFF\x80(); }\n");
        RoxRender::RoxShaderCodeParser pHighBit(nonAsciiShader.c_str());
        (void)pHighBit.convertToMetal();
        RoxRender::RoxShaderCodeParser pHlsl(nonAsciiShader.c_str());
        (void)pHlsl.convertToHlsl();
    }
}

// H-25: RoxBitmap resize 1px/large-width, odd YUV420, RGB->BGR alpha=255, and unaligned u32 helpers
ROX_TEST(H25_RoxBitmap_ResizeYuvRgbAndUnaligned)
{
    // 1) bitmapResize on exact-size 1x1, 1x4, 4x1 inputs (ASan catches any 1-byte over-read)
    {
        std::vector<uint8_t> src1x1 = {10, 20, 30, 255};
        std::vector<uint8_t> dst4x4(4 * 4 * 4, 0);
        RoxRender::bitmapResize(src1x1.data(), 1, 1, 4, 4, 4, dst4x4.data());
        for (std::size_t i = 0; i < 16; ++i)
        {
            ROX_EXPECT_EQ(dst4x4[i * 4 + 0], static_cast<uint8_t>(10));
            ROX_EXPECT_EQ(dst4x4[i * 4 + 1], static_cast<uint8_t>(20));
            ROX_EXPECT_EQ(dst4x4[i * 4 + 2], static_cast<uint8_t>(30));
            ROX_EXPECT_EQ(dst4x4[i * 4 + 3], static_cast<uint8_t>(255));
        }

        std::vector<uint8_t> src1x4(1 * 4 * 4, 77);
        std::vector<uint8_t> dst3x2(3 * 2 * 4, 0);
        RoxRender::bitmapResize(src1x4.data(), 1, 4, 3, 2, 4, dst3x2.data());
        ROX_EXPECT_EQ(dst3x2[0], static_cast<uint8_t>(77));

        std::vector<uint8_t> src4x1(4 * 1 * 4, 99);
        std::vector<uint8_t> dst2x3(2 * 3 * 4, 0);
        RoxRender::bitmapResize(src4x1.data(), 4, 1, 2, 3, 4, dst2x3.data());
        ROX_EXPECT_EQ(dst2x3[0], static_cast<uint8_t>(99));

        // Zero / negative dimensions must be harmless no-ops
        RoxRender::bitmapResize(src1x1.data(), 1, 1, 0, 4, 4, dst4x4.data());
        RoxRender::bitmapResize(src1x1.data(), 0, 1, 4, 4, 4, dst4x4.data());
        RoxRender::bitmapResize(src1x1.data(), 1, 1, 4, 0, 4, dst4x4.data());

        // Large width >= 32768 must not trigger signed (width - 1) << 16 shift UB
        std::vector<uint8_t> wide(40000, 123);
        std::vector<uint8_t> wideOut(8, 0);
        RoxRender::bitmapResize(wide.data(), 40000, 1, 8, 1, 1, wideOut.data());
        ROX_EXPECT_EQ(wideOut[0], static_cast<uint8_t>(123));
        ROX_EXPECT_EQ(wideOut[7], static_cast<uint8_t>(123));
    }

    // 2) YUV420 with exact buffers on odd (3x3, 5x3, 1x1) and even (4x4) dimensions
    {
        std::vector<uint8_t> rgb3x3(3 * 3 * 3, 128);
        std::vector<uint8_t> yuv3x3(3 * 3 + 2 * (1 * 1), 0);
        RoxRender::bitmapRgbToYuv420(rgb3x3.data(), 3, 3, 3, yuv3x3.data());
        std::vector<uint8_t> rgb3x3Back(3 * 3 * 3, 0);
        RoxRender::bitmapYuv420ToRgb(yuv3x3.data(), 3, 3, rgb3x3Back.data());

        std::vector<uint8_t> bgr5x3(5 * 3 * 4, 200);
        std::vector<uint8_t> yuv5x3(5 * 3 + 2 * (2 * 1), 0);
        RoxRender::bitmapBgrToYuv420(bgr5x3.data(), 5, 3, 4, yuv5x3.data());

        std::vector<uint8_t> rgb1x1 = {64, 128, 192};
        std::vector<uint8_t> yuv1x1(1, 0);
        RoxRender::bitmapRgbToYuv420(rgb1x1.data(), 1, 1, 3, yuv1x1.data());
        std::vector<uint8_t> rgb1x1Back(3, 0);
        RoxRender::bitmapYuv420ToRgb(yuv1x1.data(), 1, 1, rgb1x1Back.data());

        std::vector<uint8_t> rgb4x4(4 * 4 * 3, 180);
        std::vector<uint8_t> yuv4x4(4 * 4 + 2 * 2 * 2, 0);
        RoxRender::bitmapRgbToYuv420(rgb4x4.data(), 4, 4, 3, yuv4x4.data());
        std::vector<uint8_t> rgb4x4Back(4 * 4 * 3, 0);
        RoxRender::bitmapYuv420ToRgb(yuv4x4.data(), 4, 4, rgb4x4Back.data());
        ROX_EXPECT_TRUE(rgb4x4Back[0] > 150);
    }

    // 3) bitmapRgbToBgr with alpha == 255 (triggers signed data[3] << 24 UB if unfixed)
    {
        alignas(4) uint8_t rgbaInPlace[8] = {10, 20, 30, 255, 40, 50, 60, 128};
        RoxRender::bitmapRgbToBgr(rgbaInPlace, 2, 1, 4);
        ROX_EXPECT_EQ(rgbaInPlace[0], static_cast<uint8_t>(30));
        ROX_EXPECT_EQ(rgbaInPlace[1], static_cast<uint8_t>(20));
        ROX_EXPECT_EQ(rgbaInPlace[2], static_cast<uint8_t>(10));
        ROX_EXPECT_EQ(rgbaInPlace[3], static_cast<uint8_t>(255));
        ROX_EXPECT_EQ(rgbaInPlace[4], static_cast<uint8_t>(60));
        ROX_EXPECT_EQ(rgbaInPlace[7], static_cast<uint8_t>(128));

        // Unaligned +1 offset out-of-place
        uint8_t srcRaw[9] = {0, 11, 22, 33, 255, 44, 55, 66, 200};
        uint8_t dstRaw[9] = {};
        RoxRender::bitmapRgbToBgr(srcRaw + 1, 2, 1, 4, dstRaw + 1);
        ROX_EXPECT_EQ(dstRaw[1], static_cast<uint8_t>(33));
        ROX_EXPECT_EQ(dstRaw[2], static_cast<uint8_t>(22));
        ROX_EXPECT_EQ(dstRaw[3], static_cast<uint8_t>(11));
        ROX_EXPECT_EQ(dstRaw[4], static_cast<uint8_t>(255));
        ROX_EXPECT_EQ(dstRaw[5], static_cast<uint8_t>(66));
        ROX_EXPECT_EQ(dstRaw[8], static_cast<uint8_t>(200));
    }

    // 4) Unaligned (+1 offset) bitmapDownsample2x, bitmapArgbToRgba, bitmapArgbToBgra
    {
        std::vector<uint8_t> dsBuf(1 + 2 * 2 * 4, 0);
        for (int p = 0; p < 4; ++p)
        {
            dsBuf[1 + p * 4 + 0] = 100;
            dsBuf[1 + p * 4 + 1] = 150;
            dsBuf[1 + p * 4 + 2] = 200;
            dsBuf[1 + p * 4 + 3] = 250;
        }
        std::vector<uint8_t> dsOut(1 + 4, 0);
        RoxRender::bitmapDownsample2x(dsBuf.data() + 1, 2, 2, 4, dsOut.data() + 1);
        ROX_EXPECT_EQ(dsOut[1], static_cast<uint8_t>(100));
        ROX_EXPECT_EQ(dsOut[2], static_cast<uint8_t>(150));
        ROX_EXPECT_EQ(dsOut[3], static_cast<uint8_t>(200));
        ROX_EXPECT_EQ(dsOut[4], static_cast<uint8_t>(250));

        RoxRender::bitmapDownsample2x(dsBuf.data() + 1, 2, 2, 4);
        ROX_EXPECT_EQ(dsBuf[1], static_cast<uint8_t>(100));
        ROX_EXPECT_EQ(dsBuf[4], static_cast<uint8_t>(250));

        uint8_t argb1[5] = {0, 0xAA, 0x11, 0x22, 0x33};
        RoxRender::bitmapArgbToRgba(argb1 + 1, 1, 1);
        ROX_EXPECT_EQ(argb1[1], static_cast<uint8_t>(0x11));
        ROX_EXPECT_EQ(argb1[2], static_cast<uint8_t>(0x22));
        ROX_EXPECT_EQ(argb1[3], static_cast<uint8_t>(0x33));
        ROX_EXPECT_EQ(argb1[4], static_cast<uint8_t>(0xAA));

        uint8_t argb2[5] = {0, 0xAA, 0x11, 0x22, 0x33};
        RoxRender::bitmapArgbToBgra(argb2 + 1, 1, 1);
        ROX_EXPECT_EQ(argb2[1], static_cast<uint8_t>(0x33));
        ROX_EXPECT_EQ(argb2[2], static_cast<uint8_t>(0x22));
        ROX_EXPECT_EQ(argb2[3], static_cast<uint8_t>(0x11));
        ROX_EXPECT_EQ(argb2[4], static_cast<uint8_t>(0xAA));
    }
}

// M-13 (RoxRender/RoxTexture.h): m_format initialized in default constructor
ROX_TEST(M13_RoxRenderTexture_DefaultCtorFormatInit)
{
    alignas(RoxRender::RoxTexture) unsigned char mem[sizeof(RoxRender::RoxTexture)];
    std::memset(mem, 0xAA, sizeof(mem));
    auto* tex = new (mem) RoxRender::RoxTexture();
    ROX_EXPECT_EQ(tex->getColorFormat(), RoxRender::RoxTexture::COLOR_RGBA);
    tex->~RoxTexture();
}

// L-04: RoxTags offsets > 65,535 bytes must not truncate
ROX_TEST(L04_RoxTags_Over64KBOffsets)
{
    RoxScene::RoxTags tags;
    constexpr int kCount = 750;
    for (int i = 0; i < kCount; ++i)
    {
        const std::string tag = "tag_" + std::to_string(i) + "_" + std::string(96, static_cast<char>('a' + (i % 26)));
        tags.add(tag.c_str());
    }

    ROX_EXPECT_EQ(tags.getCount(), kCount);
    const std::string firstExpected = "tag_0_" + std::string(96, 'a');
    const std::string lateExpected = "tag_700_" + std::string(96, static_cast<char>('a' + (700 % 26)));
    const std::string lastExpected = "tag_749_" + std::string(96, static_cast<char>('a' + (749 % 26)));

    ROX_EXPECT_EQ(std::string(tags.get(0)), firstExpected);
    ROX_EXPECT_EQ(std::string(tags.get(700)), lateExpected);
    ROX_EXPECT_EQ(std::string(tags.get(749)), lastExpected);
    ROX_EXPECT_TRUE(tags.has(lateExpected.c_str()));
    ROX_EXPECT_TRUE(tags.has(lastExpected.c_str()));

    // CSV constructor > 65,535 bytes
    std::string csv;
    for (int i = 0; i < kCount; ++i)
    {
        if (i > 0)
        {
            csv.push_back(',');
        }
        csv += "csv_" + std::to_string(i) + "_" + std::string(96, static_cast<char>('a' + (i % 26)));
    }
    RoxScene::RoxTags csvTags(csv.c_str(), ',');
    ROX_EXPECT_EQ(csvTags.getCount(), kCount);
    const std::string csvLast = "csv_749_" + std::string(96, static_cast<char>('a' + (749 % 26)));
    ROX_EXPECT_EQ(std::string(csvTags.get(749)), csvLast);
    ROX_EXPECT_TRUE(csvTags.has(csvLast.c_str()));
}

int main()
{
    return ROX_RUN_ALL_TESTS();
}
