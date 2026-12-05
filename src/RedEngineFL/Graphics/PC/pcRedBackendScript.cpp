#include "pcRedBackendScript.h"

#include <stdio.h>
#include <string.h>

#include "pcRedBackendNull.h"
#include "pcRedRenderer.h"
#include "pcRedTexture.h"
#include "pcDisplayLogic.h"
#include "RedEngineFL/Util/RedLog.h"
#include "RedEngineFL/Graphics/PC/pcGammaPass.h"
#include "Battlefront2/Source/pcCrash.h"
#include "Battlefront2/Source/ColorControl.h"

extern bool g_bNoRender;
extern HWND hGlobalWnd;

struct TrackedTarget
{
    RedGpuTexture* pTexture;
    unsigned int uiW;
    unsigned int uiH;
};

static ResetScript gResetScript;
static TrackedTarget gTrackedTargets[256];
static RedNullSurface gTrackedBackStore;
static RedNullSurface gTrackedDepthStore;
static RedNullSurface* gTrackedBack;
static RedNullSurface* gTrackedDepth;
static TrackedTarget gGammaTargets[16];
static unsigned int gGammaAlive;
static unsigned int gGammaW;
static unsigned int gGammaH;
static unsigned int gGammaDraws;
static unsigned int gGammaRampNonId;
static unsigned int gGammaRampId;
static bool gGammaPending;
static bool gGammaDrawPending;

ResetScript& GetResetScript()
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

bool IsGammaKind(ResetKind eKind)
{
    return eKind == kResetKindGammaPass || eKind == kResetKindGammaFallback ||
           eKind == kResetKindGammaDrawFail || eKind == kResetKindGammaLost;
}

static bool IsTargetTrackKind(ResetKind eKind)
{
    return eKind == kResetKindApplyMode || eKind == kResetKindApplyModeSmall;
}

static bool gTrackedTargetsFull;

static void TrackTarget(RedGpuTexture* pTexture, unsigned int uiW, unsigned int uiH)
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

static void UntrackTarget(RedGpuTexture* pTexture)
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

static bool IsBufferTexture(const RedGpuTexture* pTexture)
{
    for (unsigned int b = 0; b < 3; ++b)
    {
        const RedTexture* pBuffer = RedRenderer::m_buffers[b];
        if (pBuffer && pBuffer->m_pTexture &&
            pTexture == pBuffer->m_pTexture)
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
            if (t.pTexture && t.pTexture == pBuffer->m_pTexture &&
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

static void TrackGammaTarget(RedGpuTexture* pTexture, unsigned int uiW, unsigned int uiH)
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

static void UntrackGammaTarget(RedGpuTexture* pTexture)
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

void ResetScriptFrame()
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
        RedRenderer::pcApplyDisplayMode(uiW, uiH, eMode, uiW, uiH, true, RED_MULTISAMPLE_NONE, 0);
    }
}

void ResetScriptInit()
{
    ResetScript& s = GetResetScript();
    if (s.eKind == kResetKindLaterInit && ++s.uiInits == 2)
    {
        s.bArmed = true;
    }
}

DWORD ResetClock()
{
    const ResetScript& s = GetResetScript();
    if (s.eKind != kResetKindNone)
    {
        return s.dwSkewMs;
    }
    return GetTickCount();
}

static RedNullSurface* AcquireTracked(RedNullSurface*& pSurface, RedNullSurface& store)
{
    if (!pSurface)
    {
        pSurface = &store;
        pSurface->bTracked = true;
    }
    ++pSurface->iRefCount;
    return pSurface;
}

static unsigned int gShellChainAlive;
static unsigned long gShellLastFilter = RED_TEXF_NONE;

static const char* FilterName(unsigned long eFilter)
{
    if (eFilter == RED_TEXF_LINEAR)
    {
        return "linear";
    }
    if (eFilter == RED_TEXF_NONE)
    {
        return "none";
    }
    return "other";
}

class ResetScriptHooks : public RedBackendNullHooks
{
public:

    constexpr ResetScriptHooks() {}

    bool CreatePixelShader(const unsigned long*) override
    {
        return IsGammaKind(GetResetScript().eKind);
    }

    bool CreateSaveState() override
    {
        if (IsGammaKind(GetResetScript().eKind))
        {
            gGammaPending = true;
            return true;
        }
        return false;
    }

    long CreateTexture(unsigned int Width, unsigned int Height, unsigned int, unsigned long Usage, RedFormat,
                       RedPool Pool) override
    {
        const ResetScript& s = GetResetScript();
        if (s.eKind == kResetKindApplyTargetFail && s.bApplyDone && (Usage & RED_USAGE_RENDERTARGET) &&
            Pool == RED_POOL_DEFAULT && Width * Height > s.uiBaseW * s.uiBaseH)
        {
            return RED_ERR_OUTOFVIDEOMEMORY;
        }
        const bool bGammaTarget =
            GammaPass::IsEnsuring() && (Usage & RED_USAGE_RENDERTARGET) && Pool == RED_POOL_DEFAULT;
        if (bGammaTarget && (s.eKind == kResetKindGammaFallback || s.uiGammaLostPolls > 0))
        {
            return RED_ERR_OUTOFVIDEOMEMORY;
        }
        return RED_OK;
    }

    void TextureCreated(RedGpuTexture* pTexture, unsigned int Width, unsigned int Height, unsigned long Usage,
                        RedPool Pool) override
    {
        const ResetScript& s = GetResetScript();
        const bool bGammaTarget =
            GammaPass::IsEnsuring() && (Usage & RED_USAGE_RENDERTARGET) && Pool == RED_POOL_DEFAULT;
        if (IsTargetTrackKind(s.eKind) && (Usage & RED_USAGE_RENDERTARGET) &&
            Pool == RED_POOL_DEFAULT)
        {
            TrackTarget(pTexture, Width, Height);
        }
        if (bGammaTarget)
        {
            TrackGammaTarget(pTexture, Width, Height);
        }
    }

    void TextureReleased(RedGpuTexture* pTexture) override
    {
        if (IsTargetTrackKind(gResetScript.eKind))
        {
            UntrackTarget(pTexture);
        }
        UntrackGammaTarget(pTexture);
    }

    RedNullSurface* GetBackBuffer(unsigned int, unsigned int, unsigned long) override
    {
        if (GetResetScript().eKind != kResetKindNone)
        {
            return AcquireTracked(gTrackedBack, gTrackedBackStore);
        }
        return 0;
    }

    RedNullSurface* GetDepthStencilSurface() override
    {
        if (GetResetScript().eKind != kResetKindNone)
        {
            return AcquireTracked(gTrackedDepth, gTrackedDepthStore);
        }
        return 0;
    }

    void GetCaps(RedGpuCaps& rCaps) override
    {
        const bool bLowCaps = strcmp(pcCrash::GetCrashTest(), "lowcaps") == 0;
        rCaps.VertexShaderVersion = bLowCaps ? RED_VS_VERSION_1_0 : RED_VS_VERSION_3_0;
        rCaps.PixelShaderVersion = bLowCaps ? RED_PS_VERSION_1_0 : RED_PS_VERSION_3_0;
        rCaps.MaxVertexShaderConst = bLowCaps ? 64 : 256;
        if (GetResetScript().eKind == kResetKindShellStretch)
        {
            rCaps.StretchRectFilterCaps = RED_PTFILTERCAPS_MINFLINEAR | RED_PTFILTERCAPS_MAGFLINEAR;
        }
    }

    long Present() override
    {
        ResetScript& s = GetResetScript();
        if (s.bPresentFailPending)
        {
            s.bPresentFailPending = false;
            s.bPresentFailed = true;
            return RED_ERR_INVALIDCALL;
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
                                                    RedRenderer::m_d3dpp.BackBufferHeight, gGammaDraws,
                                                    gGammaRampNonId));
        }
        return RED_OK;
    }

    long Reset(RedGpuPresentParams* pPresentationParameters) override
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
                return RED_ERR_INVALIDCALL;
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
                return RED_ERR_DEVICELOST;
            }
            s.bDone = true;
            return RED_OK;
        }
        if (s.bArmed && !s.bDone)
        {
            if (gTrackedBack)
            {
                check(gTrackedBack->iRefCount == 1);
            }
            if (gTrackedDepth)
            {
                check(gTrackedDepth->iRefCount == 1);
            }
            if (s.eKind == kResetKindFatal)
            {
                return RED_ERR_INVALIDCALL;
            }
            const unsigned int uiFailures =
                s.eKind == kResetKindFlap ? 24 : (s.eKind == kResetKindLaterInit ? 1 : 3);
            if (s.uiLost < uiFailures)
            {
                ++s.uiLost;
                return RED_ERR_DEVICELOST;
            }
            s.bDone = true;
        }
        return RED_OK;
    }

    long TestCooperativeLevel() override
    {
        ResetScript& s = GetResetScript();
        if (s.uiGammaLostPolls > 0)
        {
            --s.uiGammaLostPolls;
            return RED_ERR_DEVICELOST;
        }
        if (s.bArmed && !s.bDone)
        {
            if (s.eKind == kResetKindFlap && s.uiLost == 12 && s.uiPolls == 0)
            {
                ++s.uiPolls;
                return RED_ERR_DEVICELOST;
            }
            if (s.eKind == kResetKindLaterInit && s.uiPolls < 60)
            {
                if (++s.uiPolls == 5)
                {
                    PostMessageA(hGlobalWnd, WM_CLOSE, 0, 0);
                }
                s.dwSkewMs += 1000;
                return RED_ERR_DEVICELOST;
            }
            return RED_ERR_DEVICENOTRESET;
        }
        return RED_OK;
    }

    void SetGammaRamp(unsigned int, unsigned long, const RedGammaRamp* pRamp) override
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

    void DrawPrimitiveUP(unsigned long, unsigned int, const void*, unsigned int) override
    {
        ++gGammaDraws;
        if (gGammaDrawPending)
        {
            gGammaDrawPending = false;
            gGammaPending = true;
        }
    }

    long StretchRect(RedGpuSurface*, const RedGpuRect*, RedGpuSurface*, const RedGpuRect*,
                     unsigned long Filter) override
    {
        if (GetResetScript().eKind == kResetKindGammaDrawFail)
        {
            return RED_ERR_INVALIDCALL;
        }
        gShellLastFilter = Filter;
        return RED_OK;
    }

    void SwapChainCreated(unsigned int, unsigned int) override
    {
        ++gShellChainAlive;
    }

    void SwapChainPresented(unsigned int w, unsigned int h, unsigned int presents) override
    {
        if (presents == 30)
        {
            LOG(LogRender, Inform, "Shell stretch fake chain=%ux%u presents=%u filter=%s",
                w, h, presents, FilterName(gShellLastFilter));
            PCCRASH_TEST_ONLY(pcCrash::NoteScenario(pcCrash::kScenarioShellStretchFake, presents, 0, 0, 0, 0, 0, 0,
                                                    FilterName(gShellLastFilter)));
        }
    }

    void SwapChainReleased() override
    {
        --gShellChainAlive;
    }
};

static ResetScriptHooks sResetScriptHooks;

void ResetScriptInstall()
{
    if (g_bNoRender &&
        (GetResetScript().eKind != kResetKindNone || strcmp(pcCrash::GetCrashTest(), "lowcaps") == 0))
    {
        RedGetBackendNull().SetHooks(&sResetScriptHooks);
    }
}
