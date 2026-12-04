#pragma once

#include <d3d9.h>

#include "pcRenderTier.h"
#include "pcShaderVariant.h"

class pcRedPixelShader
{
public:
#ifdef OPENSWBF2_TEST
    pcRedPixelShader() : m_pD3DPixelShader(0), m_pD3DRetailPixelShader(0) {}
#else
    pcRedPixelShader() : m_pD3DPixelShader(0) {}
#endif

    ~pcRedPixelShader();

    bool Read(const unsigned char* pBytes, unsigned int uiSize);

    IDirect3DPixelShader9* GetBound() const
    {
#ifdef OPENSWBF2_TEST
        if (m_pD3DRetailPixelShader && RenderTier::RetailShaders())
        {
            return m_pD3DRetailPixelShader;
        }
#endif
        return m_pD3DPixelShader;
    }

    IDirect3DPixelShader9* m_pD3DPixelShader;

    struct VariantT
    {
        IDirect3DPixelShader9* pShader;
        unsigned int uiSignature;
    };

    bool CreateVariants(const unsigned char* const* apBytes, const unsigned int* auiSizes, unsigned int uiCount);

    IDirect3DPixelShader9* Variant(unsigned int uiVariant) const
    {
        return m_pVariants ? m_pVariants[uiVariant].pShader : m_pD3DPixelShader;
    }

    const unsigned int* Signatures() const
    {
        return m_pVariants ? &m_pVariants[0].uiSignature : &m_uiSignature;
    }

    unsigned int SignatureStride() const
    {
        return m_pVariants ? (unsigned int)sizeof(VariantT) : (unsigned int)sizeof(unsigned int);
    }

    VariantT* m_pVariants = 0;
    unsigned int m_uiSignature = 0;
    unsigned int m_uiNumVariants = 0;
    unsigned char m_aucHash[8] = {};
    mutable unsigned char m_ucWarnedStages = 0;

#ifdef OPENSWBF2_TEST
    bool ReadRetail(const unsigned char* pBytes, unsigned int uiSize);

    IDirect3DPixelShader9* m_pD3DRetailPixelShader;
#endif
};
