#include <math.h>
#include <string.h>
#include "PebbleFL/Common/PblMath.h"

#include "pcRedInputManager.h"
#include "RedEngineFL/Application/pc/pcFLRender.h"
#include "RedEngineFL/Interface/RedInterfaceScreen.h"
#include "RedEngineFL/Interface/RedBitmapElement.h"
#include "RedEngineFL/Graphics/PC/pcDisplayLogic.h"
#include "RedEngineFL/Graphics/PC/pcRedRenderer.h"
#include "RedEngineFL/Graphics/PC/pcRedTexture.h"
#include "RedEngineFL/Graphics/PC/pcDisplaySettings.h"
#include "RedEngineFL/Util/RedLog.h"
#include "Battlefront2/Source/pcCrash.h"

// GLOBAL: SWBF2 0x00787484
// GUID_SysMouse
// GLOBAL: SWBF2 0x00787bc4
// c_dfDIMouse2

extern HWND hGlobalWnd;
extern bool gAppActive;
extern bool g_bNoRender;
extern char gUiDumpDir[260];

static DWORD sdwCoopFlags = DISCL_EXCLUSIVE | DISCL_FOREGROUND;
static DisplayLogic::CursorPlan sPlan = {false, true, false, false};
static bool sbAttached;
static const unsigned int kCursorSrcMax = 64;
static unsigned int sauiSrc[kCursorSrcMax * kCursorSrcMax];
static unsigned int suiSrcW;
static unsigned int suiSrcH;
static bool sbHaveSrc;
static HCURSOR shCursor;
static unsigned int suiBuiltW;
static unsigned int suiBuiltH;
static bool sbCreateLogged;
static RECT sClipRect;
static bool sbClipped;
static unsigned int suiRawPrevDown;
static unsigned int suiLatched;
static bool sbClipWanted;
static const unsigned int kFrameMax = 100;
static const unsigned int kFrameEdgeMax = 256;
static HCURSOR sahFrames[kFrameMax];
static unsigned int suiFrames;
static unsigned int suiFrame;
#ifdef OPENSWBF2_TEST
static const char* spcBuiltImage = "";
#endif

static void ClientToBackBuffer(int x, int y, unsigned int cW, unsigned int cH, unsigned int bbW,
                               unsigned int bbH, int& ox, int& oy)
{
    if (RedRenderer::pcShellPresented())
    {
        DisplayLogic::MapClientToBackBufferRect(x, y, DisplayLogic::ShellPresentRect(bbW, bbH, cW, cH),
                                                bbW, bbH, ox, oy);
        return;
    }
    DisplayLogic::MapClientToBackBuffer(x, y, cW, cH, bbW, bbH, ox, oy);
}

static void BackBufferToClient(int x, int y, unsigned int bbW, unsigned int bbH, unsigned int cW,
                               unsigned int cH, int& ox, int& oy)
{
    if (RedRenderer::pcShellPresented())
    {
        DisplayLogic::MapBackBufferToClientRect(x, y, bbW, bbH,
                                                DisplayLogic::ShellPresentRect(bbW, bbH, cW, cH), ox, oy);
        return;
    }
    DisplayLogic::MapBackBufferToClient(x, y, bbW, bbH, cW, cH, ox, oy);
}

static HCURSOR MakeCursor(const unsigned int* puiSrc, unsigned int uiSrcW, unsigned int uiSrcH, unsigned int uiW,
                          unsigned int uiH, unsigned int uiHotX, unsigned int uiHotY)
{
    BITMAPV5HEADER kV5;
    memset(&kV5, 0, sizeof(kV5));
    kV5.bV5Size = sizeof(BITMAPV5HEADER);
    kV5.bV5Width = (LONG)uiW;
    kV5.bV5Height = -(LONG)uiH;
    kV5.bV5Planes = 1;
    kV5.bV5BitCount = 32;
    kV5.bV5Compression = BI_BITFIELDS;
    kV5.bV5RedMask = 0x00FF0000;
    kV5.bV5GreenMask = 0x0000FF00;
    kV5.bV5BlueMask = 0x000000FF;
    kV5.bV5AlphaMask = 0xFF000000;

    void* pvColor = 0;
    HBITMAP hColor = CreateDIBSection(0, (BITMAPINFO*)&kV5, DIB_RGB_COLORS, &pvColor, 0, 0);

    struct
    {
        BITMAPINFOHEADER bmiHeader;
        RGBQUAD bmiColors[2];
    } kInfo;
    memset(&kInfo, 0, sizeof(kInfo));
    BITMAPINFO* pInfo = (BITMAPINFO*)&kInfo;
    pInfo->bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    pInfo->bmiHeader.biWidth = (LONG)uiW;
    pInfo->bmiHeader.biHeight = -(LONG)uiH;
    pInfo->bmiHeader.biPlanes = 1;
    pInfo->bmiHeader.biBitCount = 1;
    pInfo->bmiHeader.biCompression = BI_RGB;
    pInfo->bmiColors[1].rgbRed = 0xff;
    pInfo->bmiColors[1].rgbGreen = 0xff;
    pInfo->bmiColors[1].rgbBlue = 0xff;
    void* pvMask = 0;
    HBITMAP hMask = CreateDIBSection(0, pInfo, DIB_RGB_COLORS, &pvMask, 0, 0);

    HCURSOR hCursor = 0;
    if (hColor && hMask && pvColor && pvMask)
    {
        DisplayLogic::CursorScaleBgra(puiSrc, uiSrcW, uiSrcH, (unsigned int*)pvColor, uiW, uiH);
        DisplayLogic::CursorMaskFromBgra((const unsigned int*)pvColor, uiW, uiH,
                                         (unsigned char*)pvMask);
        GdiFlush();
        ICONINFO kInfo;
        kInfo.fIcon = FALSE;
        kInfo.xHotspot = uiHotX;
        kInfo.yHotspot = uiHotY;
        kInfo.hbmMask = hMask;
        kInfo.hbmColor = hColor;
        hCursor = (HCURSOR)CreateIconIndirect(&kInfo);
    }
    if (hColor)
    {
        DeleteObject(hColor);
    }
    if (hMask)
    {
        DeleteObject(hMask);
    }
    return hCursor;
}

static void SetBuiltCursor(unsigned int uiW, unsigned int uiH)
{
    suiBuiltW = uiW;
    suiBuiltH = uiH;
    HCURSOR hNew = MakeCursor(sauiSrc, suiSrcW, suiSrcH, uiW, uiH, 0, 0);
    if (hNew)
    {
        if (shCursor && GetCursor() == shCursor)
        {
            ::SetCursor(hNew);
        }
        if (shCursor)
        {
            DestroyIcon((HICON)shCursor);
        }
        shCursor = hNew;
    }
    else if (!sbCreateLogged)
    {
        LOG(LogCore, Warning, "Cursor fallback reason=%s", "create");
        sbCreateLogged = true;
    }
}

static void WantedSize(unsigned int& uiW, unsigned int& uiH)
{
    RECT kRc = { 0, 0, 0, 0 };
    if (hGlobalWnd)
    {
        GetClientRect(hGlobalWnd, &kRc);
    }
    const float fScale = RedInterfaceScreen::GetLayoutScale();
    DisplayLogic::CursorSize((unsigned int)((float)suiSrcW * fScale + 0.5f),
                             (unsigned int)((float)suiSrcH * fScale + 0.5f),
                             RedInterfaceScreen::GetScreenHeight(),
                             RedInterfaceScreen::GetScreenHeight(), (unsigned int)kRc.bottom,
                             (unsigned int)kRc.bottom, uiW, uiH);
}

static void CopyCursorRows(const void* pBits, int iPitch, unsigned int uiWidth,
                           unsigned int uiHeight)
{
    for (unsigned int y = 0; y < uiHeight; y++)
    {
        memcpy(&sauiSrc[y * uiWidth], (unsigned char*)pBits + iPitch * y,
               uiWidth * sizeof(unsigned int));
    }
}

static const char* ReadCursorTexture(unsigned int uiTextureHash)
{
    const RedTexture* pTexture = RedTexture::Find(uiTextureHash);
    if (!pTexture || !pTexture->pcHasDeviceTexture())
    {
        return "notexture";
    }
    if (pTexture->m_type != RedTexture::PC_REDTEXTURE_TYPE_TEXTURE)
    {
        return "type";
    }
    unsigned int uiWidth;
    unsigned int uiHeight;
    if (!pTexture->pcGetLevelSize(uiWidth, uiHeight))
    {
        return "readback";
    }
    if (uiWidth == 0 || uiHeight == 0 || uiWidth > kCursorSrcMax
        || uiHeight > kCursorSrcMax)
    {
        return "size";
    }

    const char* pcReason = pTexture->pcReadArgb(uiWidth, uiHeight, CopyCursorRows);
    if (!pcReason)
    {
        suiSrcW = uiWidth;
        suiSrcH = uiHeight;
        sbHaveSrc = true;
    }
    return pcReason;
}

bool HwCursor::Software()
{
    return DisplayCfg::gDisplay.bSoftwareCursor && !suiFrames;
}

bool HwCursor::Shown()
{
    return sPlan.bHcursor;
}

HCURSOR HwCursor::Current()
{
    if (!sPlan.bHcursor)
    {
        return 0;
    }
    if (suiFrames)
    {
        return sahFrames[suiFrame];
    }
    if (shCursor)
    {
        return shCursor;
    }
    return LoadCursorA(0, IDC_ARROW);
}

void HwCursor::ReleaseClip()
{
    if (!sbClipped)
    {
        return;
    }
    ClipCursor(0);
    sbClipped = false;
}

void HwCursor::ReleaseFocus()
{
    if (sbClipWanted && suiFrames)
    {
        LOG(LogCore, Inform, "cursor clip released (focus)");
    }
    sbClipWanted = false;
    ReleaseClip();
}

unsigned int HwCursor::SetFrames(const unsigned int* puiBgra, unsigned int uiW, unsigned int uiH,
                                 unsigned int uiFrames, unsigned int uiHotX, unsigned int uiHotY)
{
    ClearFrames();
    if (!puiBgra || uiW == 0 || uiH == 0 || uiW > kFrameEdgeMax || uiH > kFrameEdgeMax || g_bNoRender)
    {
        return 0;
    }
    const unsigned int uiHx = uiHotX < uiW ? uiHotX : uiW - 1;
    const unsigned int uiHy = uiHotY < uiH ? uiHotY : uiH - 1;
    for (unsigned int i = 0; i < uiFrames && i < kFrameMax; ++i)
    {
        const HCURSOR hFrame = MakeCursor(puiBgra + (size_t)i * uiW * uiH, uiW, uiH, uiW, uiH, uiHx, uiHy);
        if (!hFrame)
        {
            break;
        }
        sahFrames[suiFrames++] = hFrame;
    }
    if (suiFrames)
    {
        FLRenderer::mCursorImage.Enable(false);
    }
    return suiFrames;
}

void HwCursor::ShowFrame(unsigned int uiFrame)
{
    if (!suiFrames || uiFrame >= suiFrames || uiFrame == suiFrame)
    {
        return;
    }
    const HCURSOR hOld = sahFrames[suiFrame];
    suiFrame = uiFrame;
    if (sPlan.bHcursor && GetCursor() == hOld)
    {
        ::SetCursor(sahFrames[suiFrame]);
    }
}

void HwCursor::ClearFrames()
{
    if (!suiFrames)
    {
        return;
    }
    if (sbClipWanted)
    {
        LOG(LogCore, Inform, "cursor clip released (exit)");
    }
    sbClipWanted = false;
    ReleaseClip();
    const bool bWasShown = GetCursor() == sahFrames[suiFrame];
    const unsigned int uiFrames = suiFrames;
    suiFrames = 0;
    suiFrame = 0;
    if (bWasShown)
    {
        ::SetCursor(HwCursor::Current());
    }
    for (unsigned int i = 0; i < uiFrames; ++i)
    {
        DestroyIcon((HICON)sahFrames[i]);
        sahFrames[i] = 0;
    }
}

void HwCursor::Destroy()
{
    sbAttached = false;
    ClearFrames();
    ReleaseClip();
    if (sPlan.bHcursor)
    {
        ::SetCursor(0);
        sPlan.bHcursor = false;
    }
    if (shCursor)
    {
        DestroyIcon((HICON)shCursor);
    }
    shCursor = 0;
    suiBuiltW = 0;
    suiBuiltH = 0;
    sbHaveSrc = false;
}

void HwCursor::Build(unsigned int uiTextureHash)
{
    Destroy();
    sbAttached = true;
    sbCreateLogged = false;
    if (!Software())
    {
        FLRenderer::mCursorImage.Enable(false);
    }
    if (Software() || g_bNoRender)
    {
        LOG(LogCore, Inform, "Cursor mode=%s image=skipped", Software() ? "sw" : "hw");
#ifdef OPENSWBF2_TEST
        spcBuiltImage = "skipped";
#endif
        return;
    }
    const char* pcReason = ReadCursorTexture(uiTextureHash);
    if (pcReason)
    {
        LOG(LogCore, Warning, "Cursor fallback reason=%s", pcReason);
        LOG(LogCore, Inform, "Cursor mode=hw image=fallback");
#ifdef OPENSWBF2_TEST
        spcBuiltImage = "fallback";
#endif
        return;
    }
    unsigned int uiW = 0;
    unsigned int uiH = 0;
    WantedSize(uiW, uiH);
    SetBuiltCursor(uiW, uiH);
    if (shCursor)
    {
        LOG(LogCore, Inform, "Cursor mode=hw image=built");
    }
    else
    {
        LOG(LogCore, Inform, "Cursor mode=hw image=fallback");
    }
#ifdef OPENSWBF2_TEST
    spcBuiltImage = shCursor ? "built" : "fallback";
#endif
}

#ifdef OPENSWBF2_TEST
const char* HwCursor::BuiltImage()
{
    return spcBuiltImage;
}
#endif

// FUNCTION: SWBF2 0x006da310
bool RedMouse::Exists()
{
    return pc_device != 0;
}

// FUNCTION: SWBF2 0x006da4b0
void RedMouse::Remove()
{
    pc_device->Unacquire();
    pc_device->SetCooperativeLevel(hGlobalWnd, sdwCoopFlags);
    m_connected = false;
}

// FUNCTION: SWBF2 0x006da320
void RedMouse::Init(unsigned char ucPortNum)
{
    pc_device = 0;
    m_portNum = ucPortNum;
    m_connected = false;
    pCursorImage = 0;

    POINT point;
    GetCursorPos(&point);
    int iCw = 0;
    int iCh = 0;
    if (hGlobalWnd)
    {
        RECT rc;
        ScreenToClient(hGlobalWnd, &point);
        GetClientRect(hGlobalWnd, &rc);
        iCw = rc.right;
        iCh = rc.bottom;
    }
    if (gUiDumpDir[0])
    {
        point.x = iCw / 2;
        point.y = iCh / 2;
    }
    const int iSw = (int)RedInterfaceScreen::GetScreenWidth();
    const int iSh = (int)RedInterfaceScreen::GetScreenHeight();
    ClientToBackBuffer(point.x, point.y, (unsigned int)iCw, (unsigned int)iCh, (unsigned int)iSw,
                       (unsigned int)iSh, m_X, m_Y);
    m_X = (m_X < 0) ? 0 : (m_X > iSw ? iSw : m_X);
    m_Y = (m_Y < 0) ? 0 : (m_Y > iSh ? iSh : m_Y);
    m_Z = 0;
    m_dZ = 0;
    m_dY = 0;
    m_dX = 0;
    m_uiDownButtons = 0;
    m_uiPressedButtons = 0;
    m_uiReleasedButtons = 0;

    IDirectInput8A* pDI = RedInputManager::pcGetDIInterface();

    if (pc_device)
    {
        return;
    }

    if (pDI->CreateDevice(GUID_SysMouse, &pc_device, 0) != DI_OK)
    {
        return;
    }

    HRESULT hr = pc_device->SetDataFormat(&c_dfDIMouse2);

    DIPROPRANGE diprg;
    diprg.diph.dwHow = DIPH_DEVICE;
    diprg.diph.dwObj = 0;
    diprg.diph.dwSize = sizeof(DIPROPRANGE);
    diprg.diph.dwHeaderSize = sizeof(DIPROPHEADER);
    diprg.lMin = (LONG)0x80000000;
    diprg.lMax = 0x7FFFFFFF;
    pc_device->GetProperty(DIPROP_RANGE, &diprg.diph);
    pc_device->SetProperty(DIPROP_RANGE, &diprg.diph);

    if (SUCCEEDED(hr))
    {
        hr = pc_device->SetCooperativeLevel(hGlobalWnd, DISCL_EXCLUSIVE | DISCL_FOREGROUND);
    }
    if (FAILED(hr))
    {
        pc_device->Release();
        pc_device = 0;
    }
}

// FUNCTION: SWBF2 0x006da450
void RedMouse::Insert()
{
    if (m_connected)
    {
        return;
    }

    memset(&pc_state, 0, sizeof(pc_state));

    pc_device->Unacquire();
    pc_device->SetCooperativeLevel(hGlobalWnd, sdwCoopFlags);

    HRESULT hr = pc_device->Acquire();
    while (hr == DIERR_INPUTLOST)
    {
        hr = pc_device->Acquire();
    }

    m_connected = (hr == DI_OK);
}

// FUNCTION: SWBF2 0x006da290
RedMouse::RedMouse()
{
}

// FUNCTION: SWBF2 0x006da2a0
RedMouse::~RedMouse()
{
}

// FUNCTION: SWBF2 0x006da4e0
void RedMouse::SetCursorPos(int iX, int iY)
{
    m_X = iX;
    m_Y = iY;

    m_X = Clamp(iX, 0, (int)RedInterfaceScreen::GetScreenWidth());
    m_Y = Clamp(iY, 0, (int)RedInterfaceScreen::GetScreenHeight());
    FLRenderer::SetCursorPos((float)m_X, (float)m_Y);

    const bool bOwnsCursor = DisplayLogic::OwnsSystemCursor(gAppActive, hGlobalWnd != 0,
                                                            hGlobalWnd != 0 && GetForegroundWindow() == hGlobalWnd);
#ifdef OPENSWBF2_TEST
    if (pcCrash::HandsOffRequested())
    {
        static bool sbWarpLogged;
        if (bOwnsCursor && !sbWarpLogged)
        {
            sbWarpLogged = true;
            LOG(LogCore, Error, "cursor warp refused under -handsoff: the window owns the system cursor");
        }
        return;
    }
#endif

    if (bOwnsCursor && !gUiDumpDir[0])
    {
        RECT rc;
        int iCx = 0;
        int iCy = 0;
        GetClientRect(hGlobalWnd, &rc);
        BackBufferToClient(m_X, m_Y, RedInterfaceScreen::GetScreenWidth(),
                           RedInterfaceScreen::GetScreenHeight(), (unsigned int)rc.right,
                           (unsigned int)rc.bottom, iCx, iCy);
        POINT pt = { iCx, iCy };
        ClientToScreen(hGlobalWnd, &pt);
        LOG(LogCore, Inform, "Cursor warp x=%d y=%d", (int)pt.x, (int)pt.y);
        ::SetCursorPos(pt.x, pt.y);
    }
}

// FUNCTION: SWBF2 0x006da2e0
void RedMouse::Cleanup()
{
    if (pc_device)
    {
        pc_device->Unacquire();
        pc_device->Release();
        pc_device = 0;
    }
    m_connected = false;
}

static void ReconcileCursor(RedMouse& kMouse)
{
    const bool bShown = (sbAttached && FLRenderer::mCursorGroup.IsEnabled()) || suiFrames != 0;
    const bool bActive = gAppActive && hGlobalWnd && !IsIconic(hGlobalWnd);
    const DisplayLogic::CursorPlan kPlan = DisplayLogic::CursorPlanFor(
        bShown, RedRenderer::GetDisplayMode(), bActive, HwCursor::Software(), g_bNoRender);

    const DWORD dwWant = kPlan.bExclusive ? (DWORD)(DISCL_EXCLUSIVE | DISCL_FOREGROUND)
                                          : (DWORD)(DISCL_NONEXCLUSIVE | DISCL_FOREGROUND);
    if (dwWant != sdwCoopFlags)
    {
        sdwCoopFlags = dwWant;
        if (kMouse.Exists())
        {
            kMouse.Remove();
            kMouse.Insert();
        }
    }

    if (kPlan.bHideDrawn && sbAttached)
    {
        FLRenderer::mCursorImage.Enable(false);
    }

    if (kPlan.bHcursor && sbHaveSrc)
    {
        unsigned int uiW = 0;
        unsigned int uiH = 0;
        WantedSize(uiW, uiH);
        if (uiW != suiBuiltW || uiH != suiBuiltH)
        {
            SetBuiltCursor(uiW, uiH);
        }
    }

    const DisplayLogic::CursorPlan kPrev = sPlan;
    sPlan = kPlan;
    if (kPlan.bHcursor && !kPrev.bHcursor && kPrev.bExclusive)
    {
        kMouse.SetCursorPos(kMouse.m_X, kMouse.m_Y);
    }
    if (kPlan.bHcursor && !kPrev.bHcursor)
    {
        POINT kPt;
        if (GetCursorPos(&kPt) && WindowFromPoint(kPt) == hGlobalWnd)
        {
            ::SetCursor(HwCursor::Current());
        }
    }
    if (!kPlan.bHcursor && kPrev.bHcursor)
    {
        ::SetCursor(0);
    }

    bool bClip = kPlan.bClip && DisplayLogic::OwnsSystemCursor(gAppActive, hGlobalWnd != 0,
                                                               hGlobalWnd != 0 && GetForegroundWindow() == hGlobalWnd);
#ifdef OPENSWBF2_TEST
    if (bClip && pcCrash::HandsOffRequested())
    {
        static bool sbClipLogged;
        if (!sbClipLogged)
        {
            sbClipLogged = true;
            LOG(LogCore, Error, "cursor clip refused under -handsoff: the window owns the system cursor");
        }
        bClip = false;
    }
#endif
    if (bClip != sbClipWanted)
    {
        sbClipWanted = bClip;
        if (suiFrames)
        {
            LOG(LogCore, Inform, "cursor clip %s%s", bClip ? "on" : "off",
                bClip && gUiDumpDir[0] ? " (uidump: not applied)" : "");
        }
    }
    if (bClip && !gUiDumpDir[0])
    {
        RECT kClient;
        GetClientRect(hGlobalWnd, &kClient);
        POINT kTl = { kClient.left, kClient.top };
        POINT kBr = { kClient.right, kClient.bottom };
        ClientToScreen(hGlobalWnd, &kTl);
        ClientToScreen(hGlobalWnd, &kBr);
        RECT kRc = { kTl.x, kTl.y, kBr.x, kBr.y };
        RECT kCur;
        if (!GetClipCursor(&kCur) || !EqualRect(&kCur, &kRc))
        {
            ClipCursor(&kRc);
            sClipRect = kRc;
            sbClipped = true;
        }
    }
    else
    {
        HwCursor::ReleaseClip();
    }
}

static const RedHotSpot* FindHotSpot(RedInterfaceElement* pElement)
{
    if (!pElement->IsEnabled())
    {
        return 0;
    }
    const RedHotSpot* pSpot = pElement->m_pHotSpot;
    if (pSpot && pSpot->m_fRight > pSpot->m_fLeft && pSpot->m_fBottom > pSpot->m_fTop &&
        pSpot->m_mWorld[2][2] != 0.0f)
    {
        return pSpot;
    }
    if (!pElement->IsGroup())
    {
        return 0;
    }
    RedGroupElement* pGroup = static_cast<RedGroupElement*>(pElement);
    for (PblList<RedInterfaceElement>::Itor it = pGroup->m_children.Begin();
         it != pGroup->m_children.End(); ++it)
    {
        const RedHotSpot* pFound = FindHotSpot(it);
        if (pFound)
        {
            return pFound;
        }
    }
    return 0;
}

static void ProjectHotSpotPoint(const RedHotSpot& kSpot, float fLocalX, float fLocalY, int& riX,
                                int& riY)
{
    const float fZ = kSpot.m_mWorld[0][2] * fLocalX + kSpot.m_mWorld[1][2] * fLocalY +
                     kSpot.m_mWorld[2][2];
    if (fZ == 0.0f)
    {
        riX = 0;
        riY = 0;
        return;
    }
    const float fNX = -(kSpot.m_mWorld[0][0] * fLocalX + kSpot.m_mWorld[1][0] * fLocalY +
                        kSpot.m_mWorld[2][0]) / fZ;
    const float fNY = -(kSpot.m_mWorld[0][1] * fLocalX + kSpot.m_mWorld[1][1] * fLocalY +
                        kSpot.m_mWorld[2][1]) / fZ;
    riX = (int)floorf((fNX + 1.0f) * (float)RedInterfaceScreen::GetScreenWidth() * 0.5f + 0.5f);
    riY = (int)floorf((1.0f - fNY) * (float)RedInterfaceScreen::GetScreenHeight() * 0.5f + 0.5f);
}

static void LogCursorMap()
{
    if (g_bNoRender || !hGlobalWnd || !RedLog::Enabled(RedLog::LogRender, RedLog::Verbose))
    {
        return;
    }
    const RedHotSpot* pSpot = 0;
    for (PblList<RedScreenGroupElement>::Itor it = RedInterfaceScreen::s_screenFull.m_children.Begin();
         it != RedInterfaceScreen::s_screenFull.m_children.End() && !pSpot; ++it)
    {
        RedScreenGroupElement* pGroup = it;
        pSpot = FindHotSpot(pGroup);
    }
    if (!pSpot)
    {
        return;
    }
    RECT kRc;
    if (!GetClientRect(hGlobalWnd, &kRc))
    {
        return;
    }
    const unsigned int uiBbW = RedInterfaceScreen::GetScreenWidth();
    const unsigned int uiBbH = RedInterfaceScreen::GetScreenHeight();
    const unsigned int uiCw = (unsigned int)kRc.right;
    const unsigned int uiCh = (unsigned int)kRc.bottom;
    static unsigned int suiLogBbW;
    static unsigned int suiLogBbH;
    static unsigned int suiLogCw;
    static unsigned int suiLogCh;
    static const RedHotSpot* spLogSpot;
    static bool sbLogPresented;
    const bool bPresented = RedRenderer::pcShellPresented();
    if (uiBbW == suiLogBbW && uiBbH == suiLogBbH && uiCw == suiLogCw && uiCh == suiLogCh &&
        pSpot == spLogSpot && bPresented == sbLogPresented)
    {
        return;
    }
    sbLogPresented = bPresented;
    suiLogBbW = uiBbW;
    suiLogBbH = uiBbH;
    suiLogCw = uiCw;
    suiLogCh = uiCh;
    spLogSpot = pSpot;

    int aiB[4];
    ProjectHotSpotPoint(*pSpot, pSpot->m_fLeft, pSpot->m_fTop, aiB[0], aiB[1]);
    ProjectHotSpotPoint(*pSpot, pSpot->m_fRight, pSpot->m_fBottom, aiB[2], aiB[3]);
    int aiW[4];
    int aiR[4];
    for (int i = 0; i < 4; i += 2)
    {
        BackBufferToClient(aiB[i], aiB[i + 1], uiBbW, uiBbH, uiCw, uiCh, aiW[i], aiW[i + 1]);
        ClientToBackBuffer(aiW[i], aiW[i + 1], uiCw, uiCh, uiBbW, uiBbH, aiR[i], aiR[i + 1]);
    }
    DisplayLogic::PresentRect kRect = { 0, 0, uiCw, uiCh };
    if (bPresented)
    {
        kRect = DisplayLogic::ShellPresentRect(uiBbW, uiBbH, uiCw, uiCh);
    }
    LOG(LogRender, Verbose,
        "Cursor map backbuffer=%ux%u client=%ux%u button=%d,%d-%d,%d window=%d,%d-%d,%d "
        "back=%d,%d-%d,%d present=%u,%u-%u,%u",
        uiBbW, uiBbH, uiCw, uiCh, aiB[0], aiB[1], aiB[2], aiB[3], aiW[0], aiW[1], aiW[2], aiW[3],
        aiR[0], aiR[1], aiR[2], aiR[3], kRect.uiLeft, kRect.uiTop, kRect.uiLeft + kRect.uiWidth,
        kRect.uiTop + kRect.uiHeight);
}

// FUNCTION: SWBF2 0x006da560
void RedMouse::Update(float fDeltaTime)
{
    ReconcileCursor(*this);
    LogCursorMap();

    if (!pc_device)
    {
        return;
    }

    HRESULT hr = pc_device->Poll();
    if (hr == DIERR_INPUTLOST || hr == DIERR_NOTACQUIRED)
    {
        Remove();
        Insert();
        if (FAILED(pc_device->Poll()))
        {
            return;
        }
    }

    if (FAILED(pc_device->GetDeviceState(sizeof(DIMOUSESTATE2), &pc_state)))
    {
        return;
    }

    m_dX = pc_state.lX;
    m_dY = pc_state.lY;
    m_dZ = pc_state.lZ;
    if (abs(m_dX) >= 3 || abs(m_dY) >= 3)
    {
        pCursorImage = 0;
    }

    bool bBlockNew = false;
    if (sPlan.bHcursor && hGlobalWnd && !gUiDumpDir[0])
    {
        POINT kScreen = { 0, 0 };
        RECT kRc = { 0, 0, 0, 0 };
        if (GetCursorPos(&kScreen) && GetClientRect(hGlobalWnd, &kRc))
        {
            POINT kClientPt = kScreen;
            ScreenToClient(hGlobalWnd, &kClientPt);
            const bool bInside = kClientPt.x >= 0 && kClientPt.x < kRc.right && kClientPt.y >= 0
                                 && kClientPt.y < kRc.bottom
                                 && WindowFromPoint(kScreen) == hGlobalWnd;
            bBlockNew = RedRenderer::GetDisplayMode() != DisplayLogic::kModeFullscreen && !bInside;
            ClientToBackBuffer(kClientPt.x, kClientPt.y, (unsigned int)kRc.right,
                               (unsigned int)kRc.bottom, RedInterfaceScreen::GetScreenWidth(),
                               RedInterfaceScreen::GetScreenHeight(), m_X, m_Y);
        }
        else
        {
            bBlockNew = RedRenderer::GetDisplayMode() != DisplayLogic::kModeFullscreen;
        }
    }
    else
    {
        m_X += m_dX;
        m_Y += m_dY;
    }
    if (bBlockNew)
    {
        m_dZ = 0;
    }
    m_Z += m_dZ;

    m_X = Clamp(m_X, 0, (int)RedInterfaceScreen::GetScreenWidth());
    m_Y = Clamp(m_Y, 0, (int)RedInterfaceScreen::GetScreenHeight());
    FLRenderer::SetCursorPos((float)m_X, (float)m_Y);

    const unsigned int uiPrevDown = m_uiDownButtons;
    unsigned int uiRaw = 0;
    for (int i = 0; i < 8; i++)
    {
        if (pc_state.rgbButtons[i] & 0x80)
        {
            uiRaw |= 1 << i;
        }
    }
    m_uiDownButtons = DisplayLogic::CursorButtonLatch(uiRaw, suiRawPrevDown, bBlockNew, suiLatched);
    suiRawPrevDown = uiRaw;
    m_uiPressedButtons = m_uiDownButtons & (m_uiDownButtons ^ uiPrevDown);
    m_uiReleasedButtons = uiPrevDown & (m_uiDownButtons ^ uiPrevDown);
}
