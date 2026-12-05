#include "pcRenderTier.h"

#include "RedEngineFL/Util/RedLog.h"

namespace RenderTier
{

static bool sWarned[kSourceCount];
static unsigned int sauPipeWarned[256];
static unsigned int suPipeWarned;

const unsigned long kulFloorVertexShader = 0xFFFE0300;
const unsigned long kulFloorPixelShader = 0xFFFF0300;
const unsigned long kulHighestVertexShaderConst = 96;
const unsigned long kulFloorVertexShaderConst = kulHighestVertexShaderConst + 1;

bool WarnOnce(Source eSource)
{
    if (sWarned[eSource])
    {
        return false;
    }
    sWarned[eSource] = true;
    return true;
}

void ResetWarnings()
{
    for (int i = 0; i < kSourceCount; ++i)
    {
        sWarned[i] = false;
    }
    suPipeWarned = 0;
}

bool AcceptCaps(unsigned long ulVertexShaderVersion, unsigned long ulPixelShaderVersion,
                unsigned long ulMaxVertexShaderConst)
{
    if (ulVertexShaderVersion >= kulFloorVertexShader && ulPixelShaderVersion >= kulFloorPixelShader &&
        ulMaxVertexShaderConst >= kulFloorVertexShaderConst)
    {
        return true;
    }
    if (WarnOnce(kSourceCaps))
    {
        LOG(LogRender, Error,
            "render tier: device caps vs 0x%08lx ps 0x%08lx with %lu vertex shader constants are "
            "below shader model 3, the renderer cannot start",
            ulVertexShaderVersion, ulPixelShaderVersion, ulMaxVertexShaderConst);
    }
    return false;
}

int PipelineFromCaps(unsigned long ulPixelShaderVersion)
{
    if (ulPixelShaderVersion >= 0xFFFF0200)
    {
        return kPipeProg2;
    }
    return kPipeProg1;
}

bool AcceptDevicePipeline(int iPipe, const char* pcValue)
{
    if (iPipe != kPipeFixed)
    {
        return true;
    }
    if (WarnOnce(kSourceDevicePipeline))
    {
        LOG(LogRender, Warning,
            "render tier: device.def pipeline=%.32s ignored, using the programmable pipeline",
            pcValue ? pcValue : "");
    }
    return false;
}

int FloorGeneration(int iGeneration)
{
    if (iGeneration >= 2)
    {
        return iGeneration;
    }
    if (WarnOnce(kSourceDeviceGeneration))
    {
        LOG(LogRender, Warning, "render tier: device.def generation=%d raised to 2", iGeneration);
    }
    return 2;
}

void WarnOldTerrainShader(bool bRequested)
{
    if (bRequested && WarnOnce(kSourceSkyOldTerrain))
    {
        LOG(LogRender, Warning,
            "render tier: sky OldTerrainShader 1 ignored, using the terrain shader");
    }
}

bool AcceptShaderPipe(unsigned int uiPipe, unsigned int uiNameHash)
{
    if (uiPipe != (unsigned int)kPipeFixed)
    {
        return true;
    }
    for (unsigned int i = 0; i < suPipeWarned; ++i)
    {
        if (sauPipeWarned[i] == uiNameHash)
        {
            return false;
        }
    }
    if (suPipeWarned < sizeof(sauPipeWarned) / sizeof(sauPipeWarned[0]))
    {
        sauPipeWarned[suPipeWarned++] = uiNameHash;
    }
    LOG(LogRender, Warning, "render tier: shader definition 0x%08x declares pipeline 0, refused",
        uiNameHash);
    return false;
}

static FogOrder sFogOrder = kePcFogOrderDefault;

void SetFogOrder(FogOrder eOrder)
{
    sFogOrder = eOrder;
}

FogOrder GetFogOrder()
{
    return sFogOrder;
}

static Renderer sRenderer = kePcRendererDefault;
static bool sbD3D11Debug;
static bool sbRendererRefused;

void SetRendererRefused(bool bRefused)
{
    sbRendererRefused = bRefused;
}

bool TakeRendererRefused()
{
    const bool bRefused = sbRendererRefused;
    sbRendererRefused = false;
    return bRefused;
}

void SetRenderer(Renderer eRenderer)
{
    sRenderer = eRenderer;
}

Renderer GetRenderer()
{
    return sRenderer;
}

void SetD3D11Debug(bool bDebug)
{
    sbD3D11Debug = bDebug;
}

bool GetD3D11Debug()
{
    return sbD3D11Debug;
}

#ifdef OPENSWBF2_TEST
static bool sRetailShaders;

void SetRetailShaders(bool bRetail)
{
    sRetailShaders = bRetail;
}

bool RetailShaders()
{
    return sRetailShaders;
}
#endif

}
