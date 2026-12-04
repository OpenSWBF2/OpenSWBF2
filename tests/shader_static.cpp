#include "shader_static.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <map>
#include <set>
#include <utility>

#include "gate/gate_keys.h"
#include "hardening/hardening_xml.h"
#include "shader_bytecode.h"
#include "RedEngineFL/Graphics/PC/pcShaderFlush.h"
#include "RedEngineFL/Graphics/PC/pcShaderPrograms.h"
#include "RedEngineFL/Graphics/PC/pcShaderVariant.h"

namespace ShaderStatic
{

namespace
{

typedef unsigned char BYTE;

#include "ShaderPlantedArrays.inc"

struct PlantedT
{
    const char* pcName;
    bool bVertex;
    const unsigned char* pBytes;
    unsigned int uiSize;
};

const PlantedT kaPlanted[] =
{
#include "ShaderPlantedRows.inc"
    { 0, false, 0, 0 }
};

std::vector<std::string> Split(const std::string& sText, char cSeparator)
{
    std::vector<std::string> parts;
    size_t uiStart = 0;
    while (uiStart <= sText.size())
    {
        size_t uiEnd = sText.find(cSeparator, uiStart);
        if (uiEnd == std::string::npos)
        {
            uiEnd = sText.size();
        }
        if (uiEnd > uiStart)
        {
            parts.push_back(sText.substr(uiStart, uiEnd - uiStart));
        }
        uiStart = uiEnd + 1;
    }
    return parts;
}

}

bool LoadTable(const std::string& sPrograms, const std::string& sOverrides, TableT& rTable, std::string& rsWhy)
{
    rTable = TableT();
    const std::string* apText[] = { &sPrograms, &sOverrides };
    for (size_t t = 0; t < 2; ++t)
    {
        Hardening::XmlNode root;
        if (!Hardening::ParseXml(*apText[t], t ? "ShaderOverrides.props" : "ShaderPrograms.props", root, rsWhy))
        {
            return false;
        }
        std::vector<const Hardening::XmlNode*> nodes;
        Hardening::Elements(root, nodes);
        for (size_t i = 0; i < nodes.size(); ++i)
        {
            const Hardening::XmlNode& rNode = *nodes[i];
            if (Hardening::IsMsb(rNode, "ShaderProgram"))
            {
                RowT row;
                row.sHash = Hardening::Attr(rNode, "Include");
                row.bVertex = Hardening::Attr(rNode, "Kind") == "vs";
                row.sDefinition = Hardening::Attr(rNode, "Definition");
                row.uiState = (unsigned int)atoi(Hardening::Attr(rNode, "State").c_str());
                row.uses = Split(Hardening::Attr(rNode, "Uses"), ';');
                row.sLiveConsts = Hardening::Attr(rNode, "LiveConsts");
                row.sOut = Hardening::Attr(rNode, "Out");
                row.sSamplers = Hardening::Attr(rNode, "Samplers");
                row.sStages = Hardening::Attr(rNode, "Stages");
                row.sPosClass = Hardening::Attr(rNode, "PosClass");
                row.sDependencies = Hardening::Attr(rNode, "Deps");
                rTable.rows.push_back(row);
            }
            else if (Hardening::IsMsb(rNode, "ShaderPair"))
            {
                PairT pair;
                pair.sVertex = Hardening::Attr(rNode, "Vs");
                pair.sPixel = Hardening::Attr(rNode, "Ps");
                pair.uses = Split(Hardening::Attr(rNode, "Uses"), ';');
                rTable.pairs.push_back(pair);
            }
            else if (Hardening::IsMsb(rNode, "ShaderReady"))
            {
                ReadyT ready;
                ready.sDefinition = Hardening::Attr(rNode, "Include");
                ready.bMaxState = !Hardening::Attr(rNode, "MaxState").empty();
                ready.uiMaxState = (unsigned int)atoi(Hardening::Attr(rNode, "MaxState").c_str());
                rTable.ready.push_back(ready);
            }
            else if (Hardening::IsMsb(rNode, "ShaderVariant"))
            {
                VariantT variant;
                variant.sHash = Hardening::Attr(rNode, "Include");
                variant.sTypes = Hardening::Attr(rNode, "Types");
                rTable.variants.push_back(variant);
            }
        }
    }
    return true;
}

void AddEmbedded(TableT& rTable)
{
    static const char kacDigits[] = "0123456789abcdef";
    for (unsigned int i = 0; i < pcShaderPrograms::Count(); ++i)
    {
        const pcShaderPrograms::ProgramT* pProgram = pcShaderPrograms::Row(i);
        CompiledT compiled;
        compiled.bNamed = pProgram->pcName != 0;
        for (unsigned int k = 0; !compiled.bNamed && k < pcShaderPrograms::HASH_BYTES; ++k)
        {
            compiled.sKey += kacDigits[pProgram->aucHash[k] >> 4];
            compiled.sKey += kacDigits[pProgram->aucHash[k] & 15];
        }
        if (compiled.bNamed)
        {
            compiled.sKey = pProgram->pcName;
        }
        compiled.bVertex = pProgram->eKind == pcShaderPrograms::KIND_VERTEX;
        compiled.pBytes = pProgram->pBytes;
        compiled.uiSize = pProgram->uiSize;
        compiled.sTypes = pProgram->pcTypes ? pProgram->pcTypes : "";
        rTable.compiled.push_back(compiled);
    }
}

bool Planted(const char* pcName, CompiledT& rCompiled)
{
    for (size_t i = 0; kaPlanted[i].pcName != 0; ++i)
    {
        if (strcmp(kaPlanted[i].pcName, pcName) == 0)
        {
            rCompiled.sKey = pcName;
            rCompiled.bNamed = false;
            rCompiled.bVertex = kaPlanted[i].bVertex;
            rCompiled.pBytes = kaPlanted[i].pBytes;
            rCompiled.uiSize = kaPlanted[i].uiSize;
            return true;
        }
    }
    return false;
}

RowT Row(const char* pcHash, bool bVertex, const char* pcDefinition)
{
    RowT row;
    row.sHash = pcHash;
    row.bVertex = bVertex;
    row.sDefinition = pcDefinition;
    row.uiState = 0;
    row.uses.push_back(pcDefinition);
    row.sLiveConsts = "-";
    row.sOut = "-";
    row.sSamplers = "-";
    row.sStages = "-";
    return row;
}

namespace
{

struct ParsedT
{
    ShaderBytecode::ProgramT program;
    ShaderBytecode::TraceT trace;
};

bool Parse(const CompiledT& rCompiled, ParsedT& rParsed, FindingsT& rFindings)
{
    std::string sWhy;
    if (!ShaderBytecode::Read(rCompiled.pBytes, rCompiled.uiSize, rParsed.program, sWhy) ||
        !ShaderBytecode::Trace(rParsed.program, rParsed.trace, sWhy))
    {
        rFindings.push_back(rCompiled.sKey + ": the compiled program cannot be read: " + sWhy);
        return false;
    }
    return true;
}

const CompiledT* FindCompiled(const TableT& rTable, const std::string& sKey)
{
    for (size_t i = 0; i < rTable.compiled.size(); ++i)
    {
        if (rTable.compiled[i].sKey == sKey)
        {
            return &rTable.compiled[i];
        }
    }
    return 0;
}

std::vector<const CompiledT*> FindAllCompiled(const TableT& rTable, const std::string& sKey)
{
    std::vector<const CompiledT*> found;
    for (size_t i = 0; i < rTable.compiled.size(); ++i)
    {
        if (rTable.compiled[i].sKey == sKey)
        {
            found.push_back(&rTable.compiled[i]);
        }
    }
    return found;
}

std::string VariantName(const CompiledT& rCompiled)
{
    return rCompiled.sTypes.empty() ? rCompiled.sKey : rCompiled.sKey + " " + rCompiled.sTypes;
}

unsigned int VariantCount(const TableT& rTable, const std::string& sHash)
{
    unsigned int uiCount = 0;
    for (size_t i = 0; i < rTable.variants.size(); ++i)
    {
        uiCount += rTable.variants[i].sHash == sHash ? 1 : 0;
    }
    return uiCount;
}

const RowT* FindRow(const TableT& rTable, const std::string& sHash)
{
    for (size_t i = 0; i < rTable.rows.size(); ++i)
    {
        if (rTable.rows[i].sHash == sHash)
        {
            return &rTable.rows[i];
        }
    }
    return 0;
}

const ReadyT* FindReady(const TableT& rTable, const std::string& sDefinition)
{
    for (size_t i = 0; i < rTable.ready.size(); ++i)
    {
        if (Gate::LowerText(rTable.ready[i].sDefinition) == Gate::LowerText(sDefinition))
        {
            return &rTable.ready[i];
        }
    }
    return 0;
}

bool NeedsProgram(const TableT& rTable, const RowT& rRow)
{
    for (size_t i = 0; i < rRow.uses.size(); ++i)
    {
        const ReadyT* pReady = FindReady(rTable, rRow.uses[i]);
        if (pReady && (!pReady->bMaxState || (i == 0 && rRow.uiState <= pReady->uiMaxState)))
        {
            return true;
        }
    }
    return false;
}

std::string Number(unsigned int uiNumber)
{
    char acText[16];
    _snprintf(acText, sizeof(acText), "%u", uiNumber);
    acText[sizeof(acText) - 1] = 0;
    return acText;
}

std::string MaskText(unsigned int uiMask)
{
    std::string sText;
    for (unsigned int i = 0; i < 4; ++i)
    {
        if (uiMask & (1u << i))
        {
            sText += "xyzw"[i];
        }
    }
    return sText.empty() ? "nothing" : sText;
}

unsigned int WrittenMask(const ShaderBytecode::TraceT& rTrace, const std::string& sOutput)
{
    unsigned int uiMask = 0;
    const std::map<std::string, std::vector<int> >::const_iterator it = rTrace.outputs.find(sOutput);
    for (unsigned int i = 0; it != rTrace.outputs.end() && i < 4; ++i)
    {
        uiMask |= it->second[i] >= 0 ? (1u << i) : 0;
    }
    return uiMask;
}

unsigned int OutMask(const std::string& sOut, const std::string& sName)
{
    const std::vector<std::string> outputs = Split(sOut, ' ');
    for (size_t i = 0; i < outputs.size(); ++i)
    {
        if (outputs[i].compare(0, sName.size() + 1, sName + ".") != 0)
        {
            continue;
        }
        unsigned int uiMask = 0;
        for (size_t k = sName.size() + 1; k < outputs[i].size(); ++k)
        {
            uiMask |= 1u << (std::string("xyzw").find(outputs[i][k]) & 3);
        }
        return uiMask;
    }
    return 0;
}

struct AllowedT
{
    std::set<unsigned int> constants;
    bool bOpen;
    unsigned int uiOpenBase;
};

AllowedT Allowed(const std::string& sLiveConsts)
{
    AllowedT allowed;
    allowed.bOpen = false;
    allowed.uiOpenBase = 0;
    const std::vector<std::string> ranges = Split(sLiveConsts, ',');
    for (size_t i = 0; i < ranges.size(); ++i)
    {
        const std::string& sRange = ranges[i];
        if (sRange.size() < 2 || sRange[0] != 'c')
        {
            continue;
        }
        const unsigned int uiFirst = (unsigned int)atoi(sRange.c_str() + 1);
        const size_t uiDash = sRange.find('-');
        if (sRange[sRange.size() - 1] == '+')
        {
            allowed.bOpen = true;
            allowed.uiOpenBase = uiFirst;
            continue;
        }
        const unsigned int uiLast = uiDash == std::string::npos ? uiFirst : (unsigned int)atoi(sRange.c_str() + uiDash + 1);
        for (unsigned int c = uiFirst; c <= uiLast; ++c)
        {
            allowed.constants.insert(c);
        }
    }
    return allowed;
}

}

void CheckReplacements(const TableT& rTable, FindingsT& rFindings)
{
    for (size_t i = 0; i < rTable.rows.size(); ++i)
    {
        const RowT& rRow = rTable.rows[i];
        if (!NeedsProgram(rTable, rRow))
        {
            continue;
        }
        unsigned int uiCount = 0;
        unsigned int uiKind = 0;
        for (size_t c = 0; c < rTable.compiled.size(); ++c)
        {
            if (rTable.compiled[c].sKey == rRow.sHash)
            {
                ++uiCount;
                uiKind += rTable.compiled[c].bVertex == rRow.bVertex ? 1 : 0;
            }
        }
        const unsigned int uiVariants = VariantCount(rTable, rRow.sHash);
        const unsigned int uiExpected = uiVariants ? uiVariants : 1;
        if (uiCount != uiExpected)
        {
            rFindings.push_back(rRow.sHash + " (" + rRow.sDefinition + "): " + Number(uiCount) +
                                " embedded programs, expected " + Number(uiExpected));
        }
        else if (uiKind != uiCount)
        {
            rFindings.push_back(rRow.sHash + " (" + rRow.sDefinition + "): the embedded program is of the other kind");
        }
    }
    for (size_t c = 0; c < rTable.compiled.size(); ++c)
    {
        if (!rTable.compiled[c].bNamed && FindRow(rTable, rTable.compiled[c].sKey) == 0)
        {
            rFindings.push_back(rTable.compiled[c].sKey + ": the embedded program has no table row");
        }
    }
}

void CheckInterpolants(const TableT& rTable, FindingsT& rFindings)
{
    for (size_t i = 0; i < rTable.pairs.size(); ++i)
    {
        const PairT& rPair = rTable.pairs[i];
        const CompiledT* pVertex = FindCompiled(rTable, rPair.sVertex);
        const CompiledT* pPixel = FindCompiled(rTable, rPair.sPixel);
        const std::string sPair = rPair.sVertex + "+" + rPair.sPixel;
        if ((pVertex == 0) != (pPixel == 0))
        {
            for (size_t u = 0; u < rPair.uses.size(); ++u)
            {
                const ReadyT* pReady = FindReady(rTable, rPair.uses[u]);
                if (pReady && !pReady->bMaxState)
                {
                    rFindings.push_back(sPair + ": only one side of the pair is embedded for the ready definition " +
                                        rPair.uses[u]);
                    break;
                }
            }
        }
        ParsedT vertex;
        if (pVertex == 0 || pPixel == 0 || !Parse(*pVertex, vertex, rFindings))
        {
            continue;
        }
        const std::map<std::string, unsigned int> outputs =
            ShaderBytecode::Declared(vertex.program, ShaderBytecode::REG_TEXCRDOUT_OR_OUTPUT);
        const std::vector<const CompiledT*> pixels = FindAllCompiled(rTable, rPair.sPixel);
        for (size_t p = 0; p < pixels.size(); ++p)
        {
            ParsedT pixel;
            if (!Parse(*pixels[p], pixel, rFindings))
            {
                continue;
            }
            const std::string sVariant = rPair.sVertex + "+" + VariantName(*pixels[p]);
            const std::map<std::string, unsigned int> inputs =
                ShaderBytecode::Declared(pixel.program, ShaderBytecode::REG_INPUT);
            std::map<std::string, unsigned int> reads = ShaderBytecode::InputReads(pixel.trace);
            for (std::map<std::string, unsigned int>::const_iterator it = inputs.begin(); it != inputs.end(); ++it)
            {
                if (outputs.count(it->first) == 0)
                {
                    rFindings.push_back(sVariant + ": the pixel program declares " + it->first +
                                        " and the vertex program has no such output");
                    continue;
                }
                const unsigned int uiMissing = reads[it->first] & it->second & ~WrittenMask(vertex.trace, it->first);
                if (uiMissing != 0)
                {
                    rFindings.push_back(sVariant + ": the pixel program reads " + it->first + "." +
                                        MaskText(uiMissing) + " and the vertex program does not write it");
                }
            }
        }
    }
}

void CheckPositions(const TableT& rTable, FindingsT& rFindings)
{
    std::map<std::string, std::pair<std::string, std::string> > first;
    for (size_t i = 0; i < rTable.rows.size(); ++i)
    {
        const RowT& rRow = rTable.rows[i];
        const CompiledT* pCompiled = rRow.bVertex ? FindCompiled(rTable, rRow.sHash) : 0;
        if (pCompiled == 0)
        {
            continue;
        }
        ParsedT parsed;
        std::string sSignature;
        std::string sWhy;
        if (!Parse(*pCompiled, parsed, rFindings))
        {
            continue;
        }
        if (!ShaderBytecode::PositionSignature(parsed.program, sSignature, sWhy))
        {
            rFindings.push_back(rRow.sHash + ": no position signature: " + sWhy);
            continue;
        }
        if (first.count(rRow.sPosClass) == 0)
        {
            first[rRow.sPosClass] = std::make_pair(rRow.sHash, sSignature);
        }
        else if (first[rRow.sPosClass].second != sSignature)
        {
            rFindings.push_back(first[rRow.sPosClass].first + " and " + rRow.sHash + " share position class " +
                                rRow.sPosClass + " and compile to different position expressions: " +
                                first[rRow.sPosClass].second + " | " + sSignature);
        }
    }
}

void CheckRegisters(const TableT& rTable, FindingsT& rFindings)
{
    for (size_t i = 0; i < rTable.compiled.size(); ++i)
    {
        const CompiledT* pCompiled = &rTable.compiled[i];
        const RowT* pRow = FindRow(rTable, pCompiled->sKey);
        ParsedT parsed;
        if (pRow == 0 || !Parse(*pCompiled, parsed, rFindings))
        {
            continue;
        }
        const RowT& rRow = *pRow;
        const ShaderBytecode::UseT use = ShaderBytecode::Uses(parsed.program);
        const AllowedT allowed = Allowed(rRow.sLiveConsts);
        std::set<unsigned int> defined;
        for (size_t d = 0; d < parsed.program.definitions.size(); ++d)
        {
            defined.insert(parsed.program.definitions[d].uiRegister);
        }
        for (std::set<unsigned int>::const_iterator it = use.constants.begin(); it != use.constants.end(); ++it)
        {
            const bool bNew = !rRow.bVertex && *it >= pcShaderFlush::FIRST_CONSTANT &&
                              *it < pcShaderFlush::FIRST_CONSTANT + pcShaderFlush::NUM_CONSTANTS;
            const bool bOpen = allowed.bOpen && *it >= allowed.uiOpenBase;
            if (defined.count(*it) == 0 && allowed.constants.count(*it) == 0 && !bNew && !bOpen)
            {
                rFindings.push_back(rRow.sHash + ": the compiled program reads c" + Number(*it) +
                                    ", which is not in LiveConsts " + rRow.sLiveConsts);
            }
        }
        if (use.bRelative && !(allowed.bOpen && use.uiRelativeBase >= allowed.uiOpenBase))
        {
            rFindings.push_back(rRow.sHash + ": the compiled program reads constants by address from c" +
                                Number(use.uiRelativeBase) + ", which LiveConsts " + rRow.sLiveConsts +
                                " does not allow");
        }
        const std::vector<std::string> samplers = Split(rRow.sSamplers, ' ');
        for (std::set<unsigned int>::const_iterator it = use.samplers.begin(); it != use.samplers.end(); ++it)
        {
            bool bListed = false;
            for (size_t s = 0; s < samplers.size(); ++s)
            {
                bListed = bListed || samplers[s] == Number(*it);
            }
            if (!bListed)
            {
                rFindings.push_back(rRow.sHash + ": the compiled program uses sampler " + Number(*it) +
                                    ", which is not in Samplers " + rRow.sSamplers);
            }
        }
    }
}

void ProjectedStages(const std::string& sFile, const std::string& sText, std::vector<ProjectedT>& rFlags)
{
    std::string sDefinition = sFile.substr(0, sFile.rfind('.'));
    if (sDefinition.compare(0, 2, "pc") == 0)
    {
        sDefinition.erase(0, 2);
    }
    const size_t uiShader = sDefinition.find("Shader");
    if (uiShader != std::string::npos)
    {
        sDefinition.erase(uiShader, 6);
    }
    const std::string sCall = "pcSetTextureStageState(";
    for (size_t uiAt = sText.find(sCall); uiAt != std::string::npos; uiAt = sText.find(sCall, uiAt + 1))
    {
        const size_t uiOpen = uiAt + sCall.size();
        const size_t uiClose = sText.find(')', uiOpen);
        if (uiClose == std::string::npos)
        {
            break;
        }
        const std::vector<std::string> args = Split(sText.substr(uiOpen, uiClose - uiOpen), ',');
        if (args.size() != 3 || args[1].find("D3DTSS_TEXTURETRANSFORMFLAGS") == std::string::npos ||
            args[2].find("D3DTTFF_PROJECTED") == std::string::npos)
        {
            continue;
        }
        const std::string sStage = args[0].substr(args[0].find_first_not_of(' '));
        ProjectedT flag;
        flag.sDefinition = sDefinition;
        flag.iStage = sStage.size() == 1 && sStage[0] >= '0' && sStage[0] <= '3' ? sStage[0] - '0' : -1;
        rFlags.push_back(flag);
    }
}

namespace
{

void Leaves(const ShaderBytecode::TraceT& rTrace, int iRoot, std::set<std::string>& rLeaves)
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
        const ShaderBytecode::NodeT& rNode = rTrace.nodes[iNode];
        if (rNode.sOp == "c")
        {
            rLeaves.insert("c" + Number(rNode.uiNumber) + rNode.sName);
        }
        else if (rNode.sOp == "in")
        {
            rLeaves.insert(rNode.sName);
        }
        pending.insert(pending.end(), rNode.args.begin(), rNode.args.end());
    }
}

unsigned int SamplerType(const ShaderBytecode::ProgramT& rProgram, unsigned int uiStage)
{
    for (size_t i = 0; i < rProgram.declarations.size(); ++i)
    {
        const ShaderBytecode::DeclarationT& rDecl = rProgram.declarations[i];
        if (rDecl.dest.reg.uiType == ShaderBytecode::REG_SAMPLER && rDecl.dest.reg.uiNumber == uiStage)
        {
            return rDecl.uiTextureType;
        }
    }
    return 0;
}

std::string FollowsFlag(const ShaderBytecode::TraceT& rTrace, unsigned int uiStage)
{
    const std::string sSampler = "s" + Number(uiStage);
    const std::string sFlag = "c" + Number(pcShaderFlush::FIRST_CONSTANT + 2) + "." + "xyzw"[uiStage];
    const std::string sDivisor = "TEXCOORD" + Number(uiStage) + ".w";
    unsigned int uiLookups = 0;
    for (size_t i = 0; i < rTrace.nodes.size(); ++i)
    {
        const ShaderBytecode::NodeT& rNode = rTrace.nodes[i];
        if (rNode.sOp != "tex" || rNode.args.size() != 2 || rTrace.nodes[rNode.args[1]].sName != sSampler)
        {
            continue;
        }
        ++uiLookups;
        std::set<std::string> leaves;
        Leaves(rTrace, rNode.args[0], leaves);
        if (leaves.count(sFlag) == 0 || leaves.count(sDivisor) == 0)
        {
            return "a lookup on stage " + Number(uiStage) + " does not follow " + sFlag + " with a divide by " +
                   sDivisor + ": " + ShaderBytecode::Text(rTrace, rNode.args[0]);
        }
    }
    return uiLookups ? std::string() : "no lookup on stage " + Number(uiStage);
}

}

unsigned int CheckProjected(const TableT& rTable, const std::vector<ProjectedT>& rFlags, FindingsT& rFindings)
{
    const unsigned int kuiTypeCube = 3;
    unsigned int uiCases = 0;
    for (size_t i = 0; i < rTable.pairs.size(); ++i)
    {
        const PairT& rPair = rTable.pairs[i];
        const RowT* pVertex = FindRow(rTable, rPair.sVertex);
        const RowT* pPixel = FindRow(rTable, rPair.sPixel);
        const CompiledT* pCompiledVertex = FindCompiled(rTable, rPair.sVertex);
        if (pVertex == 0 || pPixel == 0 || pCompiledVertex == 0)
        {
            continue;
        }
        const std::vector<std::string> stages = Split(pPixel->sStages, ' ');
        std::set<unsigned int> flagged;
        for (size_t u = 0; u < rPair.uses.size(); ++u)
        {
            for (size_t f = 0; f < rFlags.size(); ++f)
            {
                if (Gate::LowerText(rFlags[f].sDefinition) != Gate::LowerText(rPair.uses[u]))
                {
                    continue;
                }
                for (unsigned int s = 0; s < pcShaderFlush::NUM_STAGES; ++s)
                {
                    if (rFlags[f].iStage < 0 || (unsigned int)rFlags[f].iStage == s)
                    {
                        flagged.insert(s);
                    }
                }
            }
        }
        for (size_t s = 0; s < stages.size(); ++s)
        {
            const unsigned int uiStage = (unsigned int)atoi(stages[s].c_str());
            const std::string sStage = Number(uiStage);
            const unsigned int uiRetail = OutMask(pVertex->sOut, "T" + sStage);
            if ((stages[s] != sStage + ":tex" && stages[s] != sStage + ":texbem") || flagged.count(uiStage) == 0 ||
                (uiRetail & 8) == 0)
            {
                continue;
            }
            ++uiCases;
            const std::string sCase = rPair.sVertex + "+" + rPair.sPixel + " stage " + stages[s];
            ParsedT vertex;
            if (Parse(*pCompiledVertex, vertex, rFindings))
            {
                const unsigned int uiWritten = WrittenMask(vertex.trace, "TEXCOORD" + sStage);
                if ((uiRetail & ~uiWritten) != 0)
                {
                    rFindings.push_back(sCase + ": the compiled vertex program writes TEXCOORD" + sStage + "." +
                                        MaskText(uiWritten) + " and the retail one T" + sStage + "." +
                                        MaskText(uiRetail));
                }
            }
            const std::vector<const CompiledT*> pixels = FindAllCompiled(rTable, rPair.sPixel);
            for (size_t p = 0; p < pixels.size(); ++p)
            {
                ParsedT pixel;
                if (!Parse(*pixels[p], pixel, rFindings) || SamplerType(pixel.program, uiStage) == kuiTypeCube)
                {
                    continue;
                }
                const std::string sWhy = FollowsFlag(pixel.trace, uiStage);
                if (!sWhy.empty())
                {
                    rFindings.push_back(sCase + " " + VariantName(*pixels[p]) + ": " + sWhy);
                }
            }
        }
    }
    return uiCases;
}

namespace
{

bool IsValue(const ShaderBytecode::TraceT& rTrace, int iNode, float fValue)
{
    float fConstant = 0.0f;
    return ShaderBytecode::ConstantValue(rTrace, iNode, fConstant) && fConstant == fValue;
}

bool HasPair(const ShaderBytecode::TraceT& rTrace, int iNode, const char* pcOp, float fBound, int& riOther)
{
    const ShaderBytecode::NodeT& rNode = rTrace.nodes[iNode];
    if (rNode.sOp != pcOp || rNode.args.size() != 2)
    {
        return false;
    }
    for (unsigned int i = 0; i < 2; ++i)
    {
        if (IsValue(rTrace, rNode.args[i], fBound))
        {
            riOther = rNode.args[1 - i];
            return true;
        }
    }
    return false;
}

bool IsClamp(const ShaderBytecode::TraceT& rTrace, int iNode)
{
    int iInner = -1;
    int iValue = -1;
    return rTrace.nodes[iNode].sOp == "sat" ||
           (HasPair(rTrace, iNode, "min", 1.0f, iInner) && HasPair(rTrace, iInner, "max", 0.0f, iValue)) ||
           (HasPair(rTrace, iNode, "max", 0.0f, iInner) && HasPair(rTrace, iInner, "min", 1.0f, iValue));
}

void Factors(const ShaderBytecode::TraceT& rTrace, int iNode, std::vector<int>& rFactors)
{
    const ShaderBytecode::NodeT& rNode = rTrace.nodes[iNode];
    if (rNode.sOp == "mul" && rNode.args.size() == 2)
    {
        Factors(rTrace, rNode.args[0], rFactors);
        Factors(rTrace, rNode.args[1], rFactors);
    }
    else
    {
        rFactors.push_back(iNode);
    }
}

int PowBase(const ShaderBytecode::TraceT& rTrace, int iNode)
{
    const ShaderBytecode::NodeT& rPick = rTrace.nodes[iNode];
    if (rPick.sOp != "pick" || rPick.args.size() != 1 || rPick.sName.size() != 2)
    {
        return -1;
    }
    const ShaderBytecode::NodeT& rPow = rTrace.nodes[rPick.args[0]];
    if (rPow.sOp != "pow" || rPow.args.size() != 2)
    {
        return -1;
    }
    const ShaderBytecode::NodeT& rBase = rTrace.nodes[rPow.args[0]];
    const size_t uiComponent = std::string("xyzw").find(rPick.sName[1]);
    return rBase.sOp == "v" && uiComponent < rBase.args.size() ? rBase.args[uiComponent] : -1;
}

bool IsPositiveTest(const ShaderBytecode::TraceT& rTrace, int iNode, int iOf)
{
    const ShaderBytecode::NodeT& rNode = rTrace.nodes[iNode];
    if (rNode.sOp != "slt" || rNode.args.size() != 2 || rNode.args[1] != iOf)
    {
        return false;
    }
    const ShaderBytecode::NodeT& rNegated = rTrace.nodes[rNode.args[0]];
    return IsValue(rTrace, rNode.args[0], 0.0f) ||
           (rNegated.sOp == "neg" && rNegated.args.size() == 1 && rNegated.args[0] == iOf);
}

bool IsNonNegative(const ShaderBytecode::TraceT& rTrace, int iNode)
{
    std::vector<int> factors;
    Factors(rTrace, iNode, factors);
    for (size_t i = 0; i < factors.size(); ++i)
    {
        const ShaderBytecode::NodeT& rFactor = rTrace.nodes[factors[i]];
        float fConstant = 0.0f;
        bool bNonNegative = rFactor.sOp == "slt" || rFactor.sOp == "sge" || IsClamp(rTrace, factors[i]) ||
                            (ShaderBytecode::ConstantValue(rTrace, factors[i], fConstant) && fConstant >= 0.0f);
        const int iBase = PowBase(rTrace, factors[i]);
        for (size_t k = 0; !bNonNegative && iBase >= 0 && k < factors.size(); ++k)
        {
            bNonNegative = IsPositiveTest(rTrace, factors[k], iBase);
        }
        if (!bNonNegative)
        {
            return false;
        }
    }
    return true;
}

bool IsSaturated(const ShaderBytecode::TraceT& rTrace, int iNode)
{
    float fConstant = 0.0f;
    if (ShaderBytecode::ConstantValue(rTrace, iNode, fConstant))
    {
        return fConstant >= 0.0f && fConstant <= 1.0f;
    }
    const ShaderBytecode::NodeT& rNode = rTrace.nodes[iNode];
    if (rNode.sOp == "cmp" && rNode.args.size() == 3)
    {
        return IsSaturated(rTrace, rNode.args[1]) && IsSaturated(rTrace, rNode.args[2]);
    }
    int iInner = -1;
    return IsClamp(rTrace, iNode) || (HasPair(rTrace, iNode, "min", 1.0f, iInner) && IsNonNegative(rTrace, iInner));
}

bool IsNegated(const ShaderBytecode::TraceT& rTrace, int iNode, int iOf)
{
    const ShaderBytecode::NodeT& rNode = rTrace.nodes[iNode];
    const ShaderBytecode::NodeT& rOf = rTrace.nodes[iOf];
    if (rNode.sOp == "k" && rOf.sOp == "k")
    {
        return rNode.uiNumber == (rOf.uiNumber ^ 0x80000000u);
    }
    return rNode.sOp == "neg" && rNode.args[0] == iOf;
}

std::string DifferenceForm(const ShaderBytecode::TraceT& rTrace, int iNode, int iAlpha)
{
    const ShaderBytecode::NodeT& rNode = rTrace.nodes[iNode];
    if (rNode.sOp == "c" && rNode.uiNumber == 9 && rNode.sName == ".y" && IsValue(rTrace, iAlpha, 0.0f))
    {
        return "add(c9.y,neg(@))";
    }
    for (unsigned int i = 0; rNode.sOp == "add" && rNode.args.size() == 2 && i < 2; ++i)
    {
        const ShaderBytecode::NodeT& rReference = rTrace.nodes[rNode.args[i]];
        if (rReference.sOp == "c" && rReference.uiNumber == 9 && rReference.sName == ".y" &&
            IsNegated(rTrace, rNode.args[1 - i], iAlpha))
        {
            return "add(c9.y,neg(@))";
        }
    }
    return ShaderBytecode::Text(rTrace, iNode);
}

std::string OperandForm(const ShaderBytecode::TraceT& rTrace, int iNode, int iAlpha)
{
    const ShaderBytecode::NodeT& rNode = rTrace.nodes[iNode];
    if (rNode.sOp != "cmp" || rNode.args.size() != 3)
    {
        return ShaderBytecode::Text(rTrace, iNode);
    }
    return "cmp(" + DifferenceForm(rTrace, rNode.args[0], iAlpha) + "," + ShaderBytecode::Text(rTrace, rNode.args[1]) +
           "," + ShaderBytecode::Text(rTrace, rNode.args[2]) + ")";
}

}

void CheckVertexOutputs(const TableT& rTable, FindingsT& rFindings)
{
    for (size_t i = 0; i < rTable.rows.size(); ++i)
    {
        const RowT& rRow = rTable.rows[i];
        const CompiledT* pCompiled = rRow.bVertex ? FindCompiled(rTable, rRow.sHash) : 0;
        ParsedT parsed;
        if (pCompiled == 0 || !Parse(*pCompiled, parsed, rFindings))
        {
            continue;
        }
        const ShaderBytecode::TraceT& rTrace = parsed.trace;
        std::map<std::string, std::vector<int> >::const_iterator it = rTrace.outputs.find("FOG0");
        const int iFog = it == rTrace.outputs.end() ? -1 : it->second[0];
        if (iFog < 0)
        {
            rFindings.push_back(rRow.sHash + ": the compiled vertex program has no FOG output");
        }
        else
        {
            if (OutMask(rRow.sOut, "Fog") == 0 && !IsValue(rTrace, iFog, 0.0f))
            {
                rFindings.push_back(rRow.sHash + ": the retail program writes no fog and the compiled program writes " +
                                    ShaderBytecode::Text(rTrace, iFog) + " to FOG, expected 0");
            }
            if (IsClamp(rTrace, iFog))
            {
                rFindings.push_back(rRow.sHash + ": the compiled vertex program clamps FOG: " +
                                    ShaderBytecode::Text(rTrace, iFog));
            }
        }
        const char* const apcColor[] = { "COLOR0", "COLOR1" };
        for (size_t c = 0; c < 2; ++c)
        {
            it = rTrace.outputs.find(apcColor[c]);
            for (unsigned int k = 0; it != rTrace.outputs.end() && k < 4; ++k)
            {
                if (it->second[k] >= 0 && !IsSaturated(rTrace, it->second[k]))
                {
                    rFindings.push_back(rRow.sHash + ": " + apcColor[c] + "." + "xyzw"[k] +
                                        " is not saturated at its last write: " +
                                        ShaderBytecode::Text(rTrace, it->second[k]));
                    break;
                }
            }
        }
    }
}

std::string DiscardForm(const CompiledT& rCompiled)
{
    ParsedT parsed;
    FindingsT unread;
    if (!Parse(rCompiled, parsed, unread))
    {
        return unread[0];
    }
    const ShaderBytecode::TraceT& rTrace = parsed.trace;
    if (rTrace.kills.empty())
    {
        return "no texkill";
    }
    const std::map<std::string, std::vector<int> >::const_iterator it = rTrace.outputs.find("C0");
    const int iAlpha = it == rTrace.outputs.end() ? -1 : it->second[3];
    if (iAlpha < 0)
    {
        return "no output alpha";
    }
    if (!IsSaturated(rTrace, iAlpha))
    {
        return "unsaturated output alpha " + ShaderBytecode::Text(rTrace, iAlpha);
    }
    std::string sForm;
    for (size_t k = 0; k < rTrace.kills.size(); ++k)
    {
        for (unsigned int i = 0; i < 4; ++i)
        {
            if (rTrace.kills[k][i] < 0)
            {
                continue;
            }
            const std::string sOperand = OperandForm(rTrace, rTrace.kills[k][i], iAlpha);
            if (!sForm.empty() && sOperand != sForm)
            {
                return "texkill operands that differ: " + sForm + " | " + sOperand;
            }
            sForm = sOperand;
        }
    }
    return sForm;
}

void CheckDiscards(const TableT& rTable, const char* pcForm, FindingsT& rFindings)
{
    for (size_t i = 0; i < rTable.compiled.size(); ++i)
    {
        const CompiledT& rCompiled = rTable.compiled[i];
        const std::string sForm = rCompiled.bVertex ? std::string(pcForm) : DiscardForm(rCompiled);
        if (sForm != pcForm)
        {
            rFindings.push_back(rCompiled.sKey + ": the discard is " + sForm + ", expected " + pcForm);
        }
    }
}

void CheckLights(const TableT& rTable, unsigned int uiFirstLight, unsigned int uiLastLight, FindingsT& rFindings)
{
    for (size_t i = 0; i < rTable.rows.size(); ++i)
    {
        const RowT& rRow = rTable.rows[i];
        const CompiledT* pCompiled = rRow.bVertex ? FindCompiled(rTable, rRow.sHash) : 0;
        ParsedT parsed;
        if (pCompiled == 0 || !Parse(*pCompiled, parsed, rFindings))
        {
            continue;
        }
        const ShaderBytecode::UseT use = ShaderBytecode::Uses(parsed.program);
        const AllowedT allowed = Allowed(rRow.sLiveConsts);
        std::set<unsigned int> defined;
        for (size_t d = 0; d < parsed.program.definitions.size(); ++d)
        {
            defined.insert(parsed.program.definitions[d].uiRegister);
        }
        std::set<unsigned int> read;
        std::set<unsigned int> retail;
        for (unsigned int c = uiFirstLight; c <= uiLastLight; ++c)
        {
            if (use.constants.count(c) != 0 && defined.count(c) == 0)
            {
                read.insert(c);
            }
            if (allowed.constants.count(c) != 0)
            {
                retail.insert(c);
            }
        }
        if (read != retail)
        {
            rFindings.push_back(rRow.sHash + ": the compiled program reads light registers " +
                                (read.empty() ? std::string("none") : ShaderBytecode::ConstantRanges(read)) +
                                " and its retail program " +
                                (retail.empty() ? std::string("none") : ShaderBytecode::ConstantRanges(retail)));
        }
    }
}

namespace
{

struct RetailOutputT
{
    unsigned int uiMask;
    std::set<std::string> dependencies;
};

bool ParseDependencies(const std::string& sText, std::map<std::string, RetailOutputT>& rOutputs)
{
    const std::vector<std::string> outputs = Split(sText, ' ');
    for (size_t i = 0; i < outputs.size(); ++i)
    {
        const size_t uiDot = outputs[i].find('.');
        const size_t uiColon = outputs[i].find(':');
        if (uiDot == std::string::npos || uiColon == std::string::npos || uiColon < uiDot)
        {
            return false;
        }
        RetailOutputT& rOutput = rOutputs[outputs[i].substr(0, uiDot)];
        rOutput.uiMask = 0;
        for (size_t k = uiDot + 1; k < uiColon; ++k)
        {
            rOutput.uiMask |= 1u << (std::string("xyzw").find(outputs[i][k]) & 3);
        }
        const std::vector<std::string> items = Split(outputs[i].substr(uiColon + 1), ',');
        for (size_t k = 0; k < items.size(); ++k)
        {
            const std::string& sItem = items[k];
            const size_t uiDash = sItem.find('-');
            if (sItem == "-")
            {
                continue;
            }
            if (sItem[0] == 'c' && uiDash != std::string::npos)
            {
                const unsigned int uiLast = (unsigned int)atoi(sItem.c_str() + uiDash + 1);
                for (unsigned int c = (unsigned int)atoi(sItem.c_str() + 1); c <= uiLast; ++c)
                {
                    rOutput.dependencies.insert("c" + Number(c));
                }
            }
            else
            {
                rOutput.dependencies.insert(sItem);
            }
        }
    }
    return true;
}

bool FixedFunctionInput(const std::string& sDependency)
{
    if (sDependency == "FOG0")
    {
        return true;
    }
    if (sDependency.size() < 2 || sDependency[0] != 'c' || sDependency.find('[') != std::string::npos)
    {
        return false;
    }
    const unsigned int uiRegister = (unsigned int)atoi(sDependency.c_str() + 1);
    return uiRegister >= pcShaderFlush::FIRST_CONSTANT &&
           uiRegister < pcShaderFlush::FIRST_CONSTANT + pcShaderFlush::NUM_CONSTANTS;
}

std::string Listed(const std::set<std::string>& rItems)
{
    std::string sText;
    for (std::set<std::string>::const_iterator it = rItems.begin(); it != rItems.end(); ++it)
    {
        sText += (sText.empty() ? "" : ",") + *it;
    }
    return sText.empty() ? "nothing" : sText;
}

}

void CheckDependencies(const TableT& rTable, FindingsT& rFindings)
{
    for (size_t i = 0; i < rTable.rows.size(); ++i)
    {
        const RowT& rRow = rTable.rows[i];
        const std::vector<const CompiledT*> compiled = FindAllCompiled(rTable, rRow.sHash);
        if (compiled.empty())
        {
            continue;
        }
        std::map<std::string, RetailOutputT> retail;
        if (rRow.sDependencies.empty() || !ParseDependencies(rRow.sDependencies, retail))
        {
            rFindings.push_back(rRow.sHash + ": Deps \"" + rRow.sDependencies + "\" cannot be read");
            continue;
        }
        for (size_t c = 0; c < compiled.size(); ++c)
        {
            ParsedT parsed;
            if (!Parse(*compiled[c], parsed, rFindings))
            {
                continue;
            }
            const ShaderBytecode::DependenciesT port = ShaderBytecode::Dependencies(parsed.program, parsed.trace);
            for (std::map<std::string, RetailOutputT>::const_iterator it = retail.begin(); it != retail.end(); ++it)
            {
                const ShaderBytecode::DependenciesT::const_iterator found = port.find(it->first);
                std::set<std::string> compiledDependencies;
                for (unsigned int k = 0; found != port.end() && k < 4; ++k)
                {
                    if (it->second.uiMask & found->second.uiMask & (1u << k))
                    {
                        compiledDependencies.insert(found->second.components[k].begin(),
                                                    found->second.components[k].end());
                    }
                }
                std::set<std::string> missing;
                std::set<std::string> extra;
                for (std::set<std::string>::const_iterator d = it->second.dependencies.begin();
                     d != it->second.dependencies.end(); ++d)
                {
                    if (compiledDependencies.count(*d) == 0)
                    {
                        missing.insert(*d);
                    }
                }
                for (std::set<std::string>::const_iterator d = compiledDependencies.begin();
                     d != compiledDependencies.end(); ++d)
                {
                    if (it->second.dependencies.count(*d) == 0 && (rRow.bVertex || !FixedFunctionInput(*d)))
                    {
                        extra.insert(*d);
                    }
                }
                if (!missing.empty() || !extra.empty())
                {
                    rFindings.push_back(VariantName(*compiled[c]) + " (" + rRow.sDefinition + "): " + it->first +
                                        " misses " + Listed(missing) + " and adds " + Listed(extra) +
                                        " against the retail dependencies " + Listed(it->second.dependencies));
                }
            }
        }
    }
}

void CheckSamplerTypes(const TableT& rTable, FindingsT& rFindings)
{
    std::set<std::string> seen;
    for (size_t i = 0; i < rTable.variants.size(); ++i)
    {
        const VariantT& rVariant = rTable.variants[i];
        const RowT* pRow = FindRow(rTable, rVariant.sHash);
        if (pRow == 0)
        {
            rFindings.push_back(rVariant.sHash + ": the ShaderVariant item has no table row");
            continue;
        }
        const std::string sName = rVariant.sHash + " " + rVariant.sTypes;
        const unsigned int uiDeclared = pcShaderVariant::ParseTypes(rVariant.sTypes.c_str());
        if (uiDeclared == pcShaderVariant::INVALID_TYPES)
        {
            rFindings.push_back(rVariant.sHash + ": Types " + rVariant.sTypes +
                                " is not four of 2d, cube, volume and - separated by commas");
            continue;
        }
        if (!seen.insert(sName).second)
        {
            rFindings.push_back(rVariant.sHash + ": two variants with Types " + rVariant.sTypes);
            continue;
        }
        if (!NeedsProgram(rTable, *pRow))
        {
            continue;
        }
        const std::vector<const CompiledT*> compiled = FindAllCompiled(rTable, rVariant.sHash);
        unsigned int uiCount = 0;
        for (size_t c = 0; c < compiled.size(); ++c)
        {
            if (compiled[c]->sTypes != rVariant.sTypes)
            {
                continue;
            }
            ++uiCount;
            const unsigned int uiRead =
                pcShaderVariant::ReadSamplerTypes(compiled[c]->pBytes, (unsigned int)compiled[c]->uiSize);
            if (uiRead != uiDeclared)
            {
                std::string sRead;
                for (unsigned int s = 0; s < pcShaderVariant::NUM_STAGES; ++s)
                {
                    sRead += (s ? "," : "") + std::string(pcShaderVariant::TypeName(pcShaderVariant::StageType(uiRead, s)));
                }
                rFindings.push_back(sName + ": the compiled program declares " + sRead);
            }
        }
        if (uiCount != 1)
        {
            rFindings.push_back(sName + ": " + Number(uiCount) + " embedded programs, expected 1");
        }
        bool bFirst = true;
        for (size_t k = 0; k < i; ++k)
        {
            bFirst = bFirst && rTable.variants[k].sHash != rVariant.sHash;
        }
        if (bFirst && !compiled.empty() && compiled[0]->sTypes != rVariant.sTypes)
        {
            rFindings.push_back(rVariant.sHash + ": the default embedded program is " +
                                (compiled[0]->sTypes.empty() ? std::string("untyped") : compiled[0]->sTypes) +
                                ", expected " + rVariant.sTypes);
        }
    }
    for (size_t c = 0; c < rTable.compiled.size(); ++c)
    {
        const CompiledT& rCompiled = rTable.compiled[c];
        const unsigned int uiVariants = VariantCount(rTable, rCompiled.sKey);
        if (rCompiled.sTypes.empty())
        {
            if (uiVariants != 0)
            {
                rFindings.push_back(rCompiled.sKey + ": embedded without Types while ShaderVariant items exist");
            }
            continue;
        }
        bool bItem = false;
        for (size_t i = 0; i < rTable.variants.size(); ++i)
        {
            bItem = bItem ||
                    (rTable.variants[i].sHash == rCompiled.sKey && rTable.variants[i].sTypes == rCompiled.sTypes);
        }
        if (!bItem)
        {
            rFindings.push_back(VariantName(rCompiled) + ": no ShaderVariant item");
        }
    }
}

}
