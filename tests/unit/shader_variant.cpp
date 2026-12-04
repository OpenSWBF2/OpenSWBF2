#include "third_party/doctest/doctest.h"
#include "harness/tags.h"

#include "RedEngineFL/Graphics/PC/pcShaderVariant.h"

namespace
{

using namespace pcShaderVariant;

unsigned int Types(unsigned int uiStage0, unsigned int uiStage1, unsigned int uiStage2, unsigned int uiStage3)
{
    return uiStage0 | (uiStage1 << 2) | (uiStage2 << 4) | (uiStage3 << 6);
}

unsigned int Read(const unsigned int* puiTokens, unsigned int uiCount)
{
    return ReadSamplerTypes((const unsigned char*)puiTokens, uiCount * sizeof(unsigned int));
}

}

TEST_CASE_NAMED(FShaderVariantTest1, "Unit::ShaderVariant::select", "[SmokeFilter]")
{
    const unsigned int uiOne = Types(TYPE_2D, TYPE_NONE, TYPE_NONE, TYPE_NONE);
    CHECK(Select(Types(TYPE_2D, TYPE_NONE, TYPE_NONE, TYPE_NONE), &uiOne, 1) == 0);
    CHECK(Select(Types(TYPE_CUBE, TYPE_NONE, TYPE_NONE, TYPE_NONE), &uiOne, 1) == -1);
    CHECK(Select(Types(TYPE_NONE, TYPE_NONE, TYPE_NONE, TYPE_NONE), &uiOne, 1) == 0);
    CHECK(Select(Types(TYPE_2D, TYPE_CUBE, TYPE_VOLUME, TYPE_VOLUME), &uiOne, 1) == 0);
    CHECK(Select(Types(TYPE_2D, TYPE_NONE, TYPE_NONE, TYPE_NONE), &uiOne, 0) == -1);

    const unsigned int auiTwo[2] = { Types(TYPE_2D, TYPE_2D, TYPE_2D, TYPE_NONE),
                                     Types(TYPE_2D, TYPE_2D, TYPE_CUBE, TYPE_NONE) };
    CHECK(Select(Types(TYPE_2D, TYPE_2D, TYPE_2D, TYPE_2D), auiTwo, 2) == 0);
    CHECK(Select(Types(TYPE_2D, TYPE_2D, TYPE_CUBE, TYPE_2D), auiTwo, 2) == 1);
    CHECK(Select(Types(TYPE_2D, TYPE_2D, TYPE_VOLUME, TYPE_2D), auiTwo, 2) == -1);
    CHECK(Select(Types(TYPE_2D, TYPE_2D, TYPE_NONE, TYPE_2D), auiTwo, 2) == 0);
    CHECK(Select(Types(TYPE_2D, TYPE_2D, TYPE_CUBE, TYPE_CUBE), auiTwo, 2) == 1);
    CHECK(Select(Types(TYPE_CUBE, TYPE_2D, TYPE_CUBE, TYPE_NONE), auiTwo, 2) == -1);

    unsigned int auiEight[8];
    for (unsigned int i = 0; i < 8; ++i)
    {
        auiEight[i] = Types(TYPE_2D, (i & 1) ? TYPE_VOLUME : TYPE_CUBE, (i & 2) ? TYPE_VOLUME : TYPE_CUBE,
                            (i & 4) ? TYPE_VOLUME : TYPE_CUBE);
    }
    for (unsigned int i = 0; i < 8; ++i)
    {
        CHECK(Select(auiEight[i], auiEight, 8) == (int)i);
    }
    CHECK(Select(Types(TYPE_2D, TYPE_2D, TYPE_CUBE, TYPE_CUBE), auiEight, 8) == -1);
    CHECK(Select(Types(TYPE_2D, TYPE_NONE, TYPE_VOLUME, TYPE_CUBE), auiEight, 8) == 2);

    struct EntryT
    {
        void* pProgram;
        unsigned int uiSignature;
    };
    EntryT aSixteen[MAX_VARIANTS];
    REQUIRE(MAX_VARIANTS == 16);
    for (unsigned int i = 0; i < MAX_VARIANTS; ++i)
    {
        aSixteen[i].pProgram = &aSixteen[i];
        aSixteen[i].uiSignature = Types((i & 8) ? TYPE_CUBE : TYPE_2D, (i & 1) ? TYPE_VOLUME : TYPE_CUBE,
                                        (i & 2) ? TYPE_VOLUME : TYPE_CUBE, (i & 4) ? TYPE_VOLUME : TYPE_CUBE);
    }
    for (unsigned int i = 0; i < MAX_VARIANTS; ++i)
    {
        CHECK(Select(aSixteen[i].uiSignature, &aSixteen[0].uiSignature, MAX_VARIANTS, sizeof(EntryT)) == (int)i);
    }
    CHECK(Select(Types(TYPE_VOLUME, TYPE_CUBE, TYPE_CUBE, TYPE_CUBE), &aSixteen[0].uiSignature, MAX_VARIANTS,
                 sizeof(EntryT)) == -1);
    CHECK(Select(Types(TYPE_CUBE, TYPE_CUBE, TYPE_2D, TYPE_CUBE), &aSixteen[0].uiSignature, MAX_VARIANTS,
                 sizeof(EntryT)) == -1);

    CHECK(Matches(Types(TYPE_2D, TYPE_CUBE, TYPE_NONE, TYPE_NONE), Types(TYPE_2D, TYPE_CUBE, TYPE_2D, TYPE_NONE)));
    CHECK(!Matches(Types(TYPE_2D, TYPE_CUBE, TYPE_NONE, TYPE_NONE), Types(TYPE_2D, TYPE_2D, TYPE_2D, TYPE_NONE)));
    CHECK(FirstMismatch(Types(TYPE_2D, TYPE_2D, TYPE_VOLUME, TYPE_2D), Types(TYPE_2D, TYPE_2D, TYPE_2D, TYPE_2D)) == 2);
    CHECK(FirstMismatch(Types(TYPE_2D, TYPE_2D, TYPE_NONE, TYPE_2D), Types(TYPE_2D, TYPE_2D, TYPE_2D, TYPE_2D)) == -1);
}

TEST_CASE_NAMED(FShaderVariantTest2, "Unit::ShaderVariant::sampler types", "[SmokeFilter]")
{
    const unsigned int auiNone[] = { 0xFFFF0300u, 0x0000FFFFu };
    CHECK(Read(auiNone, 2) == 0);

    const unsigned int auiMixed[] = { 0xFFFF0300u, 0x0200001Fu, 0x90000000u, 0xA00F0800u, 0x0200001Fu, 0x98000000u,
                                      0xA00F0802u, 0x0200001Fu, 0xA0000000u, 0xA00F0803u, 0x0000FFFFu };
    CHECK(Read(auiMixed, 11) == Types(TYPE_2D, TYPE_NONE, TYPE_CUBE, TYPE_VOLUME));

    const unsigned int auiInput[] = { 0xFFFF0300u, 0x0200001Fu, 0x80000005u, 0x900F0000u, 0x0200001Fu,
                                      0x98000000u, 0xA00F0801u, 0x0000FFFFu };
    CHECK(Read(auiInput, 8) == Types(TYPE_NONE, TYPE_CUBE, TYPE_NONE, TYPE_NONE));

    const unsigned int auiComment[] = { 0xFFFF0300u, 0x0002FFFEu, 0x0200001Fu, 0x90000000u, 0x0200001Fu,
                                        0x90000000u, 0xA00F0801u, 0x0000FFFFu };
    CHECK(Read(auiComment, 8) == Types(TYPE_NONE, TYPE_2D, TYPE_NONE, TYPE_NONE));

    const unsigned int auiHighSampler[] = { 0xFFFF0300u, 0x0200001Fu, 0x90000000u, 0xA00F0804u, 0x0000FFFFu };
    CHECK(Read(auiHighSampler, 5) == 0);

    const unsigned int auiOld[] = { 0xFFFF0101u, 0x00000042u, 0xB00F0000u, 0x0000FFFFu };
    CHECK(Read(auiOld, 4) == 0);

    const unsigned int auiCut[] = { 0xFFFF0300u, 0x0200001Fu, 0x90000000u };
    CHECK(Read(auiCut, 3) == 0);
    CHECK(Read(auiMixed, 0) == 0);
}

TEST_CASE_NAMED(FShaderVariantTest3, "Unit::ShaderVariant::types text", "[SmokeFilter]")
{
    CHECK(ParseTypes("2d,2d,cube,-") == Types(TYPE_2D, TYPE_2D, TYPE_CUBE, TYPE_NONE));
    CHECK(ParseTypes("-,volume,-,2d") == Types(TYPE_NONE, TYPE_VOLUME, TYPE_NONE, TYPE_2D));
    CHECK(ParseTypes("2d,2d,cube") == INVALID_TYPES);
    CHECK(ParseTypes("2d,2d,cube,-,-") == INVALID_TYPES);
    CHECK(ParseTypes("2d,2d,ring,-") == INVALID_TYPES);
    CHECK(ParseTypes("") == INVALID_TYPES);
}
