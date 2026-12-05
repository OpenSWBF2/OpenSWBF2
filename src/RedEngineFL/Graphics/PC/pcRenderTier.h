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

enum Renderer
{
    PC_RENDERER_D3D11,
    PC_RENDERER_D3D9
};

const Renderer kePcRendererDefault = PC_RENDERER_D3D11;

void SetRenderer(Renderer eRenderer);

Renderer GetRenderer();

void SetRendererRefused(bool bRefused);

bool TakeRendererRefused();

void SetD3D11Debug(bool bDebug);

bool GetD3D11Debug();

#ifdef OPENSWBF2_TEST
void SetRetailShaders(bool bRetail);

bool RetailShaders();
#endif

}
