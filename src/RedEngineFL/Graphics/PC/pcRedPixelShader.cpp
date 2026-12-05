#include "pcRedPixelShader.h"

#include "pcRedRenderer.h"
#include "RedEngineFL/Util/ext/Globals.h"

// FUNCTION: SWBF2 0x006fe6e0
bool pcRedPixelShader::Read(const unsigned char* pBytes, unsigned int uiSize)
{
    const HRESULT hr = RedGetBackend().CreatePixelShader((const DWORD*)pBytes, &m_pD3DPixelShader);

    // GLOBAL: SWBF2 0x009c9258
    static util::VariableSet<util::SingletonAllocator<util::DefaultStaticAllocator> >& s_load =
        util::Globals::GetInstance().GetSet("load");
    // GLOBAL: SWBF2 0x009c9260
    static int& s_iPixelShaders = s_load.GetInt("PixelShaders");
    ++s_iPixelShaders;
    if (SUCCEEDED(hr) && m_pD3DPixelShader != 0)
    {
        m_uiSignature = pcShaderVariant::ReadSamplerTypes(pBytes, uiSize);
        m_uiNumVariants = 1;
    }
    return SUCCEEDED(hr) && m_pD3DPixelShader != 0;
}

// FUNCTION: SWBF2 0x006fe6d0
pcRedPixelShader::~pcRedPixelShader()
{
    for (unsigned int i = 1; m_pVariants && i < m_uiNumVariants; ++i)
    {
        RedGetBackend().Release(m_pVariants[i].pShader);
    }
    delete[] m_pVariants;
    if (m_pD3DPixelShader)
    {
        RedGetBackend().Release(m_pD3DPixelShader);
    }
#ifdef OPENSWBF2_TEST
    if (m_pD3DRetailPixelShader)
    {
        RedGetBackend().Release(m_pD3DRetailPixelShader);
    }
#endif
}

bool pcRedPixelShader::CreateVariants(const unsigned char* const* apBytes, const unsigned int* auiSizes,
                                      unsigned int uiCount)
{
    if (m_uiNumVariants != 1 || m_pVariants || uiCount < 2 || uiCount > pcShaderVariant::MAX_VARIANTS)
    {
        return false;
    }
    m_pVariants = new VariantT[uiCount];
    if (!m_pVariants)
    {
        return false;
    }
    m_pVariants[0].pShader = m_pD3DPixelShader;
    m_pVariants[0].uiSignature = m_uiSignature;
    for (unsigned int i = 1; i < uiCount; ++i)
    {
        RedGpuPixelShader* pShader = 0;
        const HRESULT hr = RedGetBackend().CreatePixelShader((const DWORD*)apBytes[i], &pShader);
        if (FAILED(hr) || pShader == 0)
        {
            return false;
        }
        m_pVariants[i].pShader = pShader;
        m_pVariants[i].uiSignature = pcShaderVariant::ReadSamplerTypes(apBytes[i], auiSizes[i]);
        ++m_uiNumVariants;
    }
    return true;
}
