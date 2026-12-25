#include "rox_test_framework.h"

#include "RoxFormats/RoxDirectDrawSurface.h"
#include "RoxFormats/RoxKhronosTexture.h"
#include "RoxFormats/RoxStringConvert.h"
#include "RoxFormats/RoxTextParser.h"
#include "RoxFormats/RoxTruevisionGraphicsAdapter.h"
#include "RoxLogger/RoxLogger.h"
#include "RoxLogger/RoxOutputStream.h"
#include "RoxLogger/RoxPlainFileLog.h"
#include "RoxSystem/RoxSystem.h"

#include <atomic>
#include <cfloat>
#include <cstdio>
#include <cstring>
#include <new>
#include <string>
#include <thread>
#include <vector>

#ifndef _WIN32
#include <unistd.h>
#endif

namespace
{

class StringStream final : public RoxLogger::RoxOutputStreamBase
{
public:
    std::string data;
    bool reenterOnce = false;

protected:
    void output(const char* str) override
    {
        if (reenterOnce)
        {
            reenterOnce = false;
            *this << 999;
        }
        if (str != nullptr)
        {
            data += str;
        }
    }
};

struct LoggerRestoreGuard final : public RoxLogger::RoxLoggerBase
{
    RoxLogger::RoxLoggerBase* previous = nullptr;
    std::string captured;

    LoggerRestoreGuard() : previous(&RoxLogger::log())
    {
        RoxLogger::setLogger(this);
    }

    ~LoggerRestoreGuard()
    {
        RoxLogger::setLogger(previous);
    }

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

// Registered FIRST so all 8 threads truly race on the first lazy init of getAppPath()/getUserPath().
// H-22: RoxSystem::getAppPath / getUserPath thread-safe initialization
ROX_TEST(H22_RoxSystem_ConcurrentFirstInit)
{
    constexpr int kThreads = 8;
    std::atomic<int> ready{0};
    std::vector<const char*> appPtrs(kThreads, nullptr);
    std::vector<const char*> userPtrs(kThreads, nullptr);
    std::vector<std::string> appStrings(kThreads);
    std::vector<std::string> userStrings(kThreads);

    std::vector<std::thread> threads;
    threads.reserve(kThreads);
    for (int i = 0; i < kThreads; ++i)
    {
        threads.emplace_back([i, &ready, &appPtrs, &userPtrs, &appStrings, &userStrings]() {
            ready.fetch_add(1, std::memory_order_acq_rel);
            while (ready.load(std::memory_order_acquire) < kThreads)
            {
            }

            const char* app = RoxSystem::getAppPath();
            const char* user = RoxSystem::getUserPath();
            appPtrs[i] = app;
            userPtrs[i] = user;
            appStrings[i] = app ? app : "";
            userStrings[i] = user ? user : "";
        });
    }

    for (std::thread& t : threads)
    {
        t.join();
    }

    ROX_EXPECT_TRUE(appPtrs[0] != nullptr);
    ROX_EXPECT_FALSE(appStrings[0].empty());
    for (int i = 1; i < kThreads; ++i)
    {
        ROX_EXPECT_EQ(appPtrs[i], appPtrs[0]);
        ROX_EXPECT_EQ(appStrings[i], appStrings[0]);
        ROX_EXPECT_EQ(userPtrs[i], userPtrs[0]);
        ROX_EXPECT_EQ(userStrings[i], userStrings[0]);
    }
}

// H-23: RoxOutputStreamBase stack-local formatting & concurrency + reentrancy
ROX_TEST(H23_RoxOutputStream_MultiThreadedAndReentrant)
{
    constexpr int kThreads = 8;
    constexpr int kIterations = 400;
    std::atomic<int> ready{0};
    std::atomic<int> failures{0};

    std::vector<std::thread> threads;
    threads.reserve(kThreads);
    for (int t = 0; t < kThreads; ++t)
    {
        threads.emplace_back([t, &ready, &failures]() {
            ready.fetch_add(1, std::memory_order_acq_rel);
            while (ready.load(std::memory_order_acquire) < kThreads)
            {
            }

            for (int iter = 0; iter < kIterations; ++iter)
            {
                StringStream stream;
                const int iVal = -(t * 1000 + iter);
                const unsigned int uVal = static_cast<unsigned int>(t * 1000 + iter);
                const short sVal = static_cast<short>(-100 - t);
                const unsigned short usVal = static_cast<unsigned short>(500U + t);
                const long lVal = static_cast<long>(iVal) * 10L;
                const unsigned long ulVal = static_cast<unsigned long>(uVal) * 10UL;
                const long long llVal = static_cast<long long>(iVal) * 100000LL;
                const unsigned long long ullVal = static_cast<unsigned long long>(uVal) * 100000ULL;
                const float fVal = 1.25f;
                const double dVal = (iter % 50 == 0) ? DBL_MAX : 2.5;

                stream << iVal << "|" << uVal << "|" << sVal << "|" << usVal << "|"
                       << lVal << "|" << ulVal << "|" << llVal << "|" << ullVal << "|"
                       << fVal << "|" << dVal << "|" << static_cast<const char*>(nullptr) << "|"
                       << std::string("end");

                char expectedDbl[512];
                std::snprintf(expectedDbl, sizeof(expectedDbl), "%f", dVal);
                const std::string expected =
                    std::to_string(iVal) + "|" + std::to_string(uVal) + "|" +
                    std::to_string(sVal) + "|" + std::to_string(usVal) + "|" +
                    std::to_string(lVal) + "|" + std::to_string(ulVal) + "|" +
                    std::to_string(llVal) + "|" + std::to_string(ullVal) + "|1.250000|" +
                    std::string(expectedDbl) + "|NULL|end";

                if (stream.data != expected)
                {
                    failures.fetch_add(1, std::memory_order_relaxed);
                    return;
                }
            }
        });
    }

    for (std::thread& t : threads)
    {
        t.join();
    }

    ROX_EXPECT_EQ(failures.load(), 0);

    // Reentrant output() invocation must not overwrite caller's formatting buffer
    StringStream reentrant;
    reentrant.reenterOnce = true;
    reentrant << 12345;
    ROX_EXPECT_EQ(reentrant.data, std::string("99912345"));
}

// H-11: RTextParser =value underflow, non-NUL exact buffer OOB read, and state reset across reuses
ROX_TEST(H11_RoxTextParser_MalformedAndReuse)
{
    RoxFormats::RTextParser parser;

    // 1) Subsection line starting with '=' (eq == 0) and single quote '"'
    const char eqInput[] = "@section sec\n=val_only\n\"\"=quoted_val\n\"\n";
    ROX_EXPECT_TRUE(parser.loadFromData(eqInput));
    ROX_EXPECT_EQ(parser.getSectionsCount(), 1);
    ROX_EXPECT_EQ(parser.getSubsectionsCount(0), 3);
    ROX_EXPECT_TRUE(parser.getSubsectionType(0, 0) != nullptr);
    ROX_EXPECT_EQ(std::string(parser.getSubsectionType(0, 0)), std::string(""));
    ROX_EXPECT_EQ(std::string(parser.getSubsectionValue(0, 0)), std::string("val_only"));
    ROX_EXPECT_TRUE(parser.getSubsectionType(0, 1) != nullptr);
    ROX_EXPECT_EQ(std::string(parser.getSubsectionType(0, 1)), std::string(""));
    ROX_EXPECT_EQ(std::string(parser.getSubsectionValue(0, 1)), std::string("quoted_val"));
    ROX_EXPECT_TRUE(parser.getSubsectionType(0, 2) != nullptr);
    ROX_EXPECT_EQ(std::string(parser.getSubsectionType(0, 2)), std::string("\""));

    // 2) Exact non-NUL-terminated buffer: ASan detects any 1-byte over-read past data() + size()
    const std::string raw = "@sec alpha\nkey = 42\n";
    std::vector<char> nonNulBuf(raw.begin(), raw.end());
    ROX_EXPECT_TRUE(parser.loadFromData(nonNulBuf.data(), nonNulBuf.size()));

    // 3) Stale state from previous parse MUST be cleared
    ROX_EXPECT_EQ(parser.getSectionsCount(), 1);
    ROX_EXPECT_EQ(std::string(parser.getSectionType(0)), std::string("@sec"));
    ROX_EXPECT_EQ(std::string(parser.getSectionName(0, 0)), std::string("alpha"));
    ROX_EXPECT_EQ(parser.getSubsectionsCount(0), 1);
    ROX_EXPECT_EQ(parser.getSubsectionValueInt(0, 0), 42);

    // 4) Reloading empty string or nullptr clears prior sections
    ROX_EXPECT_TRUE(parser.loadFromData(""));
    ROX_EXPECT_EQ(parser.getSectionsCount(), 0);
    ROX_EXPECT_TRUE(parser.loadFromData(eqInput));
    ROX_EXPECT_EQ(parser.getSectionsCount(), 1);
    ROX_EXPECT_FALSE(parser.loadFromData(nullptr));
    ROX_EXPECT_EQ(parser.getSectionsCount(), 0);
}

// M-13 (formats): enum members initialized in default constructors
ROX_TEST(M13_FormatHeaders_DefaultCtorEnumInit)
{
    alignas(RoxFormats::DirectDrawSurface) unsigned char ddsMem[sizeof(RoxFormats::DirectDrawSurface)];
    std::memset(ddsMem, 0xAA, sizeof(ddsMem));
    auto* dds = new (ddsMem) RoxFormats::DirectDrawSurface();
    ROX_EXPECT_EQ(dds->type, RoxFormats::DirectDrawSurface::TEXTURE_2D);
    ROX_EXPECT_EQ(dds->pixel_format, RoxFormats::DirectDrawSurface::RGBA);
    dds->~DirectDrawSurface();

    alignas(RoxFormats::KhronosTexture) unsigned char ktxMem[sizeof(RoxFormats::KhronosTexture)];
    std::memset(ktxMem, 0xAA, sizeof(ktxMem));
    auto* ktx = new (ktxMem) RoxFormats::KhronosTexture();
    ROX_EXPECT_EQ(ktx->pf, RoxFormats::KhronosTexture::RGB);
    ktx->~KhronosTexture();

    alignas(RoxFormats::TGA) unsigned char tgaMem[sizeof(RoxFormats::TGA)];
    std::memset(tgaMem, 0xAA, sizeof(tgaMem));
    auto* tga = new (tgaMem) RoxFormats::TGA();
    ROX_EXPECT_EQ(tga->channels, RoxFormats::TGA::GREYSCALE);
    tga->~TGA();
}

// M-14: RoxLogger::log null fmt guard and RoxPlainFileLog::open null/empty guard
ROX_TEST(M14_RoxLogger_NullAndFileLogGuards)
{
    {
        LoggerRestoreGuard guard;
        RoxLogger::log(nullptr);
        ROX_EXPECT_TRUE(guard.captured.empty());
        RoxLogger::log("ok:%d:%s", 7, "yes");
        ROX_EXPECT_EQ(guard.captured, std::string("ok:7:yes"));
    }

    RoxLogger::RoxPlainFileLog fileLog;
    ROX_EXPECT_FALSE(fileLog.open(nullptr));
    ROX_EXPECT_FALSE(fileLog.open(""));

#ifndef _WIN32
    const std::string logPath = "/tmp/rox_track_a3_log_" + std::to_string(static_cast<long>(getpid())) + ".txt";
#else
    const std::string logPath = "rox_track_a3_log.txt";
#endif
    ROX_EXPECT_TRUE(fileLog.open(logPath.c_str(), true));
    fileLog << "hello-log";
    fileLog.close();

    FILE* f = std::fopen(logPath.c_str(), "rb");
    ROX_EXPECT_TRUE(f != nullptr);
    if (f)
    {
        char buf[32]{};
        const std::size_t n = std::fread(buf, 1, sizeof(buf) - 1, f);
        std::fclose(f);
        ROX_EXPECT_EQ(std::string(buf, n), std::string("hello-log"));
    }
    std::remove(logPath.c_str());
}

// M-15 (formats): unsigned char cast before std::tolower in RoxStringConvert.cpp
ROX_TEST(M15_RoxStringConvert_HighBitNonAsciiBytes)
{
    const char highBitStr[] = {'\xFF', '\x80', '\xC3', '\xA9', 'B', 'L', 'E', 'N', 'D', '\0'};
    ROX_EXPECT_EQ(RoxFormats::blendModeFromString(highBitStr), RoxRender::Blend::ONE);

    RoxRender::CullFace::ORDER order = RoxRender::CullFace::CCW;
    ROX_EXPECT_FALSE(RoxFormats::cullFaceFromString(highBitStr, order));
    ROX_EXPECT_TRUE(RoxFormats::cullFaceFromString("  CW ", order));
    ROX_EXPECT_EQ(order, RoxRender::CullFace::CW);
    ROX_EXPECT_TRUE(RoxFormats::cullFaceFromString("  CCW ", order));
    ROX_EXPECT_EQ(order, RoxRender::CullFace::CCW);
}

ROX_TEST(RoxStringConvert_BlendModesCaseInsensitive)
{
    RoxRender::Blend::MODE src = RoxRender::Blend::ZERO;
    RoxRender::Blend::MODE dst = RoxRender::Blend::ZERO;

    ROX_EXPECT_TRUE(RoxFormats::blendModeFromString("src_alpha:inv_src_alpha", src, dst));
    ROX_EXPECT_EQ(src, RoxRender::Blend::SRC_ALPHA);
    ROX_EXPECT_EQ(dst, RoxRender::Blend::INV_SRC_ALPHA);

    ROX_EXPECT_TRUE(RoxFormats::blendModeFromString("SRC_ALPHA:INV_SRC_ALPHA", src, dst));
    ROX_EXPECT_EQ(src, RoxRender::Blend::SRC_ALPHA);
    ROX_EXPECT_EQ(dst, RoxRender::Blend::INV_SRC_ALPHA);

    ROX_EXPECT_TRUE(RoxFormats::blendModeFromString("zero:one", src, dst));
    ROX_EXPECT_EQ(src, RoxRender::Blend::ZERO);
    ROX_EXPECT_EQ(dst, RoxRender::Blend::ONE);

    ROX_EXPECT_TRUE(RoxFormats::blendModeFromString("dst_color:inv_dst_color", src, dst));
    ROX_EXPECT_EQ(src, RoxRender::Blend::DST_COLOR);
    ROX_EXPECT_EQ(dst, RoxRender::Blend::INV_DST_COLOR);

    ROX_EXPECT_EQ(RoxFormats::blendModeFromString("  Src_Color "), RoxRender::Blend::SRC_COLOR);
    ROX_EXPECT_EQ(RoxFormats::blendModeFromString("dst_alpha"), RoxRender::Blend::DST_ALPHA);
    ROX_EXPECT_EQ(RoxFormats::blendModeFromString("inv_dst_alpha"), RoxRender::Blend::INV_DST_ALPHA);
}

int main()
{
    return ROX_RUN_ALL_TESTS();
}
