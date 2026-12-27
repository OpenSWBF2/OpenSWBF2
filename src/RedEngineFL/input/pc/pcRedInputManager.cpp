#include "pcRedInputManager.h"

#include <string.h>

#include "PebbleFL/Common/PblJournal.h"
#include "PebbleFL/Common/PblMath.h"
#include "PebbleFL/Common/PblValues.h"
#include "Battlefront2/Source/NetSetup.h"
#include "lglcd/lgLcd.h"
#include "Battlefront2/Source/pcCrash.h"

// GLOBAL: SWBF2 0x007873e4
// IID_IDirectInput8A

extern HINSTANCE hGlobalInstance;
extern char gUiDumpDir[260];

// FUNCTION: SWBF2 0x006dbc00
ULONG FakeDirectInput::AddRef()
{
    ++refCount;
    return 0;
}

// FUNCTION: SWBF2 0x006dbc10
ULONG FakeInputDevice::AddRef()
{
    ++refCount;
    return 0;
}

// FUNCTION: SWBF2 0x006dc0e0
ULONG FakeDirectInput::Release()
{
    if (--refCount <= 0)
    {
        delete this;
    }
    return 0;
}

// FUNCTION: SWBF2 0x006dc100
ULONG FakeInputDevice::Release()
{
    if (--refCount <= 0)
    {
        delete this;
    }
    return 0;
}

// FUNCTION: SWBF2 0x006dbce0
HRESULT FakeDirectInput::CreateDevice(REFGUID, LPDIRECTINPUTDEVICE8A* lplpDirectInputDevice, LPUNKNOWN)
{
    *lplpDirectInputDevice = new FakeInputDevice;
    return DI_OK;
}

// FUNCTION: SWBF2 0x006dc0c0
HRESULT FakeDirectInput::QueryInterface(REFIID, LPVOID*) { return DI_OK; }
// FUNCTION: SWBF2 0x006dbd60
HRESULT FakeDirectInput::EnumDevices(DWORD, LPDIENUMDEVICESCALLBACKA, LPVOID, DWORD) { return DI_OK; }
// FUNCTION: SWBF2 0x006dbe10
HRESULT FakeDirectInput::GetDeviceStatus(REFGUID) { return DI_OK; }
// FUNCTION: SWBF2 0x006dc120
HRESULT FakeDirectInput::RunControlPanel(HWND, DWORD) { return DI_OK; }
// FUNCTION: SWBF2 0x006dc090
HRESULT FakeDirectInput::Initialize(HINSTANCE, DWORD) { return DI_OK; }
// FUNCTION: SWBF2 0x006dbdc0
HRESULT FakeDirectInput::FindDevice(REFGUID, LPCSTR, LPGUID) { return DI_OK; }
// FUNCTION: SWBF2 0x006dbd70
HRESULT FakeDirectInput::EnumDevicesBySemantics(LPCSTR, LPDIACTIONFORMATA, LPDIENUMDEVICESBYSEMANTICSCBA, LPVOID, DWORD) { return DI_OK; }
// FUNCTION: SWBF2 0x006dbcd0
HRESULT FakeDirectInput::ConfigureDevices(LPDICONFIGUREDEVICESCALLBACK, LPDICONFIGUREDEVICESPARAMSA, DWORD, LPVOID) { return DI_OK; }

// FUNCTION: SWBF2 0x006dc0d0
HRESULT FakeInputDevice::QueryInterface(REFIID, LPVOID*) { return DI_OK; }
// FUNCTION: SWBF2 0x006dbdd0
HRESULT FakeInputDevice::GetCapabilities(LPDIDEVCAPS) { return DI_OK; }
// FUNCTION: SWBF2 0x006dbda0
HRESULT FakeInputDevice::EnumObjects(LPDIENUMDEVICEOBJECTSCALLBACKA, LPVOID, DWORD) { return DI_OK; }
// FUNCTION: SWBF2 0x006dbf30
HRESULT FakeInputDevice::GetProperty(REFGUID rguidProp, LPDIPROPHEADER pdiph)
{
    if (&rguidProp == &DIPROP_KEYNAME && pdiph && pdiph->dwSize == sizeof(DIPROPSTRING) &&
        pdiph->dwHow == DIPH_BYOFFSET)
    {
        DIPROPSTRING* pString = (DIPROPSTRING*)pdiph;
        const DWORD dwKey = pdiph->dwObj;
        const LONG lScan = (LONG)(((dwKey & 0x7F) << 16) | ((dwKey & 0x80) ? (1 << 24) : 0));
        if (dwKey > 0xFF || GetKeyNameTextW(lScan, pString->wsz, MAX_PATH) <= 0)
        {
            pString->wsz[0] = 0;
            return DIERR_OBJECTNOTFOUND;
        }
    }
    return DI_OK;
}
// FUNCTION: SWBF2 0x006dc1a0
HRESULT FakeInputDevice::SetProperty(REFGUID, LPCDIPROPHEADER) { return DI_OK; }
// FUNCTION: SWBF2 0x006dbbf0
HRESULT FakeInputDevice::Acquire() { return DI_OK; }
// FUNCTION: SWBF2 0x006dc1b0
HRESULT FakeInputDevice::Unacquire() { return DI_OK; }
static unsigned char saucSyntheticKeys[256];
static DIMOUSESTATE2 skSyntheticMouse;

// FUNCTION: SWBF2 0x006dbe00
HRESULT FakeInputDevice::GetDeviceState(DWORD cbData, LPVOID lpvData)
{
    if (cbData == sizeof(saucSyntheticKeys))
    {
        memcpy(lpvData, saucSyntheticKeys, sizeof(saucSyntheticKeys));
    }
    else if (cbData == sizeof(skSyntheticMouse))
    {
        memcpy(lpvData, &skSyntheticMouse, sizeof(skSyntheticMouse));
        skSyntheticMouse.lX = 0;
        skSyntheticMouse.lY = 0;
        skSyntheticMouse.lZ = 0;
    }
    return DI_OK;
}
// FUNCTION: SWBF2 0x006dbde0
HRESULT FakeInputDevice::GetDeviceData(DWORD, LPDIDEVICEOBJECTDATA, LPDWORD, DWORD) { return DI_OK; }
// FUNCTION: SWBF2 0x006dc180
HRESULT FakeInputDevice::SetDataFormat(LPCDIDATAFORMAT) { return DI_OK; }
// FUNCTION: SWBF2 0x006dc190
HRESULT FakeInputDevice::SetEventNotification(HANDLE) { return DI_OK; }
// FUNCTION: SWBF2 0x006dc170
HRESULT FakeInputDevice::SetCooperativeLevel(HWND, DWORD) { return DI_OK; }
// FUNCTION: SWBF2 0x006dbf20
HRESULT FakeInputDevice::GetObjectInfo(LPDIDEVICEOBJECTINSTANCEA, DWORD, DWORD) { return DI_OK; }
// FUNCTION: SWBF2 0x006dbdf0
HRESULT FakeInputDevice::GetDeviceInfo(LPDIDEVICEINSTANCEA) { return DI_OK; }
// FUNCTION: SWBF2 0x006dc130
HRESULT FakeInputDevice::RunControlPanel(HWND, DWORD) { return DI_OK; }
// FUNCTION: SWBF2 0x006dc0a0
HRESULT FakeInputDevice::Initialize(HINSTANCE, DWORD, REFGUID) { return DI_OK; }
// FUNCTION: SWBF2 0x006dbd20
HRESULT FakeInputDevice::CreateEffect(REFGUID, LPCDIEFFECT, LPDIRECTINPUTEFFECT*, LPUNKNOWN) { return DI_OK; }
// FUNCTION: SWBF2 0x006dbd80
HRESULT FakeInputDevice::EnumEffects(LPDIENUMEFFECTSCALLBACKA, LPVOID, DWORD) { return DI_OK; }
// FUNCTION: SWBF2 0x006dbe20
HRESULT FakeInputDevice::GetEffectInfo(LPDIEFFECTINFOA, REFGUID) { return DI_OK; }
// FUNCTION: SWBF2 0x006dbe30
HRESULT FakeInputDevice::GetForceFeedbackState(LPDWORD) { return DI_OK; }
// FUNCTION: SWBF2 0x006dc150
HRESULT FakeInputDevice::SendForceFeedbackCommand(DWORD) { return DI_OK; }
// FUNCTION: SWBF2 0x006dbd50
HRESULT FakeInputDevice::EnumCreatedEffectObjects(LPDIENUMCREATEDEFFECTOBJECTSCALLBACK, LPVOID, DWORD) { return DI_OK; }
// FUNCTION: SWBF2 0x006dbdb0
HRESULT FakeInputDevice::Escape(LPDIEFFESCAPE) { return DI_OK; }
// FUNCTION: SWBF2 0x006dc0b0
HRESULT FakeInputDevice::Poll() { return DI_OK; }
// FUNCTION: SWBF2 0x006dc140
HRESULT FakeInputDevice::SendDeviceData(DWORD, LPCDIDEVICEOBJECTDATA, LPDWORD, DWORD) { return DI_OK; }
// FUNCTION: SWBF2 0x006dbd90
HRESULT FakeInputDevice::EnumEffectsInFile(LPCSTR, LPDIENUMEFFECTSINFILECALLBACK, LPVOID, DWORD) { return DI_OK; }
// FUNCTION: SWBF2 0x006dc240
HRESULT FakeInputDevice::WriteEffectToFile(LPCSTR, DWORD, LPDIFILEEFFECT, DWORD) { return DI_OK; }
// FUNCTION: SWBF2 0x006dbc20
HRESULT FakeInputDevice::BuildActionMap(LPDIACTIONFORMATA, LPCSTR, DWORD) { return DI_OK; }
// FUNCTION: SWBF2 0x006dc160
HRESULT FakeInputDevice::SetActionMap(LPDIACTIONFORMATA, LPCSTR, DWORD) { return DI_OK; }
// FUNCTION: SWBF2 0x006dbe40
HRESULT FakeInputDevice::GetImageInfo(LPDIDEVICEIMAGEINFOHEADERA) { return DI_OK; }

// FUNCTION: SWBF2 0x006dbd30
static IDirectInput8A* CreateFakeInput()
{
    return new FakeDirectInput;
}

namespace RedInputManager
{

// GLOBAL: SWBF2 0x0099cd01
bool isReadingJournal;
IDirectInput8A* m_pDI;
unsigned int m_numJoysticks;
// SYNTHETIC: SWBF2 0x004085a0
// RedInputManager::`dynamic initializer for 'm_joysticks''
// SYNTHETIC: SWBF2 0x007699b0
// RedInputManager::`dynamic atexit destructor for 'm_joysticks''

// GLOBAL: SWBF2 0x0099d188
// m_joysticks
RedJoystick m_joysticks[10];
// SYNTHETIC: SWBF2 0x00408630
// RedInputManager::`dynamic initializer for 'm_mouses''
// SYNTHETIC: SWBF2 0x00769a10
// RedInputManager::`dynamic atexit destructor for 'm_mouses''

// GLOBAL: SWBF2 0x0099d138
// m_mouses
RedMouse m_mouses[1];
// SYNTHETIC: SWBF2 0x004085d0
// RedInputManager::`dynamic initializer for 'm_keyboards''
// SYNTHETIC: SWBF2 0x007699d0
// RedInputManager::`dynamic atexit destructor for 'm_keyboards''

// GLOBAL: SWBF2 0x0099cd18
// m_keyboards
RedKeyboard m_keyboards[1];

// FUNCTION: SWBF2 0x006dbec0
RedMouse* GetMouse(unsigned char ucPort)
{
    return &m_mouses[ucPort];
}

static bool RealInputAllowed()
{
    if (gUiDumpDir[0])
    {
        return false;
    }
#ifdef OPENSWBF2_TEST
    return !pcCrash::HandsOffRequested();
#else
    return true;
#endif
}

// FUNCTION: SWBF2 0x006dbf50
void Init()
{
    PblValues::Record('i', PVT_FULL);

    isReadingJournal = (PblJournal::Get(PJT_FULL)->mMode == PJM_READING);

    if (!g_bNoRender)
    {
        if (!isReadingJournal && RealInputAllowed())
        {
            DirectInput8Create(hGlobalInstance, DIRECTINPUT_VERSION, IID_IDirectInput8A,
                               (void**)&m_pDI, 0);
        }
    }
    else
    {
        m_pDI = 0;
    }

    if (!m_pDI)
    {
        m_pDI = CreateFakeInput();
    }

    for (unsigned char ucPort = 0; ucPort < 10; ++ucPort)
    {
        m_joysticks[ucPort].Init(ucPort);
    }

    if (!gDisableLCD)
    {
        gLCDPanels[0].ConnectLCDPanel(0);
        gLCDPanels[0].OpenLCDPanel();
    }

    RedKeyboard::StaticInit();
    m_keyboards[0].Init(0);
    m_keyboards[0].Insert();
    m_mouses[0].Init(0);
    m_mouses[0].Insert();

    m_numJoysticks = 0;
    if (!isReadingJournal)
    {
        m_pDI->EnumDevices(DI8DEVCLASS_GAMECTRL, pcEnumJoystickDevice, 0,
                           DIEDFL_ATTACHEDONLY);

        bool done = true;
        PblJournal::Record(done, PJT_FULL);
    }
    else
    {
        while (true)
        {
            bool done;
            PblJournal::Record(done, PJT_FULL);
            if (done)
            {
                break;
            }

            if (m_joysticks[m_numJoysticks].pcCreateDevice(0))
            {
                ++m_numJoysticks;
            }
        }
    }
}

// FUNCTION: SWBF2 0x006dc290
IDirectInput8A* pcGetDIInterface()
{
    return m_pDI;
}

// FUNCTION: SWBF2 0x006dc250
BOOL CALLBACK pcEnumJoystickDevice(DIDEVICEINSTANCEA const* pInstance, void*  )
{

    if (m_joysticks[m_numJoysticks].pcCreateDevice(pInstance))
    {
        ++m_numJoysticks;
    }

    return m_numJoysticks < 10 ? DIENUM_CONTINUE : DIENUM_STOP;
}

// FUNCTION: SWBF2 0x006dbee0
unsigned int GetNumJoystickPorts()
{
    return m_numJoysticks;
}

// FUNCTION: SWBF2 0x006dbe50
RedJoystick* GetJoystick(unsigned char ucPort)
{
    return &m_joysticks[ucPort];
}

// FUNCTION: SWBF2 0x006dbe70
RedKeyboard* GetKeyboard(unsigned char ucPort)
{
    return &m_keyboards[ucPort];
}

// FUNCTION: SWBF2 0x006dbe90
RedLogitechLCD* GetLCDPanel(unsigned char ucPort)
{
    if (gDisableLCD)
    {
        return 0;
    }

    return &gLCDPanels[ucPort];
}

// FUNCTION: SWBF2 0x006dbc30
void Cleanup()
{
    for (int iPort = 0; iPort < 10; ++iPort)
    {
        m_joysticks[iPort].Remove();
        m_joysticks[iPort].Cleanup();
    }

    m_keyboards[0].Remove();
    m_keyboards[0].Cleanup();
    m_mouses[0].Remove();
    m_mouses[0].Cleanup();

    if (!gDisableLCD)
    {
        gLCDPanels[0].CloseLCDPanel();
        gLCDPanels[0].DisconnectLCDPanel();
    }

    m_numJoysticks = 0;
    if (m_pDI)
    {
        if (!isReadingJournal)
        {
            m_pDI->Release();
        }
        m_pDI = 0;
    }
}

// FUNCTION: SWBF2 0x006dbef0
unsigned int GetNumKeybaordPorts()
{
    return 1;
}

// FUNCTION: SWBF2 0x006dbf00
unsigned int GetNumLCDPorts()
{
    return 1;
}

// FUNCTION: SWBF2 0x006dbf10
unsigned int GetNumMousePorts()
{
    return 1;
}

}

// GLOBAL: SWBF2 0x0099cd00

bool gDisableLCD;

void RedInputManager::SetSyntheticKey(unsigned char ucKey, bool bDown)
{
    saucSyntheticKeys[ucKey] = bDown ? 0x80 : 0;
}

void RedInputManager::SetSyntheticButton(unsigned int uiButton, bool bDown)
{
    if (uiButton < sizeof(skSyntheticMouse.rgbButtons))
    {
        skSyntheticMouse.rgbButtons[uiButton] = bDown ? 0x80 : 0;
    }
}

void RedInputManager::AddSyntheticWheel(int iDelta)
{
    skSyntheticMouse.lZ += iDelta;
}

void RedInputManager::ClearSynthetic()
{
    memset(saucSyntheticKeys, 0, sizeof(saucSyntheticKeys));
    memset(&skSyntheticMouse, 0, sizeof(skSyntheticMouse));
}

// FUNCTION: SWBF2 0x006dc1c0
void RedInputManager::Update(float fDeltaTime)
{
    for (int i = 0; i < 10; i++)
    {
        m_joysticks[i].Update(fDeltaTime);
    }
    m_keyboards[0].Update(fDeltaTime);
    m_mouses[0].Update(fDeltaTime);
    if (!gDisableLCD)
    {
        gLCDPanels[0].UpdateLCDPanel(fDeltaTime);
    }
}

// LIBRARY: SWBF2 0x00754920
// DirectInput8Create





// GLOBAL: SWBF2 0x99cd08
// RedInputManager::m_numJoysticks

// GLOBAL: SWBF2 0x99cd04
// RedInputManager::m_pDI

