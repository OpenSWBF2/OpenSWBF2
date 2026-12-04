#pragma once

#include <d3d9.h>

#include "pcRenderTier.h"

class pcRedVertexShader
{
public:
#ifdef OPENSWBF2_TEST
    pcRedVertexShader() : m_pD3DVertexShader(0), m_pD3DRetailVertexShader(0) {}
#else
    pcRedVertexShader() : m_pD3DVertexShader(0) {}
#endif

    ~pcRedVertexShader();

    bool Read(const unsigned char* pBytes, unsigned int uiSize);

    IDirect3DVertexShader9* GetBound() const
    {
#ifdef OPENSWBF2_TEST
        if (m_pD3DRetailVertexShader && RenderTier::RetailShaders())
        {
            return m_pD3DRetailVertexShader;
        }
#endif
        return m_pD3DVertexShader;
    }

    IDirect3DVertexShader9* m_pD3DVertexShader;
    unsigned char m_ucClearSets = 0;

#ifdef OPENSWBF2_TEST
    bool ReadRetail(const unsigned char* pBytes, unsigned int uiSize);

    IDirect3DVertexShader9* m_pD3DRetailVertexShader;
#endif
};
