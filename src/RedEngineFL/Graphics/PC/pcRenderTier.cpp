#include "pcRenderTier.h"

#include "RedEngineFL/Util/RedLog.h"

namespace RenderTier
{

static bool sWarned[kSourceCount];
static unsigned int sauPipeWarned[256];
static unsigned int suPipeWarned;

const unsigned long kulFloorVertexShader = 0xFFFE0101;
const unsigned long kulFloorPixelShader = 0xFFFF0101;
const unsigned long kulFloorVertexShaderConst = 0x60;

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

void FloorCaps(unsigned long& ulVertexShaderVersion, unsigned long& ulPixelShaderVersion,
               unsigned long& ulMaxVertexShaderConst)
{
    if (ulVertexShaderVersion >= kulFloorVertexShader && ulPixelShaderVersion >= kulFloorPixelShader &&
        ulMaxVertexShaderConst >= kulFloorVertexShaderConst)
    {
        return;
    }
    if (WarnOnce(kSourceCaps))
    {
        LOG(LogRender, Warning,
            "render tier: device caps vs 0x%08lx ps 0x%08lx with %lu vertex shader constants are "
            "below shader model 1.1, using the programmable pipeline",
            ulVertexShaderVersion, ulPixelShaderVersion, ulMaxVertexShaderConst);
    }
    if (ulVertexShaderVersion < kulFloorVertexShader)
    {
        ulVertexShaderVersion = kulFloorVertexShader;
    }
    if (ulPixelShaderVersion < kulFloorPixelShader)
    {
        ulPixelShaderVersion = kulFloorPixelShader;
    }
    if (ulMaxVertexShaderConst < kulFloorVertexShaderConst)
    {
        ulMaxVertexShaderConst = kulFloorVertexShaderConst;
    }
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

bool OldTerrainShader(bool bRequested)
{
    if (bRequested && WarnOnce(kSourceSkyOldTerrain))
    {
        LOG(LogRender, Warning,
            "render tier: sky OldTerrainShader 1 ignored, using the terrain shader");
    }
    return false;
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

}
