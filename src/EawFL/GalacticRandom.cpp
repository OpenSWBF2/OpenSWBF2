#include "EawFL/GalacticRandom.h"

#include "EawFL/JsMath.h"

namespace
{
unsigned int suState;
unsigned int suDraws;
}

void GalacticRandom::Seed(unsigned int uSeed)
{
    suState = uSeed;
    suDraws = 0;
}

void GalacticRandom::Restore(unsigned int uState, unsigned int uDraws)
{
    suState = uState;
    suDraws = uDraws;
}

unsigned int GalacticRandom::State()
{
    return suState;
}

unsigned int GalacticRandom::Next()
{
    suState = JsMath::Imul(suState, 1103515245u) + 3039u;
    ++suDraws;
    return (suState >> 10) & 32767u;
}

unsigned int GalacticRandom::Index(unsigned int uCount)
{
    if (uCount <= 1)
    {
        return 0;
    }
    const unsigned int uMax = uCount - 1 < 32766u ? uCount - 1 : 32766u;
    unsigned int uMask = 1;
    while (uMask < uMax)
    {
        uMask = (uMask << 1) | 1;
    }
    unsigned int uIndex;
    do
    {
        uIndex = Next() & uMask;
    } while (uIndex > uMax);
    return uIndex;
}

int GalacticRandom::Integer(double dA, double dB)
{
    const double dLo = JsMath::Trunc(dA < dB ? dA : dB);
    const double dCount = JsMath::Trunc(dA < dB ? dB : dA) - dLo + 1.0;
    const unsigned int uCount = dCount >= 32767.0 ? 32767u : (dCount > 1.0 ? (unsigned int)dCount : 1u);
    return JsMath::ClampedInt(dLo + (double)Index(uCount));
}

float GalacticRandom::Float(float fA, float fB)
{
    const float fLo = fA < fB ? fA : fB;
    const float fHi = fA < fB ? fB : fA;
    const float fFraction = JsMath::Fround(Next() / 32767.0);
    return JsMath::Fround(fLo + JsMath::Fround(JsMath::Fround(fHi - fLo) * fFraction));
}

int GalacticRandom::Sample(const float* pfWeights, unsigned int uCount)
{
    float fTotal = 0.0f;
    for (unsigned int i = 0; i < uCount; ++i)
    {
        if (!JsMath::Finite(pfWeights[i]))
        {
            return -1;
        }
        fTotal += pfWeights[i] > 0.0f ? pfWeights[i] : 0.0f;
    }
    if (!(fTotal > 0.0f) || !JsMath::Finite(fTotal))
    {
        return -1;
    }
    const float fDraw = Float(0.0f, fTotal);
    float fSum = 0.0f;
    int iChosen = -1;
    for (unsigned int i = 0; i < uCount; ++i)
    {
        if (!(pfWeights[i] > 0.0f))
        {
            continue;
        }
        iChosen = (int)i;
        fSum += pfWeights[i];
        if (fSum >= fDraw)
        {
            break;
        }
    }
    return iChosen;
}

unsigned int GalacticRandom::Draws()
{
    return suDraws;
}
