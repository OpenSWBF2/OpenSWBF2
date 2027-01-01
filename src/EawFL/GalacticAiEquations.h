#pragma once

#include <stddef.h>

#include "EawFL/GalacticAi.h"

namespace GalacticAiEquations
{
const unsigned int kNone = 0xFFFFFFFFu;
const unsigned int kNameSize = 128;
const unsigned int kMaxEquations = 4096;
const unsigned int kMaxNesting = 32;
const unsigned int kMaxText = 64 * 1024;
const unsigned int kMaxExpanded = 65536;

struct Value
{
    GalacticAi::Answer eAnswer;
    double dValue;
    unsigned int uWork;
};

bool Begin();
void End();
void LoadFile(const char* pcKey);
bool Finish();
unsigned int Count();
const char* Name(unsigned int uEquation);
unsigned int Expanded(unsigned int uEquation);
bool Ready(unsigned int uEquation);
unsigned int Find(const char* pcName);
Value Evaluate(unsigned int uEquation, int iPlayer, int iTarget);
}
