#include "unit/galactic_testing.h"

#include <limits>
#include <string.h>

#include "EawFL/EawCore.h"
#include "EawFL/FocAlo.h"

using namespace GalacticTesting;

namespace
{
const unsigned int kLifetime = 0x0f;
const unsigned int kDelay = 0x24;
const unsigned int kRate = 0x2a;

std::string Word(unsigned int u)
{
    return std::string((const char*)&u, 4);
}

std::string Word(float f)
{
    return std::string((const char*)&f, 4);
}

std::string Chunk(unsigned int uId, const std::string& sBody, bool bParent)
{
    return Word(uId) + Word((unsigned int)sBody.size() | (bParent ? 0x80000000u : 0u)) + sBody;
}

bool Accepts(unsigned int uField, const std::string& sValue)
{
    const std::string sMini = std::string(1, (char)uField) + (char)sValue.size() + sValue;
    const std::string sEmitter = Chunk(0x700, Chunk(0x02, sMini, false), true);
    const std::string sFile = Chunk(0x900, Chunk(0x800, sEmitter, true), true);
    void* const pFile = EawAlloc(sFile.size());
    REQUIRE(pFile);
    memcpy(pFile, sFile.data(), sFile.size());
    FocAlo::Model kModel;
    const bool bLoaded = FocAlo::Parse(pFile, sFile.size(), "test.alo", &kModel);
    CHECK(kModel.uEmitters == (bLoaded ? 1u : 0u));
    FocAlo::Free(&kModel);
    return bLoaded;
}
}

TEST_CASE_NAMED(FGalacticParticlesRange, "Unit::GalacticParticles::emitters with unbounded values are refused", "[EngineFilter]")
{
    const float fInfinity = std::numeric_limits<float>::infinity();
    CHECK(Accepts(kDelay, Word(4.5f)));
    CHECK(Accepts(kLifetime, Word(60.0f)));
    CHECK(Accepts(kRate, Word(3500u)));
    CHECK(!Accepts(kDelay, Word(-1.0e30f)));
    CHECK(!Accepts(kDelay, Word(-1.0f)));
    CHECK(!Accepts(kDelay, Word(-fInfinity)));
    CHECK(!Accepts(kDelay, Word(std::numeric_limits<float>::quiet_NaN())));
    CHECK(!Accepts(kLifetime, Word(fInfinity)));
    CHECK(!Accepts(kRate, Word(0xFFFFFFFFu)));
}

TEST_CASE_NAMED(FGalacticParticlesStock, "Unit::GalacticParticles::stock corruption models load", "[EngineFilter]")
{
    Conquest kConquest("Sandbox_Gateways_Underworld");
    const char* const apcModels[] = {"p_planet_corrupt.alo", "p_planet_corrupt2.alo", "p_planet_corrupt_large.alo"};
    for (const char* pcModel : apcModels)
    {
        CAPTURE(pcModel);
        char acKey[192];
        FocAlo::Model kModel;
        REQUIRE(FocAlo::Resolve(pcModel, acKey, sizeof(acKey)));
        REQUIRE(FocAlo::Load(acKey, &kModel));
        CHECK(kModel.bParticle);
        CHECK(kModel.uEmitters > 0);
        FocAlo::Free(&kModel);
    }
}
