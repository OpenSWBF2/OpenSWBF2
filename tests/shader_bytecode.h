#pragma once

#include <stddef.h>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace ShaderBytecode
{

enum
{
    REG_TEMP = 0,
    REG_INPUT = 1,
    REG_CONST = 2,
    REG_ADDR_OR_TEXTURE = 3,
    REG_RASTOUT = 4,
    REG_ATTROUT = 5,
    REG_TEXCRDOUT_OR_OUTPUT = 6,
    REG_COLOROUT = 8,
    REG_DEPTHOUT = 9,
    REG_SAMPLER = 10
};

enum
{
    OP_DCL = 31,
    OP_TEXCOORD = 64,
    OP_TEXKILL = 65,
    OP_TEX = 66,
    OP_DEF = 81
};

struct RegisterT
{
    unsigned int uiType;
    unsigned int uiNumber;
};

struct DestT
{
    RegisterT reg;
    unsigned int uiWriteMask;
    unsigned int uiModifier;
    unsigned int uiShift;
};

struct SourceT
{
    RegisterT reg;
    unsigned int uiSwizzle;
    unsigned int uiModifier;
    bool bRelative;
    RegisterT relative;
    unsigned int uiRelativeSwizzle;
};

struct InstructionT
{
    unsigned int uiOpcode;
    unsigned int uiControl;
    bool bCoissue;
    bool bHasDest;
    DestT dest;
    std::vector<SourceT> sources;
};

struct DeclarationT
{
    unsigned int uiUsage;
    unsigned int uiUsageIndex;
    unsigned int uiTextureType;
    DestT dest;
};

struct DefinitionT
{
    unsigned int uiRegister;
    unsigned int auiBits[4];
};

struct ProgramT
{
    bool bVertex;
    unsigned int uiMajor;
    unsigned int uiMinor;
    std::vector<DeclarationT> declarations;
    std::vector<DefinitionT> definitions;
    std::vector<InstructionT> instructions;
};

struct UseT
{
    std::set<unsigned int> constants;
    bool bRelative;
    unsigned int uiRelativeBase;
    std::map<std::string, unsigned int> outputs;
    std::set<std::string> inputs;
    std::set<unsigned int> textureRegisters;
    std::set<unsigned int> samplers;
};

bool Read(const unsigned char* pBytes, size_t uiSize, ProgramT& rProgram, std::string& rsWhy);

UseT Uses(const ProgramT& rProgram);

std::string Profile(const ProgramT& rProgram);

std::string ConstantRanges(const std::set<unsigned int>& rConstants);

std::string ConstantsText(const UseT& rUse);

std::string OutputsText(const UseT& rUse);

std::string InputsText(const UseT& rUse);

std::string SamplersText(const UseT& rUse);

struct NodeT
{
    std::string sOp;
    std::string sName;
    unsigned int uiNumber;
    std::vector<int> args;
    unsigned long long uiHash;
};

struct TraceT
{
    std::vector<NodeT> nodes;
    std::map<std::string, int> index;
    std::map<std::string, std::vector<int> > outputs;
    std::vector<std::vector<int> > kills;
};

bool Trace(const ProgramT& rProgram, TraceT& rTrace, std::string& rsWhy);

int Intern(TraceT& rTrace, const std::string& sOp, const std::string& sName, unsigned int uiNumber,
           const std::vector<int>& rArgs);

std::string Text(const TraceT& rTrace, int iNode);

const char* PositionName(const ProgramT& rProgram);

bool PositionSignature(const ProgramT& rProgram, std::string& rsSignature, std::string& rsWhy);

UseT LiveUses(const TraceT& rTrace);

std::map<std::string, unsigned int> InputReads(const TraceT& rTrace);

std::map<std::string, unsigned int> Declared(const ProgramT& rProgram, unsigned int uiRegisterType);

std::string StagesText(const ProgramT& rProgram);

bool ConstantValue(const TraceT& rTrace, int iNode, float& rfValue);

struct OutputDependenciesT
{
    unsigned int uiMask;
    std::set<std::string> components[4];
};

typedef std::map<std::string, OutputDependenciesT> DependenciesT;

DependenciesT Dependencies(const ProgramT& rProgram, const TraceT& rTrace);

std::string DependenciesText(const DependenciesT& rDependencies);

}
