#include "third_party/doctest/doctest.h"
#include "harness/tags.h"

#include "unit/d3dx_corpus.h"

#include "testutil.h"

namespace
{
D3dxCpu MadeUpCpu(const char* pcVendor, unsigned int uEax, const char* pcBrand)
{
    D3dxCpu kCpu;
    kCpu.sVendor = pcVendor;
    kCpu.uEax = uEax;
    kCpu.sBrand = pcBrand;
    return kCpu;
}

const char kMadeUpLine[] = "cpu\tGenuineTest\t000506E3\tMade Up CPU 3000";
const char kMadeUpText[] = "cpu\tGenuineTest\t000506E3\tMade Up CPU 3000\r\n"
                           "d3dx\tmode=2\tDisablePSGP=absent\tDisableD3DXPSGP=absent\r\n"
                           "Vec3Normalize\t262144\t0123ABCD\r\n"
                           "MatrixRotationAxis.pc24\t262144\tFFFFFFFF\r\n";
}

TEST_CASE_NAMED(FD3dxCpuPinsTest1, "Unit::D3dxPort::d3dx cpu line format", "[EngineFilter]")
{
    CHECK(D3dxCpuLine(MadeUpCpu("GenuineTest", 0x000506E3u, "Made Up CPU 3000")) == kMadeUpLine);
    CHECK(D3dxCpuLine(MadeUpCpu("AuthenticTest", 0x00A20F12u, "")) == "cpu\tAuthenticTest\t00A20F12\t");
    const D3dxCpu kThis = D3dxCpuIdentity();
    CHECK(kThis.sVendor.size() == 12);
    CHECK((kThis.sBrand.empty() || (kThis.sBrand[0] != ' ' && kThis.sBrand[kThis.sBrand.size() - 1] != ' ')));
}

TEST_CASE_NAMED(FD3dxCpuPinsTest2, "Unit::D3dxPort::d3dx cpu pins identity check", "[EngineFilter]")
{
    const D3dxCpu kSame = MadeUpCpu("GenuineTest", 0x000506E3u, "Made Up CPU 3000");
    std::string sWhy;
    CHECK(D3dxCpuPinsCheckIdentity(kMadeUpLine, kSame, sWhy));
    CHECK(sWhy.empty());
    CHECK(D3dxCpuPinsCheckIdentity(std::string(kMadeUpLine) + "\r", kSame, sWhy));
    CHECK(D3dxCpuPinsCheckIdentity(kMadeUpLine, MadeUpCpu("GenuineTest", 0x000506E3u, "Other Brand"), sWhy));

    CHECK(!D3dxCpuPinsCheckIdentity(kMadeUpLine, MadeUpCpu("OtherVendor1", 0x000506E3u, "Other Brand"), sWhy));
    CHECK(sWhy == "cpu pins were taken on GenuineTest 000506E3 (Made Up CPU 3000); this CPU is OtherVendor1 "
                  "000506E3 (Other Brand): the pins cannot judge another CPU");
    CHECK(!D3dxCpuPinsCheckIdentity(kMadeUpLine, MadeUpCpu("GenuineTest", 0x000506E4u, "Made Up CPU 3000"), sWhy));
    CHECK(sWhy == "cpu pins were taken on GenuineTest 000506E3 (Made Up CPU 3000); this CPU is GenuineTest "
                  "000506E4 (Made Up CPU 3000): the pins cannot judge another CPU");

    CHECK(!D3dxCpuPinsCheckIdentity("d3dx\tmode=2", kSame, sWhy));
    CHECK(sWhy == "pins-cpu.txt first line is not a cpu line: d3dx\tmode=2");
    CHECK(!D3dxCpuPinsCheckIdentity("cpu\tGenuineTest\t506E3\tMade Up CPU 3000", kSame, sWhy));
    CHECK(sWhy == "pins-cpu.txt cpu line is malformed: cpu\tGenuineTest\t506E3\tMade Up CPU 3000");
    CHECK(!D3dxCpuPinsCheckIdentity("cpu\tGenuineTest\t000506e3\tMade Up CPU 3000", kSame, sWhy));
    CHECK(sWhy == "pins-cpu.txt cpu line is malformed: cpu\tGenuineTest\t000506e3\tMade Up CPU 3000");
    CHECK(!D3dxCpuPinsCheckIdentity("cpu\t\t000506E3\tMade Up CPU 3000", kSame, sWhy));
    CHECK(sWhy == "pins-cpu.txt cpu line is malformed: cpu\t\t000506E3\tMade Up CPU 3000");
    CHECK(!D3dxCpuPinsCheckIdentity("cpu\tGenuineTest\t000506E3", kSame, sWhy));
    CHECK(sWhy == "pins-cpu.txt cpu line is malformed: cpu\tGenuineTest\t000506E3");
}

TEST_CASE_NAMED(FD3dxCpuPinsTest3, "Unit::D3dxPort::d3dx cpu pins file reasons", "[EngineFilter]")
{
    const D3dxCpu kSame = MadeUpCpu("GenuineTest", 0x000506E3u, "Made Up CPU 3000");
    std::vector<D3dxCpuPin> vPins;
    std::string sWhy;

    CHECK(!D3dxCpuPinsParse(false, kMadeUpText, kSame, vPins, sWhy));
    CHECK(sWhy == "tests\\corpus\\d3dx\\pins-cpu.txt is missing");
    CHECK(!D3dxCpuPinsParse(true, "", kSame, vPins, sWhy));
    CHECK(sWhy == "tests\\corpus\\d3dx\\pins-cpu.txt is empty");
    CHECK(!D3dxCpuPinsParse(true, "Vec3Normalize\t262144\t0123ABCD\r\n", kSame, vPins, sWhy));
    CHECK(sWhy == "pins-cpu.txt first line is not a cpu line: Vec3Normalize\t262144\t0123ABCD");
    CHECK(!D3dxCpuPinsParse(true, kMadeUpText, MadeUpCpu("GenuineTest", 0x000506E4u, "Made Up CPU 3000"), vPins, sWhy));
    CHECK(sWhy == "cpu pins were taken on GenuineTest 000506E3 (Made Up CPU 3000); this CPU is GenuineTest "
                  "000506E4 (Made Up CPU 3000): the pins cannot judge another CPU");
    CHECK(vPins.empty());
    CHECK(!D3dxCpuPinsParse(true, std::string(kMadeUpLine) + "\r\nVec3Normalize\t262144\t0123ABCD\r\n", kSame, vPins,
                            sWhy));
    CHECK(sWhy == "pins-cpu.txt second line is not a d3dx line");
    CHECK(!D3dxCpuPinsParse(true, std::string(kMadeUpText) + "Vec3Normalize\t262144\t123ABCD\r\n", kSame, vPins, sWhy));
    CHECK(sWhy == "pins-cpu.txt line 5 is malformed: Vec3Normalize\t262144\t123ABCD");

    sWhy.clear();
    REQUIRE(D3dxCpuPinsParse(true, kMadeUpText, kSame, vPins, sWhy));
    CHECK(sWhy.empty());
    REQUIRE(vPins.size() == 2);
    CHECK(vPins[0].sName == "Vec3Normalize");
    CHECK(vPins[0].uCases == 262144);
    CHECK(vPins[0].uHash == 0x0123ABCDu);
    CHECK(vPins[1].sName == std::string("MatrixRotationAxis") + D3DX_PC24_SUFFIX);
    CHECK(vPins[1].uCases == 262144);
    CHECK(vPins[1].uHash == 0xFFFFFFFFu);
}

TEST_CASE_NAMED(FD3dxCpuPinsTest4, "Unit::D3dxPort::d3dx port matches cpu pins", "[ProductFilter]")
{
    WatchdogArm("d3dx cpu pins");
    std::vector<D3dxCpuPin> vPins;
    std::string sWhy;
    if (!D3dxReadCpuPins(vPins, sWhy))
    {
        FAIL(sWhy);
    }
    unsigned int uRows = 0;
    for (size_t i = 0; i < vPins.size(); ++i)
    {
        if (vPins[i].sName.find(D3DX_PC24_SUFFIX) != std::string::npos)
        {
            continue;
        }
        ++uRows;
    }
    CHECK(uRows == 8);
    unsigned int uCount = 0;
    const D3dxCorpusFn* pFns = D3dxCorpusFns(uCount);
    unsigned int uChecked = 0;
    for (unsigned int f = 0; f < uCount; ++f)
    {
        const D3dxCorpusFn& kFn = pFns[f];
        if (kFn.bPinned)
        {
            continue;
        }
        INFO(kFn.pcName);
        REQUIRE(kFn.pfnPort != nullptr);
        const D3dxCpuPin* pPin = nullptr;
        for (size_t i = 0; i < vPins.size(); ++i)
        {
            if (vPins[i].sName == kFn.pcName)
            {
                pPin = &vPins[i];
            }
        }
        REQUIRE(pPin != nullptr);
        CHECK(pPin->uCases == D3DX_CORPUS_CASES);
        const unsigned int uHash = D3dxCorpusHash(kFn, kFn.pfnPort);
        printf("d3dx cpu pin %s port=%08X pin=%08X\n", kFn.pcName, uHash, pPin->uHash);
        CHECK(uHash == pPin->uHash);
        ++uChecked;
    }
    CHECK(uChecked == 8);
}
