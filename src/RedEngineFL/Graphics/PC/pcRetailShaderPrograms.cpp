#ifdef OPENSWBF2_TEST

#include "pcRedPixelShader.h"
#include "pcRedVertexShader.h"

#include "pcRedRenderer.h"
#include "pcShaderChunk.h"

bool pcRedVertexShader::ReadRetail(const unsigned char* pBytes, unsigned int uiSize)
{
    if (!pcShaderChunk::ProgramTokens(pBytes, uiSize, true))
    {
        return false;
    }
    const HRESULT hr =
        RedRenderer::pcGetDevice()->CreateVertexShader((const DWORD*)pBytes, &m_pD3DRetailVertexShader);
    return SUCCEEDED(hr) && m_pD3DRetailVertexShader != 0;
}

bool pcRedPixelShader::ReadRetail(const unsigned char* pBytes, unsigned int uiSize)
{
    if (!pcShaderChunk::ProgramTokens(pBytes, uiSize, false))
    {
        return false;
    }
    const HRESULT hr =
        RedRenderer::pcGetDevice()->CreatePixelShader((const DWORD*)pBytes, &m_pD3DRetailPixelShader);
    return SUCCEEDED(hr) && m_pD3DRetailPixelShader != 0;
}

#endif
