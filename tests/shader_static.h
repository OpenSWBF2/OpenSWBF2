#pragma once

#include <stddef.h>
#include <string>
#include <vector>

namespace ShaderStatic
{

struct RowT
{
    std::string sHash;
    bool bVertex;
    std::string sDefinition;
    unsigned int uiState;
    std::vector<std::string> uses;
    std::string sLiveConsts;
    std::string sOut;
    std::string sSamplers;
    std::string sStages;
    std::string sPosClass;
    std::string sDependencies;
};

struct PairT
{
    std::string sVertex;
    std::string sPixel;
    std::vector<std::string> uses;
};

struct ReadyT
{
    std::string sDefinition;
    bool bMaxState;
    unsigned int uiMaxState;
};

struct CompiledT
{
    std::string sKey;
    bool bNamed;
    bool bVertex;
    const unsigned char* pBytes;
    size_t uiSize;
    std::string sTypes;
};

struct VariantT
{
    std::string sHash;
    std::string sTypes;
};

struct ProjectedT
{
    std::string sDefinition;
    int iStage;
};

struct TableT
{
    std::vector<RowT> rows;
    std::vector<PairT> pairs;
    std::vector<ReadyT> ready;
    std::vector<CompiledT> compiled;
    std::vector<VariantT> variants;
};

typedef std::vector<std::string> FindingsT;

bool LoadTable(const std::string& sPrograms, const std::string& sOverrides, TableT& rTable, std::string& rsWhy);

void AddEmbedded(TableT& rTable);

bool Planted(const char* pcName, CompiledT& rCompiled);

RowT Row(const char* pcHash, bool bVertex, const char* pcDefinition);

void CheckReplacements(const TableT& rTable, FindingsT& rFindings);

void CheckInterpolants(const TableT& rTable, FindingsT& rFindings);

void CheckPositions(const TableT& rTable, FindingsT& rFindings);

void CheckRegisters(const TableT& rTable, FindingsT& rFindings);

void ProjectedStages(const std::string& sFile, const std::string& sText, std::vector<ProjectedT>& rFlags);

unsigned int CheckProjected(const TableT& rTable, const std::vector<ProjectedT>& rFlags, FindingsT& rFindings);

void CheckVertexOutputs(const TableT& rTable, FindingsT& rFindings);

void CheckSamplerTypes(const TableT& rTable, FindingsT& rFindings);

void CheckLights(const TableT& rTable, unsigned int uiFirstLight, unsigned int uiLastLight, FindingsT& rFindings);

void CheckDependencies(const TableT& rTable, FindingsT& rFindings);

std::string DiscardForm(const CompiledT& rCompiled);

void CheckDiscards(const TableT& rTable, const char* pcForm, FindingsT& rFindings);

}
