#include "pcRedRenderer.h"
#include "PebbleFL/Common/PblCrtTrig.h"
#include "RedEngineFL/Memory/engineAlloc.h"
#include "RedEngineFL/Application/pc/pcRenderHelpers.h"
#include "PebbleFL/Common/PblMatrix.h"
#include "PebbleFL/Common/PblPlane.h"
#include "PebbleFL/pc/pcD3dxMath.h"
#include "pcRedDeviceEnumerator.h"
#include "pcRedShader.h"
#include "RedEngineFL/Graphics/RedLight.h"
#include "pcRedPrimitive.h"
#include "pcRedVertexFormat.h"
#include "RedEngineFL/Graphics/RedShadingState.h"
#include "RedEngineFL/Graphics/RedCamera.h"
#include <stdlib.h>
#include <string.h>
#include "RedEngineFL/Util/RedWarning.h"
#include "RedEngineFL/Util/RedLog.h"
#include "PebbleFL/Common/PblHashTable.h"
#include "RedEngineFL/Memory/RedMemoryPool.h"
#include "StateManager_DX.h"
#include "pcRedAutoSettings.h"
#include "pcRedIndexBuffer.h"
#include "pcRedTexture.h"
#include "pcRedVertexBuffer.h"
#include "pcRedPoolMath.h"
#include "pcDisplaySettings.h"
#include "pcDisplayLogic.h"
#include "pcRenderTier.h"
#include "RedEngineFL/Application/pc/pcWindow.h"
#include "RedEngineFL/Application/pc/pcFrameLimiter.h"

#include "RedEngineFL/Graphics/RedLight.h"

#include "RedEngineFL/Graphics/RedDirectionalLight.h"

#include "RedEngineFL/Graphics/RedOmniLight.h"
#include "PebbleFL/Common/PblChunk.h"
#include "RedEngineFL/Interface/RedInterfaceScreen.h"
#include "PebbleFL/Common/PblMath.h"
#include <math.h>
#include "RedEngineFL/Util/ext/Globals.h"
#include "Battlefront2/Source/LoadUtil.h"
#include "Battlefront2/Source/pcCrash.h"
#include "Battlefront2/Platform/Pc/pcProgress.h"
#include "RedEngineFL/Graphics/PC/pcGammaPass.h"
#include "Battlefront2/Source/ColorControl.h"

void PumpWaitingMessages();

extern bool g_bNoRender;
extern HWND hGlobalWnd;

unsigned int gAdapter = 0;

#include "RedEngineFL/Graphics/RedSpotLight.h"
#include "pcRedPixelShader.h"
#include "pcRedVertexShader.h"

// GLOBAL: SWBF2 0x00772760
// __xmm@000000003f8000003f8000003f800000
// GLOBAL: SWBF2 0x007727a0
// __xmm@3f0000003f0000003f0000003f000000

class pcRedVertexShaderConstants
{
public:

    void Reset()
    {
        memset(m_Registers, 0, sizeof(m_Registers));
        m_iMinConstantSet = 0x60;
        m_iMaxConstantSet = 0;
    }

    pcRedVertexShaderConstantRegister* GetRegisters(int creg0, int numregs)
    {
        int iLast = creg0 + numregs - 1;
        if (m_iMinConstantSet > creg0)
        {
            m_iMinConstantSet = creg0;
        }
        if (m_iMaxConstantSet < iLast)
        {
            m_iMaxConstantSet = iLast;
        }
        return m_Registers;
    }

    pcRedVertexShaderConstantRegister* GetRegisterArray(int iFirst, int iCount)
    {
        const int iLast = iFirst + iCount - 1;
        if (m_iMinConstantSet > iFirst)
        {
            m_iMinConstantSet = iFirst;
        }
        if (m_iMaxConstantSet < iLast)
        {
            m_iMaxConstantSet = iLast;
        }
        return m_Registers;
    }

    void Update();

    pcRedVertexShaderConstantRegister m_Registers[96];
    int m_iMinConstantSet;
    int m_iMaxConstantSet;
};

enum ResetKind
{
    kResetKindNone = 0,
    kResetKindRecover,
    kResetKindFatal,
    kResetKindInitLost,
    kResetKindFlap,
    kResetKindLaterInit,
    kResetKindApplyMode,
    kResetKindApplyModeSmall,
    kResetKindApplyFail,
    kResetKindApplyPresentFail,
    kResetKindApplyAdapter,
    kResetKindApplyTargetFail,
    kResetKindGammaPass,
    kResetKindGammaFallback,
    kResetKindGammaDrawFail,
    kResetKindGammaLost,
    kResetKindShellStretch,
    kResetKindMenuApplyFail
};

struct ResetScript
{
    bool bInit;
    ResetKind eKind;
    unsigned int uiFrames;
    unsigned int uiLost;
    unsigned int uiPolls;
    unsigned int uiInits;
    DWORD dwSkewMs;
    bool bArmed;
    bool bDone;
    unsigned int uiBaseW;
    unsigned int uiBaseH;
    bool bBaseWindowed;
    bool bApplyDone;
    bool bPresentFailPending;
    bool bPresentFailed;
    bool bTargetsPending;
    unsigned int uiGammaFrames;
    bool bGammaLevelsSet;
    unsigned int uiGammaLostPolls;
};

struct TrackedTarget
{
    FakeD3DTexture* pTexture;
    unsigned int uiW;
    unsigned int uiH;
};

static ResetScript gResetScript;
static TrackedTarget gTrackedTargets[256];
static FakeD3DSurface gTrackedBackStore;
static FakeD3DSurface gTrackedDepthStore;
static FakeD3DSurface* gTrackedBack;
static FakeD3DSurface* gTrackedDepth;
static TrackedTarget gGammaTargets[16];
static unsigned int gGammaAlive;
static unsigned int gGammaW;
static unsigned int gGammaH;
static unsigned int gGammaDraws;
static unsigned int gGammaRampNonId;
static unsigned int gGammaRampId;
static bool gGammaPending;
static bool gGammaDrawPending;

static ResetScript& GetResetScript()
{
    if (!gResetScript.bInit)
    {
        gResetScript.bInit = true;
        const char* pcKind = g_bNoRender ? pcCrash::GetCrashTest() : 0;
        if (pcKind && strcmp(pcKind, "resetrecover") == 0)
        {
            gResetScript.eKind = kResetKindRecover;
        }
        else if (pcKind && strcmp(pcKind, "resetfatal") == 0)
        {
            gResetScript.eKind = kResetKindFatal;
        }
        else if (pcKind && strcmp(pcKind, "resetinitlost") == 0)
        {
            gResetScript.eKind = kResetKindInitLost;
        }
        else if (pcKind && strcmp(pcKind, "resetflap") == 0)
        {
            gResetScript.eKind = kResetKindFlap;
        }
        else if (pcKind && strcmp(pcKind, "resetlaterinit") == 0)
        {
            gResetScript.eKind = kResetKindLaterInit;
        }
        else if (pcKind && strcmp(pcKind, "applymode") == 0)
        {
            gResetScript.eKind = kResetKindApplyMode;
        }
        else if (pcKind && strcmp(pcKind, "applymodesmall") == 0)
        {
            gResetScript.eKind = kResetKindApplyModeSmall;
        }
        else if (pcKind && strcmp(pcKind, "applyfail") == 0)
        {
            gResetScript.eKind = kResetKindApplyFail;
        }
        else if (pcKind && strcmp(pcKind, "applypresentfail") == 0)
        {
            gResetScript.eKind = kResetKindApplyPresentFail;
        }
        else if (pcKind && strcmp(pcKind, "applyadapter") == 0)
        {
            gResetScript.eKind = kResetKindApplyAdapter;
        }
        else if (pcKind && strcmp(pcKind, "applytargetfail") == 0)
        {
            gResetScript.eKind = kResetKindApplyTargetFail;
        }
        else if (pcKind && strcmp(pcKind, "gammapass") == 0)
        {
            gResetScript.eKind = kResetKindGammaPass;
        }
        else if (pcKind && strcmp(pcKind, "gammafallback") == 0)
        {
            gResetScript.eKind = kResetKindGammaFallback;
        }
        else if (pcKind && strcmp(pcKind, "gammadrawfail") == 0)
        {
            gResetScript.eKind = kResetKindGammaDrawFail;
        }
        else if (pcKind && strcmp(pcKind, "gammalost") == 0)
        {
            gResetScript.eKind = kResetKindGammaLost;
        }
        else if (pcKind && strcmp(pcKind, "shellstretch") == 0)
        {
            gResetScript.eKind = kResetKindShellStretch;
        }
        else if (pcKind && strcmp(pcKind, "menuapplyfail") == 0)
        {
            gResetScript.eKind = kResetKindMenuApplyFail;
        }
    }
    return gResetScript;
}

static bool IsApplyKind(ResetKind eKind)
{
    return eKind == kResetKindApplyMode || eKind == kResetKindApplyModeSmall ||
           eKind == kResetKindApplyFail ||
           eKind == kResetKindApplyPresentFail || eKind == kResetKindApplyAdapter ||
           eKind == kResetKindApplyTargetFail || eKind == kResetKindGammaPass;
}

static bool IsGammaKind(ResetKind eKind)
{
    return eKind == kResetKindGammaPass || eKind == kResetKindGammaFallback ||
           eKind == kResetKindGammaDrawFail || eKind == kResetKindGammaLost;
}

static bool IsTargetTrackKind(ResetKind eKind)
{
    return eKind == kResetKindApplyMode || eKind == kResetKindApplyModeSmall;
}

static bool gTrackedTargetsFull;

static void TrackTarget(FakeD3DTexture* pTexture, unsigned int uiW, unsigned int uiH)
{
    for (unsigned int i = 0; i < sizeof(gTrackedTargets) / sizeof(gTrackedTargets[0]); ++i)
    {
        if (!gTrackedTargets[i].pTexture)
        {
            gTrackedTargets[i].pTexture = pTexture;
            gTrackedTargets[i].uiW = uiW;
            gTrackedTargets[i].uiH = uiH;
            return;
        }
    }
    if (!gTrackedTargetsFull)
    {
        gTrackedTargetsFull = true;
        LOG(LogRender, Error, "Apply targets tracking full at %u entries",
            (unsigned int)(sizeof(gTrackedTargets) / sizeof(gTrackedTargets[0])));
    }
}

static void UntrackTarget(FakeD3DTexture* pTexture)
{
    for (unsigned int i = 0; i < sizeof(gTrackedTargets) / sizeof(gTrackedTargets[0]); ++i)
    {
        if (gTrackedTargets[i].pTexture == pTexture)
        {
            gTrackedTargets[i].pTexture = 0;
            return;
        }
    }
}

static TrackedTarget gFixedTargets[256];
static unsigned int gFixedTargetCount;

static bool IsBufferTexture(const FakeD3DTexture* pTexture)
{
    for (unsigned int b = 0; b < 3; ++b)
    {
        const RedTexture* pBuffer = RedRenderer::m_buffers[b];
        if (pBuffer && pBuffer->m_pTexture &&
            (const IDirect3DBaseTexture9*)pTexture == pBuffer->m_pTexture)
        {
            return true;
        }
    }
    return false;
}

static void SnapshotFixedTargets(const ResetScript& s)
{
    const DisplayLogic::BufferSet kBase = DisplayLogic::BufferSizes(
        s.uiBaseW, s.uiBaseH, RedRenderer::m_deviceCaps.MaxTextureWidth,
        RedRenderer::m_deviceCaps.MaxTextureHeight, RedRenderer::m_renderCaps.nonpow2textures != 0);
    const DisplayLogic::BufferSize& rSky = kBase.akBuf[PC_BUFFER_SKY];
    gFixedTargetCount = 0;
    for (unsigned int i = 0; i < sizeof(gTrackedTargets) / sizeof(gTrackedTargets[0]); ++i)
    {
        const TrackedTarget& t = gTrackedTargets[i];
        if (!t.pTexture || IsBufferTexture(t.pTexture) || (t.uiW == rSky.uiW && t.uiH == rSky.uiH))
        {
            continue;
        }
        gFixedTargets[gFixedTargetCount++] = t;
    }
}

static unsigned int FixedTargetsAt(unsigned int uiW, unsigned int uiH)
{
    unsigned int uiCount = 0;
    for (unsigned int i = 0; i < gFixedTargetCount; ++i)
    {
        if (gFixedTargets[i].uiW == uiW && gFixedTargets[i].uiH == uiH)
        {
            ++uiCount;
        }
    }
    return uiCount;
}

static void LogApplyTargets(const ResetScript& s)
{
    const DisplayLogic::BufferSet kNew = DisplayLogic::BufferSizes(
        RedRenderer::m_d3dpp.BackBufferWidth, RedRenderer::m_d3dpp.BackBufferHeight,
        RedRenderer::m_deviceCaps.MaxTextureWidth, RedRenderer::m_deviceCaps.MaxTextureHeight,
        RedRenderer::m_renderCaps.nonpow2textures != 0);
    const DisplayLogic::BufferSet kBase = DisplayLogic::BufferSizes(
        s.uiBaseW, s.uiBaseH, RedRenderer::m_deviceCaps.MaxTextureWidth,
        RedRenderer::m_deviceCaps.MaxTextureHeight, RedRenderer::m_renderCaps.nonpow2textures != 0);
    unsigned int uiMoved = 0;
    unsigned int uiBuffers = 0;
    unsigned int b;
    for (b = 0; b < 3; ++b)
    {
        const DisplayLogic::BufferSize& rNew = kNew.akBuf[b];
        const DisplayLogic::BufferSize& rOld = kBase.akBuf[b];
        if (rNew.uiW != rOld.uiW || rNew.uiH != rOld.uiH)
        {
            ++uiMoved;
        }
        const RedTexture* pBuffer = RedRenderer::m_buffers[b];
        if (!pBuffer || !pBuffer->m_pTexture)
        {
            continue;
        }
        for (unsigned int i = 0; i < sizeof(gTrackedTargets) / sizeof(gTrackedTargets[0]); ++i)
        {
            const TrackedTarget& t = gTrackedTargets[i];
            if (t.pTexture && (IDirect3DBaseTexture9*)t.pTexture == pBuffer->m_pTexture &&
                t.uiW == rNew.uiW && t.uiH == rNew.uiH)
            {
                ++uiBuffers;
                break;
            }
        }
    }
    unsigned int uiAlive = 0;
    unsigned int uiFresh = 0;
    unsigned int uiStale = 0;
    char acSizes[512];
    unsigned int uiLen = 0;
    acSizes[0] = '\0';
    for (unsigned int i = 0; i < sizeof(gTrackedTargets) / sizeof(gTrackedTargets[0]); ++i)
    {
        const TrackedTarget& t = gTrackedTargets[i];
        if (!t.pTexture)
        {
            continue;
        }
        ++uiAlive;
        bool bInNew = false;
        for (b = 0; b < 3; ++b)
        {
            bInNew = bInNew || (t.uiW == kNew.akBuf[b].uiW && t.uiH == kNew.akBuf[b].uiH);
        }
        if (bInNew)
        {
            ++uiFresh;
        }
        if (uiLen + 24 < sizeof(acSizes))
        {
            uiLen += sprintf(acSizes + uiLen, "%s%ux%u", uiLen ? "," : "", t.uiW, t.uiH);
        }
    }
    for (b = 0; b < 3; ++b)
    {
        const DisplayLogic::BufferSize& rOld = kBase.akBuf[b];
        bool bSeen = false;
        bool bInNew = false;
        for (unsigned int c = 0; c < b; ++c)
        {
            bSeen = bSeen || (kBase.akBuf[c].uiW == rOld.uiW && kBase.akBuf[c].uiH == rOld.uiH);
        }
        for (unsigned int c = 0; c < 3; ++c)
        {
            bInNew = bInNew || (kNew.akBuf[c].uiW == rOld.uiW && kNew.akBuf[c].uiH == rOld.uiH);
        }
        if (bSeen || bInNew)
        {
            continue;
        }
        unsigned int uiAt = 0;
        for (unsigned int i = 0; i < sizeof(gTrackedTargets) / sizeof(gTrackedTargets[0]); ++i)
        {
            const TrackedTarget& t = gTrackedTargets[i];
            if (t.pTexture && t.uiW == rOld.uiW && t.uiH == rOld.uiH)
            {
                ++uiAt;
            }
        }
        const unsigned int uiFixed = FixedTargetsAt(rOld.uiW, rOld.uiH);
        if (uiAt > uiFixed)
        {
            uiStale += uiAt - uiFixed;
        }
    }
    LOG(LogRender, Inform,
        "Apply targets alive=%u fresh=%u stale=%u buffers=%u/3 moved=%u sizes=%s",
        uiAlive, uiFresh, uiStale, uiBuffers, uiMoved, acSizes);
    PCCRASH_TEST_ONLY(pcCrash::NoteScenario(pcCrash::kScenarioApplyTargets, uiAlive, uiFresh, uiStale, uiBuffers,
                                            uiMoved));
}

static void TrackGammaTarget(FakeD3DTexture* pTexture, unsigned int uiW, unsigned int uiH)
{
    gGammaW = uiW;
    gGammaH = uiH;
    gGammaDraws = 0;
    gGammaPending = true;
    gGammaDrawPending = true;
    for (unsigned int i = 0; i < sizeof(gGammaTargets) / sizeof(gGammaTargets[0]); ++i)
    {
        if (!gGammaTargets[i].pTexture)
        {
            gGammaTargets[i].pTexture = pTexture;
            gGammaTargets[i].uiW = uiW;
            gGammaTargets[i].uiH = uiH;
            ++gGammaAlive;
            return;
        }
    }
    check(!"gamma target slots full");
}

static void UntrackGammaTarget(FakeD3DTexture* pTexture)
{
    for (unsigned int i = 0; i < sizeof(gGammaTargets) / sizeof(gGammaTargets[0]); ++i)
    {
        if (gGammaTargets[i].pTexture == pTexture)
        {
            gGammaTargets[i].pTexture = 0;
            --gGammaAlive;
            gGammaPending = true;
            return;
        }
    }
}

static void GammaScriptFrame(ResetScript& s)
{
    ++s.uiGammaFrames;
    if (!s.bGammaLevelsSet && s.uiGammaFrames >= 10 && ColorControl::s_pInstance)
    {
        s.bGammaLevelsSet = true;
        if (s.eKind == kResetKindGammaLost)
        {
            s.uiGammaLostPolls = 20;
        }
        ColorControl::s_pInstance->SetLevel(COLORCONTROL_GAMMA_CONTRAST, 0.8f);
        ColorControl::s_pInstance->SetLevel(COLORCONTROL_GAMMA_BRIGHTNESS, 0.8f);
        ColorControl::s_pInstance->Update(0.0f);
    }
    if (s.eKind == kResetKindGammaPass && s.uiGammaFrames >= 60 && s.bApplyDone && !s.bArmed)
    {
        s.bArmed = true;
        SetFocus(0);
    }
}

static void ResetScriptFrame()
{
    ResetScript& s = GetResetScript();
    if (IsGammaKind(s.eKind))
    {
        GammaScriptFrame(s);
    }
    if (s.eKind == kResetKindShellStretch && !s.bArmed && ++s.uiFrames >= 60)
    {
        s.bArmed = true;
        SetFocus(0);
    }
    if ((s.eKind == kResetKindRecover || s.eKind == kResetKindFatal || s.eKind == kResetKindFlap) &&
        !s.bDone)
    {
        if (++s.uiFrames >= 30 && !s.bArmed)
        {
            s.bArmed = true;
            SetFocus(0);
            if (s.eKind == kResetKindFatal)
            {
                RedRenderer::m_d3dpp.BackBufferWidth += 16;
            }
        }
    }
    if (IsApplyKind(s.eKind) && !s.bApplyDone && ++s.uiFrames >= 30)
    {
        s.bApplyDone = true;
        s.uiBaseW = RedRenderer::m_d3dpp.BackBufferWidth;
        s.uiBaseH = RedRenderer::m_d3dpp.BackBufferHeight;
        s.bBaseWindowed = RedRenderer::m_d3dpp.Windowed != FALSE;
        SnapshotFixedTargets(s);
        if (s.eKind == kResetKindApplyAdapter)
        {
            RedRenderer::pcRequestAdapter(1);
            RedRenderer::pcRequestAdapter(0);
            return;
        }
        unsigned int uiW = 1280;
        unsigned int uiH = 720;
        if (s.uiBaseW == uiW && s.uiBaseH == uiH)
        {
            uiW = 1024;
            uiH = 768;
        }
        if (s.eKind == kResetKindApplyModeSmall)
        {
            uiW = DisplayLogic::kMinW;
            uiH = DisplayLogic::kMinH;
        }
        const DisplayLogic::DisplayMode eMode =
            s.bBaseWindowed ? DisplayLogic::kModeFullscreen : DisplayLogic::kModeWindowed;
        RedRenderer::pcApplyDisplayMode(uiW, uiH, eMode, uiW, uiH, true, D3DMULTISAMPLE_NONE, 0);
    }
}

static void ResetScriptInit()
{
    ResetScript& s = GetResetScript();
    if (s.eKind == kResetKindLaterInit && ++s.uiInits == 2)
    {
        s.bArmed = true;
    }
}

static DWORD ResetClock()
{
    const ResetScript& s = GetResetScript();
    if (s.eKind != kResetKindNone)
    {
        return s.dwSkewMs;
    }
    return GetTickCount();
}

static IDirect3DSurface9* AcquireTracked(FakeD3DSurface*& pSurface, FakeD3DSurface& store)
{
    if (!pSurface)
    {
        pSurface = &store;
        pSurface->bTracked = true;
    }
    pSurface->AddRef();
    return pSurface;
}

extern bool g_bNoWait;
extern float g_fFixedRate;

static void FakePresentWait()
{
    if (!g_bNoWait)
    {
        if (g_fFixedRate > 0.0f)
        {
            Sleep((int)(1000.0f / g_fFixedRate));
        }
        else
        {
            Sleep(16);
        }
    }
}

static unsigned int gShellChainAlive;
static D3DTEXTUREFILTERTYPE gShellLastFilter = D3DTEXF_NONE;

static const char* FilterName(D3DTEXTUREFILTERTYPE eFilter)
{
    if (eFilter == D3DTEXF_LINEAR)
    {
        return "linear";
    }
    if (eFilter == D3DTEXF_NONE)
    {
        return "none";
    }
    return "other";
}

class FakeD3DSwapChain : public IDirect3DSwapChain9
{
public:
    FakeD3DSwapChain(unsigned int uiW, unsigned int uiH)
        : refCount(1), w(uiW), h(uiH), presents(0)
    {
        ++gShellChainAlive;
    }

    ~FakeD3DSwapChain()
    {
        --gShellChainAlive;
    }

    STDMETHOD(QueryInterface)(REFIID, void**)
    {
        return D3DERR_INVALIDCALL;
    }

    STDMETHOD_(ULONG, AddRef)()
    {
        return (ULONG)++refCount;
    }

    STDMETHOD_(ULONG, Release)()
    {
        const int iLeft = --refCount;
        if (iLeft <= 0)
        {
            delete this;
            return 0;
        }
        return (ULONG)iLeft;
    }

    STDMETHOD(Present)(CONST RECT*, CONST RECT*, HWND, CONST RGNDATA*, DWORD)
    {
        FakePresentWait();
        if (++presents == 30)
        {
            LOG(LogRender, Inform, "Shell stretch fake chain=%ux%u presents=%u filter=%s",
                w, h, presents, FilterName(gShellLastFilter));
            PCCRASH_TEST_ONLY(pcCrash::NoteScenario(pcCrash::kScenarioShellStretchFake, presents, 0, 0, 0, 0, 0, 0,
                                                    FilterName(gShellLastFilter)));
        }
        return D3D_OK;
    }

    STDMETHOD(GetFrontBufferData)(IDirect3DSurface9*)
    {
        return D3DERR_INVALIDCALL;
    }

    STDMETHOD(GetBackBuffer)(UINT, D3DBACKBUFFER_TYPE, IDirect3DSurface9** ppBackBuffer)
    {
        if (!ppBackBuffer)
        {
            return D3DERR_INVALIDCALL;
        }
        *ppBackBuffer = new FakeD3DSurface;
        return D3D_OK;
    }

    STDMETHOD(GetRasterStatus)(D3DRASTER_STATUS*)
    {
        return D3DERR_INVALIDCALL;
    }

    STDMETHOD(GetDisplayMode)(D3DDISPLAYMODE*)
    {
        return D3DERR_INVALIDCALL;
    }

    STDMETHOD(GetDevice)(IDirect3DDevice9**)
    {
        return D3DERR_INVALIDCALL;
    }

    STDMETHOD(GetPresentParameters)(D3DPRESENT_PARAMETERS*)
    {
        return D3DERR_INVALIDCALL;
    }

    int refCount;
    unsigned int w;
    unsigned int h;
    unsigned int presents;
};

// FUNCTION: SWBF2 0x006b01e0
STDMETHODIMP_(ULONG) FakeD3D::AddRef()
{
    return 0;
}

// FUNCTION: SWBF2 0x006b05b0
STDMETHODIMP FakeD3D::CheckDepthStencilMatch(UINT, D3DDEVTYPE, D3DFORMAT,
                                             D3DFORMAT, D3DFORMAT)
{
    return 0;
}

// FUNCTION: SWBF2 0x006b05c0
STDMETHODIMP FakeD3D::CheckDeviceFormat(UINT, D3DDEVTYPE, D3DFORMAT, DWORD,
                                        D3DRESOURCETYPE, D3DFORMAT)
{
    return 0;
}

// FUNCTION: SWBF2 0x006b05d0
STDMETHODIMP FakeD3D::CheckDeviceFormatConversion(UINT, D3DDEVTYPE, D3DFORMAT,
                                                  D3DFORMAT)
{
    return 0;
}

// FUNCTION: SWBF2 0x006b05e0
STDMETHODIMP FakeD3D::CheckDeviceMultiSampleType(UINT, D3DDEVTYPE, D3DFORMAT,
                                                 BOOL, D3DMULTISAMPLE_TYPE,
                                                 DWORD*)
{
    return 0;
}

// FUNCTION: SWBF2 0x006b05f0
STDMETHODIMP FakeD3D::CheckDeviceType(UINT, D3DDEVTYPE, D3DFORMAT, D3DFORMAT,
                                      BOOL)
{
    return 0;
}

// FUNCTION: SWBF2 0x006b09d0
STDMETHODIMP FakeD3D::CreateDevice(UINT, D3DDEVTYPE, HWND, DWORD,
                                   D3DPRESENT_PARAMETERS*, IDirect3DDevice9**)
{
    return 0;
}

// FUNCTION: SWBF2 0x006b0d20
STDMETHODIMP FakeD3D::EnumAdapterModes(UINT, D3DFORMAT, UINT,
                                       D3DDISPLAYMODE* pMode)
{
    pMode->Width = 640;
    pMode->Height = 512;
    pMode->RefreshRate = 0;
    pMode->Format = D3DFMT_A8R8G8B8;
    return 0;
}

// FUNCTION: SWBF2 0x006b1060
STDMETHODIMP_(UINT) FakeD3D::GetAdapterCount()
{
    return 1;
}

// FUNCTION: SWBF2 0x006b1070
STDMETHODIMP FakeD3D::GetAdapterDisplayMode(UINT, D3DDISPLAYMODE*)
{
    return 0;
}

// FUNCTION: SWBF2 0x006b1080
STDMETHODIMP FakeD3D::GetAdapterIdentifier(UINT, DWORD,
                                           D3DADAPTER_IDENTIFIER9*)
{
    return 0;
}

// FUNCTION: SWBF2 0x006b1090
STDMETHODIMP_(UINT) FakeD3D::GetAdapterModeCount(UINT, D3DFORMAT)
{
    return 1;
}

// FUNCTION: SWBF2 0x006b10a0
STDMETHODIMP_(HMONITOR) FakeD3D::GetAdapterMonitor(UINT)
{
    return 0;
}

// FUNCTION: SWBF2 0x006b12c0
STDMETHODIMP FakeD3D::GetDeviceCaps(UINT, D3DDEVTYPE, D3DCAPS9*)
{
    return 0;
}

// FUNCTION: SWBF2 0x006b28e0
STDMETHODIMP FakeD3D::QueryInterface(REFIID, void**)
{
    return 0;
}

// FUNCTION: SWBF2 0x006b2d00
STDMETHODIMP FakeD3D::RegisterSoftwareDevice(void*)
{
    return 0;
}

// FUNCTION: SWBF2 0x006b2d10
STDMETHODIMP_(ULONG) FakeD3D::Release()
{
    return 0;
}

// FUNCTION: SWBF2 0x006b01c0
STDMETHODIMP FakeD3DCubeTexture::AddDirtyRect(D3DCUBEMAP_FACES, CONST RECT*)
{
    return 0;
}

// FUNCTION: SWBF2 0x006b01f0
STDMETHODIMP_(ULONG) FakeD3DCubeTexture::AddRef()
{
    ++refCount;
    return 0;
}

// FUNCTION: SWBF2 0x006b0fd0
STDMETHODIMP FakeD3DCubeTexture::FreePrivateData(REFGUID)
{
    return 0;
}

// FUNCTION: SWBF2 0x006b1030
STDMETHODIMP_(void) FakeD3DCubeTexture::GenerateMipSubLevels()
{
}

// FUNCTION: SWBF2 0x006b10b0
STDMETHODIMP_(D3DTEXTUREFILTERTYPE) FakeD3DCubeTexture::GetAutoGenFilterType()
{
    return D3DTEXF_LINEAR;
}

// FUNCTION: SWBF2 0x006b1180
STDMETHODIMP FakeD3DCubeTexture::GetCubeMapSurface(D3DCUBEMAP_FACES, UINT,
                                                   IDirect3DSurface9**)
{
    return 0;
}

// FUNCTION: SWBF2 0x006b1250
STDMETHODIMP FakeD3DCubeTexture::GetDevice(IDirect3DDevice9**)
{
    return 0;
}

// FUNCTION: SWBF2 0x006b13f0
STDMETHODIMP_(DWORD) FakeD3DCubeTexture::GetLOD()
{
    return 0;
}

// FUNCTION: SWBF2 0x006b1420
STDMETHODIMP_(DWORD) FakeD3DCubeTexture::GetLevelCount()
{
    return 0;
}

// FUNCTION: SWBF2 0x006b1450
STDMETHODIMP FakeD3DCubeTexture::GetLevelDesc(UINT, D3DSURFACE_DESC*)
{
    return 0;
}

// FUNCTION: SWBF2 0x006b1620
STDMETHODIMP_(DWORD) FakeD3DCubeTexture::GetPriority()
{
    return 0;
}

// FUNCTION: SWBF2 0x006b1680
STDMETHODIMP FakeD3DCubeTexture::GetPrivateData(REFGUID, void*, DWORD*)
{
    return 0;
}

// FUNCTION: SWBF2 0x006b1970
PblTimeBase* RedRenderer::GetTimeBase()
{
    return m_pTimeBase;
}

// FUNCTION: SWBF2 0x006b1990
STDMETHODIMP_(D3DRESOURCETYPE) FakeD3DCubeTexture::GetType()
{
    return D3DRTYPE_CUBETEXTURE;
}

// FUNCTION: SWBF2 0x006b2670
STDMETHODIMP FakeD3DCubeTexture::LockRect(D3DCUBEMAP_FACES, UINT,
                                          D3DLOCKED_RECT* pLockedRect,
                                          CONST RECT*, DWORD)
{
    if (lockCount++ == 0)
    {
        bits = new unsigned char[levels
                                              * length
                                              * length * 4];
    }
    pLockedRect->pBits = bits;
    pLockedRect->Pitch = length * 4;
    return 0;
}

// FUNCTION: SWBF2 0x006b2760
STDMETHODIMP_(void) FakeD3DCubeTexture::PreLoad()
{
}

// FUNCTION: SWBF2 0x006b28f0
STDMETHODIMP FakeD3DCubeTexture::QueryInterface(REFIID, void**)
{
    return 0;
}

// FUNCTION: SWBF2 0x006b2d20
STDMETHODIMP_(ULONG) FakeD3DCubeTexture::Release()
{
    if (--refCount == 0)
    {
        delete this;
    }
    return 0;
}

// FUNCTION: SWBF2 0x006b33f0
STDMETHODIMP FakeD3DCubeTexture::SetAutoGenFilterType(D3DTEXTUREFILTERTYPE)
{
    return 0;
}

// FUNCTION: SWBF2 0x006b36f0
STDMETHODIMP_(DWORD) FakeD3DCubeTexture::SetLOD(DWORD)
{
    return 0;
}

// FUNCTION: SWBF2 0x006b3af0
STDMETHODIMP_(DWORD) FakeD3DCubeTexture::SetPriority(DWORD)
{
    return 0;
}

// FUNCTION: SWBF2 0x006b3b50
STDMETHODIMP FakeD3DCubeTexture::SetPrivateData(REFGUID, CONST void*, DWORD,
                                                DWORD)
{
    return 0;
}

// FUNCTION: SWBF2 0x006b4390
STDMETHODIMP FakeD3DCubeTexture::UnlockRect(D3DCUBEMAP_FACES, UINT)
{
    if (--lockCount == 0)
    {
        delete[] bits;
        bits = 0;
    }
    return 0;
}

// FUNCTION: SWBF2 0x006b0200
STDMETHODIMP_(ULONG) FakeD3DDevice::AddRef()
{
    ++refCount;
    return 0;
}

// FUNCTION: SWBF2 0x006b0550
STDMETHODIMP FakeD3DDevice::BeginScene()
{
    return 0;
}

// FUNCTION: SWBF2 0x006b05a0
STDMETHODIMP FakeD3DDevice::BeginStateBlock()
{
    return 0;
}

// FUNCTION: SWBF2 0x006b0930
STDMETHODIMP FakeD3DDevice::Clear(DWORD, CONST D3DRECT*, DWORD, D3DCOLOR,
                                  float, DWORD)
{
    return 0;
}

// FUNCTION: SWBF2 0x006b0940
STDMETHODIMP FakeD3DDevice::ColorFill(IDirect3DSurface9*, CONST RECT*,
                                      D3DCOLOR)
{
    return 0;
}

// FUNCTION: SWBF2 0x006b0950
STDMETHODIMP FakeD3DDevice::CreateAdditionalSwapChain(
    D3DPRESENT_PARAMETERS* pPresentationParameters, IDirect3DSwapChain9** ppSwapChain)
{
    if (!pPresentationParameters || !ppSwapChain)
    {
        return D3DERR_INVALIDCALL;
    }
    *ppSwapChain = new FakeD3DSwapChain(pPresentationParameters->BackBufferWidth,
                                        pPresentationParameters->BackBufferHeight);
    return 0;
}

// FUNCTION: SWBF2 0x006b0960
STDMETHODIMP FakeD3DDevice::CreateCubeTexture(
    UINT EdgeLength, UINT Levels, DWORD, D3DFORMAT, D3DPOOL,
    IDirect3DCubeTexture9** ppCubeTexture, HANDLE*)
{
    *ppCubeTexture = new FakeD3DCubeTexture(EdgeLength, Levels);
    return 0;
}

// FUNCTION: SWBF2 0x006b09c0
STDMETHODIMP FakeD3DDevice::CreateDepthStencilSurface(
    UINT, UINT, D3DFORMAT, D3DMULTISAMPLE_TYPE, DWORD, BOOL,
    IDirect3DSurface9**, HANDLE*)
{
    return 0;
}

// FUNCTION: SWBF2 0x006b0a20
STDMETHODIMP FakeD3DDevice::CreateIndexBuffer(
    UINT Length, DWORD, D3DFORMAT, D3DPOOL,
    IDirect3DIndexBuffer9** ppIndexBuffer, HANDLE*)
{
    *ppIndexBuffer = new FakeD3DIndexBuffer(Length);
    return 0;
}

// FUNCTION: SWBF2 0x006b0a70
STDMETHODIMP FakeD3DDevice::CreateOffscreenPlainSurface(
    UINT, UINT, D3DFORMAT, D3DPOOL, IDirect3DSurface9**, HANDLE*)
{
    return 0;
}

// FUNCTION: SWBF2 0x006b0a80
STDMETHODIMP FakeD3DDevice::CreatePixelShader(CONST DWORD*,
                                              IDirect3DPixelShader9** ppShader)
{
    if (IsGammaKind(GetResetScript().eKind))
    {
        *ppShader = new FakeD3DPixelShader();
    }
    return 0;
}

// FUNCTION: SWBF2 0x006b0a90
STDMETHODIMP FakeD3DDevice::CreateQuery(D3DQUERYTYPE, IDirect3DQuery9**)
{
    return 0;
}

// FUNCTION: SWBF2 0x006b0aa0
STDMETHODIMP FakeD3DDevice::CreateRenderTarget(
    UINT, UINT, D3DFORMAT, D3DMULTISAMPLE_TYPE, DWORD, BOOL,
    IDirect3DSurface9**, HANDLE*)
{
    return 0;
}

// FUNCTION: SWBF2 0x006b0ab0
STDMETHODIMP FakeD3DDevice::CreateStateBlock(D3DSTATEBLOCKTYPE,
                                             IDirect3DStateBlock9** ppSB)
{
    if (IsGammaKind(GetResetScript().eKind))
    {
        gGammaPending = true;
        *ppSB = new FakeD3DStateBlock();
    }
    return 0;
}

// FUNCTION: SWBF2 0x006b0ac0
STDMETHODIMP FakeD3DDevice::CreateTexture(UINT Width, UINT Height, UINT,
                                          DWORD Usage, D3DFORMAT Format, D3DPOOL Pool,
                                          IDirect3DTexture9** ppTexture,
                                          HANDLE*)
{
    const ResetScript& s = GetResetScript();
    if (s.eKind == kResetKindApplyTargetFail && s.bApplyDone && (Usage & D3DUSAGE_RENDERTARGET) &&
        Pool == D3DPOOL_DEFAULT && Width * Height > s.uiBaseW * s.uiBaseH)
    {
        *ppTexture = 0;
        return D3DERR_OUTOFVIDEOMEMORY;
    }
    const bool bGammaTarget =
        GammaPass::IsEnsuring() && (Usage & D3DUSAGE_RENDERTARGET) && Pool == D3DPOOL_DEFAULT;
    if (bGammaTarget && (s.eKind == kResetKindGammaFallback || s.uiGammaLostPolls > 0))
    {
        *ppTexture = 0;
        return D3DERR_OUTOFVIDEOMEMORY;
    }
    FakeD3DTexture* pTexture = new FakeD3DTexture(Width, Height, Format, Usage, Pool);
    if (IsTargetTrackKind(s.eKind) && (Usage & D3DUSAGE_RENDERTARGET) &&
        Pool == D3DPOOL_DEFAULT)
    {
        TrackTarget(pTexture, Width, Height);
    }
    if (bGammaTarget)
    {
        TrackGammaTarget(pTexture, Width, Height);
    }
    *ppTexture = pTexture;
    return 0;
}

// FUNCTION: SWBF2 0x006b0b20
STDMETHODIMP FakeD3DDevice::CreateVertexBuffer(
    UINT Length, DWORD, DWORD, D3DPOOL,
    IDirect3DVertexBuffer9** ppVertexBuffer, HANDLE*)
{
    *ppVertexBuffer = new FakeD3DVertexBuffer(Length);
    return 0;
}

// FUNCTION: SWBF2 0x006b0b70
STDMETHODIMP FakeD3DDevice::CreateVertexDeclaration(
    CONST D3DVERTEXELEMENT9*, IDirect3DVertexDeclaration9** ppDecl)
{
    *ppDecl = new FakeD3DVertexDeclaration;
    return 0;
}

// FUNCTION: SWBF2 0x006b0bb0
STDMETHODIMP FakeD3DDevice::CreateVertexShader(CONST DWORD*,
                                               IDirect3DVertexShader9**)
{
    return 0;
}

// FUNCTION: SWBF2 0x006b0bc0
STDMETHODIMP FakeD3DDevice::CreateVolumeTexture(
    UINT Width, UINT Height, UINT Depth, UINT Levels, DWORD, D3DFORMAT Format,
    D3DPOOL, IDirect3DVolumeTexture9** ppVolumeTexture, HANDLE*)
{
    *ppVolumeTexture =
        new FakeD3DVolumeTexture(Width, Height, Depth, Levels, Format);
    return 0;
}

// FUNCTION: SWBF2 0x006b0c30
STDMETHODIMP FakeD3DDevice::DeletePatch(UINT)
{
    return 0;
}

// FUNCTION: SWBF2 0x006b0c40
STDMETHODIMP FakeD3DDevice::DrawIndexedPrimitive(D3DPRIMITIVETYPE, INT, UINT,
                                                 UINT, UINT, UINT)
{
    return 0;
}

// FUNCTION: SWBF2 0x006b0c50
STDMETHODIMP FakeD3DDevice::DrawIndexedPrimitiveUP(
    D3DPRIMITIVETYPE, UINT, UINT, UINT, CONST void*, D3DFORMAT, CONST void*,
    UINT)
{
    return 0;
}

// FUNCTION: SWBF2 0x006b0c60
STDMETHODIMP FakeD3DDevice::DrawPrimitive(D3DPRIMITIVETYPE, UINT, UINT)
{
    return 0;
}

// FUNCTION: SWBF2 0x006b0c70
STDMETHODIMP FakeD3DDevice::DrawPrimitiveUP(D3DPRIMITIVETYPE, UINT,
                                            CONST void*, UINT)
{
    ++gGammaDraws;
    if (gGammaDrawPending)
    {
        gGammaDrawPending = false;
        gGammaPending = true;
    }
    return 0;
}

// FUNCTION: SWBF2 0x006b0c80
STDMETHODIMP FakeD3DDevice::DrawRectPatch(UINT, CONST float*,
                                          CONST D3DRECTPATCH_INFO*)
{
    return 0;
}

// FUNCTION: SWBF2 0x006b0c90
STDMETHODIMP FakeD3DDevice::DrawTriPatch(UINT, CONST float*,
                                         CONST D3DTRIPATCH_INFO*)
{
    return 0;
}

// FUNCTION: SWBF2 0x006b0ce0
STDMETHODIMP FakeD3DDevice::EndScene()
{
    return 0;
}

// FUNCTION: SWBF2 0x006b0d10
STDMETHODIMP FakeD3DDevice::EndStateBlock(IDirect3DStateBlock9**)
{
    return 0;
}

// FUNCTION: SWBF2 0x006b0d40
STDMETHODIMP FakeD3DDevice::EvictManagedResources()
{
    return 0;
}

// FUNCTION: SWBF2 0x006b10e0
STDMETHODIMP_(UINT) FakeD3DDevice::GetAvailableTextureMem()
{
    return 0;
}

// FUNCTION: SWBF2 0x006b10f0
STDMETHODIMP FakeD3DDevice::GetBackBuffer(UINT, UINT, D3DBACKBUFFER_TYPE,
                                          IDirect3DSurface9** ppBackBuffer)
{
    if (GetResetScript().eKind != kResetKindNone)
    {
        *ppBackBuffer = AcquireTracked(gTrackedBack, gTrackedBackStore);
        return 0;
    }
    *ppBackBuffer = new FakeD3DSurface;
    return 0;
}

// FUNCTION: SWBF2 0x006b1140
STDMETHODIMP FakeD3DDevice::GetClipPlane(DWORD, float*)
{
    return 0;
}

// FUNCTION: SWBF2 0x006b1150
STDMETHODIMP FakeD3DDevice::GetClipStatus(D3DCLIPSTATUS9*)
{
    return 0;
}

// FUNCTION: SWBF2 0x006b1170
STDMETHODIMP FakeD3DDevice::GetCreationParameters(
    D3DDEVICE_CREATION_PARAMETERS*)
{
    return 0;
}

// FUNCTION: SWBF2 0x006b1190
STDMETHODIMP FakeD3DDevice::GetCurrentTexturePalette(UINT*)
{
    return 0;
}

// FUNCTION: SWBF2 0x006b11d0
STDMETHODIMP FakeD3DDevice::GetDepthStencilSurface(
    IDirect3DSurface9** ppZStencilSurface)
{
    if (GetResetScript().eKind != kResetKindNone)
    {
        *ppZStencilSurface = AcquireTracked(gTrackedDepth, gTrackedDepthStore);
        return 0;
    }
    *ppZStencilSurface = new FakeD3DSurface;
    return 0;
}

// FUNCTION: SWBF2 0x006b12d0
STDMETHODIMP FakeD3DDevice::GetDeviceCaps(D3DCAPS9* pCaps)
{
    const bool bLowCaps = strcmp(pcCrash::GetCrashTest(), "lowcaps") == 0;
    pCaps->VertexShaderVersion = bLowCaps ? D3DVS_VERSION(1, 0) : D3DVS_VERSION(3, 0);
    pCaps->PixelShaderVersion = bLowCaps ? D3DPS_VERSION(1, 0) : D3DPS_VERSION(3, 0);
    pCaps->MaxVertexShaderConst = bLowCaps ? 64 : 256;
    pCaps->MaxTextureWidth = 2048;
    pCaps->MaxTextureHeight = 2048;
    if (GetResetScript().eKind == kResetKindShellStretch)
    {
        pCaps->StretchRectFilterCaps = D3DPTFILTERCAPS_MINFLINEAR | D3DPTFILTERCAPS_MAGFLINEAR;
    }
    return 0;
}

// FUNCTION: SWBF2 0x006b1310
STDMETHODIMP FakeD3DDevice::GetDirect3D(IDirect3D9**)
{
    return 0;
}

// FUNCTION: SWBF2 0x006b1320
STDMETHODIMP FakeD3DDevice::GetDisplayMode(UINT, D3DDISPLAYMODE*)
{
    return 0;
}

// FUNCTION: SWBF2 0x006b1330
STDMETHODIMP FakeD3DDevice::GetFVF(DWORD*)
{
    return 0;
}

// FUNCTION: SWBF2 0x006b13c0
STDMETHODIMP FakeD3DDevice::GetFrontBufferData(UINT, IDirect3DSurface9*)
{
    return 0;
}

// FUNCTION: SWBF2 0x006b13d0
STDMETHODIMP_(void) FakeD3DDevice::GetGammaRamp(UINT, D3DGAMMARAMP*)
{
}

// FUNCTION: SWBF2 0x006b13e0
STDMETHODIMP FakeD3DDevice::GetIndices(IDirect3DIndexBuffer9**)
{
    return 0;
}

// FUNCTION: SWBF2 0x006b14b0
STDMETHODIMP FakeD3DDevice::GetLight(DWORD, D3DLIGHT9*)
{
    return 0;
}

// FUNCTION: SWBF2 0x006b14c0
STDMETHODIMP FakeD3DDevice::GetLightEnable(DWORD, BOOL*)
{
    return 0;
}

// FUNCTION: SWBF2 0x006b14f0
STDMETHODIMP FakeD3DDevice::GetMaterial(D3DMATERIAL9*)
{
    return 0;
}

// FUNCTION: SWBF2 0x006b1500
STDMETHODIMP_(float) FakeD3DDevice::GetNPatchMode()
{
    return 0.0f;
}

// FUNCTION: SWBF2 0x006b1510
STDMETHODIMP_(UINT) FakeD3DDevice::GetNumberOfSwapChains()
{
    return 0;
}

// FUNCTION: SWBF2 0x006b1560
STDMETHODIMP FakeD3DDevice::GetPaletteEntries(UINT, PALETTEENTRY*)
{
    return 0;
}

// FUNCTION: SWBF2 0x006b15e0
STDMETHODIMP FakeD3DDevice::GetPixelShader(IDirect3DPixelShader9**)
{
    return 0;
}

// FUNCTION: SWBF2 0x006b15f0
STDMETHODIMP FakeD3DDevice::GetPixelShaderConstantB(UINT, BOOL*, UINT)
{
    return 0;
}

// FUNCTION: SWBF2 0x006b1600
STDMETHODIMP FakeD3DDevice::GetPixelShaderConstantF(UINT, float*, UINT)
{
    return 0;
}

// FUNCTION: SWBF2 0x006b1610
STDMETHODIMP FakeD3DDevice::GetPixelShaderConstantI(UINT, int*, UINT)
{
    return 0;
}

// FUNCTION: SWBF2 0x006b1800
STDMETHODIMP FakeD3DDevice::GetRasterStatus(UINT, D3DRASTER_STATUS*)
{
    return 0;
}

// FUNCTION: SWBF2 0x006b1810
STDMETHODIMP FakeD3DDevice::GetRenderState(D3DRENDERSTATETYPE, DWORD*)
{
    return 0;
}

// FUNCTION: SWBF2 0x006b1820
STDMETHODIMP FakeD3DDevice::GetRenderTarget(DWORD,
                                            IDirect3DSurface9** ppRenderTarget)
{
    *ppRenderTarget = new FakeD3DSurface;
    return 0;
}

// FUNCTION: SWBF2 0x006b1860
STDMETHODIMP FakeD3DDevice::GetRenderTargetData(IDirect3DSurface9*,
                                                IDirect3DSurface9*)
{
    return 0;
}

// FUNCTION: SWBF2 0x006b1870
STDMETHODIMP FakeD3DDevice::GetSamplerState(DWORD, D3DSAMPLERSTATETYPE, DWORD*)
{
    return 0;
}

// FUNCTION: SWBF2 0x006b1880
STDMETHODIMP FakeD3DDevice::GetScissorRect(RECT*)
{
    return 0;
}

// FUNCTION: SWBF2 0x006b1890
float RedRenderer::GetScreenAspectRatio()
{
    return m_screenAspectRatio;
}

// FUNCTION: SWBF2 0x006b18e0
STDMETHODIMP_(BOOL) FakeD3DDevice::GetSoftwareVertexProcessing()
{
    return 0;
}

// FUNCTION: SWBF2 0x006b1900
STDMETHODIMP FakeD3DDevice::GetStreamSource(UINT, IDirect3DVertexBuffer9**,
                                            UINT*, UINT*)
{
    return 0;
}

// FUNCTION: SWBF2 0x006b1910
STDMETHODIMP FakeD3DDevice::GetStreamSourceFreq(UINT, UINT*)
{
    return 0;
}

// FUNCTION: SWBF2 0x006b1940
STDMETHODIMP FakeD3DDevice::GetSwapChain(UINT, IDirect3DSwapChain9**)
{
    return 0;
}

// FUNCTION: SWBF2 0x006b1950
STDMETHODIMP FakeD3DDevice::GetTexture(DWORD, IDirect3DBaseTexture9**)
{
    return 0;
}

// FUNCTION: SWBF2 0x006b1960
STDMETHODIMP FakeD3DDevice::GetTextureStageState(DWORD,
                                                 D3DTEXTURESTAGESTATETYPE,
                                                 DWORD*)
{
    return 0;
}

// FUNCTION: SWBF2 0x006b1980
STDMETHODIMP FakeD3DDevice::GetTransform(D3DTRANSFORMSTATETYPE, D3DMATRIX*)
{
    return 0;
}

// FUNCTION: SWBF2 0x006b19f0
STDMETHODIMP FakeD3DDevice::GetVertexDeclaration(
    IDirect3DVertexDeclaration9**)
{
    return 0;
}

// FUNCTION: SWBF2 0x006b1a00
STDMETHODIMP FakeD3DDevice::GetVertexShader(IDirect3DVertexShader9**)
{
    return 0;
}

// FUNCTION: SWBF2 0x006b1a10
STDMETHODIMP FakeD3DDevice::GetVertexShaderConstantB(UINT, BOOL*, UINT)
{
    return 0;
}

// FUNCTION: SWBF2 0x006b1a20
STDMETHODIMP FakeD3DDevice::GetVertexShaderConstantF(UINT, float*, UINT)
{
    return 0;
}

// FUNCTION: SWBF2 0x006b1a30
STDMETHODIMP FakeD3DDevice::GetVertexShaderConstantI(UINT, int*, UINT)
{
    return 0;
}

// FUNCTION: SWBF2 0x006b1a40
STDMETHODIMP FakeD3DDevice::GetViewport(D3DVIEWPORT9*)
{
    return 0;
}

// FUNCTION: SWBF2 0x006b2580
STDMETHODIMP FakeD3DDevice::LightEnable(DWORD, BOOL)
{
    return 0;
}

// FUNCTION: SWBF2 0x006b2710
STDMETHODIMP FakeD3DDevice::MultiplyTransform(D3DTRANSFORMSTATETYPE,
                                              CONST D3DMATRIX*)
{
    return 0;
}

// FUNCTION: SWBF2 0x006b27c0
STDMETHODIMP FakeD3DDevice::Present(CONST RECT*, CONST RECT*, HWND,
                                    CONST RGNDATA*)
{
    FakePresentWait();
    ResetScript& s = GetResetScript();
    if (s.bPresentFailPending)
    {
        s.bPresentFailPending = false;
        s.bPresentFailed = true;
        return D3DERR_INVALIDCALL;
    }
    if (s.bTargetsPending)
    {
        s.bTargetsPending = false;
        LogApplyTargets(s);
    }
    if (gGammaPending)
    {
        gGammaPending = false;
        LOG(LogRender, Inform,
            "Gamma fake target=%ux%u alive=%u bb=%ux%u draws=%u ramp_nonid=%u", gGammaW,
            gGammaH, gGammaAlive, RedRenderer::m_d3dpp.BackBufferWidth,
            RedRenderer::m_d3dpp.BackBufferHeight, gGammaDraws, gGammaRampNonId);
        PCCRASH_TEST_ONLY(pcCrash::NoteScenario(pcCrash::kScenarioGammaFake, gGammaW, gGammaH, gGammaAlive,
                                                RedRenderer::m_d3dpp.BackBufferWidth,
                                                RedRenderer::m_d3dpp.BackBufferHeight, gGammaDraws, gGammaRampNonId));
    }
    return 0;
}

// FUNCTION: SWBF2 0x006b2810
STDMETHODIMP FakeD3DDevice::ProcessVertices(UINT, UINT, UINT,
                                            IDirect3DVertexBuffer9*,
                                            IDirect3DVertexDeclaration9*,
                                            DWORD)
{
    return 0;
}

// FUNCTION: SWBF2 0x006b2900
STDMETHODIMP FakeD3DDevice::QueryInterface(REFIID, void**)
{
    return 0;
}

// FUNCTION: SWBF2 0x006b2d40
STDMETHODIMP_(ULONG) FakeD3DDevice::Release()
{
    if (--refCount <= 0)
    {
        delete this;
    }
    return 0;
}

// FUNCTION: SWBF2 0x006b3100
STDMETHODIMP FakeD3DDevice::Reset(D3DPRESENT_PARAMETERS* pPresentationParameters)
{
    ResetScript& s = GetResetScript();
    if (IsGammaKind(s.eKind))
    {
        check(gGammaAlive == 0);
    }
    if (s.eKind == kResetKindShellStretch)
    {
        check(gShellChainAlive == 0);
    }
    if (s.bApplyDone && pPresentationParameters &&
        (pPresentationParameters->BackBufferWidth != s.uiBaseW ||
         pPresentationParameters->BackBufferHeight != s.uiBaseH ||
         (pPresentationParameters->Windowed != FALSE) != s.bBaseWindowed))
    {
        if (s.eKind == kResetKindApplyFail || s.eKind == kResetKindMenuApplyFail)
        {
            return D3DERR_INVALIDCALL;
        }
        if (s.eKind == kResetKindApplyPresentFail && !s.bPresentFailed)
        {
            s.bPresentFailPending = true;
        }
        if (IsTargetTrackKind(s.eKind))
        {
            s.bTargetsPending = true;
        }
    }
    if (s.eKind == kResetKindInitLost && !s.bDone)
    {
        if (s.uiLost < 3)
        {
            ++s.uiLost;
            return D3DERR_DEVICELOST;
        }
        s.bDone = true;
        return 0;
    }
    if (s.bArmed && !s.bDone)
    {
        if (gTrackedBack)
        {
            check(gTrackedBack->refCount == 1);
        }
        if (gTrackedDepth)
        {
            check(gTrackedDepth->refCount == 1);
        }
        if (s.eKind == kResetKindFatal)
        {
            return D3DERR_INVALIDCALL;
        }
        const unsigned int uiFailures =
            s.eKind == kResetKindFlap ? 24 : (s.eKind == kResetKindLaterInit ? 1 : 3);
        if (s.uiLost < uiFailures)
        {
            ++s.uiLost;
            return D3DERR_DEVICELOST;
        }
        s.bDone = true;
    }
    return 0;
}

// FUNCTION: SWBF2 0x006b3440
STDMETHODIMP FakeD3DDevice::SetClipPlane(DWORD, CONST float*)
{
    return 0;
}

// FUNCTION: SWBF2 0x006b3450
STDMETHODIMP FakeD3DDevice::SetClipStatus(CONST D3DCLIPSTATUS9*)
{
    return 0;
}

// FUNCTION: SWBF2 0x006b3470
STDMETHODIMP FakeD3DDevice::SetCurrentTexturePalette(UINT)
{
    return 0;
}

// FUNCTION: SWBF2 0x006b3490
STDMETHODIMP_(void) FakeD3DDevice::SetCursorPosition(int, int, DWORD)
{
}

// FUNCTION: SWBF2 0x006b34a0
STDMETHODIMP FakeD3DDevice::SetCursorProperties(UINT, UINT, IDirect3DSurface9*)
{
    return 0;
}

// FUNCTION: SWBF2 0x006b34d0
STDMETHODIMP FakeD3DDevice::SetDepthStencilSurface(IDirect3DSurface9*)
{
    return 0;
}

// FUNCTION: SWBF2 0x006b34e0
STDMETHODIMP FakeD3DDevice::SetDialogBoxMode(BOOL)
{
    return 0;
}

// FUNCTION: SWBF2 0x006b34f0
STDMETHODIMP FakeD3DDevice::SetFVF(DWORD)
{
    return 0;
}

// FUNCTION: SWBF2 0x006b3660
STDMETHODIMP_(void) FakeD3DDevice::SetGammaRamp(UINT, DWORD,
                                                CONST D3DGAMMARAMP* pRamp)
{
    if (!pRamp || !IsGammaKind(GetResetScript().eKind))
    {
        return;
    }
    bool bIdentity = true;
    for (unsigned int i = 0; i < 256; ++i)
    {
        bIdentity = bIdentity && (pRamp->red[i] >> 8) == i;
    }
    if (bIdentity)
    {
        ++gGammaRampId;
    }
    else
    {
        ++gGammaRampNonId;
    }
    gGammaPending = true;
}

// FUNCTION: SWBF2 0x006b3670
STDMETHODIMP FakeD3DDevice::SetIndices(IDirect3DIndexBuffer9*)
{
    return 0;
}

// FUNCTION: SWBF2 0x006b3720
STDMETHODIMP FakeD3DDevice::SetLight(DWORD, CONST D3DLIGHT9*)
{
    return 0;
}

// FUNCTION: SWBF2 0x006b37b0
STDMETHODIMP FakeD3DDevice::SetMaterial(CONST D3DMATERIAL9*)
{
    return 0;
}

// FUNCTION: SWBF2 0x006b3a40
STDMETHODIMP FakeD3DDevice::SetNPatchMode(float)
{
    return 0;
}

// FUNCTION: SWBF2 0x006b3a50
STDMETHODIMP FakeD3DDevice::SetPaletteEntries(UINT, CONST PALETTEENTRY*)
{
    return 0;
}

// FUNCTION: SWBF2 0x006b3a60
STDMETHODIMP FakeD3DDevice::SetPixelShader(IDirect3DPixelShader9*)
{
    return 0;
}

// FUNCTION: SWBF2 0x006b3ac0
STDMETHODIMP FakeD3DDevice::SetPixelShaderConstantB(UINT, CONST BOOL*, UINT)
{
    return 0;
}

// FUNCTION: SWBF2 0x006b3ad0
STDMETHODIMP FakeD3DDevice::SetPixelShaderConstantF(UINT, CONST float*, UINT)
{
    return 0;
}

// FUNCTION: SWBF2 0x006b3ae0
STDMETHODIMP FakeD3DDevice::SetPixelShaderConstantI(UINT, CONST int*, UINT)
{
    return 0;
}

// FUNCTION: SWBF2 0x006b3bb0
STDMETHODIMP FakeD3DDevice::SetRenderState(D3DRENDERSTATETYPE, DWORD)
{
    return 0;
}

// FUNCTION: SWBF2 0x006b3bc0
STDMETHODIMP FakeD3DDevice::SetRenderTarget(DWORD, IDirect3DSurface9*)
{
    return 0;
}

// FUNCTION: SWBF2 0x006b3bd0
STDMETHODIMP FakeD3DDevice::SetSamplerState(DWORD, D3DSAMPLERSTATETYPE, DWORD)
{
    return 0;
}

// FUNCTION: SWBF2 0x006b3c50
STDMETHODIMP FakeD3DDevice::SetScissorRect(CONST RECT*)
{
    return 0;
}

// FUNCTION: SWBF2 0x006b3cd0
STDMETHODIMP FakeD3DDevice::SetSoftwareVertexProcessing(BOOL)
{
    return 0;
}

// FUNCTION: SWBF2 0x006b3d10
STDMETHODIMP FakeD3DDevice::SetStreamSource(UINT, IDirect3DVertexBuffer9*,
                                            UINT, UINT)
{
    return 0;
}

// FUNCTION: SWBF2 0x006b3da0
STDMETHODIMP FakeD3DDevice::SetStreamSourceFreq(UINT, UINT)
{
    return 0;
}

// FUNCTION: SWBF2 0x006b3db0
STDMETHODIMP FakeD3DDevice::SetTexture(DWORD, IDirect3DBaseTexture9*)
{
    return 0;
}

// FUNCTION: SWBF2 0x006b3e20
STDMETHODIMP FakeD3DDevice::SetTextureStageState(DWORD,
                                                 D3DTEXTURESTAGESTATETYPE,
                                                 DWORD)
{
    return 0;
}

// FUNCTION: SWBF2 0x006b3ea0
void RedRenderer::SetTimeBase(PblTimeBase* pTimeBase)
{
    m_pTimeBase = pTimeBase;
}

// FUNCTION: SWBF2 0x006b3eb0
STDMETHODIMP FakeD3DDevice::SetTransform(D3DTRANSFORMSTATETYPE,
                                         CONST D3DMATRIX*)
{
    return 0;
}

// FUNCTION: SWBF2 0x006b3f40
STDMETHODIMP FakeD3DDevice::SetVertexDeclaration(IDirect3DVertexDeclaration9*)
{
    return 0;
}

// FUNCTION: SWBF2 0x006b3f50
STDMETHODIMP FakeD3DDevice::SetVertexShader(IDirect3DVertexShader9*)
{
    return 0;
}

// FUNCTION: SWBF2 0x006b3fb0
STDMETHODIMP FakeD3DDevice::SetVertexShaderConstantB(UINT, CONST BOOL*, UINT)
{
    return 0;
}

// FUNCTION: SWBF2 0x006b3fc0
STDMETHODIMP FakeD3DDevice::SetVertexShaderConstantF(UINT, CONST float*, UINT)
{
    return 0;
}

// FUNCTION: SWBF2 0x006b3fd0
STDMETHODIMP FakeD3DDevice::SetVertexShaderConstantI(UINT, CONST int*, UINT)
{
    return 0;
}

// FUNCTION: SWBF2 0x006b3fe0
STDMETHODIMP FakeD3DDevice::SetViewport(CONST D3DVIEWPORT9*)
{
    return 0;
}

// FUNCTION: SWBF2 0x006b4010
STDMETHODIMP_(BOOL) FakeD3DDevice::ShowCursor(BOOL)
{
    return 0;
}

// FUNCTION: SWBF2 0x006b4030
STDMETHODIMP FakeD3DDevice::StretchRect(IDirect3DSurface9*, CONST RECT*,
                                        IDirect3DSurface9*, CONST RECT*,
                                        D3DTEXTUREFILTERTYPE Filter)
{
    if (GetResetScript().eKind == kResetKindGammaDrawFail)
    {
        return D3DERR_INVALIDCALL;
    }
    gShellLastFilter = Filter;
    return 0;
}

// FUNCTION: SWBF2 0x006b41a0
STDMETHODIMP FakeD3DDevice::TestCooperativeLevel()
{
    ResetScript& s = GetResetScript();
    if (s.uiGammaLostPolls > 0)
    {
        --s.uiGammaLostPolls;
        return D3DERR_DEVICELOST;
    }
    if (s.bArmed && !s.bDone)
    {
        if (s.eKind == kResetKindFlap && s.uiLost == 12 && s.uiPolls == 0)
        {
            ++s.uiPolls;
            return D3DERR_DEVICELOST;
        }
        if (s.eKind == kResetKindLaterInit && s.uiPolls < 60)
        {
            if (++s.uiPolls == 5)
            {
                PostMessageA(hGlobalWnd, WM_CLOSE, 0, 0);
            }
            s.dwSkewMs += 1000;
            return D3DERR_DEVICELOST;
        }
        return D3DERR_DEVICENOTRESET;
    }
    return 0;
}

// FUNCTION: SWBF2 0x006b4400
STDMETHODIMP FakeD3DDevice::UpdateSurface(IDirect3DSurface9*, CONST RECT*,
                                          IDirect3DSurface9*, CONST POINT*)
{
    return 0;
}

// FUNCTION: SWBF2 0x006b4410
STDMETHODIMP FakeD3DDevice::UpdateTexture(IDirect3DBaseTexture9*,
                                          IDirect3DBaseTexture9*)
{
    return 0;
}

// FUNCTION: SWBF2 0x006b4420
STDMETHODIMP FakeD3DDevice::ValidateDevice(DWORD*)
{
    return 0;
}

// FUNCTION: SWBF2 0x006b0210
STDMETHODIMP_(ULONG) FakeD3DIndexBuffer::AddRef()
{
    ++refCount;
    return 0;
}

// FUNCTION: SWBF2 0x006b0fe0
STDMETHODIMP FakeD3DIndexBuffer::FreePrivateData(REFGUID)
{
    return 0;
}

// FUNCTION: SWBF2 0x006b1210
STDMETHODIMP FakeD3DIndexBuffer::GetDesc(D3DINDEXBUFFER_DESC*)
{
    return 0;
}

// FUNCTION: SWBF2 0x006b1260
STDMETHODIMP FakeD3DIndexBuffer::GetDevice(IDirect3DDevice9**)
{
    return 0;
}

// FUNCTION: SWBF2 0x006b1630
STDMETHODIMP_(DWORD) FakeD3DIndexBuffer::GetPriority()
{
    return 0;
}

// FUNCTION: SWBF2 0x006b1690
STDMETHODIMP FakeD3DIndexBuffer::GetPrivateData(REFGUID, void*, DWORD*)
{
    return 0;
}

// FUNCTION: SWBF2 0x006b19a0
STDMETHODIMP_(D3DRESOURCETYPE) FakeD3DIndexBuffer::GetType()
{
    return D3DRTYPE_INDEXBUFFER;
}

// FUNCTION: SWBF2 0x006b2590
STDMETHODIMP FakeD3DIndexBuffer::Lock(UINT, UINT, void** ppbData, DWORD)
{
    if (lockCount++ == 0)
    {
        bits = new unsigned char[len];
    }
    *ppbData = bits;
    return 0;
}

// FUNCTION: SWBF2 0x006b2770
STDMETHODIMP_(void) FakeD3DIndexBuffer::PreLoad()
{
}

// FUNCTION: SWBF2 0x006b2910
STDMETHODIMP FakeD3DIndexBuffer::QueryInterface(REFIID, void**)
{
    return 0;
}

// FUNCTION: SWBF2 0x006b2d60
STDMETHODIMP_(ULONG) FakeD3DIndexBuffer::Release()
{
    if (--refCount == 0)
    {
        delete this;
    }
    return 0;
}

// FUNCTION: SWBF2 0x006b3b00
STDMETHODIMP_(DWORD) FakeD3DIndexBuffer::SetPriority(DWORD)
{
    return 0;
}

// FUNCTION: SWBF2 0x006b3b60
STDMETHODIMP FakeD3DIndexBuffer::SetPrivateData(REFGUID, CONST void*, DWORD,
                                                DWORD)
{
    return 0;
}

// FUNCTION: SWBF2 0x006b4300
STDMETHODIMP FakeD3DIndexBuffer::Unlock()
{
    if (--lockCount == 0)
    {
        delete[] bits;
        bits = 0;
    }
    return 0;
}

// FUNCTION: SWBF2 0x006b0220
STDMETHODIMP_(ULONG) FakeD3DSurface::AddRef()
{
    ++refCount;
    return 0;
}

// FUNCTION: SWBF2 0x006b0ff0
STDMETHODIMP FakeD3DSurface::FreePrivateData(REFGUID)
{
    return 0;
}

// FUNCTION: SWBF2 0x006b1160
STDMETHODIMP FakeD3DSurface::GetContainer(REFIID, void**)
{
    return 0;
}

// FUNCTION: SWBF2 0x006b11a0
STDMETHODIMP FakeD3DSurface::GetDC(HDC*)
{
    return 0;
}

// FUNCTION: SWBF2 0x006b1220
STDMETHODIMP FakeD3DSurface::GetDesc(D3DSURFACE_DESC* pDesc)
{
    pDesc->Width = 128;
    pDesc->Height = 128;
    pDesc->Format = D3DFMT_A8R8G8B8;
    return 0;
}

// FUNCTION: SWBF2 0x006b1270
STDMETHODIMP FakeD3DSurface::GetDevice(IDirect3DDevice9**)
{
    return 0;
}

// FUNCTION: SWBF2 0x006b1640
STDMETHODIMP_(DWORD) FakeD3DSurface::GetPriority()
{
    return 0;
}

// FUNCTION: SWBF2 0x006b16a0
STDMETHODIMP FakeD3DSurface::GetPrivateData(REFGUID, void*, DWORD*)
{
    return 0;
}

// FUNCTION: SWBF2 0x006b19b0
STDMETHODIMP_(D3DRESOURCETYPE) FakeD3DSurface::GetType()
{
    return D3DRTYPE_SURFACE;
}

// FUNCTION: SWBF2 0x006b26b0
STDMETHODIMP FakeD3DSurface::LockRect(D3DLOCKED_RECT*, CONST RECT*, DWORD)
{
    return 0;
}

// FUNCTION: SWBF2 0x006b2720
static IDirect3DSurface9* NewFakeD3DSurface()
{
    return new FakeD3DSurface;
}

// FUNCTION: SWBF2 0x006b2780
STDMETHODIMP_(void) FakeD3DSurface::PreLoad()
{
}

// FUNCTION: SWBF2 0x006b2920
STDMETHODIMP FakeD3DSurface::QueryInterface(REFIID, void**)
{
    return 0;
}

// FUNCTION: SWBF2 0x006b2d80
STDMETHODIMP_(ULONG) FakeD3DSurface::Release()
{
    --refCount;
    if (bTracked)
    {
        check(refCount >= 1);
        return 0;
    }
    if (refCount == 0)
    {
        delete this;
    }
    return 0;
}

// FUNCTION: SWBF2 0x006b2e20
STDMETHODIMP FakeD3DSurface::ReleaseDC(HDC)
{
    return 0;
}

// FUNCTION: SWBF2 0x006b3b10
STDMETHODIMP_(DWORD) FakeD3DSurface::SetPriority(DWORD)
{
    return 0;
}

// FUNCTION: SWBF2 0x006b3b70
STDMETHODIMP FakeD3DSurface::SetPrivateData(REFGUID, CONST void*, DWORD, DWORD)
{
    return 0;
}

// FUNCTION: SWBF2 0x006b43c0
STDMETHODIMP FakeD3DSurface::UnlockRect()
{
    return 0;
}

// FUNCTION: SWBF2 0x006b01d0
STDMETHODIMP FakeD3DTexture::AddDirtyRect(CONST RECT*)
{
    return 0;
}

// FUNCTION: SWBF2 0x006b0230
STDMETHODIMP_(ULONG) FakeD3DTexture::AddRef()
{
    ++refCount;
    return 0;
}

// FUNCTION: SWBF2 0x006b1000
STDMETHODIMP FakeD3DTexture::FreePrivateData(REFGUID)
{
    return 0;
}

// FUNCTION: SWBF2 0x006b1040
STDMETHODIMP_(void) FakeD3DTexture::GenerateMipSubLevels()
{
}

// FUNCTION: SWBF2 0x006b10c0
STDMETHODIMP_(D3DTEXTUREFILTERTYPE) FakeD3DTexture::GetAutoGenFilterType()
{
    return D3DTEXF_NONE;
}

// FUNCTION: SWBF2 0x006b1280
STDMETHODIMP FakeD3DTexture::GetDevice(IDirect3DDevice9**)
{
    return 0;
}

// FUNCTION: SWBF2 0x006b1400
STDMETHODIMP_(DWORD) FakeD3DTexture::GetLOD()
{
    return 0;
}

// FUNCTION: SWBF2 0x006b1430
STDMETHODIMP_(DWORD) FakeD3DTexture::GetLevelCount()
{
    return 1;
}

// FUNCTION: SWBF2 0x006b1460
STDMETHODIMP FakeD3DTexture::GetLevelDesc(UINT Level, D3DSURFACE_DESC* pDesc)
{
    pDesc->Format = (D3DFORMAT)fmt;
    pDesc->Type = D3DRTYPE_SURFACE;
    pDesc->Usage = usage;
    pDesc->Pool = pool;
    pDesc->MultiSampleType = D3DMULTISAMPLE_NONE;
    pDesc->MultiSampleQuality = 0;
    pDesc->Width = w >> Level;
    pDesc->Height = h >> Level;
    return 0;
}

// FUNCTION: SWBF2 0x006b1650
STDMETHODIMP_(DWORD) FakeD3DTexture::GetPriority()
{
    return 0;
}

// FUNCTION: SWBF2 0x006b16b0
STDMETHODIMP FakeD3DTexture::GetPrivateData(REFGUID, void*, DWORD*)
{
    return 0;
}

// FUNCTION: SWBF2 0x006b1920
STDMETHODIMP FakeD3DTexture::GetSurfaceLevel(UINT,
                                             IDirect3DSurface9** ppSurfaceLevel)
{
    *ppSurfaceLevel = NewFakeD3DSurface();
    return 0;
}

// FUNCTION: SWBF2 0x006b19c0
STDMETHODIMP_(D3DRESOURCETYPE) FakeD3DTexture::GetType()
{
    return D3DRTYPE_TEXTURE;
}

// FUNCTION: SWBF2 0x006b26c0
STDMETHODIMP FakeD3DTexture::LockRect(UINT, D3DLOCKED_RECT* pLockedRect,
                                      CONST RECT*, DWORD)
{
    if (lockCount++ == 0)
    {
        bits =
            new unsigned char[h * w * 4];
    }
    pLockedRect->pBits = bits;
    pLockedRect->Pitch = w * 4;
    return 0;
}

// FUNCTION: SWBF2 0x006b2790
STDMETHODIMP_(void) FakeD3DTexture::PreLoad()
{
}

// FUNCTION: SWBF2 0x006b2930
STDMETHODIMP FakeD3DTexture::QueryInterface(REFIID, void**)
{
    return 0;
}

// FUNCTION: SWBF2 0x006b2da0
STDMETHODIMP_(ULONG) FakeD3DTexture::Release()
{
    if (--refCount == 0)
    {
        if (IsTargetTrackKind(gResetScript.eKind))
        {
            UntrackTarget(this);
        }
        UntrackGammaTarget(this);
        delete this;
    }
    return 0;
}

// FUNCTION: SWBF2 0x006b3400
STDMETHODIMP FakeD3DTexture::SetAutoGenFilterType(D3DTEXTUREFILTERTYPE)
{
    return 0;
}

// FUNCTION: SWBF2 0x006b3700
STDMETHODIMP_(DWORD) FakeD3DTexture::SetLOD(DWORD)
{
    return 0;
}

// FUNCTION: SWBF2 0x006b3b20
STDMETHODIMP_(DWORD) FakeD3DTexture::SetPriority(DWORD)
{
    return 0;
}

// FUNCTION: SWBF2 0x006b3b80
STDMETHODIMP FakeD3DTexture::SetPrivateData(REFGUID, CONST void*, DWORD, DWORD)
{
    return 0;
}

// FUNCTION: SWBF2 0x006b43d0
STDMETHODIMP FakeD3DTexture::UnlockRect(UINT)
{
    if (--lockCount == 0)
    {
        delete[] bits;
        bits = 0;
    }
    return 0;
}

// FUNCTION: SWBF2 0x006b0240
STDMETHODIMP_(ULONG) FakeD3DVertexBuffer::AddRef()
{
    ++refCount;
    return 0;
}

// FUNCTION: SWBF2 0x006b1010
STDMETHODIMP FakeD3DVertexBuffer::FreePrivateData(REFGUID)
{
    return 0;
}

// FUNCTION: SWBF2 0x006b1240
STDMETHODIMP FakeD3DVertexBuffer::GetDesc(D3DVERTEXBUFFER_DESC*)
{
    return 0;
}

// FUNCTION: SWBF2 0x006b1290
STDMETHODIMP FakeD3DVertexBuffer::GetDevice(IDirect3DDevice9**)
{
    return 0;
}

// FUNCTION: SWBF2 0x006b1660
STDMETHODIMP_(DWORD) FakeD3DVertexBuffer::GetPriority()
{
    return 0;
}

// FUNCTION: SWBF2 0x006b16c0
STDMETHODIMP FakeD3DVertexBuffer::GetPrivateData(REFGUID, void*, DWORD*)
{
    return 0;
}

// FUNCTION: SWBF2 0x006b19d0
STDMETHODIMP_(D3DRESOURCETYPE) FakeD3DVertexBuffer::GetType()
{
    return D3DRTYPE_VERTEXBUFFER;
}

// FUNCTION: SWBF2 0x006b25d0
STDMETHODIMP FakeD3DVertexBuffer::Lock(UINT, UINT, void** ppbData, DWORD)
{
    if (lockCount++ == 0)
    {
        bits = new unsigned char[len];
    }
    *ppbData = bits;
    return 0;
}

// FUNCTION: SWBF2 0x006b27a0
STDMETHODIMP_(void) FakeD3DVertexBuffer::PreLoad()
{
}

// FUNCTION: SWBF2 0x006b2940
STDMETHODIMP FakeD3DVertexBuffer::QueryInterface(REFIID, void**)
{
    return 0;
}

// FUNCTION: SWBF2 0x006b2dc0
STDMETHODIMP_(ULONG) FakeD3DVertexBuffer::Release()
{
    if (--refCount == 0)
    {
        delete this;
    }
    return 0;
}

// FUNCTION: SWBF2 0x006b3b30
STDMETHODIMP_(DWORD) FakeD3DVertexBuffer::SetPriority(DWORD)
{
    return 0;
}

// FUNCTION: SWBF2 0x006b3b90
STDMETHODIMP FakeD3DVertexBuffer::SetPrivateData(REFGUID, CONST void*, DWORD,
                                                 DWORD)
{
    return 0;
}

// FUNCTION: SWBF2 0x006b4330
STDMETHODIMP FakeD3DVertexBuffer::Unlock()
{
    if (--lockCount == 0)
    {
        delete[] bits;
        bits = 0;
    }
    return 0;
}

// FUNCTION: SWBF2 0x006b0250
STDMETHODIMP_(ULONG) FakeD3DVertexDeclaration::AddRef()
{
    ++refCount;
    return 0;
}

// FUNCTION: SWBF2 0x006b11b0
STDMETHODIMP FakeD3DVertexDeclaration::GetDeclaration(D3DVERTEXELEMENT9*,
                                                      UINT*)
{
    return 0;
}

// FUNCTION: SWBF2 0x006b12a0
STDMETHODIMP FakeD3DVertexDeclaration::GetDevice(IDirect3DDevice9**)
{
    return 0;
}

// FUNCTION: SWBF2 0x006b2950
STDMETHODIMP FakeD3DVertexDeclaration::QueryInterface(REFIID, void**)
{
    return 0;
}

// FUNCTION: SWBF2 0x006b2de0
STDMETHODIMP_(ULONG) FakeD3DVertexDeclaration::Release()
{
    if (--refCount <= 0)
    {
        delete this;
    }
    return 0;
}

STDMETHODIMP FakeD3DPixelShader::QueryInterface(REFIID, void**)
{
    return 0;
}

STDMETHODIMP_(ULONG) FakeD3DPixelShader::AddRef()
{
    ++refCount;
    return 0;
}

STDMETHODIMP_(ULONG) FakeD3DPixelShader::Release()
{
    if (--refCount <= 0)
    {
        delete this;
    }
    return 0;
}

STDMETHODIMP FakeD3DPixelShader::GetDevice(IDirect3DDevice9**)
{
    return 0;
}

STDMETHODIMP FakeD3DPixelShader::GetFunction(void*, UINT*)
{
    return 0;
}

STDMETHODIMP FakeD3DStateBlock::QueryInterface(REFIID, void**)
{
    return 0;
}

STDMETHODIMP_(ULONG) FakeD3DStateBlock::AddRef()
{
    ++refCount;
    return 0;
}

STDMETHODIMP_(ULONG) FakeD3DStateBlock::Release()
{
    if (--refCount <= 0)
    {
        delete this;
    }
    return 0;
}

STDMETHODIMP FakeD3DStateBlock::GetDevice(IDirect3DDevice9**)
{
    return 0;
}

STDMETHODIMP FakeD3DStateBlock::Capture()
{
    return 0;
}

STDMETHODIMP FakeD3DStateBlock::Apply()
{
    return 0;
}

// FUNCTION: SWBF2 0x006b01b0
STDMETHODIMP FakeD3DVolumeTexture::AddDirtyBox(CONST D3DBOX*)
{
    return 0;
}

// FUNCTION: SWBF2 0x006b0260
STDMETHODIMP_(ULONG) FakeD3DVolumeTexture::AddRef()
{
    ++refCount;
    return 0;
}

// FUNCTION: SWBF2 0x006b1020
STDMETHODIMP FakeD3DVolumeTexture::FreePrivateData(REFGUID)
{
    return 0;
}

// FUNCTION: SWBF2 0x006b1050
STDMETHODIMP_(void) FakeD3DVolumeTexture::GenerateMipSubLevels()
{
}

// FUNCTION: SWBF2 0x006b10d0
STDMETHODIMP_(D3DTEXTUREFILTERTYPE) FakeD3DVolumeTexture::GetAutoGenFilterType()
{
    return D3DTEXF_LINEAR;
}

// FUNCTION: SWBF2 0x006b12b0
STDMETHODIMP FakeD3DVolumeTexture::GetDevice(IDirect3DDevice9**)
{
    return 0;
}

// FUNCTION: SWBF2 0x006b1410
STDMETHODIMP_(DWORD) FakeD3DVolumeTexture::GetLOD()
{
    return 0;
}

// FUNCTION: SWBF2 0x006b1440
STDMETHODIMP_(DWORD) FakeD3DVolumeTexture::GetLevelCount()
{
    return 0;
}

// FUNCTION: SWBF2 0x006b1490
STDMETHODIMP FakeD3DVolumeTexture::GetLevelDesc(UINT, D3DVOLUME_DESC* pDesc)
{
    pDesc->Width = width;
    pDesc->Height = height;
    pDesc->Format = (D3DFORMAT)format;
    return 0;
}

// FUNCTION: SWBF2 0x006b1670
STDMETHODIMP_(DWORD) FakeD3DVolumeTexture::GetPriority()
{
    return 0;
}

// FUNCTION: SWBF2 0x006b16d0
STDMETHODIMP FakeD3DVolumeTexture::GetPrivateData(REFGUID, void*, DWORD*)
{
    return 0;
}

// FUNCTION: SWBF2 0x006b19e0
STDMETHODIMP_(D3DRESOURCETYPE) FakeD3DVolumeTexture::GetType()
{
    return D3DRTYPE_VOLUMETEXTURE;
}

// FUNCTION: SWBF2 0x006b1a50
STDMETHODIMP FakeD3DVolumeTexture::GetVolumeLevel(UINT, IDirect3DVolume9**)
{
    return 0;
}

// FUNCTION: SWBF2 0x006b2610
STDMETHODIMP FakeD3DVolumeTexture::LockBox(UINT, D3DLOCKED_BOX* pLockedVolume,
                                           CONST D3DBOX*, DWORD)
{
    if (lockCount++ == 0)
    {
        bits = new unsigned char[levels
                                              * depth
                                              * height
                                              * width * 4];
    }
    pLockedVolume->pBits = bits;
    pLockedVolume->RowPitch = width * 4;
    pLockedVolume->SlicePitch = height * width * 4;
    return 0;
}

// FUNCTION: SWBF2 0x006b27b0
STDMETHODIMP_(void) FakeD3DVolumeTexture::PreLoad()
{
}

// FUNCTION: SWBF2 0x006b2960
STDMETHODIMP FakeD3DVolumeTexture::QueryInterface(REFIID, void**)
{
    return 0;
}

// FUNCTION: SWBF2 0x006b2e00
STDMETHODIMP_(ULONG) FakeD3DVolumeTexture::Release()
{
    if (--refCount == 0)
    {
        delete this;
    }
    return 0;
}

// FUNCTION: SWBF2 0x006b3410
STDMETHODIMP FakeD3DVolumeTexture::SetAutoGenFilterType(D3DTEXTUREFILTERTYPE)
{
    return 0;
}

// FUNCTION: SWBF2 0x006b3710
STDMETHODIMP_(DWORD) FakeD3DVolumeTexture::SetLOD(DWORD)
{
    return 0;
}

// FUNCTION: SWBF2 0x006b3b40
STDMETHODIMP_(DWORD) FakeD3DVolumeTexture::SetPriority(DWORD)
{
    return 0;
}

// FUNCTION: SWBF2 0x006b3ba0
STDMETHODIMP FakeD3DVolumeTexture::SetPrivateData(REFGUID, CONST void*, DWORD,
                                                  DWORD)
{
    return 0;
}

// FUNCTION: SWBF2 0x006b4360
STDMETHODIMP FakeD3DVolumeTexture::UnlockBox(UINT)
{
    if (--lockCount == 0)
    {
        delete[] bits;
        bits = 0;
    }
    return 0;
}

// GLOBAL: SWBF2 0x007f58e8
RedViewport RedRenderer::m_normalizedViewport;

// FUNCTION: SWBF2 0x006b8480
const D3DADAPTER_IDENTIFIER9& RedRenderer::pcGetAdaptorIdentifier()
{
    return m_adaptorIdentifier;
}

// FUNCTION: SWBF2 0x006b8490
RedTexture* RedRenderer::pcGetBuffer(pcBufferT eBuffer)
{
    return m_buffers[eBuffer];
}

// FUNCTION: SWBF2 0x006b84d0
RedDepthSurface* RedRenderer::pcGetDepthTarget()
{
    return (RedDepthSurface*)m_curDepthTarget;
}

// FUNCTION: SWBF2 0x006b84e0
IDirect3DDevice9* RedRenderer::pcGetDevice()
{
    return m_pd3dDevice;
}

// FUNCTION: SWBF2 0x006b84f0
const D3DCAPS9& RedRenderer::pcGetDeviceCaps()
{
    return m_deviceCaps;
}

// FUNCTION: SWBF2 0x006b8500
GeometryModeT RedRenderer::pcGetGeometryMode()
{
    return m_renderCaps.geometry;
}

// FUNCTION: SWBF2 0x006b8510
float RedRenderer::pcGetNearSceneEnd()
{
    return m_fNearSceneEnd;
}

// FUNCTION: SWBF2 0x006b8530
float RedRenderer::pcGetNearSceneStart()
{
    return m_fNearSceneStart;
}

// FUNCTION: SWBF2 0x006b8550
const RenderCapsT& RedRenderer::pcGetRenderCaps()
{
    return m_renderCaps;
}

// FUNCTION: SWBF2 0x006b8560
const RenderOptionsT& RedRenderer::pcGetRenderOptions()
{
    return m_renderOptions;
}

// FUNCTION: SWBF2 0x006b8570
RedTexture* RedRenderer::pcGetRenderTarget()
{
    return m_curRenderTarget;
}

 

static unsigned int CollectAdapterModes(unsigned int uiAdapter, unsigned int uiMinWidth,
                                        unsigned int uiMinHeight,
                                        DisplayLogic::DisplayModeRec* pRaw)
{
    PblList<D3DAdapterInfo>& adaptors = pcRedDeviceEnumerator::GetDeviceList();

    unsigned int uiFilled = 0;
    for (PblList<D3DAdapterInfo>::Itor adaptorIt = adaptors.Begin();
         adaptorIt != adaptors.End(); ++adaptorIt)
    {
        if (adaptorIt->AdapterOrdinal != (int)uiAdapter)
        {
            continue;
        }

        for (PblList<D3DDisplayMode>::Itor displayModeIt = adaptorIt->DisplayModeList.Begin();
             displayModeIt != adaptorIt->DisplayModeList.End(); ++displayModeIt)
        {
            D3DDISPLAYMODE& mode = displayModeIt->displayMode;

            if (mode.Width < uiMinWidth || mode.Height < uiMinHeight)
            {
                continue;
            }

            if (pRaw)
            {
                pRaw[uiFilled].w = mode.Width;
                pRaw[uiFilled].h = mode.Height;
                pRaw[uiFilled].refresh = mode.RefreshRate;
                pRaw[uiFilled].adapter = uiAdapter;
            }
            ++uiFilled;
        }
    }
    return uiFilled;
}

// FUNCTION: SWBF2 0x006b85a0
unsigned int RedRenderer::pcGetValidDisplayModes(unsigned int uiAdapter,
                                                 DisplayLogic::DisplayModeRec* pModes,
                                                 unsigned int uiMaxModes,
                                                 unsigned int uiMinWidth,
                                                 unsigned int uiMinHeight)
{
    if (!m_pD3D)
    {
        return 0;
    }

    unsigned int uiRaw = CollectAdapterModes(uiAdapter, uiMinWidth, uiMinHeight, 0);
    if (uiRaw == 0)
    {
        return 0;
    }

    DisplayLogic::DisplayModeRec* pRaw = new DisplayLogic::DisplayModeRec[uiRaw];
    CollectAdapterModes(uiAdapter, uiMinWidth, uiMinHeight, pRaw);
    unsigned int uiCount = DisplayLogic::BuildModeList(pRaw, uiRaw, uiAdapter, pModes, uiMaxModes);
    delete[] pRaw;
    return uiCount;
}

static DisplayLogic::PresentWatch sPresentWatch = {0, 0.0, false, false};
static LARGE_INTEGER sLastPresentTicks;
static unsigned int sWatchRefreshHz = 0;

static unsigned int WatchRefreshHz()
{
    if (g_bNoRender || RedRenderer::m_adaptorIdentifier.DeviceName[0] == 0)
    {
        return 0;
    }
    DEVMODEA dm;
    ZeroMemory(&dm, sizeof(dm));
    dm.dmSize = sizeof(dm);
    if (!EnumDisplaySettingsA(RedRenderer::m_adaptorIdentifier.DeviceName, ENUM_CURRENT_SETTINGS,
                              &dm))
    {
        return 0;
    }
    return dm.dmDisplayFrequency;
}

static void ResetPresentWatch()
{
    DisplayLogic::PresentWatchReset(sPresentWatch);
    sLastPresentTicks.QuadPart = 0;
    sWatchRefreshHz = WatchRefreshHz();
}

static bool SavedDesktopMode(unsigned int uiAdapter, DEVMODEA& dm)
{
    if (g_bNoRender || RedRenderer::m_pD3D == 0)
    {
        return false;
    }
    D3DADAPTER_IDENTIFIER9 id;
    memset(&id, 0, sizeof(id));
    if (RedRenderer::m_pD3D->GetAdapterIdentifier(uiAdapter, 0, &id) != D3D_OK)
    {
        return false;
    }
    id.DeviceName[sizeof(id.DeviceName) - 1] = '\0';
    ZeroMemory(&dm, sizeof(dm));
    dm.dmSize = sizeof(dm);
    if (EnumDisplaySettingsA(id.DeviceName, ENUM_REGISTRY_SETTINGS, &dm) && dm.dmPelsWidth &&
        dm.dmPelsHeight)
    {
        return true;
    }
    ZeroMemory(&dm, sizeof(dm));
    dm.dmSize = sizeof(dm);
    return EnumDisplaySettingsA(id.DeviceName, ENUM_CURRENT_SETTINGS, &dm) && dm.dmPelsWidth &&
           dm.dmPelsHeight;
}

void RedRenderer::pcGetAdapterDesktop(unsigned int uiAdapter, unsigned int& uiW,
                                      unsigned int& uiH)
{
    uiW = 0;
    uiH = 0;

    if (g_bNoRender)
    {
        return;
    }

    DEVMODEA dm;
    const bool bOwnExclusive = uiAdapter == gAdapter && m_pd3dDevice != 0 && !m_d3dpp.Windowed;
    if (bOwnExclusive && SavedDesktopMode(uiAdapter, dm))
    {
        uiW = dm.dmPelsWidth;
        uiH = dm.dmPelsHeight;
        return;
    }

    D3DDISPLAYMODE mode;
    memset(&mode, 0, sizeof(mode));
    if (m_pD3D && m_pD3D->GetAdapterDisplayMode(uiAdapter, &mode) == D3D_OK && mode.Width &&
        mode.Height)
    {
        uiW = mode.Width;
        uiH = mode.Height;
        return;
    }

    DisplayLogic::Rect monitor = {0, 0, 0, 0};
    DisplayLogic::Rect work = {0, 0, 0, 0};
    if (PcWindow::MonitorRectsFor(m_pD3D ? m_pD3D->GetAdapterMonitor(uiAdapter) : 0, monitor,
                                  work) &&
        monitor.r > monitor.l && monitor.b > monitor.t)
    {
        uiW = (unsigned int)(monitor.r - monitor.l);
        uiH = (unsigned int)(monitor.b - monitor.t);
    }
}

bool RedRenderer::pcRequestAdapter(unsigned int uiIndex)
{
    unsigned int uiCount = m_pD3D ? m_pD3D->GetAdapterCount() : 0;
    DisplayLogic::AdapterChoice choice = DisplayLogic::AdapterDecision(uiIndex, gAdapter, uiCount);
    if (!choice.bValid)
    {
        LOG(LogRender, Warning, "Display adapter=%u invalid count=%u, ignored", uiIndex,
            uiCount);
        PCCRASH_TEST_ONLY(pcCrash::NoteScenario(pcCrash::kScenarioAdapterInvalid, uiIndex));
        return false;
    }

    D3DADAPTER_IDENTIFIER9 id;
    memset(&id, 0, sizeof(id));
    if (m_pD3D->GetAdapterIdentifier(uiIndex, 0, &id) != D3D_OK)
    {
        memset(&id, 0, sizeof(id));
    }
    id.DeviceName[sizeof(id.DeviceName) - 1] = '\0';

    DisplayCfg::SetPendingAdapter(uiIndex, id.DeviceName);

    if (choice.bRestart)
    {
        LOG(LogRender, Inform, "Display adapter=%u pending, restart required", uiIndex);
    }
    else
    {
        LOG(LogRender, Inform, "Display adapter=%u pending, running adapter unchanged",
            uiIndex);
    }
    PCCRASH_TEST_ONLY(pcCrash::NoteScenario(pcCrash::kScenarioAdapterPending, uiIndex, choice.bRestart ? 0u : 1u));
    return choice.bRestart;
}

unsigned int RedRenderer::pcGetAdapterCount()
{
    return m_pD3D ? m_pD3D->GetAdapterCount() : 0;
}

unsigned int RedRenderer::pcGetRunningAdapter()
{
    return gAdapter;
}

bool RedRenderer::pcGetAdapterLabel(unsigned int uiIndex, char* pcOut, unsigned int uiSize)
{
    if (pcOut == 0 || uiSize == 0 || uiIndex >= pcGetAdapterCount())
    {
        return false;
    }

    unsigned int uiDisplay = 0;
    HMONITOR hMon = m_pD3D->GetAdapterMonitor(uiIndex);
    if (hMon)
    {
        MONITORINFOEXA info;
        memset(&info, 0, sizeof(info));
        info.cbSize = sizeof(info);
        if (GetMonitorInfoA(hMon, &info))
        {
            info.szDevice[sizeof(info.szDevice) - 1] = '\0';
            uiDisplay = DisplayLogic::DisplayNumberFromDeviceName(info.szDevice);
        }
    }

    unsigned int uiW = 0;
    unsigned int uiH = 0;
    pcGetAdapterDesktop(uiIndex, uiW, uiH);
    return DisplayLogic::MonitorLabel(uiIndex, uiDisplay, uiW, uiH, pcOut, uiSize);
}

void RedRenderer::pcGetMaxTextureSize(unsigned int& uiW, unsigned int& uiH)
{
    uiW = 0;
    uiH = 0;
    if (!m_pd3dDevice)
    {
        return;
    }
    D3DCAPS9 caps;
    memset(&caps, 0, sizeof(caps));
    if (SUCCEEDED(m_pd3dDevice->GetDeviceCaps(&caps)))
    {
        uiW = caps.MaxTextureWidth;
        uiH = caps.MaxTextureHeight;
    }
}

bool RedRenderer::pcMultiSampleSupported(unsigned int uiAdapter, D3DMULTISAMPLE_TYPE eType,
                                         unsigned long ulQuality, bool bWindowed)
{
    if (eType == D3DMULTISAMPLE_NONE || g_bNoRender || !m_pD3D)
    {
        return true;
    }
    unsigned int auiLevels[DisplayLogic::kMultisampleTypes];
    pcGetMultiSampleLevels(uiAdapter, bWindowed, auiLevels);
    return (unsigned int)eType < DisplayLogic::kMultisampleTypes &&
           ulQuality < auiLevels[eType];
}

void RedRenderer::pcGetMultiSampleLevels(unsigned int uiAdapter, bool bWindowed,
                                         unsigned int* auiLevels)
{
    if (!auiLevels)
    {
        return;
    }
    if (g_bNoRender || !m_pD3D)
    {
        DisplayLogic::FakeMultisampleLevels(auiLevels);
        return;
    }
    for (unsigned int uiType = 0; uiType < DisplayLogic::kMultisampleTypes; uiType++)
    {
        auiLevels[uiType] = 0;
    }
    for (unsigned int uiType = 1; uiType < DisplayLogic::kMultisampleTypes; uiType++)
    {
        DWORD dwColor = 0;
        DWORD dwDepth = 0;
        const D3DMULTISAMPLE_TYPE eType = (D3DMULTISAMPLE_TYPE)uiType;
        if (SUCCEEDED(m_pD3D->CheckDeviceMultiSampleType(uiAdapter, D3DDEVTYPE_HAL,
                                                         D3DFMT_A8R8G8B8, bWindowed, eType,
                                                         &dwColor)) &&
            SUCCEEDED(m_pD3D->CheckDeviceMultiSampleType(uiAdapter, D3DDEVTYPE_HAL,
                                                         D3DFMT_D24S8, bWindowed, eType,
                                                         &dwDepth)))
        {
            auiLevels[uiType] = (unsigned int)(dwColor < dwDepth ? dwColor : dwDepth);
        }
    }
}

bool RedRenderer::pcPresentThrottles()
{
    if (g_bNoRender || !m_pd3dDevice || sLastPresentTicks.QuadPart == 0)
    {
        return false;
    }
    LARGE_INTEGER now;
    LARGE_INTEGER freq;
    QueryPerformanceCounter(&now);
    QueryPerformanceFrequency(&freq);
    double dSince = 0.0;
    if (freq.QuadPart > 0)
    {
        dSince = (double)(now.QuadPart - sLastPresentTicks.QuadPart) / (double)freq.QuadPart;
    }
    return DisplayLogic::PresentThrottledNow(sPresentWatch, IsIconic(hGlobalWnd) == 0, dSince);
}

// FUNCTION: SWBF2 0x006b8680
void RedRenderer::pcGetViewport(RedViewport& rViewport)
{
    rViewport = RedRenderer::m_normalizedViewport;
}

// FUNCTION: SWBF2 0x006b88b0
void RedRenderer::pcRegisterResetFunction(void(__cdecl* pFunction)(ResetFlagsT))
{
    unsigned int uiCount = m_numResetFunctions;

    for (unsigned int i = 0; i < uiCount; ++i)
    {
        if (m_resetFunctions[i] == pFunction)
        {
            return;
        }
    }

    if (uiCount >= 100)
    {
        static bool sbFullLogged = false;
        if (!sbFullLogged)
        {
            sbFullLogged = true;
            LOG(LogRender, Error, "Reset callbacks full at %u, registration dropped", 100u);
        }
        return;
    }

    m_resetFunctions[uiCount] = pFunction;
    ++m_numResetFunctions;
}

// FUNCTION: SWBF2 0x006b9f50
void RedRenderer::pcUnregisterResetFunction(void(__cdecl* pFunction)(ResetFlagsT))
{
    unsigned int uiCount = m_numResetFunctions;

    for (unsigned int i = 0; i < uiCount; ++i)
    {
        if (m_resetFunctions[i] == pFunction)
        {
            m_numResetFunctions = --uiCount;
            m_resetFunctions[i] = m_resetFunctions[uiCount];
            return;
        }
    }
}

// GLOBAL: SWBF2 0x007de2a0
// RedRenderer::sLightingEnable
bool RedRenderer::sLightingEnable = true;
// GLOBAL: SWBF2 0x007fa025
// RedRenderer::m_bStencilShadowZFail
bool RedRenderer::m_bStencilShadowZFail;
// GLOBAL: SWBF2 0x007fa026
// RedRenderer::m_bScreenSpaceShadows
bool RedRenderer::m_bScreenSpaceShadows;
// GLOBAL: SWBF2 0x007fa028
// RedRenderer::m_fStencilShadowLength
float RedRenderer::m_fStencilShadowLength;
// GLOBAL: SWBF2 0x007fa048
// RedRenderer::m_iImmediateMode
int RedRenderer::m_iImmediateMode;
// GLOBAL: SWBF2 0x007fa04c
// RedRenderer::m_uiCurMatrixPoolOffset
unsigned int RedRenderer::m_uiCurMatrixPoolOffset;
// GLOBAL: SWBF2 0x007fa050
// RedRenderer::m_curRenderItemOffset
unsigned int RedRenderer::m_curRenderItemOffset;
// GLOBAL: SWBF2 0x007f58e0
// RedRenderer::m_camera
RedCamera* RedRenderer::m_camera;
// GLOBAL: SWBF2 0x007fbe74
// RedRenderer::m_pLightingState
RedLightingState* RedRenderer::m_pLightingState;
// GLOBAL: SWBF2 0x007fbeac
// RedRenderer::m_pmObjWorldPrev
const PblMatrix* RedRenderer::m_pmObjWorldPrev;
// GLOBAL: SWBF2 0x007fbeb0
// RedRenderer::m_pmBoneMatricesPrev
const PblMatrix* RedRenderer::m_pmBoneMatricesPrev;
// GLOBAL: SWBF2 0x007fbeb4
// RedRenderer::m_pPrimPrev
const pcRedPrimitive* RedRenderer::m_pPrimPrev;
// GLOBAL: SWBF2 0x007fbeb8
// RedRenderer::m_pLightingStatePrev
const RedLightingState* RedRenderer::m_pLightingStatePrev;

// SYNTHETIC: SWBF2 0x00407610
// `dynamic initializer for 'RedRenderer::m_mView''

// GLOBAL: SWBF2 0x008eecd0
// RedRenderer::m_mView
__declspec(align(16)) PblMatrix RedRenderer::m_mView;

// SYNTHETIC: SWBF2 0x004075e0
// `dynamic initializer for 'RedRenderer::m_mProjection''

// GLOBAL: SWBF2 0x0086ac90
// RedRenderer::m_mProjection
PblMatrix RedRenderer::m_mProjection;
// SYNTHETIC: SWBF2 0x00407620
// `dynamic initializer for 'RedRenderer::m_mViewProjection''

// GLOBAL: SWBF2 0x008eed20
// RedRenderer::m_mViewProjection
PblMatrix RedRenderer::m_mViewProjection;
// SYNTHETIC: SWBF2 0x004075f0
// `dynamic initializer for 'RedRenderer::m_mProjectionTemp''

// GLOBAL: SWBF2 0x0086acd0
// RedRenderer::m_mProjectionTemp
PblMatrix RedRenderer::m_mProjectionTemp;

// SYNTHETIC: SWBF2 0x00407640
// `dynamic initializer for 'RedRenderer::m_nearSceneFadeTexTransform''

// GLOBAL: SWBF2 0x008bef10
// RedRenderer::m_nearSceneFadeTexTransform
PblMatrix RedRenderer::m_nearSceneFadeTexTransform;

// SYNTHETIC: SWBF2 0x004075b0
// `dynamic initializer for 'RedRenderer::m_colorFog''

// GLOBAL: SWBF2 0x007fbec4
// RedRenderer::m_colorFog
RedColor RedRenderer::m_colorFog = RedColor::BLACK;
int GetPhasePass_(RenderPhaseT ePhase);
unsigned int GetShaderID_(const pcRedShader* pShader, const RenderItem* pItem, unsigned int uiPass);

 

// FUNCTION: SWBF2 0x006b88f0
void RedRenderer::pcRenderPrimitive(pcRedPrimitive* pPrim, pcRedShader* pShader,
                                    const PblMatrix& mWorld, const RedColor& tweakColor,
                                    unsigned int uiFlags, const PblMatrix* pBoneMatrices,
                                    unsigned int uiNumBoneMatrices,
                                    RedShadingState* pShadingState)
{

    if (!sLightingEnable)
    {
        uiFlags |= 0x10;
    }

    if (m_curRenderItemOffset >= 0x128c)
    {
        return;
    }

    unsigned int uiRVF = pPrim->m_vertexFormat->m_uiVertexBufferRVF;
    RenderItem* pItem = &m_renderItemPool[m_curRenderItemOffset++];

    pItem->pVisibilityQuery = 0;
    pItem->pRootShader = pShader;
    pItem->pRootShader->AddRef();
    pItem->uiShaderState = 0;
    pItem->pPrim = pPrim;
    pItem->pPrim->AddRef();

    int iSavedMatrixOffset = m_uiCurMatrixPoolOffset;
    if (!(uiFlags & 0x1000000) &&
        (&mWorld < &m_amMatrixPool[0] || &mWorld >= &m_amMatrixPool[3062]))
    {

        pItem->pmObjWorld = (PblMatrix*)AllocMatrixInCache(mWorld);
    }
    else
    {
        pItem->pmObjWorld = (PblMatrix*)&mWorld;
    }

    pItem->tweakColor = tweakColor;
    pItem->pShadingState = pShadingState;
    if (pItem->pShadingState)
    {
        pItem->pShadingState->AddRef();
    }
    pItem->flags = uiFlags;
    if (m_bStencilShadowZFail)
    {
        pItem->flags = uiFlags | 0x400;
    }
    pItem->pBoneMatrices = (PblMatrix*)pBoneMatrices;
    pItem->numBoneMatrices = (unsigned short)uiNumBoneMatrices;

    unsigned int uiEnvState = 0;
    if (uiFlags & 0x10)
    {
        pItem->pLightingState = (uiRVF & 0x100) ? &m_aLightingStatePool[2048]
                                                : &m_aLightingStatePool[2049];
    }
    else
    {
        RedLightingState* pLightingState = m_pLightingState;
        pItem->pLightingState = pLightingState;
        if (uiRVF & 0x20)
        {
            uiEnvState = 0x10;
            if (pLightingState->pSpotLights[0])
            {
                uiEnvState = 0x14;
                if (pLightingState->pOmniLights[1])
                {
                    uiEnvState = 0x16;
                }
                else if (pLightingState->pOmniLights[0])
                {
                    uiEnvState = 0x15;
                }
            }
            else if (pLightingState->pOmniLights[0])
            {
                if (pLightingState->pOmniLights[2])
                {
                    uiEnvState = 0x13;
                }
                else
                {
                    uiEnvState = pLightingState->pOmniLights[1] ? 0x12 : 0x11;
                }
            }
        }
    }
    pItem->uiEnvState = uiEnvState;
    pItem->fStencilShadowLength = m_fStencilShadowLength;
    pItem->uiCurrentShader = 0;
    pItem->uiShaderChainSize = pItem->pRootShader->GetShaderChain(pItem->pShaderChain, 3, pItem);
    for (unsigned short i = 0; i < pItem->uiShaderChainSize; ++i)
    {
        pItem->pShaderChain[i]->AddRef();
    }

    pcRedShader* pCurShader = pItem->pShaderChain[pItem->uiCurrentShader];
    if (!pCurShader)
    {
        return;
    }

    unsigned int uiState = (pCurShader->*(pCurShader->GetStateFunc))(pItem);
    if (!pCurShader->AcceptState(uiState))
    {
        pItem->Free();
        --m_curRenderItemOffset;
        m_uiCurMatrixPoolOffset = iSavedMatrixOffset;
        return;
    }
    pItem->uiShaderState = uiState;
    if (uiFlags & 0x200)
    {
        internalRenderImmediate(pItem);
        --m_curRenderItemOffset;
        m_uiCurMatrixPoolOffset = iSavedMatrixOffset;
        m_pmBoneMatricesPrev = 0;
        m_pmObjWorldPrev = 0;
        m_pPrimPrev = 0;
        m_pLightingStatePrev = 0;
        return;
    }

    int phase = pCurShader->GetRenderPhase(pItem, 0);
    unsigned int uiPassCaps = pCurShader->GetShaderDef()->m_states[uiState].pass[0].uiPassCaps;
    RenderSortKey key;
    key.id = 0;

    if (phase != 0x10 && phase != 0x20 && phase != 2)
    {
        if (phase == 1)
        {
            unsigned int uiItemFlags = pItem->flags;
            if (uiItemFlags & 0x10000000)
            {
                phase = 1;
            }
            else if (uiItemFlags & 8)
            {
                phase = 8;
            }
            else if (m_bScreenSpaceShadows)
            {
                unsigned int uiZState = pItem->pRootShader->GetZPrepassState();
                if (uiZState != (unsigned int)-1 && m_systemShaders[SYSTEM_SHADER_ZPREPASS]->AcceptState(uiZState))
                {
                    unsigned int uiZPassCaps = m_systemShaders[SYSTEM_SHADER_ZPREPASS]->GetPassCaps(uiZState, 0);
                    unsigned char low = (unsigned char)internalGetTransformAndLightingID(
                        uiRVF, uiEnvState, uiZPassCaps);
                    key.opaque.material =
                        ((GetShaderID_(m_systemShaders[SYSTEM_SHADER_ZPREPASS], pItem, uiZState) & 0xff) << 8) | low;
                    if (m_iImmediateMode == 1)
                    {

                        IDirect3DQuery9* pQuery = internalGetD3DVisibilityQuery();
                        pItem->pVisibilityQuery = pQuery;
                        if (!pQuery)
                        {
                            internalRenderZPrepassProg1(
                                pItem, key.opaque.material);
                        }
                        else
                        {
                            dx::StateManager_DX::GetInstance().IssueQuery(pQuery, D3DISSUE_BEGIN);
                            internalRenderZPrepassProg1(
                                pItem, key.opaque.material);
                            dx::StateManager_DX::GetInstance().IssueQuery(pItem->pVisibilityQuery, D3DISSUE_END);
                        }
                    }
                    else
                    {
                        SortHeap* bucket =
                            &m_opaqueQueues._elements[GetPhasePass_(RENDERPHASE_OPAQUE)];
                        if (bucket->_numElements > 0x2000000)
                        {
                            return;
                        }
                        pItem->flags |= 0x1000;
                        bucket->Push(pItem, ~key.id);
                        if (m_iImmediateMode && bucket->_numElements >= m_iImmediateMode)
                        {
                            pcFlush(0x80000001);
                        }
                    }
                    pItem->flags |= 0x20;
                    phase = 8;
                }
            }
            else if (m_iImmediateMode == 1)
            {
                internalRenderImmediate(pItem);
                --m_curRenderItemOffset;
                m_pmBoneMatricesPrev = 0;
                m_pmObjWorldPrev = 0;
                m_pPrimPrev = 0;
                m_pLightingStatePrev = 0;
                m_uiCurMatrixPoolOffset = iSavedMatrixOffset;
                return;
            }
        }

        key.opaque.material =
            ((GetShaderID_(pCurShader, pItem, uiState) & 0xff) << 8) |
            (unsigned char)internalGetTransformAndLightingID(uiRVF, uiEnvState, uiPassCaps);

        if (phase != 4 && m_iImmediateMode == 0 &&
            &mWorld != &gMatrixIdentity)
        {
            PblVector3 vCenter = (pPrim->m_bbox.GetMin() + pPrim->m_bbox.GetMax()) * 0.5f;
            PblVector3 vView = mWorld.ApplyTransform(vCenter);

            const PblMatrix& mView = m_mView;
            float fDistance = vView.x * mView.m[0][2] + vView.y * mView.m[1][2] +
                              vView.z * mView.m[2][2] + mView.m[3][2];
            RedCamera* pCamera = m_camera;
            float fNear = pCamera->_fNear;
            float fFar = pCamera->_fFar;
            unsigned int uiDepth;
            if (fNear >= fDistance)
            {
                uiDepth = 0;
            }
            else if (fDistance >= fFar)
            {
                uiDepth = 0x1fff;
            }
            else
            {
                uiDepth = (unsigned int)((fDistance - fNear) * 8191.0f / (fFar - fNear));
            }
            key.opaque.depth = uiDepth;
        }
    }
    else
    {
        key.translucent.material =
            ((pCurShader->GetID(uiState) & 0xff) << 8) |
            (unsigned char)internalGetTransformAndLightingID(uiRVF, uiEnvState, uiPassCaps);
        key.translucent.translucent = 1;

        unsigned int hidden = uiFlags & 0x10000000;
        if (hidden)
        {
            phase = 2;
        }

        if (uiFlags & 0x8000000)
        {
            key.translucent.depth = 0x7ff;
            key.translucent.pass = 2;

            unsigned int uiZState = pItem->pRootShader->GetZPrepassState();
            const bool bZStateAccepted = m_systemShaders[SYSTEM_SHADER_ZPREPASS]->AcceptState(uiZState);
            const bool bZPrepassPoolHasRoom = PoolMath::RenderItemHasRoom(m_curRenderItemOffset, 0x128c);
            if (bZStateAccepted && bZPrepassPoolHasRoom)
            {
                unsigned int uiZPassCaps =
                    m_systemShaders[SYSTEM_SHADER_ZPREPASS]->GetShaderDef()->m_states[uiZState].pass[0].uiPassCaps;
                unsigned int copyCount = m_curRenderItemOffset;
                RenderItem* pCopy = &m_renderItemPool[copyCount];
                m_curRenderItemOffset = copyCount + 1;
                *pCopy = *pItem;
                pCopy->pPrim->AddRef();
                if (pCopy->pShadingState)
                {
                    pCopy->pShadingState->AddRef();
                }
                pCopy->pRootShader = pItem->pRootShader;
                pCopy->pRootShader->AddRef();
                pCopy->pShaderChain[0] = m_systemShaders[SYSTEM_SHADER_ZPREPASS];
                pCopy->pShaderChain[0]->AddRef();
                pCopy->uiShaderChainSize = 1;
                pCopy->uiCurrentShader = 0;
                pCopy->uiShaderState = uiZState;
                pCopy->flags |= 0x10;
                pCopy->pLightingState = &m_aLightingStatePool[2049];

                unsigned char copyLow =
                    (unsigned char)internalGetTransformAndLightingID(uiRVF, uiEnvState, uiZPassCaps);
                RenderSortKey copyKey;
                copyKey.id = 0;
                copyKey.translucent.material =
                    ((GetShaderID_(pCopy->pShaderChain[pCopy->uiCurrentShader], pCopy,
                                   pCopy->uiShaderState) &
                      0xff)
                     << 8) |
                    copyLow;
                copyKey.translucent.depth = 0x7ff;
                copyKey.translucent.pass = 2;
                copyKey.translucent.translucent = 1;

                m_preShadowTransparentItems.Push(pCopy, ~copyKey.id);
            }
            else if (bZStateAccepted)
            {
                ensure(bZPrepassPoolHasRoom);
            }
        }
        else if ((uiFlags & 0x20000000) &&
                 pItem->pRootShader->SortAsZWritingTransparent())
        {
            if (hidden)
            {
                key.translucent.pass = 1;
            }
        }
        else if (hidden)
        {
            key.translucent.pass = 2;
        }
        else
        {
            key.translucent.pass = 3;
        }
    }

    int firstIndex = GetPhasePass_(RENDERPHASE_OPAQUE);
    SortHeap* buckets = m_opaqueQueues._elements;
    SortHeap* first = &buckets[firstIndex];
    SortHeap* fourth = &buckets[GetPhasePass_(RENDERPHASE_SHADOW)];
    SortHeap* eighth = &buckets[GetPhasePass_(RENDERPHASE_POSTSHADOW)];

    TransparentHeap<RenderItem*, unsigned int>* list;
    switch (phase)
    {
    case 1:
        if (first->_numElements > 0x2000000)
        {
            return;
        }
        first->Push(pItem, ~key.id);
        if (m_iImmediateMode && first->_numElements >= m_iImmediateMode)
        {
            pcFlush(0x80000001);
        }
        return;
    case 2:
        if (m_preShadowTransparentItems.m_iCount > m_preShadowTransparentItems.m_iMaxSize)
        {
            return;
        }
        list = &m_preShadowTransparentItems;
        break;
    case 4:
        if (fourth->_numElements > 0x2000000)
        {
            return;
        }
        fourth->Push(pItem, ~key.id);
        return;
    case 8:
        if (eighth->_numElements > 0x2000000)
        {
            return;
        }
        eighth->Push(pItem, ~key.id);
        return;
    case 32:
        if (m_posttransparentItems.m_iCount > m_posttransparentItems.m_iMaxSize)
        {
            return;
        }
        list = &m_posttransparentItems;
        break;
    default:
        if (m_transparentItems.m_iCount > m_transparentItems.m_iMaxSize)
        {
            return;
        }
        list = &m_transparentItems;
        break;
    }

    list->Push(pItem, ~key.id);
}

template <class ITEM, class KEY>
inline TransparentHeap<ITEM, KEY>::TransparentHeap(unsigned int uiMaxSize)
{
    InitNodePool(uiMaxSize);
    globalPass_ = 0;
}

template <class ITEM, class KEY>
inline TransparentHeap<ITEM, KEY>::~TransparentHeap()
{
    delete[] m_aNodePool;
}

// FUNCTION: SWBF2 0x006b21f0
template <class ITEM, class KEY>
void TransparentHeap<ITEM, KEY>::InitNodePool(unsigned int uiMaxSize)
{
    m_iMaxSize = uiMaxSize;
    delete[] m_aNodePool;
    m_aNodePool = new Node[m_iMaxSize];
    m_pFirstFreeNode = m_aNodePool;

    for (int i = 0; i < m_iMaxSize - 1; ++i)
    {
        m_aNodePool[i].pNext = &m_aNodePool[i + 1];
    }

    m_aNodePool[m_iMaxSize - 1].pNext = 0;
}

extern bool g_bNoRender;
extern bool sWaitForFrameQuery;

static_assert(DisplayLogic::kIntervalDefault == D3DPRESENT_INTERVAL_DEFAULT, "interval default");
static_assert(DisplayLogic::kIntervalTwo == D3DPRESENT_INTERVAL_TWO, "interval two");
static_assert(DisplayLogic::kIntervalImmediate == D3DPRESENT_INTERVAL_IMMEDIATE, "interval immediate");

static_assert(sizeof(RedLightData) == sizeof(D3DLIGHT9), "light size");
static_assert(offsetof(RedLightData, Type) == offsetof(D3DLIGHT9, Type), "light Type");
static_assert(offsetof(RedLightData, Diffuse) == offsetof(D3DLIGHT9, Diffuse), "light Diffuse");
static_assert(offsetof(RedLightData, Specular) == offsetof(D3DLIGHT9, Specular), "light Specular");
static_assert(offsetof(RedLightData, Ambient) == offsetof(D3DLIGHT9, Ambient), "light Ambient");
static_assert(offsetof(RedLightData, Position) == offsetof(D3DLIGHT9, Position), "light Position");
static_assert(offsetof(RedLightData, Direction) == offsetof(D3DLIGHT9, Direction), "light Direction");
static_assert(offsetof(RedLightData, Range) == offsetof(D3DLIGHT9, Range), "light Range");
static_assert(offsetof(RedLightData, Falloff) == offsetof(D3DLIGHT9, Falloff), "light Falloff");
static_assert(offsetof(RedLightData, Attenuation0) == offsetof(D3DLIGHT9, Attenuation0),
              "light Attenuation0");
static_assert(offsetof(RedLightData, Attenuation1) == offsetof(D3DLIGHT9, Attenuation1),
              "light Attenuation1");
static_assert(offsetof(RedLightData, Attenuation2) == offsetof(D3DLIGHT9, Attenuation2),
              "light Attenuation2");
static_assert(offsetof(RedLightData, Theta) == offsetof(D3DLIGHT9, Theta), "light Theta");
static_assert(offsetof(RedLightData, Phi) == offsetof(D3DLIGHT9, Phi), "light Phi");
static_assert(sizeof(RedLightType) == sizeof(D3DLIGHTTYPE), "light type size");
static_assert(RED_LIGHT_POINT == D3DLIGHT_POINT, "light point");
static_assert(RED_LIGHT_SPOT == D3DLIGHT_SPOT, "light spot");
static_assert(RED_LIGHT_DIRECTIONAL == D3DLIGHT_DIRECTIONAL, "light directional");
static_assert(RED_LIGHT_FORCE_DWORD == D3DLIGHT_FORCE_DWORD, "light force dword");
static_assert(sizeof(RedGammaRamp) == sizeof(D3DGAMMARAMP), "gamma ramp size");
static_assert(offsetof(RedGammaRamp, red) == offsetof(D3DGAMMARAMP, red), "gamma ramp red");
static_assert(offsetof(RedGammaRamp, green) == offsetof(D3DGAMMARAMP, green), "gamma ramp green");
static_assert(offsetof(RedGammaRamp, blue) == offsetof(D3DGAMMARAMP, blue), "gamma ramp blue");

static unsigned long sPresentIntervals = 0;
static bool sbWarnedVsyncFallback = false;

static void NoteVsyncFallback(bool bFellBack)
{
    if (bFellBack && !sbWarnedVsyncFallback)
    {
        LOG(LogRender, Warning, "vsync: requested interval not supported here, using on");
    }
    sbWarnedVsyncFallback = bFellBack;
}

static unsigned int ResolveInterval(bool bProfile, bool bWindowed, bool bWarn)
{
    bool bFellBack = false;
    const unsigned int uiInterval = DisplayLogic::ResolveVsyncInterval(
        DisplayLogic::EffectiveVsync((DisplayCfg::gDisplay.uiSet & DisplayCfg::kVsync) != 0,
                                     DisplayCfg::gDisplay.uiVsync, bProfile),
        sPresentIntervals, bWindowed, &bFellBack);
    if (bWarn)
    {
        NoteVsyncFallback(bFellBack);
    }
    return uiInterval;
}

// GLOBAL: SWBF2 0x007f5948
IDirect3D9* RedRenderer::m_pD3D;
// GLOBAL: SWBF2 0x007f594c
IDirect3DDevice9* RedRenderer::m_pd3dDevice;
// GLOBAL: SWBF2 0x007f5ecc
D3DPRESENT_PARAMETERS RedRenderer::m_d3dpp;
D3DPRESENT_PARAMETERS RedRenderer::m_d3dppLast;
DisplayLogic::DisplayMode RedRenderer::m_displayMode = DisplayLogic::kModeFullscreen;
DisplayLogic::DisplayMode RedRenderer::m_displayModeLast = DisplayLogic::kModeFullscreen;
unsigned int RedRenderer::m_clientW = 0;
unsigned int RedRenderer::m_clientH = 0;
unsigned int RedRenderer::m_clientWLast = 0;
unsigned int RedRenderer::m_clientHLast = 0;
bool RedRenderer::m_bResourcesReleased = true;
static bool sInReset;
static unsigned int sDisplayGeneration;
static unsigned int sDisplayGenW;
static unsigned int sDisplayGenH;
// GLOBAL: SWBF2 0x007f5f28
// RedRenderer::m_resetFunctions
void(__cdecl* RedRenderer::m_resetFunctions[100])(ResetFlagsT);
// GLOBAL: SWBF2 0x007f60b8
unsigned int RedRenderer::m_numResetFunctions;
// GLOBAL: SWBF2 0x007f5a80
D3DADAPTER_IDENTIFIER9 RedRenderer::m_adaptorIdentifier;
// GLOBAL: SWBF2 0x007f5950
D3DCAPS9 RedRenderer::m_deviceCaps;
// GLOBAL: SWBF2 0x007f5f08
RenderCapsT RedRenderer::m_renderCaps;

// GLOBAL: SWBF2 0x007f5934
PblTimeBase* RedRenderer::m_pTimeBase;

// GLOBAL: SWBF2 0x007de300

RenderOptionsT RedRenderer::m_renderOptions;

// GLOBAL: SWBF2 0x007fa034
RedTexture* RedRenderer::m_buffers[3];
// GLOBAL: SWBF2 0x007fbe78
pcRedShader* RedRenderer::m_systemShaders[6];
// GLOBAL: SWBF2 0x007f5f04
IDirect3DQuery9* RedRenderer::m_pd3dQuery;

// GLOBAL: SWBF2 0x007de2a4
float RedRenderer::m_lightingScale = 1.0f;
// GLOBAL: SWBF2 0x007de2a8
float RedRenderer::m_shadowIntensity = 1.0f;
// GLOBAL: SWBF2 0x007f592c
int RedRenderer::m_frameNumber;
// GLOBAL: SWBF2 0x007f58e7
bool RedRenderer::m_bFogEnable;
// GLOBAL: SWBF2 0x007fa054
unsigned int RedRenderer::m_uiCurLightingStatePoolOffset;

// GLOBAL: SWBF2 0x0086ac70
RedColor RedRenderer::m_lightingScaleColor;

// SYNTHETIC: SWBF2 0x00408c60
// PblMath::`dynamic initializer for 'fOneOverHalfPi''

// SYNTHETIC: SWBF2 0x00408c80
// PblMath::`dynamic initializer for 'fOneOverTwoPi''

static void ApplyCurrentMode(bool bMinimized)
{
    if (g_bNoRender)
    {
        return;
    }
    unsigned int uiClientW = RedRenderer::m_d3dpp.BackBufferWidth;
    unsigned int uiClientH = RedRenderer::m_d3dpp.BackBufferHeight;
    if (RedRenderer::m_displayMode != DisplayLogic::kModeFullscreen && RedRenderer::m_clientW &&
        RedRenderer::m_clientH)
    {
        uiClientW = RedRenderer::m_clientW;
        uiClientH = RedRenderer::m_clientH;
    }
    HMONITOR hMon = RedRenderer::m_pD3D ? RedRenderer::m_pD3D->GetAdapterMonitor(gAdapter) : 0;
    PcWindow::ApplyWindowMode(RedRenderer::m_displayMode, uiClientW, uiClientH, hMon, bMinimized);
}

static void NoteInitApplied(bool bApplied);

// FUNCTION: SWBF2 0x006b1a90
void RedRenderer::Init()
{
    static bool sbLoggedPacing = false;
    if (!sbLoggedPacing)
    {
        sbLoggedPacing = true;
        const unsigned long ulInterval = m_d3dpp.PresentationInterval;
        const char* pcVsync = ulInterval == D3DPRESENT_INTERVAL_IMMEDIATE
                                  ? "off"
                                  : (ulInterval == D3DPRESENT_INTERVAL_TWO ? "half" : "on");
        LOG(LogRender, Inform, "Pacing fps=%u vsync=%s interval=0x%08X waitquery=%d timer=%s",
            DisplayCfg::gDisplay.uiFps, pcVsync, ulInterval, sWaitForFrameQuery ? 1 : 0,
            FrameLimiter::KindName(FrameLimiter::Kind()));
    }

    WINDOWPLACEMENT wndpl;
    wndpl.length = sizeof(wndpl);
    GetWindowPlacement(hGlobalWnd, &wndpl);

    bool bMinimized;
    if (wndpl.showCmd == 6 || wndpl.showCmd == 2)
    {
        bMinimized = true;
    }
    else
    {
        bMinimized = false;
        if (wndpl.showCmd == 7)
        {
            bMinimized = true;
        }
    }

    dx::StateManager_DX::CreateInstance(m_pd3dDevice);

    RedShadingState::sMemoryPool.Setup(0x10, RedShadingState::sMemoryPool.mSize,
                                       RedShadingState::sMemoryPool.mGrow);
    RedShadingPose::Entry::sMemoryPool.Setup(0x100, RedShadingPose::Entry::sMemoryPool.mSize,
                                             RedShadingPose::Entry::sMemoryPool.mGrow);
    RedOmniLight::sMemoryPool.Setup(0x80, RedOmniLight::sMemoryPool.mSize,
                                    RedOmniLight::sMemoryPool.mGrow);

    ApplyCurrentMode(bMinimized);

    static bool sbStartupResetDone = false;
    const DisplayLogic::ResetBounds& bounds =
        sbStartupResetDone ? DisplayLogic::kRuntimeBounds : DisplayLogic::kStartupBounds;
    ResetScriptInit();

    HRESULT hr;
    unsigned int uiFailures = 0;
    unsigned int uiAttempts = 0;
    bool bRevertUsed = false;
    bool bReverted = false;
    DWORD dwStart = ResetClock();
    const bool bWasLoading = gLoading;
    gLoading = true;

    for (;;)
    {
        unsigned int uiElapsed = ResetClock() - dwStart;
        const bool bRevertAvailable =
            !bRevertUsed && memcmp(&m_d3dpp, &m_d3dppLast, sizeof(m_d3dpp)) != 0;
        hr = m_pd3dDevice->TestCooperativeLevel();
        DisplayLogic::ResetAction eAction =
            DisplayLogic::CoopStep(hr, uiElapsed, bounds);

        D3DPRESENT_PARAMETERS pp = m_d3dpp;
        if (eAction == DisplayLogic::kResetNow)
        {
            sInReset = true;
            hr = m_pd3dDevice->Reset(&pp);
            sInReset = false;
            ++uiAttempts;
            if (FAILED(hr))
            {
                ++uiFailures;
                if (uiAttempts == 1)
                {
                    LOG(LogRender, Warning, "Reset failed hr=0x%08X, waiting", (unsigned int)hr);
                    PCCRASH_TEST_ONLY(pcCrash::NoteScenario(pcCrash::kScenarioResetFailed, (unsigned int)hr));
                }
            }
            uiElapsed = ResetClock() - dwStart;
            eAction = DisplayLogic::ResetStep(hr, uiFailures, uiElapsed, bRevertAvailable, bounds);
        }
        else if (eAction == DisplayLogic::kResetWait)
        {
            uiFailures = 0;
            bRevertUsed = false;
        }

        if (eAction == DisplayLogic::kResetDone)
        {
            m_d3dpp = pp;
            m_d3dppLast = m_d3dpp;
            m_displayModeLast = m_displayMode;
            m_clientWLast = m_clientW;
            m_clientHLast = m_clientH;
            NoteInitApplied(!bReverted);
            ResetPresentWatch();
            if (uiAttempts > 1)
            {
                LOG(LogRender, Inform, "Reset recovered after %u attempts", uiAttempts);
                PCCRASH_TEST_ONLY(pcCrash::NoteScenario(pcCrash::kScenarioResetRecovered, uiAttempts));
            }
            break;
        }
        else if (eAction == DisplayLogic::kResetRevert)
        {
            bRevertUsed = true;
            bReverted = true;
            LOG(LogRender, Warning,
                "Reset reverting asked=%ux%u windowed=%d used=%ux%u windowed=%d ms=%d q=%u",
                m_d3dpp.BackBufferWidth, m_d3dpp.BackBufferHeight, (int)m_d3dpp.Windowed,
                m_d3dppLast.BackBufferWidth, m_d3dppLast.BackBufferHeight,
                (int)m_d3dppLast.Windowed, (int)m_d3dpp.MultiSampleType,
                (unsigned int)m_d3dpp.MultiSampleQuality);
            m_d3dpp = m_d3dppLast;
            m_displayMode = m_displayModeLast;
            m_clientW = m_clientWLast;
            m_clientH = m_clientHLast;
            ApplyCurrentMode(bMinimized);
            uiFailures = 0;
            dwStart = ResetClock();
        }
        else if (eAction == DisplayLogic::kResetFatal)
        {
            LOG(LogRender, Fatal, "device reset failed");
            RedWarning::DialogBoxMessage("Device reset failed!");
            pcCrash::FatalReset(hr, uiFailures, uiElapsed);
            break;
        }
        else
        {
            PumpWaitingMessages();
            pcCrash::Tick();
            pcProgress::Step();
            Sleep(10);
        }
    }
    gLoading = bWasLoading;
    sbStartupResetDone = true;

    if (!bMinimized && !g_bNoRender)
    {
        ApplyCurrentMode(bMinimized);
#ifdef OPENSWBF2_TEST
        ShowWindow(hGlobalWnd, pcCrash::HandsOffRequested() ? SW_SHOWNOACTIVATE : SW_SHOWNORMAL);
#else
        ShowWindow(hGlobalWnd, SW_SHOWNORMAL);
#endif
    }

    if (!g_bNoRender)
    {
        dx::StateManager_DX::GetInstance().CreateQuery(D3DQUERYTYPE_EVENT, &m_pd3dQuery);
    }
    else
    {
        m_pd3dQuery = 0;
    }

    internalSetupCaps();

    D3DCAPS9 caps;
    m_pd3dDevice->GetDeviceCaps(&caps);

    const DisplayLogic::BufferSet kSizes =
        DisplayLogic::BufferSizes(m_d3dpp.BackBufferWidth, m_d3dpp.BackBufferHeight,
                                  caps.MaxTextureWidth, caps.MaxTextureHeight,
                                  m_renderCaps.nonpow2textures != 0);

    m_buffers[1] = new RedTexture(kSizes.akBuf[1].uiW, kSizes.akBuf[1].uiH, D3DFMT_A8R8G8B8, 1,
                                  D3DUSAGE_RENDERTARGET, D3DPOOL_DEFAULT, 0);
    m_buffers[0] = new RedTexture(kSizes.akBuf[0].uiW, kSizes.akBuf[0].uiH, D3DFMT_A8R8G8B8, 1,
                                  D3DUSAGE_RENDERTARGET, D3DPOOL_DEFAULT, 0);
    m_buffers[2] = new RedTexture(kSizes.akBuf[2].uiW, kSizes.akBuf[2].uiH, D3DFMT_A8R8G8B8, 1,
                                  D3DUSAGE_RENDERTARGET, D3DPOOL_DEFAULT, 0);
    sDisplayGenW = m_d3dpp.BackBufferWidth;
    sDisplayGenH = m_d3dpp.BackBufferHeight;

    RedRenderer::m_camera = 0;
    RedRenderer::m_frameNumber = 0;
    RedRenderer::m_fStencilShadowLength = 500.0f;
    RedRenderer::m_bStencilShadowZFail = true;
    memset(m_systemShaders, 0, sizeof(m_systemShaders));
    RedRenderer::m_bScreenSpaceShadows = false;
    RedRenderer::m_iImmediateMode = 0;
    RedRenderer::m_bFogEnable = false;
    RedRenderer::m_colorFog = RedColor::BLACK;

    internalResetState();
    m_bResourcesReleased = false;

    if (!g_bNoRender)
    {
        RedAutoSettings::DoAutoDetection();
    }

    pcRedVertexBuffer::Init();
    pcRedIndexBuffer::Init();
    pcRedShader::Init();

    RedRenderer::m_curRenderItemOffset = 0;
    RedRenderer::m_uiCurMatrixPoolOffset = 0;
    RedRenderer::m_uiCurLightingStatePoolOffset = 0;

    memset(&RedRenderer::m_aLightingStatePool[2048], 0, sizeof(RedLightingState));
    memset(&RedRenderer::m_aLightingStatePool[2049], 0, sizeof(RedLightingState));
    memset(&RedRenderer::m_aLightingStatePool[2050], 0, sizeof(RedLightingState));

    RedRenderer::m_aLightingStatePool[2048].ambientLight = RedAmbientLight::BLACK;
    RedRenderer::m_aLightingStatePool[2048].pDirectionalLights[0] = &RedDirectionalLight::BLACK;

    RedRenderer::m_aLightingStatePool[2049].ambientLight = RedAmbientLight::WHITE;
    RedRenderer::m_aLightingStatePool[2049].pDirectionalLights[0] = &RedDirectionalLight::BLACK;

    RedRenderer::m_pLightingState = &RedRenderer::m_aLightingStatePool[2048];

    m_lightingScale = 1.0f;
    m_lightingScaleColor = RedColor::WHITE;
    RedRenderer::m_shadowIntensity = 1.0f;

    m_systemShaders[0] = 0;

    m_systemShaders[SYSTEM_SHADER_ZPREPASS] = pcRedShader::Create(PblHash("zprepass"), 0x1002, 0, 0, 0,
                                             RedColor::WHITE, RedColor::BLACK,
                                             32.0f);
    m_systemShaders[2] = pcRedShader::Create(PblHash("pervertexdiffuselighting"),
                                             0, 0, 0, 0, RedColor::WHITE,
                                             RedColor::BLACK, 32.0f);
    m_systemShaders[3] = pcRedShader::Create(PblHash("perpixeldiffuselighting"),
                                             0, 0, 0, 0, RedColor::WHITE,
                                             RedColor::BLACK, 32.0f);
    m_systemShaders[4] = pcRedShader::Create(PblHash("specularlighting"),
                                             0, 0, 0, 0, RedColor::WHITE,
                                             RedColor::BLACK, 32.0f);
    m_systemShaders[5] = pcRedShader::Create(PblHash("normal"),
                                             0, 0, 0, 0, RedColor::WHITE,
                                             RedColor::BLACK, 32.0f);

    RedRenderer::internalInitOcclusionQuery();
}

// FUNCTION: SWBF2 0x006b2270
void RedRenderer::InitStatic()
{
    sWaitForFrameQuery = !DisplayCfg::gDisplay.bNoWaitQuery;
    sPresentIntervals = 0;

    if (!g_bNoRender)
    {
        m_pD3D = Direct3DCreate9(D3D_SDK_VERSION);
    }
    else
    {
        m_pD3D = CreateFakeD3D();
    }

    if (!m_pD3D)
    {
        LOG(LogRender, Fatal, "Cannot create Direct3D interface!");
        RedWarning::DialogBoxMessage("Cannot create Direct3D interface!");
        pcCrash::Exit(1);
    }

    pcRedDeviceEnumerator::Init(m_pD3D);
    pcRedDeviceEnumerator::Enumerate(8, 8, 24, 8);

    if (!g_bNoRender)
    {
        DisplayLogic::AdapterRec akAdapters[16];
        memset(akAdapters, 0, sizeof(akAdapters));
        unsigned int uiAdapters = 0;

        PblList<D3DAdapterInfo>& adapterList = pcRedDeviceEnumerator::GetDeviceList();
        for (PblList<D3DAdapterInfo>::Node* pAdapterNode = adapterList.GetFirst();
             pAdapterNode->_pObject != adapterList._head._pObject && uiAdapters < 16;
             pAdapterNode = pAdapterNode->_pNext)
        {
            akAdapters[uiAdapters].ordinal = pAdapterNode->_pObject->AdapterOrdinal;
            akAdapters[uiAdapters].name = pAdapterNode->_pObject->AdapterIdentifier.DeviceName;
            ++uiAdapters;
        }

        gAdapter = DisplayLogic::ResolveAdapter(
            DisplayCfg::gDisplay.uiAdapter,
            (DisplayCfg::gDisplay.uiCliMask & DisplayCfg::kAdapter) != 0,
            DisplayCfg::gDisplay.acAdapterName, akAdapters, uiAdapters, g_bNoRender);
    }

    if (!g_bNoRender)
    {
        RedVideoConfig::VidMode_Init(m_pD3D);
    }

    m_renderOptions.textureQuality = TEXTURE_QUALITY_COMPRESSED;
    m_renderOptions.textureDetail = QUALITY_HIGH;
    m_renderOptions.terrainQuality = QUALITY_HIGH;
    m_renderOptions.waterQuality = QUALITY_HIGH;
    m_renderOptions.particleQuality = QUALITY_HIGH;
    m_renderOptions.shadowQuality = QUALITY2_HIGH;
    m_renderOptions.specularQuality = QUALITY2_HIGH;

    m_renderOptions.bumpMapping = true;
    m_renderOptions.motionBlur = true;
    m_renderOptions.distortion = true;
    m_renderOptions.mGammaBrightness = 0.5f;
    m_renderOptions.mGammaContrast = 0.5f;
    m_renderOptions.mNearSceneFadeFactor = 0.5f;
    m_renderOptions.mFarSceneRangeFactor = 0.5f;

    m_numResetFunctions = 0;
    memset(m_resetFunctions, 0, sizeof(m_resetFunctions));

    memset(&m_d3dpp, 0, sizeof(m_d3dpp));
    m_d3dpp.Windowed = TRUE;
    m_d3dpp.BackBufferCount = 1;
    m_d3dpp.BackBufferWidth = 800;
    m_d3dpp.BackBufferHeight = 600;
    m_d3dpp.SwapEffect = D3DSWAPEFFECT_DISCARD;

    m_d3dpp.BackBufferFormat = D3DFMT_A8R8G8B8;
    m_d3dpp.EnableAutoDepthStencil = TRUE;
    m_d3dpp.AutoDepthStencilFormat = D3DFMT_D24S8;
    m_d3dpp.PresentationInterval = ResolveInterval(false, m_d3dpp.Windowed != FALSE, g_bNoRender);
    m_d3dpp.FullScreen_RefreshRateInHz = 0;
    m_d3dpp.MultiSampleType = D3DMULTISAMPLE_NONE;
    m_d3dpp.MultiSampleQuality = 0;

    HRESULT hr = D3D_OK;
    if (!g_bNoRender)
    {

        if (m_pD3D->CheckDeviceMultiSampleType(gAdapter, D3DDEVTYPE_HAL, D3DFMT_A8R8G8B8,
                                               TRUE, D3DMULTISAMPLE_NONE, 0)
            != D3D_OK)
        {
            m_d3dpp.MultiSampleType = D3DMULTISAMPLE_NONE;
            m_d3dpp.MultiSampleQuality = 0;
        }

        D3DCAPS9 caps;
        memset(&caps, 0, sizeof(caps));
        if (m_pD3D->GetDeviceCaps(gAdapter, D3DDEVTYPE_HAL, &caps) == D3D_OK)
        {
            sPresentIntervals = caps.PresentationIntervals;
        }
        m_d3dpp.PresentationInterval = ResolveInterval(false, m_d3dpp.Windowed != FALSE, true);
        DWORD dwBehaviorFlags = (caps.DevCaps & D3DDEVCAPS_HWTRANSFORMANDLIGHT)
                                    ? D3DCREATE_HARDWARE_VERTEXPROCESSING
                                    : D3DCREATE_SOFTWARE_VERTEXPROCESSING;

        hr = m_pD3D->CreateDevice(gAdapter, D3DDEVTYPE_HAL, hGlobalWnd, dwBehaviorFlags,
                                  &m_d3dpp, &m_pd3dDevice);

        HRESULT hrIdentifier = m_pD3D->GetAdapterIdentifier(gAdapter, 0, &m_adaptorIdentifier);
        if (hrIdentifier != D3D_OK)
        {
            LOG(LogRender, Fatal, "Get Adapter Identifier failed! Error: 0x%x", hrIdentifier);
            RedWarning::DialogBoxMessage("Get Adapter Identifier failed! Error: 0x%x",
                                         hrIdentifier);
            pcCrash::Exit(1);
        }
    }
    else
    {

        m_pd3dDevice = 0;
        m_pd3dDevice = CreateFakeDevice();
        memset(&m_adaptorIdentifier, 0, sizeof(m_adaptorIdentifier));
    }

    m_d3dppLast = m_d3dpp;
    m_displayModeLast = m_displayMode;
    m_clientWLast = m_clientW;
    m_clientHLast = m_clientH;

    if (m_pd3dDevice)
    {
        ApplyCurrentMode(false);
        ResetPresentWatch();
    }

    if (!m_pd3dDevice)
    {
        LOG(LogRender, Fatal, "Cannot create Direct3D device! Error: 0x%x", hr);
        RedWarning::DialogBoxMessage("Cannot create Direct3D device! Error: 0x%x", hr);

        pcCrash::Exit(1);
    }
}

// FUNCTION: SWBF2 0x006b2970
void RedRenderer::Read(PblFileChunk& chunk)
{
    if (!g_bNoRender && chunk._iId == CHUNK_ID('S', 'H', 'D', 'R'))
    {
        pcRedShader::Read(chunk);
    }
}

// FUNCTION: SWBF2 0x006b3480
void RedRenderer::SetCursorImage(RedTexture const* pTexture, unsigned int uiX,
                                unsigned int uiY)
{
    if (sInReset)
    {
        return;
    }
    pcSetCursorImage(pTexture, uiX, uiY);
}

// GLOBAL: SWBF2 0x007fbea8
// RedRenderer::internalRenderFunc
void(__cdecl* RedRenderer::internalRenderFunc)(RenderItem*, unsigned int, unsigned int);

// FUNCTION: SWBF2 0x006b6f70
void RedRenderer::internalSetupCaps()
{
    m_pd3dDevice->GetDeviceCaps(&m_deviceCaps);

    internalRenderFunc = internalRenderProg1;
    if (!RenderTier::AcceptCaps(m_deviceCaps.VertexShaderVersion, m_deviceCaps.PixelShaderVersion,
                                m_deviceCaps.MaxVertexShaderConst))
    {
        RedWarning::DialogBoxMessage("This graphics device does not support shader model 3 (vertex shader 0x%lx, "
                                     "pixel shader 0x%lx). The Direct3D 9 renderer needs it.",
                                     m_deviceCaps.VertexShaderVersion, m_deviceCaps.PixelShaderVersion);
        pcCrash::Exit(1);
    }
    m_renderCaps.pipeline = (PipelineT)RenderTier::PipelineFromCaps(m_deviceCaps.PixelShaderVersion);
    m_renderCaps.geometry = GEOMETRYMODE_COMPRESSED;
    m_renderCaps.skinning = SKINNING_HARDWARE;
    m_renderCaps.shadowVolume = SHADOWVOLUME_SOFTWARE_SKINNED;

    m_renderCaps.textureCaps = TEXTURE_CAPS_COMPRESSED;
    m_renderCaps.cubemaps = ((m_deviceCaps.TextureCaps >> 11) & 1) != 0;
    m_renderCaps.volumemaps = ((m_deviceCaps.TextureCaps >> 13) & 1) != 0;

    if (!(m_deviceCaps.TextureCaps & D3DPTEXTURECAPS_POW2))
    {
        m_renderCaps.nonpow2textures = TEXTURE_NONPOW2_ALWAYS;
    }
    else
    {
        m_renderCaps.nonpow2textures =
            (TextureNonPow2SupportT)((m_deviceCaps.TextureCaps >> 8) & 1);
    }

    RedVideoConfig::VidMode_ApplyRenderCapOverrides(m_renderCaps);
}

// FUNCTION: SWBF2 0x006b92b0
void RedRenderer::pcSetCursorImage(RedTexture const* pTexture, unsigned int uiX,
                                  unsigned int uiY)
{
    if (!pTexture)
    {
        return;
    }

    const unsigned int uiHeight = pTexture->m_uiHeight;
    const unsigned int uiWidth = pTexture->m_uiWidth;
    IDirect3DSurface9* pSurface = 0;
    ((IDirect3DTexture9*)pTexture->m_pTexture)->GetSurfaceLevel(0, &pSurface);

    if (uiX >= uiWidth)
    {
        uiX = uiWidth;
    }
    if (uiY >= uiHeight)
    {
        uiY = uiHeight;
    }

    m_pd3dDevice->SetCursorProperties(uiX, uiY, pSurface);

    pTexture->m_pTexture->Release();
}

void __cdecl PblTraceP(const char* Format, ...);

// FUNCTION: SWBF2 0x006b9310
void RedRenderer::pcSetDisplayMode(unsigned int uiWidth, unsigned int uiHeight,
                                   DisplayLogic::DisplayMode eMode, unsigned int uiClientW,
                                   unsigned int uiClientH, bool bVSync,
                                   D3DMULTISAMPLE_TYPE msType, unsigned long ulMSQuality)
{
    const bool bWindowed = DisplayLogic::D3DWindowed(eMode);
    m_displayMode = eMode;
    m_clientW = uiClientW;
    m_clientH = uiClientH;
    m_d3dpp.BackBufferWidth = uiWidth;
    m_d3dpp.Windowed = bWindowed ? TRUE : FALSE;
    m_d3dpp.BackBufferHeight = uiHeight;
    m_d3dpp.MultiSampleType = msType;
    m_d3dpp.MultiSampleQuality = ulMSQuality;
    m_d3dpp.Windowed = bWindowed;
    m_d3dpp.PresentationInterval = ResolveInterval(bVSync, bWindowed, true);

    m_d3dpp.FullScreen_RefreshRateInHz = 0;
    if (!bWindowed && !g_bNoRender)
    {
        const unsigned int uiCount =
            pcGetValidDisplayModes(gAdapter, 0, 0, 0, 0);
        if (uiCount)
        {
            DisplayLogic::DisplayModeRec* pList = new DisplayLogic::DisplayModeRec[uiCount];
            pcGetValidDisplayModes(gAdapter, pList, uiCount, 0, 0);
            unsigned int uiDesktopHz = 0;
            DEVMODEA dm;
            if (SavedDesktopMode(gAdapter, dm) && dm.dmDisplayFrequency > 1)
            {
                uiDesktopHz = dm.dmDisplayFrequency;
            }
            m_d3dpp.FullScreen_RefreshRateInHz = DisplayLogic::PickRefresh(
                pList, uiCount, uiWidth, uiHeight, DisplayCfg::gDisplay.uiRefresh, false,
                uiDesktopHz);
            delete[] pList;
        }
    }

    PblTraceP("pcSetDisplayMode- width: %d hieght: %d windowed: %d mstype: %d "
              "msquality: %d vsync: %d \n",
              uiWidth, uiHeight, bWindowed, msType, ulMSQuality, bVSync);
}

DisplayLogic::DisplayMode RedRenderer::GetDisplayMode()
{
    return m_displayMode;
}

void RedRenderer::pcSeedDisplayMode(DisplayLogic::DisplayMode eMode)
{
    m_displayMode = eMode;
    m_displayModeLast = eMode;
}

// FUNCTION: SWBF2 0x006b9540
void RedRenderer::pcSetRenderOptions(const RenderOptionsT& rOptions)
{
    m_renderOptions = rOptions;
}

// GLOBAL: SWBF2 0x00771d40
extern const int IS_VALID_RENDERSTATE[210];
const int IS_VALID_RENDERSTATE[210] = {
    1, 0, 0, 0, 0, 0, 0, 1, 1, 1, 0, 0, 0, 0, 1,
    1, 1, 0, 0, 1, 1, 0, 1, 1, 1, 1, 1, 1, 1, 1,
    0, 0, 0, 0, 1, 1, 1, 1, 1, 0, 1, 0, 1, 0, 0,
    0, 0, 1, 1, 0, 1, 0, 1, 1, 1, 1, 1, 1, 1, 1,
    1, 1, 1, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 1, 1, 1, 1, 1,
    1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1,
    1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1,
    1, 1, 1, 1, 1, 1, 1, 1, 1, 0, 1, 1, 1, 1, 1,
    1, 1, 1, 0, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 0,
    1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1,
    1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1,
    1, 0, 0, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1
};

// GLOBAL: SWBF2 0x00772088
extern const int IS_VALID_TEXTURESTAGESTATE[33];
const int IS_VALID_TEXTURESTAGESTATE[33] = {
    0, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 0, 1, 1, 1, 0,
    0, 0, 1
};

// GLOBAL: SWBF2 0x0077210c
extern const int IS_VALID_SAMPLERSTATE[14];
const int IS_VALID_SAMPLERSTATE[14] = {
    0, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1
};

// GLOBAL: SWBF2 0x007de2b1
bool stateManagerEnabled_ = true;

// GLOBAL: SWBF2 0x007fbe9c
int RedRenderer::m_PrevSortID;

// GLOBAL: SWBF2 0x007fbea0
pcRedShader* RedRenderer::m_pPrevShader;
// GLOBAL: SWBF2 0x007fbea4
int RedRenderer::m_uiPrevShaderState;
// GLOBAL: SWBF2 0x007f58e4
bool RedRenderer::m_bSetTransform_View;
// GLOBAL: SWBF2 0x007f58e5
bool RedRenderer::m_bSetTransform_Projection;

// GLOBAL: SWBF2 0x007f5910
float RedRenderer::m_screenOffsetX;
// GLOBAL: SWBF2 0x007f5914
float RedRenderer::m_screenOffsetY;

// GLOBAL: SWBF2 0x007fbd8c
int RedRenderer::m_bIsSetTransformViewUndo;
// GLOBAL: SWBF2 0x007fbe70
int RedRenderer::m_bIsSetTransformProjectionUndo;

// GLOBAL: SWBF2 0x007fbe90
const pcRedVertexShader* RedRenderer::m_curVertexShader;
// GLOBAL: SWBF2 0x007fbe94
const pcRedPixelShader* RedRenderer::m_curPixelShader;

// GLOBAL: SWBF2 0x007fbe98
const pcRedVertexFormat* RedRenderer::m_curFormat;

// GLOBAL: SWBF2 0x007de348 -- .data, and the image's 1,544 bytes there are zero

pcRedVertexShaderConstants RedRenderer::m_VSConstants = { { { { 0.0f, 0.0f, 0.0f, 0.0f } } }, 0x60, 0 };
// GLOBAL: SWBF2 0x007f58f8
D3DVIEWPORT9 RedRenderer::m_viewport;
// GLOBAL: SWBF2 0x007f5928
float RedRenderer::m_fMaxZDepth;
// GLOBAL: SWBF2 0x007f5930
float RedRenderer::m_screenAspectRatio;
// GLOBAL: SWBF2 0x007fa02c
IDirect3DSurface9* RedRenderer::m_pBackBufferSurface;
// GLOBAL: SWBF2 0x007fa030
IDirect3DSurface9* RedRenderer::m_pDepthSurface;
// GLOBAL: SWBF2 0x007fa040
RedTexture* RedRenderer::m_curRenderTarget;
// GLOBAL: SWBF2 0x007fa044
IDirect3DSurface9* RedRenderer::m_curDepthTarget;
// GLOBAL: SWBF2 0x007fa058
unsigned long RedRenderer::m_curRenderStateMode[210];
// GLOBAL: SWBF2 0x007fa3a0
RedTexture* RedRenderer::m_curSetTextures[8];
// GLOBAL: SWBF2 0x007fa3c0
unsigned long RedRenderer::m_curTextureStageState[8][33];
// GLOBAL: SWBF2 0x007fa7e0
unsigned long RedRenderer::m_curSamplerState[16][14];
// GLOBAL: SWBF2 0x007fab60
IDirect3DVertexBuffer9* RedRenderer::m_curStream[16];
// GLOBAL: SWBF2 0x007faba0
int RedRenderer::m_iStateStackFrame;
// GLOBAL: SWBF2 0x007faba4
unsigned int RedRenderer::m_uiNumRenderStateUndo;
// GLOBAL: SWBF2 0x007faba8
RedRenderer::RenderStateUndo RedRenderer::m_RenderStateUndo[128];
// GLOBAL: SWBF2 0x007fafa8
bool RedRenderer::m_bIsRenderStateUndo[210];
// GLOBAL: SWBF2 0x007fb07c
unsigned int RedRenderer::m_uiNumTextureStageStateUndo;
// GLOBAL: SWBF2 0x007fb080
RedRenderer::TextureStageStateUndo RedRenderer::m_TextureStageStateUndo[128];
// GLOBAL: SWBF2 0x007fb680
bool RedRenderer::m_bIsTextureStageStateUndo[8][33];
// GLOBAL: SWBF2 0x007fb788
RedRenderer::SamplerStateUndo RedRenderer::m_SamplerStateUndo[128];
// GLOBAL: SWBF2 0x007fbd88
unsigned int RedRenderer::m_uiNumSamplerStateUndo;
// GLOBAL: SWBF2 0x007fbd90
bool RedRenderer::m_bIsSamplerStateUndo[16][14];
// GLOBAL: SWBF2 0x007f60bc
pcRedFrontT RedRenderer::m_FrontFace;
// GLOBAL: SWBF2 0x007f60c0
D3DCULL RedRenderer::m_frontCull;
// GLOBAL: SWBF2 0x007f60c4
D3DCULL RedRenderer::m_backCull;
// GLOBAL: SWBF2 0x0086ac6c
RedColor RedRenderer::m_clearColor;

// TEMPLATE: SWBF2 0x006ad760
// util::TypedArrayAllocator<dx::NVStateID,util::NewAllocator>::Allocate_
template dx::NVStateID* util::TypedArrayAllocator<dx::NVStateID>::Allocate_(int&);
// TEMPLATE: SWBF2 0x006af030
// util::BaseArray<dx::NVStateID,util::TNewArrayAlloc<dx::NVStateID> >::Reserve_
template bool util::BaseArray<dx::NVStateID>::Reserve_(int, bool);
// TEMPLATE: SWBF2 0x006b0140
// util::Vector<dx::NVStateID,util::BaseArray<dx::NVStateID,util::TNewArrayAlloc<dx::NVStateID> > >::Add
template bool util::Vector<dx::NVStateID>::Add(dx::NVStateID const&);
// TEMPLATE: SWBF2 0x006b0340
// util::TypedArrayAllocator<util::TKeyPair_<RenderItem *,unsigned int>,util::NewAllocator>::Allocate_
template util::TKeyPair_<RenderItem*, unsigned int>* util::TypedArrayAllocator<util::TKeyPair_<RenderItem*, unsigned int> >::Allocate_(int&);
// TEMPLATE: SWBF2 0x006b0390
// util::TypedArrayAllocator<RedRenderer::SortHeap,util::NewAllocator>::Allocate_
template RedRenderer::SortHeap* util::TypedArrayAllocator<RedRenderer::SortHeap>::Allocate_(int&);
// TEMPLATE: SWBF2 0x006afbe0
// util::Vector<util::TKeyPair_<RenderItem *,unsigned int>,util::BaseArray<util::TKeyPair_<RenderItem *,unsigned int>,util::TNewArrayAlloc<util::TKeyPair_<RenderItem *,unsigned int> > > >::Vector<util::TKeyPair_<RenderItem *,unsigned int>,util::BaseArray<util::TKeyPair_<RenderItem *,unsigned int>,util::TNewArrayAlloc<util::TKeyPair_<RenderItem *,unsigned int> > > >
template util::Vector<util::TKeyPair_<RenderItem*, unsigned int> >::Vector(util::Vector<util::TKeyPair_<RenderItem*, unsigned int> > const&);
// TEMPLATE: SWBF2 0x006b2e30
// util::BaseArray<util::TKeyPair_<RenderItem *,unsigned int>,util::TNewArrayAlloc<util::TKeyPair_<RenderItem *,unsigned int> > >::Reserve_
template bool util::BaseArray<util::TKeyPair_<RenderItem*, unsigned int> >::Reserve_(int, bool);
// TEMPLATE: SWBF2 0x006b2f20
// util::BaseArray<RedRenderer::SortHeap,util::TNewArrayAlloc<RedRenderer::SortHeap> >::Reserve_
template bool util::BaseArray<RedRenderer::SortHeap>::Reserve_(int, bool);
// TEMPLATE: SWBF2 0x006afe10
// util::BaseArray<RedRenderer::SortHeap,util::TNewArrayAlloc<RedRenderer::SortHeap> >::~BaseArray<RedRenderer::SortHeap,util::TNewArrayAlloc<RedRenderer::SortHeap> >
template util::BaseArray<RedRenderer::SortHeap>::~BaseArray();

// GLOBAL: SWBF2 0x007fa008
unsigned int RedRenderer::m_curVisibilityIndex;
// GLOBAL: SWBF2 0x007fa00c

unsigned int sOcclusionQuerySubmitIndex;
// GLOBAL: SWBF2 0x007fa010
unsigned int RedRenderer::m_occlusionQueryFlushOffset;

// GLOBAL: SWBF2 0x007f60c8
IDirect3DQuery9* RedRenderer::m_pVisibility[4048];
// GLOBAL: SWBF2 0x007fa014
pcRedPrimitive* RedRenderer::m_occlusionQueryShapes[4];

// FUNCTION: SWBF2 0x006b4520
IDirect3DQuery9* RedRenderer::internalGetD3DVisibilityQuery()
{
    const unsigned int i = RedRenderer::m_curVisibilityIndex;
    if (i >= 2024)
    {
        if (i - 2024 >= 2023)
        {
            return 0;
        }
    }
    else if (i == 2023)
    {
        return 0;
    }
    return m_pVisibility[RedRenderer::m_curVisibilityIndex++];
}

// FUNCTION: SWBF2 0x006b4460
void RedRenderer::internalCleanupOcclusionQuery()
{
    RedRenderer::m_curVisibilityIndex = 0;
    for (int i = 0; i < 4048; ++i)
    {
        if (m_pVisibility[i])
        {
            m_pVisibility[i]->Release();
        }
        m_pVisibility[i] = 0;
    }

    sOcclusionQuerySubmitIndex = 0;
    RedRenderer::m_occlusionQueryFlushOffset = 0;
    for (int i = 0; i < 4; ++i)
    {
        if (m_occlusionQueryShapes[i])
        {
            m_occlusionQueryShapes[i]->Release();
        }
        m_occlusionQueryShapes[i] = 0;
    }
}

// FUNCTION: SWBF2 0x006b45c0
void RedRenderer::internalInitOcclusionQuery()
{
    memset(RedRenderer::m_pVisibility, 0, sizeof(RedRenderer::m_pVisibility));

    for (int iQuery = 0; iQuery < 4048; iQuery++)
    {
        dx::StateManager_DX::GetInstance().CreateQuery(D3DQUERYTYPE_OCCLUSION,
                                                       &RedRenderer::m_pVisibility[iQuery]);
    }

    PblBox bbox;
    bbox._vMin.x = -2.0f;
    bbox._vMin.y = -2.0f;
    bbox._vMin.z = -2.0f;
    bbox._vMax.x = 2.0f;
    bbox._vMax.y = 2.0f;
    bbox._vMax.z = 2.0f;

    RedRenderer::m_curVisibilityIndex = 0;
    sOcclusionQuerySubmitIndex = 0;
    RedRenderer::m_occlusionQueryFlushOffset = 0;

    float sinLatAngle, cosLatAngle;
    float sinLongAngle, cosLongAngle;

    RedRenderer::m_occlusionQueryShapes[3] =
        pcRedPrimitive::Create(D3DPT_TRIANGLESTRIP, 0x1002, 8, 30, 0, true);
    RedRenderer::m_occlusionQueryShapes[3]->SetBoundingBox(bbox);
    PosXYZ* vertices = static_cast<PosXYZ*>(RedRenderer::m_occlusionQueryShapes[3]->BeginVertexData());

    const float coneTipScale = 0.0f;
    const float coneRimScale = 1.0f;

    for (unsigned int latitude = 0; latitude <= 6; latitude++)
    {
        const float latAngle = (float)latitude * PblMath::fTwoPi / 6.0f;
        PblMath::SinCos(&sinLatAngle, &cosLatAngle, latAngle);

        vertices->SetPos(coneTipScale * PblVector3(cosLatAngle, 1.0f, sinLatAngle));
        vertices++;
        vertices->SetPos(coneRimScale * PblVector3(cosLatAngle, 1.0f, sinLatAngle));
        vertices++;
    }

    vertices->SetPos(coneRimScale * PblVector3(cosLatAngle, 1.0f, sinLatAngle));
    vertices++;
    vertices->SetPos(coneRimScale * PblVector3(cosLatAngle, 1.0f, sinLatAngle));
    vertices++;

    for (unsigned int latitude = 0; latitude <= 6; latitude++)
    {
        const float latAngle = (float)latitude * PblMath::fTwoPi / 6.0f;
        PblMath::SinCos(&sinLatAngle, &cosLatAngle, latAngle);

        vertices->SetPos(PblVector3(cosLatAngle, 1.0f, sinLatAngle));
        vertices++;
        vertices->SetPos(PblVector3(0.0f, 1.0f, 0.0f));
        vertices++;
    }

    RedRenderer::m_occlusionQueryShapes[3]->EndVertexData();

    RedRenderer::m_occlusionQueryShapes[1] =
        pcRedPrimitive::Create(D3DPT_TRIANGLESTRIP, 0x1002, 8, 46, 0, true);
    RedRenderer::m_occlusionQueryShapes[1]->SetBoundingBox(bbox);
    vertices = static_cast<PosXYZ*>(RedRenderer::m_occlusionQueryShapes[1]->BeginVertexData());

    for (unsigned int latitude = 0; latitude <= 6; latitude++)
    {
        const float latAngle = (float)latitude * PblMath::fTwoPi / 6.0f;
        PblMath::SinCos(&sinLatAngle, &cosLatAngle, latAngle);

        vertices->SetPos(PblVector3(0.0f, -1.0f, 0.0f));
        vertices++;
        vertices->SetPos(PblVector3(cosLatAngle, -1.0f, sinLatAngle));
        vertices++;
    }

    vertices->SetPos(PblVector3(cosLatAngle, -1.0f, sinLatAngle));
    vertices++;
    vertices->SetPos(PblVector3(cosLatAngle, -1.0f, sinLatAngle));
    vertices++;

    for (unsigned int latitude = 0; latitude <= 6; latitude++)
    {
        const float latAngle = (float)latitude * PblMath::fTwoPi / 6.0f;
        PblMath::SinCos(&sinLatAngle, &cosLatAngle, latAngle);

        vertices->SetPos(PblVector3(cosLatAngle, -1.0f, sinLatAngle));
        vertices++;
        vertices->SetPos(PblVector3(cosLatAngle, 1.0f, sinLatAngle));
        vertices++;
    }

    vertices->SetPos(PblVector3(cosLatAngle, 1.0f, sinLatAngle));
    vertices++;
    vertices->SetPos(PblVector3(cosLatAngle, 1.0f, sinLatAngle));
    vertices++;

    for (unsigned int latitude = 0; latitude <= 6; latitude++)
    {
        const float latAngle = (float)latitude * PblMath::fTwoPi / 6.0f;
        PblMath::SinCos(&sinLatAngle, &cosLatAngle, latAngle);

        vertices->SetPos(PblVector3(cosLatAngle, 1.0f, sinLatAngle));
        vertices++;
        vertices->SetPos(PblVector3(0.0f, 1.0f, 0.0f));
        vertices++;
    }

    RedRenderer::m_occlusionQueryShapes[1]->EndVertexData();

    RedRenderer::m_occlusionQueryShapes[0] =
        pcRedPrimitive::Create(D3DPT_TRIANGLESTRIP, 0x1002, 8, 160, 0, true);
    RedRenderer::m_occlusionQueryShapes[0]->SetBoundingBox(bbox);
    vertices = static_cast<PosXYZ*>(RedRenderer::m_occlusionQueryShapes[0]->BeginVertexData());

    for (unsigned int longitude = 0; longitude < 8; longitude++)
    {
        const float longAngle0 = (float)longitude * PblMath::fPi * 0.125f;
        const float longAngle1 = (float)(longitude + 1) * PblMath::fPi * 0.125f;

        for (unsigned int latitude = 0; latitude <= 8; latitude++)
        {
            const float latAngle = -((float)latitude * PblMath::fTwoPi * 0.125f);
            PblMath::SinCos(&sinLatAngle, &cosLatAngle, latAngle);

            PblMath::SinCos(&sinLongAngle, &cosLongAngle, longAngle0);
            vertices->SetPos(PblVector3(cosLatAngle * sinLongAngle, cosLongAngle,
                                        sinLatAngle * sinLongAngle));
            vertices++;

            PblMath::SinCos(&sinLongAngle, &cosLongAngle, longAngle1);
            vertices->SetPos(PblVector3(cosLatAngle * sinLongAngle, cosLongAngle,
                                        sinLatAngle * sinLongAngle));
            vertices++;
        }

        vertices->SetPos(PblVector3(cosLatAngle * sinLongAngle, cosLongAngle,
                                    sinLatAngle * sinLongAngle));
        vertices++;
        vertices->SetPos(PblVector3(cosLatAngle * sinLongAngle, cosLongAngle,
                                    sinLatAngle * sinLongAngle));
        vertices++;
    }

    RedRenderer::m_occlusionQueryShapes[0]->EndVertexData();

    const int _n[20] = {
        0, 1, 2, 3,
        6, 7, 7, 3,
        5, 1, 4, 0,
        6, 2, 2, 6,
        6, 7, 4, 5
    };

    RedRenderer::m_occlusionQueryShapes[2] =
        pcRedPrimitive::Create(D3DPT_TRIANGLESTRIP, 0x1002, 8, 20, 0, true);
    RedRenderer::m_occlusionQueryShapes[2]->SetBoundingBox(bbox);
    vertices = static_cast<PosXYZ*>(RedRenderer::m_occlusionQueryShapes[2]->BeginVertexData());

    const PblBox box(-1.0f, -1.0f, -1.0f, 1.0f, 1.0f, 1.0f);
    for (int i = 0; i < 20; i++)
    {
        PblVector3 v = box.GetBoxCorner(_n[i]);
        vertices->SetPos(v);
        vertices++;
    }

    RedRenderer::m_occlusionQueryShapes[2]->EndVertexData();
}

static unsigned int sResetFailures;
static unsigned int sResetAttempts;
static DWORD sResetStart;
static DWORD sResetLast;
static bool sResetRevertUsed;

struct PendingApply
{
    D3DPRESENT_PARAMETERS pp;
    DisplayLogic::DisplayMode eMode;
    unsigned int uiClientW;
    unsigned int uiClientH;
    DisplayRequestTag kTag;
    bool bSet;
};

static PendingApply sPendingApply;
static DisplayLogic::ApplyPhase sApplyPhase = DisplayLogic::kApplyNone;
static bool sForceReset;
static unsigned int sApplyNotice;
static DWORD sApplyStartTick;
static DisplayRequestTag sStagedTag;
static DisplayRequestTag sInFlightTag;
static DisplayRequestTag sNoticeTag;
static bool sStageArm;

static void NoteInitApplied(bool bApplied)
{
    if (bApplied && sStagedTag.bValid)
    {
        sNoticeTag = sStagedTag;
        sApplyNotice = 1;
    }
    sStagedTag.bValid = false;
}

void RedRenderer::pcSetGammaRamp(const RedGammaRamp& ramp)
{
    GammaPass::Route(*reinterpret_cast<const D3DGAMMARAMP*>(&ramp), g_bNoRender, IsGammaKind(GetResetScript().eKind),
                     m_renderCaps.pipeline == PIPELINE_PROG2);
}

void RedRenderer::pcStageRequestTag(const DisplayRequestTag& kTag)
{
    sStagedTag = kTag;
}

bool RedRenderer::pcApplyPending()
{
    return sPendingApply.bSet;
}

bool RedRenderer::pcPendingConfirm()
{
    return sPendingApply.bSet && sPendingApply.kTag.bValid && sPendingApply.kTag.bConfirm;
}

void RedRenderer::pcClearStageArm()
{
    sStageArm = false;
}

void RedRenderer::pcSetWaitForFrameQuery(bool bWait)
{
    bool bChanged = sWaitForFrameQuery != bWait;
    sWaitForFrameQuery = bWait;
    DisplayCfg::gDisplay.bNoWaitQuery = !bWait;
    if (bChanged)
    {
        LOG(LogRender, Inform, "Display waitquery=%d", bWait ? 1 : 0);
    }
}

static DisplayLogic::DisplayRec ToDisplayRec(const D3DPRESENT_PARAMETERS& pp,
                                             DisplayLogic::DisplayMode eMode,
                                             unsigned int uiClientW, unsigned int uiClientH)
{
    DisplayLogic::DisplayRec rec;
    rec.uiW = pp.BackBufferWidth;
    rec.uiH = pp.BackBufferHeight;
    rec.bWindowed = pp.Windowed != FALSE;
    rec.uiMsType = (unsigned int)pp.MultiSampleType;
    rec.uiMsQuality = (unsigned int)pp.MultiSampleQuality;
    rec.uiInterval = pp.PresentationInterval;
    rec.uiRefresh = pp.FullScreen_RefreshRateInHz;
    rec.eMode = eMode;
    rec.uiClientW = uiClientW;
    rec.uiClientH = uiClientH;
    return rec;
}

bool RedRenderer::pcApplyDisplayMode(unsigned int uiWidth, unsigned int uiHeight,
                                     DisplayLogic::DisplayMode eMode, unsigned int uiClientW,
                                     unsigned int uiClientH, bool bVSync,
                                     D3DMULTISAMPLE_TYPE msType, unsigned long ulMSQuality)
{
    const D3DPRESENT_PARAMETERS ppSave = m_d3dpp;
    const DisplayLogic::DisplayMode eSave = m_displayMode;
    const unsigned int uiClientWSave = m_clientW;
    const unsigned int uiClientHSave = m_clientH;

    pcSetDisplayMode(uiWidth, uiHeight, eMode, uiClientW, uiClientH, bVSync, msType, ulMSQuality);
    sPendingApply.pp = m_d3dpp;
    sPendingApply.eMode = m_displayMode;
    sPendingApply.uiClientW = m_clientW;
    sPendingApply.uiClientH = m_clientH;

    m_d3dpp = ppSave;
    m_displayMode = eSave;
    m_clientW = uiClientWSave;
    m_clientH = uiClientHSave;

    sPendingApply.kTag = sStagedTag;
    sStagedTag.bValid = false;

    const DisplayLogic::DisplayRec kCurRec =
        ToDisplayRec(ppSave, eSave, uiClientWSave, uiClientHSave);
    const DisplayLogic::DisplayRec kNextRec =
        ToDisplayRec(sPendingApply.pp, sPendingApply.eMode, sPendingApply.uiClientW,
                     sPendingApply.uiClientH);
    sPendingApply.bSet = !DisplayLogic::SameDisplayParams(kCurRec, kNextRec);
    sStageArm = DisplayLogic::MergeStageArm(sStageArm, sPendingApply.kTag.bValid,
                                            sPendingApply.kTag.bConfirm, sPendingApply.bSet);
    sPendingApply.kTag.bConfirm =
        DisplayLogic::StagedConfirm(sStageArm, sPendingApply.kTag.bValid, sPendingApply.bSet,
                                    DisplayLogic::ConfirmNeeded(kCurRec, kNextRec));
    ResetScript& s = GetResetScript();
    if (s.eKind == kResetKindMenuApplyFail && !s.bApplyDone && sPendingApply.kTag.bConfirm)
    {
        s.bApplyDone = true;
        s.uiBaseW = ppSave.BackBufferWidth;
        s.uiBaseH = ppSave.BackBufferHeight;
        s.bBaseWindowed = ppSave.Windowed != FALSE;
    }
    if (sPendingApply.bSet)
    {
        sApplyStartTick = GetTickCount();
    }
    return sPendingApply.bSet;
}

bool RedRenderer::pcTakeApplyNotice(unsigned int& uiKind, DisplayRequestTag& rTag)
{
    if (sApplyNotice == 0)
    {
        return false;
    }
    uiKind = sApplyNotice;
    rTag = sNoticeTag;
    sApplyNotice = 0;
    sNoticeTag.bValid = false;
    return true;
}

static const char* DisplayModeName(DisplayLogic::DisplayMode eMode)
{
    if (eMode == DisplayLogic::kModeWindowed)
    {
        return "windowed";
    }
    if (eMode == DisplayLogic::kModeBorderless)
    {
        return "borderless";
    }
    return "fullscreen";
}

static const char* VsyncName(unsigned int uiInterval)
{
    if (uiInterval == DisplayLogic::kIntervalImmediate)
    {
        return "off";
    }
    if (uiInterval == DisplayLogic::kIntervalTwo)
    {
        return "half";
    }
    return "on";
}

static unsigned int ReadbackRefresh()
{
    if (g_bNoRender || RedRenderer::m_displayMode != DisplayLogic::kModeFullscreen ||
        RedRenderer::m_adaptorIdentifier.DeviceName[0] == 0)
    {
        return 0;
    }
    DEVMODEA dm;
    ZeroMemory(&dm, sizeof(dm));
    dm.dmSize = sizeof(dm);
    if (!EnumDisplaySettingsA(RedRenderer::m_adaptorIdentifier.DeviceName, ENUM_CURRENT_SETTINGS,
                              &dm))
    {
        return 0;
    }
    return dm.dmDisplayFrequency;
}

static void LogDisplayReverted(const D3DPRESENT_PARAMETERS& ppAsked,
                               DisplayLogic::DisplayMode eAsked, HRESULT hr)
{
    LOG(LogRender, Warning,
        "Display reverted asked=%ux%u mode=%d used=%ux%u mode=%d hr=0x%08X",
        ppAsked.BackBufferWidth, ppAsked.BackBufferHeight, (int)eAsked,
        RedRenderer::m_d3dppLast.BackBufferWidth, RedRenderer::m_d3dppLast.BackBufferHeight,
        (int)RedRenderer::m_displayModeLast, (unsigned int)hr);
    PCCRASH_TEST_ONLY(pcCrash::NoteScenario(pcCrash::kScenarioReverted, ppAsked.BackBufferWidth,
                                            ppAsked.BackBufferHeight, RedRenderer::m_d3dppLast.BackBufferWidth,
                                            RedRenderer::m_d3dppLast.BackBufferHeight, (unsigned int)hr));
}

static void PromoteApplied()
{
    RedRenderer::m_d3dppLast = RedRenderer::m_d3dpp;
    RedRenderer::m_displayModeLast = RedRenderer::m_displayMode;
    RedRenderer::m_clientWLast = RedRenderer::m_clientW;
    RedRenderer::m_clientHLast = RedRenderer::m_clientH;
    sNoticeTag = sInFlightTag;
    sApplyNotice = 1;
    LOG(LogRender, Inform, "Display applied %ux%u mode=%s refresh=%u/%u vsync=%s ms=%u",
        RedRenderer::m_d3dpp.BackBufferWidth, RedRenderer::m_d3dpp.BackBufferHeight,
        DisplayModeName(RedRenderer::m_displayMode),
        RedRenderer::m_d3dpp.FullScreen_RefreshRateInHz, ReadbackRefresh(),
        VsyncName(RedRenderer::m_d3dpp.PresentationInterval),
        (unsigned int)(GetTickCount() - sApplyStartTick));
    PCCRASH_TEST_ONLY(pcCrash::NoteScenario(pcCrash::kScenarioApplied, RedRenderer::m_d3dpp.BackBufferWidth,
                                            RedRenderer::m_d3dpp.BackBufferHeight, 0, 0, 0, 0, 0,
                                            VsyncName(RedRenderer::m_d3dpp.PresentationInterval)));
}

static void ResizeBuffersToBackBuffer()
{
    unsigned int i;
    for (i = 0; i < 3; ++i)
    {
        if (!RedRenderer::m_buffers[i])
        {
            return;
        }
    }
    const DisplayLogic::BufferSet kSizes = DisplayLogic::BufferSizes(
        RedRenderer::m_d3dpp.BackBufferWidth, RedRenderer::m_d3dpp.BackBufferHeight,
        RedRenderer::m_deviceCaps.MaxTextureWidth, RedRenderer::m_deviceCaps.MaxTextureHeight,
        RedRenderer::m_renderCaps.nonpow2textures != 0);
    for (i = 0; i < 3; ++i)
    {
        RedRenderer::m_buffers[i]->m_uiWidth = kSizes.akBuf[i].uiW;
        RedRenderer::m_buffers[i]->m_uiHeight = kSizes.akBuf[i].uiH;
    }
}

unsigned int RedRenderer::pcGetDisplayGeneration()
{
    return sDisplayGeneration;
}

static void BeginRevert(HRESULT hr)
{
    LogDisplayReverted(RedRenderer::m_d3dpp, RedRenderer::m_displayMode, hr);
    RedRenderer::m_d3dpp = RedRenderer::m_d3dppLast;
    RedRenderer::m_displayMode = RedRenderer::m_displayModeLast;
    RedRenderer::m_clientW = RedRenderer::m_clientWLast;
    RedRenderer::m_clientH = RedRenderer::m_clientHLast;
    ApplyCurrentMode(IsIconic(hGlobalWnd) != 0);
    ResizeBuffersToBackBuffer();
    sResetRevertUsed = true;
    sForceReset = true;
    sApplyNotice = 2;
}

// FUNCTION: SWBF2 0x006b68a0
void RedRenderer::internalReset()
{
    unsigned int i;
    if (!m_bResourcesReleased)
    {
        m_pBackBufferSurface->Release();
        m_pBackBufferSurface = 0;
        m_pDepthSurface->Release();
        m_pDepthSurface = 0;
        m_curDepthTarget = 0;
        if (m_pd3dQuery)
        {
            m_pd3dQuery->Release();
            m_pd3dQuery = 0;
        }
        internalCleanupOcclusionQuery();
        m_bResourcesReleased = true;
    }

    if (sResetFailures > 0 && GetTickCount() - sResetLast < 50)
    {
        return;
    }

    ResizeBuffersToBackBuffer();
    for (i = 0; i < m_numResetFunctions; ++i)
    {
        m_resetFunctions[i](RESETFLAGS_FREE_RESOURCES);
    }

    D3DPRESENT_PARAMETERS pp = m_d3dpp;
    sInReset = true;
    const HRESULT hr = m_pd3dDevice->Reset(&pp);
    sInReset = false;
    sResetLast = GetTickCount();

    if (SUCCEEDED(hr))
    {
        const bool bRestyle = m_displayMode != m_displayModeLast || m_clientW != m_clientWLast ||
                              m_clientH != m_clientHLast ||
                              pp.BackBufferWidth != m_d3dppLast.BackBufferWidth ||
                              pp.BackBufferHeight != m_d3dppLast.BackBufferHeight;
        if (pp.BackBufferWidth != sDisplayGenW || pp.BackBufferHeight != sDisplayGenH)
        {
            sDisplayGenW = pp.BackBufferWidth;
            sDisplayGenH = pp.BackBufferHeight;
            ++sDisplayGeneration;
        }
        m_d3dpp = pp;
        ResetPresentWatch();
        if (sApplyPhase != DisplayLogic::kApplyNone)
        {
            sApplyPhase = DisplayLogic::ApplyPhaseStep(sApplyPhase, DisplayLogic::kEvResetOk).ePhase;
        }
        else
        {
            m_d3dppLast = m_d3dpp;
            m_displayModeLast = m_displayMode;
            m_clientWLast = m_clientW;
            m_clientHLast = m_clientH;
        }
        sForceReset = false;

        if (!g_bNoRender)
        {
            dx::StateManager_DX::GetInstance().CreateQuery(D3DQUERYTYPE_EVENT, &m_pd3dQuery);
        }
        else
        {
            m_pd3dQuery = 0;
        }

        internalResetState();
        RedRenderer::internalInitOcclusionQuery();

        for (i = 0; i < m_numResetFunctions; ++i)
        {
            m_resetFunctions[i](RESETFLAGS_CREATE_RESOURCES);
        }
        m_bResourcesReleased = false;

        if (sApplyPhase == DisplayLogic::kApplyAwaitPresent && !RedTexture::pcDefaultPoolCreated())
        {
            sApplyPhase =
                DisplayLogic::ApplyPhaseStep(sApplyPhase, DisplayLogic::kEvPresentFail).ePhase;
            BeginRevert(D3DERR_OUTOFVIDEOMEMORY);
            internalReset();
            return;
        }

        if (bRestyle)
        {
            ApplyCurrentMode(IsIconic(hGlobalWnd) != 0);
        }

        if (sResetAttempts > 0)
        {
            LOG(LogRender, Inform, "Reset recovered after %u attempts",
                sResetAttempts + 1);
            PCCRASH_TEST_ONLY(pcCrash::NoteScenario(pcCrash::kScenarioResetRecovered, sResetAttempts + 1));
        }
        sResetFailures = 0;
        sResetAttempts = 0;
        sResetRevertUsed = false;
        return;
    }

    if (sResetAttempts == 0)
    {
        LOG(LogRender, Warning, "Reset failed hr=0x%08X, retrying", (unsigned int)hr);
        PCCRASH_TEST_ONLY(pcCrash::NoteScenario(pcCrash::kScenarioResetFailed, (unsigned int)hr));
    }
    if (sResetFailures == 0)
    {
        sResetStart = GetTickCount();
    }
    ++sResetFailures;
    ++sResetAttempts;

    const unsigned int uiElapsed = GetTickCount() - sResetStart;
    const bool bRevertAvailable =
        !sResetRevertUsed && memcmp(&m_d3dpp, &m_d3dppLast, sizeof(m_d3dpp)) != 0;
    const DisplayLogic::ResetAction eAction = DisplayLogic::ResetStep(
        hr, sResetFailures, uiElapsed, bRevertAvailable, DisplayLogic::kRuntimeBounds);
    const bool bApplyReverted =
        eAction == DisplayLogic::kResetRevert && sApplyPhase != DisplayLogic::kApplyNone;
    const D3DPRESENT_PARAMETERS ppAsked = m_d3dpp;
    const DisplayLogic::DisplayMode eAsked = m_displayMode;

    if (eAction == DisplayLogic::kResetRevert)
    {
        sResetRevertUsed = true;
        LOG(LogRender, Warning,
            "Reset reverting asked=%ux%u windowed=%d used=%ux%u windowed=%d ms=%d q=%u",
            m_d3dpp.BackBufferWidth, m_d3dpp.BackBufferHeight, (int)m_d3dpp.Windowed,
            m_d3dppLast.BackBufferWidth, m_d3dppLast.BackBufferHeight,
            (int)m_d3dppLast.Windowed, (int)m_d3dpp.MultiSampleType,
            (unsigned int)m_d3dpp.MultiSampleQuality);
        m_d3dpp = m_d3dppLast;
        m_displayMode = m_displayModeLast;
        m_clientW = m_clientWLast;
        m_clientH = m_clientHLast;
        ApplyCurrentMode(IsIconic(hGlobalWnd) != 0);
        sResetFailures = 0;
        sResetStart = GetTickCount();
    }
    else if (eAction == DisplayLogic::kResetFatal)
    {
        LOG(LogRender, Fatal, "device reset failed");
        RedWarning::DialogBoxMessage("Device reset failed!");
        pcCrash::FatalReset(hr, sResetFailures, uiElapsed);
    }

    if (bApplyReverted)
    {
        LogDisplayReverted(ppAsked, eAsked, hr);
        sApplyPhase = DisplayLogic::kApplyNone;
        sApplyNotice = 2;
    }
}

// FUNCTION: SWBF2 0x006b69b0
void RedRenderer::internalResetState()
{
    dx::StateManager_DX::GetInstance().ResetAndCaptureStates();

    m_opaqueQueues.SetSize(64);

    for (int i = 0; i < 64; i++)
    {
        SortHeap& rQueue = m_opaqueQueues._elements[i];
        rQueue.SetSize(0);
        m_opaqueQueues._elements[i].globalPass_ = i;
    }

    m_transparentItems.Flush();
    m_preShadowTransparentItems.Flush();
    m_posttransparentItems.Flush();

    RedRenderer::m_PrevSortID = 0;
    RedRenderer::m_pPrevShader = 0;
    RedRenderer::m_uiPrevShaderState = 0;
    RedRenderer::m_bSetTransform_Projection = true;
    RedRenderer::m_bSetTransform_View = true;

    m_screenAspectRatio = (float)m_d3dpp.BackBufferHeight / (float)m_d3dpp.BackBufferWidth;
    RedInterfaceScreen::s_screenFull.SetDimensions(m_d3dpp.BackBufferWidth,
                                                   m_d3dpp.BackBufferHeight);
    RedInterfaceScreen::s_fScreenBottomV = 1.0f;

    RedInterfaceScreen::s_screenFull.SetSafeZone(0.9f);

    for (unsigned long i = 0; i < 0xD2; i++)
    {
        if (IS_VALID_RENDERSTATE[i])
        {
            m_pd3dDevice->GetRenderState((D3DRENDERSTATETYPE)i,
                                         &m_curRenderStateMode[i]);
        }
        else
        {
            m_curRenderStateMode[i] = 0;
        }
    }

    internalStateStackInit();

    if (m_renderCaps.pipeline == PIPELINE_FIXED)
    {
        pcSetRenderState(D3DRS_FOGVERTEXMODE, 3);
        pcSetRenderState(D3DRS_FOGTABLEMODE, 0);
        pcSetRenderState(D3DRS_RANGEFOGENABLE, 0);
        pcSetRenderState(D3DRS_SPECULARENABLE, 0);
    }
    else
    {
        pcSetRenderState(D3DRS_FOGVERTEXMODE, 0);
        pcSetRenderState(D3DRS_FOGTABLEMODE, 0);
        pcSetRenderState(D3DRS_RANGEFOGENABLE, 0);
        pcSetRenderState(D3DRS_SPECULARENABLE, 1);
    }

    pcSetRenderState(D3DRS_FOGENABLE, 0);
    pcSetRenderState(D3DRS_FOGSTART, 0);
    pcSetRenderState(D3DRS_FOGEND, 0);
    pcSetRenderState(D3DRS_LIGHTING, 1);
    pcSetRenderState(D3DRS_SPECULARMATERIALSOURCE, 0);

    m_FrontFace = PCREDFRONT_CW;
    pcSetFrontFace(PCREDFRONT_CCW);
    pcSetCullMode(PCREDCULL_BACK);

    for (int i = 0; i < 8; i++)
    {
        m_curSetTextures[i] = 0;
    }

    for (unsigned long uiStage = 0; uiStage < 8; uiStage++)
    {
        for (unsigned long uiType = 0; uiType < 0x21; uiType++)
        {
            if (IS_VALID_TEXTURESTAGESTATE[uiType])
            {
                m_pd3dDevice->GetTextureStageState(0, (D3DTEXTURESTAGESTATETYPE)uiType,
                                                   &m_curTextureStageState[uiStage][uiType]);
            }
            else
            {
                m_curTextureStageState[uiStage][uiType] = 0;
            }
        }
    }

    for (unsigned long uiSampler = 0; uiSampler < 0x10; uiSampler++)
    {
        for (unsigned long uiType = 0; uiType < 0x0E; uiType++)
        {
            if (IS_VALID_SAMPLERSTATE[uiType])
            {
                m_pd3dDevice->GetSamplerState(uiSampler, (D3DSAMPLERSTATETYPE)uiType,
                                              &m_curSamplerState[uiSampler][uiType]);
            }
            else
            {
                m_curSamplerState[uiSampler][uiType] = 0;
            }
        }
    }

    memset(m_curStream, 0, sizeof(m_curStream));
    m_VSConstants.Reset();

    m_clearColor = RedColor(0, 0, 0, 0);
    D3DCOLOR dwClear = m_clearColor.GetARGB();


    m_pd3dDevice->Clear(0, 0,
                        D3DCLEAR_TARGET | D3DCLEAR_ZBUFFER | D3DCLEAR_STENCIL,
                        dwClear, 1.0f, 0);

    dx::StateManager_DX::GetInstance().GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, &m_pBackBufferSurface);
    dx::StateManager_DX::GetInstance().GetDepthStencilSurface(&m_pDepthSurface);
    m_curDepthTarget = m_pDepthSurface;

    m_viewport.Width = m_d3dpp.BackBufferWidth;
    m_curRenderTarget = 0;
    m_fMaxZDepth = 16777215.0f;
    RedRenderer::m_screenOffsetX = 0.0f;
    RedRenderer::m_screenOffsetY = 0.0f;
    m_viewport.Y = 0;
    m_viewport.X = 0;
    m_viewport.Height = m_d3dpp.BackBufferHeight;
    m_viewport.MinZ = 0.0f;
    m_viewport.MaxZ = 1.0f;

    RedViewport& rNormalized = RedRenderer::m_normalizedViewport;
    rNormalized.fOffsetY = 0.0f;
    rNormalized.fOffsetX = 0.0f;
    rNormalized.fHeight = 1.0f;
    rNormalized.fWidth = 1.0f;
    pcSetViewport(rNormalized);

    RedRenderer::m_pLightingState = &RedRenderer::m_aLightingStatePool[2048];
    RedRenderer::m_curVertexShader = 0;
    RedRenderer::m_curPixelShader = 0;
    RedRenderer::m_curFormat = 0;

    if (m_renderCaps.pipeline != PIPELINE_FIXED)
    {

        pcRedVertexShaderConstantRegister* pRegs = pcLockVertexShaderConstants(0, 2);
        pRegs[0].SetFloats(0.0f, 0.5f, 1.0f, -1.0f);
        pRegs[1].SetFloats(2.0f, 0.25f, 0.5f, 765.0009765625f);
        pcUnlockVertexShaderConstants(pRegs);
    }
}

// FUNCTION: SWBF2 0x006b7230
void RedRenderer::internalStateStackInit()
{
    m_iStateStackFrame = 0;
    m_uiNumRenderStateUndo = 0;
    m_uiNumTextureStageStateUndo = 0;
    m_uiNumSamplerStateUndo = 0;

    memset(m_bIsRenderStateUndo, 0, sizeof(m_bIsRenderStateUndo));
    memset(m_bIsTextureStageStateUndo, 0, sizeof(m_bIsTextureStageStateUndo));
    memset(m_bIsSamplerStateUndo, 0, sizeof(m_bIsSamplerStateUndo));

    RedRenderer::m_bIsSetTransformProjectionUndo = 0;
    RedRenderer::m_bIsSetTransformViewUndo = 0;
}

// FUNCTION: SWBF2 0x006b8870
pcRedVertexShaderConstantRegister* RedRenderer::pcLockVertexShaderConstants(int iFirst,
                                                                            int iCount)
{
    return m_VSConstants.GetRegisters(iFirst, iCount);
}

// FUNCTION: SWBF2 0x006b9800
void RedRenderer::pcSetShadowMapTransform(const PblVector4& u, const PblVector4& v,
                                          const PblVector4& w)
{
    pcRedVertexShaderConstantRegister* regs = m_VSConstants.GetRegisterArray(9, 3);
    regs[9].component[0] = u.x;
    regs[9].component[1] = u.y;
    regs[9].component[2] = u.z;
    regs[9].component[3] = u.w;
    regs[10].component[0] = v.x;
    regs[10].component[1] = v.y;
    regs[10].component[2] = v.z;
    regs[10].component[3] = v.w;
    regs[11].component[0] = w.x;
    regs[11].component[1] = w.y;
    regs[11].component[2] = w.z;
    regs[11].component[3] = w.w;
    m_VSConstants.Update();
}

// FUNCTION: SWBF2 0x006b9260
void RedRenderer::pcSetCullMode(pcRedCullT eCull)
{
    if (eCull == PCREDCULL_FRONT)
    {
        pcSetRenderState(D3DRS_CULLMODE, m_frontCull);
    }
    else if (eCull == PCREDCULL_BACK)
    {
        pcSetRenderState(D3DRS_CULLMODE, m_backCull);
    }
    else
    {
        pcSetRenderState(D3DRS_CULLMODE, D3DCULL_NONE);
    }
}

// FUNCTION: SWBF2 0x006b9420
void RedRenderer::pcSetFrontFace(pcRedFrontT eFront)
{
    if (m_FrontFace == eFront)
    {
        return;
    }

    if (eFront == PCREDFRONT_CW)
    {
        m_frontCull = D3DCULL_CW;
        m_backCull = D3DCULL_CCW;
    }
    else
    {
        m_frontCull = D3DCULL_CCW;
        m_backCull = D3DCULL_CW;
    }

    if (m_curRenderStateMode[D3DRS_CULLMODE] == D3DCULL_CW)
    {
        pcSetRenderState(D3DRS_CULLMODE, D3DCULL_CCW);
    }
    else if (m_curRenderStateMode[D3DRS_CULLMODE] == D3DCULL_CCW)
    {
        pcSetRenderState(D3DRS_CULLMODE, D3DCULL_CW);
    }

    m_FrontFace = eFront;
}

// FUNCTION: SWBF2 0x006b3620
void RedRenderer::SetFogEnable(bool bEnable)
{
    RedRenderer::m_bFogEnable = bEnable;
    pcSetRenderState(D3DRS_FOGENABLE, bEnable);
}

// FUNCTION: SWBF2 0x006b3730
void RedRenderer::SetLightingScale(float fScale)
{
    m_lightingScale = fScale;
    unsigned char uc = (unsigned char)(int)(fScale * 255.0f);
    m_lightingScaleColor = RedColor(uc, uc, uc, 0xFF);
}

// FUNCTION: SWBF2 0x006b9590
void RedRenderer::pcSetRenderState(D3DRENDERSTATETYPE eState, unsigned long ulValue)
{
    unsigned long ulOld = m_curRenderStateMode[eState];
    if (ulValue == ulOld)
    {
        return;
    }

    if (m_iStateStackFrame != 0 && !m_bIsRenderStateUndo[eState])
    {
        unsigned int uiSlot = m_uiNumRenderStateUndo;
        m_bIsRenderStateUndo[eState] = true;
        m_RenderStateUndo[uiSlot].state = eState;
        m_RenderStateUndo[uiSlot].mode = ulOld;
        m_uiNumRenderStateUndo = uiSlot + 1;
    }

    m_curRenderStateMode[eState] = ulValue;

    if (stateManagerEnabled_)
    {
        dx::StateManager_DX& rSM = dx::StateManager_DX::GetInstance();
        if (rSM.m_bForce || rSM.m_CurrentState.m_RenderStates[eState] != ulValue)
        {

            rSM.renderStates_.Add(dx::NVStateID(1, eState, 0));
            rSM.m_CurrentState.m_RenderStates[eState] = ulValue;
        }
    }
    else
    {
        m_pd3dDevice->SetRenderState(eState, ulValue);
    }
}

// FUNCTION: SWBF2 0x006b9e00
void RedRenderer::pcSetViewport(const RedViewport& rViewport)
{
    IDirect3DSurface9* pTarget;
    dx::StateManager_DX::GetInstance().GetRenderTarget(0, &pTarget);

    D3DSURFACE_DESC desc;
    pTarget->GetDesc(&desc);
    pTarget->Release();

    float fWidth = (float)(double)desc.Width;
    m_viewport.X = (unsigned int)(rViewport.fOffsetX * fWidth);
    float fHeight = (float)(double)desc.Height;
    m_viewport.Y = (unsigned int)(fHeight * rViewport.fOffsetY);
    m_viewport.Width = (unsigned int)(fWidth * rViewport.fWidth);
    m_viewport.Height = (unsigned int)(fHeight * rViewport.fHeight);

    *(RedViewport*)&RedRenderer::m_normalizedViewport = rViewport;

    dx::StateManager_DX::GetInstance().SetViewport(&m_viewport);
    dx::StateManager_DX::GetInstance().HoldViewport(m_viewport);
}

// FUNCTION: SWBF2 0x006b9f00
void RedRenderer::pcUnlockVertexShaderConstants(pcRedVertexShaderConstantRegister* pRegs)
{
    (void)pRegs;
    m_VSConstants.Update();
}

inline void pcRedVertexShaderConstants::Update()
{
    if (m_iMaxConstantSet >= m_iMinConstantSet)
    {
        dx::StateManager_DX::GetInstance().SetVertexShaderConstantF(
            m_iMinConstantSet,
            m_Registers[m_iMinConstantSet].component,
            m_iMaxConstantSet - m_iMinConstantSet + 1);
    }

    m_iMinConstantSet = 0x60;
    m_iMaxConstantSet = 0;
}

// FUNCTION: SWBF2 0x006b8120
void RedRenderer::pcClear(unsigned int uiFlags, RedColor color, float fZ, unsigned int uiStencil)
{
    m_pd3dDevice->Clear(0, 0, uiFlags, D3DCOLOR_ARGB(color.a, color.r, color.g, color.b), fZ,
                        uiStencil);
}

// FUNCTION: SWBF2 0x006b86a0
void RedRenderer::pcGetViewportExtents(float& fMinX, float& fMinY, float& fMaxX, float& fMaxY)
{
    fMinX = (float)m_viewport.X;
    fMinY = (float)m_viewport.Y;
    fMaxX = (float)(m_viewport.X + m_viewport.Width);
    fMaxY = (float)(m_viewport.Y + m_viewport.Height);
}

// FUNCTION: SWBF2 0x006b94f0
void RedRenderer::pcSetNearScene(bool bNearScene)
{
    m_bIsNearScene = bNearScene;
}

// FUNCTION: SWBF2 0x006b9500
void RedRenderer::pcSetNearSceneEnd(float fEnd)
{
    m_fNearSceneEnd = fEnd;
}

// FUNCTION: SWBF2 0x006b9520
void RedRenderer::pcSetNearSceneStart(float fStart)
{
    m_fNearSceneStart = fStart;
}

// FUNCTION: SWBF2 0x006b80f0
bool RedRenderer::pcCheckDepthStencilMatch(_D3DFORMAT renderTargetFormat,
                                           _D3DFORMAT depthStencilFormat)
{
    return m_pD3D->CheckDepthStencilMatch(gAdapter, D3DDEVTYPE_HAL, D3DFMT_A8R8G8B8,
                                          renderTargetFormat,
                                          depthStencilFormat) == D3D_OK;
}

// FUNCTION: SWBF2 0x006b9250
void RedRenderer::pcSetClearColor(const RedColor& color)
{
    m_clearColor = color;
}

// FUNCTION: SWBF2 0x006b84a0
RedColor RedRenderer::pcGetClearColor()
{
    return m_clearColor;
}



// FUNCTION: SWBF2 0x006b81a0
void RedRenderer::pcFFSetTextureTransform(unsigned int uiStage, const PblMatrix& rMatrix)
{
    if (stateManagerEnabled_)
    {
        dx::StateManager_DX::GetInstance().SetTransform((D3DTRANSFORMSTATETYPE)(D3DTS_TEXTURE0 + uiStage), (const D3DMATRIX*)&rMatrix);
    }
    else
    {
        m_pd3dDevice->SetTransform((D3DTRANSFORMSTATETYPE)(D3DTS_TEXTURE0 + uiStage), (const D3DMATRIX*)&rMatrix);
    }
}

// FUNCTION: SWBF2 0x006b8520
const PblMatrix& RedRenderer::pcGetNearSceneFadeTextureTransform()
{
    return RedRenderer::m_nearSceneFadeTexTransform;
}

// FUNCTION: SWBF2 0x006b9b60
void RedRenderer::pcSetTransform(D3DTRANSFORMSTATETYPE eState, const PblMatrix& rMatrix)
{
    if (eState == D3DTS_VIEW)
    {
        PblMatrix& rView = *(PblMatrix*)&RedRenderer::m_mView;
        if (m_iStateStackFrame > 0)
        {
            if (!RedRenderer::m_bIsSetTransformViewUndo)
            {
                RedRenderer::m_mViewUndo = rView;
                RedRenderer::m_bIsSetTransformViewUndo = 1;
            }
        }
        else
        {
            RedRenderer::m_bSetTransform_View = true;
        }
        rView = rMatrix;
        for (int row = 0; row < 4; ++row)
        {
            rView.m[row][2] *= -1.0f;
        }
    }
    else if (eState == D3DTS_PROJECTION)
    {
        if (m_iStateStackFrame > 0)
        {
            if (!RedRenderer::m_bIsSetTransformProjectionUndo)
            {
                RedRenderer::m_mProjectionUndo = RedRenderer::m_mProjection;
                RedRenderer::m_bIsSetTransformProjectionUndo = 1;
            }
        }
        else
        {
            RedRenderer::m_bSetTransform_Projection = true;
        }
        RedRenderer::m_mProjection = rMatrix;
    }
    if (eState == D3DTS_VIEW || eState == D3DTS_PROJECTION)
    {
        PblMatrix product;
        D3DXMatrixMultiply((D3DXMATRIX*)&product,
                           (const D3DXMATRIX*)&RedRenderer::m_mView,
                           (const D3DXMATRIX*)&RedRenderer::m_mProjection);
        RedRenderer::m_mViewProjection = product;
    }
    if (stateManagerEnabled_)
    {
        dx::StateManager_DX::GetInstance().SetTransform(eState, (const D3DMATRIX*)&rMatrix);
    }
    else
    {
        m_pd3dDevice->SetTransform(eState, (const D3DMATRIX*)&rMatrix);
    }
}

// FUNCTION: SWBF2 0x006b9db0
void RedRenderer::pcSetUserNearClipPlane(const PblPlane& plane)
{
    RedRenderer::m_userNearClipPlane = plane;
    if (RedRenderer::m_userNearClipPlaneEnable)
    {
        internalUpdateSceneConstants();
    }
}

// GLOBAL: SWBF2 0x007fa024
bool RedRenderer::m_userNearClipPlaneEnable;

// GLOBAL: SWBF2 0x007f5938
float RedRenderer::m_fNearSceneStart;
// GLOBAL: SWBF2 0x007f593c
float RedRenderer::m_fNearSceneEnd;
// GLOBAL: SWBF2 0x007f58e6
bool RedRenderer::m_bIsNearScene;
// GLOBAL: SWBF2 0x007f5940
float RedRenderer::m_fWorldFogStart;
// GLOBAL: SWBF2 0x007f5944
float RedRenderer::m_fWorldFogEnd;

// FUNCTION: SWBF2 0x006b1380
void RedRenderer::GetFogRange(float& fStart, float& fEnd)
{
    fStart = *(const float*)&m_curRenderStateMode[D3DRS_FOGSTART];
    fEnd = *(const float*)&m_curRenderStateMode[D3DRS_FOGEND];
}

// FUNCTION: SWBF2 0x006b3420
void RedRenderer::SetCamera(const RedCamera* pCamera)
{
    RedRenderer::m_camera = (RedCamera*)pCamera;
    internalUpdateSceneConstants();
}

// FUNCTION: SWBF2 0x006b3810
void pcRedVertexShaderConstantRegister::SetMatrix4x4(const PblMatrix& rMatrix)
{
    for (int i = 0; i < 4; i++)
    {
        this[0].component[i] = rMatrix.m[i][0];
        this[1].component[i] = rMatrix.m[i][1];
        this[2].component[i] = rMatrix.m[i][2];
        this[3].component[i] = rMatrix.m[i][3];
    }
}



// FUNCTION: SWBF2 0x006b4430
void RedRenderer::internalBeginConstants()
{
    RedRenderer::m_pmBoneMatricesPrev = 0;
    RedRenderer::m_pmObjWorldPrev = 0;
    RedRenderer::m_pPrimPrev = 0;
    RedRenderer::m_pLightingStatePrev = 0;
}

// FUNCTION: SWBF2 0x006b44f0
void RedRenderer::internalEndConstants()
{
    RedRenderer::m_pmBoneMatricesPrev = 0;
    RedRenderer::m_pmObjWorldPrev = 0;
    RedRenderer::m_pPrimPrev = 0;
    RedRenderer::m_pLightingStatePrev = 0;
}

// FUNCTION: SWBF2 0x006b71b0
void RedRenderer::internalShaderBeginEnd()
{
    if (RedRenderer::m_pPrevShader)
    {
        (RedRenderer::m_pPrevShader->*RedRenderer::m_pPrevShader->EndFunc)(RedRenderer::m_uiPrevShaderState, ((unsigned int)RedRenderer::m_PrevSortID >> 16) & 3);
        internalStateStackPop();
        RedRenderer::m_pPrevShader->Release();
    }
    RedRenderer::m_pPrevShader = 0;
    RedRenderer::m_uiPrevShaderState = 0;
    RedRenderer::m_PrevSortID = 0;
}

int GetPhasePass_(RenderPhaseT ePhase);

// FUNCTION: SWBF2 0x006b81e0
void RedRenderer::pcFlush(unsigned int uiPhases)
{
    internalShaderBeginEnd();
    if (uiPhases)
    {
        RedRenderer::internalBeginConstants();
    }

    for (int i = 0; i < m_opaqueQueues._numElements; ++i)
    {
        m_opaqueQueues._elements[i].lastkey_ = 0;
    }

    if (uiPhases & RENDERPHASE_OPAQUE)
    {
        int iFirst = GetPhasePass_(RENDERPHASE_OPAQUE);
        if (m_opaqueQueues._elements[iFirst]._numElements)
        {
            int iEnd = GetPhasePass_(RENDERPHASE_SHADOW);
            for (int i = iFirst; i != iEnd; ++i)
            {
                while (m_opaqueQueues._elements[i]._numElements)
                {
                    internalRenderFromHeap(m_opaqueQueues._elements[i]);
                }
            }
            internalShaderBeginEnd();
        }
    }
    if ((uiPhases & RENDERPHASE_PRESHADOW_TRANSPARENT) && !m_preShadowTransparentItems.IsEmpty())
    {
        do
            internalRenderFromHeap(m_preShadowTransparentItems);
        while (!m_preShadowTransparentItems.IsEmpty());
        internalShaderBeginEnd();
    }
    if (uiPhases & RENDERPHASE_SHADOW)
    {
        int iFirst = GetPhasePass_(RENDERPHASE_SHADOW);
        if (m_opaqueQueues._elements[iFirst]._numElements)
        {
            int iEnd = GetPhasePass_(RENDERPHASE_POSTSHADOW);
            for (int i = iFirst; i != iEnd; ++i)
            {
                while (m_opaqueQueues._elements[i]._numElements)
                {
                    internalRenderFromHeap(m_opaqueQueues._elements[i]);
                }
            }
            internalShaderBeginEnd();
        }
    }
    if (uiPhases & RENDERPHASE_POSTSHADOW)
    {
        int iFirst = GetPhasePass_(RENDERPHASE_POSTSHADOW);
        if (m_opaqueQueues._elements[iFirst]._numElements)
        {
            int iEnd = GetPhasePass_(RENDERPHASE_TRANSPARENT);
            for (int i = iFirst; i != iEnd; ++i)
            {
                while (m_opaqueQueues._elements[i]._numElements)
                {
                    internalRenderFromHeap(m_opaqueQueues._elements[i]);
                }
            }
            internalShaderBeginEnd();
        }
    }
    if ((uiPhases & RENDERPHASE_TRANSPARENT) && !m_transparentItems.IsEmpty())
    {
        do
            internalRenderFromHeap(m_transparentItems);
        while (!m_transparentItems.IsEmpty());
        internalShaderBeginEnd();
    }
    if ((uiPhases & RENDERPHASE_POSTTRANSPARENT) && !m_posttransparentItems.IsEmpty())
    {
        do
            internalRenderFromHeap(m_posttransparentItems);
        while (!m_posttransparentItems.IsEmpty());
        internalShaderBeginEnd();
    }

    RedRenderer::internalEndConstants();

    bool bEmpty = m_transparentItems.IsEmpty() && m_posttransparentItems.IsEmpty()
                  && m_preShadowTransparentItems.IsEmpty();
    for (int i = 0; i < m_opaqueQueues._numElements; ++i)
    {
        if (m_opaqueQueues._elements[i]._numElements > 0)
        {
            return;
        }
    }
    if (bEmpty)
    {
        RedRenderer::m_curRenderItemOffset = 0;
        if (!(uiPhases & 0x80000000))
        {
            RedRenderer::m_uiCurMatrixPoolOffset = 0;
            RedRenderer::m_uiCurLightingStatePoolOffset = 0;
        }
    }
}

// FUNCTION: SWBF2 0x006b76e0
void RedRenderer::internalUpdateSceneConstants()
{
    D3DXMATRIX mWorld;
    D3DXMatrixIdentity(&mWorld);
    if (stateManagerEnabled_)
    {
        dx::StateManager_DX::GetInstance().SetTransform(D3DTS_WORLD, &mWorld);
    }
    else
    {
        m_pd3dDevice->SetTransform(D3DTS_WORLD, &mWorld);
    }

    const RedCamera* pCamera = (const RedCamera*)RedRenderer::m_camera;
    PblMatrix& rView = *(PblMatrix*)&RedRenderer::m_mView;
    PblMatrix& rProj = RedRenderer::m_mProjection;
    const PblMatrix& rIdentity = gMatrixIdentity;

    rView = pCamera->GetMatrixInverse();
    RedRenderer::m_bSetTransform_View = false;
    rView.m[0][2] *= -1.0f;
    rView.m[1][2] *= -1.0f;
    rView.m[2][2] *= -1.0f;
    rView.m[3][2] *= -1.0f;

    float fNear, fFar, fWidth, fHeight;
    pCamera->GetFrustum(fNear, fFar, fWidth, fHeight);
    fFar = PROJECTION_FAR_PLANE;
    rProj = rIdentity;
    rProj.m[2][3] = 1.0f;
    rProj.m[3][3] = 0.0f;
    rProj.m[0][0] = fNear * 2.0f / fWidth;
    RedRenderer::m_bSetTransform_Projection = false;
    rProj.m[1][1] = fNear * 2.0f / fHeight;
    rProj.m[2][2] = fFar / (fFar - fNear);
    rProj.m[3][2] = fNear * -fFar / (fFar - fNear);

    if (RedRenderer::m_userNearClipPlaneEnable)
    {
        PblMatrix mClip;
        D3DXMatrixMultiply((D3DXMATRIX*)&mClip, (const D3DXMATRIX*)&rView,
                           (const D3DXMATRIX*)&rProj);
        mClip = mClip.GetInverse();
        mClip.Transpose4x4();

        PblVector4 vPlane(RedRenderer::m_userNearClipPlane.GetA(),
                         RedRenderer::m_userNearClipPlane.GetB(),
                         RedRenderer::m_userNearClipPlane.GetC(),
                         RedRenderer::m_userNearClipPlane.GetD());
        D3DXVECTOR4 vIn(vPlane.x, vPlane.y, vPlane.z, vPlane.w);
        D3DXVECTOR4 vClip;
        D3DXVec4Transform(&vClip, &vIn, (const D3DXMATRIX*)&mClip);
        if (vClip.w != 0.0f)
        {
            if (vClip.w > 0.0f)
            {
                vIn = D3DXVECTOR4(-vPlane.x, -vPlane.y, -vPlane.z, -vPlane.w);
                D3DXVECTOR4 vFlipped;
                D3DXVec4Transform(&vFlipped, &vIn, (const D3DXMATRIX*)&mClip);
                vClip = vFlipped;
            }
            PblMatrix mOblique = rIdentity;
            mOblique.m[0][2] = vClip.x;
            mOblique.m[1][2] = vClip.y;
            mOblique.m[2][2] = vClip.z;
            mOblique.m[3][2] = vClip.w;
            rProj *= mOblique;
        }
    }

    PblMatrix mOffset = rIdentity;
    mOffset.m[3][0] = 2.0f / (float)m_d3dpp.BackBufferWidth * RedRenderer::m_screenOffsetX;
    mOffset.m[3][1] = -(2.0f / (float)m_d3dpp.BackBufferHeight * RedRenderer::m_screenOffsetY);
    rProj *= mOffset;

    if (stateManagerEnabled_)
    {
        dx::StateManager_DX::GetInstance().SetTransform(D3DTS_VIEW, (const D3DMATRIX*)&rView);
    }
    else
    {
        m_pd3dDevice->SetTransform(D3DTS_VIEW, (const D3DMATRIX*)&rView);
    }
    if (stateManagerEnabled_)
    {
        dx::StateManager_DX::GetInstance().SetTransform(D3DTS_PROJECTION, (const D3DMATRIX*)&rProj);
    }
    else
    {
        m_pd3dDevice->SetTransform(D3DTS_PROJECTION, (const D3DMATRIX*)&rProj);
    }

    PblMatrix mViewProj;
    D3DXMatrixMultiply((D3DXMATRIX*)&mViewProj, (const D3DXMATRIX*)&rView,
                       (const D3DXMATRIX*)&rProj);
    RedRenderer::m_mViewProjection = mViewProj;

    if (m_renderCaps.pipeline != PIPELINE_FIXED)
    {
        pcRedVertexShaderConstantRegister* pRegs = m_VSConstants.GetRegisterArray(2, 7);
        pRegs[2].SetMatrix4x4(RedRenderer::m_mViewProjection);

        const PblMatrix& rCamera = ((const RedCamera*)RedRenderer::m_camera)->GetMatrix();
        pRegs[6].component[0] = rCamera.m[3][0];
        pRegs[6].component[1] = rCamera.m[3][1];
        pRegs[6].component[2] = rCamera.m[3][2];
        pRegs[6].component[3] = 1.0f;

        float fFogStart, fFogEnd;
        GetFogRange(fFogStart, fFogEnd);
        if (fFogEnd > fFogStart)
        {
            float fScale = 1.0f / (fFogEnd - fFogStart);
            pRegs[7].component[0] = -fScale;
            pRegs[7].component[1] = fScale * fFogEnd;
        }
        else
        {
            pRegs[7].component[0] = 0.0f;
            pRegs[7].component[1] = 1.0f;
        }

        if (RedRenderer::m_fWorldFogStart > RedRenderer::m_fWorldFogEnd)
        {
            float fScale = 1.0f / (RedRenderer::m_fWorldFogEnd - RedRenderer::m_fWorldFogStart);
            pRegs[7].component[2] = -fScale;
            pRegs[7].component[3] = RedRenderer::m_fWorldFogEnd * fScale;
        }
        else
        {
            pRegs[7].component[2] = 0.0f;
            pRegs[7].component[3] = 1.0f;
        }

        if (m_fNearSceneStart > 0.0f && m_fNearSceneEnd > m_fNearSceneStart)
        {
            float fScale = 1.0f / (m_fNearSceneEnd - m_fNearSceneStart);
            pRegs[8].component[0] = -fScale;
            pRegs[8].component[1] = m_fNearSceneEnd * fScale;
        }
        else
        {
            pRegs[8].component[0] = 0.0f;
            pRegs[8].component[1] = 1.0f;
        }
        pRegs[8].component[2] = RedRenderer::m_lightingScale;
        pRegs[8].component[3] = 1.0f;

        m_VSConstants.Update();
    }
    else
    {

        float fScale = 0.0f;
        if (m_fNearSceneStart > 0.0f && m_fNearSceneEnd > m_fNearSceneStart)
        {
            fScale = 1.0f / (m_fNearSceneEnd - m_fNearSceneStart);
        }
        PblMatrix& rFade = RedRenderer::m_nearSceneFadeTexTransform;
        memset(&rFade, 0, 2 * sizeof(rFade.m[0]));
        rFade.m[2][0] = fScale;
        rFade.m[2][1] = 0.0f;
        rFade.m[2][2] = 0.0f;
        rFade.m[2][3] = 0.0f;
        rFade.m[3][0] = -(m_fNearSceneStart * fScale);
        rFade.m[3][1] = 0.0f;
        rFade.m[3][2] = 0.0f;
        rFade.m[3][3] = 1.0f;
    }

    RedRenderer::internalBeginConstants();
}

// SYNTHETIC: SWBF2 0x006b0060
// RedAmbientLight::`scalar deleting destructor'

// SYNTHETIC: SWBF2 0x006afee0
// RedLightingState::~RedLightingState

// SYNTHETIC: SWBF2 0x006b0090
// RedLight::`scalar deleting destructor'

// TEMPLATE: SWBF2 0x006b00d0
// util::Vector<util::TKeyPair_<RenderItem *,unsigned int>,util::BaseArray<util::TKeyPair_<RenderItem *,unsigned int>,util::TNewArrayAlloc<util::TKeyPair_<RenderItem *,unsigned int> > > >::Add
template bool util::Vector<util::TKeyPair_<RenderItem*, unsigned int> >::Add(util::TKeyPair_<RenderItem*, unsigned int> const&);

// TEMPLATE: SWBF2 0x006b3110
// util::VariableSet<util::SingletonAllocator<util::DefaultStaticAllocator> >::ResetAll
template void util::VariableSet<util::SingletonAllocator<util::DefaultStaticAllocator> >::ResetAll();

// FUNCTION: SWBF2 0x006b0270
PblMatrix* RedRenderer::AllocBoneMatricesInCache(unsigned int uiCount)
{
    unsigned int uiOffset = (unsigned int)RedRenderer::m_uiCurMatrixPoolOffset;
    unsigned int uiStart = 0;
    const bool bBoneMatrixPoolHasRoom = PoolMath::PoolAlloc(3062, uiOffset, uiCount, uiStart);
    if (!ensure(bBoneMatrixPoolHasRoom))
    {
        return 0;
    }
    RedRenderer::m_uiCurMatrixPoolOffset = uiOffset;
    return &RedRenderer::m_amMatrixPool[uiStart];
}

// FUNCTION: SWBF2 0x006b02a0
RedLightingState* RedRenderer::AllocLightingStateInCache()
{
    unsigned int uiIndex = RedRenderer::m_uiCurLightingStatePoolOffset;
    RedLightingState* pState = &m_aLightingStatePool[uiIndex];
    RedRenderer::m_uiCurLightingStatePoolOffset = (uiIndex + 1 < 2048 ? uiIndex : 0) + 1;
    memset(pState, 0, sizeof(RedLightingState));
    return pState;
}

// FUNCTION: SWBF2 0x006b02e0
const PblMatrix* RedRenderer::AllocMatrixInCache(const PblMatrix& mat)
{
    PblMatrix* pMatrix = &RedRenderer::m_amMatrixPool[RedRenderer::m_uiCurMatrixPoolOffset];
    if (RedRenderer::m_uiCurMatrixPoolOffset + 1 >= 3062)
    {
        RedRenderer::m_uiCurMatrixPoolOffset = 0;
    }
    *pMatrix = mat;
    RedRenderer::m_uiCurMatrixPoolOffset = RedRenderer::m_uiCurMatrixPoolOffset + 1;
    return pMatrix;
}

// GLOBAL: SWBF2 0x007de2b0

bool sWaitForFrameQuery = true;

#ifdef OPENSWBF2_TEST
RedPacingState RedGetPacingState()
{
    RedPacingState kState;
    kState.uFps = DisplayCfg::gDisplay.uiFps;
    kState.ulInterval = RedRenderer::m_d3dpp.PresentationInterval;
    kState.bWaitQuery = sWaitForFrameQuery;
    kState.pcTimer = FrameLimiter::KindName(FrameLimiter::Kind());
    return kState;
}

RedShaderConstantsProbe RedProbeShaderConstants(unsigned int uiRenderTypeHash)
{
    static const D3DRENDERSTATETYPE kaeRender[] = { D3DRS_FOGCOLOR,        D3DRS_FOGENABLE, D3DRS_TEXTUREFACTOR,
                                                    D3DRS_ALPHATESTENABLE, D3DRS_ALPHAREF,  D3DRS_ALPHAFUNC };
    static const unsigned long kaulRender[] = { 0xFF406080, TRUE, 0x80FF4020, TRUE, 0x7F, D3DCMP_GREATER };
    static const D3DTEXTURESTAGESTATETYPE kaeBump[] = { D3DTSS_BUMPENVMAT00, D3DTSS_BUMPENVMAT01,
                                                        D3DTSS_BUMPENVMAT10, D3DTSS_BUMPENVMAT11 };
    static const float kafBump[] = { 0.25f, -0.5f, 0.75f, 2.0f };
    const unsigned int kuiRender = sizeof(kaeRender) / sizeof(kaeRender[0]);

    RedShaderConstantsProbe kProbe;
    memset(&kProbe, 0, sizeof(kProbe));
    const pcRedShaderDef* pDef = pcRedShader::FindDef(uiRenderTypeHash);
    IDirect3DDevice9* pDevice = RedRenderer::pcGetDevice();
    if (g_bNoRender || !pDevice || !pDef || pDef->m_uiNumStates == 0)
    {
        return kProbe;
    }

    dx::StateManager_DX& rSM = dx::StateManager_DX::GetInstance();
    const pcRedVertexShader* pVertexBefore = RedRenderer::m_curVertexShader;
    const pcRedPixelShader* pPixelBefore = RedRenderer::m_curPixelShader;
    const bool bHlslBefore = rSM.GetHlslPrograms();
    unsigned long aulRenderBefore[kuiRender];
    unsigned long aulBumpBefore[4];
    for (unsigned int i = 0; i < kuiRender; ++i)
    {
        aulRenderBefore[i] = RedRenderer::m_curRenderStateMode[kaeRender[i]];
    }
    for (unsigned int i = 0; i < 4; ++i)
    {
        aulBumpBefore[i] = RedRenderer::m_curTextureStageState[3][kaeBump[i]];
    }
    const unsigned long ulFlagsBefore1 = RedRenderer::m_curTextureStageState[1][D3DTSS_TEXTURETRANSFORMFLAGS];
    const unsigned long ulFlagsBefore3 = RedRenderer::m_curTextureStageState[3][D3DTSS_TEXTURETRANSFORMFLAGS];

    pDef->LoadVertexAndPixelShader(0, 0, 0);
    kProbe.bHlsl = rSM.GetHlslPrograms();
    for (unsigned int i = 0; i < kuiRender; ++i)
    {
        RedRenderer::pcSetRenderState(kaeRender[i], kaulRender[i]);
    }
    for (unsigned int i = 0; i < 4; ++i)
    {
        unsigned long ulBits;
        memcpy(&ulBits, &kafBump[i], sizeof(ulBits));
        RedRenderer::pcSetTextureStageState(3, kaeBump[i], ulBits);
    }
    RedRenderer::pcSetTextureStageState(1, D3DTSS_TEXTURETRANSFORMFLAGS, D3DTTFF_PROJECTED);
    RedRenderer::pcSetTextureStageState(3, D3DTSS_TEXTURETRANSFORMFLAGS, D3DTTFF_PROJECTED);
    rSM.FlushState();
    bool bRead = SUCCEEDED(pDevice->GetPixelShaderConstantF(8, kProbe.afConstants[0], 8));
    bRead = SUCCEEDED(pDevice->GetRenderState(D3DRS_ALPHATESTENABLE, &kProbe.ulDeviceAlphaTest)) && bRead;
    kProbe.ulHeldAlphaTest = rSM.m_CurrentState.m_RenderStates[D3DRS_ALPHATESTENABLE];

    RedRenderer::pcSetRenderState(D3DRS_ALPHATESTENABLE, FALSE);
    rSM.FlushState();
    float afTestOff[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
    bRead = SUCCEEDED(pDevice->GetPixelShaderConstantF(9, afTestOff, 1)) && bRead;
    kProbe.fReferenceTestOff = afTestOff[1];

    for (unsigned int i = 0; i < kuiRender; ++i)
    {
        RedRenderer::pcSetRenderState(kaeRender[i], aulRenderBefore[i]);
    }
    for (unsigned int i = 0; i < 4; ++i)
    {
        RedRenderer::pcSetTextureStageState(3, kaeBump[i], aulBumpBefore[i]);
    }
    RedRenderer::pcSetTextureStageState(1, D3DTSS_TEXTURETRANSFORMFLAGS, ulFlagsBefore1);
    RedRenderer::pcSetTextureStageState(3, D3DTSS_TEXTURETRANSFORMFLAGS, ulFlagsBefore3);
    RedRenderer::pcLoadVertexShader(pVertexBefore);
    RedRenderer::pcLoadPixelShader(pPixelBefore);
    rSM.SetHlslPrograms(bHlslBefore);
    rSM.FlushState();
    kProbe.bProbed = bRead;
    return kProbe;
}

RedShaderVariantProbe RedProbeShaderVariant(unsigned int uiRenderTypeHash, unsigned int uiState, unsigned int uiPass,
                                            unsigned int uiSlot, unsigned int uiStage)
{
    RedShaderVariantProbe kProbe;
    memset(&kProbe, 0, sizeof(kProbe));
    const pcRedShaderDef* pDef = pcRedShader::FindDef(uiRenderTypeHash);
    RedTexture* apTextures[3] = { RedTexture::Find(PblHash("white")), RedTexture::Find(PblHash("cube_normalizationmap")),
                                  RedTexture::Find(PblHash("attenuation_volume")) };
    IDirect3DDevice9* pDevice = RedRenderer::pcGetDevice();
    if (!pDef || !pDef->m_bHlsl || uiState >= pDef->m_uiNumStates || uiPass >= pDef->m_states[uiState].uiNumPasses ||
        uiStage >= pcShaderVariant::NUM_STAGES || !apTextures[0] || !apTextures[1] || !apTextures[2] || !pDevice ||
        g_bNoRender)
    {
        return kProbe;
    }

    dx::StateManager_DX& rSM = dx::StateManager_DX::GetInstance();
    const pcRedVertexShader* pVertexBefore = RedRenderer::m_curVertexShader;
    const pcRedPixelShader* pPixelBefore = RedRenderer::m_curPixelShader;
    const bool bHlslBefore = rSM.GetHlslPrograms();
    RedTexture* apBefore[pcShaderVariant::NUM_STAGES];
    for (unsigned int i = 0; i < pcShaderVariant::NUM_STAGES; ++i)
    {
        apBefore[i] = RedRenderer::m_curSetTextures[i];
        RedRenderer::pcSetTexture(i, apTextures[0]);
    }

    pDef->LoadVertexAndPixelShader(uiState, uiPass, uiSlot);
    const pcRedPixelShader* pProgram = RedRenderer::m_curPixelShader;
    kProbe.bHlsl = rSM.GetHlslPrograms();
    kProbe.uiVariants = pProgram ? pProgram->m_uiNumVariants : 0;
    bool bRead = pProgram != 0;
    for (unsigned int t = 0; t < 3 && bRead; ++t)
    {
        RedRenderer::pcSetTexture(uiStage, apTextures[t]);
        rSM.FlushState();
        IDirect3DPixelShader9* pBound = 0;
        bRead = SUCCEEDED(pDevice->GetPixelShader(&pBound)) && pBound != 0;
        kProbe.aiVariant[t] = -1;
        for (unsigned int v = 0; bRead && v < pProgram->m_uiNumVariants; ++v)
        {
            if (pProgram->Variant(v) == pBound)
            {
                kProbe.aiVariant[t] = (int)v;
            }
        }
        if (pBound)
        {
            pBound->Release();
        }
    }

    for (unsigned int i = 0; i < pcShaderVariant::NUM_STAGES; ++i)
    {
        RedRenderer::pcSetTexture(i, apBefore[i]);
    }
    RedRenderer::pcLoadVertexShader(pVertexBefore);
    RedRenderer::pcLoadPixelShader(pPixelBefore);
    rSM.SetHlslPrograms(bHlslBefore);
    rSM.FlushState();
    kProbe.bProbed = bRead;
    return kProbe;
}
#endif

// GLOBAL: SWBF2 0x007de2b2

bool sEnableOcclusionQueries = true;

// FUNCTION: SWBF2 0x006b03e0
bool RedRenderer::BeginFrame()
{
    if (sWaitForFrameQuery && m_pd3dQuery)
    {
        BOOL bData;
        while (dx::StateManager_DX::GetInstance().GetQueryData(m_pd3dQuery, &bData, sizeof(bData), D3DGETDATA_FLUSH) == S_FALSE)
        {
            Sleep(0);
        }
    }

    const HRESULT hrCoop = m_pd3dDevice->TestCooperativeLevel();
    if (!sPendingApply.bSet)
    {
        sStageArm = false;
    }
    if (m_bResourcesReleased && hrCoop == D3DERR_DEVICELOST)
    {
        sResetFailures = 0;
        sResetRevertUsed = false;
        return false;
    }

    if ((sPendingApply.bSet || sForceReset) && !m_bResourcesReleased && hrCoop == D3D_OK)
    {
        if (sPendingApply.bSet)
        {
            m_d3dpp = sPendingApply.pp;
            m_displayMode = sPendingApply.eMode;
            m_clientW = sPendingApply.uiClientW;
            m_clientH = sPendingApply.uiClientH;
            sInFlightTag = sPendingApply.kTag;
            sPendingApply.bSet = false;
            sStageArm = false;
            sApplyPhase = DisplayLogic::kApplyResetting;
        }
        internalReset();
        if (m_bResourcesReleased)
        {
            return false;
        }
    }

    if (m_bResourcesReleased || hrCoop == D3DERR_DEVICENOTRESET)
    {
        internalReset();
        if (m_bResourcesReleased)
        {
            return false;
        }
    }
    else if (FAILED(hrCoop) && hrCoop != D3DERR_DEVICELOST)
    {
        LOG(LogRender, Fatal, "device lost state unrecoverable");
        RedWarning::DialogBoxMessage("Device reset failed!");
        pcCrash::FatalReset(hrCoop, 0, 0);
    }

    ResetScriptFrame();

    m_pd3dDevice->Clear(0, 0, D3DCLEAR_TARGET | D3DCLEAR_ZBUFFER | D3DCLEAR_STENCIL,
                        (((((unsigned int)m_clearColor.a << 8) | m_clearColor.r) << 8
                          | m_clearColor.g) << 8) | m_clearColor.b,
                        1.0f, 0);

    ++RedRenderer::m_frameNumber;
    RedRenderer::m_occlusionQueryFlushOffset = 0;
    RedRenderer::m_curVisibilityIndex = (RedRenderer::m_frameNumber & 1) ? 0x7E8 : 0;
    sOcclusionQuerySubmitIndex = (RedRenderer::m_frameNumber & 1) ? 700 : 0;

    // GLOBAL: SWBF2 0x008eed60
    static util::VariableSet<util::SingletonAllocator<util::DefaultStaticAllocator> >& s_perFrame =
        util::Globals::GetInstance().GetSet("perFrame");
    s_perFrame.ResetAll();
    return true;
}

// FUNCTION: SWBF2 0x006b0560
void RedRenderer::BeginScene()
{
    m_pd3dDevice->BeginScene();
    RedRenderer::m_curRenderItemOffset = 0;
    RedRenderer::m_uiCurMatrixPoolOffset = 0;
    RedRenderer::m_uiCurLightingStatePoolOffset = 0;
    internalUpdateSceneConstants();
}

static IDirect3DSwapChain9* sShellChain;
static IDirect3DSurface9* sShellSurface;
static unsigned int sShellW;
static unsigned int sShellH;
static bool sShellLinear;
static bool sShellRegistered;
static bool sShellFailLogged;
static bool sShellActive;
static bool sShellFailed;
static unsigned int sShellFailW;
static unsigned int sShellFailH;
static unsigned int sShellLogBackW;
static unsigned int sShellLogBackH;
static unsigned int sShellLogW;
static unsigned int sShellLogH;

void RedRenderer::pcSetShellActive(bool bShell)
{
    sShellActive = bShell;
}

static void ReleaseShellStretch()
{
    if (sShellSurface)
    {
        sShellSurface->Release();
        sShellSurface = 0;
    }
    if (sShellChain)
    {
        sShellChain->Release();
        sShellChain = 0;
    }
    sShellW = 0;
    sShellH = 0;
}

static void __cdecl ShellStretchReset(ResetFlagsT eFlags)
{
    if (eFlags & RESETFLAGS_FREE_RESOURCES)
    {
        ReleaseShellStretch();
        sShellFailed = false;
    }
}

static void ShellStretchFailed(HRESULT hr)
{
    if (!sShellFailLogged)
    {
        sShellFailLogged = true;
        LOG(LogRender, Warning, "Display shell stretch unavailable hr=0x%08X",
            (unsigned int)hr);
        PCCRASH_TEST_ONLY(pcCrash::NoteScenario(pcCrash::kScenarioShellStretchUnavailable, (unsigned int)hr));
    }
}

static bool EnsureShellStretch(bool bIsShell)
{
    if (RedRenderer::m_bResourcesReleased || !RedRenderer::m_pBackBufferSurface ||
        !RedRenderer::m_pd3dDevice)
    {
        return false;
    }
    const D3DPRESENT_PARAMETERS& pp = RedRenderer::m_d3dpp;
    DisplayLogic::DisplayMode eMode =
        pp.Windowed ? RedRenderer::m_displayMode : DisplayLogic::kModeFullscreen;
    unsigned int uiClientW = RedRenderer::m_clientW;
    unsigned int uiClientH = RedRenderer::m_clientH;
    if (GetResetScript().eKind == kResetKindShellStretch)
    {
        bIsShell = true;
        eMode = DisplayLogic::kModeWindowed;
        uiClientW = pp.BackBufferWidth * 2;
        uiClientH = pp.BackBufferHeight * 2;
    }
    const DWORD dwLinear = D3DPTFILTERCAPS_MINFLINEAR | D3DPTFILTERCAPS_MAGFLINEAR;
    const bool bLinearCaps =
        (RedRenderer::m_deviceCaps.StretchRectFilterCaps & dwLinear) == dwLinear;
    const DisplayLogic::ShellStretch kPlan =
        DisplayLogic::ShellStretchPlan(eMode, bIsShell, pp.BackBufferWidth, pp.BackBufferHeight,
                                       uiClientW, uiClientH, bLinearCaps);
    if (!kPlan.bActive)
    {
        ReleaseShellStretch();
        return false;
    }
    if (sShellFailed && sShellFailW == uiClientW && sShellFailH == uiClientH)
    {
        return false;
    }
    sShellLinear = kPlan.bLinear;
    if (sShellChain && sShellSurface && sShellW == uiClientW && sShellH == uiClientH)
    {
        return true;
    }
    if (!sShellRegistered)
    {
        RedRenderer::pcRegisterResetFunction(&ShellStretchReset);
        sShellRegistered = true;
    }
    ReleaseShellStretch();
    D3DPRESENT_PARAMETERS kChain = pp;
    kChain.BackBufferWidth = uiClientW;
    kChain.BackBufferHeight = uiClientH;
    kChain.BackBufferCount = 1;
    kChain.Windowed = TRUE;
    kChain.SwapEffect = D3DSWAPEFFECT_DISCARD;
    kChain.MultiSampleType = D3DMULTISAMPLE_NONE;
    kChain.MultiSampleQuality = 0;
    kChain.EnableAutoDepthStencil = FALSE;
    kChain.Flags = 0;
    kChain.FullScreen_RefreshRateInHz = 0;
    kChain.hDeviceWindow = hGlobalWnd;
    IDirect3DSwapChain9* pChain = 0;
    HRESULT hr = RedRenderer::m_pd3dDevice->CreateAdditionalSwapChain(&kChain, &pChain);
    if (SUCCEEDED(hr) && !pChain)
    {
        hr = E_FAIL;
    }
    if (SUCCEEDED(hr))
    {
        sShellChain = pChain;
        IDirect3DSurface9* pSurface = 0;
        hr = sShellChain->GetBackBuffer(0, D3DBACKBUFFER_TYPE_MONO, &pSurface);
        if (SUCCEEDED(hr) && !pSurface)
        {
            hr = E_FAIL;
        }
        sShellSurface = pSurface;
    }
    if (FAILED(hr))
    {
        ShellStretchFailed(hr);
        ReleaseShellStretch();
        sShellFailed = true;
        sShellFailW = uiClientW;
        sShellFailH = uiClientH;
        return false;
    }
    sShellW = uiClientW;
    sShellH = uiClientH;
    if (sShellLogBackW != pp.BackBufferWidth || sShellLogBackH != pp.BackBufferHeight ||
        sShellLogW != uiClientW || sShellLogH != uiClientH)
    {
        sShellLogBackW = pp.BackBufferWidth;
        sShellLogBackH = pp.BackBufferHeight;
        sShellLogW = uiClientW;
        sShellLogH = uiClientH;
        LOG(LogRender, Inform, "Display shell stretch %s %ux%u->%ux%u",
            sShellLinear ? "linear" : "none", pp.BackBufferWidth, pp.BackBufferHeight, uiClientW,
            uiClientH);
        PCCRASH_TEST_ONLY(pcCrash::NoteScenario(pcCrash::kScenarioShellStretch, pp.BackBufferWidth,
                                                pp.BackBufferHeight, uiClientW, uiClientH, 0, 0, 0,
                                                sShellLinear ? "linear" : "none"));
    }
    return true;
}

// FUNCTION: SWBF2 0x006b0600
void RedRenderer::Cleanup()
{
    internalCleanupOcclusionQuery();

    for (int i = 0; i < MAX_SYSTEM_SHADER; ++i)
    {
        if (m_systemShaders[i])
        {
            m_systemShaders[i]->Release();
        }
        m_systemShaders[i] = 0;
    }

    if (m_pd3dQuery)
    {
        m_pd3dQuery->Release();
    }
    m_pd3dQuery = 0;

    pcRedShader::Cleanup();
    pcRedVertexBuffer::Cleanup();
    pcRedIndexBuffer::Cleanup();
    pcRedVertexFormat::Cleanup();

    RedRenderer::m_curPixelShader = 0;
    RedRenderer::m_curVertexShader = 0;
    RedRenderer::m_curFormat = 0;

    GammaPass::ReleaseDefault();
    ReleaseShellStretch();
    if (m_pBackBufferSurface)
    {
        m_pBackBufferSurface->Release();
    }
    m_pBackBufferSurface = 0;
    if (m_pDepthSurface)
    {
        m_pDepthSurface->Release();
    }
    m_pDepthSurface = 0;
    m_bResourcesReleased = true;
    sResetFailures = 0;
    sResetAttempts = 0;
    sResetRevertUsed = false;
    sApplyPhase = DisplayLogic::kApplyNone;
    sForceReset = false;
    sPendingApply.bSet = false;
    sApplyNotice = 0;
    sStageArm = false;
    sNoticeTag.bValid = false;

    delete m_buffers[0];
    m_buffers[0] = 0;
    delete m_buffers[1];
    m_buffers[1] = 0;
    delete m_buffers[2];
    m_buffers[2] = 0;

    RedRenderer::m_camera = 0;
    RedRenderer::m_frameNumber = 0;

    for (int i = 0; i < 64; ++i)
    {
        SortHeap& rQueue = m_opaqueQueues._elements[i];
        if (rQueue.Reserve_(0, true))
        {
            rQueue._numElements = 0;
        }
    }
    if (m_opaqueQueues.Reserve_(0, true))
    {
        m_opaqueQueues._numElements = 0;
    }

    m_transparentItems.Flush();
    m_preShadowTransparentItems.Flush();
    m_posttransparentItems.Flush();

    memset(m_VSConstants.m_Registers, 0, sizeof(m_VSConstants.m_Registers));
    m_VSConstants.m_iMinConstantSet = 96;
    m_VSConstants.m_iMaxConstantSet = 0;

    RedRenderer::m_PrevSortID = 0;
    RedRenderer::m_pPrevShader = 0;
    RedRenderer::m_uiPrevShaderState = 0;
    RedRenderer::m_iImmediateMode = 0;

    memset(&RedRenderer::m_aLightingStatePool[2048], 0, sizeof(RedLightingState));
    memset(&RedRenderer::m_aLightingStatePool[2049], 0, sizeof(RedLightingState));
    memset(&RedRenderer::m_aLightingStatePool[2050], 0, sizeof(RedLightingState));
    RedRenderer::m_pLightingState = &RedRenderer::m_aLightingStatePool[2048];

    dx::StateManager_DX::ClearInstance();
}

// FUNCTION: SWBF2 0x006b08f0
void RedRenderer::CleanupStatic()
{
    GammaPass::Shutdown();
    if (m_pd3dDevice)
    {
        m_pd3dDevice->Release();
    }
    m_pd3dDevice = 0;
    if (m_pD3D)
    {
        m_pD3D->Release();
    }
    m_pD3D = 0;
}

// FUNCTION: SWBF2 0x006b09e0
IDirect3D9* RedRenderer::CreateFakeD3D()
{
    return new FakeD3D;
}

// FUNCTION: SWBF2 0x006b0a00
IDirect3DDevice9* RedRenderer::CreateFakeDevice()
{
    return new FakeD3DDevice;
}

// FUNCTION: SWBF2 0x006b0ca0
void RedRenderer::EndFrame()
{
    pcRedVertexBuffer::FlushAllDynamicVertexBuffers();
    pcRedIndexBuffer::FlushAllDynamicIndexBuffers();
    FlushOcclusionQueries();
    GammaPass::Draw();
    HRESULT hr = D3DERR_INVALIDCALL;
    bool bPresented = false;
    if (EnsureShellStretch(sShellActive))
    {
        hr = dx::StateManager_DX::GetInstance().StretchRect(m_pBackBufferSurface, 0, sShellSurface, 0,
                                                            sShellLinear ? D3DTEXF_LINEAR : D3DTEXF_NONE);
        if (SUCCEEDED(hr))
        {
            hr = sShellChain->Present(0, 0, 0, 0, 0);
        }
        bPresented = SUCCEEDED(hr);
        if (!bPresented && hr != D3DERR_DEVICELOST)
        {
            ShellStretchFailed(hr);
        }
    }
    if (!bPresented)
    {
        hr = m_pd3dDevice->Present(0, 0, 0, 0);
    }
    LARGE_INTEGER now;
    QueryPerformanceCounter(&now);
    if (sLastPresentTicks.QuadPart != 0)
    {
        LARGE_INTEGER freq;
        QueryPerformanceFrequency(&freq);
        double dPeriod = 0.0;
        if (freq.QuadPart > 0)
        {
            dPeriod = (double)(now.QuadPart - sLastPresentTicks.QuadPart) / (double)freq.QuadPart;
        }
        DisplayLogic::PresentWatchStep(sPresentWatch,
                                       m_d3dpp.PresentationInterval != D3DPRESENT_INTERVAL_IMMEDIATE,
                                       hr == D3D_OK, IsIconic(hGlobalWnd) == 0, dPeriod,
                                       sWatchRefreshHz);
    }
    sLastPresentTicks = now;
    if (m_pd3dQuery && hr != D3DERR_DEVICELOST)
    {
        dx::StateManager_DX::GetInstance().IssueQuery(m_pd3dQuery, D3DISSUE_END);
    }
    if (sApplyPhase == DisplayLogic::kApplyAwaitPresent)
    {
        const DisplayLogic::ApplyStep kStep =
            DisplayLogic::ApplyPhaseStep(sApplyPhase, DisplayLogic::PresentEvent(hr));
        sApplyPhase = kStep.ePhase;
        if (kStep.eAction == DisplayLogic::kActPromote)
        {
            PromoteApplied();
        }
        if (kStep.eAction == DisplayLogic::kActRevert)
        {
            BeginRevert(hr);
        }
    }
}

// FUNCTION: SWBF2 0x006b0cf0
void RedRenderer::EndScene()
{
    Flush();
    pcRedVertexBuffer::FlushAllDynamicVertexBuffers();
    m_pd3dDevice->EndScene();
}

// FUNCTION: SWBF2 0x006b0d50
void RedRenderer::Flush()
{
    pcFlush(RENDERPHASE_ALL);
    RedRenderer::m_pLightingState = &RedRenderer::m_aLightingStatePool[2048];
}

// GLOBAL: SWBF2 0x007fb07a
bool bSortMaterial;

// FUNCTION: SWBF2 0x006b18a0
unsigned int GetShaderID_(const pcRedShader* pShader, const RenderItem* pItem, unsigned int uiPass)
{
    if (pShader->m_material && bSortMaterial)
    {
        return (unsigned int)const_cast<pcRedShader*>(pShader)->GetDiffuseMapHash(
            pItem, (int)uiPass);
    }
    return pShader->GetID(uiPass);
}

struct OcclusionQueryT
{
    PblMatrix worldMat;
    OcclusionQueryShapeT shape;
    IDirect3DQuery9* pVisibilityQuery;
};
 

// SYNTHETIC: SWBF2 0x006afc80
// OcclusionQueryT::OcclusionQueryT
// SYNTHETIC: SWBF2 0x00407650
// `dynamic initializer for 'RedRenderer::m_occlusionQueries''

// GLOBAL: SWBF2 0x007fbf60
// RedRenderer::m_occlusionQueries
OcclusionQueryT RedRenderer::m_occlusionQueries[1400];

// SYNTHETIC: SWBF2 0x00407740
// `dynamic initializer for 'RedRenderer::m_userNearClipPlane''

// GLOBAL: SWBF2 0x008eed10
// RedRenderer::m_userNearClipPlane
PblPlane RedRenderer::m_userNearClipPlane;

// SYNTHETIC: SWBF2 0x00407670
// `dynamic initializer for 'RedRenderer::m_opaqueQueues''
// SYNTHETIC: SWBF2 0x00769810
// `dynamic atexit destructor for 'RedRenderer::m_opaqueQueues''

// GLOBAL: SWBF2 0x008174e0
// RedRenderer::m_opaqueQueues
util::Vector<RedRenderer::SortHeap> RedRenderer::m_opaqueQueues;
// SYNTHETIC: SWBF2 0x004076b0
// `dynamic initializer for 'RedRenderer::m_preShadowTransparentItems''
// SYNTHETIC: SWBF2 0x00769830
// `dynamic atexit destructor for 'RedRenderer::m_preShadowTransparentItems''

// GLOBAL: SWBF2 0x007fbec8
// RedRenderer::m_preShadowTransparentItems
TransparentHeap<RenderItem*, unsigned int> RedRenderer::m_preShadowTransparentItems(100);
// SYNTHETIC: SWBF2 0x00407710
// `dynamic initializer for 'RedRenderer::m_transparentItems''
// SYNTHETIC: SWBF2 0x00769860
// `dynamic atexit destructor for 'RedRenderer::m_transparentItems''

// GLOBAL: SWBF2 0x0086ac50
// RedRenderer::m_transparentItems
TransparentHeap<RenderItem*, unsigned int> RedRenderer::m_transparentItems(800);
// SYNTHETIC: SWBF2 0x00407680
// `dynamic initializer for 'RedRenderer::m_posttransparentItems''
// SYNTHETIC: SWBF2 0x00769820
// `dynamic atexit destructor for 'RedRenderer::m_posttransparentItems''

// GLOBAL: SWBF2 0x0086ac74
// RedRenderer::m_posttransparentItems
TransparentHeap<RenderItem*, unsigned int> RedRenderer::m_posttransparentItems(512);

// SYNTHETIC: SWBF2 0x00407590
// `dynamic initializer for 'RedRenderer::m_amMatrixPool''

// GLOBAL: SWBF2 0x008bef50
// RedRenderer::m_amMatrixPool
PblMatrix RedRenderer::m_amMatrixPool[3062];

// SYNTHETIC: SWBF2 0x004076e0
// `dynamic initializer for 'RedRenderer::m_renderItemPool''
// SYNTHETIC: SWBF2 0x00769840
// `dynamic atexit destructor for 'RedRenderer::m_renderItemPool''

// GLOBAL: SWBF2 0x008174f0
// RedRenderer::m_renderItemPool
RenderItem RedRenderer::m_renderItemPool[4748];

// SYNTHETIC: SWBF2 0x00407560
// `dynamic initializer for 'RedRenderer::m_aLightingStatePool''
// SYNTHETIC: SWBF2 0x007697f0
// `dynamic atexit destructor for 'RedRenderer::m_aLightingStatePool''
// SYNTHETIC: SWBF2 0x006afd70
// RedLightingState::RedLightingState

// GLOBAL: SWBF2 0x0086ad10
// RedRenderer::m_aLightingStatePool
RedLightingState RedRenderer::m_aLightingStatePool[2051];

// SYNTHETIC: SWBF2 0x00407630
// `dynamic initializer for 'RedRenderer::m_mViewUndo''

// GLOBAL: SWBF2 0x007fbee0
// RedRenderer::m_mViewUndo
PblMatrix RedRenderer::m_mViewUndo;
// SYNTHETIC: SWBF2 0x00407600
// `dynamic initializer for 'RedRenderer::m_mProjectionUndo''

// GLOBAL: SWBF2 0x007fbf20
// RedRenderer::m_mProjectionUndo
PblMatrix RedRenderer::m_mProjectionUndo;
// FUNCTION: SWBF2 0x006b0d70
void RedRenderer::FlushOcclusionQueries()
{
    if (g_bNoRender)
    {
        return;
    }

    const bool bOcclusionFlushPoolHasRoom = PoolMath::RenderItemHasRoom(RedRenderer::m_curRenderItemOffset, 0x128c);
    if (!ensure(bOcclusionFlushPoolHasRoom))
    {
        return;
    }

    unsigned int uiCaps = m_systemShaders[SYSTEM_SHADER_ZPREPASS]->GetShaderDef()->m_states[0].pass[0].uiPassCaps;

    RenderItem* pItem = &m_renderItemPool[RedRenderer::m_curRenderItemOffset++];
    pItem->pBoneMatrices = 0;
    pItem->numBoneMatrices = 0;
    pItem->pShadingState = 0;
    pItem->pRootShader = m_systemShaders[SYSTEM_SHADER_NORMAL];
    pItem->pShaderChain[0] = m_systemShaders[SYSTEM_SHADER_ZPREPASS];
    pItem->uiShaderChainSize = 1;
    pItem->uiCurrentShader = 0;
    pItem->uiShaderState = 0;
    pItem->flags = 48;
    pItem->pLightingState = &RedRenderer::m_aLightingStatePool[2049];
    pItem->uiEnvState = 0;
    pItem->pVisibilityQuery = 0;

    SortIdT sortId;
    sortId.id = 0;
    sortId.o_tnl = internalGetTransformAndLightingID(0x1002, 0, uiCaps);
    sortId.o_customID = GetShaderID_(m_systemShaders[SYSTEM_SHADER_ZPREPASS], pItem, 0);

    unsigned int uiBase = 0;
    if (sOcclusionQuerySubmitIndex >= 700)
    {
        uiBase = 700;
    }
    for (unsigned int i = uiBase + RedRenderer::m_occlusionQueryFlushOffset; i < sOcclusionQuerySubmitIndex; ++i)
    {
        OcclusionQueryT& rQuery = m_occlusionQueries[i];
        pItem->pmObjWorld = &rQuery.worldMat;
        pItem->pPrim = m_occlusionQueryShapes[rQuery.shape];
        dx::StateManager_DX::GetInstance().IssueQuery(rQuery.pVisibilityQuery, D3DISSUE_BEGIN);
        internalRenderZPrepassProg1(pItem, sortId.o_shaderID);
        dx::StateManager_DX::GetInstance().IssueQuery(rQuery.pVisibilityQuery, D3DISSUE_END);
    }
    RedRenderer::m_occlusionQueryFlushOffset = sOcclusionQuerySubmitIndex - uiBase;
    --RedRenderer::m_curRenderItemOffset;
}

// FUNCTION: SWBF2 0x006b0ed0
void RenderItem::Free()
{
    if (pPrim)
    {
        pPrim->Release();
    }
    pPrim = 0;
    if (pShadingState)
    {
        pShadingState->Release();
    }
    pShadingState = 0;
    if (pRootShader)
    {
        pRootShader->Release();
    }
    pRootShader = 0;
    for (unsigned short i = 0; i < uiShaderChainSize; ++i)
    {
        if (pShaderChain[i])
        {
            pShaderChain[i]->Release();
        }
        pShaderChain[i] = 0;
    }
}

// FUNCTION: SWBF2 0x006afef0
RenderItem::~RenderItem()
{
    Free();
}

// FUNCTION: SWBF2 0x006afe00
RenderItem::RenderItem()
{
}

// FUNCTION: SWBF2 0x006b1130
const RedCamera* RedRenderer::GetCamera()
{
    return (const RedCamera*)RedRenderer::m_camera;
}

// FUNCTION: SWBF2 0x006b11c0
const RedLightingState& RedRenderer::GetDefaultLightingState()
{
    return RedRenderer::m_aLightingStatePool[2050];
}

// FUNCTION: SWBF2 0x006b1340
RedColor RedRenderer::GetFogColor()
{
    return RedRenderer::m_colorFog;
}

// FUNCTION: SWBF2 0x006b1370
bool RedRenderer::GetFogEnable()
{
    return RedRenderer::m_bFogEnable;
}

// FUNCTION: SWBF2 0x006b13b0
int RedRenderer::GetFrameNumber()
{
    return RedRenderer::m_frameNumber;
}

// FUNCTION: SWBF2 0x006b14d0
bool RedRenderer::GetLightingEnable()
{
    return RedRenderer::sLightingEnable;
}

// FUNCTION: SWBF2 0x006b14e0
float RedRenderer::GetLightingScale()
{
    return m_lightingScale;
}

// FUNCTION: SWBF2 0x006b1520
bool RedRenderer::GetOcclusionQueryPixelCount(unsigned int uiQuery, unsigned int& uiPixelCount)
{
    if (!g_bNoRender)
    {
        return false;
    }
    if (dx::StateManager_DX::GetInstance().GetQueryData(m_occlusionQueries[uiQuery].pVisibilityQuery, &uiPixelCount, sizeof(uiPixelCount), 0) == S_OK)
    {
        return true;
    }
    return false;
}

// FUNCTION: SWBF2 0x006b15a0
int GetPhasePass_(RenderPhaseT ePhase)
{
    if (ePhase == RENDERPHASE_OPAQUE)
    {
        return 0;
    }
    if (ePhase == RENDERPHASE_SHADOW)
    {
        return 4;
    }
    if (ePhase == RENDERPHASE_POSTSHADOW)
    {
        return 6;
    }
    return ePhase == RENDERPHASE_TRANSPARENT ? 20 : 0;
}

// FUNCTION: SWBF2 0x006b16f0
const PblMatrix& RedRenderer::GetProjectionMatrix()
{
    if (RedRenderer::m_bSetTransform_Projection || RedRenderer::m_bIsSetTransformProjectionUndo)
    {
        return RedRenderer::m_mProjection;
    }

    float fNear, fFar, fWidth, fHeight;
    ((const RedCamera*)RedRenderer::m_camera)->GetFrustum(fNear, fFar, fWidth, fHeight);

    PblMatrix& rProj = RedRenderer::m_mProjectionTemp;
    rProj = gMatrixIdentity;
    rProj.m[2][3] = -1.0f;
    rProj.m[3][3] = 0.0f;
    rProj.m[0][0] = fNear * 2.0f / fWidth;
    rProj.m[1][1] = fNear * -2.0f / fHeight;
    rProj.m[2][2] = -PROJECTION_FAR_PLANE / (PROJECTION_FAR_PLANE - fNear);
    rProj.m[3][2] = fNear * -PROJECTION_FAR_PLANE / (PROJECTION_FAR_PLANE - fNear);
    return rProj;
}

// FUNCTION: SWBF2 0x006b18d0
float RedRenderer::GetShadowIntensity()
{
    return RedRenderer::m_shadowIntensity;
}

// FUNCTION: SWBF2 0x006b18f0
float RedRenderer::GetStencilShadowLength()
{
    return RedRenderer::m_fStencilShadowLength;
}

// FUNCTION: SWBF2 0x006b1a60
void RedRenderer::GetWorldFogRange(float& fStart, float& fEnd)
{
    fStart = RedRenderer::m_fWorldFogStart;
    fEnd = RedRenderer::m_fWorldFogEnd;
}

// FUNCTION: SWBF2 0x006b2750
void RedRenderer::PostLoad()
{
    RedLight::PostLoad();
}

template <class ITEM, class KEY>
void TransparentHeap<ITEM, KEY>::Push(ITEM& rItem, KEY idSort)
{
    Node* pPrev = 0;
    Node* pNext;
    for (pNext = m_pFirstNode; pNext; pNext = pNext->pNext)
    {
        if ((pNext->idSort & 0xffff0000) < (idSort & 0xffff0000))
        {
            break;
        }
        pPrev = pNext;
    }

    Node* pNode = AllocNode();
    if (pNode)
    {
        pNode->idSort = idSort;
        pNode->Item = rItem;
        pNode->pNext = pNext;
        if (pPrev)
        {
            pPrev->pNext = pNode;
            ++m_iCount;
        }
        else
        {
            ++m_iCount;
            m_pFirstNode = pNode;
        }
    }
}

// TEMPLATE: SWBF2 0x006b2820
// TransparentHeap<RenderItem *,unsigned int>::Push
template void TransparentHeap<RenderItem*, unsigned int>::Push(RenderItem*&, unsigned int);

// FUNCTION: SWBF2 0x006b3ca0
void RedRenderer::SetSky(bool bEnable) {}

// FUNCTION: SWBF2 0x006b33c0
void RedRenderer::SetAmbientFilter(bool bEnable) {}

// FUNCTION: SWBF2 0x006b33e0
void RedRenderer::SetAmbientThreshold(int _iThreshold) {}

// FUNCTION: SWBF2 0x006b33d0
void RedRenderer::SetAmbientIntensity(int _iIntensity) {}

// FUNCTION: SWBF2 0x006b3cb0
void RedRenderer::SetSoftnessEnable(bool bEnable) {}

// FUNCTION: SWBF2 0x006b3cc0
void RedRenderer::SetSoftnessValue(int value) {}

// FUNCTION: SWBF2 0x006b3460
void RedRenderer::SetColorFilter(bool bEnable) {}

// FUNCTION: SWBF2 0x006b3500
void RedRenderer::SetFilterColor(RedColor color, int index) {}

// FUNCTION: SWBF2 0x006b2740
void RedRenderer::OpenDynamic() {}

// FUNCTION: SWBF2 0x006b3510
void RedRenderer::SetFogColor(const RedColor& color)
{
    RedRenderer::m_colorFog = color;
    RedColor c = RedRenderer::m_colorFog * m_lightingScaleColor;
    pcSetRenderState(D3DRS_FOGCOLOR,
                     (((((unsigned int)c.a << 8) | c.r) << 8 | c.g) << 8) | c.b);
}

// FUNCTION: SWBF2 0x006b3640
void RedRenderer::SetFogRange(float fStart, float fEnd)
{
    pcSetRenderState(D3DRS_FOGSTART, *(unsigned long*)&fStart);
    pcSetRenderState(D3DRS_FOGEND, *(unsigned long*)&fEnd);
}

// FUNCTION: SWBF2 0x006b3850
void RedRenderer::SetMultiplicativeFog(int numpasses)
{
    RedColorValue color(m_colorFog * static_cast<RedColor>(RedColorValue(m_lightingScale)));
    float fnumpasses = 1.0f / numpasses;
    RedColorValue bcolor(PblCrtPowF(color.r, fnumpasses),
                         PblCrtPowF(color.g, fnumpasses),
                         PblCrtPowF(color.b, fnumpasses),
                         PblCrtPowF(color.a, fnumpasses));
    pcSetRenderState(D3DRS_FOGCOLOR, static_cast<RedColor>(bcolor));
}

// FUNCTION: SWBF2 0x006b3c60
void RedRenderer::SetScreenOffset(float fX, float fY)
{
    RedRenderer::m_screenOffsetX = fX;
    RedRenderer::m_screenOffsetY = fY;
}

// FUNCTION: SWBF2 0x006b3c80
void RedRenderer::SetShadowIntensity(float fIntensity)
{
    RedRenderer::m_shadowIntensity = fIntensity;
}

// FUNCTION: SWBF2 0x006b3ce0
void RedRenderer::SetStencilShadowLength(float fLength)
{
    RedRenderer::m_fStencilShadowLength = fLength;
}

// FUNCTION: SWBF2 0x006b3d00
void RedRenderer::SetStencilShadowZFail(bool bZFail)
{
    RedRenderer::m_bStencilShadowZFail = bZFail;
}

// FUNCTION: SWBF2 0x006b3ff0
void RedRenderer::SetWorldFogRange(float fStart, float fEnd)
{
    RedRenderer::m_fWorldFogStart = fStart;
    RedRenderer::m_fWorldFogEnd = fEnd;
}

// FUNCTION: SWBF2 0x006b37c0
void pcRedVertexShaderConstantRegister::SetMatrix4x3(const PblMatrix& rMatrix)
{
    for (int i = 0; i < 4; i++)
    {
        this[0].component[i] = rMatrix.m[i][0];
        this[1].component[i] = rMatrix.m[i][1];
        this[2].component[i] = rMatrix.m[i][2];
    }
}

// FUNCTION: SWBF2 0x006b3680
void dx::StateManager_DX::SetIndices(IDirect3DIndexBuffer9* pIndexData)
{
    if (m_bForce || m_CurrentState.m_IndexData.m_pIndexData != pIndexData
        || m_CurrentState.m_IndexData.m_BaseVertexIndex != 0)
    {
        m_DirtyStates.Add(NVStateID(13, 0, 0));
        m_CurrentState.m_IndexData.m_pIndexData = pIndexData;
        m_CurrentState.m_IndexData.m_BaseVertexIndex = 0;
    }
}

// FUNCTION: SWBF2 0x006b3a70
void dx::StateManager_DX::SetPixelShader(IDirect3DPixelShader9* pShader)
{
    if (m_bForce || m_CurrentState.m_PixelShader != pShader)
    {
        m_DirtyStates.Add(NVStateID(8, 0, 0));
        m_CurrentState.m_PixelShader = pShader;
    }
}

void dx::StateManager_DX::SelectPixelVariant_()
{
    const pcRedPixelShader* pProgram = RedRenderer::m_curPixelShader;
    if (!pProgram || pProgram->m_uiNumVariants == 0)
    {
        return;
    }
    int iVariant = pcShaderVariant::Select(m_uiTextureTypes, pProgram->Signatures(), pProgram->m_uiNumVariants,
                                           pProgram->SignatureStride());
    if (iVariant < 0)
    {
        iVariant = 0;
        const int iStage = pcShaderVariant::FirstMismatch(m_uiTextureTypes, pProgram->m_uiSignature);
        if (iStage >= 0 && (pProgram->m_ucWarnedStages & (1 << iStage)) == 0)
        {
            pProgram->m_ucWarnedStages |= (unsigned char)(1 << iStage);
            const unsigned char* pucHash = pProgram->m_aucHash;
            LOG(LogRender, Warning,
                "pixel program %02x%02x%02x%02x%02x%02x%02x%02x has no variant for a %s texture on stage %d, "
                "it draws with its default variant",
                pucHash[0], pucHash[1], pucHash[2], pucHash[3], pucHash[4], pucHash[5], pucHash[6], pucHash[7],
                pcShaderVariant::TypeName(pcShaderVariant::StageType(m_uiTextureTypes, (unsigned int)iStage)), iStage);
        }
    }
    SetPixelShader(pProgram->Variant((unsigned int)iVariant));
}

void dx::StateManager_DX::FlushClearViewport_()
{
    const pcRedVertexShader* pProgram = RedRenderer::m_curVertexShader;
    if (!pProgram || pProgram->m_ucClearSets == 0)
    {
        return;
    }
    float afConstant[4];
    pcClearClip::Constant(m_HeldViewport.X, m_HeldViewport.Y, m_HeldViewport.Width, m_HeldViewport.Height, afConstant);
    if (m_bForce || !m_bClearConstantValid || memcmp(m_afClearConstant, afConstant, sizeof(afConstant)) != 0)
    {
        m_pD3DDev->SetVertexShaderConstantF(pcClearClip::REGISTER, afConstant, 1);
        memcpy(m_afClearConstant, afConstant, sizeof(afConstant));
        m_bClearConstantValid = true;
    }
#ifdef OPENSWBF2_TEST
    if (m_bClearStateLogged)
    {
        return;
    }
    const char* pcWhy = 0;
    D3DVIEWPORT9 kDevice;
    memset(&kDevice, 0, sizeof(kDevice));
    IDirect3DSurface9* pTarget = 0;
    D3DSURFACE_DESC kTarget;
    memset(&kTarget, 0, sizeof(kTarget));
    if (FAILED(m_pD3DDev->GetViewport(&kDevice)) || FAILED(m_pD3DDev->GetRenderTarget(0, &pTarget)) || !pTarget)
    {
        pcWhy = "the device viewport or target cannot be read";
    }
    else
    {
        pTarget->GetDesc(&kTarget);
        pTarget->Release();
        if (kDevice.X != m_HeldViewport.X || kDevice.Y != m_HeldViewport.Y || kDevice.Width != m_HeldViewport.Width ||
            kDevice.Height != m_HeldViewport.Height)
        {
            pcWhy = "the device viewport is not the one the renderer holds";
        }
        else if (kDevice.MinZ != 0.0f || kDevice.MaxZ != 1.0f)
        {
            pcWhy = "the depth range is not 0 to 1";
        }
        else if (m_CurrentState.m_RenderStates[D3DRS_ZENABLE] != D3DZB_FALSE ||
                 m_CurrentState.m_RenderStates[D3DRS_ZWRITEENABLE] != FALSE)
        {
            pcWhy = "the depth test or depth write is on";
        }
        else if (pProgram->m_ucClearSets > 1 && (kDevice.X != 0 || kDevice.Y != 0 || kDevice.Width != kTarget.Width ||
                                                 kDevice.Height != kTarget.Height))
        {
            pcWhy = "a textured quad is drawn under a viewport smaller than the target";
        }
    }
    if (pcWhy)
    {
        m_bClearStateLogged = true;
        LOG(LogRender, Error,
            "clear shader: %s (held viewport %lu,%lu %lux%lu, device %lu,%lu %lux%lu depth %g..%g, target %ux%u)", pcWhy,
            m_HeldViewport.X, m_HeldViewport.Y, m_HeldViewport.Width, m_HeldViewport.Height, kDevice.X, kDevice.Y,
            kDevice.Width, kDevice.Height, kDevice.MinZ, kDevice.MaxZ, kTarget.Width, kTarget.Height);
    }
#endif
}

// FUNCTION: SWBF2 0x006b3d20
void dx::StateManager_DX::SetStreamSource(unsigned int uiStream, IDirect3DVertexBuffer9* pStreamData,
                                          unsigned int uiOffset, unsigned int uiStride)
{
    if (m_bForce || m_CurrentState.m_StreamData[uiStream].m_pStreamData != pStreamData
        || m_CurrentState.m_StreamData[uiStream].m_Stride != 0)
    {
        m_DirtyStates.Add(NVStateID(12, uiStream, 0));
        NVStreamData newData;
        newData.m_pStreamData = pStreamData;
        newData.m_Offset = uiOffset;
        newData.m_Stride = uiStride;
        m_CurrentState.m_StreamData[uiStream] = newData;
    }
}

// FUNCTION: SWBF2 0x006b3f60
void dx::StateManager_DX::SetVertexShader(IDirect3DVertexShader9* pShader)
{
    if (m_bForce || m_CurrentState.m_VertexShader != pShader)
    {
        m_DirtyStates.Add(NVStateID(5, 0, 0));
        m_CurrentState.m_VertexShader = pShader;
    }
}

// FUNCTION: SWBF2 0x006b4040
unsigned int RedRenderer::SubmitOcclusionQuery(const PblMatrix& mWorld, OcclusionQueryShapeT eShape,
                                               const PblVector3& vScale, bool)
{
    if (!g_bNoRender)
    {
        return (unsigned int)-1;
    }
    if (!sEnableOcclusionQueries)
    {
        return (unsigned int)-1;
    }

    unsigned int uiIndex = sOcclusionQuerySubmitIndex;
    if (uiIndex >= 700)
    {
        if (uiIndex - 700 >= 699)
        {
            return (unsigned int)-1;
        }
    }
    else if (uiIndex == 699)
    {
        return (unsigned int)-1;
    }

    m_occlusionQueries[uiIndex].pVisibilityQuery = internalGetD3DVisibilityQuery();
    if (!m_occlusionQueries[uiIndex].pVisibilityQuery)
    {
        return (unsigned int)-1;
    }

    m_occlusionQueries[uiIndex].worldMat = mWorld;
    m_occlusionQueries[uiIndex].worldMat.m[0][0] = vScale.x * m_occlusionQueries[uiIndex].worldMat.m[0][0];
    m_occlusionQueries[uiIndex].worldMat.m[1][1] = vScale.y * m_occlusionQueries[uiIndex].worldMat.m[1][1];
    m_occlusionQueries[uiIndex].worldMat.m[2][2] = vScale.z * m_occlusionQueries[uiIndex].worldMat.m[2][2];
    m_occlusionQueries[uiIndex].shape = eShape;
    ++sOcclusionQuerySubmitIndex;
    return sOcclusionQuerySubmitIndex - 1;
}

// FUNCTION: SWBF2 0x006b41b0
const PblVector3 RedRenderer::TransformCameraPointToProjectionSpace(const PblVector3& vPoint)
{
    return ((const RedCamera*)RedRenderer::m_camera)->TransformCameraPointToProjectionSpace(vPoint);
}

// FUNCTION: SWBF2 0x006b41d0
const PblVector3 RedRenderer::TransformProjectionPointToScreenSpace(const PblVector3& vPoint)
{
    return PblVector3((vPoint.x + 1.0f) * 0.5f * (float)m_viewport.Width + (float)m_viewport.X,
                      (vPoint.y + 1.0f) * 0.5f * (float)m_viewport.Height + (float)m_viewport.Y,
                      vPoint.z * m_viewport.MaxZ);
}

// FUNCTION: SWBF2 0x006b42b0
const PblVector3 RedRenderer::TransformWorldPointToProjectionSpace(const PblVector3& vPoint)
{
    const RedCamera* pCamera = (const RedCamera*)RedRenderer::m_camera;
    return pCamera->TransformWorldPointToProjectionSpace(vPoint);
}

// GLOBAL: SWBF2 0x007de2a3

bool sFlushVertexConstantsOnShaderChange = true;

// GLOBAL: SWBF2 0x007fa027

bool sCurrentFormatHasNormals;

// GLOBAL: SWBF2 0x007fbebc

unsigned int sAccumulatedLightingBits;

// FUNCTION: SWBF2 0x006b4560
unsigned int RedRenderer::internalGetTransformAndLightingID(unsigned int uiRVF,
                                                            unsigned int uiEnvState,
                                                            unsigned int uiPassCaps)
{
    unsigned int uiID = 0;
    if (uiPassCaps & 0x10)
    {
        return uiID;
    }

    unsigned int uiWeights = (uiRVF >> 2) & 7;
    if (uiWeights > 1)
    {
        uiID = 0x40;
    }
    else if (uiWeights)
    {
        uiID = 0x40;
    }

    if ((uiPassCaps & 0x100) && (uiRVF & 0x180))
    {
        uiID |= 0x80;
    }
    if (uiPassCaps & 6)
    {
        uiID |= uiEnvState & 0x1f;
    }
    return uiID;
}

// FUNCTION: SWBF2 0x006b5560
void RedRenderer::internalRenderImmediate(RenderItem* pItem)
{
    unsigned int uiRVF = pItem->pPrim->m_vertexFormat->m_uiVertexBufferRVF;
    for (; pItem->uiCurrentShader < pItem->uiShaderChainSize; ++pItem->uiCurrentShader)
    {
        if (pItem->uiCurrentShader)
        {
            pcRedShader* pNext = pItem->pShaderChain[pItem->uiCurrentShader];
            const unsigned int uiNextState = (pNext->*pNext->GetStateFunc)(pItem);
            if (!pNext->AcceptState(uiNextState))
            {
                break;
            }
            pItem->uiShaderState = uiNextState;
        }

        unsigned int uiState = pItem->uiShaderState;
        unsigned int uiCaps = pItem->pShaderChain[pItem->uiCurrentShader]
                                  ->GetShaderDef()->m_states[uiState].pass[0].uiPassCaps;
        SortIdT sortId;
        sortId.id = 0;
        sortId.o_customID = GetShaderID_(pItem->pShaderChain[pItem->uiCurrentShader], pItem,
                                         pItem->uiShaderState);
        sortId.o_tnl = internalGetTransformAndLightingID(uiRVF, pItem->uiEnvState, uiCaps);
        internalRenderFunc(pItem, sortId.o_shaderID, sortId.o_pass);

        unsigned int uiPassState = pItem->uiShaderState;
        while (sortId.o_pass + 1 < pItem->pShaderChain[pItem->uiCurrentShader]
                                       ->GetShaderDef()->m_states[uiPassState].uiNumPasses)
        {
            uiPassState = pItem->uiShaderState;
            ++sortId.o_pass;
            sortId.o_tnl = internalGetTransformAndLightingID(
                uiRVF, pItem->uiEnvState,
                pItem->pShaderChain[pItem->uiCurrentShader]
                    ->GetShaderDef()->m_states[uiPassState].pass[sortId.o_pass].uiPassCaps);
            internalRenderFunc(pItem, sortId.o_shaderID, sortId.o_pass);
            uiPassState = pItem->uiShaderState;
        }
    }
    pItem->Free();
}

namespace
{

inline void SetRGBW_(pcRedVertexShaderConstantRegister& rReg, const RedColorValue& rColor, float fW)
{
    rReg.component[0] = rColor.r;
    rReg.component[1] = rColor.g;
    rReg.component[2] = rColor.b;
    rReg.component[3] = fW;
}

inline void SetColor_(pcRedVertexShaderConstantRegister& rReg, const RedColorValue& rColor)
{
    rReg.component[0] = rColor.r;
    rReg.component[1] = rColor.g;
    rReg.component[2] = rColor.b;
    rReg.component[3] = rColor.a;
}

inline void SetXYZ_(pcRedVertexShaderConstantRegister& rReg, const PblVector3& rV)
{
    rReg.component[0] = rV.x;
    rReg.component[1] = rV.y;
    rReg.component[2] = rV.z;
}

inline RedColorValue ScaledColor_(const RedLight* pLight, float fFactor)
{
    RedColorValue c;
    c.r = pLight->m_color.r * fFactor;
    c.g = pLight->m_color.g * fFactor;
    c.b = pLight->m_color.b * fFactor;
    c.a = pLight->m_color.a * fFactor;
    return c;
}

inline bool LightFlag0_(const RedLight* pLight) { return (pLight->m_uiFlags & 1) != 0; }
inline float LightFlag1_(const RedLight* pLight) { return (float)(int)((pLight->m_uiFlags >> 1) & 1); }
}



static inline float Saturate_(float f)
{
    if (f < 0.0f)
    {
        return 0.0f;
    }
    if (f > 1.0f)
    {
        return 1.0f;
    }
    return f;
}



// FUNCTION: SWBF2 0x006b5700
void __cdecl RedRenderer::internalRenderProg1(RenderItem* pItem, unsigned int uiShaderID,
                                              unsigned int uiPass)
{
    unsigned int uiRVF = pItem->pPrim->m_vertexFormat->m_uiVertexBufferRVF;
    unsigned int uiTnl = uiShaderID & 0xff;
    internalShaderBeginEnd(pItem, uiShaderID, uiPass);

    pcRedVertexShaderConstantRegister* pRegs;
    if (pItem->pBoneMatrices && RedRenderer::m_pmBoneMatricesPrev != pItem->pBoneMatrices)
    {
        RedRenderer::m_pmBoneMatricesPrev = pItem->pBoneMatrices;
        pRegs = m_VSConstants.GetRegisterArray(51, 3 * pItem->numBoneMatrices);
        for (unsigned short i = 0; i < pItem->numBoneMatrices; ++i)
        {
            pRegs[51 + 3 * i].SetMatrix4x3(pItem->pBoneMatrices[i]);
        }
        m_VSConstants.Update();
    }

    float fSpotW = 2.0f;
    if (RedRenderer::m_pPrimPrev != pItem->pPrim)
    {
        RedRenderer::m_pPrimPrev = pItem->pPrim;
        pRegs = m_VSConstants.GetRegisters(12, 4);
        if (uiRVF & 0x4000)
        {
            pRegs[12].component[0] = 2.0f;
            pRegs[12].component[1] = -1.0f;
        }
        else
        {
            pRegs[12].component[0] = 1.0f;
            pRegs[12].component[1] = 0.0f;
        }
        pRegs[12].component[2] = 1.0f / 2048.0f;
        if (!(uiRVF & 0x8000))
        {
            pRegs[12].component[2] = 1.0f;
        }
        pRegs[12].component[3] = 1.0f;

        if (uiRVF & 0x1000)
        {
            const PblBox& box = pItem->pPrim->m_bbox;
            const PblVector3 vSize = (box._vMax - box._vMin) * (1.0f / 65534.0f);
            pRegs[13].SetVectorW(vSize, 0.0f);
            const PblVector3 vCenter = (box._vMin + box._vMax) * 0.5f;
            pRegs[14].SetVectorW(vCenter, 1.0f);
        }
        else
        {
            pRegs[13].SetFloats(1.0f, 1.0f, 1.0f, 0.0f);
            pRegs[14].SetFloats(0.0f, 0.0f, 0.0f, 1.0f);
        }

        if (uiRVF & 0x80)
        {
            pRegs[15].SetFloats(0.0f, 1.0f, 0.0f, 1.0f);
        }
        else
        {
            pRegs[15].SetFloats(1.0f, 0.0f, 0.0f, 1.0f);
        }
    }

    if (RedRenderer::m_pmObjWorldPrev != pItem->pmObjWorld)
    {
        RedRenderer::m_pmObjWorldPrev = pItem->pmObjWorld;
        pRegs = m_VSConstants.GetRegisters(16, 3);
        PblMatrix mWorld = *pItem->pmObjWorld;
        pRegs[16].SetMatrix4x3(mWorld);
    }

    bool bNormals = ((uiRVF >> 8) & 1) != 0;
    unsigned int uiLights = uiTnl & 0x1f;
    if (uiLights && !(pItem->flags & 0x10))
    {
        const RedLightingState* pLS = pItem->pLightingState;
        sAccumulatedLightingBits |= uiLights;
        pRegs = m_VSConstants.GetRegisters(19, 6);
        RedRenderer::m_pLightingStatePrev = pLS;
        sCurrentFormatHasNormals = bNormals;
        PblVector4 lightProjSelector(0.0f, 0.0f, 0.0f, 0.0f);
        const RedColorValue black = RedColorValue::BLACK;

        if (!bNormals)
        {
            const RedAmbientLight& rAmbient = pLS->ambientLight;
            SetColor_(pRegs[19], rAmbient.m_topColor);
            SetColor_(pRegs[20], rAmbient.m_bottomColor);
            if (pLS->pDirectionalLights[0])
            {
                SetRGBW_(pRegs[21],
                         ScaledColor_(pLS->pDirectionalLights[0], pLS->pDirectionalFactor[0]),
                         (float)pLS->pDirectionalLights[0]->IsShadowCaster());
                SetXYZ_(pRegs[22], pLS->pDirectionalLights[0]->m_vDirection);
                lightProjSelector.x =
                    (float)(int)((const RedLight*)pLS->pDirectionalLights[0] ==
                                 pItem->pLightingState->pProjectedLight);
                if (pLS->pDirectionalLights[1])
                {
                    SetRGBW_(pRegs[23],
                             ScaledColor_(pLS->pDirectionalLights[1], pLS->pDirectionalFactor[1]),
                             (float)pLS->pDirectionalLights[1]->IsShadowCaster());
                    SetXYZ_(pRegs[24], pLS->pDirectionalLights[1]->m_vDirection);
                }
                else
                {
                    SetRGBW_(pRegs[23], black, 0.0f);
                }
            }
            else
            {
                SetRGBW_(pRegs[21], black, 0.0f);
                SetRGBW_(pRegs[23], black, 0.0f);
            }
        }
        else
        {
            SetColor_(pRegs[19], black);
            SetColor_(pRegs[20], black);
            if (pLS->pDirectionalLights[0])
            {
                RedColorValue color =
                    LightFlag0_(pLS->pDirectionalLights[0])
                        ? black
                        : ScaledColor_(pLS->pDirectionalLights[0], pLS->pDirectionalFactor[0]);
                SetRGBW_(pRegs[21], color,
                         (float)pLS->pDirectionalLights[0]->IsShadowCaster() *
                             pLS->pDirectionalFactor[0]);
                SetXYZ_(pRegs[22], pLS->pDirectionalLights[0]->m_vDirection);
                lightProjSelector.x =
                    (float)(int)((const RedLight*)pLS->pDirectionalLights[0] ==
                                 pItem->pLightingState->pProjectedLight);
                if (pLS->pDirectionalLights[1])
                {
                    color = LightFlag0_(pLS->pDirectionalLights[0])
                                ? black
                                : ScaledColor_(pLS->pDirectionalLights[1],
                                               pLS->pDirectionalFactor[1]);
                    SetRGBW_(pRegs[23], color,
                             (float)pLS->pDirectionalLights[1]->IsShadowCaster() *
                                 pLS->pDirectionalFactor[1]);
                    SetXYZ_(pRegs[24], pLS->pDirectionalLights[1]->m_vDirection);
                }
                else
                {
                    SetRGBW_(pRegs[23], black, 0.0f);
                }
            }
            else
            {
                SetRGBW_(pRegs[21], black, 0.0f);
                SetRGBW_(pRegs[23], black, 0.0f);
            }
        }

        unsigned int uiOmni = uiTnl & 3;
        if (uiOmni)
        {
            if (uiOmni == 3)
            {
                pRegs = m_VSConstants.GetRegisters(25, 8);
                const RedOmniLight* pOmni3 = pLS->pOmniLights[3];
                if (pOmni3)
                {
                    SetRGBW_(pRegs[31], pOmni3->m_color, (float)pOmni3->IsShadowCaster());
                    pRegs[32].SetFloats(pOmni3->m_pos.x, pOmni3->m_pos.y, pOmni3->m_pos.z,
                                        pOmni3->m_fRadiusInvSq);
                }
                else
                {
                    SetRGBW_(pRegs[31], black, 0.0f);
                    pRegs[32].component[0] = 0.0f;
                    pRegs[32].component[1] = 0.0f;
                    pRegs[32].component[2] = 0.0f;
                    pRegs[32].component[3] = 1.0f;
                }
            }
            else
            {
                pRegs = m_VSConstants.GetRegisters(25, 2 * uiOmni);
            }

            switch (uiOmni)
            {
            case 3:
            {
                const RedOmniLight* pOmni = pLS->pOmniLights[2];
                SetRGBW_(pRegs[29], pOmni->m_color, (float)pOmni->IsShadowCaster());
                pRegs[30].SetFloats(pOmni->m_pos.x, pOmni->m_pos.y, pOmni->m_pos.z,
                                    pOmni->m_fRadiusInvSq);
            }

            case 2:
            {
                const RedOmniLight* pOmni = pLS->pOmniLights[1];
                SetRGBW_(pRegs[27], pOmni->m_color, (float)pOmni->IsShadowCaster());
                pRegs[28].SetFloats(pOmni->m_pos.x, pOmni->m_pos.y, pOmni->m_pos.z,
                                    pOmni->m_fRadiusInvSq);
            }

            case 1:
            {
                const RedOmniLight* pOmni = pLS->pOmniLights[0];
                SetRGBW_(pRegs[25], pOmni->m_color, (float)pOmni->IsShadowCaster());
                pRegs[26].SetFloats(pOmni->m_pos.x, pOmni->m_pos.y, pOmni->m_pos.z,
                                    pOmni->m_fRadiusInvSq);
                lightProjSelector.y =
                    (float)(int)((const RedLight*)pOmni ==
                                 pItem->pLightingState->pProjectedLight);
            }
            }
        }

        unsigned int uiSpot = uiTnl & 0xc;
        if (uiSpot)
        {
            if (uiSpot == 4)
            {
                pRegs = m_VSConstants.GetRegisters(29, 4);
                const RedSpotLight* pSpot = pLS->pSpotLights[0];
                if (pSpot)
                {
                    SetRGBW_(pRegs[29], pSpot->m_color, (float)pSpot->IsShadowCaster());
                    pRegs[30].SetFloats(pSpot->m_vPos.x, pSpot->m_vPos.y, pSpot->m_vPos.z,
                                        pSpot->m_fRadiusInvSq);
                    if (!pSpot->m_bBidirectional)
                    {
                        fSpotW = 0.0f;
                    }
                    SetXYZ_(pRegs[31], pSpot->m_vDirection);
                    pRegs[31].component[3] = fSpotW;
                    const float fCosInner = pSpot->m_fCosHalfInnerConeAngle;
                    const float fCosOuter = pSpot->m_fCosHalfOuterConeAngle;
                    const float fFalloff = pSpot->m_fFalloff;
                    pRegs[32].component[1] = fCosInner;
                    pRegs[32].component[0] = fCosOuter;
                    pRegs[32].component[3] = fFalloff;
                    pRegs[32].component[2] = 1.0f / (fCosInner - fCosOuter);
                    lightProjSelector.z =
                        (float)(int)((const RedLight*)pSpot ==
                                     pItem->pLightingState->pProjectedLight);
                }
                else
                {
                    SetRGBW_(pRegs[29], black, 0.0f);
                }
            }
        }

        if (pItem->pLightingState->pProjectedLight)
        {
            pRegs = m_VSConstants.GetRegisters(33, 6);
            pRegs[35].SetMatrix4x4(pItem->pLightingState->pProjectedLight->GetProjectionMatrix());
            pRegs[34].SetVector(lightProjSelector);
            const RedLightingState* pState = pItem->pLightingState;
            const RedLight* pProjected = pState->pProjectedLight;
            if (pProjected->m_eType == RedLight::TYPE_DIRECTIONAL)
            {
                SetColor_(pRegs[33], ScaledColor_(pProjected, pState->pDirectionalFactor[0]));
            }
            else
            {
                SetColor_(pRegs[33], pProjected->m_color);
            }
        }
        else
        {
            SetColor_(pRegs[33], black);
            pRegs = m_VSConstants.GetRegisters(33, 1);
        }
    }
    else
    {
        const RedLightingState* pDefault =
            bNormals ? &RedRenderer::m_aLightingStatePool[2048]
                     : &RedRenderer::m_aLightingStatePool[2049];
        if (pDefault != RedRenderer::m_pLightingStatePrev)
        {
            RedRenderer::m_pLightingStatePrev = pDefault;
            pRegs = m_VSConstants.GetRegisters(19, 2);
            const RedAmbientLight& rAmbient = pDefault->ambientLight;
            SetColor_(pRegs[19], rAmbient.m_topColor);
            SetColor_(pRegs[20], rAmbient.m_bottomColor);
        }
        sCurrentFormatHasNormals = bNormals;
    }

    if (sFlushVertexConstantsOnShaderChange)
    {
        m_VSConstants.Update();
    }

    pcRedShader* pShader;
    if (pItem->flags & 0x100)
    {
        pcRedFrontT eFront = m_FrontFace;
        if (eFront == PCREDFRONT_CCW)
        {
            pcSetFrontFace(PCREDFRONT_CW);
        }
        else if (eFront == PCREDFRONT_CW)
        {
            pcSetFrontFace(PCREDFRONT_CCW);
        }
        pShader = pItem->pShaderChain[pItem->uiCurrentShader];
        (pShader->*pShader->RenderFunc)(pItem, uiPass);
        pcSetFrontFace(eFront);
    }
    else
    {
        pShader = pItem->pShaderChain[pItem->uiCurrentShader];
        (pShader->*pShader->RenderFunc)(pItem, uiPass);
    }
}

// FUNCTION: SWBF2 0x006b6500
void RedRenderer::internalRenderZPrepassProg1(RenderItem* pItem, unsigned int uiShaderID)
{
    const unsigned int uiRVF = pItem->pPrim->m_vertexFormat->m_uiVertexBufferRVF;
    pcRedShader* pShader = pItem->pShaderChain[pItem->uiCurrentShader];
    const unsigned int uiState = pItem->uiShaderState;

    pItem->pShaderChain[pItem->uiCurrentShader] = m_systemShaders[SYSTEM_SHADER_ZPREPASS];
    pItem->uiShaderState = pItem->pRootShader->GetZPrepassState();
    internalShaderBeginEnd(pItem, uiShaderID, 0);
    pItem->pShaderChain[pItem->uiCurrentShader] = pShader;
    pItem->uiShaderState = uiState;

    pcRedVertexShaderConstantRegister* pRegs;
    if (pItem->pBoneMatrices &&
        RedRenderer::m_pmBoneMatricesPrev != pItem->pBoneMatrices)
    {
        RedRenderer::m_pmBoneMatricesPrev = pItem->pBoneMatrices;
        const int iBoneRegs = 3 * pItem->numBoneMatrices;
        pRegs = m_VSConstants.GetRegisterArray(51, iBoneRegs);
        for (unsigned short i = 0; i < pItem->numBoneMatrices; ++i)
        {
            pRegs[51 + 3 * i].SetMatrix4x3(pItem->pBoneMatrices[i]);
        }
        m_VSConstants.Update();
    }

    if (RedRenderer::m_pPrimPrev != pItem->pPrim)
    {
        RedRenderer::m_pPrimPrev = pItem->pPrim;
        pRegs = m_VSConstants.GetRegisters(12, 4);
        if (uiRVF & 0x4000)
        {
            pRegs[12].component[0] = 2.0f;
            pRegs[12].component[1] = -1.0f;
        }
        else
        {
            pRegs[12].component[0] = 1.0f;
            pRegs[12].component[1] = 0.0f;
        }
        pRegs[12].component[2] = 1.0f / 2048.0f;
        if (!(uiRVF & 0x8000))
        {
            pRegs[12].component[2] = 1.0f;
        }
        pRegs[12].component[3] = 1.0f;

        if (uiRVF & 0x1000)
        {
            const PblBox& box = pItem->pPrim->m_bbox;
            const PblVector3 vSize = (box._vMax - box._vMin) * (1.0f / 65534.0f);
            pRegs[13].SetVectorW(vSize, 0.0f);
            const PblVector3 vCenter = (box._vMax + box._vMin) * 0.5f;
            pRegs[14].SetVectorW(vCenter, 1.0f);
        }
        else
        {
            pRegs[13].SetFloats(1.0f, 1.0f, 1.0f, 0.0f);
            pRegs[14].SetFloats(0.0f, 0.0f, 0.0f, 1.0f);
        }
        if (uiRVF & 0x80)
        {
            pRegs[15].SetFloats(0.0f, 1.0f, 0.0f, 1.0f);
        }
        else
        {
            pRegs[15].SetFloats(1.0f, 0.0f, 0.0f, 1.0f);
        }
    }

    if (RedRenderer::m_pmObjWorldPrev != pItem->pmObjWorld)
    {
        RedRenderer::m_pmObjWorldPrev = pItem->pmObjWorld;
        pRegs = m_VSConstants.GetRegisters(16, 3);
        PblMatrix world = *pItem->pmObjWorld;
        pRegs[16].SetMatrix4x3(world);
    }

    m_VSConstants.Update();
    pItem->pRootShader->RenderZPrepass(pItem);
}

// FUNCTION: SWBF2 0x006b7090
void RedRenderer::internalShaderBeginEnd(RenderItem* pItem, unsigned int uiShaderID,
                                         unsigned int uiPass)
{
    SortIdT sortId;
    sortId.id = 0;
    sortId.t_shaderID = uiShaderID;
    sortId.t_pass = uiPass;
    sortId.transparent = 1;

    SortIdT prevId;
    prevId.id = (unsigned int)RedRenderer::m_PrevSortID;
    bool bNewID = prevId.id != sortId.id;
    bool bNewShader;
    unsigned int uiPrevPass = ((unsigned int)RedRenderer::m_PrevSortID >> 16) & 3;
    if (uiPrevPass == sortId.t_pass && (unsigned char)prevId.t_customID == (unsigned char)sortId.t_customID)
    {
        bNewShader = false;
    }
    else
    {
        bNewShader = true;
        if (RedRenderer::m_pPrevShader)
        {
            (RedRenderer::m_pPrevShader->*RedRenderer::m_pPrevShader->EndFunc)(RedRenderer::m_uiPrevShaderState, uiPrevPass);
            internalStateStackPop();
            RedRenderer::m_pPrevShader->Release();
        }
    }

    if (bNewID)
    {
        pItem->pShaderChain[pItem->uiCurrentShader]->GetShaderDef()->LoadVertexAndPixelShader(
            pItem->uiShaderState, uiPass, sortId.t_tnl);
    }

    if (bNewShader)
    {
        internalStateStackPush();
        pcRedShader* pShader = pItem->pShaderChain[pItem->uiCurrentShader];
        (pShader->*pShader->BeginFunc)(pItem->uiShaderState, uiPass);
        RedRenderer::m_pPrevShader = pItem->pShaderChain[pItem->uiCurrentShader];
        RedRenderer::m_pPrevShader->AddRef();
        RedRenderer::m_uiPrevShaderState = pItem->uiShaderState;
    }
    RedRenderer::m_PrevSortID = (int)sortId.id;
}

// FUNCTION: SWBF2 0x006b76c0
void RedRenderer::internalStateStackPush()
{
    m_iStateStackFrame = 1;
}

// FUNCTION: SWBF2 0x006b8800
void RedRenderer::pcLoadVertexShader(const pcRedVertexShader* pShader)
{
    if (RedRenderer::m_curVertexShader == pShader)
    {
        return;
    }
    if (stateManagerEnabled_)
    {
        dx::StateManager_DX::GetInstance().SetVertexShader(pShader ? pShader->GetBound() : 0);
    }
    else
    {
        m_pd3dDevice->SetVertexShader(pShader ? pShader->GetBound() : 0);
    }
    RedRenderer::m_curVertexShader = pShader;
}

// FUNCTION: SWBF2 0x006b8790
void RedRenderer::pcLoadPixelShader(const pcRedPixelShader* pShader)
{
    if (RedRenderer::m_curPixelShader == pShader)
    {
        return;
    }
    if (stateManagerEnabled_)
    {
        dx::StateManager_DX::GetInstance().SetPixelShader(pShader ? pShader->GetBound() : 0);
    }
    else
    {
        m_pd3dDevice->SetPixelShader(pShader ? pShader->GetBound() : 0);
    }
    RedRenderer::m_curPixelShader = pShader;
}

// FUNCTION: SWBF2 0x006b9750
void RedRenderer::pcSetSamplerState(unsigned int uiSampler, D3DSAMPLERSTATETYPE eType,
                                    unsigned int uiValue)
{
    if (uiValue == m_curSamplerState[uiSampler][eType])
    {
        return;
    }

    if (m_iStateStackFrame != 0 && !m_bIsSamplerStateUndo[uiSampler][eType])
    {
        m_bIsSamplerStateUndo[uiSampler][eType] = true;
        m_SamplerStateUndo[m_uiNumSamplerStateUndo].sampler = uiSampler;
        m_SamplerStateUndo[m_uiNumSamplerStateUndo].type = eType;
        m_SamplerStateUndo[m_uiNumSamplerStateUndo].value = m_curSamplerState[uiSampler][eType];
        ++m_uiNumSamplerStateUndo;
    }

    m_curSamplerState[uiSampler][eType] = uiValue;
    if (stateManagerEnabled_)
    {
        dx::StateManager_DX::GetInstance().SetSamplerState(uiSampler, eType, uiValue);
    }
    else
    {
        m_pd3dDevice->SetSamplerState(uiSampler, eType, uiValue);
    }
}

// FUNCTION: SWBF2 0x006b9ac0
void RedRenderer::pcSetTextureStageState(unsigned int uiStage, D3DTEXTURESTAGESTATETYPE eType,
                                         unsigned long ulValue)
{
    if (ulValue == m_curTextureStageState[uiStage][eType])
    {
        return;
    }

    if (m_iStateStackFrame != 0 && !m_bIsTextureStageStateUndo[uiStage][eType])
    {
        unsigned int uiSlot = m_uiNumTextureStageStateUndo;
        m_bIsTextureStageStateUndo[uiStage][eType] = true;
        m_TextureStageStateUndo[uiSlot].stage = uiStage;
        m_TextureStageStateUndo[uiSlot].type = eType;
        m_TextureStageStateUndo[uiSlot].value = m_curTextureStageState[uiStage][eType];
        ++m_uiNumTextureStageStateUndo;
    }

    m_curTextureStageState[uiStage][eType] = ulValue;
    if (stateManagerEnabled_)
    {
        dx::StateManager_DX::GetInstance().SetTextureStageState(uiStage, eType, ulValue);
    }
    else
    {
        m_pd3dDevice->SetTextureStageState(uiStage, eType, ulValue);
    }
}

// FUNCTION: SWBF2 0x006b8760
void RedRenderer::pcLoadFormat(const pcRedVertexFormat* pFormat)
{
    if (RedRenderer::m_curFormat == pFormat)
    {
        return;
    }
    dx::StateManager_DX::GetInstance().SetVertexDeclaration(pFormat->m_pVertexDeclaration);
    RedRenderer::m_curFormat = pFormat;
}

// FUNCTION: SWBF2 0x006b94b0
void RedRenderer::pcSetIndices(const pcRedIndexBuffer* pIndexBuffer)
{
    if (stateManagerEnabled_)
    {
        dx::StateManager_DX::GetInstance().SetIndices(pIndexBuffer->m_buffer);
    }
    else
    {
        m_pd3dDevice->SetIndices(pIndexBuffer->m_buffer);
    }
}

// FUNCTION: SWBF2 0x006b9910
void RedRenderer::pcSetStreamSource(unsigned int uiStream, const pcRedVertexBuffer* pVertexBuffer)
{
    if (m_curStream[uiStream] == pVertexBuffer->m_buffer)
    {
        return;
    }
    if (stateManagerEnabled_)
    {
        dx::StateManager_DX::GetInstance().SetStreamSource(uiStream, pVertexBuffer->m_buffer, 0,
                                                           pVertexBuffer->m_vertexSize);
    }
    else
    {
        m_pd3dDevice->SetStreamSource(uiStream, pVertexBuffer->m_buffer, 0,
                                      pVertexBuffer->m_vertexSize);
    }
    m_curStream[uiStream] = pVertexBuffer->m_buffer;
}

// FUNCTION: SWBF2 0x006b9970
void RedRenderer::pcSetTexture(unsigned int uiStage, const RedTexture* pTexture)
{
    if (m_curSetTextures[uiStage] == pTexture)
    {
        return;
    }

    if (stateManagerEnabled_)
    {
        dx::StateManager_DX::GetInstance().SetTexture(uiStage, pTexture ? pTexture->m_pTexture : 0);
        dx::StateManager_DX::GetInstance().SetTextureType(uiStage, pTexture && pTexture->m_pTexture ? pTexture->m_type : 0);
    }
    else
    {
        m_pd3dDevice->SetTexture(uiStage, pTexture ? pTexture->m_pTexture : 0);
    }
    m_curSetTextures[uiStage] = const_cast<RedTexture*>(pTexture);

    if (!pTexture)
    {
        m_curSetTextures[uiStage] = 0;
        return;
    }
    if (pTexture->m_uiLastFrameUsed < (unsigned int)RedRenderer::m_frameNumber)
    {
        const_cast<RedTexture*>(pTexture)->m_uiLastFrameUsed = RedRenderer::m_frameNumber;
        // GLOBAL: SWBF2 0x008eed68
        static util::VariableSet<util::SingletonAllocator<util::DefaultStaticAllocator> >& s_perFrame =
            util::Globals::GetInstance().GetSet("perFrame");
        // GLOBAL: SWBF2 0x008eed70
        static int& s_numTexUsed = s_perFrame.GetInt("numTexUsed");
        ++s_numTexUsed;
    }
}

// GLOBAL: SWBF2 0x007fb07b
bool bSetNullTexture;

// FUNCTION: SWBF2 0x006b72b0
void RedRenderer::internalStateStackPop()
{
    m_iStateStackFrame = 0;

    for (unsigned int i = 0; i < m_uiNumRenderStateUndo; ++i)
    {
        pcSetRenderState(m_RenderStateUndo[i].state, m_RenderStateUndo[i].mode);
    }
    m_uiNumRenderStateUndo = 0;
    memset(m_bIsRenderStateUndo, 0, sizeof(m_bIsRenderStateUndo));

    if (bSetNullTexture)
    {
        for (unsigned int i = 0; i < 8; ++i)
        {
            if (m_curSetTextures[i])
            {
                pcSetTexture(i, 0);
            }
        }
    }

    for (unsigned int i = 0; i < m_uiNumTextureStageStateUndo; ++i)
    {
        pcSetTextureStageState(m_TextureStageStateUndo[i].stage, m_TextureStageStateUndo[i].type,
                               m_TextureStageStateUndo[i].value);
    }
    m_uiNumTextureStageStateUndo = 0;
    memset(m_bIsTextureStageStateUndo, 0, sizeof(m_bIsTextureStageStateUndo));

    for (unsigned int i = 0; i < m_uiNumSamplerStateUndo; ++i)
    {
        pcSetSamplerState(m_SamplerStateUndo[i].sampler, m_SamplerStateUndo[i].type,
                          m_SamplerStateUndo[i].value);
    }
    m_uiNumSamplerStateUndo = 0;
    memset(m_bIsSamplerStateUndo, 0, sizeof(m_bIsSamplerStateUndo));

    PblMatrix& rView = *(PblMatrix*)&RedRenderer::m_mView;
    PblMatrix& rProj = RedRenderer::m_mProjection;
    if (!RedRenderer::m_bIsSetTransformViewUndo && !RedRenderer::m_bIsSetTransformProjectionUndo)
    {
        return;
    }

    if (RedRenderer::m_bIsSetTransformViewUndo)
    {
        RedRenderer::m_bIsSetTransformViewUndo = 0;
        rView = RedRenderer::m_mViewUndo;
        if (stateManagerEnabled_)
        {
            dx::StateManager_DX::GetInstance().SetTransform(D3DTS_VIEW, (const D3DMATRIX*)&rView);
        }
        else
        {
            m_pd3dDevice->SetTransform(D3DTS_VIEW, (const D3DMATRIX*)&rView);
        }
    }
    if (RedRenderer::m_bIsSetTransformProjectionUndo)
    {
        RedRenderer::m_bIsSetTransformProjectionUndo = 0;
        rProj = RedRenderer::m_mProjectionUndo;
        if (stateManagerEnabled_)
        {
            dx::StateManager_DX::GetInstance().SetTransform(D3DTS_PROJECTION, (const D3DMATRIX*)&rProj);
        }
        else
        {
            m_pd3dDevice->SetTransform(D3DTS_PROJECTION, (const D3DMATRIX*)&rProj);
        }
    }

    PblMatrix mViewProj = rView * rProj;
    RedRenderer::m_mViewProjection = mViewProj;
}

// TEMPLATE: SWBF2 0x006af340
// util::HeapInsert_<util::TKeyPair_<RenderItem *,unsigned int>,util::Vector<util::TKeyPair_<RenderItem *,unsigned int>,util::BaseArray<util::TKeyPair_<RenderItem *,unsigned int>,util::TNewArrayAlloc<util::TKeyPair_<RenderItem *,unsigned int> > > >,util::GreaterEqOp<util::TKeyPair_<RenderItem *,unsigned int> > >
template void util::HeapInsert_<util::TKeyPair_<RenderItem*, unsigned int>, util::Vector<util::TKeyPair_<RenderItem*, unsigned int> >,
                                util::GreaterEqOp<util::TKeyPair_<RenderItem*, unsigned int> > >(
    util::Vector<util::TKeyPair_<RenderItem*, unsigned int> >&, int, util::TKeyPair_<RenderItem*, unsigned int> const&);

// TEMPLATE: SWBF2 0x006af390
// util::HeapPop_<util::TKeyPair_<RenderItem *,unsigned int>,util::Vector<util::TKeyPair_<RenderItem *,unsigned int>,util::BaseArray<util::TKeyPair_<RenderItem *,unsigned int>,util::TNewArrayAlloc<util::TKeyPair_<RenderItem *,unsigned int> > > >,util::GreaterEqOp<util::TKeyPair_<RenderItem *,unsigned int> > >
template void util::HeapPop_<util::TKeyPair_<RenderItem*, unsigned int>, util::Vector<util::TKeyPair_<RenderItem*, unsigned int> >,
                             util::GreaterEqOp<util::TKeyPair_<RenderItem*, unsigned int> > >(
    util::Vector<util::TKeyPair_<RenderItem*, unsigned int> >&, int);

// GLOBAL: SWBF2 0x007de2a2

bool sUseSecondOpaqueQueue = true;

template <class HEAP>
void RedRenderer::internalRenderFromHeap(HEAP& heap)
{
    SortIdT sortId;
    sortId.id = ~heap.Value();
    RenderItem* pItem = heap.Get();
    heap.Pop();

    if (pItem->pVisibilityQuery)
    {
        unsigned int uiPixels;
        if (dx::StateManager_DX::GetInstance().GetQueryData(pItem->pVisibilityQuery, &uiPixels, sizeof(uiPixels), 0) == S_OK && uiPixels == 0)
        {
            pItem->Free();
            return;
        }
    }

    if (pItem->flags & 0x1000)
    {
        pItem->pVisibilityQuery = internalGetD3DVisibilityQuery();
        unsigned int uiFlags = pItem->flags;
        pItem->flags = uiFlags & ~0x20;
        if (!pItem->pVisibilityQuery)
        {
            internalRenderZPrepassProg1(pItem, sortId.o_shaderID);
        }
        else
        {
            dx::StateManager_DX::GetInstance().IssueQuery(pItem->pVisibilityQuery, D3DISSUE_BEGIN);
            internalRenderZPrepassProg1(pItem, sortId.o_shaderID);
            dx::StateManager_DX::GetInstance().IssueQuery(pItem->pVisibilityQuery, D3DISSUE_END);
        }
        pItem->flags = uiFlags & ~0x1000;
        return;
    }

    if (sortId.transparent)
    {
        internalRenderFunc(pItem, sortId.t_shaderID, sortId.t_pass);
        if (sortId.t_pass + 1 < pItem->pShaderChain[pItem->uiCurrentShader]
                                    ->GetShaderDef()->m_states[pItem->uiShaderState].uiNumPasses)
        {
            ++sortId.t_pass;
            const pcRedShaderDef::StateT& rState = pItem->pShaderChain[pItem->uiCurrentShader]
                                                       ->GetShaderDef()->m_states[pItem->uiShaderState];
            sortId.t_tnl = internalGetTransformAndLightingID(
                pItem->pPrim->m_vertexFormat->m_uiVertexBufferRVF, pItem->uiEnvState,
                rState.pass[sortId.t_pass].uiPassCaps);
            heap.Push(pItem, ~sortId.id);
            return;
        }
        if (pItem->uiCurrentShader + 1 < pItem->uiShaderChainSize)
        {
            ++pItem->uiCurrentShader;
            pcRedShader* pShader = pItem->pShaderChain[pItem->uiCurrentShader];
            const unsigned int uiNextState = (pShader->*pShader->GetStateFunc)(pItem);
            if (!pShader->AcceptState(uiNextState))
            {
                pItem->Free();
                return;
            }
            pItem->uiShaderState = uiNextState;
            sortId.t_pass = 0;
            sortId.t_customID = pItem->pShaderChain[pItem->uiCurrentShader]->GetID(pItem->uiShaderState);
            sortId.t_tnl = internalGetTransformAndLightingID(
                pItem->pPrim->m_vertexFormat->m_uiVertexBufferRVF, pItem->uiEnvState,
                pItem->pShaderChain[pItem->uiCurrentShader]->GetPassCaps(pItem->uiShaderState,
                                                                         sortId.t_pass));
            heap.Push(pItem, ~sortId.id);
            return;
        }
    }
    else
    {
        internalRenderFunc(pItem, sortId.o_shaderID, sortId.o_pass);
        SortHeap& rQueue = m_opaqueQueues._elements[heap.globalPass_ + (sUseSecondOpaqueQueue ? 1 : 0)];
        if (sortId.o_pass + 1 < pItem->pShaderChain[pItem->uiCurrentShader]
                                    ->GetShaderDef()->m_states[pItem->uiShaderState].uiNumPasses)
        {
            ++sortId.o_pass;
            const pcRedShaderDef::StateT& rState = pItem->pShaderChain[pItem->uiCurrentShader]
                                                       ->GetShaderDef()->m_states[pItem->uiShaderState];
            sortId.o_tnl = internalGetTransformAndLightingID(
                pItem->pPrim->m_vertexFormat->m_uiVertexBufferRVF, pItem->uiEnvState,
                rState.pass[sortId.o_pass].uiPassCaps);
            rQueue.Push(pItem, ~sortId.id);
            return;
        }
        if (pItem->uiCurrentShader + 1 < pItem->uiShaderChainSize)
        {
            ++pItem->uiCurrentShader;
            pcRedShader* pShader = pItem->pShaderChain[pItem->uiCurrentShader];
            const unsigned int uiNextState = (pShader->*pShader->GetStateFunc)(pItem);
            if (!pShader->AcceptState(uiNextState))
            {
                pItem->Free();
                return;
            }
            pItem->uiShaderState = uiNextState;
            sortId.o_pass = 0;
            sortId.o_customID = GetShaderID_(pItem->pShaderChain[pItem->uiCurrentShader], pItem,
                                             pItem->uiShaderState);
            sortId.o_tnl = internalGetTransformAndLightingID(
                pItem->pPrim->m_vertexFormat->m_uiVertexBufferRVF, pItem->uiEnvState,
                pItem->pShaderChain[pItem->uiCurrentShader]->GetPassCaps(pItem->uiShaderState,
                                                                         sortId.o_pass));
            rQueue.Push(pItem, ~sortId.id);
            return;
        }
    }
    pItem->Free();
}

// TEMPLATE: SWBF2 0x006af430
// RedRenderer::internalRenderFromHeap<TransparentHeap<RenderItem *,unsigned int> >
template void RedRenderer::internalRenderFromHeap<TransparentHeap<RenderItem*, unsigned int> >(
    TransparentHeap<RenderItem*, unsigned int>&);
// TEMPLATE: SWBF2 0x006af820
// RedRenderer::internalRenderFromHeap<RedRenderer::SortHeap>
template void RedRenderer::internalRenderFromHeap<RedRenderer::SortHeap>(RedRenderer::SortHeap&);

// FUNCTION: SWBF2 0x006aff80
RedLightingState& RedLightingState::operator=(const RedLightingState& rOther)
{
    ambientLight = rOther.ambientLight;
    pDirectionalLights[0] = rOther.pDirectionalLights[0];
    pDirectionalLights[1] = rOther.pDirectionalLights[1];
    pOmniLights[0] = rOther.pOmniLights[0];
    pOmniLights[1] = rOther.pOmniLights[1];
    pOmniLights[2] = rOther.pOmniLights[2];
    pOmniLights[3] = rOther.pOmniLights[3];
    pSpotLights[0] = rOther.pSpotLights[0];
    pDirectionalFactor[0] = rOther.pDirectionalFactor[0];
    pDirectionalFactor[1] = rOther.pDirectionalFactor[1];
    pProjectedLight = rOther.pProjectedLight;
    pEnvMap = rOther.pEnvMap;
    envMapFactor = rOther.envMapFactor;
    numDirectionalLights = rOther.numDirectionalLights;
    numOmniLights = rOther.numOmniLights;
    numSpotLights = rOther.numSpotLights;
    bStaticLighting = rOther.bStaticLighting;
    numSpecularLights = rOther.numSpecularLights;
    return *this;
}

// FUNCTION: SWBF2 0x006b28a0
inline void RedRenderer::SortHeap::Push(RenderItem* pItem, unsigned int uiKey)
{
    util::TKeyPair_<RenderItem*, unsigned int> pair(pItem, uiKey);
    int iIndex = GetSize();
    Add(pair);
    util::HeapInsert_<util::TKeyPair_<RenderItem*, unsigned int>, util::Vector<util::TKeyPair_<RenderItem*, unsigned int> >,
                      util::GreaterEqOp<util::TKeyPair_<RenderItem*, unsigned int> > >(*this, iIndex, pair);
}

// FUNCTION: SWBF2 0x006b34b0
void RedRenderer::SetDefaultLightingState(const RedLightingState& state)
{
    RedRenderer::m_aLightingStatePool[2050] = state;
}

// FUNCTION: SWBF2 0x006b3770
void RedRenderer::SetLightingState(const RedLightingState& state)
{
    if (&state >= m_aLightingStatePool && &state < m_aLightingStatePool + 2051)
    {
        RedRenderer::m_pLightingState = (RedLightingState*)&state;
        return;
    }
    RedLightingState* pState = AllocLightingStateInCache();
    *pState = state;
    RedRenderer::m_pLightingState = pState;
}

// FUNCTION: SWBF2 0x006b8180
void RedRenderer::pcEnableScreenSpaceShadow(bool bEnable)
{
    if (RedRenderer::m_renderCaps.pipeline == PIPELINE_FIXED)
    {
        bEnable = false;
    }
    RedRenderer::m_bScreenSpaceShadows = bEnable;
}

// FUNCTION: SWBF2 0x006b8540
const D3DPRESENT_PARAMETERS& RedRenderer::pcGetPresentParameters()
{
    return m_d3dpp;
}

// FUNCTION: SWBF2 0x006b8580
pcRedShader* RedRenderer::pcGetSystemShader(SystemShaderT eShader)
{
    return m_systemShaders[eShader];
}

// FUNCTION: SWBF2 0x006b8590
bool RedRenderer::pcGetUserNearClipPlaneEnable()
{
    return RedRenderer::m_userNearClipPlaneEnable;
}

// FUNCTION: SWBF2 0x006b8750
bool RedRenderer::pcIsNearScene()
{
    return m_bIsNearScene;
}

// FUNCTION: SWBF2 0x006b9390
void RedRenderer::pcSetFogForBlendMode(FOGFORBLEND_MODE eMode)
{
    if (!RedRenderer::m_bFogEnable)
    {
        return;
    }

    switch (eMode)
    {
    case FOGFORBLEND_ADD:
        pcSetRenderState(D3DRS_FOGCOLOR, 0xFF000000);
        break;
    case FOGFORBLEND_MODULATE:
        pcSetRenderState(D3DRS_FOGCOLOR, (RedColor::WHITE * m_lightingScaleColor).GetARGB());
        break;
    case FOGFORBLEND_MODULATE2X:
    {
        RedColor grey;
        grey.b = 0x80;
        grey.g = 0x80;
        grey.r = 0x80;
        grey.a = 0xFF;
        pcSetRenderState(D3DRS_FOGCOLOR, (grey * m_lightingScaleColor).GetARGB());
        break;
    }
    default:
        pcSetRenderState(D3DRS_FOGCOLOR, (RedRenderer::m_colorFog * m_lightingScaleColor).GetARGB());
        break;
    }
}

// FUNCTION: SWBF2 0x006b94a0
void RedRenderer::pcSetImmediateMode(int iValue)
{
    RedRenderer::m_iImmediateMode = iValue;
}

// FUNCTION: SWBF2 0x006b9650
void RedRenderer::pcSetRenderTarget(RedTexture* pTarget, RedDepthSurface* pDepthSurface)
{
    IDirect3DSurface9* pDepth = (IDirect3DSurface9*)pDepthSurface;
    // GLOBAL: SWBF2 0x00772314
    static const RedViewport s_fullViewport = { 0.0f, 0.0f, 1.0f, 1.0f };

    if (!pTarget && !m_pBackBufferSurface)
    {
        return;
    }

    for (int i = 0; i < 4; ++i)
    {
        if (m_curSetTextures[i] && m_curSetTextures[i] == m_curRenderTarget)
        {
        }
    }

    if (pDepth)
    {
        m_curDepthTarget = pDepth;
        D3DSURFACE_DESC desc;
        pDepth->GetDesc(&desc);
        if (desc.Format == D3DFMT_D16 || desc.Format == D3DFMT_D16_LOCKABLE)
        {
            m_fMaxZDepth = 65535.0f;
        }
        else
        {
            m_fMaxZDepth = 16777215.0f;
        }
    }
    else
    {
        m_curDepthTarget = 0;
        m_fMaxZDepth = 16777215.0f;
    }

    IDirect3DSurface9* pSurface;
    if (pTarget)
    {
        ((IDirect3DTexture9*)pTarget->m_pTexture)->GetSurfaceLevel(0, &pSurface);
        m_curRenderTarget = pTarget;
    }
    else
    {
        m_pBackBufferSurface->AddRef();
        pSurface = m_pBackBufferSurface;
        m_curRenderTarget = 0;
    }
    dx::StateManager_DX::GetInstance().SetRenderTarget(0, pSurface);
    dx::StateManager_DX::GetInstance().SetDepthStencilSurface(pDepth);
    pSurface->Release();
    pcSetViewport(s_fullViewport);
}

// FUNCTION: SWBF2 0x006b9de0
void RedRenderer::pcSetUserNearClipPlaneEnable(bool bEnable)
{
    if (RedRenderer::m_userNearClipPlaneEnable == bEnable)
    {
        return;
    }
    RedRenderer::m_userNearClipPlaneEnable = bEnable;
    internalUpdateSceneConstants();
}

void RedRenderer::pcCreateDepthSurface(unsigned int uiWidth, unsigned int uiHeight,
                                       RedDepthSurface** ppOut)
{
    RedRenderer::pcGetDevice()->CreateDepthStencilSurface(
        uiWidth, uiHeight, D3DFMT_D24S8, D3DMULTISAMPLE_NONE, 0, TRUE,
        (IDirect3DSurface9**)ppOut, 0);
}

void RedRenderer::pcReleaseDepthSurface(RedDepthSurface*& pSurface)
{
    if (pSurface)
    {
        ((IDirect3DSurface9*)pSurface)->Release();
        pSurface = 0;
    }
}

void RedRenderer::pcGetSurfaceInfo(const RedTexture* pBuffer, RedSurfaceInfo& kBack,
                                   RedSurfaceInfo& kBuffer)
{
    IDirect3DSurface9* pBackBuffer;
    dx::StateManager_DX::GetInstance().GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, &pBackBuffer);
    IDirect3DSurface9* pBufferSurface;
    ((IDirect3DTexture9*)pBuffer->m_pTexture)->GetSurfaceLevel(0, &pBufferSurface);
    D3DSURFACE_DESC backDesc;
    pBackBuffer->GetDesc(&backDesc);
    D3DSURFACE_DESC bufferDesc;
    pBufferSurface->GetDesc(&bufferDesc);
    pBackBuffer->Release();
    pBufferSurface->Release();

    kBack.uiWidth = backDesc.Width;
    kBack.uiHeight = backDesc.Height;
    kBack.eFormat = backDesc.Format;
    kBack.eMultiSample = backDesc.MultiSampleType;
    kBuffer.uiWidth = bufferDesc.Width;
    kBuffer.uiHeight = bufferDesc.Height;
    kBuffer.eFormat = bufferDesc.Format;
    kBuffer.eMultiSample = bufferDesc.MultiSampleType;
}

void RedRenderer::pcGetPresentInfo(RedSurfaceInfo& kOut)
{
    kOut.uiWidth = m_d3dpp.BackBufferWidth;
    kOut.uiHeight = m_d3dpp.BackBufferHeight;
    kOut.eFormat = m_d3dpp.BackBufferFormat;
    kOut.eMultiSample = m_d3dpp.MultiSampleType;
}

bool RedRenderer::pcCanStretchFromTextures()
{
    return (m_deviceCaps.DevCaps2 & D3DDEVCAPS2_CAN_STRETCHRECT_FROM_TEXTURES) != 0;
}

void RedRenderer::pcCopyBackBuffer(const RECT* pSrc, const RedTexture* pDest,
                                   const RECT* pDestRect)
{
    IDirect3DSurface9* pBackBuffer;
    dx::StateManager_DX::GetInstance().GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, &pBackBuffer);
    IDirect3DSurface9* pSurface;
    ((IDirect3DTexture9*)pDest->m_pTexture)->GetSurfaceLevel(0, &pSurface);
    dx::StateManager_DX::GetInstance().StretchRect(pBackBuffer, pSrc, pSurface, pDestRect,
                                                   D3DTEXF_NONE);
    pBackBuffer->Release();
    pSurface->Release();
}

void RedRenderer::pcCopyBackBufferRects(const RedTexture* pDest, const RECT* pSrc,
                                        const RECT* pDst, int iCount)
{
    IDirect3DSurface9* pBackBuffer;
    dx::StateManager_DX::GetInstance().GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, &pBackBuffer);
    IDirect3DSurface9* pSampleSurface;
    ((IDirect3DTexture9*)pDest->m_pTexture)->GetSurfaceLevel(0, &pSampleSurface);
    dx::StateManager_DX::GetInstance().ColorFill(pSampleSurface, 0, RedColor(0, 0, 0, 0));
    for (int i = 0; i < iCount; i++)
    {
        dx::StateManager_DX::GetInstance().StretchRect(pBackBuffer, &pSrc[i], pSampleSurface,
                                                       &pDst[i], D3DTEXF_NONE);
    }
    pBackBuffer->Release();
    pSampleSurface->Release();
}

void RedRenderer::pcCopyRenderTarget(const RECT* pSrc, const RedTexture* pSun,
                                     const RECT* pSunRect, const RedTexture* pSample,
                                     const RECT* pSampleRect, bool bCopySample)
{
    IDirect3DSurface9* pSource;
    IDirect3DSurface9* pSunSurface;
    IDirect3DSurface9* pSampleSurface;
    dx::StateManager_DX::GetInstance().GetRenderTarget(0, &pSource);
    ((IDirect3DTexture9*)pSun->pcGetD3DTexture())->GetSurfaceLevel(0, &pSunSurface);
    ((IDirect3DTexture9*)pSample->pcGetD3DTexture())->GetSurfaceLevel(0, &pSampleSurface);
    dx::StateManager_DX::GetInstance().StretchRect(pSource, pSrc, pSunSurface, pSunRect,
                                                   D3DTEXF_NONE);
    if (bCopySample)
    {
        dx::StateManager_DX::GetInstance().StretchRect(pSource, pSrc, pSampleSurface,
                                                       pSampleRect, D3DTEXF_NONE);
    }
    pSource->Release();
    pSunSurface->Release();
    pSampleSurface->Release();
}

void RedRenderer::pcQueryBegin(RedQuery*& pQuery)
{
    if (!pQuery)
    {
        dx::StateManager_DX::GetInstance().CreateQuery(D3DQUERYTYPE_OCCLUSION,
                                                       (IDirect3DQuery9**)&pQuery);
    }
    dx::StateManager_DX::GetInstance().IssueQuery((IDirect3DQuery9*)pQuery, D3DISSUE_BEGIN);
}

bool RedRenderer::pcQuerySupported()
{
    return dx::StateManager_DX::GetInstance().CreateQuery(D3DQUERYTYPE_OCCLUSION, 0) == D3D_OK;
}

bool RedRenderer::pcQueryResult(RedQuery* pQuery, unsigned int& uiValue)
{
    return dx::StateManager_DX::GetInstance().GetQueryData((IDirect3DQuery9*)pQuery, &uiValue,
                                                           sizeof(uiValue), 0) == D3D_OK;
}

void RedRenderer::pcQueryEnd(RedQuery* pQuery)
{
    dx::StateManager_DX::GetInstance().IssueQuery((IDirect3DQuery9*)pQuery, D3DISSUE_END);
}

void RedRenderer::pcQueryRelease(RedQuery* pQuery)
{
    ((IDirect3DQuery9*)pQuery)->Release();
}

void RedRenderer::pcWaitForGpu()
{
    IDirect3DQuery9* pQuery;
    dx::StateManager_DX::GetInstance().CreateQuery(D3DQUERYTYPE_EVENT, &pQuery);
    if (pQuery)
    {
        dx::StateManager_DX::GetInstance().IssueQuery(pQuery, D3DISSUE_END);
        BOOL bData;
        while (dx::StateManager_DX::GetInstance().GetQueryData(pQuery, &bData, sizeof(bData),
                                                               D3DGETDATA_FLUSH) == S_FALSE)
        {
            Sleep(0);
        }
        pQuery->Release();
    }
}

void RedRenderer::pcGetDisplayModeSize(unsigned int& uiWidth, unsigned int& uiHeight)
{
    D3DDISPLAYMODE mode;
    RedRenderer::pcGetDevice()->GetDisplayMode(0, &mode);
    uiWidth = mode.Width;
    uiHeight = mode.Height;
}

void RedRenderer::pcLockFrontBuffer(RedLockedImage& kImage)
{
    D3DDISPLAYMODE mode;
    RedRenderer::pcGetDevice()->GetDisplayMode(0, &mode);
    IDirect3DSurface9* pSurface;
    RedRenderer::pcGetDevice()->CreateOffscreenPlainSurface(mode.Width, mode.Height, D3DFMT_A8R8G8B8,
                                                            D3DPOOL_SYSTEMMEM, &pSurface, NULL);
    RedRenderer::pcGetDevice()->GetFrontBufferData(0, pSurface);

    D3DSURFACE_DESC desc;
    pSurface->GetDesc(&desc);
    D3DLOCKED_RECT rect;
    pSurface->LockRect(&rect, NULL, D3DLOCK_READONLY);

    kImage.pBits = rect.pBits;
    kImage.iPitch = rect.Pitch;
    kImage.uiWidth = desc.Width;
    kImage.uiHeight = desc.Height;
    kImage.pSurface = (RedLockedSurface*)pSurface;
}

void RedRenderer::pcUnlockFrontBuffer(RedLockedImage& kImage)
{
    IDirect3DSurface9* pSurface = (IDirect3DSurface9*)kImage.pSurface;
    pSurface->UnlockRect();
    pSurface->Release();
}

void RedRenderer::pcGetAdapterIds(unsigned long& ulVendor, unsigned long& ulDevice)
{
    const D3DADAPTER_IDENTIFIER9& identifier = RedRenderer::pcGetAdaptorIdentifier();
    ulVendor = identifier.VendorId;
    ulDevice = identifier.DeviceId;
}

// LIBRARY: SWBF2 0x006ac57c
// Direct3DCreate9
