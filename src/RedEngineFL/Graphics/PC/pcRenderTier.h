#pragma once

namespace RenderTier
{

const int kPipeFixed = 0;
const int kPipeProg1 = 1;
const int kPipeProg2 = 2;

enum Source
{
    kSourceCaps,
    kSourceDevicePipeline,
    kSourceDeviceGeneration,
    kSourceSkyOldTerrain,
    kSourceCount
};

bool WarnOnce(Source eSource);

void ResetWarnings();

void FloorCaps(unsigned long& ulVertexShaderVersion, unsigned long& ulPixelShaderVersion,
               unsigned long& ulMaxVertexShaderConst);

int PipelineFromCaps(unsigned long ulPixelShaderVersion);

bool AcceptDevicePipeline(int iPipe, const char* pcValue);

int FloorGeneration(int iGeneration);

bool OldTerrainShader(bool bRequested);

bool AcceptShaderPipe(unsigned int uiPipe, unsigned int uiNameHash);

}
