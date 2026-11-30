#include "third_party/doctest/doctest.h"
#include "harness/tags.h"

#include "PebbleFL/Common/PblMatrix.h"
#include "RedEngineFL/Application/pc/pcRedParticle.h"
#include "RedEngineFL/Graphics/RedCamera.h"
#include "RedEngineFL/Graphics/PC/pcRedRenderer.h"

namespace
{

const unsigned short kUnwritten = 0xFFFF;
const int kLaserIndices = 21;
const int kLaserVerts = 9;
const int kQuadIndices = 6;

struct ParticleBufferProbe : public RedParticleRenderer
{
    void Begin(RedBlendMode eBlend)
    {
        m_particleIndex = 0;
        m_blendMode = eBlend;
        m_blurValue = 0.0f;
        m_blurParam = 0.0f;
    }

    void Add(ParticleInfoType eType, const PblVector3& vPos, const RedColor& color, float fSize)
    {
        const PblVector3 vAxis(0.0f, 0.0f, 0.0f);
        REQUIRE(AddParticle(eType, vPos, color, fSize, 0.0f, TexCoords(0, 0, 255, 255), vAxis, vAxis));
    }

    void Fill(void* pVertices, unsigned short* pIndices)
    {
        AddParticleToBuffers(pVertices, pIndices);
    }
};

}

TEST_CASE_NAMED(FParticleBuffersTest1, "Unit::ParticleBuffers::a faded laser end writes every index it reserved", "[EngineFilter]")
{
    RedCamera kCamera;
    kCamera.SetMatrix(gMatrixIdentity);
    RedCamera* pSaved = RedRenderer::m_camera;
    RedRenderer::m_camera = &kCamera;

    static ParticleBufferProbe sProbe;
    sProbe.Begin(BLEND_NORMAL);
    const RedColor kOpaque(255, 255, 255, 255);
    const RedColor kFaded(255, 255, 255, 0);
    sProbe.Add(PIT_LASER_START, PblVector3(5.0f, 0.0f, 10.0f), kOpaque, 0.1f);
    sProbe.Add(PIT_LASER_END, PblVector3(5.0f, 0.0f, 20.0f), kFaded, 0.1f);
    sProbe.Add(PIT_PARTICLE, PblVector3(0.0f, 0.0f, 30.0f), kOpaque, 1.0f);

    unsigned char acVertices[4096] = {};
    unsigned short auIndices[kLaserIndices + kQuadIndices + 8];
    for (size_t i = 0; i < sizeof(auIndices) / sizeof(auIndices[0]); ++i)
    {
        auIndices[i] = kUnwritten;
    }
    sProbe.Fill(acVertices, auIndices);
    RedRenderer::m_camera = pSaved;

    for (int i = 0; i < kLaserIndices; ++i)
    {
        CAPTURE(i);
        CHECK(auIndices[i] != kUnwritten);
        CHECK(auIndices[i] < kLaserVerts);
    }
    const unsigned short auQuad[kQuadIndices] = {kLaserVerts + 1, kLaserVerts, kLaserVerts + 2,
                                                 kLaserVerts + 1, kLaserVerts + 2, kLaserVerts + 3};
    for (int i = 0; i < kQuadIndices; ++i)
    {
        CAPTURE(i);
        CHECK(auIndices[kLaserIndices + i] == auQuad[i]);
    }
    CHECK(auIndices[kLaserIndices + kQuadIndices] == kUnwritten);
}
