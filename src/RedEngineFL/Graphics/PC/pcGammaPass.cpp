#include "RedEngineFL/Graphics/PC/pcGammaPass.h"
#include "RedEngineFL/Graphics/PC/pcRedBackendD3D11.h"
#include "RedEngineFL/Graphics/PC/pcRedRenderer.h"
#include "RedEngineFL/Graphics/PC/pcDisplayLogic.h"
#include "RedEngineFL/Util/RedLog.h"
#include "Battlefront2/Source/pcCrash.h"

extern const DWORD kGammaPassPS[] =
{
    0xffff0200, 0x002cfffe, 0x42415443, 0x0000001c, 0x0000007b, 0xffff0200, 0x00000002, 0x0000001c,
    0x00000100, 0x00000074, 0x00000044, 0x00010003, 0x00060001, 0x0000004c, 0x00000000, 0x0000005c,
    0x00000003, 0x00020001, 0x00000064, 0x00000000, 0x74754c73, 0xababab00, 0x000c0004, 0x00010001,
    0x00000001, 0x00000000, 0x65635373, 0xab00656e, 0x000c0004, 0x00010001, 0x00000001, 0x00000000,
    0x325f7370, 0x4d00305f, 0x6f726369, 0x74666f73, 0x29522820, 0x534c4820, 0x6853204c, 0x72656461,
    0x6d6f4320, 0x656c6970, 0x2e392072, 0x392e3932, 0x332e3235, 0x00313131, 0x05000051, 0xa00f0000,
    0x3f7f0000, 0x3b000000, 0x3f000000, 0x00000000, 0x0200001f, 0x80000000, 0xb0030000, 0x0200001f,
    0x90000000, 0xa00f0800, 0x0200001f, 0x90000000, 0xa00f0801, 0x03000042, 0x800f0000, 0xb0e40000,
    0xa0e40800, 0x04000004, 0x80070001, 0x80e40000, 0xa0000000, 0xa0550000, 0x02000001, 0x80080001,
    0xa0aa0000, 0x02000001, 0x80010002, 0x80000001, 0x02000001, 0x80020002, 0x80ff0001, 0x02000001,
    0x80010001, 0x80550001, 0x02000001, 0x80020001, 0x80ff0001, 0x02000001, 0x80010003, 0x80aa0001,
    0x02000001, 0x80020003, 0x80ff0001, 0x03000042, 0x800f0002, 0x80e40002, 0xa0e40801, 0x03000042,
    0x800f0003, 0x80e40003, 0xa0e40801, 0x03000042, 0x800f0001, 0x80e40001, 0xa0e40801, 0x02000001,
    0x80010000, 0x80000002, 0x02000001, 0x80040000, 0x80aa0003, 0x02000001, 0x80020000, 0x80550001,
    0x02000001, 0x800f0800, 0x80e40000, 0x0000ffff
};

static D3DGAMMARAMP sRamp;
static unsigned char sLut[3][256];
static bool sbIdentity = true;
static bool sbLutDirty;
static DisplayLogic::GammaPath sePath = DisplayLogic::kGammaUndecided;
#ifdef OPENSWBF2_TEST
static const char* spcTestReason = "";
#endif
static bool sbRegistered;
static bool sbEnsuring;
static bool sbFallbackWarned;
static unsigned int suiDrawFailures;
static const unsigned int kDrawFailLimit = 3;
static RedGpuPixelShader* sPixelShader;
static RedGpuTexture* sLutTexture;
static RedGpuTexture* sCopyTexture;
static RedGpuSurface* sCopySurface;

static void __cdecl GammaReset(ResetFlagsT eFlags);
static HRESULT DrawQuad();

static bool EnsureInner(HRESULT& hr)
{
    if (!sPixelShader)
    {
        RedGpuPixelShader* pShader = 0;
        hr = RedGetBackend().CreatePixelShader(kGammaPassPS, &pShader);
        if (FAILED(hr) || !pShader)
        {
            if (SUCCEEDED(hr))
            {
                hr = E_FAIL;
            }
            return false;
        }
        sPixelShader = pShader;
    }
    if (!sLutTexture)
    {
        RedGpuTexture* pLut = 0;
        hr = RedGetBackend().CreateTexture(256, 1, 1, 0, RED_FMT_A8R8G8B8, RED_POOL_MANAGED, &pLut);
        if (FAILED(hr) || !pLut)
        {
            if (SUCCEEDED(hr))
            {
                hr = E_FAIL;
            }
            return false;
        }
        sLutTexture = pLut;
        sbLutDirty = true;
    }
    if (sCopyTexture)
    {
        hr = D3D_OK;
        return true;
    }
    const D3DPRESENT_PARAMETERS& pp = RedRenderer::pcGetPresentParameters();
    const RedGpuCaps& caps = RedRenderer::pcGetDeviceCaps();
    if (!DisplayLogic::SizeFitsCaps(pp.BackBufferWidth, pp.BackBufferHeight, caps.MaxTextureWidth,
                                    caps.MaxTextureHeight))
    {
        hr = D3DERR_INVALIDCALL;
        return false;
    }
    RedGpuTexture* pCopy = 0;
    hr = RedGetBackend().CreateTexture(pp.BackBufferWidth, pp.BackBufferHeight, 1, RED_USAGE_RENDERTARGET,
                                       RED_FMT_A8R8G8B8, RED_POOL_DEFAULT, &pCopy);
    if (FAILED(hr) || !pCopy)
    {
        if (SUCCEEDED(hr))
        {
            hr = E_FAIL;
        }
        return false;
    }
    sCopyTexture = pCopy;
    RedGpuSurface* pSurface = 0;
    hr = RedGetBackend().GetSurfaceLevel(sCopyTexture, 0, &pSurface);
    if (FAILED(hr) || !pSurface)
    {
        if (SUCCEEDED(hr))
        {
            hr = E_FAIL;
        }
        return false;
    }
    sCopySurface = pSurface;
    hr = RedGetBackend().CreateSaveState();
    if (FAILED(hr))
    {
        return false;
    }
    return true;
}

static bool Ensure(HRESULT& hr)
{
    if (!RedGetBackend().HasDevice())
    {
        hr = E_FAIL;
        return false;
    }
    if (!sbRegistered)
    {
        RedRenderer::pcRegisterResetFunction(&GammaReset);
        sbRegistered = true;
    }
    sbEnsuring = true;
    bool bOk = EnsureInner(hr);
    sbEnsuring = false;
    if (!bOk)
    {
        GammaPass::ReleaseDefault();
    }
    return bOk;
}

static void WriteLut()
{
    if (!sLutTexture)
    {
        return;
    }
    RedGpuLockedRect lr;
    if (FAILED(RedGetBackend().LockRect(sLutTexture, 0, &lr, 0)) || !lr.pBits)
    {
        return;
    }
    DWORD* pTexels = (DWORD*)lr.pBits;
    for (unsigned int i = 0; i < 256; ++i)
    {
        pTexels[i] = 0xFF000000 | (DWORD)sLut[0][i] << 16 | (DWORD)sLut[1][i] << 8 |
                     (DWORD)sLut[2][i];
    }
    if (SUCCEEDED(RedGetBackend().UnlockRect(sLutTexture, 0)))
    {
        sbLutDirty = false;
    }
}

static void Fallback(HRESULT hr, const char* pcReason)
{
    GammaPass::Shutdown();
    if (&RedGetBackend() == &RedGetBackendD3D11())
    {
        if (!sbFallbackWarned)
        {
            LOG(LogRender, Warning, "Gamma unavailable on Direct3D 11 reason=%s hr=0x%08X", pcReason,
                (unsigned int)hr);
            sbFallbackWarned = true;
        }
        sePath = DisplayLogic::kGammaRamp;
        return;
    }
    if (sePath == DisplayLogic::kGammaPass && !sbFallbackWarned)
    {
        LOG(LogRender, Warning, "Gamma fallback to ramp reason=%s hr=0x%08X", pcReason,
            (unsigned int)hr);
        PCCRASH_TEST_ONLY(pcCrash::NoteScenario(pcCrash::kScenarioGammaFallback, (unsigned int)hr, 0, 0, 0, 0, 0, 0,
                                                pcReason));
        sbFallbackWarned = true;
    }
    if (sePath == DisplayLogic::kGammaUndecided)
    {
        LOG(LogRender, Inform, "Gamma path=ramp reason=%s hr=0x%08X", pcReason,
            (unsigned int)hr);
        PCCRASH_TEST_ONLY(pcCrash::NoteScenario(pcCrash::kScenarioGammaPath, 0, (unsigned int)hr, 0, 0, 0, 0, 0,
                                                pcReason));
    }
#ifdef OPENSWBF2_TEST
    spcTestReason = pcReason;
#endif
    sePath = DisplayLogic::kGammaRamp;
    if (dx::StateManager_DX::HasInstance())
    {
        dx::StateManager_DX::GetInstance().DirectSetGammaRamp(0, 0, &sRamp);
    }
}

static void Activate(bool bInReset)
{
    if (sbIdentity || (RedRenderer::m_bResourcesReleased && !bInReset) ||
        !RedGetBackend().HasDevice())
    {
        return;
    }
    if (!sCopyTexture)
    {
        if (!bInReset && RedGetBackend().TestCooperativeLevel() != D3D_OK)
        {
            return;
        }
        HRESULT hr = D3D_OK;
        if (!Ensure(hr))
        {
            Fallback(hr, "createfail");
            return;
        }
    }
    if (sePath == DisplayLogic::kGammaUndecided)
    {
        sePath = DisplayLogic::kGammaPass;
        LOG(LogRender, Inform, "Gamma path=pass");
        PCCRASH_TEST_ONLY(pcCrash::NoteScenario(pcCrash::kScenarioGammaPath, 1));
    }
    WriteLut();
}

static void __cdecl GammaReset(ResetFlagsT eFlags)
{
    if (eFlags & RESETFLAGS_FREE_RESOURCES)
    {
        GammaPass::ReleaseDefault();
    }
    if ((eFlags & RESETFLAGS_CREATE_RESOURCES) && sePath != DisplayLogic::kGammaRamp)
    {
        Activate(true);
    }
}

void GammaPass::Route(const D3DGAMMARAMP& ramp, bool bNoRender, bool bTestKind, bool bProg2)
{
    sRamp = ramp;
    DisplayLogic::RampToLut(sRamp.red, sLut[0]);
    DisplayLogic::RampToLut(sRamp.green, sLut[1]);
    DisplayLogic::RampToLut(sRamp.blue, sLut[2]);
    sbIdentity = DisplayLogic::LutIsIdentity(sLut[0]) && DisplayLogic::LutIsIdentity(sLut[1]) &&
                 DisplayLogic::LutIsIdentity(sLut[2]);
    sbLutDirty = true;
    if (sePath == DisplayLogic::kGammaUndecided)
    {
        DisplayLogic::GammaReason eReason = DisplayLogic::GammaPathFor(bNoRender, bTestKind, bProg2);
        if (eReason == DisplayLogic::kGammaReasonNoProg2)
        {
            LOG(LogRender, Inform, "Gamma path=ramp reason=noprog2");
#ifdef OPENSWBF2_TEST
            spcTestReason = "noprog2";
            pcCrash::NoteScenario(pcCrash::kScenarioGammaPath, 0, 0, 0, 0, 0, 0, 0, "noprog2");
#endif
            sePath = DisplayLogic::kGammaRamp;
        }
        else if (eReason == DisplayLogic::kGammaReasonNoRender)
        {
            LOG(LogRender, Inform, "Gamma path=ramp reason=norender");
#ifdef OPENSWBF2_TEST
            spcTestReason = "norender";
            pcCrash::NoteScenario(pcCrash::kScenarioGammaPath, 0, 0, 0, 0, 0, 0, 0, "norender");
#endif
            sePath = DisplayLogic::kGammaRamp;
        }
    }
    if (sePath == DisplayLogic::kGammaRamp)
    {
        if (dx::StateManager_DX::HasInstance())
        {
            dx::StateManager_DX::GetInstance().DirectSetGammaRamp(0, 0, &sRamp);
        }
        return;
    }
    Activate(false);
}

void GammaPass::Draw()
{
    if (sePath == DisplayLogic::kGammaUndecided)
    {
        Activate(false);
    }
    if (sePath != DisplayLogic::kGammaPass)
    {
        return;
    }
    if (sbLutDirty && sLutTexture)
    {
        WriteLut();
    }
    if (!DisplayLogic::GammaPassRuns(sePath, sbIdentity, RedRenderer::m_bResourcesReleased,
                                     sCopyTexture != 0))
    {
        return;
    }
    if (RedRenderer::m_curRenderTarget != 0 || !RedRenderer::m_pBackBufferSurface)
    {
        return;
    }
    if (!RedGetBackend().HasDevice() || !RedGetBackend().HasSaveState() || !sCopySurface || !sPixelShader ||
        !sLutTexture)
    {
        return;
    }
    RedGetBackend().SaveState();
    HRESULT hr =
        dx::StateManager_DX::GetInstance().StretchRect(RedRenderer::m_pBackBufferSurface, 0,
                                                       sCopySurface, 0, D3DTEXF_NONE);
    if (SUCCEEDED(hr))
    {
        hr = RedGetBackend().BeginScene();
    }
    if (SUCCEEDED(hr))
    {
        hr = DrawQuad();
    }
    RedGetBackend().RestoreState();
    if (SUCCEEDED(hr))
    {
        suiDrawFailures = 0;
        return;
    }
    if (RedGetBackend().TestCooperativeLevel() != D3D_OK)
    {
        return;
    }
    if (++suiDrawFailures >= kDrawFailLimit)
    {
        Fallback(hr, "drawfail");
    }
}

static HRESULT DrawQuad()
{
    dx::StateManager_DX& rSM = dx::StateManager_DX::GetInstance();
    rSM.DirectSetRenderState(D3DRS_ZENABLE, FALSE);
    rSM.DirectSetRenderState(D3DRS_ZWRITEENABLE, FALSE);
    rSM.DirectSetRenderState(D3DRS_ALPHABLENDENABLE, FALSE);
    rSM.DirectSetRenderState(D3DRS_ALPHATESTENABLE, FALSE);
    rSM.DirectSetRenderState(D3DRS_STENCILENABLE, FALSE);
    rSM.DirectSetRenderState(D3DRS_FOGENABLE, FALSE);
    rSM.DirectSetRenderState(D3DRS_SCISSORTESTENABLE, FALSE);
    rSM.DirectSetRenderState(D3DRS_SRGBWRITEENABLE, FALSE);
    rSM.DirectSetRenderState(D3DRS_CULLMODE, D3DCULL_NONE);
    rSM.DirectSetRenderState(D3DRS_CLIPPLANEENABLE, 0);
    rSM.DirectSetRenderState(D3DRS_COLORWRITEENABLE, 0xF);
    rSM.DirectSetRenderState(D3DRS_FILLMODE, D3DFILL_SOLID);
    for (DWORD dwStage = 0; dwStage < 2; ++dwStage)
    {
        rSM.DirectSetSamplerState(dwStage, D3DSAMP_MINFILTER, D3DTEXF_POINT);
        rSM.DirectSetSamplerState(dwStage, D3DSAMP_MAGFILTER, D3DTEXF_POINT);
        rSM.DirectSetSamplerState(dwStage, D3DSAMP_MIPFILTER, D3DTEXF_NONE);
        rSM.DirectSetSamplerState(dwStage, D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP);
        rSM.DirectSetSamplerState(dwStage, D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP);
        rSM.DirectSetSamplerState(dwStage, D3DSAMP_SRGBTEXTURE, 0);
    }
    rSM.DirectSetTexture(0, sCopyTexture);
    rSM.DirectSetTexture(1, sLutTexture);
    rSM.DirectSetTextureStageState(0, D3DTSS_TEXCOORDINDEX, 0);
    rSM.DirectSetTextureStageState(0, D3DTSS_TEXTURETRANSFORMFLAGS, D3DTTFF_DISABLE);
    rSM.DirectSetVertexShader(0);
    rSM.DirectSetPixelShader(sPixelShader);
    rSM.DirectSetFVF(D3DFVF_XYZRHW | D3DFVF_TEX1);
    const D3DPRESENT_PARAMETERS& pp = RedRenderer::pcGetPresentParameters();
    D3DVIEWPORT9 vp = {0, 0, pp.BackBufferWidth, pp.BackBufferHeight, 0.0f, 1.0f};
    rSM.SetViewport(&vp);
    const float fW = (float)pp.BackBufferWidth - RedRenderer::pcHalfPixel();
    const float fH = (float)pp.BackBufferHeight - RedRenderer::pcHalfPixel();
    const float afVerts[4][6] = {
        {-RedRenderer::pcHalfPixel(), -RedRenderer::pcHalfPixel(), 0.0f, 1.0f, 0.0f, 0.0f},
        {fW, -RedRenderer::pcHalfPixel(), 0.0f, 1.0f, 1.0f, 0.0f},
        {-RedRenderer::pcHalfPixel(), fH, 0.0f, 1.0f, 0.0f, 1.0f},
        {fW, fH, 0.0f, 1.0f, 1.0f, 1.0f}};
    const HRESULT hr = RedGetBackend().DrawPrimitiveUP(RED_PT_TRIANGLESTRIP, 2, afVerts, 24);
    const HRESULT hrEnd = RedGetBackend().EndScene();
    return FAILED(hr) ? hr : hrEnd;
}

void GammaPass::ReleaseDefault()
{
    RedGetBackend().ReleaseSaveState();
    if (sCopySurface)
    {
        RedGetBackend().Release(sCopySurface);
        sCopySurface = 0;
    }
    if (sCopyTexture)
    {
        RedGetBackend().Release(sCopyTexture);
        sCopyTexture = 0;
    }
}

void GammaPass::Shutdown()
{
    ReleaseDefault();
    if (sLutTexture)
    {
        RedGetBackend().Release(sLutTexture);
        sLutTexture = 0;
    }
    if (sPixelShader)
    {
        RedGetBackend().Release(sPixelShader);
        sPixelShader = 0;
    }
}

bool GammaPass::IsEnsuring()
{
    return sbEnsuring;
}

RedGpuTexture* GammaPass::GetCompositeLut()
{
    return sePath == DisplayLogic::kGammaPass && !sbIdentity ? sLutTexture : 0;
}

#ifdef OPENSWBF2_TEST
const char* GammaPass::TestPathName()
{
    return sePath == DisplayLogic::kGammaPass ? "pass" : (sePath == DisplayLogic::kGammaRamp ? "ramp" : "undecided");
}

const char* GammaPass::TestReason()
{
    return spcTestReason;
}
#endif
