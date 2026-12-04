#include "shader_census.h"

#include <windows.h>

#include <ctype.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <algorithm>
#include <map>
#include <set>

#include "gate/gate_keys.h"
#include "gate/gate_machine.h"
#include "shader_bytecode.h"
#include "testutil.h"
#include "PebbleFL/Common/PblSha256.h"
#include "RedEngineFL/Graphics/PC/pcShaderChunk.h"
#include "RedEngineFL/Graphics/PC/pcShaderPrograms.h"
#include "RedEngineFL/Graphics/PC/pcShaderVariant.h"

namespace ShaderCensus
{

namespace
{

struct SourceRowT
{
    const char* pcKey;
    const char* pcSource;
    const char* pcEntry;
    const char* pcDefines;
    const char* pcTypes;
};

const SourceRowT kaSources[] =
{
#include "ShaderProgramSources.inc"
    { 0, 0, 0, 0, 0 }
};

const char* const kpcHlslFolder = "src\\RedEngineFL\\Graphics\\PC\\Shaders\\hlsl";
const char* const kpcDefaultListing = "artifacts\\p58\\listings";

const char* const kapcLive[] = { "normal",         "terrain2",      "interface",
                                 "particle",       "skyfog",        "lightbeam",
                                 "flare",          "sample",        "rain",
                                 "normalmapadder", "prereflection", "water",
                                 "stencilshadow",  "shadowquad",    "ocean",
                                 "refraction",     "decal",         "filtercopy",
                                 "shield",         "zprepass",      "pervertexdiffuselighting",
                                 "perpixeldiffuselighting", "specularlighting", "hdr" };

struct DescHolderT
{
    pcShaderChunk::DescT desc;

    DescHolderT()
    {
        pcShaderChunk::Init(desc);
    }

    ~DescHolderT()
    {
        pcShaderChunk::Free(desc);
    }
};

unsigned int Word(const unsigned char* pBytes)
{
    return (unsigned int)pBytes[0] | ((unsigned int)pBytes[1] << 8) | ((unsigned int)pBytes[2] << 16) |
           ((unsigned int)pBytes[3] << 24);
}

std::string Hex(const unsigned char* pucHash)
{
    static const char kacDigits[] = "0123456789abcdef";
    std::string sHex;
    for (unsigned int i = 0; i < PBL_SHA256_BYTES; ++i)
    {
        sHex += kacDigits[pucHash[i] >> 4];
        sHex += kacDigits[pucHash[i] & 15];
    }
    return sHex;
}

std::string Format(const char* pcFormat, ...)
{
    char acText[512];
    va_list args;
    va_start(args, pcFormat);
    _vsnprintf(acText, sizeof(acText), pcFormat, args);
    va_end(args);
    acText[sizeof(acText) - 1] = 0;
    return acText;
}

bool IsLive(const std::string& sName)
{
    const std::string sLower = Gate::LowerText(sName);
    for (size_t i = 0; i < sizeof(kapcLive) / sizeof(kapcLive[0]); ++i)
    {
        if (sLower == kapcLive[i])
        {
            return true;
        }
    }
    return false;
}

void AddUse(std::vector<std::string>& rUses, const std::string& sName)
{
    if (std::find(rUses.begin(), rUses.end(), sName) == rUses.end())
    {
        rUses.push_back(sName);
    }
}

std::string JoinUses(const std::vector<std::string>& rUses)
{
    std::string sText;
    for (size_t i = 0; i < rUses.size(); ++i)
    {
        sText += (i ? ";" : "") + rUses[i];
    }
    return sText;
}

struct BuildT
{
    const std::vector<unsigned char>* pFile;
    CensusT* pCensus;
    std::map<std::string, size_t> blobIndex;
    std::map<std::string, size_t> programIndex;
    std::map<std::string, size_t> pairIndex;
};

bool Analyse(const BuildT& rBuild, const BlobT& rBlob, ShaderBytecode::ProgramT& rProgram,
             ShaderBytecode::UseT& rUse, std::string& rsWhy)
{
    if (!ShaderBytecode::Read(&(*rBuild.pFile)[rBlob.uiOffset], rBlob.uiSize, rProgram, rsWhy))
    {
        rsWhy = "program " + rBlob.sHash + ": " + rsWhy;
        return false;
    }
    rUse = ShaderBytecode::Uses(rProgram);
    return true;
}

bool AddRow(BuildT& rBuild, const std::string& sHash, const std::string& sDefinition, unsigned int uiState,
            unsigned int uiPass, unsigned int uiSlot, std::string& rsWhy)
{
    std::map<std::string, size_t>::const_iterator it = rBuild.programIndex.find(sHash);
    if (it != rBuild.programIndex.end())
    {
        AddUse(rBuild.pCensus->programs[it->second].uses, sDefinition);
        return true;
    }
    const BlobT& rBlob = rBuild.pCensus->blobs[rBuild.blobIndex[sHash]];
    ShaderBytecode::ProgramT program;
    ShaderBytecode::UseT use;
    if (!Analyse(rBuild, rBlob, program, use, rsWhy))
    {
        return false;
    }
    ProgramRowT row;
    row.sHash = sHash;
    row.bVertex = rBlob.bVertex;
    row.sDefinition = sDefinition;
    row.uiState = uiState;
    row.uiPass = uiPass;
    row.uiSlot = uiSlot;
    row.uses.push_back(sDefinition);
    row.sConstants = ShaderBytecode::ConstantsText(use);
    row.sOutputs = ShaderBytecode::OutputsText(use);
    row.sInputs = ShaderBytecode::InputsText(use);
    row.sSamplers = ShaderBytecode::SamplersText(use);
    ShaderBytecode::TraceT trace;
    std::string sSignature;
    if (!ShaderBytecode::Trace(program, trace, rsWhy) ||
        (row.bVertex && !ShaderBytecode::PositionSignature(program, sSignature, rsWhy)))
    {
        rsWhy = "program " + sHash + ": " + rsWhy;
        return false;
    }
    row.sLiveConstants = ShaderBytecode::ConstantsText(ShaderBytecode::LiveUses(trace));
    row.sStages = ShaderBytecode::StagesText(program);
    row.sDependencies = ShaderBytecode::DependenciesText(ShaderBytecode::Dependencies(program, trace));
    if (row.bVertex)
    {
        unsigned char aucClass[PBL_SHA256_BYTES];
        PblSha256(sSignature.data(), sSignature.size(), aucClass);
        row.sPosClass = Hex(aucClass).substr(0, 8);
    }
    rBuild.programIndex[sHash] = rBuild.pCensus->programs.size();
    rBuild.pCensus->programs.push_back(row);
    return true;
}

bool AddInventory(BuildT& rBuild, const std::string& sName, const std::vector<std::string>& rHashes, bool bVertex,
                  std::string& rsWhy)
{
    std::set<std::string> seen;
    for (size_t i = 0; i < rHashes.size(); ++i)
    {
        if (!seen.insert(rHashes[i]).second)
        {
            continue;
        }
        const BlobT& rBlob = rBuild.pCensus->blobs[rBuild.blobIndex[rHashes[i]]];
        ShaderBytecode::ProgramT program;
        ShaderBytecode::UseT use;
        if (!Analyse(rBuild, rBlob, program, use, rsWhy))
        {
            return false;
        }
        std::string sTail;
        if (bVertex)
        {
            for (std::map<std::string, unsigned int>::const_iterator it = use.outputs.begin(); it != use.outputs.end();
                 ++it)
            {
                sTail += " o" + it->first;
            }
            if (use.outputs.empty())
            {
                sTail = " ";
            }
        }
        else
        {
            sTail = " t:";
            for (std::set<unsigned int>::const_iterator it = use.textureRegisters.begin();
                 it != use.textureRegisters.end(); ++it)
            {
                sTail += Format(it == use.textureRegisters.begin() ? "%u" : ",%u", *it);
            }
        }
        rBuild.pCensus->sInventory +=
            Format("%s %s[%u] %s %s n=%u %s", sName.c_str(), bVertex ? "vs" : "ps", (unsigned int)i,
                   rHashes[i].c_str(), ShaderBytecode::Profile(program).c_str(), (unsigned int)program.instructions.size(),
                   ShaderBytecode::ConstantRanges(use.constants).c_str()) +
            sTail + "\n";
    }
    return true;
}

void AddUseRow(CensusT& rCensus, const std::string& sDefinition, const std::string& sHash, bool bVertex,
               unsigned int uiState, unsigned int uiPass, unsigned int uiSlot)
{
    UseRowT use;
    use.sDefinition = sDefinition;
    use.sHash = sHash;
    use.bVertex = bVertex;
    use.uiState = uiState;
    use.uiPass = uiPass;
    use.uiSlot = uiSlot;
    rCensus.uses.push_back(use);
}

bool AddDefinition(BuildT& rBuild, size_t uiBody, unsigned int uiSize, std::string& rsWhy)
{
    CensusT& rCensus = *rBuild.pCensus;
    const unsigned char* pBody = &(*rBuild.pFile)[uiBody];
    DescHolderT holder;
    const pcShaderChunk::DescT& d = holder.desc;
    const char* pcRefusal = 0;
    if (!pcShaderChunk::Parse(pBody, uiSize, holder.desc, pcRefusal))
    {
        ++rCensus.uiRefusals;
        rCensus.sListing += Format("SHDR %u at %u REFUSED: %s\n", rCensus.uiChunks, (unsigned int)uiBody,
                                   pcRefusal ? pcRefusal : "-");
        return true;
    }
    const std::string sName = d.acRenderType;
    const bool bLive = IsLive(sName);
    rCensus.uiLiveDefinitions += bLive ? 1 : 0;
    rCensus.sListing += Format("SHDR %u %s %s pipeline=%u vertex-format-support=%u states=%u vs=%u ps=%u\n",
                               rCensus.uiChunks, sName.c_str(), bLive ? "live" : "dead", d.uiPipeline,
                               d.uiVertexFormatSupport, d.uiNumStates, d.uiNumVertexPrograms, d.uiNumPixelPrograms);
    if (!d.bHasPrograms)
    {
        return true;
    }
    rCensus.uiVertexEntries += d.uiNumVertexPrograms;
    rCensus.uiPixelEntries += d.uiNumPixelPrograms;

    std::vector<std::string> vertex;
    std::vector<std::string> pixel;
    for (unsigned int i = 0; i < d.uiNumVertexPrograms + d.uiNumPixelPrograms; ++i)
    {
        const bool bVertex = i < d.uiNumVertexPrograms;
        const pcShaderChunk::ProgramT& rProgram =
            bVertex ? d.pVertexPrograms[i] : d.pPixelPrograms[i - d.uiNumVertexPrograms];
        const std::string sHash = Hex(rProgram.aucHash);
        (bVertex ? vertex : pixel).push_back(sHash);
        if (rBuild.blobIndex.find(sHash) == rBuild.blobIndex.end())
        {
            BlobT blob;
            blob.sHash = sHash;
            blob.bVertex = bVertex;
            blob.uiOffset = uiBody + rProgram.uiOffset;
            blob.uiSize = rProgram.uiSize;
            rBuild.blobIndex[sHash] = rCensus.blobs.size();
            rCensus.blobs.push_back(blob);
        }
    }
    if (!AddInventory(rBuild, sName, pixel, false, rsWhy) ||
        !AddInventory(rBuild, sName, vertex, true, rsWhy))
    {
        return false;
    }

    for (unsigned int uiState = 0; uiState < d.uiNumStates; ++uiState)
    {
        const pcShaderChunk::StateT& rState = d.pStates[uiState];
        for (unsigned int uiPass = 0; uiPass < rState.uiNumPasses; ++uiPass)
        {
            const pcShaderChunk::PassT& rPass = rState.aPass[uiPass];
            const std::string sPixel =
                rPass.uiPixelProgram == pcShaderChunk::NO_PROGRAM ? std::string() : pixel[rPass.uiPixelProgram];
            rCensus.sListing += Format("  state %u pass %u caps=0x%x ps=%s vs:", uiState, uiPass, rPass.uiPassCaps,
                                       sPixel.empty() ? "-" : sPixel.substr(0, 16).c_str());
            if (bLive && !sPixel.empty() && !AddRow(rBuild, sPixel, sName, uiState, uiPass, 0, rsWhy))
            {
                return false;
            }
            if (bLive && !sPixel.empty())
            {
                AddUseRow(rCensus, sName, sPixel, false, uiState, uiPass, 0);
            }
            for (unsigned int uiSlot = 0; uiSlot < pcShaderChunk::MAX_SLOTS; ++uiSlot)
            {
                if (rPass.auiVertexProgram[uiSlot] == pcShaderChunk::NO_PROGRAM)
                {
                    continue;
                }
                const std::string& sVertex = vertex[rPass.auiVertexProgram[uiSlot]];
                rCensus.sListing += Format(" %u=%s", uiSlot, sVertex.substr(0, 16).c_str());
                if (!bLive)
                {
                    continue;
                }
                if (!AddRow(rBuild, sVertex, sName, uiState, uiPass, uiSlot, rsWhy))
                {
                    return false;
                }
                AddUseRow(rCensus, sName, sVertex, true, uiState, uiPass, uiSlot);
                if (sPixel.empty())
                {
                    continue;
                }
                const std::string sKey = sVertex + "+" + sPixel;
                std::map<std::string, size_t>::const_iterator it = rBuild.pairIndex.find(sKey);
                if (it == rBuild.pairIndex.end())
                {
                    PairRowT pair;
                    pair.sVertex = sVertex;
                    pair.sPixel = sPixel;
                    rBuild.pairIndex[sKey] = rCensus.pairs.size();
                    rCensus.pairs.push_back(pair);
                    it = rBuild.pairIndex.find(sKey);
                }
                AddUse(rCensus.pairs[it->second].uses, sName);
            }
            rCensus.sListing += "\n";
        }
    }
    return true;
}

bool ProgramLess(const ProgramRowT& rA, const ProgramRowT& rB)
{
    return rA.sHash < rB.sHash;
}

bool PairLess(const PairRowT& rA, const PairRowT& rB)
{
    return rA.sVertex != rB.sVertex ? rA.sVertex < rB.sVertex : rA.sPixel < rB.sPixel;
}

bool InsideFolder(const std::string& sPath, const std::string& sFolder)
{
    const std::string sLowPath = Gate::LowerText(sPath);
    const std::string sLowFolder = Gate::LowerText(sFolder);
    return sLowPath == sLowFolder ||
           (sLowPath.size() > sLowFolder.size() && sLowPath.compare(0, sLowFolder.size(), sLowFolder) == 0 &&
            sLowPath[sLowFolder.size()] == '\\');
}

std::string FindFxc()
{
    const char* const kapcKeys[] = { "SOFTWARE\\WOW6432Node\\Microsoft\\Microsoft SDKs\\Windows\\v10.0",
                                     "SOFTWARE\\Microsoft\\Microsoft SDKs\\Windows\\v10.0" };
    for (size_t i = 0; i < 2; ++i)
    {
        char acFolder[MAX_PATH];
        DWORD uiSize = sizeof(acFolder);
        if (RegGetValueA(HKEY_LOCAL_MACHINE, kapcKeys[i], "InstallationFolder", RRF_RT_REG_SZ, 0, acFolder, &uiSize) ==
            ERROR_SUCCESS)
        {
            return Gate::JoinPath(acFolder, "bin\\10.0.26100.0\\x86\\fxc.exe");
        }
    }
    return std::string();
}

bool OpenRetailFolder(const char* pcSwitch, const std::string& sFull, std::string& rsFxc)
{
    const std::string sRoot = Gate::FullPath(RepoRoot());
    if (InsideFolder(sFull, sRoot) && !InsideFolder(sFull, Gate::JoinPath(sRoot, "artifacts")))
    {
        printf("shader-census: %s=%s is inside the repo; only artifacts may hold retail programs\n", pcSwitch,
               sFull.c_str());
        return false;
    }
    rsFxc = FindFxc();
    if (rsFxc.empty() || !Gate::FileExists(rsFxc))
    {
        printf("shader-census: fxc.exe not found at %s\n",
               rsFxc.empty() ? "(no Windows SDK registry value)" : rsFxc.c_str());
        return false;
    }
    if (!Gate::MakeDirs(sFull))
    {
        printf("shader-census: cannot create %s\n", sFull.c_str());
        return false;
    }
    return true;
}

bool Disassemble(const std::string& sFxc, const std::string& sFile, const unsigned char* pBytes, size_t uiSize,
                 std::string& rsText)
{
    if (!Gate::WriteTextFile(sFile, std::string((const char*)pBytes, uiSize)))
    {
        printf("shader-census: cannot write %s\n", sFile.c_str());
        return false;
    }
    std::vector<std::string> args;
    args.push_back("/nologo");
    args.push_back("/dumpbin");
    args.push_back(sFile);
    Gate::ProcessSpec spec = Gate::NewProcessSpec(sFxc, args);
    spec.sOutFile = sFile + ".asm";
    spec.bEcho = false;
    const Gate::ProcessResult result = Gate::RunProcess(spec);
    if (!result.bStarted || result.uCode != 0 || !Gate::ReadTextFile(spec.sOutFile, rsText))
    {
        printf("shader-census: fxc failed on %s (exit %lu)\n", sFile.c_str(), result.uCode);
        return false;
    }
    return true;
}

struct SummaryT
{
    std::string sProfile;
    std::string sInstructions;
    std::string sConstants;
    std::string sOutputs;
    std::string sInputs;
    std::string sSamplers;
};

SummaryT Summarise(const unsigned char* pBytes, size_t uiSize)
{
    SummaryT summary;
    ShaderBytecode::ProgramT program;
    std::string sWhy;
    if (pBytes == 0 || !ShaderBytecode::Read(pBytes, uiSize, program, sWhy))
    {
        summary.sProfile = summary.sInstructions = summary.sConstants = summary.sOutputs = summary.sInputs =
            summary.sSamplers = "-";
        return summary;
    }
    const ShaderBytecode::UseT use = ShaderBytecode::Uses(program);
    summary.sProfile = ShaderBytecode::Profile(program);
    summary.sInstructions = Format("%u", (unsigned int)program.instructions.size());
    summary.sConstants = ShaderBytecode::ConstantsText(use);
    summary.sOutputs = program.bVertex ? ShaderBytecode::OutputsText(use) : std::string("-");
    summary.sInputs = program.bVertex ? std::string("-") : ShaderBytecode::InputsText(use);
    summary.sSamplers = program.bVertex ? std::string("-") : ShaderBytecode::SamplersText(use);
    return summary;
}

std::string EntryText(const std::string& sSource, const std::string& sEntry)
{
    size_t uiAt = 0;
    while ((uiAt = sSource.find(sEntry, uiAt)) != std::string::npos)
    {
        const size_t uiEnd = uiAt + sEntry.size();
        const bool bWord = uiAt == 0 || !(isalnum((unsigned char)sSource[uiAt - 1]) || sSource[uiAt - 1] == '_');
        if (bWord && uiEnd < sSource.size() && sSource[uiEnd] == '(')
        {
            const size_t uiLine = sSource.rfind('\n', uiAt);
            const size_t uiStart = uiLine == std::string::npos ? 0 : uiLine + 1;
            int iDepth = 0;
            for (size_t i = sSource.find('{', uiEnd); i < sSource.size(); ++i)
            {
                iDepth += sSource[i] == '{' ? 1 : (sSource[i] == '}' ? -1 : 0);
                if (iDepth == 0)
                {
                    return sSource.substr(uiStart, i + 1 - uiStart) + "\r\n";
                }
            }
            return std::string();
        }
        uiAt = uiEnd;
    }
    return std::string();
}

const SourceRowT* FindSource(const std::string& sHash, const std::string& sTypes)
{
    for (size_t i = 0; kaSources[i].pcKey != 0; ++i)
    {
        if (sHash == kaSources[i].pcKey && sTypes == (kaSources[i].pcTypes ? kaSources[i].pcTypes : ""))
        {
            return &kaSources[i];
        }
    }
    return 0;
}

std::string UsesText(const CensusT& rCensus, const std::string& sDefinition, const std::string& sHash)
{
    std::string sText;
    for (size_t i = 0; i < rCensus.uses.size(); ++i)
    {
        const UseRowT& r = rCensus.uses[i];
        if (r.sDefinition != sDefinition || r.sHash != sHash)
        {
            continue;
        }
        sText += Format(r.bVertex ? "%sstate %u pass %u slot %u" : "%sstate %u pass %u", sText.empty() ? "" : ", ",
                        r.uiState, r.uiPass, r.uiSlot);
    }
    return sText;
}

struct ClearFormT
{
    const char* pcName;
    const char* pcForm;
};

const ClearFormT kaClearForms[] = {
    { "clear_vs0", "pre-transformed position (x, y, z, rhw), no texture coordinate set" },
    { "clear_vs1", "pre-transformed position (x, y, z, rhw), one texture coordinate set; stage 1 reads (0, 0)" },
    { "clear_vs2", "pre-transformed position (x, y, z, rhw), two texture coordinate sets" },
    { "clear_ps_factor", "stage 0: colour SELECTARG1(TFACTOR), alpha SELECTARG1(TFACTOR); stage 1 disabled" },
    { "clear_ps_texture",
      "stage 0: colour MODULATE(TFACTOR, TEXTURE), alpha MODULATE(TFACTOR, TEXTURE); stage 1 disabled" },
    { "clear_ps_texture_constant",
      "stage 0: colour MODULATE(TFACTOR, TEXTURE), alpha SELECTARG1(TFACTOR) under BLENDMODE_CONSTANT_BLEND; "
      "stage 1 disabled" },
    { "clear_ps_mask",
      "stage 0: colour SELECTARG1(TFACTOR); stage 1: colour SELECTARG1(CURRENT), alpha MODULATE(TFACTOR, TEXTURE); "
      "stage 2 disabled" },
    { "clear_ps_texture_mask",
      "stage 0: colour MODULATE(TFACTOR, TEXTURE); stage 1: colour SELECTARG1(CURRENT), alpha "
      "MODULATE(TFACTOR, TEXTURE); stage 2 disabled" }
};

int WriteListing(const std::vector<unsigned char>& rFile, const CensusT& rCensus, const std::string& sDir,
                 const std::string& sOnly)
{
    const std::string sFull = Gate::FullPath(sDir);
    const std::string sPrograms = Gate::JoinPath(sFull, "programs");
    std::string sFxc;
    if (!OpenRetailFolder("--listing", sFull, sFxc) || !Gate::MakeDirs(sPrograms))
    {
        return 2;
    }
    std::map<std::string, size_t> blobIndex;
    for (size_t i = 0; i < rCensus.blobs.size(); ++i)
    {
        blobIndex[rCensus.blobs[i].sHash] = i;
    }
    std::vector<std::string> definitions;
    for (size_t i = 0; i < rCensus.uses.size(); ++i)
    {
        if (sOnly.empty() || Gate::LowerText(sOnly) == Gate::LowerText(rCensus.uses[i].sDefinition))
        {
            AddUse(definitions, rCensus.uses[i].sDefinition);
        }
    }
    const bool bNamed = sOnly.empty() || Gate::LowerText(sOnly) == "clear";
    if (definitions.empty() && !bNamed)
    {
        printf("shader-census: no live definition named %s\n", sOnly.c_str());
        return 2;
    }

    unsigned int uiFailures = 0;
    unsigned int uiPrograms = 0;
    unsigned int uiPorted = 0;
    std::string sTsv = "definition\thash\tkind\tsource\tentry\tdefines\tretail-instructions\tcompiled-instructions\t"
                       "retail-constants\tcompiled-constants\tretail-outputs\tcompiled-outputs\tretail-inputs\t"
                       "compiled-inputs\tretail-samplers\tcompiled-samplers\r\n";
    for (size_t d = 0; d < definitions.size(); ++d)
    {
        const std::string& sDefinition = definitions[d];
        std::string sText = "definition " + sDefinition + "\r\ncore.lvl sha256 " + rCensus.sFileSha + "\r\n";
        std::vector<std::string> hashes;
        for (size_t i = 0; i < rCensus.uses.size(); ++i)
        {
            if (rCensus.uses[i].sDefinition == sDefinition)
            {
                AddUse(hashes, rCensus.uses[i].sHash);
            }
        }
        for (size_t h = 0; h < hashes.size(); ++h)
        {
            const BlobT& rBlob = rCensus.blobs[blobIndex[hashes[h]]];
            const unsigned char* pRetail = &rFile[rBlob.uiOffset];
            const std::string sStem = Gate::JoinPath(sPrograms, rBlob.sHash.substr(0, 16));
            const char* pcExt = rBlob.bVertex ? ".vso" : ".pso";
            unsigned char aucHash[PBL_SHA256_BYTES];
            PblSha256(pRetail, rBlob.uiSize, aucHash);
            const pcShaderPrograms::ProgramT* apVariant[pcShaderVariant::MAX_VARIANTS] = { 0 };
            const unsigned int uiVariants =
                pcShaderPrograms::FindVariants(aucHash, apVariant, pcShaderVariant::MAX_VARIANTS);
            const SummaryT retail = Summarise(pRetail, rBlob.uiSize);
            ++uiPrograms;
            uiPorted += uiVariants ? 1 : 0;

            std::string sRetailAsm;
            if (!Disassemble(sFxc, sStem + ".retail" + pcExt, pRetail, rBlob.uiSize, sRetailAsm))
            {
                ++uiFailures;
            }
            for (unsigned int v = 0; v == 0 || v < uiVariants; ++v)
            {
                const pcShaderPrograms::ProgramT* pCompiled = apVariant[v];
                const std::string sTypes = pCompiled && pCompiled->pcTypes ? pCompiled->pcTypes : "";
                const SourceRowT* pSource = FindSource(rBlob.sHash, sTypes);
                const SummaryT compiled =
                    Summarise(pCompiled ? pCompiled->pBytes : 0, pCompiled ? pCompiled->uiSize : 0);
                std::string sTypesName = sTypes;
                for (size_t k = 0; k < sTypesName.size(); ++k)
                {
                    sTypesName[k] = sTypesName[k] == ',' ? '_' : (sTypesName[k] == '-' ? 'n' : sTypesName[k]);
                }
                std::string sCompiledAsm = "not ported\r\n";
                std::string sEntry = "not ported\r\n";
                if (pCompiled && !Disassemble(sFxc, sStem + ".hlsl" + (sTypes.empty() ? "" : "." + sTypesName) + pcExt,
                                              pCompiled->pBytes, pCompiled->uiSize, sCompiledAsm))
                {
                    ++uiFailures;
                }
                if (pCompiled && pSource)
                {
                    std::string sSource;
                    const std::string sFile =
                        Gate::JoinPath(Gate::JoinPath(RepoRoot(), kpcHlslFolder), pSource->pcSource);
                    sEntry = Gate::ReadTextFile(sFile, sSource) ? EntryText(sSource, pSource->pcEntry) : std::string();
                    if (sEntry.empty())
                    {
                        ++uiFailures;
                        printf("shader-census: entry %s not found in %s\n", pSource->pcEntry, sFile.c_str());
                    }
                }
                const std::string sSourceName = pCompiled && pSource ? pSource->pcSource : "-";
                const std::string sEntryName = pCompiled && pSource ? pSource->pcEntry : "-";
                const std::string sDefines =
                    pCompiled && pSource && pSource->pcDefines[0] ? pSource->pcDefines + 1 : "-";
                sText += "\r\n================================================================\r\n";
                sText += "program " + rBlob.sHash + " " + (rBlob.bVertex ? "vs" : "ps") +
                         (sTypes.empty() ? "" : " variant " + sTypes) + "\r\n";
                sText += "used by " + UsesText(rCensus, sDefinition, rBlob.sHash) + "\r\n";
                sText += "source " + sSourceName + " entry " + sEntryName + " defines " + sDefines + "\r\n";
                sText += "summary: retail | compiled\r\n";
                sText += "  profile: " + retail.sProfile + " | " + compiled.sProfile + "\r\n";
                sText += "  instructions: " + retail.sInstructions + " | " + compiled.sInstructions + "\r\n";
                sText += "  constants: " + retail.sConstants + " | " + compiled.sConstants + "\r\n";
                sText += rBlob.bVertex
                             ? "  outputs: " + retail.sOutputs + " | " + compiled.sOutputs + "\r\n"
                             : "  inputs: " + retail.sInputs + " | " + compiled.sInputs + "\r\n  samplers: " +
                                   retail.sSamplers + " | " + compiled.sSamplers + "\r\n";
                sText += "\r\n---- retail disassembly ----\r\n" + sRetailAsm;
                sText += "\r\n---- HLSL ----\r\n" + sEntry;
                sText += "\r\n---- compiled disassembly ----\r\n" + sCompiledAsm;
                sTsv += sDefinition + "\t" + rBlob.sHash + "\t" + (rBlob.bVertex ? "vs" : "ps") + "\t" + sSourceName +
                        "\t" + sEntryName + "\t" + sDefines + "\t" + retail.sInstructions + "\t" +
                        compiled.sInstructions + "\t" + retail.sConstants + "\t" + compiled.sConstants + "\t" +
                        retail.sOutputs + "\t" + compiled.sOutputs + "\t" + retail.sInputs + "\t" + compiled.sInputs +
                        "\t" + retail.sSamplers + "\t" + compiled.sSamplers + "\t" + (sTypes.empty() ? "-" : sTypes) +
                        "\r\n";
            }
        }
        const std::string sFile = Gate::JoinPath(sFull, Gate::LowerText(sDefinition) + ".txt");
        if (!Gate::WriteTextFile(sFile, sText))
        {
            printf("shader-census: cannot write %s\n", sFile.c_str());
            return 2;
        }
    }
    if (bNamed)
    {
        std::string sText = "definition clear\r\nno retail programs: the reference is the fixed-function stage states "
                            "of pcClearShader::Render_Fixed and the G3-TEXCOORD, G3-VIEWPORT, G3-MIP and "
                            "G3-MISSING-TEXCOORD measurements\r\n";
        for (size_t i = 0; kaSources[i].pcKey != 0; ++i)
        {
            const pcShaderPrograms::ProgramT* pCompiled = pcShaderPrograms::FindNamed(kaSources[i].pcKey);
            if (pCompiled == 0)
            {
                continue;
            }
            const bool bVertex = pCompiled->eKind == pcShaderPrograms::KIND_VERTEX;
            const std::string sName = kaSources[i].pcKey;
            std::string sForm = "not listed\r\n";
            for (size_t f = 0; f < sizeof(kaClearForms) / sizeof(kaClearForms[0]); ++f)
            {
                if (sName == kaClearForms[f].pcName)
                {
                    sForm = std::string(kaClearForms[f].pcForm) + "\r\n";
                }
            }
            const SummaryT compiled = Summarise(pCompiled->pBytes, pCompiled->uiSize);
            std::string sSource;
            std::string sCompiledAsm;
            const std::string sFile = Gate::JoinPath(Gate::JoinPath(RepoRoot(), kpcHlslFolder), kaSources[i].pcSource);
            const std::string sEntry =
                Gate::ReadTextFile(sFile, sSource) ? EntryText(sSource, kaSources[i].pcEntry) : std::string();
            ++uiPrograms;
            ++uiPorted;
            if (sEntry.empty() || !Disassemble(sFxc, Gate::JoinPath(sPrograms, sName) + (bVertex ? ".hlsl.vso" : ".hlsl.pso"),
                                               pCompiled->pBytes, pCompiled->uiSize, sCompiledAsm))
            {
                ++uiFailures;
            }
            const std::string sDefines = kaSources[i].pcDefines[0] ? kaSources[i].pcDefines + 1 : "-";
            sText += "\r\n================================================================\r\n";
            sText += "program " + sName + " " + (bVertex ? "vs" : "ps") + "\r\n";
            sText += std::string("source ") + kaSources[i].pcSource + " entry " + kaSources[i].pcEntry + " defines " +
                     sDefines + "\r\n";
            sText += "summary: compiled\r\n";
            sText += "  profile: " + compiled.sProfile + "\r\n";
            sText += "  instructions: " + compiled.sInstructions + "\r\n";
            sText += "  constants: " + compiled.sConstants + "\r\n";
            sText += bVertex ? "  outputs: " + compiled.sOutputs + "\r\n"
                             : "  inputs: " + compiled.sInputs + "\r\n  samplers: " + compiled.sSamplers + "\r\n";
            sText += "\r\n---- fixed-function form ----\r\n" + sForm;
            sText += "\r\n---- HLSL ----\r\n" + sEntry;
            sText += "\r\n---- compiled disassembly ----\r\n" + sCompiledAsm;
            sTsv += "clear\t" + sName + "\t" + (bVertex ? "vs" : "ps") + "\t" + kaSources[i].pcSource + "\t" +
                    kaSources[i].pcEntry + "\t" + sDefines + "\t-\t" + compiled.sInstructions + "\t-\t" +
                    compiled.sConstants + "\t-\t" + compiled.sOutputs + "\t-\t" + compiled.sInputs + "\t-\t" +
                    compiled.sSamplers + "\t-\r\n";
        }
        if (!Gate::WriteTextFile(Gate::JoinPath(sFull, "clear.txt"), sText))
        {
            printf("shader-census: cannot write clear.txt in %s\n", sFull.c_str());
            return 2;
        }
    }
    if (!Gate::WriteTextFile(Gate::JoinPath(sFull, "summary.tsv"), sTsv))
    {
        printf("shader-census: cannot write summary.tsv in %s\n", sFull.c_str());
        return 2;
    }
    printf("shader-census: listing definitions=%u programs=%u ported=%u failures=%u out=%s\n",
           (unsigned int)definitions.size(), uiPrograms, uiPorted, uiFailures, sFull.c_str());
    return uiFailures ? 1 : 0;
}

int WritePrograms(const std::vector<unsigned char>& rFile, const CensusT& rCensus, const std::string& sOut)
{
    const std::string sFull = Gate::FullPath(sOut);
    std::string sFxc;
    if (!OpenRetailFolder("--out", sFull, sFxc))
    {
        return 2;
    }

    unsigned int uiFailures = 0;
    for (size_t i = 0; i < rCensus.blobs.size(); ++i)
    {
        const BlobT& rBlob = rCensus.blobs[i];
        const std::string sFile =
            Gate::JoinPath(sFull, rBlob.sHash.substr(0, 16) + (rBlob.bVertex ? ".vso" : ".pso"));
        if (!Gate::WriteTextFile(sFile, std::string((const char*)&rFile[rBlob.uiOffset], rBlob.uiSize)))
        {
            printf("shader-census: cannot write %s\n", sFile.c_str());
            return 2;
        }
        std::vector<std::string> args;
        args.push_back("/nologo");
        args.push_back("/dumpbin");
        args.push_back(sFile);
        Gate::ProcessSpec spec = Gate::NewProcessSpec(sFxc, args);
        spec.sOutFile = sFile + ".asm";
        spec.bEcho = false;
        const Gate::ProcessResult result = Gate::RunProcess(spec);
        if (!result.bStarted || result.uCode != 0)
        {
            ++uiFailures;
            printf("shader-census: fxc failed on %s (exit %lu)\n", sFile.c_str(), result.uCode);
        }
    }
    printf("shader-census: programs=%u disassembly-failures=%u out=%s\n", (unsigned int)rCensus.blobs.size(),
           uiFailures, sFull.c_str());
    return uiFailures ? 1 : 0;
}

}

bool Build(const std::vector<unsigned char>& rFile, CensusT& rCensus, std::string& rsWhy)
{
    rCensus = CensusT();
    if (rFile.size() < 8 || memcmp(&rFile[0], "ucfb", 4) != 0)
    {
        rsWhy = "not a ucfb file";
        return false;
    }
    unsigned char aucSha[PBL_SHA256_BYTES];
    PblSha256(&rFile[0], rFile.size(), aucSha);
    rCensus.sFileSha = Hex(aucSha);

    BuildT build;
    build.pFile = &rFile;
    build.pCensus = &rCensus;
    const size_t uiEnd = 8 + (size_t)Word(&rFile[4]) < rFile.size() ? 8 + (size_t)Word(&rFile[4]) : rFile.size();
    size_t uiAt = 8;
    while (uiAt + 8 <= uiEnd)
    {
        const unsigned int uiSize = Word(&rFile[uiAt + 4]);
        if (uiSize > uiEnd - uiAt - 8)
        {
            rsWhy = "chunk past the end of the file";
            return false;
        }
        if (memcmp(&rFile[uiAt], "SHDR", 4) == 0)
        {
            if (!AddDefinition(build, uiAt + 8, uiSize, rsWhy))
            {
                return false;
            }
            ++rCensus.uiChunks;
        }
        uiAt = (uiAt + 8 + uiSize + 3) & ~(size_t)3;
    }
    std::sort(rCensus.programs.begin(), rCensus.programs.end(), ProgramLess);
    std::sort(rCensus.pairs.begin(), rCensus.pairs.end(), PairLess);
    return true;
}

std::string TableText(const CensusT& rCensus)
{
    std::string sText = "<?xml version=\"1.0\" encoding=\"utf-8\"?>\r\n"
                        "<Project xmlns=\"http://schemas.microsoft.com/developer/msbuild/2003\">\r\n"
                        "  <PropertyGroup>\r\n"
                        "    <ShaderProgramsCoreLvlSha256>" +
                        rCensus.sFileSha +
                        "</ShaderProgramsCoreLvlSha256>\r\n"
                        "  </PropertyGroup>\r\n"
                        "  <ItemGroup>\r\n";
    for (size_t i = 0; i < rCensus.programs.size(); ++i)
    {
        const ProgramRowT& r = rCensus.programs[i];
        sText += "    <ShaderProgram Include=\"" + r.sHash + "\" Kind=\"" + (r.bVertex ? "vs" : "ps") +
                 "\" Definition=\"" + r.sDefinition + "\"" + Format(" State=\"%u\" Pass=\"%u\"", r.uiState, r.uiPass) +
                 (r.bVertex ? Format(" Slot=\"%u\"", r.uiSlot) : std::string()) + " Uses=\"" + JoinUses(r.uses) +
                 "\" Consts=\"" + r.sConstants + "\" LiveConsts=\"" + r.sLiveConstants + "\"" +
                 (r.bVertex ? " Out=\"" + r.sOutputs + "\" PosClass=\"" + r.sPosClass + "\""
                            : " In=\"" + r.sInputs + "\" Samplers=\"" + r.sSamplers + "\" Stages=\"" + r.sStages + "\"") +
                 " Deps=\"" + r.sDependencies + "\" />\r\n";
    }
    sText += "  </ItemGroup>\r\n  <ItemGroup>\r\n";
    for (size_t i = 0; i < rCensus.pairs.size(); ++i)
    {
        const PairRowT& r = rCensus.pairs[i];
        sText += "    <ShaderPair Include=\"" + r.sVertex.substr(0, 16) + "+" + r.sPixel.substr(0, 16) + "\" Vs=\"" +
                 r.sVertex + "\" Ps=\"" + r.sPixel + "\" Uses=\"" + JoinUses(r.uses) + "\" />\r\n";
    }
    sText += "  </ItemGroup>\r\n</Project>\r\n";
    return sText;
}

}

int ShaderCensusMain(int argc, char** argv)
{
    std::string sCore;
    std::string sOut;
    std::string sWrite;
    std::string sCheck;
    std::string sListing;
    std::string sDefinition;
    bool bInventory = false;
    for (int i = 1; i < argc; ++i)
    {
        if (strncmp(argv[i], "--core=", 7) == 0)
        {
            sCore = argv[i] + 7;
        }
        else if (strncmp(argv[i], "--out=", 6) == 0)
        {
            sOut = argv[i] + 6;
        }
        else if (strncmp(argv[i], "--table-write=", 14) == 0)
        {
            sWrite = argv[i] + 14;
        }
        else if (strncmp(argv[i], "--table=", 8) == 0)
        {
            sCheck = argv[i] + 8;
        }
        else if (strcmp(argv[i], "--inventory") == 0)
        {
            bInventory = true;
        }
        else if (strncmp(argv[i], "--listing=", 10) == 0)
        {
            sListing = argv[i] + 10;
        }
        else if (strcmp(argv[i], "--listing") == 0)
        {
            sListing = Gate::JoinPath(RepoRoot(), ShaderCensus::kpcDefaultListing);
        }
        else if (strncmp(argv[i], "--definition=", 13) == 0)
        {
            sDefinition = argv[i] + 13;
        }
    }

    std::vector<unsigned char> file;
    if (sCore.empty() || !Gate::ReadFileBytes(sCore, file))
    {
        printf("shader-census: cannot read --core=%s\n", sCore.c_str());
        return 2;
    }
    ShaderCensus::CensusT census;
    std::string sWhy;
    if (!ShaderCensus::Build(file, census, sWhy))
    {
        printf("shader-census: %s\n", sWhy.c_str());
        return 2;
    }

    unsigned int uiVertexRows = 0;
    unsigned int uiShared = 0;
    std::string sShared;
    for (size_t i = 0; i < census.programs.size(); ++i)
    {
        uiVertexRows += census.programs[i].bVertex ? 1 : 0;
        if (census.programs[i].uses.size() > 1)
        {
            ++uiShared;
            sShared += " " + census.programs[i].sHash.substr(0, 16);
        }
    }
    fputs(bInventory ? census.sInventory.c_str() : census.sListing.c_str(), stdout);
    printf("shader-census: core.lvl sha256=%s chunks=%u refusals=%u live=%u vs-entries=%u ps-entries=%u distinct=%u "
           "rows=%u vs-rows=%u ps-rows=%u pairs=%u shared=%u%s\n",
           census.sFileSha.c_str(), census.uiChunks, census.uiRefusals, census.uiLiveDefinitions,
           census.uiVertexEntries, census.uiPixelEntries, (unsigned int)census.blobs.size(),
           (unsigned int)census.programs.size(), uiVertexRows, (unsigned int)census.programs.size() - uiVertexRows,
           (unsigned int)census.pairs.size(), uiShared, sShared.c_str());
    if (census.uiRefusals)
    {
        return 1;
    }

    const std::string sTable = ShaderCensus::TableText(census);
    if (!sWrite.empty() && !Gate::WriteTextFile(sWrite, sTable))
    {
        printf("shader-census: cannot write %s\n", sWrite.c_str());
        return 2;
    }
    if (!sCheck.empty())
    {
        std::string sHave;
        if (!Gate::ReadTextFile(sCheck, sHave))
        {
            printf("shader-census: cannot read %s\n", sCheck.c_str());
            return 2;
        }
        if (sHave != sTable)
        {
            printf("shader-census: %s differs from the table this file gives\n", sCheck.c_str());
            return 1;
        }
    }
    const int iPrograms = sOut.empty() ? 0 : ShaderCensus::WritePrograms(file, census, sOut);
    const int iListing = sListing.empty() ? 0 : ShaderCensus::WriteListing(file, census, sListing, sDefinition);
    return iPrograms > iListing ? iPrograms : iListing;
}
