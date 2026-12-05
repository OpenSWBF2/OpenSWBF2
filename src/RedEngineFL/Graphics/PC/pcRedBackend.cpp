#include "pcRedBackend.h"

#include "pcRedBackendD3D11.h"
#include "pcRedBackendD3D9.h"
#include "pcRedBackendNull.h"
#include "pcRenderTier.h"
#include "RedEngineFL/Util/RedLog.h"

static RedBackend* spBackend;

static RedBackend& RequestedBackend()
{
    if (RenderTier::GetRenderer() == RenderTier::PC_RENDERER_D3D9)
    {
        return RedGetBackendD3D9();
    }
    return RedGetBackendD3D11();
}

void RedSelectBackend(bool bNull)
{
    if (RenderTier::TakeRendererRefused())
    {
        LOG(LogCore, Warning, "-renderer needs d3d11 or d3d9, ignored");
    }
    if (bNull)
    {
        spBackend = &RedGetBackendNull();
    }
    else
    {
        spBackend = &RequestedBackend();
    }
}

RedBackend& RedGetBackend()
{
    if (!spBackend)
    {
        return RequestedBackend();
    }
    return *spBackend;
}
