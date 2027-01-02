#pragma once

namespace GalacticRandom
{
void Seed(unsigned int uSeed);
void Restore(unsigned int uState, unsigned int uDraws);
unsigned int State();
unsigned int Next();
unsigned int Index(unsigned int uCount);
int Integer(double dA, double dB);
float Float(float fA, float fB);
int Sample(const float* pfWeights, unsigned int uCount);
unsigned int Draws();
}
