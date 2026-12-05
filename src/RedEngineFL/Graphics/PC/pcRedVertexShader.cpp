#include "pcRedVertexShader.h"

#include "pcRedRenderer.h"
#include "RedEngineFL/Util/ext/Globals.h"

// FUNCTION: SWBF2 0x006fe5d0
bool pcRedVertexShader::Read(const unsigned char* pBytes, unsigned int uiSize)
{
    HRESULT hr = E_FAIL;
    if (uiSize)
    {
        hr = RedGetBackend().CreateVertexShader((const DWORD*)pBytes, &m_pD3DVertexShader);

        // GLOBAL: SWBF2 0x009c9240
        static util::VariableSet<util::SingletonAllocator<util::DefaultStaticAllocator> >& s_load =
            util::Globals::GetInstance().GetSet("load");
        // GLOBAL: SWBF2 0x009c9248
        static int& s_iVertexShaders = s_load.GetInt("VertexShaders");
        ++s_iVertexShaders;
    }
    return SUCCEEDED(hr) && m_pD3DVertexShader != 0;
}

// FUNCTION: SWBF2 0x006fe5c0
pcRedVertexShader::~pcRedVertexShader()
{
    if (m_pD3DVertexShader)
    {
        RedGetBackend().Release(m_pD3DVertexShader);
    }
#ifdef OPENSWBF2_TEST
    if (m_pD3DRetailVertexShader)
    {
        RedGetBackend().Release(m_pD3DRetailVertexShader);
    }
#endif
}
