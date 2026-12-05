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

bool AcceptCaps(unsigned long ulVertexShaderVersion, unsigned long ulPixelShaderVersion,
                unsigned long ulMaxVertexShaderConst);

int PipelineFromCaps(unsigned long ulPixelShaderVersion);

bool AcceptDevicePipeline(int iPipe, const char* pcValue);

int FloorGeneration(int iGeneration);

void WarnOldTerrainShader(bool bRequested);

bool AcceptShaderPipe(unsigned int uiPipe, unsigned int uiNameHash);

enum FogOrder
{
    PC_FOG_THEN_CLAMP,
    PC_CLAMP_THEN_FOG
};

const FogOrder kePcFogOrderDefault = PC_FOG_THEN_CLAMP;

void SetFogOrder(FogOrder eOrder);

FogOrder GetFogOrder();

#ifdef OPENSWBF2_TEST
void SetRetailShaders(bool bRetail);

bool RetailShaders();
#endif

}
