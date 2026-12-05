#include "third_party/doctest/doctest.h"
#include "harness/tags.h"

#include <string.h>

#include "RedEngineFL/Graphics/PC/pcRedBackendNull.h"
#include "RedEngineFL/Memory/RedMemory.h"

namespace
{

alignas(16) char sacNullHeap[0x40000];

class NullHeap
{
public:
    NullHeap()
        : miHeap(RedCreateHeap(sacNullHeap, sacNullHeap + sizeof(sacNullHeap), 0x10, "T1BackendNull")),
          miSaved(__RedCurrHeap)
    {
        REQUIRE(miHeap > 0);
        RedSetCurrentHeap(miHeap);
    }

    ~NullHeap()
    {
        RedSetCurrentHeap(miSaved);
        RedDestroyHeap(miHeap);
    }

    int miHeap;
    int miSaved;
};

void* const kpSentinel = (void*)(size_t)0x5A5A5A5A;

template <typename T>
T* Sentinel()
{
    return (T*)kpSentinel;
}

class TestHooks : public RedBackendNullHooks
{
public:

    TestHooks() : iCalls(0) {}

    long CreateTexture(unsigned int, unsigned int, unsigned int, unsigned long, RedFormat, RedPool) override
    {
        ++iCalls;
        return RED_OK;
    }

    void TextureCreated(RedGpuTexture*, unsigned int, unsigned int, unsigned long, RedPool) override
    {
        ++iCalls;
    }

    int iCalls;
};

}

TEST_CASE_NAMED(FBackendNullTest42, "Unit::BackendNull::creates beyond the reported 2048 caps fail and write a null texture",
                "[EngineFilter]")
{
    NullHeap kHeap;
    RedBackendNull kNull;
    TestHooks kHooks;
    kNull.SetHooks(&kHooks);
    RedGpuTexture* pTexture = Sentinel<RedGpuTexture>();
    CHECK(kNull.CreateTexture(32768, 32768, 16, 0, RED_FMT_A8R8G8B8, RED_POOL_MANAGED, &pTexture) ==
          RED_ERR_INVALIDCALL);
    CHECK(pTexture == nullptr);
    pTexture = Sentinel<RedGpuTexture>();
    CHECK(kNull.CreateTexture(2049, 1, 1, 0, RED_FMT_A8R8G8B8, RED_POOL_MANAGED, &pTexture) == RED_ERR_INVALIDCALL);
    CHECK(pTexture == nullptr);
    CHECK(kNull.CreateTexture(1, 2049, 1, 0, RED_FMT_A8R8G8B8, RED_POOL_MANAGED, &pTexture) == RED_ERR_INVALIDCALL);
    CHECK(kNull.CreateTexture(0, 16, 1, 0, RED_FMT_A8R8G8B8, RED_POOL_MANAGED, &pTexture) == RED_ERR_INVALIDCALL);
    CHECK(kHooks.iCalls == 0);
    REQUIRE(kNull.CreateTexture(2048, 2048, 1, 0, RED_FMT_A8R8G8B8, RED_POOL_MANAGED, &pTexture) == RED_OK);
    REQUIRE(pTexture != nullptr);
    kNull.SetHooks(0);
    kNull.Release(pTexture);

    RedGpuCubeTexture* pCube = Sentinel<RedGpuCubeTexture>();
    CHECK(kNull.CreateCubeTexture(4096, 1, 0, RED_FMT_A8R8G8B8, RED_POOL_MANAGED, &pCube) == RED_ERR_INVALIDCALL);
    CHECK(pCube == nullptr);
    CHECK(kNull.CreateCubeTexture(0, 1, 0, RED_FMT_A8R8G8B8, RED_POOL_MANAGED, &pCube) == RED_ERR_INVALIDCALL);
    pCube = Sentinel<RedGpuCubeTexture>();
    CHECK(kNull.CreateCubeTexture(2048, 0x10000, 0, RED_FMT_A8R8G8B8, RED_POOL_MANAGED, &pCube) ==
          RED_ERR_OUTOFVIDEOMEMORY);
    CHECK(pCube == nullptr);
    REQUIRE(kNull.CreateCubeTexture(2048, 1, 0, RED_FMT_A8R8G8B8, RED_POOL_MANAGED, &pCube) == RED_OK);
    REQUIRE(pCube != nullptr);
    kNull.Release(pCube);

    RedGpuVolumeTexture* pVolume = Sentinel<RedGpuVolumeTexture>();
    CHECK(kNull.CreateVolumeTexture(4096, 4, 4, 1, 0, RED_FMT_A8R8G8B8, RED_POOL_MANAGED, &pVolume) ==
          RED_ERR_INVALIDCALL);
    CHECK(pVolume == nullptr);
    CHECK(kNull.CreateVolumeTexture(4, 4, 2049, 1, 0, RED_FMT_A8R8G8B8, RED_POOL_MANAGED, &pVolume) ==
          RED_ERR_INVALIDCALL);
    pVolume = Sentinel<RedGpuVolumeTexture>();
    CHECK(kNull.CreateVolumeTexture(1024, 1024, 1024, 1, 0, RED_FMT_A8R8G8B8, RED_POOL_MANAGED, &pVolume) ==
          RED_ERR_OUTOFVIDEOMEMORY);
    CHECK(pVolume == nullptr);
    REQUIRE(kNull.CreateVolumeTexture(2048, 2048, 1, 1, 0, RED_FMT_A8R8G8B8, RED_POOL_MANAGED, &pVolume) == RED_OK);
    REQUIRE(pVolume != nullptr);
    kNull.Release(pVolume);
}

TEST_CASE_NAMED(FBackendNullTest43, "Unit::BackendNull::a lock with no bytes to back it fails and writes nothing",
                "[EngineFilter]")
{
    NullHeap kHeap;
    RedBackendNull kNull;
    RedGpuCubeTexture* pCube = 0;
    REQUIRE(kNull.CreateCubeTexture(8, 0, 0, RED_FMT_A8R8G8B8, RED_POOL_MANAGED, &pCube) == RED_OK);
    RedGpuLockedRect kRect = { 0x5A5A, kpSentinel };
    CHECK(kNull.LockRect(pCube, 0, 0, &kRect, 0) == RED_ERR_INVALIDCALL);
    CHECK(kRect.Pitch == 0x5A5A);
    CHECK(kRect.pBits == kpSentinel);
    kNull.Release(pCube);
    RedGpuVolumeTexture* pVolume = 0;
    REQUIRE(kNull.CreateVolumeTexture(4, 4, 4, 0, 0, RED_FMT_A8R8G8B8, RED_POOL_MANAGED, &pVolume) == RED_OK);
    RedGpuLockedBox kBox = { 0x5A5A, 0x5A5A, kpSentinel };
    CHECK(kNull.LockBox(pVolume, 0, &kBox, 0) == RED_ERR_INVALIDCALL);
    CHECK(kBox.RowPitch == 0x5A5A);
    CHECK(kBox.SlicePitch == 0x5A5A);
    CHECK(kBox.pBits == kpSentinel);
    kNull.Release(pVolume);
}
