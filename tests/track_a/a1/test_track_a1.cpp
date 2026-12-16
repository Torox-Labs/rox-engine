#include "rox_test_framework.h"

#include "RoxLogger/RoxLogger.h"
#include "RoxMemory/RoxIndexedMap.h"
#include "RoxMemory/RoxLru.h"
#include "RoxMemory/RoxMemoryReader.h"
#include "RoxMemory/RoxMemoryWriter.h"
#include "RoxMemory/RoxTagList.h"
#include "RoxMemory/RoxTileMap.h"
#include "RoxMemory/RoxTmpBuffers.h"

#include <array>
#include <atomic>
#include <climits>
#include <cstdint>
#include <cstring>
#include <limits>
#include <string>
#include <thread>
#include <vector>

namespace
{

struct CaptureLoggerGuard final : public RoxLogger::RoxLoggerBase
{
    RoxLogger::RoxLoggerBase* previous = nullptr;
    std::string captured;

    CaptureLoggerGuard() : previous(&RoxLogger::log())
    {
        RoxLogger::setLogger(this);
    }

    ~CaptureLoggerGuard()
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

class TestLru final : public RoxMemory::RoxLru<int, 2>
{
public:
    int accessCalls = 0;
    int freeCalls = 0;
    int freeSum = 0;

protected:
    bool onAccess(const char*, int& value) override
    {
        ++accessCalls;
        value = accessCalls * 10;
        return true;
    }

    bool onFree(const char*, int& value) override
    {
        ++freeCalls;
        freeSum += value;
        return true;
    }
};

class ZeroLru final : public RoxMemory::RoxLru<int, 0>
{
protected:
    bool onAccess(const char*, int&) override { return true; }
    bool onFree(const char*, int&) override { return true; }
};

RoxMemory::RoxTmpBufferRef makeFilledTmpBuffer(const std::vector<unsigned char>& bytes)
{
    RoxMemory::RoxTmpBufferRef ref(bytes.size());
    if (!bytes.empty())
    {
        ref.copyFrom(bytes.data(), bytes.size());
    }
    return ref;
}

} // namespace

// C-01: RoxTagList::get missing return and remove() corrupting tag indices
ROX_TEST(C01_RoxTagList_BoundsAndReindex)
{
    RoxMemory::RoxTagList<int> list;
    const RoxMemory::RoxTagList<int>& clist = list;

    // OOB get on empty list (both const and non-const) and missing tag lookup
    ROX_EXPECT_EQ(list.get(-1), 0);
    ROX_EXPECT_EQ(clist.get(-1), 0);
    ROX_EXPECT_EQ(list.get(100), 0);
    ROX_EXPECT_EQ(clist.get(100), 0);
    ROX_EXPECT_EQ(list.get("missing", 0), 0);
    ROX_EXPECT_EQ(clist.get("missing", 0), 0);

    const char* tags0[] = {"alpha", "all", "dup", "dup"};
    list.add(tags0, 4) = 100; // idx 0
    const char* tags1[] = {"beta", "all"};
    list.add(tags1, 2) = 200; // idx 1
    const char* tags2[] = {"alpha", "gamma", "all"};
    list.add(tags2, 3) = 300; // idx 2
    const char* tags3[] = {"gamma", "all"};
    list.add(tags3, 2) = 400; // idx 3

    // Remove idx 0: old idx 1->0, 2->1, 3->2; all occurrences of "dup" removed
    list.remove(0);
    ROX_EXPECT_EQ(list.getCount(), 3);
    ROX_EXPECT_EQ(list.getCount("dup"), 0);
    ROX_EXPECT_EQ(list.getCount("alpha"), 1);
    ROX_EXPECT_EQ(list.get("alpha", 0), 300);
    ROX_EXPECT_EQ(list.get("beta", 0), 200);
    ROX_EXPECT_EQ(list.get("gamma", 0), 300);
    ROX_EXPECT_EQ(list.get("gamma", 1), 400);
    ROX_EXPECT_EQ(list.getCount("all"), 3);
    ROX_EXPECT_EQ(clist.get("all", 0), 200);
    ROX_EXPECT_EQ(clist.get("all", 1), 300);
    ROX_EXPECT_EQ(clist.get("all", 2), 400);

    // Remove middle element (idx 1, value 300): old idx 2 (400) -> idx 1
    list.remove(1);
    ROX_EXPECT_EQ(list.getCount(), 2);
    ROX_EXPECT_EQ(list.getCount("alpha"), 0);
    ROX_EXPECT_EQ(list.getCount("gamma"), 1);
    ROX_EXPECT_EQ(list.get("gamma", 0), 400);
    ROX_EXPECT_EQ(list.get("all", 0), 200);
    ROX_EXPECT_EQ(list.get("all", 1), 400);

    // Removing out-of-range indices is a safe no-op
    list.remove(-1);
    list.remove(2);
    ROX_EXPECT_EQ(list.getCount(), 2);
}

// C-08: RoxTmpBuffers bounds, ownership, alloc logging without deadlock, and concurrency
ROX_TEST(C08_RoxTmpBuffers_OwnershipAndBounds)
{
    RoxMemory::TmpBuffers::forceFree();

    // Wraparound & null pointer guards in copyFrom / copyTo
    RoxMemory::RoxTmpBufferRef buf(32);
    ROX_EXPECT_EQ(buf.getSize(), static_cast<std::size_t>(32U));
    std::array<unsigned char, 32> src{};
    for (std::size_t i = 0; i < src.size(); ++i)
    {
        src[i] = static_cast<unsigned char>(i + 1U);
    }

    ROX_EXPECT_FALSE(buf.copyFrom(src.data(), std::numeric_limits<std::size_t>::max(), 16));
    ROX_EXPECT_FALSE(buf.copyFrom(src.data(), 16, std::numeric_limits<std::size_t>::max() - 4));
    ROX_EXPECT_FALSE(buf.copyFrom(nullptr, 4, 0));
    ROX_EXPECT_TRUE(buf.copyFrom(nullptr, 0, 0));
    ROX_EXPECT_TRUE(buf.copyFrom(src.data(), 32, 0));

    std::array<unsigned char, 32> dst{};
    ROX_EXPECT_FALSE(buf.copyTo(dst.data(), std::numeric_limits<std::size_t>::max(), 16));
    ROX_EXPECT_FALSE(buf.copyTo(nullptr, 4, 0));
    ROX_EXPECT_TRUE(buf.copyTo(nullptr, 0, 0));
    ROX_EXPECT_TRUE(buf.copyTo(dst.data(), 32, 0));
    ROX_EXPECT_EQ(std::memcmp(src.data(), dst.data(), 32), 0);

    // Value return + copy/move/self-assignment refcount semantics
    const std::vector<unsigned char> payload = {10, 20, 30, 40, 50, 60};
    RoxMemory::RoxTmpBufferRef returned = makeFilledTmpBuffer(payload);
    ROX_EXPECT_EQ(returned.getSize(), payload.size());

    RoxMemory::RoxTmpBufferRef copied(returned);
    // Self-assignment must not release buffer
    RoxMemory::RoxTmpBufferRef* alias = &copied;
    copied = *alias;
    ROX_EXPECT_EQ(copied.getSize(), payload.size());

    // Lvalue ref passed to RoxTmpBufferScoped keeps underlying buffer alive even after original ref frees
    {
        RoxMemory::RoxTmpBufferScoped scopedFromLvalue(copied);
        returned.free();
        copied.free();
        std::array<unsigned char, 6> check{};
        ROX_EXPECT_EQ(scopedFromLvalue.getSize(), payload.size());
        ROX_EXPECT_TRUE(scopedFromLvalue.copyTo(check.data(), check.size(), 0));
        ROX_EXPECT_EQ(std::memcmp(check.data(), payload.data(), payload.size()), 0);
    }

    // Rvalue ref passed to RoxTmpBufferScoped
    {
        RoxMemory::RoxTmpBufferScoped scopedFromRvalue(makeFilledTmpBuffer(payload));
        std::array<unsigned char, 6> check{};
        ROX_EXPECT_EQ(scopedFromRvalue.getSize(), payload.size());
        ROX_EXPECT_TRUE(scopedFromRvalue.copyTo(check.data(), check.size(), 0));
        ROX_EXPECT_EQ(std::memcmp(check.data(), payload.data(), payload.size()), 0);
    }

    // enableAllocLog(true) must not self-deadlock inside allocate()
    {
        CaptureLoggerGuard loggerGuard;
        RoxMemory::TmpBuffers::forceFree();
        RoxMemory::TmpBuffers::enableAllocLog(true);
        {
            RoxMemory::RoxTmpBufferScoped logged(4096);
            ROX_EXPECT_EQ(logged.getSize(), static_cast<std::size_t>(4096U));
        }
        RoxMemory::TmpBuffers::enableAllocLog(false);
        ROX_EXPECT_FALSE(loggerGuard.captured.empty());
    }

    RoxMemory::TmpBuffers::forceFree();
}

ROX_TEST(C08_RoxTmpBuffers_MultiThreadedStress)
{
    RoxMemory::TmpBuffers::forceFree();

    constexpr int kThreads = 8;
    constexpr int kIterations = 250;
    std::atomic<int> readyCount{0};
    std::atomic<int> failures{0};

    std::vector<std::thread> threads;
    threads.reserve(kThreads);
    for (int t = 0; t < kThreads; ++t)
    {
        threads.emplace_back([t, &readyCount, &failures]() {
            readyCount.fetch_add(1, std::memory_order_acq_rel);
            while (readyCount.load(std::memory_order_acquire) < kThreads)
            {
            }

            for (int iter = 0; iter < kIterations; ++iter)
            {
                const std::size_t size = 64U + static_cast<std::size_t>((t * 37 + iter * 13) % 1024);
                const unsigned char marker = static_cast<unsigned char>((t * 17 + iter) & 0xFF);

                RoxMemory::RoxTmpBufferScoped scoped(size);
                if (scoped.getSize() != size || scoped.getData() == nullptr)
                {
                    failures.fetch_add(1, std::memory_order_relaxed);
                    return;
                }

                std::vector<unsigned char> in(size, marker);
                std::vector<unsigned char> out(size, 0);
                if (!scoped.copyFrom(in.data(), size, 0) || !scoped.copyTo(out.data(), size, 0))
                {
                    failures.fetch_add(1, std::memory_order_relaxed);
                    return;
                }

                if (std::memcmp(in.data(), out.data(), size) != 0)
                {
                    failures.fetch_add(1, std::memory_order_relaxed);
                    return;
                }

                if ((iter % 25) == 0)
                {
                    (void)RoxMemory::TmpBuffers::getTotalSize();
                    RoxMemory::TmpBuffers::forceFree();
                }
            }
        });
    }

    for (std::thread& th : threads)
    {
        th.join();
    }

    ROX_EXPECT_EQ(failures.load(), 0);
    RoxMemory::TmpBuffers::forceFree();
    ROX_EXPECT_EQ(RoxMemory::TmpBuffers::getTotalSize(), static_cast<std::size_t>(0U));
}

// H-15: RoxIndexedMap self-assignment and invalidObject header fix
ROX_TEST(H15_RoxIndexedMap_SelfAssignAndLookup)
{
    RoxMemory::RoxIndexedMap<int> map;
    map.insert("one", 10);
    map.insert("two", 20);
    map.insert("three", 30);

    RoxMemory::RoxIndexedMap<int>* alias = &map;
    map = *alias;

    ROX_EXPECT_EQ(map.getSize(), 3);
    ROX_EXPECT_EQ(map.getByIdx(0), 10);
    ROX_EXPECT_EQ(map.getByIdx(1), 20);
    ROX_EXPECT_EQ(map.getByIdx(2), 30);
    ROX_EXPECT_EQ(map.getByKey("one"), 10);
    ROX_EXPECT_EQ(map.getByKey("two"), 20);
    ROX_EXPECT_EQ(map.getByKey("three"), 30);
    ROX_EXPECT_EQ(map.getKeyForIdx(1), std::string("two"));

    // OOB lookups
    const RoxMemory::RoxIndexedMap<int>& cmap = map;
    ROX_EXPECT_EQ(map.getByIdx(99), 0);
    ROX_EXPECT_EQ(cmap.getByIdx(99), 0);
    ROX_EXPECT_EQ(map.getByKey("nope"), 0);
    ROX_EXPECT_EQ(cmap.getKeyForIdx(99), std::string());

    // Normal copy/assignment
    RoxMemory::RoxIndexedMap<int> copy(map);
    ROX_EXPECT_TRUE(copy.eraseByKey("two"));
    ROX_EXPECT_EQ(copy.getSize(), 2);
    ROX_EXPECT_EQ(copy.getByIdx(1), 30);
    ROX_EXPECT_EQ(map.getSize(), 3);
}

// H-16: RoxMemoryWriter size-counting seek underflow & empty/oversized writeString
ROX_TEST(H16_RoxMemoryWriter_SizeCountingAndStrings)
{
    // Size-counting mode with seek past current m_size
    RoxMemory::RoxMemoryWriter sizer(nullptr, 0);
    ROX_EXPECT_TRUE(sizer.seek(100));
    ROX_EXPECT_TRUE(sizer.writeInt(12345));
    ROX_EXPECT_EQ(sizer.getOffset(), static_cast<std::size_t>(104U));
    ROX_EXPECT_EQ(sizer.getSize(), static_cast<std::size_t>(104U));

    // Overflow guard near SIZE_MAX
    const int val = 7;
    ROX_EXPECT_TRUE(sizer.seek(std::numeric_limits<std::size_t>::max() - 2U));
    ROX_EXPECT_FALSE(sizer.write(&val, sizeof(val)));

    // Empty string and oversized string in size-counting mode
    RoxMemory::RoxMemoryWriter strSizer(nullptr, 0);
    ROX_EXPECT_TRUE(strSizer.writeString(""));
    ROX_EXPECT_EQ(strSizer.getSize(), static_cast<std::size_t>(2U));

    const std::string maxStr(65535U, 'a');
    ROX_EXPECT_TRUE(strSizer.writeString(maxStr));
    ROX_EXPECT_EQ(strSizer.getSize(), static_cast<std::size_t>(2U + 2U + 65535U));

    const std::string tooLong(65536U, 'b');
    ROX_EXPECT_FALSE(strSizer.writeString(tooLong));
    ROX_EXPECT_EQ(strSizer.getSize(), static_cast<std::size_t>(2U + 2U + 65535U));

    // Fixed buffer roundtrip with RoxMemoryReader
    std::array<unsigned char, 16> raw{};
    RoxMemory::RoxMemoryWriter writer(raw.data(), raw.size());
    ROX_EXPECT_TRUE(writer.writeString(""));
    ROX_EXPECT_TRUE(writer.writeString("ok"));
    // Buffer only has 16 bytes; offset is 6 -> writing 11-char string (needs 2+11=13) must fail without mutating offset
    const std::size_t prevOffset = writer.getOffset();
    ROX_EXPECT_FALSE(writer.writeString("01234567890"));
    ROX_EXPECT_EQ(writer.getOffset(), prevOffset);

    RoxMemory::RoxMemoryReader reader(raw.data(), writer.getOffset());
    ROX_EXPECT_EQ(reader.readString(), std::string(""));
    ROX_EXPECT_EQ(reader.readString(), std::string("ok"));
    ROX_EXPECT_EQ(reader.getRemained(), static_cast<std::size_t>(0U));
}

// M-11: RoxTileMap negative dimensions, overflow guards, and valid operations
ROX_TEST(M11_RoxTileMap_NegativeAndOverflowGuards)
{
    RoxMemory::RoxTileMap<int, -1> tileMap;
    const int initial[4] = {1, 2, 3, 4};
    tileMap.set(0, 0, 2, 2, initial);
    ROX_EXPECT_EQ(tileMap.getW(), 2);
    ROX_EXPECT_EQ(tileMap.getH(), 2);
    ROX_EXPECT_EQ(tileMap.get(1, 1), 4);

    // Invalid negative & overflow inputs must be rejected without clobbering existing map
    tileMap.resize(0, 0, -5, 4);
    tileMap.resize(0, 0, 4, -5);
    tileMap.resize(0, 0, INT_MAX, INT_MAX);
    tileMap.set(0, 0, -2, 2, initial);
    tileMap.set(0, 0, INT_MAX, INT_MAX, initial);
    ROX_EXPECT_EQ(tileMap.getW(), 2);
    ROX_EXPECT_EQ(tileMap.getH(), 2);
    ROX_EXPECT_EQ(tileMap.get(0, 0), 1);
    ROX_EXPECT_EQ(tileMap.get(1, 1), 4);

    // Dynamic expansion via set(val, x, y)
    tileMap.set(99, -1, 3);
    ROX_EXPECT_EQ(tileMap.get(-1, 3), 99);
    ROX_EXPECT_EQ(tileMap.get(1, 1), 4);
    ROX_EXPECT_EQ(tileMap.get(-1, 0), -1);
}

// L-02: RoxLru count == 0 safety & clear() calling onFree()
ROX_TEST(L02_RoxLru_ZeroCountAndClear)
{
    ZeroLru zero;
    ROX_EXPECT_EQ(zero.access("a"), 0);
    zero.clear();

    TestLru lru;
    ROX_EXPECT_EQ(lru.access("k1"), 10);
    ROX_EXPECT_EQ(lru.access("k2"), 20);
    // Evicts k1 (10) when k3 is inserted
    ROX_EXPECT_EQ(lru.access("k3"), 30);
    ROX_EXPECT_EQ(lru.freeCalls, 1);
    ROX_EXPECT_EQ(lru.freeSum, 10);

    // clear() invokes onFree() for k2 (20) and k3 (30)
    lru.clear();
    ROX_EXPECT_EQ(lru.freeCalls, 3);
    ROX_EXPECT_EQ(lru.freeSum, 60);
}

// L-03: RoxMemoryReader::test nullptr / zero-size guards
ROX_TEST(L03_RoxMemoryReader_NullAndZeroTest)
{
    const char data[] = {'A', 'B', 'C', 'D'};
    RoxMemory::RoxMemoryReader reader(data, sizeof(data));

    ROX_EXPECT_TRUE(reader.test(nullptr, 0));
    ROX_EXPECT_EQ(reader.getOffset(), static_cast<std::size_t>(0U));
    ROX_EXPECT_FALSE(reader.test(nullptr, 2));
    ROX_EXPECT_EQ(reader.getOffset(), static_cast<std::size_t>(0U));
    ROX_EXPECT_TRUE(reader.test("AB", 2));
    ROX_EXPECT_EQ(reader.getOffset(), static_cast<std::size_t>(2U));
    ROX_EXPECT_FALSE(reader.test("CD", 3));
    ROX_EXPECT_TRUE(reader.test("CD", 2));
    ROX_EXPECT_EQ(reader.getRemained(), static_cast<std::size_t>(0U));

    RoxMemory::RoxMemoryReader empty(nullptr, 0);
    ROX_EXPECT_TRUE(empty.test(nullptr, 0));
    ROX_EXPECT_FALSE(empty.test(nullptr, 1));
    ROX_EXPECT_FALSE(empty.test("A", 1));
}

int main()
{
    return ROX_RUN_ALL_TESTS();
}
