#pragma once

#include <string>
#include <vector>

namespace ShaderCensus
{

struct ProgramRowT
{
    std::string sHash;
    bool bVertex;
    std::string sDefinition;
    unsigned int uiState;
    unsigned int uiPass;
    unsigned int uiSlot;
    std::vector<std::string> uses;
    std::string sConstants;
    std::string sLiveConstants;
    std::string sStages;
    std::string sPosClass;
    std::string sOutputs;
    std::string sInputs;
    std::string sSamplers;
    std::string sDependencies;
};

struct PairRowT
{
    std::string sVertex;
    std::string sPixel;
    std::vector<std::string> uses;
};

struct BlobT
{
    std::string sHash;
    bool bVertex;
    size_t uiOffset;
    size_t uiSize;
};

struct UseRowT
{
    std::string sDefinition;
    std::string sHash;
    bool bVertex;
    unsigned int uiState;
    unsigned int uiPass;
    unsigned int uiSlot;
};

struct CensusT
{
    std::string sFileSha;
    unsigned int uiChunks;
    unsigned int uiRefusals;
    unsigned int uiLiveDefinitions;
    unsigned int uiVertexEntries;
    unsigned int uiPixelEntries;
    std::vector<BlobT> blobs;
    std::vector<ProgramRowT> programs;
    std::vector<PairRowT> pairs;
    std::vector<UseRowT> uses;
    std::string sListing;
    std::string sInventory;
};

bool Build(const std::vector<unsigned char>& rFile, CensusT& rCensus, std::string& rsWhy);

std::string TableText(const CensusT& rCensus);

}

int ShaderCensusMain(int argc, char** argv);
