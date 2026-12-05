#include "third_party/doctest/doctest.h"
#include "harness/tags.h"

#include <windows.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <random>
#include <string>
#include <vector>

#include "testutil.h"
#include "unit/texture_chunk_testing.h"

namespace
{

typedef std::vector<unsigned char> BytesT;

struct SpecT
{
    unsigned int uiNumFormats;
    unsigned int uiListFormat;
    unsigned int uiFormat;
    unsigned int uiWidth;
    unsigned int uiHeight;
    unsigned int uiDepth;
    unsigned int uiMips;
    unsigned int uiType;
    unsigned int uiBias;
    unsigned int uiFaces;
    unsigned int uiLevelAdd;
    unsigned int uiBodyExtra;
    unsigned int uiMungeLevel;
    int iMungeDelta;
    bool bInfoTwice;
    bool bFaceBeforeInfo;
    bool bBodyTwice;
    bool bLevelInfoTwice;
};

SpecT ValidSpec()
{
    SpecT s;
    memset(&s, 0, sizeof(s));
    s.uiNumFormats = 1;
    s.uiListFormat = pcRedTextureChunk::FORMAT_A8R8G8B8;
    s.uiFormat = pcRedTextureChunk::FORMAT_A8R8G8B8;
    s.uiWidth = 8;
    s.uiHeight = 8;
    s.uiDepth = 1;
    s.uiMips = 2;
    s.uiType = pcRedTextureChunk::TYPE_TEXTURE;
    s.uiFaces = 1;
    return s;
}

void Put16(BytesT& rBytes, unsigned int uiValue)
{
    rBytes.push_back((unsigned char)uiValue);
    rBytes.push_back((unsigned char)(uiValue >> 8));
}

void Put32(BytesT& rBytes, unsigned int uiValue)
{
    Put16(rBytes, uiValue);
    Put16(rBytes, uiValue >> 16);
}

void Append(BytesT& rBytes, const BytesT& rMore)
{
    rBytes.insert(rBytes.end(), rMore.begin(), rMore.end());
}

BytesT Chunk(const char* pcId, const BytesT& rBody)
{
    BytesT out(pcId, pcId + 4);
    Put32(out, (unsigned int)rBody.size());
    Append(out, rBody);
    while (out.size() & 3)
    {
        out.push_back(0);
    }
    return out;
}

pcRedTextureChunk::InfoT SpecInfo(const SpecT& rSpec)
{
    pcRedTextureChunk::InfoT info;
    info.uiFormat = rSpec.uiFormat;
    info.uiType = rSpec.uiType;
    info.uiWidth = rSpec.uiWidth;
    info.uiHeight = rSpec.uiHeight;
    info.uiDepth = rSpec.uiDepth;
    info.uiNumMipMaps = rSpec.uiMips;
    return info;
}

BytesT LevelBody(const SpecT& rSpec, unsigned int uiFace, unsigned int uiLevel, unsigned int uiExtra)
{
    const TextureChunkTesting::LevelT level = TextureChunkTesting::Level(SpecInfo(rSpec), uiLevel);
    const unsigned long long ullBytes = (unsigned long long)level.uiRowBytes * level.uiRows * level.uiSlices;
    BytesT body;
    unsigned int uiCount = (ullBytes > 4096 ? 4096 : (unsigned int)ullBytes) + uiExtra;
    if (rSpec.uiMungeLevel == uiLevel + 1)
    {
        const unsigned int uiPixels = TextureChunkTesting::Extent(rSpec.uiWidth, uiLevel) *
                                      TextureChunkTesting::Extent(rSpec.uiHeight, uiLevel);
        uiCount = (uiPixels / 16 ? uiPixels / 16 : 1) * (rSpec.uiFormat == pcRedTextureChunk::FORMAT_DXT1 ? 8 : 16) +
                  rSpec.iMungeDelta;
    }
    for (unsigned int i = 0; i < uiCount; ++i)
    {
        body.push_back((unsigned char)(1 + i * 7 + uiFace * 31 + uiLevel * 101));
    }
    return body;
}

BytesT LevelChunk(const SpecT& rSpec, unsigned int uiFace, unsigned int uiLevel)
{
    const unsigned int uiLast = (rSpec.uiMips > 8 ? 2 : rSpec.uiMips) - 1;
    const BytesT bytes = LevelBody(rSpec, uiFace, uiLevel, uiLevel == 0 ? rSpec.uiBodyExtra : 0);
    BytesT info;
    Put32(info, uiLevel + (uiLevel == uiLast ? rSpec.uiLevelAdd : 0));
    Put32(info, (unsigned int)bytes.size());

    BytesT level = Chunk("INFO", info);
    if (rSpec.bLevelInfoTwice && uiLevel == 0)
    {
        Append(level, Chunk("INFO", info));
    }
    Append(level, Chunk("BODY", bytes));
    if (rSpec.bBodyTwice && uiLevel == 0)
    {
        Append(level, Chunk("BODY", bytes));
    }
    return Chunk("LVL_", level);
}

BytesT Build(const SpecT& rSpec)
{
    BytesT list;
    Put32(list, rSpec.uiNumFormats);
    for (unsigned int i = 0; i < rSpec.uiNumFormats; ++i)
    {
        Put32(list, rSpec.uiListFormat);
    }

    BytesT info;
    Put32(info, rSpec.uiFormat);
    Put16(info, rSpec.uiWidth);
    Put16(info, rSpec.uiHeight);
    Put16(info, rSpec.uiDepth);
    Put16(info, rSpec.uiMips);
    Put32(info, rSpec.uiType | (rSpec.uiBias << 8));

    BytesT faces;
    const unsigned int uiCount = rSpec.uiMips > 8 ? 2 : rSpec.uiMips;
    for (unsigned int uiFace = 0; uiFace < rSpec.uiFaces; ++uiFace)
    {
        BytesT face;
        for (unsigned int uiLevel = 0; uiLevel < uiCount; ++uiLevel)
        {
            Append(face, LevelChunk(rSpec, uiFace, uiLevel));
        }
        Append(faces, Chunk("FACE", face));
    }

    BytesT format;
    if (rSpec.bFaceBeforeInfo)
    {
        Append(format, faces);
        Append(format, Chunk("INFO", info));
    }
    else
    {
        Append(format, Chunk("INFO", info));
        if (rSpec.bInfoTwice)
        {
            Append(format, Chunk("INFO", info));
        }
        Append(format, faces);
    }

    const char acName[] = "fuzztex";
    BytesT out = Chunk("NAME", BytesT(acName, acName + sizeof(acName)));
    Append(out, Chunk("INFO", list));
    Append(out, Chunk("FMT_", format));
    return out;
}

struct CaseT
{
    const char* pcFile;
    const char* pcRefusal;
    SpecT spec;
};

void MungeSpec(SpecT& rSpec, int iDelta)
{
    rSpec.uiFormat = pcRedTextureChunk::FORMAT_DXT3;
    rSpec.uiListFormat = pcRedTextureChunk::FORMAT_DXT3;
    rSpec.uiWidth = 32;
    rSpec.uiHeight = 8;
    rSpec.uiMips = 6;
    rSpec.uiMungeLevel = 3;
    rSpec.iMungeDelta = iDelta;
}

std::vector<CaseT> Cases()
{
    std::vector<CaseT> out;
#define TEXTURE_CASE(File, Refusal, Change) \
    { \
        CaseT c; \
        c.pcFile = File; \
        c.pcRefusal = Refusal; \
        c.spec = ValidSpec(); \
        SpecT& s = c.spec; \
        Change; \
        out.push_back(c); \
    }
    TEXTURE_CASE("format-count-11.bin", "format count", s.uiNumFormats = 11);
    TEXTURE_CASE("mips-zero.bin", "mip count", s.uiMips = 0);
    TEXTURE_CASE("size-zero.bin", "size", s.uiWidth = 0);
    TEXTURE_CASE("skip-clamp.bin", "mip count", (s.uiWidth = 1024, s.uiHeight = 1024, s.uiMips = 0xFFFF));
    TEXTURE_CASE("type-unknown.bin", "type", s.uiType = 4);
    TEXTURE_CASE("info-twice.bin", "second INFO", s.bInfoTwice = true);
    TEXTURE_CASE("face-before-info.bin", "FACE before INFO", s.bFaceBeforeInfo = true);
    TEXTURE_CASE("face-seven.bin", "face index", (s.uiType = pcRedTextureChunk::TYPE_CUBEMAP, s.uiFaces = 7));
    TEXTURE_CASE("level-over.bin", "level index", s.uiLevelAdd = 5);
    TEXTURE_CASE("body-over-level.bin", "BODY size", s.uiBodyExtra = 64);
    TEXTURE_CASE("body-munge-short.bin", 0, MungeSpec(s, 0));
    TEXTURE_CASE("body-munge-plus-one.bin", "BODY size", MungeSpec(s, 1));
    TEXTURE_CASE("body-munge-minus-one.bin", "BODY size", MungeSpec(s, -1));
    TEXTURE_CASE("body-twice.bin", "second BODY", s.bBodyTwice = true);
    TEXTURE_CASE("level-info-twice.bin", "second level INFO", s.bLevelInfoTwice = true);
    TEXTURE_CASE("format-unknown.bin", "format", (s.uiListFormat = 0x12345678u, s.uiFormat = 0x12345678u));
#undef TEXTURE_CASE
    return out;
}

bool ReadBytes(void* pUser, unsigned int uiOffset, void* pBuffer, unsigned int uiBytes)
{
    const BytesT& rBytes = *(const BytesT*)((TextureChunkTesting::DeviceT*)pUser)->pSource;
    const unsigned int uiHave = uiOffset < rBytes.size() ? (unsigned int)rBytes.size() - uiOffset : 0;
    const unsigned int uiCopy = uiHave < uiBytes ? uiHave : uiBytes;
    if (uiCopy)
    {
        memcpy(pBuffer, &rBytes[uiOffset], uiCopy);
    }
    if (uiCopy < uiBytes)
    {
        memset((char*)pBuffer + uiCopy, 0, uiBytes - uiCopy);
    }
    return uiCopy == uiBytes;
}

bool Walk(const BytesT& rBytes, TextureChunkTesting::DeviceT& rDevice, unsigned int uiSkipLimit,
          pcRedTextureChunk::ResultT& rResult, const char*& rpcRefusal)
{
    rDevice.pSource = (void*)&rBytes;
    pcRedTextureChunk::FuncsT funcs;
    TextureChunkTesting::Bind(funcs, rDevice, &ReadBytes, uiSkipLimit);
    return pcRedTextureChunk::Read((unsigned int)rBytes.size(), funcs, rResult, rpcRefusal);
}

void CheckCorpus(const char* pcFile)
{
    const std::vector<CaseT> cases = Cases();
    const CaseT* pCase = 0;
    for (size_t i = 0; i < cases.size(); ++i)
    {
        if (strcmp(cases[i].pcFile, pcFile) == 0)
        {
            pCase = &cases[i];
        }
    }
    REQUIRE((pCase != 0));

    const BytesT bytes = Build(pCase->spec);
    TextureChunkTesting::DeviceT device;
    pcRedTextureChunk::ResultT result;
    const char* pcRefusal = 0;
    const bool bAccepted = Walk(bytes, device, 0x40000, result, pcRefusal);
    CHECK(device.uiLocks == device.uiUnlocks);
    if (!pCase->pcRefusal)
    {
        const std::string sWhy = pcRefusal ? pcRefusal : "-";
        CHECK_MESSAGE(bAccepted, sWhy);
        CHECK(device.uiCreates == 1);
        CHECK(device.uiReleases == 0);
        unsigned long long ullFile = 0;
        unsigned long long ullLevels = 0;
        unsigned long long ullMarks = 0;
        for (unsigned int uiLevel = 0; uiLevel < pCase->spec.uiMips; ++uiLevel)
        {
            const BytesT body = LevelBody(pCase->spec, 0, uiLevel, 0);
            const TextureChunkTesting::LevelT level = TextureChunkTesting::Level(SpecInfo(pCase->spec), uiLevel);
            ullFile += body.size();
            ullLevels += (unsigned long long)level.uiRowBytes * level.uiRows;
            for (size_t i = 0; i < body.size(); ++i)
            {
                ullMarks += body[i] == 0xEE ? 1 : 0;
            }
        }
        CHECK(ullLevels > ullFile);
        CHECK(device.ullBytes == ullLevels);
        CHECK((unsigned long long)result.uiSizeInBytes == ullFile);
        CHECK(device.ullUntouched == ullLevels - ullFile + ullMarks);
        return;
    }
    CHECK(!bAccepted);
    CHECK(device.uiCreates == device.uiReleases);
    REQUIRE((pcRefusal != 0));
    CHECK(std::string(pcRefusal) == pCase->pcRefusal);
}

struct VariantT
{
    SpecT spec;
    unsigned int uiRowPad;
    unsigned int uiSkipLimit;
};

std::vector<VariantT> Variants()
{
    std::vector<VariantT> out;
    VariantT v;
    v.spec = ValidSpec();
    v.uiRowPad = 0;
    v.uiSkipLimit = 0;
    out.push_back(v);

    v.uiRowPad = 12;
    out.push_back(v);

    v.uiRowPad = 0;
    v.uiSkipLimit = 64;
    out.push_back(v);

    v.uiSkipLimit = 0;
    v.spec.uiFormat = pcRedTextureChunk::FORMAT_DXT5;
    v.spec.uiListFormat = pcRedTextureChunk::FORMAT_DXT5;
    v.spec.uiMips = 3;
    out.push_back(v);

    v.spec = ValidSpec();
    v.spec.uiType = pcRedTextureChunk::TYPE_CUBEMAP;
    v.spec.uiFaces = 6;
    out.push_back(v);

    v.uiRowPad = 4;
    v.spec = ValidSpec();
    v.spec.uiType = pcRedTextureChunk::TYPE_VOLUME;
    v.spec.uiDepth = 4;
    v.spec.uiFormat = pcRedTextureChunk::FORMAT_L8;
    v.spec.uiListFormat = pcRedTextureChunk::FORMAT_L8;
    out.push_back(v);

    v.uiRowPad = 0;
    v.spec = ValidSpec();
    v.spec.uiFormat = pcRedTextureChunk::FORMAT_V8U8;
    v.spec.uiListFormat = pcRedTextureChunk::FORMAT_V8U8;
    out.push_back(v);
    return out;
}

unsigned long long SourceBytes(const SpecT& rSpec, unsigned int uiSkip)
{
    unsigned long long ullBytes = 0;
    for (unsigned int uiLevel = uiSkip; uiLevel < rSpec.uiMips; ++uiLevel)
    {
        const TextureChunkTesting::LevelT level = TextureChunkTesting::Level(SpecInfo(rSpec), uiLevel);
        ullBytes += (unsigned long long)level.uiRowBytes * level.uiRows * level.uiSlices * rSpec.uiFaces;
    }
    return ullBytes;
}

}

#define TEXTURE_CORPUS_TEST(Class, File) \
    TEST_CASE_NAMED(Class, "Unit::TextureChunk::corpus " File, "[EngineFilter]") \
    { \
        CheckCorpus(File ".bin"); \
    }

TEXTURE_CORPUS_TEST(FTextureChunkCorpus1, "format-count-11")
TEXTURE_CORPUS_TEST(FTextureChunkCorpus2, "mips-zero")
TEXTURE_CORPUS_TEST(FTextureChunkCorpus3, "size-zero")
TEXTURE_CORPUS_TEST(FTextureChunkCorpus4, "skip-clamp")
TEXTURE_CORPUS_TEST(FTextureChunkCorpus5, "type-unknown")
TEXTURE_CORPUS_TEST(FTextureChunkCorpus6, "info-twice")
TEXTURE_CORPUS_TEST(FTextureChunkCorpus7, "face-before-info")
TEXTURE_CORPUS_TEST(FTextureChunkCorpus8, "face-seven")
TEXTURE_CORPUS_TEST(FTextureChunkCorpus9, "level-over")
TEXTURE_CORPUS_TEST(FTextureChunkCorpus10, "body-over-level")
TEXTURE_CORPUS_TEST(FTextureChunkCorpus11, "body-twice")
TEXTURE_CORPUS_TEST(FTextureChunkCorpus12, "level-info-twice")
TEXTURE_CORPUS_TEST(FTextureChunkCorpus13, "format-unknown")
TEXTURE_CORPUS_TEST(FTextureChunkCorpus14, "body-munge-short")
TEXTURE_CORPUS_TEST(FTextureChunkCorpus15, "body-munge-plus-one")
TEXTURE_CORPUS_TEST(FTextureChunkCorpus16, "body-munge-minus-one")

TEST_CASE_NAMED(FTextureChunkTest2, "Unit::TextureChunk::failed lock writes nothing", "[EngineFilter]")
{
    const BytesT bytes = Build(ValidSpec());
    TextureChunkTesting::DeviceT device;
    device.bFailLock = true;
    pcRedTextureChunk::ResultT result;
    const char* pcRefusal = 0;
    const bool bAccepted = Walk(bytes, device, 0, result, pcRefusal);
    CHECK(!bAccepted);
    CHECK(TextureChunkTesting::CanaryWhole(device));
    CHECK(device.uiCreates == 1);
    CHECK(device.uiReleases == 1);
    CHECK(device.uiUnlocks == 0);
    REQUIRE((pcRefusal != 0));
    CHECK(std::string(pcRefusal) == "lock failed");
}

TEST_CASE_NAMED(FTextureChunkTest3, "Unit::TextureChunk::second INFO releases the first texture once", "[EngineFilter]")
{
    SpecT spec = ValidSpec();
    spec.bInfoTwice = true;
    const BytesT bytes = Build(spec);
    TextureChunkTesting::DeviceT device;
    pcRedTextureChunk::ResultT result;
    const char* pcRefusal = 0;
    CHECK(!Walk(bytes, device, 0, result, pcRefusal));
    CHECK(device.uiCreates == 1);
    CHECK(device.uiReleases == 1);
}

TEST_CASE_NAMED(FTextureChunkTest4, "Unit::TextureChunk::valid chunks load", "[EngineFilter]")
{
    const std::vector<VariantT> variants = Variants();
    for (size_t i = 0; i < variants.size(); ++i)
    {
        const VariantT& v = variants[i];
        const BytesT bytes = Build(v.spec);
        TextureChunkTesting::DeviceT device;
        device.uiRowPad = v.uiRowPad;
        pcRedTextureChunk::ResultT result;
        const char* pcRefusal = 0;
        const bool bAccepted = Walk(bytes, device, v.uiSkipLimit, result, pcRefusal);
        const std::string sWhy = pcRefusal ? pcRefusal : "-";
        CHECK_MESSAGE(bAccepted, sWhy);
        CHECK(device.sName == "fuzztex");
        CHECK(device.uiCreates == 1);
        CHECK(device.uiReleases == 0);
        const unsigned int uiSkip = v.spec.uiMips - result.info.uiNumMipMaps;
        CHECK(device.uiLocks == v.spec.uiFaces * result.info.uiNumMipMaps);
        CHECK(device.uiLocks == device.uiUnlocks);
        CHECK(result.info.uiWidth == TextureChunkTesting::Extent(v.spec.uiWidth, uiSkip));
        CHECK(result.info.uiFormat == v.spec.uiFormat);
        CHECK(result.info.uiType == v.spec.uiType);
        CHECK((unsigned long long)result.uiSizeInBytes == SourceBytes(v.spec, uiSkip));
        CHECK((v.uiSkipLimit == 0) == (uiSkip == 0));
    }
}

TEST_CASE_NAMED(FTextureChunkTest6, "Unit::TextureChunk::mip skip size does not wrap", "[EngineFilter]")
{
    SpecT spec = ValidSpec();
    spec.uiWidth = 65535;
    spec.uiHeight = 65535;
    spec.uiMips = 16;
    const BytesT bytes = Build(spec);
    TextureChunkTesting::DeviceT device;
    pcRedTextureChunk::ResultT result;
    const char* pcRefusal = 0;
    Walk(bytes, device, 0x80000, result, pcRefusal);
    REQUIRE(device.uiCreates == 1);
    CHECK(device.info.uiNumMipMaps == 16 - 8);
    CHECK(device.info.uiWidth == TextureChunkTesting::Extent(65535, 8));
}

TEST_CASE_NAMED(FTextureChunkTest7, "Unit::TextureChunk::localized names", "[EngineFilter]")
{
    char acName[pcRedTextureChunk::MAX_NAME];
    CHECK(pcRedTextureChunk::LocalizedName("plain", "_LOCALIZE_", "english", acName, sizeof(acName)));
    CHECK(std::string(acName) == "plain");
    CHECK(pcRedTextureChunk::LocalizedName("_LOCALIZE_english_sign", "_LOCALIZE_", "english", acName,
                                           sizeof(acName)));
    CHECK(std::string(acName) == "sign");
    CHECK(pcRedTextureChunk::LocalizedName("_localize_ENGLISH_sign", "_LOCALIZE_", "english", acName,
                                           sizeof(acName)));
    CHECK(std::string(acName) == "sign");
    CHECK(!pcRedTextureChunk::LocalizedName("_LOCALIZE_french_sign", "_LOCALIZE_", "english", acName,
                                            sizeof(acName)));
    CHECK(std::string(acName) == "_LOCALIZE_french_sign");
    memset(acName, 'x', sizeof(acName));
    CHECK(!pcRedTextureChunk::LocalizedName("_LOCALIZE_english", "_LOCALIZE_", "english", acName, sizeof(acName)));
    CHECK(std::string(acName) == "_LOCALIZE_english");
    char acShort[4];
    CHECK(pcRedTextureChunk::LocalizedName("_LOCALIZE_english_longer", "_LOCALIZE_", "english", acShort,
                                           sizeof(acShort)));
    CHECK(std::string(acShort) == "lon");
}
