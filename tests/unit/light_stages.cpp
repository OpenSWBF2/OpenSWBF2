#include "third_party/doctest/doctest.h"
#include "harness/tags.h"

#include <string.h>

#include <set>
#include <string>

#include "RedEngineFL/Graphics/PC/pcLightStages.h"
#include "RedEngineFL/Graphics/PC/pcShaderPrograms.h"

namespace
{

using namespace pcShaderVariant;

const char* const kapcThreeLights[] = {
    "cube,cube,cube,cube", "cube,volume,cube,cube", "cube,cube,volume,cube", "cube,volume,volume,cube",
    "cube,cube,cube,volume", "cube,cube,volume,volume", "cube,volume,volume,volume",
    "2d,cube,cube,cube", "2d,volume,cube,cube", "2d,cube,volume,cube", "2d,volume,volume,cube",
    "2d,cube,cube,volume", "2d,cube,volume,volume", "2d,volume,volume,volume" };
const char* const kapcTwoLights[] = { "cube,cube,cube,-", "cube,volume,cube,-", "cube,cube,volume,-",
                                      "cube,volume,volume,-", "2d,cube,cube,-", "2d,volume,cube,-",
                                      "2d,cube,volume,-", "2d,volume,volume,-" };
const char* const kapcOneLight[] = { "cube,cube,-,-", "cube,volume,-,-", "2d,cube,-,-", "2d,volume,-,-" };
const char* const kapcSecondPass[] = { "cube,volume,2d,-", "cube,cube,2d,-", "cube,volume,cube,-",
                                       "2d,volume,2d,-", "2d,cube,2d,-", "2d,volume,cube,-" };

struct DeclaredT
{
    unsigned int auiSignature[MAX_VARIANTS];
    unsigned int uiCount;
    std::set<unsigned int> used;
};

DeclaredT Declare(const char* const* apcTypes, unsigned int uiCount)
{
    DeclaredT kDeclared;
    kDeclared.uiCount = uiCount;
    REQUIRE(uiCount <= MAX_VARIANTS);
    for (unsigned int i = 0; i < uiCount; ++i)
    {
        kDeclared.auiSignature[i] = ParseTypes(apcTypes[i]);
        REQUIRE(kDeclared.auiSignature[i] != INVALID_TYPES);
    }
    return kDeclared;
}

unsigned int Nibble(char cDigit)
{
    return cDigit <= '9' ? (unsigned int)(cDigit - '0') : (unsigned int)(cDigit - 'a') + 10;
}

void CheckEmbedded(const char* pcHash, const DeclaredT& rDeclared)
{
    unsigned char aucHash[pcShaderPrograms::HASH_BYTES];
    REQUIRE(strlen(pcHash) == 2 * sizeof(aucHash));
    for (size_t i = 0; i < sizeof(aucHash); ++i)
    {
        aucHash[i] = (unsigned char)(Nibble(pcHash[2 * i]) * 16 + Nibble(pcHash[2 * i + 1]));
    }
    const pcShaderPrograms::ProgramT* apVariant[MAX_VARIANTS + 1] = { nullptr };
    const unsigned int uiEmbedded = pcShaderPrograms::FindVariants(aucHash, apVariant, MAX_VARIANTS + 1);
    REQUIRE(uiEmbedded == rDeclared.uiCount);
    for (unsigned int i = 0; i < uiEmbedded; ++i)
    {
        CHECK(ReadSamplerTypes(apVariant[i]->pBytes, apVariant[i]->uiSize) == rDeclared.auiSignature[i]);
    }
}

std::string Text(unsigned int uiTypes)
{
    std::string sText;
    for (unsigned int uiStage = 0; uiStage < NUM_STAGES; ++uiStage)
    {
        sText += (uiStage ? "," : "") + std::string(TypeName(StageType(uiTypes, uiStage)));
    }
    return sText;
}

unsigned int Choose(DeclaredT& rDeclared, unsigned int uiBound, std::string& rsMisses)
{
    const int iVariant = Select(uiBound, rDeclared.auiSignature, rDeclared.uiCount);
    if (iVariant < 0)
    {
        rsMisses += Text(uiBound) + " ";
        return 1;
    }
    rDeclared.used.insert((unsigned int)iVariant);
    return 0;
}

struct StageBatchT
{
    DeclaredT* pDeclared;
    std::string* psMisses;
    unsigned int uiBound;
    unsigned int uiMisses;
    unsigned int uiDraws;

    bool AddLight(bool, int, int)
    {
        return true;
    }

    void BindLight(int iLight, bool bOmni)
    {
        uiBound = WithStage(uiBound, (unsigned int)iLight, pcLightStages::PerPixelLightType(bOmni));
    }

    void Flush(int)
    {
        uiMisses += Choose(*pDeclared, uiBound, *psMisses);
        ++uiDraws;
    }

    void EndLights()
    {
    }

    void PadColors(int, int)
    {
    }

    void BindUnused(unsigned int uiStage)
    {
        uiBound = WithStage(uiBound, uiStage, TYPE_CUBE);
    }

    void Draw(int)
    {
        uiMisses += Choose(*pDeclared, uiBound, *psMisses);
        ++uiDraws;
    }
};

unsigned int Pass0(DeclaredT& rDeclared, unsigned int uiStale, bool bBumpMap, unsigned int uiDirectional,
                   unsigned int uiOmni, unsigned int uiMaxLights, std::string& rsMisses)
{
    StageBatchT kBatch;
    kBatch.pDeclared = &rDeclared;
    kBatch.psMisses = &rsMisses;
    kBatch.uiBound = WithStage(uiStale, 0, pcLightStages::PerPixelStage0Type(bBumpMap));
    kBatch.uiMisses = 0;
    kBatch.uiDraws = 0;
    pcLightStages::PerPixelPass0(kBatch, (int)uiDirectional, (int)uiOmni, (int)uiMaxLights);
    const unsigned int uiExpected = (uiDirectional + uiOmni + uiMaxLights - 1) / uiMaxLights;
    CHECK(kBatch.uiDraws == (uiExpected ? uiExpected : 1));
    return kBatch.uiMisses;
}

}

TEST_CASE_NAMED(FLightStagesTest1, "Unit::LightStages::every perpixeldiffuselighting draw has a variant",
                "[SmokeFilter]")
{
    DeclaredT aDeclared[4] = { Declare(kapcOneLight, 4), Declare(kapcTwoLights, 8), Declare(kapcThreeLights, 14),
                               Declare(kapcSecondPass, 6) };
    std::string sMisses;
    unsigned int uiMisses = 0;
    unsigned int uiDraws = 0;
    for (unsigned int uiStale = 0; uiStale < 256; ++uiStale)
    {
        for (unsigned int uiBump = 0; uiBump < 2; ++uiBump)
        {
            for (unsigned int uiSceneDirectional = 0; uiSceneDirectional <= 2; ++uiSceneDirectional)
            {
                for (unsigned int uiSceneOmni = 0; uiSceneOmni <= 4; ++uiSceneOmni)
                {
                    const unsigned int uiScene = uiSceneDirectional + uiSceneOmni;
                    const unsigned int uiMaxLights = uiScene == 0 ? 1 : uiScene > 3 ? 3 : uiScene;
                    for (unsigned int uiDirectional = 0; uiDirectional <= uiSceneDirectional; ++uiDirectional)
                    {
                        for (unsigned int uiOmni = 0; uiOmni <= uiSceneOmni; ++uiOmni)
                        {
                            uiMisses += Pass0(aDeclared[uiMaxLights - 1], uiStale, uiBump != 0, uiDirectional, uiOmni,
                                              uiMaxLights, sMisses);
                            ++uiDraws;
                        }
                    }
                }
            }
            const unsigned int auiProjected[3][2] = { { 1, TYPE_2D }, { 0, TYPE_2D }, { 1, TYPE_CUBE } };
            for (unsigned int i = 0; i < 3; ++i)
            {
                const unsigned int uiBound = pcLightStages::PerPixelPass1Types(
                    uiStale, uiBump != 0, auiProjected[i][0] != 0, auiProjected[i][1]);
                uiMisses += Choose(aDeclared[3], uiBound, sMisses);
                ++uiDraws;
            }
        }
    }
    const std::string sFirst = sMisses.substr(0, 200);
    CHECK_MESSAGE(uiMisses == 0, sFirst);
    CHECK(uiDraws != 0);
    CHECK(aDeclared[0].used.size() == 4);
    CHECK(aDeclared[1].used.size() == 8);
    CHECK(aDeclared[2].used.size() == 14);
    CHECK(aDeclared[3].used.size() == 6);
}

TEST_CASE_NAMED(FLightStagesTest2, "Unit::LightStages::the embedded perpixeldiffuselighting variants are the declared ones",
                "[SmokeFilter]")
{
    CheckEmbedded("4a52da9ad65fabf8c8554af5bbf9398e4954f48a0a38491366f4b599ed2a9c9c", Declare(kapcOneLight, 4));
    CheckEmbedded("0ad9414c5ea47243e0d63d6bff5d376e67602695e005f342b515983496f92824", Declare(kapcTwoLights, 8));
    CheckEmbedded("63ebc9cfcd46671fbff0dc9de20d6dc08a690dda77b20c7576ca449aef54dd8e", Declare(kapcThreeLights, 14));
    CheckEmbedded("6ad68eb980fb50fe4f01ad50842cd62c49a1d1926dc900b1fc5bda90b43ab4ac", Declare(kapcSecondPass, 6));
}
