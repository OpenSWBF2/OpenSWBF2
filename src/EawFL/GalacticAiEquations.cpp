#include "EawFL/GalacticAiEquations.h"

#include <ctype.h>
#include <stdlib.h>
#include <string.h>

#include <charconv>

#include "EawFL/EawCore.h"
#include "EawFL/FocNumbers.h"
#include "EawFL/FocVfs.h"
#include "EawFL/GalacticAiData.h"
#include "EawFL/GalacticAiPerception.h"
#include "EawFL/GalacticAutoResolve.h"
#include "EawFL/GalacticSim.h"
#include "EawFL/GalacticStory.h"
#include "EawFL/JsMath.h"

namespace
{
using GalacticAiEquations::kMaxEquations;
using GalacticAiEquations::kMaxExpanded;
using GalacticAiEquations::kMaxNesting;
using GalacticAiEquations::kNameSize;
using GalacticAiEquations::kNone;
using GalacticAiPerception::kNotReady;
using GalacticAiPerception::Params;

const unsigned int kMaxNodes = 131072;
const unsigned int kMaxLookups = 16384;
const unsigned int kMaxParams = 8192;
const unsigned int kMaxObjects = 32768;
const unsigned int kTextPool = 1024 * 1024;
const unsigned int kSlots = kMaxEquations * 2;
const unsigned int kMaxValues = kMaxExpanded + 1024;
const unsigned int kMaxFrames = kMaxEquations + 1024;
const unsigned int kMaxOperators = kMaxNesting * 4 + 8;
const unsigned int kChainSize = 256;
const unsigned int kScript = 0xFFFFFFFEu;

enum Kind
{
    kConstant,
    kNegate,
    kAdd,
    kSubtract,
    kMultiply,
    kDivide,
    kRandom,
    kEqual,
    kNotEqual,
    kLess,
    kLessEqual,
    kGreater,
    kGreaterEqual,
    kClamp,
    kFunction,
    kLookup,
    kOpenParen,
    kOpenClamp,
    kOpenBrace
};

struct Node
{
    unsigned int uKind;
    unsigned int uArg;
    double dValue;
};

struct Lookup
{
    unsigned int uToken;
    unsigned int uParams;
    unsigned int uName;
    bool bLogged;
};

struct Equation
{
    char acName[kNameSize];
    unsigned int uFirst;
    unsigned int uNodes;
    unsigned int uExpanded;
    bool bReady;
    bool bRefused;
};

struct Frame
{
    unsigned int uEquation;
    unsigned int uNode;
    unsigned int uSeed;
    bool bSeeded;
};

struct State
{
    unsigned int uEquations;
    unsigned int uNodes;
    unsigned int uLookups;
    unsigned int uParams;
    unsigned int uObjects;
    unsigned int uText;
    unsigned int uFrames;
    unsigned int uValues;
    FocDatabase::Node uProperties;
    Equation akEquations[kMaxEquations];
    unsigned int auSlots[kSlots];
    Node akNodes[kMaxNodes];
    Lookup akLookups[kMaxLookups];
    Params akParams[kMaxParams];
    FocDatabase::Object auObjects[kMaxObjects];
    char acText[kTextPool];
    Frame akFrames[kMaxFrames];
    double adValues[kMaxValues];
};

struct Operator
{
    unsigned int uKind;
    unsigned int uCommas;
};

struct Parser
{
    const char* pcName;
    const char* p;
    const char* pcEnd;
    const char* pcWhy;
    Operator akOperators[kMaxOperators];
    unsigned int uOperators;
    unsigned int uNesting;
    char acChain[kChainSize];
    char acParam[kChainSize];
    bool bText;
    bool bScriptNumber;
    unsigned int uValue;
    Params kParams;
    FocDatabase::Object auTypes[GalacticAiPerception::kMaxTypes];
    FocDatabase::Object auFactions[GalacticAiPerception::kMaxFactions];
};

State* spState;

bool Fail(Parser& kParser, const char* pcWhy)
{
    if (!kParser.pcWhy)
    {
        kParser.pcWhy = pcWhy;
    }
    return false;
}

unsigned int AddText(const char* pcText)
{
    const size_t uSize = strlen(pcText) + 1;
    if (uSize > kTextPool - spState->uText)
    {
        return kNone;
    }
    const unsigned int uText = spState->uText;
    memcpy(spState->acText + uText, pcText, uSize);
    spState->uText += (unsigned int)uSize;
    return uText;
}

bool Emit(Parser& kParser, unsigned int uKind, unsigned int uArg, double dValue)
{
    if (spState->uNodes >= kMaxNodes)
    {
        return Fail(kParser, "the node table is full");
    }
    Node& kNode = spState->akNodes[spState->uNodes++];
    kNode.uKind = uKind;
    kNode.uArg = uArg;
    kNode.dValue = dValue;
    return true;
}

unsigned int Precedence(unsigned int uKind)
{
    if (uKind >= kOpenParen)
    {
        return 0;
    }
    if (uKind == kNegate)
    {
        return 4;
    }
    if (uKind >= kMultiply && uKind <= kRandom)
    {
        return 3;
    }
    return uKind == kAdd || uKind == kSubtract ? 2 : 1;
}

bool Reduce(Parser& kParser, unsigned int uPrecedence)
{
    while (kParser.uOperators)
    {
        const unsigned int uKind = kParser.akOperators[kParser.uOperators - 1].uKind;
        if (Precedence(uKind) < uPrecedence)
        {
            return true;
        }
        --kParser.uOperators;
        kParser.uNesting -= uKind == kNegate ? 1 : 0;
        if (!Emit(kParser, uKind, 0, 0.0))
        {
            return false;
        }
    }
    return true;
}

bool Push(Parser& kParser, unsigned int uKind)
{
    const bool bNested = uKind == kNegate || uKind >= kOpenParen;
    if (bNested && kParser.uNesting >= kMaxNesting)
    {
        return Fail(kParser, "it nests deeper than 32 levels");
    }
    if (kParser.uOperators >= kMaxOperators)
    {
        return Fail(kParser, "it holds too many open operators");
    }
    kParser.uNesting += bNested ? 1 : 0;
    kParser.akOperators[kParser.uOperators].uKind = uKind;
    kParser.akOperators[kParser.uOperators++].uCommas = 0;
    return true;
}

void Skip(Parser& kParser)
{
    while (kParser.p < kParser.pcEnd && FocNumbers::IsSpace(*kParser.p))
    {
        ++kParser.p;
    }
}

bool Accept(Parser& kParser, char ch)
{
    Skip(kParser);
    if (kParser.p < kParser.pcEnd && *kParser.p == ch)
    {
        ++kParser.p;
        return true;
    }
    return false;
}

bool Starts(char ch)
{
    return (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') || ch == '_';
}

bool Word(Parser& kParser, char* acOut, size_t uUsed)
{
    Skip(kParser);
    if (kParser.p >= kParser.pcEnd || !Starts(*kParser.p))
    {
        return Fail(kParser, "a name is expected");
    }
    while (kParser.p < kParser.pcEnd && (Starts(*kParser.p) || (*kParser.p >= '0' && *kParser.p <= '9')))
    {
        if (uUsed + 1 >= kChainSize)
        {
            return Fail(kParser, "a name is too long");
        }
        const char ch = *kParser.p++;
        acOut[uUsed++] = ch >= 'a' && ch <= 'z' ? (char)(ch - 'a' + 'A') : ch;
    }
    acOut[uUsed] = 0;
    return true;
}

bool Until(Parser& kParser, char chEnd, char* acOut, size_t uSize)
{
    size_t uUsed = 0;
    while (kParser.p < kParser.pcEnd && *kParser.p != chEnd)
    {
        if (uUsed + 1 >= uSize)
        {
            return Fail(kParser, "a text is too long");
        }
        acOut[uUsed++] = *kParser.p++;
    }
    acOut[uUsed] = 0;
    if (kParser.p >= kParser.pcEnd)
    {
        return Fail(kParser, "a text is not closed");
    }
    ++kParser.p;
    return true;
}

unsigned int IndexOf(const char* const* ppcNames, unsigned int uNames, const char* pcText)
{
    for (unsigned int i = 0; pcText[0] && i < uNames; ++i)
    {
        if (_stricmp(pcText, ppcNames[i]) == 0)
        {
            return i;
        }
    }
    return kNone;
}

bool Convert(Parser& kParser, const char* pcConverter, const char* pcText, double* pdOut)
{
    static const char* const kapcLevels[] = {"Easy", "Normal", "Hard"};
    static const char* const kapcHardPoints[] = {
        "Engine",         "Shield_Generator",  "Gravity_Well",       "Fighter_Bay",    "Tractor_Beam", "Weapon_Laser",
        "Weapon_Missile", "Weapon_Torpedo",    "Weapon_Ion_Cannon",  "Weapon_Mass_Driver", "Weapon_Special", "",
        "Dummy_Art"};
    char acText[kNameSize];
    FocNumbers::Trim(pcText, acText, sizeof(acText));
    if (strcmp(pcConverter, "AIGOALCATEGORYTYPE") == 0)
    {
        const unsigned int uCategory = GalacticAiData::Category(acText);
        *pdOut = (double)uCategory;
        return uCategory != GalacticAiData::kNone;
    }
    if (strcmp(pcConverter, "DIFFICULTYLEVELTYPE") == 0)
    {
        const unsigned int uLevel = IndexOf(kapcLevels, _countof(kapcLevels), acText);
        *pdOut = (double)uLevel;
        return uLevel != kNone;
    }
    if (strcmp(pcConverter, "HARDPOINTTYPE") == 0)
    {
        const unsigned int uType = IndexOf(kapcHardPoints, _countof(kapcHardPoints), acText);
        *pdOut = uType != kNone ? (double)uType : 0.0;
        if (uType == kNone)
        {
            EawLog("galactic ai equation %s: the hard point type %s is unknown and reads 0", kParser.pcName, acText);
        }
        return true;
    }
    const bool bProperties = strcmp(pcConverter, "GAMEOBJECTPROPERTIESTYPE") == 0;
    if (!bProperties && strcmp(pcConverter, "GAMEOBJECTCATEGORYTYPE") != 0)
    {
        return false;
    }
    unsigned long long uBits = 0;
    char acName[kNameSize];
    const char* pcAt = pcText;
    while ((pcAt = FocNumbers::NextToken(pcAt, " |", acName, sizeof(acName))) != 0)
    {
        if (bProperties)
        {
            const FocDatabase::Node uNode = FocDatabase::NodeChild(spState->uProperties, acName);
            if (uNode == FocDatabase::kNone)
            {
                return false;
            }
            uBits |= _strtoui64(FocDatabase::NodeText(uNode), 0, 0);
            continue;
        }
        const unsigned long long uNamed = GalacticAutoResolve::CategoryMask(acName);
        if (!uNamed)
        {
            return false;
        }
        uBits |= uNamed;
    }
    *pdOut = (double)(long long)uBits;
    return true;
}

unsigned int Next(unsigned int& uSeed)
{
    uSeed = uSeed * 0x41C64E6Du + 0xBDFu;
    return (uSeed >> 10) & 0x7FFF;
}

double Uniform(double dA, double dB, unsigned int& uSeed)
{
    const float fA = JsMath::Fround(dA);
    const float fB = JsMath::Fround(dB);
    const float fLow = fB < fA ? fB : fA;
    const float fHigh = fB < fA ? fA : fB;
    const float fShare = JsMath::Fround((double)Next(uSeed) / 32767.0);
    const float fSpan = JsMath::Fround((double)fHigh - fLow);
    return JsMath::Fround((double)fLow + JsMath::Fround((double)fShare * fSpan));
}

bool Apply(unsigned int uKind, double* pdValues, unsigned int& uValues, unsigned int* puSeed)
{
    if (uKind == kNegate)
    {
        pdValues[uValues - 1] = -pdValues[uValues - 1];
        return true;
    }
    if (uKind == kClamp)
    {
        const double dHigh = pdValues[uValues - 1];
        const double dLow = pdValues[uValues - 2];
        double& dValue = pdValues[uValues - 3];
        uValues -= 2;
        dValue = dValue < dLow ? dLow : (dHigh < dValue ? dHigh : dValue);
        return !(dHigh < dLow);
    }
    const double dRight = pdValues[--uValues];
    double& dLeft = pdValues[uValues - 1];
    switch (uKind)
    {
    case kAdd:
        dLeft = dLeft + dRight;
        return true;
    case kSubtract:
        dLeft = dLeft - dRight;
        return true;
    case kMultiply:
        dLeft = dLeft * dRight;
        return true;
    case kDivide:
        if (dLeft == 0.0)
        {
            dLeft = 0.0;
            return true;
        }
        if (dRight == 0.0)
        {
            return false;
        }
        dLeft = dLeft / dRight;
        return true;
    case kRandom:
        if (!puSeed)
        {
            return false;
        }
        dLeft = Uniform(dLeft, dRight, *puSeed);
        return true;
    case kEqual:
        dLeft = dLeft == dRight ? 1.0 : 0.0;
        return true;
    case kNotEqual:
        dLeft = dLeft == dRight ? 0.0 : 1.0;
        return true;
    case kLess:
        dLeft = dLeft < dRight ? 1.0 : 0.0;
        return true;
    case kLessEqual:
        dLeft = dLeft <= dRight ? 1.0 : 0.0;
        return true;
    case kGreater:
        dLeft = dRight < dLeft ? 1.0 : 0.0;
        return true;
    case kGreaterEqual:
        dLeft = dRight <= dLeft ? 1.0 : 0.0;
        return true;
    }
    return false;
}

bool Fold(Parser& kParser, double* pdOut)
{
    double adValues[kMaxOperators];
    unsigned int uValues = 0;
    for (unsigned int i = kParser.uValue; i < spState->uNodes; ++i)
    {
        const Node& kNode = spState->akNodes[i];
        if (kNode.uKind == kConstant && uValues < kMaxOperators)
        {
            adValues[uValues++] = kNode.dValue;
        }
        else if (kNode.uKind >= kFunction || kNode.uKind == kConstant || !Apply(kNode.uKind, adValues, uValues, 0))
        {
            return Fail(kParser, "a parameter is not a constant");
        }
    }
    spState->uNodes = kParser.uValue;
    *pdOut = adValues[0];
    return JsMath::Finite(*pdOut) || Fail(kParser, "a parameter is not finite");
}

bool BindText(Parser& kParser, const char* pcText)
{
    Params& kParams = kParser.kParams;
    if (strcmp(kParser.acParam, "PARAMETER_TYPE") == 0)
    {
        if (kParams.uTypes >= GalacticAiPerception::kMaxTypes)
        {
            return Fail(kParser, "it lists more than 128 types");
        }
        kParser.auTypes[kParams.uTypes++] = FocDatabase::Find(FocDatabase::GameObjects, pcText);
    }
    else if (strcmp(kParser.acParam, "PARAMETER_FACTION") == 0)
    {
        if (kParams.uFactions >= GalacticAiPerception::kMaxFactions)
        {
            return Fail(kParser, "it lists more than 16 factions");
        }
        kParser.auFactions[kParams.uFactions++] = FocDatabase::Find(FocDatabase::Factions, pcText);
    }
    else if (strcmp(kParser.acParam, "PARAMETER_SCRIPT_STRING") == 0 && !kParams.pcString)
    {
        char acUpper[kNameSize];
        GalacticStory::Upper(pcText, acUpper, sizeof(acUpper));
        const unsigned int uText = AddText(acUpper);
        if (uText == kNone)
        {
            return Fail(kParser, "the text table is full");
        }
        kParams.pcString = spState->acText + uText;
    }
    return true;
}

bool BindNumber(Parser& kParser)
{
    double dValue = 0.0;
    if (!Fold(kParser, &dValue))
    {
        return false;
    }
    Params& kParams = kParser.kParams;
    const struct
    {
        const char* pcName;
        unsigned int uGiven;
        double* pdOut;
    } kakNumbers[] = {
        {"PARAMETER_COUNT", GalacticAiPerception::kGivenCount, &kParams.dCount},
        {"PARAMETER_LEVEL", GalacticAiPerception::kGivenLevel, &kParams.dLevel},
        {"PARAMETER_DIFFICULTY_LEVEL_TYPE", GalacticAiPerception::kGivenDifficulty, &kParams.dDifficulty},
        {"PARAMETER_ATTENUATOR", GalacticAiPerception::kGivenAttenuator, &kParams.dAttenuator},
        {"PARAMETER_ONLY_CONSIDER_COMPLETE", GalacticAiPerception::kGivenComplete, &kParams.dComplete},
        {"PARAMETER_CATEGORY", GalacticAiPerception::kGivenCategory, &kParams.dCategory},
    };
    for (const auto& kNumber : kakNumbers)
    {
        if (strcmp(kParser.acParam, kNumber.pcName) != 0)
        {
            continue;
        }
        kParams.uCategories += kNumber.uGiven == GalacticAiPerception::kGivenCategory ? 1 : 0;
        if (!(kParams.uGiven & kNumber.uGiven))
        {
            kParams.uGiven |= kNumber.uGiven;
            *kNumber.pdOut = dValue;
        }
        return true;
    }
    if (strcmp(kParser.acParam, "PARAMETER_TYPE") == 0 || strcmp(kParser.acParam, "PARAMETER_FACTION") == 0)
    {
        return Fail(kParser, "a type or faction parameter needs a text");
    }
    kParser.bScriptNumber = kParser.bScriptNumber || strcmp(kParser.acParam, "PARAMETER_SCRIPT_NUMBER") == 0;
    return true;
}

bool SameParams(const Params& kA, const Params& kB)
{
    return kA.uTypes == kB.uTypes && kA.uFactions == kB.uFactions && kA.uGiven == kB.uGiven &&
           kA.uCategories == kB.uCategories && kA.dCategory == kB.dCategory && kA.dCount == kB.dCount &&
           kA.dLevel == kB.dLevel && kA.dDifficulty == kB.dDifficulty && kA.dAttenuator == kB.dAttenuator &&
           kA.dComplete == kB.dComplete && (kA.pcString == 0) == (kB.pcString == 0) &&
           (!kA.pcString || strcmp(kA.pcString, kB.pcString) == 0) &&
           (!kA.uTypes || memcmp(kA.puTypes, kB.puTypes, kA.uTypes * sizeof(kA.puTypes[0])) == 0) &&
           (!kA.uFactions || memcmp(kA.puFactions, kB.puFactions, kA.uFactions * sizeof(kA.puFactions[0])) == 0);
}

unsigned int Intern(Parser& kParser)
{
    Params kParams = kParser.kParams;
    kParams.puTypes = kParser.auTypes;
    kParams.puFactions = kParser.auFactions;
    for (unsigned int i = 0; i < spState->uParams; ++i)
    {
        if (SameParams(spState->akParams[i], kParams))
        {
            return i;
        }
    }
    if (spState->uParams >= kMaxParams || kParams.uTypes + kParams.uFactions > kMaxObjects - spState->uObjects)
    {
        Fail(kParser, "the parameter table is full");
        return kNone;
    }
    FocDatabase::Object* const puObjects = spState->auObjects + spState->uObjects;
    memcpy(puObjects, kParser.auTypes, kParams.uTypes * sizeof(puObjects[0]));
    memcpy(puObjects + kParams.uTypes, kParser.auFactions, kParams.uFactions * sizeof(puObjects[0]));
    kParams.puTypes = puObjects;
    kParams.puFactions = puObjects + kParams.uTypes;
    spState->uObjects += kParams.uTypes + kParams.uFactions;
    spState->akParams[spState->uParams] = kParams;
    return spState->uParams++;
}

unsigned int AddLookup(unsigned int uToken, unsigned int uParams, unsigned int uName)
{
    if (spState->uLookups >= kMaxLookups || uName == kNone)
    {
        return kNone;
    }
    Lookup& kLookup = spState->akLookups[spState->uLookups];
    kLookup.uToken = uToken;
    kLookup.uParams = uParams;
    kLookup.uName = uName;
    kLookup.bLogged = false;
    return spState->uLookups++;
}

bool FinishLookup(Parser& kParser)
{
    static const char kacEvaluate[] = ".EVALUATE";
    const size_t uEnd = sizeof(kacEvaluate) - 1;
    char* const pcChain = kParser.acChain;
    const size_t uLength = strlen(pcChain);
    const bool bEvaluate = uLength > uEnd && strcmp(pcChain + uLength - uEnd, kacEvaluate) == 0;
    const bool bFunction = bEvaluate && strncmp(pcChain, "FUNCTION_", 9) == 0;
    const bool bScript = bEvaluate && strncmp(pcChain, "SCRIPT_", 7) == 0;
    if (bFunction || bScript)
    {
        pcChain[uLength - uEnd] = 0;
    }
    if (bFunction)
    {
        if (strlen(pcChain + 9) >= kNameSize)
        {
            return Fail(kParser, "a name is too long");
        }
        const unsigned int uName = AddText(pcChain + 9);
        return uName != kNone ? Emit(kParser, kFunction, uName, 0.0) : Fail(kParser, "the text table is full");
    }
    const unsigned int uToken =
        !bScript ? GalacticAiPerception::Find(pcChain) : (kParser.bScriptNumber ? kNotReady : kScript);
    const unsigned int uParams = Intern(kParser);
    if (uParams == kNone)
    {
        return false;
    }
    const unsigned int uLookup = AddLookup(uToken, uParams, AddText(bScript ? pcChain + 7 : pcChain));
    return uLookup != kNone ? Emit(kParser, kLookup, uLookup, 0.0) : Fail(kParser, "the token table is full");
}

bool Parameter(Parser& kParser)
{
    kParser.uValue = spState->uNodes;
    kParser.bText = false;
    if (!Word(kParser, kParser.acParam, 0))
    {
        return false;
    }
    if (!Accept(kParser, '='))
    {
        return Fail(kParser, "'=' is expected");
    }
    if (Accept(kParser, '"'))
    {
        char acText[kNameSize];
        kParser.bText = true;
        return Until(kParser, '"', acText, sizeof(acText)) && BindText(kParser, acText);
    }
    return true;
}

bool Identifier(Parser& kParser, bool* pbOperand)
{
    const bool bInside = kParser.acParam[0] != 0;
    char acInner[kChainSize];
    char* const pcChain = bInside ? acInner : kParser.acChain;
    if (!Word(kParser, pcChain, 0))
    {
        return false;
    }
    bool bSingle = true;
    while (Accept(kParser, '.'))
    {
        bSingle = false;
        const size_t uUsed = strlen(pcChain);
        if (uUsed + 2 >= kChainSize)
        {
            return Fail(kParser, "a name is too long");
        }
        pcChain[uUsed] = '.';
        if (!Word(kParser, pcChain, uUsed + 1))
        {
            return false;
        }
    }
    if (bSingle && Accept(kParser, '('))
    {
        *pbOperand = true;
        return strcmp(pcChain, "CLAMP") == 0 ? Push(kParser, kOpenClamp)
                                             : Fail(kParser, "it calls an unknown function");
    }
    if (bSingle && Accept(kParser, '['))
    {
        char acText[kChainSize];
        double dValue = 0.0;
        if (!Until(kParser, ']', acText, sizeof(acText)))
        {
            return false;
        }
        return Convert(kParser, pcChain, acText, &dValue) ? Emit(kParser, kConstant, 0, dValue)
                                                          : Fail(kParser, "a converter does not know its text");
    }
    if (bInside)
    {
        return Fail(kParser, "a parameter is not a constant");
    }
    memset(&kParser.kParams, 0, sizeof(kParser.kParams));
    kParser.bScriptNumber = false;
    if (!Accept(kParser, '{') || Accept(kParser, '}'))
    {
        return FinishLookup(kParser);
    }
    if (!Push(kParser, kOpenBrace) || !Parameter(kParser))
    {
        return false;
    }
    *pbOperand = !kParser.bText;
    return true;
}

unsigned int Binary(Parser& kParser)
{
    const char ch = *kParser.p++;
    const bool bEqual = kParser.p < kParser.pcEnd && *kParser.p == '=';
    if (bEqual && strchr("=!<>", ch))
    {
        ++kParser.p;
        return ch == '=' ? kEqual : ch == '!' ? kNotEqual : ch == '<' ? kLessEqual : kGreaterEqual;
    }
    switch (ch)
    {
    case '+':
        return kAdd;
    case '-':
        return kSubtract;
    case '*':
        return kMultiply;
    case '/':
        return kDivide;
    case '#':
        return kRandom;
    case '<':
        return kLess;
    case '>':
        return kGreater;
    }
    return kNone;
}

bool Close(Parser& kParser, unsigned int uKind)
{
    if (!Reduce(kParser, 1))
    {
        return false;
    }
    if (!kParser.uOperators || kParser.akOperators[kParser.uOperators - 1].uKind != uKind)
    {
        return Fail(kParser, "a bracket does not match");
    }
    --kParser.uOperators;
    --kParser.uNesting;
    return true;
}

bool Comma(Parser& kParser, bool* pbOperand)
{
    if (!Reduce(kParser, 1))
    {
        return false;
    }
    Operator* const pTop = kParser.uOperators ? &kParser.akOperators[kParser.uOperators - 1] : 0;
    if (pTop && pTop->uKind == kOpenClamp && pTop->uCommas < 2)
    {
        ++pTop->uCommas;
        *pbOperand = true;
        return true;
    }
    if (!pTop || pTop->uKind != kOpenBrace)
    {
        return Fail(kParser, "a comma stands alone");
    }
    if ((!kParser.bText && !BindNumber(kParser)) || !Parameter(kParser))
    {
        return false;
    }
    *pbOperand = !kParser.bText;
    return true;
}

bool After(Parser& kParser, bool* pbOperand)
{
    const char ch = *kParser.p;
    if (ch == ')')
    {
        ++kParser.p;
        if (!Reduce(kParser, 1))
        {
            return false;
        }
        const Operator* const pTop = kParser.uOperators ? &kParser.akOperators[kParser.uOperators - 1] : 0;
        if (!pTop || pTop->uKind != kOpenClamp)
        {
            return Close(kParser, kOpenParen);
        }
        if (pTop->uCommas != 2)
        {
            return Fail(kParser, "clamp needs three values");
        }
        return Close(kParser, kOpenClamp) && Emit(kParser, kClamp, 0, 0.0);
    }
    if (ch == '}')
    {
        ++kParser.p;
        if (!Close(kParser, kOpenBrace) || (!kParser.bText && !BindNumber(kParser)))
        {
            return false;
        }
        kParser.acParam[0] = 0;
        return FinishLookup(kParser);
    }
    if (ch == ',')
    {
        ++kParser.p;
        return Comma(kParser, pbOperand);
    }
    const unsigned int uKind = Binary(kParser);
    if (uKind == kNone || (kParser.acParam[0] && kParser.bText))
    {
        return Fail(kParser, "an operator is expected");
    }
    *pbOperand = true;
    return Reduce(kParser, Precedence(uKind)) && Push(kParser, uKind);
}

bool Operand(Parser& kParser, bool* pbOperand)
{
    const char ch = *kParser.p;
    if (ch == '(' || ch == '-')
    {
        ++kParser.p;
        *pbOperand = true;
        return Push(kParser, ch == '(' ? kOpenParen : kNegate);
    }
    if ((ch >= '0' && ch <= '9') || ch == '.')
    {
        double dValue = 0.0;
        const std::from_chars_result kResult = std::from_chars(kParser.p, kParser.pcEnd, dValue);
        if (kResult.ec != std::errc())
        {
            return Fail(kParser, "a number cannot be read");
        }
        kParser.p = kResult.ptr;
        return Emit(kParser, kConstant, 0, dValue);
    }
    return Starts(ch) ? Identifier(kParser, pbOperand) : Fail(kParser, "a value is expected");
}

bool Parse(Parser& kParser)
{
    if ((size_t)(kParser.pcEnd - kParser.p) > GalacticAiEquations::kMaxText)
    {
        return Fail(kParser, "its text is longer than 65536 characters");
    }
    bool bOperand = true;
    for (Skip(kParser); kParser.p < kParser.pcEnd; Skip(kParser))
    {
        const bool bWanted = bOperand;
        bOperand = false;
        if (bWanted ? !Operand(kParser, &bOperand) : !After(kParser, &bOperand))
        {
            return false;
        }
    }
    if (bOperand || !Reduce(kParser, 1) || kParser.uOperators)
    {
        return Fail(kParser, "it ends too early");
    }
    return true;
}

unsigned int* Slot(const char* pcName)
{
    char acUpper[kNameSize];
    GalacticStory::Upper(pcName, acUpper, sizeof(acUpper));
    unsigned int uSlot = GalacticStory::NameKey(acUpper) % kSlots;
    while (spState->auSlots[uSlot] && _stricmp(spState->akEquations[spState->auSlots[uSlot] - 1].acName, acUpper) != 0)
    {
        uSlot = (uSlot + 1) % kSlots;
    }
    return &spState->auSlots[uSlot];
}

void Add(const char* pcName, const char* pcText, const char* pcEnd)
{
    unsigned int* const puSlot = Slot(pcName);
    if (*puSlot)
    {
        return;
    }
    if (spState->uEquations >= kMaxEquations)
    {
        EawLog("galactic ai equation %s: refused, more than %u equations", pcName, kMaxEquations);
        return;
    }
    const unsigned int uNodes = spState->uNodes;
    const unsigned int uLookups = spState->uLookups;
    Parser kParser = {};
    kParser.pcName = pcName;
    kParser.p = pcText;
    kParser.pcEnd = pcEnd;
    Equation& kEquation = spState->akEquations[spState->uEquations];
    strcpy_s(kEquation.acName, pcName);
    *puSlot = ++spState->uEquations;
    kEquation.bRefused = !Parse(kParser);
    if (kEquation.bRefused)
    {
        spState->uNodes = uNodes;
        spState->uLookups = uLookups;
        EawLog("galactic ai equation %s: refused, %s", pcName, kParser.pcWhy);
    }
    kEquation.uFirst = uNodes;
    kEquation.uNodes = spState->uNodes - uNodes;
}

size_t Strip(char* pcText, size_t uSize)
{
    size_t uOut = 0;
    size_t i = 0;
    while (i < uSize)
    {
        const bool bComment = uSize - i >= 4 && memcmp(pcText + i, "<!--", 4) == 0;
        if (!bComment && !(uSize - i >= 2 && memcmp(pcText + i, "<?", 2) == 0))
        {
            pcText[uOut++] = pcText[i] ? pcText[i] : ' ';
            ++i;
            continue;
        }
        const char* const pcClose = bComment ? "-->" : "?>";
        const size_t uClose = strlen(pcClose);
        i += bComment ? 4 : 2;
        while (i < uSize && (uSize - i < uClose || memcmp(pcText + i, pcClose, uClose) != 0))
        {
            ++i;
        }
        i += i < uSize ? uClose : 0;
    }
    return uOut;
}

struct Visit
{
    unsigned int auIndex[kMaxEquations];
    unsigned int auLow[kMaxEquations];
    unsigned int auNode[kMaxEquations];
    unsigned int auOpen[kMaxEquations];
    unsigned int auCalls[kMaxEquations];
    bool abOpen[kMaxEquations];
    unsigned int uVisited;
    unsigned int uOpen;
};

void Refuse(Equation& kEquation, const char* pcWhy)
{
    kEquation.bRefused = true;
    EawLog("galactic ai equation %s: refused, %s", kEquation.acName, pcWhy);
}

void Measure(Equation& kEquation)
{
    unsigned int uExpanded = kEquation.uNodes;
    kEquation.bReady = true;
    for (unsigned int i = 0; i < kEquation.uNodes; ++i)
    {
        const Node& kNode = spState->akNodes[kEquation.uFirst + i];
        if (kNode.uKind == kLookup)
        {
            kEquation.bReady = kEquation.bReady && spState->akLookups[kNode.uArg].uToken != kNotReady;
        }
        else if (kNode.uKind == kFunction)
        {
            const Equation& kOther = spState->akEquations[kNode.uArg];
            kEquation.bReady = kEquation.bReady && !kOther.bRefused && kOther.bReady;
            uExpanded += kOther.bRefused ? 0 : kOther.uExpanded;
        }
        uExpanded = uExpanded > kMaxExpanded ? kMaxExpanded + 1 : uExpanded;
    }
    kEquation.uExpanded = uExpanded;
    if (uExpanded > kMaxExpanded)
    {
        Refuse(kEquation, "it grows past 65536 steps with the equations it uses");
    }
}

void CloseGroup(Visit& kVisit, unsigned int uEquation)
{
    Equation& kEquation = spState->akEquations[uEquation];
    bool bCycle = kVisit.auOpen[kVisit.uOpen - 1] != uEquation;
    for (unsigned int i = 0; i < kEquation.uNodes && !bCycle; ++i)
    {
        const Node& kNode = spState->akNodes[kEquation.uFirst + i];
        bCycle = kNode.uKind == kFunction && kNode.uArg == uEquation;
    }
    unsigned int uTop = kNone;
    while (uTop != uEquation)
    {
        uTop = kVisit.auOpen[--kVisit.uOpen];
        kVisit.abOpen[uTop] = false;
        if (bCycle)
        {
            Refuse(spState->akEquations[uTop], "it is part of a cycle");
        }
    }
    if (!bCycle && !kEquation.bRefused)
    {
        Measure(kEquation);
    }
}

void Walk(Visit& kVisit, unsigned int uRoot)
{
    unsigned int uCalls = 0;
    kVisit.auCalls[uCalls++] = uRoot;
    while (uCalls)
    {
        const unsigned int uEquation = kVisit.auCalls[uCalls - 1];
        const Equation& kEquation = spState->akEquations[uEquation];
        if (!kVisit.auIndex[uEquation])
        {
            kVisit.auIndex[uEquation] = kVisit.auLow[uEquation] = ++kVisit.uVisited;
            kVisit.auOpen[kVisit.uOpen++] = uEquation;
            kVisit.abOpen[uEquation] = true;
        }
        unsigned int uNext = kNone;
        for (unsigned int& uNode = kVisit.auNode[uEquation]; uNode < kEquation.uNodes; ++uNode)
        {
            const Node& kNode = spState->akNodes[kEquation.uFirst + uNode];
            if (kNode.uKind != kFunction)
            {
                continue;
            }
            if (!kVisit.auIndex[kNode.uArg])
            {
                uNext = kNode.uArg;
                break;
            }
            if (kVisit.abOpen[kNode.uArg] && kVisit.auLow[kNode.uArg] < kVisit.auLow[uEquation])
            {
                kVisit.auLow[uEquation] = kVisit.auLow[kNode.uArg];
            }
        }
        if (uNext != kNone)
        {
            kVisit.auCalls[uCalls++] = uNext;
            continue;
        }
        if (kVisit.auLow[uEquation] == kVisit.auIndex[uEquation])
        {
            CloseGroup(kVisit, uEquation);
        }
        --uCalls;
    }
}

bool Missing(Node& kNode, const char* pcName)
{
    kNode.uKind = kLookup;
    kNode.uArg = AddLookup(kNotReady, 0, AddText(pcName));
    return kNode.uArg != kNone;
}

bool NotReady(Lookup& kLookup, const char* pcEquation)
{
    if (!kLookup.bLogged)
    {
        kLookup.bLogged = true;
        EawLog("galactic ai equation %s: %s is not ready, the equation fails", pcEquation,
               spState->acText + kLookup.uName);
    }
    return false;
}

unsigned int SeedOf(const Equation& kEquation, int iPlayer, int iTarget)
{
    return GalacticSim::Seed() + ((unsigned int)iPlayer + 1) * 0x83u + 0x12345678u +
           GalacticStory::NameKey(kEquation.acName) +
           GalacticStory::NameKey(iTarget >= 0 ? GalacticSim::PlanetName((unsigned int)iTarget) : "");
}

bool Enter(unsigned int uEquation)
{
    if (spState->uFrames >= kMaxFrames)
    {
        return false;
    }
    Frame& kFrame = spState->akFrames[spState->uFrames++];
    kFrame.uEquation = uEquation;
    kFrame.uNode = 0;
    kFrame.bSeeded = false;
    return true;
}

GalacticAi::Answer ReadLookup(Lookup& kLookup, const Equation& kEquation, int iPlayer, int iTarget, double* pdOut)
{
    const Params& kParams = spState->akParams[kLookup.uParams];
    if (kLookup.uToken == kScript)
    {
        return GalacticAi::Evaluate(spState->acText + kLookup.uName, iPlayer, iTarget,
                                    kParams.pcString ? kParams.pcString : "", pdOut);
    }
    const bool bRead = kLookup.uToken == kNotReady
                           ? NotReady(kLookup, kEquation.acName)
                           : GalacticAiPerception::Read(kLookup.uToken, kLookup.uParams, kParams, iPlayer, iTarget,
                                                        pdOut);
    return bRead ? GalacticAi::kAnswerDone : GalacticAi::kAnswerFailed;
}
}

bool GalacticAiEquations::Begin()
{
    End();
    spState = (State*)EawAlloc(sizeof(State));
    if (!spState)
    {
        return false;
    }
    memset(spState, 0, sizeof(State));
    spState->uProperties = FocDatabase::FileRoot("DATA\\XML\\ENUM\\GAMEOBJECTPROPERTIESTYPE.XML");
    spState->uParams = 1;
    return true;
}

void GalacticAiEquations::End()
{
    EawFree(spState);
    spState = 0;
}

void GalacticAiEquations::LoadFile(const char* pcKey)
{
    size_t uSize = 0;
    char* const pcFile = (char*)FocVfs::Read(pcKey, &uSize);
    if (!pcFile)
    {
        EawLog("galactic ai: %s cannot be read", pcKey);
        return;
    }
    char* const pcText = (char*)EawAlloc(uSize + 1);
    if (!pcText)
    {
        EawLog("galactic ai: no memory to read %s", pcKey);
        FocVfs::Free(pcFile);
        return;
    }
    memcpy(pcText, pcFile, uSize);
    FocVfs::Free(pcFile);
    pcText[Strip(pcText, uSize)] = 0;
    const char* const pcRoot = strchr(pcText, '<');
    const char* pcAt = pcRoot ? strchr(pcRoot, '>') : 0;
    while (pcAt && (pcAt = strchr(pcAt, '<')) != 0 && pcAt[1] != '/')
    {
        const char* const pcOpen = strchr(pcAt, '>');
        const size_t uName = pcOpen ? (size_t)(pcOpen - pcAt - 1) : 0;
        if (!uName || uName >= kNameSize)
        {
            EawLog("galactic ai: %s has a malformed equation name, the rest of it is refused", pcKey);
            break;
        }
        char acName[kNameSize];
        char acClose[kNameSize + 4];
        memcpy(acName, pcAt + 1, uName);
        acName[uName] = 0;
        sprintf_s(acClose, "</%s>", acName);
        const char* const pcEnd = strstr(pcOpen, acClose);
        if (!pcEnd)
        {
            EawLog("galactic ai: %s does not close %s, the rest of it is refused", pcKey, acName);
            break;
        }
        Add(acName, pcOpen + 1, pcEnd);
        pcAt = pcEnd + strlen(acClose);
    }
    EawFree(pcText);
}

bool GalacticAiEquations::Finish()
{
    Visit* const pVisit = (Visit*)EawAlloc(sizeof(Visit));
    if (!pVisit)
    {
        return false;
    }
    memset(pVisit, 0, sizeof(Visit));
    bool bFits = true;
    for (unsigned int i = 0; i < spState->uNodes; ++i)
    {
        Node& kNode = spState->akNodes[i];
        if (kNode.uKind != kFunction)
        {
            continue;
        }
        const char* const pcName = spState->acText + kNode.uArg;
        const unsigned int uSlot = *Slot(pcName);
        if (uSlot)
        {
            kNode.uArg = uSlot - 1;
        }
        else
        {
            bFits = Missing(kNode, pcName) && bFits;
        }
    }
    for (unsigned int i = 0; bFits && i < spState->uEquations; ++i)
    {
        if (!pVisit->auIndex[i])
        {
            Walk(*pVisit, i);
        }
    }
    EawFree(pVisit);
    for (unsigned int i = 0; bFits && i < spState->uNodes; ++i)
    {
        Node& kNode = spState->akNodes[i];
        if (kNode.uKind == kFunction && spState->akEquations[kNode.uArg].bRefused)
        {
            bFits = Missing(kNode, spState->akEquations[kNode.uArg].acName);
        }
    }
    if (!bFits)
    {
        EawLog("galactic ai: the equation tables are full, every equation is refused");
        spState->uEquations = 0;
    }
    return true;
}

unsigned int GalacticAiEquations::Count()
{
    return spState ? spState->uEquations : 0;
}

const char* GalacticAiEquations::Name(unsigned int uEquation)
{
    return spState->akEquations[uEquation].acName;
}

unsigned int GalacticAiEquations::Expanded(unsigned int uEquation)
{
    return spState->akEquations[uEquation].bRefused ? 0 : spState->akEquations[uEquation].uExpanded;
}

bool GalacticAiEquations::Ready(unsigned int uEquation)
{
    return !spState->akEquations[uEquation].bRefused && spState->akEquations[uEquation].bReady;
}

unsigned int GalacticAiEquations::Find(const char* pcName)
{
    if (!Count() || !pcName || strlen(pcName) >= kNameSize)
    {
        return kNone;
    }
    const unsigned int uSlot = *Slot(pcName);
    return uSlot && !spState->akEquations[uSlot - 1].bRefused ? uSlot - 1 : kNone;
}

GalacticAiEquations::Value GalacticAiEquations::Evaluate(unsigned int uEquation, int iPlayer, int iTarget)
{
    Value kOut = {GalacticAi::kAnswerFailed, 0.0, 0};
    if (uEquation >= Count() || spState->akEquations[uEquation].bRefused || iPlayer < 0 ||
        iPlayer >= (int)GalacticSim::Players() || iTarget >= (int)GalacticSim::Planets())
    {
        return kOut;
    }
    const unsigned int uFrames = spState->uFrames;
    const unsigned int uValues = spState->uValues;
    bool bGoes = Enter(uEquation);
    while (bGoes && spState->uFrames > uFrames)
    {
        Frame& kFrame = spState->akFrames[spState->uFrames - 1];
        const Equation& kEquation = spState->akEquations[kFrame.uEquation];
        if (kFrame.uNode == kEquation.uNodes)
        {
            --spState->uFrames;
            continue;
        }
        const Node& kNode = spState->akNodes[kEquation.uFirst + kFrame.uNode++];
        ++kOut.uWork;
        if (kNode.uKind == kFunction)
        {
            bGoes = Enter(kNode.uArg);
            continue;
        }
        if (kNode.uKind != kConstant && kNode.uKind != kLookup)
        {
            if (kNode.uKind == kRandom && !kFrame.bSeeded)
            {
                kFrame.bSeeded = true;
                kFrame.uSeed = SeedOf(kEquation, iPlayer, iTarget);
            }
            bGoes = Apply(kNode.uKind, spState->adValues, spState->uValues, &kFrame.uSeed);
            continue;
        }
        double dValue = kNode.dValue;
        if (kNode.uKind == kLookup)
        {
            Lookup& kLookup = spState->akLookups[kNode.uArg];
            const unsigned int uBefore = GalacticAiPerception::Work();
            kOut.eAnswer = ReadLookup(kLookup, kEquation, iPlayer, iTarget, &dValue);
            kOut.uWork += kLookup.uToken == kScript ? 0 : GalacticAiPerception::Work() - uBefore;
            bGoes = kOut.eAnswer == GalacticAi::kAnswerDone;
        }
        bGoes = bGoes && spState->uValues < kMaxValues;
        if (bGoes)
        {
            spState->adValues[spState->uValues++] = dValue;
        }
    }
    if (bGoes)
    {
        kOut.eAnswer = GalacticAi::kAnswerDone;
        kOut.dValue = spState->adValues[uValues];
    }
    else if (kOut.eAnswer != GalacticAi::kAnswerLater)
    {
        kOut.eAnswer = GalacticAi::kAnswerFailed;
    }
    spState->uFrames = uFrames;
    spState->uValues = uValues;
    return kOut;
}
