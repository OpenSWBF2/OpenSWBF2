#include "pcRedPrimitive.h"

#include "RedEngineFL/Memory/engineAlloc.h"

#include "pcRedIndexBuffer.h"
#include "pcRedVertexBuffer.h"
#include "pcRedVertexFormat.h"

#include "StateManager_DX.h"
#include "pcRedRenderer.h"
#include "RedEngineFL/Util/ext/Globals.h"

// GLOBAL: SWBF2 0x007f5870

PblVector3 CompressedPos::s_vMin;
// GLOBAL: SWBF2 0x007de270
// CompressedPos::s_vScale
PblVector3 CompressedPos::s_vScale(1.0f / 65535.0f, 1.0f / 65535.0f, 1.0f / 65535.0f);
// GLOBAL: SWBF2 0x007de27c
// CompressedPos::s_vScaleInv
PblVector3 CompressedPos::s_vScaleInv(65535.0f, 65535.0f, 65535.0f);

// GLOBAL: SWBF2 0x007f587c
PblVector3 CompressedPosXY::s_vMin;
// GLOBAL: SWBF2 0x007de288
PblVector3 CompressedPosXY::s_vScale = { 1.0f / 65535.0f, 1.0f / 65535.0f, 1.0f / 65535.0f };
// GLOBAL: SWBF2 0x007de294
PblVector3 CompressedPosXY::s_vScaleInv = { 65535.0f, 65535.0f, 65535.0f };

// FUNCTION: SWBF2 0x006ad3e0
pcRedPrimitive::pcRedPrimitive(RedPrimitiveType primType,
                               unsigned int uiPrimCount,
                               unsigned int uiVertexFormat,
                               unsigned int uiNumVertices,
                               unsigned int uiStartVertex,
                               pcRedVertexBuffer* pVertexBuffer,
                               unsigned int uiStartIndex,
                               pcRedIndexBuffer* pIndexBuffer)
{

    m_primType = primType;
    m_primCount = uiPrimCount;
    m_numVertices = uiNumVertices;
    m_startVertex = uiStartVertex;
    m_vertexBuffer = pVertexBuffer;
    m_startIndex = uiStartIndex;
    m_indexBuffer = pIndexBuffer;
    m_numIndices = 0;

    m_vertexFormat = pcRedVertexFormat::Create(uiVertexFormat, uiVertexFormat);

    m_vertexBuffer->AddRef();
    if (m_indexBuffer)
    {
        m_indexBuffer->AddRef();
    }
}

// FUNCTION: SWBF2 0x006ad4b0
pcRedPrimitive::pcRedPrimitive(RedPrimitiveType primType,
                               unsigned int uiVertexFormat,
                               unsigned int uiVertexSize,
                               unsigned int uiNumVertices,
                               unsigned int uiNumIndices,
                               bool bStatic)
{

    m_numVertices = uiNumVertices;
    m_primType = primType;
    m_numIndices = uiNumIndices;

    m_vertexFormat = pcRedVertexFormat::Create(uiVertexFormat, uiVertexFormat);

    m_vertexBuffer = pcRedVertexBuffer::Create(uiNumVertices, uiVertexSize,
                                               bStatic, true);
    m_startVertex = m_vertexBuffer->m_appendPos;

    if (uiNumIndices == 0)
    {
        m_primCount = GetNumD3DPrimitives(primType, uiNumVertices);
        m_indexBuffer = 0;
    }
    else
    {
        m_primCount = GetNumD3DPrimitives(primType, uiNumIndices);
        m_indexBuffer = pcRedIndexBuffer::Create(uiNumIndices, bStatic, true);
        m_startIndex = m_indexBuffer->m_appendPos;
    }
}

// FUNCTION: SWBF2 0x006ad670
pcRedPrimitive::~pcRedPrimitive()
{

    if (PblRef* p = m_vertexBuffer)
    {
        p->Release();
    }
    if (PblRef* p = m_indexBuffer)
    {
        p->Release();
    }
}

// FUNCTION: SWBF2 0x006ad7c0
void* pcRedPrimitive::BeginVertexData()
{
    return m_vertexBuffer->Lock(m_numVertices, m_startVertex);
}

// FUNCTION: SWBF2 0x006ad7d0
pcRedPrimitive* pcRedPrimitive::Create(RedPrimitiveType primType,
                                       unsigned int uiPrimCount,
                                       unsigned int uiVertexFormat,
                                       unsigned int uiNumVertices,
                                       unsigned int uiStartVertex,
                                       pcRedVertexBuffer* pVertexBuffer,
                                       unsigned int uiStartIndex,
                                       pcRedIndexBuffer* pIndexBuffer)
{
    return new pcRedPrimitive(primType, uiPrimCount, uiVertexFormat,
                              uiNumVertices, uiStartVertex, pVertexBuffer,
                              uiStartIndex, pIndexBuffer);
}

// FUNCTION: SWBF2 0x006ad850
pcRedPrimitive* pcRedPrimitive::Create(RedPrimitiveType primType,
                                       unsigned int uiVertexFormat,
                                       unsigned int uiVertexSize,
                                       unsigned int uiNumVertices,
                                       unsigned int uiNumIndices,
                                       bool bStatic)
{
    return new pcRedPrimitive(primType, uiVertexFormat, uiVertexSize,
                              uiNumVertices, uiNumIndices, bStatic);
}

// FUNCTION: SWBF2 0x006ad8d0
void pcRedPrimitive::Draw() const
{
    util::VariableSet<util::SingletonAllocator<util::DefaultStaticAllocator> >& perFrame =
        util::Globals::GetInstance().GetSet("perFrame");

    RedRenderer::pcSetStreamSource(0, m_vertexBuffer);
    if (m_indexBuffer)
    {
        RedRenderer::pcSetIndices(m_indexBuffer);
        dx::StateManager_DX::GetInstance().DrawIndexedPrimitive(m_primType, m_startVertex, 0,
                                                                m_numVertices, m_startIndex,
                                                                m_primCount);
        // GLOBAL: SWBF2 0x007f58c0
        static int& s_numDrawIP = perFrame.GetInt("numDrawIP");
        ++s_numDrawIP;
    }
    else if (m_primCount)
    {
        dx::StateManager_DX::GetInstance().DrawPrimitive(m_primType, m_startVertex, m_primCount);
        // GLOBAL: SWBF2 0x007f58c8
        static int& s_numDrawP = perFrame.GetInt("numDrawP");
        ++s_numDrawP;
    }

    // GLOBAL: SWBF2 0x007f58cc
    static int& s_numVerts = perFrame.GetInt("numVerts");
    s_numVerts += m_numVertices;
    // GLOBAL: SWBF2 0x007f58d0
    static int& s_numPrims = perFrame.GetInt("numPrims");
    s_numPrims += m_primCount;
}

// FUNCTION: SWBF2 0x006adaf0
void pcRedPrimitive::EndVertexData()
{
    m_vertexBuffer->Unlock();
}

// FUNCTION: SWBF2 0x006aea70
unsigned int pcRedPrimitive::GetNumD3DPrimitives(RedPrimitiveType primType,
                                                 unsigned int uiNumVertices)
{
    switch (primType)
    {
    case RED_PT_POINTLIST:
        return uiNumVertices;
    case RED_PT_LINELIST:
        return uiNumVertices / 2;
    case RED_PT_LINESTRIP:
        return uiNumVertices - 1;
    case RED_PT_TRIANGLELIST:
        return uiNumVertices / 3;
    case RED_PT_TRIANGLESTRIP:
    case RED_PT_TRIANGLEFAN:
        return uiNumVertices - 2;
    default:
        return 0;
    }
}

// FUNCTION: SWBF2 0x006ad7b0
unsigned short* pcRedPrimitive::BeginIndexData()
{
    return m_indexBuffer->Lock(m_numIndices, m_startIndex);
}

// FUNCTION: SWBF2 0x006adae0
void pcRedPrimitive::EndIndexData()
{
    m_indexBuffer->Unlock();
}
