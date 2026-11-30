#include "RedEngineFL/Application/Renderable.h"
#include "RedEngineFL/Application/pc/pcRenderStateHelpers.h"
#include "RedEngineFL/Graphics/RedCamera.h"
#include "RedEngineFL/Graphics/PC/pcRedPrimitive.h"
#include "RedEngineFL/Graphics/PC/pcRedRenderer.h"

RedCamera* RedRenderer::m_camera;

const RedCamera* RedRenderer::GetCamera()
{
    return (const RedCamera*)RedRenderer::m_camera;
}

void __cdecl RedRenderer::pcRenderPrimitive(pcRedPrimitive*, pcRedShader*, const PblMatrix&, const RedColor&, unsigned int,
                                            const PblMatrix*, unsigned int, RedShadingState*)
{
}

RedTexture* RedRenderer::pcGetBuffer(pcBufferT)
{
    return 0;
}

pcRedPrimitive* pcRedPrimitive::Create(D3DPRIMITIVETYPE, unsigned int, unsigned int, unsigned int, unsigned int, bool)
{
    return 0;
}

void* pcRedPrimitive::BeginVertexData()
{
    return 0;
}

void pcRedPrimitive::EndVertexData()
{
}

unsigned short* pcRedPrimitive::BeginIndexData()
{
    return 0;
}

void pcRedPrimitive::EndIndexData()
{
}

namespace FLRenderer
{

void AddRenderable(Renderable*, RENDERABLE_PHASE, int)
{
}

bool IsRenderableActive(const Renderable*, RENDERABLE_PHASE)
{
    return false;
}

void RemoveRenderable(Renderable*)
{
}

}

pvs::DynDisplayable::DynDisplayable()
{
}

pvs::DynDisplayable::~DynDisplayable()
{
}

void pvs::DynDisplayable::SetSector(pvs::Sector*)
{
}

void pvs::DynDisplayable::Update(pvs::Manager&)
{
}

pvs::BaseCamera::~BaseCamera()
{
}

void pvs::BaseCamera::GetAABound(geo::Box&) const
{
}

void pvs::BaseCamera::GetSphereBound(geo::Sphere&) const
{
}
