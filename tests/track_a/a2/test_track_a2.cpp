#include "rox_test_framework.h"

#include "RoxResources/RoxCompositeResourcesProvider.h"
#include "RoxResources/RoxFileResourcesProvider.h"
#include "RoxResources/RoxMemoryResourcesProvider.h"
#include "RoxResources/RoxSharedResources.h"

#include <array>
#include <atomic>
#include <cstdio>
#include <cstring>
#include <limits>
#include <string>
#include <thread>
#include <vector>

#ifndef _WIN32
#include <fcntl.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>
#else
#include <direct.h>
#include <process.h>
#endif

namespace
{

struct TempDirGuard final
{
    std::string path;
    std::vector<std::string> createdFiles;

    explicit TempDirGuard(const std::string& tag)
    {
#ifndef _WIN32
        path = "/tmp/rox_track_a2_" + tag + "_" + std::to_string(static_cast<long>(getpid()));
        mkdir(path.c_str(), 0700);
#else
        path = "rox_track_a2_" + tag + "_" + std::to_string(_getpid());
        _mkdir(path.c_str());
#endif
    }

    std::string filePath(const std::string& rel)
    {
        std::string full = path + "/" + rel;
        createdFiles.push_back(full);
        return full;
    }

    ~TempDirGuard()
    {
        for (const std::string& f : createdFiles)
        {
            std::remove(f.c_str());
        }
#ifndef _WIN32
        rmdir(path.c_str());
#else
        _rmdir(path.c_str());
#endif
    }
};

class TestSharedResources final : public RoxResources::RoxSharedResources<int, 4>
{
public:
    int fillCount = 0;
    int releaseCount = 0;

protected:
    bool fillResource(const char* name, int& res) override
    {
        if (!name)
        {
            return false;
        }
        ++fillCount;
        res = static_cast<int>(std::strlen(name));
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

// C-02: RoxMemoryResourcesProvider::Resource::readChunk copies out_size (not size) and guards wraparound
ROX_TEST(C02_RoxMemoryResourcesProvider_ReadChunkBoundsAndExactSize)
{
    RoxResources::RoxMemoryResourcesProvider provider;

    std::array<unsigned char, 64> payload{};
    for (std::size_t i = 0; i < payload.size(); ++i)
    {
        payload[i] = static_cast<unsigned char>(i + 10U);
    }
    ROX_EXPECT_TRUE(provider.add("blob.bin", payload.data(), payload.size()));

    RoxResources::IRoxResourceData* res = provider.access("blob.bin");
    ROX_EXPECT_TRUE(res != nullptr);
    if (!res)
    {
        return;
    }

    ROX_EXPECT_EQ(res->getSize(), static_cast<std::size_t>(64U));

    // Exact 8-byte buffer: copying full 64 bytes would immediately trigger ASan stack-buffer-overflow
    std::array<unsigned char, 8> slice{};
    ROX_EXPECT_TRUE(res->readChunk(slice.data(), slice.size(), 16));
    for (std::size_t i = 0; i < slice.size(); ++i)
    {
        ROX_EXPECT_EQ(slice[i], static_cast<unsigned char>(16U + i + 10U));
    }

    // Tail chunk
    std::array<unsigned char, 4> tail{};
    ROX_EXPECT_TRUE(res->readChunk(tail.data(), tail.size(), 60));
    ROX_EXPECT_EQ(tail[0], static_cast<unsigned char>(70U));
    ROX_EXPECT_EQ(tail[3], static_cast<unsigned char>(73U));

    // Integer wraparound & out-of-range checks
    ROX_EXPECT_FALSE(res->readChunk(slice.data(), std::numeric_limits<std::size_t>::max(), 16));
    ROX_EXPECT_FALSE(res->readChunk(slice.data(), 8, std::numeric_limits<std::size_t>::max() - 4U));
    ROX_EXPECT_FALSE(res->readChunk(slice.data(), 8, 60));
    ROX_EXPECT_FALSE(res->readChunk(slice.data(), 0, 65));
    ROX_EXPECT_TRUE(res->readChunk(slice.data(), 0, 10));
    ROX_EXPECT_FALSE(res->readChunk(nullptr, 4, 0));

    res->release();
}

// H-19: RoxMemoryResourcesProvider frees memory on remove()/destruction and handles null/zero-size safely
ROX_TEST(H19_RoxMemoryResourcesProvider_LeaksAndNullChecks)
{
    {
        RoxResources::RoxMemoryResourcesProvider provider;

        std::array<unsigned char, 1024> data{};
        std::memset(data.data(), 0x5A, data.size());

        // Repeated add/remove must not leak (verified by ASan LSan)
        for (int i = 0; i < 100; ++i)
        {
            const std::string name = "item_" + std::to_string(i);
            ROX_EXPECT_TRUE(provider.add(name.c_str(), data.data(), data.size()));
            ROX_EXPECT_TRUE(provider.remove(name.c_str()));
            ROX_EXPECT_FALSE(provider.has(name.c_str()));
        }

        // Null & invalid combinations
        ROX_EXPECT_FALSE(provider.add(nullptr, data.data(), 4));
        ROX_EXPECT_FALSE(provider.add("bad_null", nullptr, 16));
        ROX_EXPECT_FALSE(provider.remove(nullptr));
        ROX_EXPECT_FALSE(provider.remove("missing"));

        // Zero-size entry with null data pointer is safe
        ROX_EXPECT_TRUE(provider.add("empty", nullptr, 0));
        RoxResources::IRoxResourceData* emptyRes = provider.access("empty");
        ROX_EXPECT_TRUE(emptyRes != nullptr);
        if (emptyRes)
        {
            unsigned char dummy = 0;
            ROX_EXPECT_EQ(emptyRes->getSize(), static_cast<std::size_t>(0U));
            ROX_EXPECT_TRUE(emptyRes->readAll(&dummy));
            ROX_EXPECT_FALSE(emptyRes->readAll(nullptr));
            ROX_EXPECT_TRUE(emptyRes->readChunk(&dummy, 0, 0));
            emptyRes->release();
        }

        // Duplicate name rejected; active entries freed on ~RoxMemoryResourcesProvider()
        for (int i = 0; i < 20; ++i)
        {
            const std::string name = "keep_" + std::to_string(i);
            ROX_EXPECT_TRUE(provider.add(name.c_str(), data.data(), data.size()));
        }
        ROX_EXPECT_FALSE(provider.add("keep_0", data.data(), data.size()));
    }
}

// C-09: RoxFileReference global LRU mutex + FILE* lifetime protection under >64-file concurrent eviction
ROX_TEST(C09_RoxFileResourcesProvider_ConcurrentLruEviction)
{
    TempDirGuard tempDir("c09");

    constexpr int kNumFiles = 80; // Exceeds 64-entry RoxLru capacity to force continuous evictions
    std::vector<std::vector<unsigned char>> expected(kNumFiles);

    for (int i = 0; i < kNumFiles; ++i)
    {
        const std::size_t sz = 64U + static_cast<std::size_t>(i * 17);
        expected[i].resize(sz);
        for (std::size_t k = 0; k < sz; ++k)
        {
            expected[i][k] = static_cast<unsigned char>((i * 31U + k) & 0xFFU);
        }

        const std::string fullPath = tempDir.filePath("file_" + std::to_string(i) + ".bin");
        FILE* f = std::fopen(fullPath.c_str(), "wb");
        ROX_EXPECT_TRUE(f != nullptr);
        if (f)
        {
            const std::size_t written = std::fwrite(expected[i].data(), 1, sz, f);
            std::fclose(f);
            ROX_EXPECT_EQ(written, sz);
        }
    }

    RoxResources::RoxFileResourcesProvider provider;
    ROX_EXPECT_TRUE(provider.setFolder(tempDir.path.c_str()));

    constexpr int kThreads = 8;
    constexpr int kIterations = 240;
    std::atomic<int> ready{0};
    std::atomic<int> failures{0};

    std::vector<std::thread> workers;
    workers.reserve(kThreads);
    for (int t = 0; t < kThreads; ++t)
    {
        workers.emplace_back([t, &provider, &expected, &ready, &failures]() {
            ready.fetch_add(1, std::memory_order_acq_rel);
            while (ready.load(std::memory_order_acquire) < kThreads)
            {
            }

            for (int iter = 0; iter < kIterations; ++iter)
            {
                const int fileIdx = (t * 19 + iter * 7) % kNumFiles;
                const std::string relName = "file_" + std::to_string(fileIdx) + ".bin";

                RoxResources::IRoxResourceData* data = provider.access(relName.c_str());
                if (!data)
                {
                    failures.fetch_add(1, std::memory_order_relaxed);
                    return;
                }

                const std::size_t expectedSize = expected[fileIdx].size();
                if (data->getSize() != expectedSize)
                {
                    data->release();
                    failures.fetch_add(1, std::memory_order_relaxed);
                    return;
                }

                std::vector<unsigned char> buf(expectedSize, 0);
                if (!data->readAll(buf.data()) ||
                    std::memcmp(buf.data(), expected[fileIdx].data(), expectedSize) != 0)
                {
                    data->release();
                    failures.fetch_add(1, std::memory_order_relaxed);
                    return;
                }

                std::array<unsigned char, 16> chunk{};
                if (!data->readChunk(chunk.data(), chunk.size(), 12) ||
                    std::memcmp(chunk.data(), expected[fileIdx].data() + 12, chunk.size()) != 0)
                {
                    data->release();
                    failures.fetch_add(1, std::memory_order_relaxed);
                    return;
                }

                data->release();
            }
        });
    }

    for (std::thread& w : workers)
    {
        w.join();
    }

    ROX_EXPECT_EQ(failures.load(), 0);
}

// H-20: RoxFileResource::open handles negative ftell() on non-seekable FIFO & chunk overflow
ROX_TEST(H20_RoxFileResourcesProvider_FifoAndChunkBounds)
{
    TempDirGuard tempDir("h20");

    const std::string regularPath = tempDir.filePath("regular.bin");
    {
        FILE* f = std::fopen(regularPath.c_str(), "wb");
        ROX_EXPECT_TRUE(f != nullptr);
        if (f)
        {
            const char bytes[16] = {'0','1','2','3','4','5','6','7','8','9','a','b','c','d','e','f'};
            std::fwrite(bytes, 1, sizeof(bytes), f);
            std::fclose(f);
        }
    }

#ifndef _WIN32
    const std::string fifoPath = tempDir.filePath("test_fifo");
    ROX_EXPECT_EQ(mkfifo(fifoPath.c_str(), 0600), 0);
    // Keep one O_RDWR descriptor open so fopen(..., "rb") does not block
    const int fifoFd = open(fifoPath.c_str(), O_RDWR | O_NONBLOCK);
    ROX_EXPECT_TRUE(fifoFd >= 0);

    RoxResources::RoxFileResourcesProvider provider;
    ROX_EXPECT_TRUE(provider.setFolder(tempDir.path.c_str()));

    RoxResources::IRoxResourceData* fifoRes = provider.access("test_fifo");
    ROX_EXPECT_TRUE(fifoRes == nullptr);

    if (fifoFd >= 0)
    {
        close(fifoFd);
    }
#else
    RoxResources::RoxFileResourcesProvider provider;
    ROX_EXPECT_TRUE(provider.setFolder(tempDir.path.c_str()));
#endif

    RoxResources::IRoxResourceData* regRes = provider.access("regular.bin");
    ROX_EXPECT_TRUE(regRes != nullptr);
    if (regRes)
    {
        std::array<char, 8> chunk{};
        ROX_EXPECT_EQ(regRes->getSize(), static_cast<std::size_t>(16U));
        ROX_EXPECT_FALSE(regRes->readChunk(chunk.data(), std::numeric_limits<std::size_t>::max(), 8));
        ROX_EXPECT_FALSE(regRes->readChunk(chunk.data(), 0, 0));
        ROX_EXPECT_FALSE(regRes->readChunk(chunk.data(), 4, 13));
        ROX_EXPECT_TRUE(regRes->readChunk(chunk.data(), 4, 12));
        ROX_EXPECT_EQ(std::memcmp(chunk.data(), "cdef", 4), 0);
        regRes->release();
    }
}

// H-18: RoxCompositeResourcesProvider::addProvider must not self-deadlock on re-add
ROX_TEST(H18_RoxCompositeResourcesProvider_ReaddNoDeadlock)
{
    RoxResources::RoxMemoryResourcesProvider p1;
    RoxResources::RoxMemoryResourcesProvider p2;
    const char payload1[] = "hello-one";
    const char payload2[] = "hello-two";
    ROX_EXPECT_TRUE(p1.add("A.txt", payload1, sizeof(payload1)));
    ROX_EXPECT_TRUE(p2.add("b.txt", payload2, sizeof(payload2)));

    RoxResources::RoxCompositeResourcesProvider comp;
    comp.enableCache();
    comp.setIgnoreCase(true);
    comp.addProvider(&p1, "sub");
    comp.addProvider(&p2, "sub");

    // Self-addition must be ignored safely and re-adding &p1 must not self-deadlock
    comp.addProvider(&comp, "bad");
    comp.addProvider(&p1, "sub");

    ROX_EXPECT_TRUE(comp.has("SUB/a.TXT"));
    ROX_EXPECT_TRUE(comp.has("sub/B.TXT"));

    RoxResources::IRoxResourceData* res = comp.access("sub/a.txt");
    ROX_EXPECT_TRUE(res != nullptr);
    if (res)
    {
        std::array<char, sizeof(payload1)> readBuf{};
        ROX_EXPECT_TRUE(res->readAll(readBuf.data()));
        ROX_EXPECT_EQ(std::memcmp(readBuf.data(), payload1, sizeof(payload1)), 0);
        res->release();
    }
}

// M-15 (resources): unsigned char cast before std::tolower on high-bit non-ASCII bytes
ROX_TEST(M15_RoxResources_HighBitNonAsciiLowercase)
{
    const char nonAsciiName[] = {'\xC3', '\xA9', '\xFF', '_', 'F', 'i', 'l', 'e', '.', 'D', 'A', 'T', '\0'};
    const char nonAsciiQuery[] = {'\xC3', '\xA9', '\xFF', '_', 'f', 'i', 'l', 'e', '.', 'd', 'a', 't', '\0'};
    const char payload[] = "nonascii";

    RoxResources::RoxMemoryResourcesProvider mem;
    ROX_EXPECT_TRUE(mem.add(nonAsciiName, payload, sizeof(payload)));

    RoxResources::RoxCompositeResourcesProvider comp;
    comp.enableCache();
    comp.setIgnoreCase(true);
    comp.addProvider(&mem);

    ROX_EXPECT_TRUE(comp.has(nonAsciiQuery));
    RoxResources::IRoxResourceData* res = comp.access(nonAsciiQuery);
    ROX_EXPECT_TRUE(res != nullptr);
    if (res)
    {
        std::array<char, sizeof(payload)> buf{};
        ROX_EXPECT_TRUE(res->readAll(buf.data()));
        ROX_EXPECT_EQ(std::memcmp(buf.data(), payload, sizeof(payload)), 0);
        res->release();
    }

    TestSharedResources shared;
    shared.forceLowercase(true);
    {
        const char sharedKey[] = {'\xC3', '\xA9', '\xFF', '_', 'K', 'e', 'y', '\0'};
        const char sharedKeyUpper[] = {'\xC3', '\xA9', '\xFF', '_', 'K', 'E', 'Y', '\0'};
        TestSharedResources::RoxSharedResourceRef ref = shared.access(sharedKey);
        ROX_EXPECT_TRUE(ref.isValid());
        ROX_EXPECT_EQ(shared.fillCount, 1);
        ROX_EXPECT_TRUE(shared.reloadResource(sharedKeyUpper));
        ROX_EXPECT_EQ(shared.fillCount, 2);
        ROX_EXPECT_EQ(shared.releaseCount, 1);
    }
    ROX_EXPECT_EQ(shared.releaseCount, 2);
}

int main()
{
    return ROX_RUN_ALL_TESTS();
}
