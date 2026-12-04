#include "shader_bytecode.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <utility>

namespace ShaderBytecode
{

namespace
{

const unsigned int kuiEnd = 0xFFFF;
const unsigned int kuiComment = 0xFFFE;
const unsigned int kuiPhase = 0xFFFD;
const unsigned int kuiParameter = 0x80000000u;
const unsigned int kuiRelative = 0x00002000u;

unsigned int Token(const unsigned char* pBytes, size_t uiIndex)
{
    const unsigned char* p = pBytes + uiIndex * 4;
    return (unsigned int)p[0] | ((unsigned int)p[1] << 8) | ((unsigned int)p[2] << 16) | ((unsigned int)p[3] << 24);
}

RegisterT Register(unsigned int uiToken)
{
    RegisterT reg;
    reg.uiType = ((uiToken >> 28) & 7) | ((uiToken >> 8) & 0x18);
    reg.uiNumber = uiToken & 0x7FF;
    return reg;
}

DestT Dest(unsigned int uiToken)
{
    DestT dest;
    dest.reg = Register(uiToken);
    dest.uiWriteMask = (uiToken >> 16) & 0xF;
    dest.uiModifier = (uiToken >> 20) & 0xF;
    dest.uiShift = (uiToken >> 24) & 0xF;
    return dest;
}

bool HasNoDest(unsigned int uiOpcode)
{
    switch (uiOpcode)
    {
    case 0:
    case 25:
    case 26:
    case 27:
    case 28:
    case 29:
    case 30:
    case 38:
    case 39:
    case 40:
    case 41:
    case 42:
    case 43:
    case 44:
    case 45:
    case 96:
    case kuiPhase:
        return true;

    default:
        return false;
    }
}

bool SamplesItsStage(unsigned int uiOpcode)
{
    switch (uiOpcode)
    {
    case 66:
    case 67:
    case 68:
    case 69:
    case 70:
    case 72:
    case 74:
    case 76:
    case 77:
    case 82:
    case 83:
        return true;

    default:
        return false;
    }
}

const char* UsageName(unsigned int uiUsage)
{
    static const char* const kapcNames[] = { "POSITION", "BLENDWEIGHT", "BLENDINDICES", "NORMAL",    "PSIZE",
                                             "TEXCOORD", "TANGENT",     "BINORMAL",     "TESSFACTOR", "POSITIONT",
                                             "COLOR",    "FOG",         "DEPTH",        "SAMPLE" };
    return uiUsage < sizeof(kapcNames) / sizeof(kapcNames[0]) ? kapcNames[uiUsage] : "USAGE";
}

std::string Numbered(const char* pcName, unsigned int uiNumber)
{
    char acText[48];
    _snprintf(acText, sizeof(acText), "%s%u", pcName, uiNumber);
    acText[sizeof(acText) - 1] = 0;
    return acText;
}

std::string DeclaredName(const ProgramT& rProgram, const RegisterT& rReg, const char* pcFallback)
{
    for (size_t i = 0; i < rProgram.declarations.size(); ++i)
    {
        const DeclarationT& rDecl = rProgram.declarations[i];
        if (rDecl.dest.reg.uiType == rReg.uiType && rDecl.dest.reg.uiNumber == rReg.uiNumber)
        {
            return Numbered(UsageName(rDecl.uiUsage), rDecl.uiUsageIndex);
        }
    }
    return Numbered(pcFallback, rReg.uiNumber);
}

std::string OutputName(const ProgramT& rProgram, const RegisterT& rReg)
{
    if (!rProgram.bVertex)
    {
        if (rReg.uiType == REG_COLOROUT || (rProgram.uiMajor < 2 && rReg.uiType == REG_TEMP && rReg.uiNumber == 0))
        {
            return Numbered("C", rReg.uiNumber);
        }
        return rReg.uiType == REG_DEPTHOUT ? "Depth" : "";
    }
    if (rProgram.uiMajor >= 3 && rReg.uiType == REG_TEXCRDOUT_OR_OUTPUT)
    {
        return DeclaredName(rProgram, rReg, "o");
    }
    if (rReg.uiType == REG_RASTOUT)
    {
        return rReg.uiNumber == 0 ? "Pos" : (rReg.uiNumber == 1 ? "Fog" : "Pts");
    }
    if (rReg.uiType == REG_ATTROUT)
    {
        return Numbered("D", rReg.uiNumber);
    }
    if (rReg.uiType == REG_TEXCRDOUT_OR_OUTPUT)
    {
        return Numbered("T", rReg.uiNumber);
    }
    return "";
}

std::string Join(const std::set<std::string>& rNames)
{
    std::string sText;
    for (std::set<std::string>::const_iterator it = rNames.begin(); it != rNames.end(); ++it)
    {
        sText += (sText.empty() ? "" : " ") + *it;
    }
    return sText.empty() ? "-" : sText;
}

}

bool Read(const unsigned char* pBytes, size_t uiSize, ProgramT& rProgram, std::string& rsWhy)
{
    rProgram = ProgramT();
    if (uiSize < 8 || (uiSize & 3) != 0)
    {
        rsWhy = "size";
        return false;
    }
    const size_t uiCount = uiSize / 4;
    const unsigned int uiVersion = Token(pBytes, 0);
    if ((uiVersion >> 16) != 0xFFFE && (uiVersion >> 16) != 0xFFFF)
    {
        rsWhy = "version token";
        return false;
    }
    rProgram.bVertex = (uiVersion >> 16) == 0xFFFE;
    rProgram.uiMajor = (uiVersion >> 8) & 0xFF;
    rProgram.uiMinor = uiVersion & 0xFF;

    size_t i = 1;
    while (i < uiCount)
    {
        const unsigned int uiToken = Token(pBytes, i);
        const unsigned int uiOpcode = uiToken & 0xFFFF;
        ++i;
        if (uiOpcode == kuiEnd)
        {
            return true;
        }
        if (uiOpcode == kuiComment)
        {
            const size_t uiSkip = (uiToken >> 16) & 0x7FFF;
            if (uiSkip > uiCount - i)
            {
                rsWhy = "comment past the end";
                return false;
            }
            i += uiSkip;
            continue;
        }

        size_t uiParams = 0;
        if (rProgram.uiMajor >= 2)
        {
            uiParams = (uiToken >> 24) & 0xF;
        }
        else if (uiOpcode == OP_DEF)
        {
            uiParams = 5;
        }
        else
        {
            while (i + uiParams < uiCount && (Token(pBytes, i + uiParams) & kuiParameter) != 0)
            {
                ++uiParams;
            }
        }
        if (uiParams > uiCount - i)
        {
            rsWhy = "instruction past the end";
            return false;
        }

        if (uiOpcode == OP_DCL)
        {
            if (uiParams != 2)
            {
                rsWhy = "dcl length";
                return false;
            }
            DeclarationT decl;
            decl.uiUsage = Token(pBytes, i) & 0xF;
            decl.uiUsageIndex = (Token(pBytes, i) >> 16) & 0xF;
            decl.uiTextureType = (Token(pBytes, i) >> 27) & 0xF;
            decl.dest = Dest(Token(pBytes, i + 1));
            for (size_t d = 0; d < rProgram.declarations.size(); ++d)
            {
                const RegisterT& rEarlier = rProgram.declarations[d].dest.reg;
                if (rEarlier.uiType == decl.dest.reg.uiType && rEarlier.uiNumber == decl.dest.reg.uiNumber)
                {
                    rsWhy = "two declarations on one register";
                    return false;
                }
            }
            rProgram.declarations.push_back(decl);
        }
        else if (uiOpcode == OP_DEF)
        {
            if (uiParams != 5)
            {
                rsWhy = "def length";
                return false;
            }
            DefinitionT def;
            def.uiRegister = Token(pBytes, i) & 0x7FF;
            for (unsigned int k = 0; k < 4; ++k)
            {
                def.auiBits[k] = Token(pBytes, i + 1 + k);
            }
            rProgram.definitions.push_back(def);
        }
        else if (uiOpcode != 47 && uiOpcode != 48)
        {
            InstructionT instruction;
            instruction.uiOpcode = uiOpcode;
            instruction.uiControl = (uiToken >> 16) & 0xFF;
            instruction.bCoissue = (uiToken & 0x40000000u) != 0;
            instruction.bHasDest = false;
            instruction.dest = Dest(0);
            size_t uiParam = 0;
            if (!HasNoDest(uiOpcode) && uiParams > 0)
            {
                const unsigned int uiDest = Token(pBytes, i);
                instruction.bHasDest = true;
                instruction.dest = Dest(uiDest);
                uiParam = (rProgram.uiMajor >= 2 && (uiDest & kuiRelative) != 0) ? 2 : 1;
            }
            while (uiParam < uiParams)
            {
                const unsigned int uiSource = Token(pBytes, i + uiParam);
                SourceT source;
                source.reg = Register(uiSource);
                source.uiSwizzle = (uiSource >> 16) & 0xFF;
                source.uiModifier = (uiSource >> 24) & 0xF;
                source.bRelative = (uiSource & kuiRelative) != 0;
                source.relative.uiType = REG_ADDR_OR_TEXTURE;
                source.relative.uiNumber = 0;
                source.uiRelativeSwizzle = 0;
                const bool bAddressToken = rProgram.uiMajor >= 2 && source.bRelative;
                if (bAddressToken && uiParam + 1 < uiParams)
                {
                    const unsigned int uiAddress = Token(pBytes, i + uiParam + 1);
                    source.relative = Register(uiAddress);
                    source.uiRelativeSwizzle = (uiAddress >> 16) & 0xFF;
                }
                instruction.sources.push_back(source);
                uiParam += bAddressToken ? 2 : 1;
            }
            rProgram.instructions.push_back(instruction);
        }
        i += uiParams;
    }
    rsWhy = "no end token";
    return false;
}

UseT Uses(const ProgramT& rProgram)
{
    UseT use;
    use.bRelative = false;
    use.uiRelativeBase = 0;
    for (size_t i = 0; i < rProgram.instructions.size(); ++i)
    {
        const InstructionT& rInstruction = rProgram.instructions[i];
        for (size_t s = 0; s < rInstruction.sources.size(); ++s)
        {
            const SourceT& rSource = rInstruction.sources[s];
            if (rSource.reg.uiType == REG_CONST)
            {
                use.constants.insert(rSource.reg.uiNumber);
                if (rSource.bRelative && (!use.bRelative || rSource.reg.uiNumber < use.uiRelativeBase))
                {
                    use.uiRelativeBase = rSource.reg.uiNumber;
                }
                use.bRelative = use.bRelative || rSource.bRelative;
            }
            if (rProgram.bVertex)
            {
                continue;
            }
            if (rSource.reg.uiType == REG_INPUT)
            {
                use.inputs.insert(DeclaredName(rProgram, rSource.reg, "v"));
            }
            else if (rSource.reg.uiType == REG_ADDR_OR_TEXTURE)
            {
                use.inputs.insert(DeclaredName(rProgram, rSource.reg, "t"));
                use.textureRegisters.insert(rSource.reg.uiNumber);
            }
            else if (rSource.reg.uiType == REG_SAMPLER)
            {
                use.samplers.insert(rSource.reg.uiNumber);
            }
        }

        if (!rInstruction.bHasDest)
        {
            continue;
        }
        const RegisterT& rDest = rInstruction.dest.reg;
        if (!rProgram.bVertex)
        {
            if (rDest.uiType == REG_ADDR_OR_TEXTURE)
            {
                use.inputs.insert(DeclaredName(rProgram, rDest, "t"));
                use.textureRegisters.insert(rDest.uiNumber);
                if (rProgram.uiMajor < 2 && SamplesItsStage(rInstruction.uiOpcode))
                {
                    use.samplers.insert(rDest.uiNumber);
                }
            }
            continue;
        }

        const std::string sName = OutputName(rProgram, rDest);
        if (!sName.empty())
        {
            use.outputs[sName] |= rInstruction.dest.uiWriteMask;
        }
    }
    return use;
}

std::string Profile(const ProgramT& rProgram)
{
    char acText[32];
    _snprintf(acText, sizeof(acText), "%s_%u_%u", rProgram.bVertex ? "vs" : "ps", rProgram.uiMajor, rProgram.uiMinor);
    acText[sizeof(acText) - 1] = 0;
    return acText;
}

std::string ConstantRanges(const std::set<unsigned int>& rConstants)
{
    std::string sText;
    std::set<unsigned int>::const_iterator it = rConstants.begin();
    while (it != rConstants.end())
    {
        const unsigned int uiFirst = *it;
        unsigned int uiLast = uiFirst;
        ++it;
        while (it != rConstants.end() && *it == uiLast + 1)
        {
            uiLast = *it;
            ++it;
        }
        char acText[48];
        if (uiFirst == uiLast)
        {
            _snprintf(acText, sizeof(acText), "c%u", uiFirst);
        }
        else
        {
            _snprintf(acText, sizeof(acText), "c%u-%u", uiFirst, uiLast);
        }
        acText[sizeof(acText) - 1] = 0;
        sText += (sText.empty() ? "" : ",") + std::string(acText);
    }
    return sText.empty() ? "-" : sText;
}

std::string ConstantsText(const UseT& rUse)
{
    if (!rUse.bRelative)
    {
        return ConstantRanges(rUse.constants);
    }
    std::set<unsigned int> below;
    for (std::set<unsigned int>::const_iterator it = rUse.constants.begin(); it != rUse.constants.end(); ++it)
    {
        if (*it < rUse.uiRelativeBase)
        {
            below.insert(*it);
        }
    }
    const std::string sBelow = below.empty() ? "" : ConstantRanges(below) + ",";
    return sBelow + Numbered("c", rUse.uiRelativeBase) + "+";
}

std::string OutputsText(const UseT& rUse)
{
    std::string sText;
    for (std::map<std::string, unsigned int>::const_iterator it = rUse.outputs.begin(); it != rUse.outputs.end(); ++it)
    {
        std::string sMask;
        for (unsigned int i = 0; i < 4; ++i)
        {
            if (it->second & (1u << i))
            {
                sMask += "xyzw"[i];
            }
        }
        sText += (sText.empty() ? "" : " ") + it->first + "." + sMask;
    }
    return sText.empty() ? "-" : sText;
}

std::string InputsText(const UseT& rUse)
{
    return Join(rUse.inputs);
}

std::string SamplersText(const UseT& rUse)
{
    std::set<std::string> names;
    for (std::set<unsigned int>::const_iterator it = rUse.samplers.begin(); it != rUse.samplers.end(); ++it)
    {
        names.insert(Numbered("", *it));
    }
    return Join(names);
}

namespace
{

enum ShapeT
{
    SHAPE_COMPONENT,
    SHAPE_DOT,
    SHAPE_MATRIX,
    SHAPE_LIT,
    SHAPE_VECTOR
};

struct OpT
{
    unsigned int uiOpcode;
    const char* pcName;
    ShapeT eShape;
    bool bCommutative;
    unsigned int uiWidth;
    unsigned int uiRows;
};

const OpT kaOps[] = { { 1, "mov", SHAPE_COMPONENT, false, 0, 0 },
                      { 2, "add", SHAPE_COMPONENT, true, 0, 0 },
                      { 3, "sub", SHAPE_COMPONENT, false, 0, 0 },
                      { 4, "mad", SHAPE_COMPONENT, true, 0, 0 },
                      { 5, "mul", SHAPE_COMPONENT, true, 0, 0 },
                      { 6, "rcp", SHAPE_COMPONENT, false, 0, 0 },
                      { 7, "rsq", SHAPE_COMPONENT, false, 0, 0 },
                      { 8, "dp3", SHAPE_DOT, true, 3, 0 },
                      { 9, "dp4", SHAPE_DOT, true, 4, 0 },
                      { 10, "min", SHAPE_COMPONENT, true, 0, 0 },
                      { 11, "max", SHAPE_COMPONENT, true, 0, 0 },
                      { 12, "slt", SHAPE_COMPONENT, false, 0, 0 },
                      { 13, "sge", SHAPE_COMPONENT, false, 0, 0 },
                      { 14, "exp", SHAPE_COMPONENT, false, 0, 0 },
                      { 15, "log", SHAPE_COMPONENT, false, 0, 0 },
                      { 16, "lit", SHAPE_LIT, false, 0, 0 },
                      { 18, "lrp", SHAPE_COMPONENT, false, 0, 0 },
                      { 19, "frc", SHAPE_COMPONENT, false, 0, 0 },
                      { 20, "dp4", SHAPE_MATRIX, true, 4, 4 },
                      { 21, "dp4", SHAPE_MATRIX, true, 4, 3 },
                      { 22, "dp3", SHAPE_MATRIX, true, 3, 4 },
                      { 23, "dp3", SHAPE_MATRIX, true, 3, 3 },
                      { 24, "dp3", SHAPE_MATRIX, true, 3, 2 },
                      { 32, "pow", SHAPE_VECTOR, false, 0, 0 },
                      { 35, "abs", SHAPE_COMPONENT, false, 0, 0 },
                      { 36, "nrm", SHAPE_VECTOR, false, 0, 0 },
                      { 46, "mova", SHAPE_COMPONENT, false, 0, 0 },
                      { 64, "texcoord", SHAPE_VECTOR, false, 0, 0 },
                      { 65, "texkill", SHAPE_VECTOR, false, 0, 0 },
                      { 66, "tex", SHAPE_VECTOR, false, 0, 0 },
                      { 67, "texbem", SHAPE_VECTOR, false, 0, 0 },
                      { 68, "texbeml", SHAPE_VECTOR, false, 0, 0 },
                      { 69, "texreg2ar", SHAPE_VECTOR, false, 0, 0 },
                      { 70, "texreg2gb", SHAPE_VECTOR, false, 0, 0 },
                      { 71, "texm3x2pad", SHAPE_VECTOR, false, 0, 0 },
                      { 72, "texm3x2tex", SHAPE_VECTOR, false, 0, 0 },
                      { 73, "texm3x3pad", SHAPE_VECTOR, false, 0, 0 },
                      { 74, "texm3x3tex", SHAPE_VECTOR, false, 0, 0 },
                      { 76, "texm3x3spec", SHAPE_VECTOR, false, 0, 0 },
                      { 77, "texm3x3vspec", SHAPE_VECTOR, false, 0, 0 },
                      { 80, "cnd", SHAPE_COMPONENT, false, 0, 0 },
                      { 82, "texreg2rgb", SHAPE_VECTOR, false, 0, 0 },
                      { 83, "texdp3tex", SHAPE_VECTOR, false, 0, 0 },
                      { 84, "texm3x2depth", SHAPE_VECTOR, false, 0, 0 },
                      { 85, "texdp3", SHAPE_VECTOR, false, 0, 0 },
                      { 86, "texm3x3", SHAPE_VECTOR, false, 0, 0 },
                      { 87, "texdepth", SHAPE_VECTOR, false, 0, 0 },
                      { 88, "cmp", SHAPE_COMPONENT, false, 0, 0 },
                      { 90, "dp2add", SHAPE_VECTOR, false, 0, 0 } };

const OpT* FindOp(unsigned int uiOpcode)
{
    for (size_t i = 0; i < sizeof(kaOps) / sizeof(kaOps[0]); ++i)
    {
        if (kaOps[i].uiOpcode == uiOpcode)
        {
            return &kaOps[i];
        }
    }
    return 0;
}

bool AddressesItsStage(const ProgramT& rProgram, const InstructionT& rInstruction)
{
    const unsigned int uiOpcode = rInstruction.uiOpcode;
    return !rProgram.bVertex && rProgram.uiMajor < 2 && rInstruction.bHasDest &&
           rInstruction.dest.reg.uiType == REG_ADDR_OR_TEXTURE &&
           ((uiOpcode >= 64 && uiOpcode <= 77) || (uiOpcode >= 82 && uiOpcode <= 87));
}

struct TracerT
{
    const ProgramT* pProgram;
    TraceT* pTrace;
    std::map<unsigned int, std::vector<int> > state;
};

unsigned long long Mix(unsigned long long uiHash, const void* pData, size_t uiSize)
{
    const unsigned char* pBytes = (const unsigned char*)pData;
    for (size_t i = 0; i < uiSize; ++i)
    {
        uiHash = (uiHash ^ pBytes[i]) * 1099511628211ull;
    }
    return (uiHash ^ 0xFF) * 1099511628211ull;
}

std::string Component(unsigned int uiComponent)
{
    return std::string(".") + "xyzw"[uiComponent & 3];
}

int Leaf(TraceT& rTrace, const char* pcOp, const std::string& sName, unsigned int uiNumber)
{
    return Intern(rTrace, pcOp, sName, uiNumber, std::vector<int>());
}

int Node(TraceT& rTrace, const std::string& sOp, int iA)
{
    return Intern(rTrace, sOp, "", 0, std::vector<int>(1, iA));
}

unsigned int Key(const RegisterT& rReg)
{
    return (rReg.uiType << 16) | rReg.uiNumber;
}

int ReadRegister(TracerT& rTracer, const RegisterT& rReg, unsigned int uiComponent)
{
    const std::map<unsigned int, std::vector<int> >::const_iterator it = rTracer.state.find(Key(rReg));
    if (it != rTracer.state.end() && it->second[uiComponent] >= 0)
    {
        return it->second[uiComponent];
    }
    const ProgramT& rProgram = *rTracer.pProgram;
    TraceT& rTrace = *rTracer.pTrace;
    const std::string sComponent = Component(uiComponent);
    if (rReg.uiType == REG_CONST)
    {
        for (size_t i = 0; i < rProgram.definitions.size(); ++i)
        {
            if (rProgram.definitions[i].uiRegister == rReg.uiNumber)
            {
                return Leaf(rTrace, "k", "", rProgram.definitions[i].auiBits[uiComponent]);
            }
        }
        return Leaf(rTrace, "c", sComponent, rReg.uiNumber);
    }
    if (rReg.uiType == REG_INPUT)
    {
        return Leaf(rTrace, "in", DeclaredName(rProgram, rReg, "v") + sComponent, 0);
    }
    if (rReg.uiType == REG_ADDR_OR_TEXTURE)
    {
        return rProgram.bVertex ? Leaf(rTrace, "undef", Numbered("a", rReg.uiNumber) + sComponent, 0)
                                : Leaf(rTrace, "in", DeclaredName(rProgram, rReg, "t") + sComponent, 0);
    }
    if (rReg.uiType == REG_SAMPLER)
    {
        return Leaf(rTrace, "sampler", Numbered("s", rReg.uiNumber), 0);
    }
    if (rReg.uiType == REG_TEMP)
    {
        return Leaf(rTrace, "undef", Numbered("r", rReg.uiNumber) + sComponent, 0);
    }
    return Leaf(rTrace, "in", Numbered("reg", rReg.uiType) + Numbered("_", rReg.uiNumber) + sComponent, 0);
}

int ReadSource(TracerT& rTracer, const SourceT& rSource, unsigned int uiIndex)
{
    TraceT& rTrace = *rTracer.pTrace;
    const unsigned int uiComponent = (rSource.uiSwizzle >> (2 * uiIndex)) & 3;
    int iNode;
    if (rSource.bRelative && rSource.reg.uiType == REG_CONST)
    {
        const int iAddress = ReadRegister(rTracer, rSource.relative, rSource.uiRelativeSwizzle & 3);
        iNode = Intern(rTrace, "c[]", Component(uiComponent), rSource.reg.uiNumber, std::vector<int>(1, iAddress));
    }
    else
    {
        iNode = ReadRegister(rTracer, rSource.reg, uiComponent);
    }
    if (rSource.uiModifier == 0)
    {
        return iNode;
    }
    if (rSource.uiModifier != 1)
    {
        return Node(rTrace, Numbered("m", rSource.uiModifier), iNode);
    }
    if (rTrace.nodes[iNode].sOp == "k")
    {
        return Leaf(rTrace, "k", "", rTrace.nodes[iNode].uiNumber ^ 0x80000000u);
    }
    return Node(rTrace, "neg", iNode);
}

int Vector(TracerT& rTracer, const SourceT& rSource, unsigned int uiWidth)
{
    std::vector<int> args;
    for (unsigned int i = 0; i < uiWidth; ++i)
    {
        args.push_back(ReadSource(rTracer, rSource, i));
    }
    return Intern(*rTracer.pTrace, "v", "", 0, args);
}

unsigned int MatrixPads(unsigned int uiOpcode)
{
    const unsigned int kuiTexm3x2tex = 72;
    const unsigned int kuiTexm3x3tex = 74;
    const unsigned int kuiTexm3x3spec = 76;
    const unsigned int kuiTexm3x3vspec = 77;
    const unsigned int kuiTexm3x2depth = 84;
    if (uiOpcode == kuiTexm3x2tex || uiOpcode == kuiTexm3x2depth)
    {
        return 1;
    }
    return uiOpcode == kuiTexm3x3tex || uiOpcode == kuiTexm3x3spec || uiOpcode == kuiTexm3x3vspec ? 2 : 0;
}

unsigned int LookupWidth(const ProgramT& rProgram, const InstructionT& rInstruction, size_t uiSource)
{
    const unsigned int kuiTexld = 66;
    const unsigned int kuiNrm = 36;
    const unsigned int kuiDp2add = 90;
    const unsigned int kuiType2D = 2;
    const unsigned int kuiTypeCube = 3;
    const unsigned int kuiTypeVolume = 4;
    if (rInstruction.uiOpcode == kuiNrm)
    {
        return 3;
    }
    if (rInstruction.uiOpcode == kuiDp2add)
    {
        return uiSource < 2 ? 2 : 1;
    }
    if (rProgram.uiMajor < 2 || rInstruction.uiOpcode != kuiTexld || rInstruction.uiControl != 0 ||
        rInstruction.sources.size() != 2 || rInstruction.sources[1].reg.uiType != REG_SAMPLER)
    {
        return 4;
    }
    for (size_t i = 0; i < rProgram.declarations.size(); ++i)
    {
        const DeclarationT& rDecl = rProgram.declarations[i];
        if (rDecl.dest.reg.uiType == REG_SAMPLER && rDecl.dest.reg.uiNumber == rInstruction.sources[1].reg.uiNumber)
        {
            return rDecl.uiTextureType == kuiType2D
                       ? 2
                       : (rDecl.uiTextureType == kuiTypeCube || rDecl.uiTextureType == kuiTypeVolume ? 3 : 4);
        }
    }
    return 4;
}

void SortPair(const TraceT& rTrace, std::vector<int>& rArgs)
{
    if (rArgs.size() >= 2 && rTrace.nodes[rArgs[1]].uiHash < rTrace.nodes[rArgs[0]].uiHash)
    {
        std::swap(rArgs[0], rArgs[1]);
    }
}

int Dot(TracerT& rTracer, const char* pcName, const SourceT& rA, const SourceT& rB, unsigned int uiWidth)
{
    std::vector<int> args;
    args.push_back(Vector(rTracer, rA, uiWidth));
    args.push_back(Vector(rTracer, rB, uiWidth));
    SortPair(*rTracer.pTrace, args);
    return Intern(*rTracer.pTrace, pcName, "", 0, args);
}

bool Step(TracerT& rTracer, const InstructionT& rInstruction, std::string& rsWhy)
{
    const ProgramT& rProgram = *rTracer.pProgram;
    TraceT& rTrace = *rTracer.pTrace;
    const unsigned int uiOpcode = rInstruction.uiOpcode;
    if (uiOpcode == 0 || uiOpcode == kuiPhase)
    {
        return true;
    }
    if (HasNoDest(uiOpcode) || !rInstruction.bHasDest)
    {
        rsWhy = "flow control";
        return false;
    }
    const unsigned int uiMask = rInstruction.dest.uiWriteMask;
    if (uiOpcode == OP_TEXKILL)
    {
        std::vector<int> kill(4, -1);
        for (unsigned int i = 0; i < 4; ++i)
        {
            if (uiMask & (1u << i))
            {
                kill[i] = ReadRegister(rTracer, rInstruction.dest.reg, i);
            }
        }
        rTrace.kills.push_back(kill);
        return true;
    }

    const OpT* pOp = FindOp(uiOpcode);
    const ShapeT eShape = pOp ? pOp->eShape : SHAPE_VECTOR;
    const std::string sName = pOp ? std::string(pOp->pcName) : Numbered("op", uiOpcode);
    const std::vector<SourceT>& rSources = rInstruction.sources;
    const size_t uiNeeded = (eShape == SHAPE_DOT || eShape == SHAPE_MATRIX) ? 2 : (eShape == SHAPE_VECTOR ? 0 : 1);
    if (rSources.size() < uiNeeded)
    {
        rsWhy = "operands of " + sName;
        return false;
    }

    int aiResult[4] = { -1, -1, -1, -1 };
    if (eShape == SHAPE_COMPONENT)
    {
        for (unsigned int i = 0; i < 4; ++i)
        {
            std::vector<int> args;
            for (size_t s = 0; s < rSources.size(); ++s)
            {
                args.push_back(ReadSource(rTracer, rSources[s], i));
            }
            if (pOp->bCommutative)
            {
                SortPair(rTrace, args);
            }
            aiResult[i] = uiOpcode == 1 ? args[0] : Intern(rTrace, sName, "", 0, args);
        }
    }
    else if (eShape == SHAPE_DOT)
    {
        const int iDot = Dot(rTracer, pOp->pcName, rSources[0], rSources[1], pOp->uiWidth);
        aiResult[0] = aiResult[1] = aiResult[2] = aiResult[3] = iDot;
    }
    else if (eShape == SHAPE_MATRIX)
    {
        for (unsigned int i = 0; i < pOp->uiRows; ++i)
        {
            SourceT row = rSources[1];
            row.reg.uiNumber += i;
            aiResult[i] = Dot(rTracer, pOp->pcName, rSources[0], row, pOp->uiWidth);
        }
    }
    else if (eShape == SHAPE_LIT)
    {
        std::vector<int> args;
        args.push_back(ReadSource(rTracer, rSources[0], 0));
        aiResult[0] = aiResult[3] = Leaf(rTrace, "k", "", 0x3F800000u);
        aiResult[1] = Intern(rTrace, "lit.y", "", 0, args);
        args.push_back(ReadSource(rTracer, rSources[0], 1));
        args.push_back(ReadSource(rTracer, rSources[0], 3));
        aiResult[2] = Intern(rTrace, "lit.z", "", 0, args);
    }
    else
    {
        std::vector<int> args;
        if (AddressesItsStage(rProgram, rInstruction))
        {
            std::vector<int> coordinate;
            for (unsigned int i = 0; i < 4; ++i)
            {
                coordinate.push_back(ReadRegister(rTracer, rInstruction.dest.reg, i));
            }
            args.push_back(Intern(rTrace, "v", "", 0, coordinate));
            const unsigned int uiPads = MatrixPads(uiOpcode);
            for (unsigned int p = uiPads; p > 0 && rInstruction.dest.reg.uiNumber >= p; --p)
            {
                RegisterT pad = rInstruction.dest.reg;
                pad.uiNumber -= p;
                std::vector<int> row;
                for (unsigned int i = 0; i < 4; ++i)
                {
                    row.push_back(ReadRegister(rTracer, pad, i));
                }
                args.push_back(Intern(rTrace, "v", "", 0, row));
            }
        }
        for (size_t s = 0; s < rSources.size(); ++s)
        {
            args.push_back(rSources[s].reg.uiType == REG_SAMPLER ? ReadRegister(rTracer, rSources[s].reg, 0)
                                                                 : Vector(rTracer, rSources[s],
                                                                          LookupWidth(rProgram, rInstruction, s)));
        }
        const int iWhole = Intern(rTrace, sName, "", 0, args);
        for (unsigned int i = 0; i < 4; ++i)
        {
            aiResult[i] = Intern(rTrace, "pick", Component(i), 0, std::vector<int>(1, iWhole));
        }
    }

    std::vector<int>& rState = rTracer.state[Key(rInstruction.dest.reg)];
    rState.resize(4, -1);
    for (unsigned int i = 0; i < 4; ++i)
    {
        if ((uiMask & (1u << i)) == 0 || aiResult[i] < 0)
        {
            continue;
        }
        int iNode = aiResult[i];
        if (rProgram.uiMajor < 2 && rInstruction.dest.uiShift != 0)
        {
            iNode = Intern(rTrace, "shift", "", rInstruction.dest.uiShift, std::vector<int>(1, iNode));
        }
        if (rInstruction.dest.uiModifier & 1)
        {
            iNode = Node(rTrace, "sat", iNode);
        }
        rState[i] = iNode;
    }
    return true;
}

void Reachable(const TraceT& rTrace, std::vector<int>& rNodes)
{
    std::vector<int> pending;
    for (std::map<std::string, std::vector<int> >::const_iterator it = rTrace.outputs.begin();
         it != rTrace.outputs.end(); ++it)
    {
        pending.insert(pending.end(), it->second.begin(), it->second.end());
    }
    for (size_t i = 0; i < rTrace.kills.size(); ++i)
    {
        pending.insert(pending.end(), rTrace.kills[i].begin(), rTrace.kills[i].end());
    }
    std::vector<bool> seen(rTrace.nodes.size(), false);
    while (!pending.empty())
    {
        const int iNode = pending.back();
        pending.pop_back();
        if (iNode < 0 || seen[iNode])
        {
            continue;
        }
        seen[iNode] = true;
        rNodes.push_back(iNode);
        pending.insert(pending.end(), rTrace.nodes[iNode].args.begin(), rTrace.nodes[iNode].args.end());
    }
}

}

int Intern(TraceT& rTrace, const std::string& sOp, const std::string& sName, unsigned int uiNumber,
           const std::vector<int>& rArgs)
{
    std::string sKey = sOp + "|" + sName + Numbered("|", uiNumber);
    unsigned long long uiHash = Mix(14695981039346656037ull, sOp.data(), sOp.size());
    uiHash = Mix(uiHash, sName.data(), sName.size());
    uiHash = Mix(uiHash, &uiNumber, sizeof(uiNumber));
    for (size_t i = 0; i < rArgs.size(); ++i)
    {
        sKey += Numbered(",", (unsigned int)rArgs[i]);
        uiHash = Mix(uiHash, &rTrace.nodes[rArgs[i]].uiHash, sizeof(uiHash));
    }
    const std::map<std::string, int>::const_iterator it = rTrace.index.find(sKey);
    if (it != rTrace.index.end())
    {
        return it->second;
    }
    NodeT node;
    node.sOp = sOp;
    node.sName = sName;
    node.uiNumber = uiNumber;
    node.args = rArgs;
    node.uiHash = uiHash;
    rTrace.nodes.push_back(node);
    rTrace.index[sKey] = (int)rTrace.nodes.size() - 1;
    return (int)rTrace.nodes.size() - 1;
}

bool Trace(const ProgramT& rProgram, TraceT& rTrace, std::string& rsWhy)
{
    rTrace = TraceT();
    TracerT tracer;
    tracer.pProgram = &rProgram;
    tracer.pTrace = &rTrace;
    for (size_t i = 0; i < rProgram.instructions.size(); ++i)
    {
        if (!Step(tracer, rProgram.instructions[i], rsWhy))
        {
            return false;
        }
    }
    for (std::map<unsigned int, std::vector<int> >::const_iterator it = tracer.state.begin();
         it != tracer.state.end(); ++it)
    {
        RegisterT reg;
        reg.uiType = it->first >> 16;
        reg.uiNumber = it->first & 0xFFFF;
        const std::string sName = OutputName(rProgram, reg);
        if (!sName.empty())
        {
            rTrace.outputs[sName] = it->second;
        }
    }
    return true;
}

std::string Text(const TraceT& rTrace, int iNode)
{
    if (iNode < 0)
    {
        return "unwritten";
    }
    const NodeT& rNode = rTrace.nodes[iNode];
    if (rNode.sOp == "k")
    {
        char acText[16];
        _snprintf(acText, sizeof(acText), "k%08x", rNode.uiNumber);
        acText[sizeof(acText) - 1] = 0;
        return acText;
    }
    if (rNode.sOp == "c")
    {
        return Numbered("c", rNode.uiNumber) + rNode.sName;
    }
    if (rNode.sOp == "c[]")
    {
        return Numbered("c", rNode.uiNumber) + "[" + Text(rTrace, rNode.args[0]) + "]" + rNode.sName;
    }
    if (rNode.sOp == "pick")
    {
        return Text(rTrace, rNode.args[0]) + rNode.sName;
    }
    if (rNode.args.empty() && !rNode.sName.empty())
    {
        return rNode.sName;
    }
    std::string sText = rNode.sOp == "v" ? std::string() : rNode.sOp;
    sText += (rNode.sOp == "shift" ? Numbered("", rNode.uiNumber) : std::string()) + "(";
    for (size_t i = 0; i < rNode.args.size(); ++i)
    {
        sText += (i ? "," : "") + Text(rTrace, rNode.args[i]);
    }
    return sText + ")";
}

const char* PositionName(const ProgramT& rProgram)
{
    return rProgram.uiMajor >= 3 ? "POSITION0" : "Pos";
}

bool PositionSignature(const ProgramT& rProgram, std::string& rsSignature, std::string& rsWhy)
{
    TraceT trace;
    if (!rProgram.bVertex)
    {
        rsWhy = "not a vertex program";
        return false;
    }
    if (!Trace(rProgram, trace, rsWhy))
    {
        return false;
    }
    const std::map<std::string, std::vector<int> >::const_iterator it = trace.outputs.find(PositionName(rProgram));
    rsSignature.clear();
    for (unsigned int i = 0; i < 4; ++i)
    {
        if (it == trace.outputs.end() || it->second[i] < 0)
        {
            rsWhy = "position" + Component(i) + " is not written";
            return false;
        }
        rsSignature += (i ? ";" : "") + Text(trace, it->second[i]);
    }
    return true;
}

UseT LiveUses(const TraceT& rTrace)
{
    UseT use;
    use.bRelative = false;
    use.uiRelativeBase = 0;
    std::vector<int> nodes;
    Reachable(rTrace, nodes);
    for (size_t i = 0; i < nodes.size(); ++i)
    {
        const NodeT& rNode = rTrace.nodes[nodes[i]];
        if (rNode.sOp == "sampler")
        {
            use.samplers.insert((unsigned int)atoi(rNode.sName.c_str() + 1));
        }
        if (rNode.sOp != "c" && rNode.sOp != "c[]")
        {
            continue;
        }
        use.constants.insert(rNode.uiNumber);
        if (rNode.sOp == "c[]" && (!use.bRelative || rNode.uiNumber < use.uiRelativeBase))
        {
            use.uiRelativeBase = rNode.uiNumber;
        }
        use.bRelative = use.bRelative || rNode.sOp == "c[]";
    }
    return use;
}

std::map<std::string, unsigned int> InputReads(const TraceT& rTrace)
{
    std::map<std::string, unsigned int> reads;
    std::vector<int> nodes;
    Reachable(rTrace, nodes);
    for (size_t i = 0; i < nodes.size(); ++i)
    {
        const NodeT& rNode = rTrace.nodes[nodes[i]];
        const size_t uiDot = rNode.sName.rfind('.');
        if (rNode.sOp == "in" && uiDot != std::string::npos && uiDot + 1 < rNode.sName.size())
        {
            reads[rNode.sName.substr(0, uiDot)] |= 1u << (std::string("xyzw").find(rNode.sName[uiDot + 1]) & 3);
        }
    }
    return reads;
}

std::map<std::string, unsigned int> Declared(const ProgramT& rProgram, unsigned int uiRegisterType)
{
    std::map<std::string, unsigned int> declared;
    for (size_t i = 0; i < rProgram.declarations.size(); ++i)
    {
        const DeclarationT& rDecl = rProgram.declarations[i];
        if (rDecl.dest.reg.uiType == uiRegisterType)
        {
            declared[Numbered(UsageName(rDecl.uiUsage), rDecl.uiUsageIndex)] |= rDecl.dest.uiWriteMask;
        }
    }
    return declared;
}

std::string StagesText(const ProgramT& rProgram)
{
    std::string sText;
    for (size_t i = 0; i < rProgram.instructions.size(); ++i)
    {
        const InstructionT& rInstruction = rProgram.instructions[i];
        if (AddressesItsStage(rProgram, rInstruction))
        {
            const OpT* pOp = FindOp(rInstruction.uiOpcode);
            sText += (sText.empty() ? "" : " ") + Numbered("", rInstruction.dest.reg.uiNumber) + ":" +
                     (pOp ? std::string(pOp->pcName) : Numbered("op", rInstruction.uiOpcode));
        }
    }
    return sText.empty() ? "-" : sText;
}

bool ConstantValue(const TraceT& rTrace, int iNode, float& rfValue)
{
    if (iNode < 0 || rTrace.nodes[iNode].sOp != "k")
    {
        return false;
    }
    memcpy(&rfValue, &rTrace.nodes[iNode].uiNumber, sizeof(rfValue));
    return true;
}

namespace
{

bool Numeral(const std::string& sText, size_t uiAt)
{
    return uiAt < sText.size() && sText[uiAt] >= '0' && sText[uiAt] <= '9';
}

std::string CanonicalOutput(const ProgramT& rProgram, const std::string& sName)
{
    if (!rProgram.bVertex || rProgram.uiMajor >= 3)
    {
        return sName;
    }
    if (sName == "Pos")
    {
        return "POSITION0";
    }
    if (sName == "Fog")
    {
        return "FOG0";
    }
    if (sName == "Pts")
    {
        return "PSIZE0";
    }
    if (sName[0] == 'D' && Numeral(sName, 1))
    {
        return "COLOR" + sName.substr(1);
    }
    if (sName[0] == 'T' && Numeral(sName, 1))
    {
        return "TEXCOORD" + sName.substr(1);
    }
    return sName;
}

std::string CanonicalInput(const ProgramT& rProgram, const std::string& sName)
{
    const std::string sRegister = sName.substr(0, sName.rfind('.'));
    if (rProgram.bVertex || rProgram.uiMajor >= 2)
    {
        return sRegister;
    }
    if (sRegister[0] == 't' && Numeral(sRegister, 1))
    {
        return "TEXCOORD" + sRegister.substr(1);
    }
    if (sRegister[0] == 'v' && Numeral(sRegister, 1))
    {
        return "COLOR" + sRegister.substr(1);
    }
    return sRegister;
}

void Collect(const ProgramT& rProgram, const TraceT& rTrace, int iRoot, std::set<std::string>& rDependencies)
{
    std::vector<int> pending(1, iRoot);
    std::vector<bool> seen(rTrace.nodes.size(), false);
    while (!pending.empty())
    {
        const int iNode = pending.back();
        pending.pop_back();
        if (iNode < 0 || seen[iNode])
        {
            continue;
        }
        seen[iNode] = true;
        const NodeT& rNode = rTrace.nodes[iNode];
        if (rNode.sOp == "c")
        {
            rDependencies.insert(Numbered("c", rNode.uiNumber));
        }
        else if (rNode.sOp == "c[]")
        {
            rDependencies.insert(Numbered("c", rNode.uiNumber) + "[]");
        }
        else if (rNode.sOp == "in")
        {
            rDependencies.insert(CanonicalInput(rProgram, rNode.sName));
        }
        else if (rNode.sOp == "undef")
        {
            rDependencies.insert("undef:" + rNode.sName);
        }
        pending.insert(pending.end(), rNode.args.begin(), rNode.args.end());
    }
}

}

DependenciesT Dependencies(const ProgramT& rProgram, const TraceT& rTrace)
{
    DependenciesT dependencies;
    for (std::map<std::string, std::vector<int> >::const_iterator it = rTrace.outputs.begin();
         it != rTrace.outputs.end(); ++it)
    {
        OutputDependenciesT& rOutput = dependencies[CanonicalOutput(rProgram, it->first)];
        rOutput.uiMask = 0;
        for (unsigned int i = 0; i < 4; ++i)
        {
            if (it->second[i] >= 0)
            {
                rOutput.uiMask |= 1u << i;
                Collect(rProgram, rTrace, it->second[i], rOutput.components[i]);
            }
        }
    }
    return dependencies;
}

std::string DependenciesText(const DependenciesT& rDependencies)
{
    std::string sText;
    for (DependenciesT::const_iterator it = rDependencies.begin(); it != rDependencies.end(); ++it)
    {
        std::set<std::string> all;
        std::string sMask;
        for (unsigned int i = 0; i < 4; ++i)
        {
            if (it->second.uiMask & (1u << i))
            {
                sMask += "xyzw"[i];
                all.insert(it->second.components[i].begin(), it->second.components[i].end());
            }
        }
        std::set<unsigned int> constants;
        std::string sOthers;
        for (std::set<std::string>::const_iterator d = all.begin(); d != all.end(); ++d)
        {
            if ((*d)[0] == 'c' && Numeral(*d, 1) && d->find('[') == std::string::npos)
            {
                constants.insert((unsigned int)atoi(d->c_str() + 1));
            }
            else
            {
                sOthers += "," + *d;
            }
        }
        const std::string sConstants = constants.empty() ? "" : ConstantRanges(constants);
        std::string sList = sConstants + sOthers;
        if (!sList.empty() && sList[0] == ',')
        {
            sList.erase(0, 1);
        }
        sText += (sText.empty() ? "" : " ") + it->first + "." + sMask + ":" + (sList.empty() ? "-" : sList);
    }
    return sText.empty() ? "-" : sText;
}

}
