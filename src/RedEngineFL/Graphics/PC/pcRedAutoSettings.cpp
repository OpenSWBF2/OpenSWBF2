#pragma init_seg(lib)

#include <windows.h>
#include <mmsystem.h>

#include <ctype.h>
#include <intrin.h>
#include <stdio.h>
#include <string.h>

#include "pcRedAutoSettings.h"
#include "pcRedBackendD3D9.h"
#include "pcRedDeviceEnumerator.h"
#include "pcRedRenderer.h"
#include "pcRenderTier.h"
#include "PebbleFL/Common/PblCrtHeap.h"
#include "PebbleFL/Common/PblFile.h"
#include "PebbleFL/Common/PblMath.h"

#include "RedEngineFL/Memory/engineAlloc.h"
#include <stdlib.h>
#include "PebbleFL/Common/PblHashTable.h"
#include "RedEngineFL/Util/RedLog.h"
#include "Battlefront2/Source/pcCrash.h"

extern HWND hGlobalWnd;
extern bool g_bNoRender;

namespace RedAutoSettings
{

// GLOBAL: SWBF2 0x007e1050
// _RenderSettings
RenderOptionsT _RenderSettings;

// GLOBAL: SWBF2 0x007e1098

RenderOptionsT sCustomRenderPresets[3];

// GLOBAL: SWBF2 0x009aba49
bool _bAthlon;
// GLOBAL: SWBF2 0x009aba50
int _ProcessorSpeed;
// GLOBAL: SWBF2 0x009aba54
unsigned int _NonMaskableCount;
// GLOBAL: SWBF2 0x009aba58
char* _NonMaskableStr[8];
// GLOBAL: SWBF2 0x009aba78

int sHardwareGeneration;
// GLOBAL: SWBF2 0x009abaa3
bool optionsFounds_;
// GLOBAL: SWBF2 0x009abaac

int sLastTextureFourCC;

// FUNCTION: SWBF2 0x006ea1b0
RenderOptionsT const& GetRenderOptions()
{
    return _RenderSettings;
}

// FUNCTION: SWBF2 0x006e9bd0
bool DeviceOptionsFound()
{
    return optionsFounds_;
}

// FUNCTION: SWBF2 0x006ea290
int GetEffectiveProcessorSpeed()
{
    if (_bAthlon)
    {
        return (int)(_ProcessorSpeed * 1.3f);
    }
    return _ProcessorSpeed;
}

// FUNCTION: SWBF2 0x006ea2c0
void GetIdealResolution(int& iWidth, int& iHeight)
{
    iWidth = _RenderSettings.defaultWidth;
    iHeight = _RenderSettings.defaultHeight;
}

// FUNCTION: SWBF2 0x006ea2e0
RenderOptionsT* GetCustomPreset(int iPreset)
{
    return &sCustomRenderPresets[iPreset];
}

// FUNCTION: SWBF2 0x006ea300
void GetCustomPresetResolution(int iPreset, int& iWidth, int& iHeight)
{
    iWidth = sCustomRenderPresets[iPreset].defaultWidth;
    iHeight = sCustomRenderPresets[iPreset].defaultHeight;
}

// FUNCTION: SWBF2 0x006ea420
int GetProcessorSpeed()
{
    return _ProcessorSpeed;
}

// FUNCTION: SWBF2 0x006ea430
bool IsAthlonProcessor()
{
    return _bAthlon;
}

}

// FUNCTION: SWBF2 0x006ec700
int axtoi(char const* pszHex, int iMaxDigits)
{
    int digit[9];
    int n = 0;
    int iValue = 0;

    for (; n < iMaxDigits; ++n)
    {
        if (pszHex[n] == '\0')
        {
            break;
        }

        if (pszHex[n] > 0x29 && pszHex[n] < 0x40)
        {
            digit[n] = pszHex[n] & 0x0f;
        }
        else if (pszHex[n] >= 'a' && pszHex[n] <= 'f')
        {
            digit[n] = (pszHex[n] & 0x0f) + 9;
        }
        else if (pszHex[n] >= 'A' && pszHex[n] <= 'F')
        {
            digit[n] = (pszHex[n] & 0x0f) + 9;
        }
        else if (pszHex[n] == 'x' && pszHex[n - 1] == '0')
        {
            n = -1;
        }
        else
        {
            break;
        }
    }

    int iCount = n;
    int m = n - 1;

    for (n = 0; n < iCount; ++n)
    {
        iValue |= digit[n] << (m << 2);
        --m;
    }

    return iValue;
}

// GLOBAL: SWBF2 0x007e1170
PblList<VidConfig> VidConfig::sConfigs;

// FUNCTION: SWBF2 0x006e9a80
inline VidConfig::VidConfig(unsigned long ulVendorId, unsigned long ulDeviceId, unsigned long ulHint)
{
    mVendorId = ulVendorId;
    mDeviceId = ulDeviceId;
    mHint = ulHint;

    sConfigs.AddLast(&mNode, this);
}

// FUNCTION: SWBF2 0x006e9b00
inline void VidConfig::AddVidMode(int iWidth, int iHeight, D3DMULTISAMPLE_TYPE eMultiSampleType,
                           unsigned long ulMultiSampleQuality, bool bSupported)
{
    VidMode* pVidMode = new VidMode;

    pVidMode->Width = iWidth;
    pVidMode->Height = iHeight;
    pVidMode->MultiSampleType = eMultiSampleType;
    pVidMode->MultiSampleQuality = ulMultiSampleQuality;
    pVidMode->bSupported = bSupported;

    VidModeList.AddLast(&pVidMode->mNode, pVidMode);
}

namespace RedAutoSettings
{

#ifdef OPENSWBF2_TEST
long sCpuRegResult = -1;
long sCpuNameRegResult = -1;
char const* sDeviceDefPath = "Data\\_LVL_PC\\device.def";
#endif

static char const* DeviceDefPath()
{
#ifdef OPENSWBF2_TEST
    return sDeviceDefPath;
#else
    return "Data\\_LVL_PC\\device.def";
#endif
}

// FUNCTION: SWBF2 0x006e9b80
void _SetGeneration(RenderOptionsT* pOptions)
{
    switch (pOptions->mGraphicsTier)
    {
    case 0:
        pOptions->specularQuality = QUALITY2_OFF;
        pOptions->terrainQuality = QUALITY_LOW;
        pOptions->bumpMapping = false;
        break;

    case 1:
        pOptions->specularQuality = QUALITY2_HIGH;
        pOptions->terrainQuality = QUALITY_MEDIUM;
        pOptions->bumpMapping = false;
        break;

    case 2:
        pOptions->bumpMapping = true;
        pOptions->specularQuality = QUALITY2_HIGH;
        pOptions->terrainQuality = QUALITY_HIGH;
        break;
    }
}

// FUNCTION: SWBF2 0x006e9be0
void DoAutoDetection()
{
    RedGpuCaps caps = RedRenderer::pcGetDeviceCaps();

    if (caps.VertexShaderVersion >= D3DVS_VERSION(3, 0)
        && caps.PixelShaderVersion >= D3DPS_VERSION(3, 0)
        && caps.MaxVertexShaderConst >= 0x60)
    {
        sHardwareGeneration = 4;
    }
    else if (caps.VertexShaderVersion >= D3DVS_VERSION(2, 0)
             && caps.PixelShaderVersion >= D3DPS_VERSION(2, 0)
             && caps.MaxVertexShaderConst >= 0x60)
    {
        sHardwareGeneration = 3;
    }
    else if (caps.VertexShaderVersion >= D3DVS_VERSION(1, 1)
             && caps.PixelShaderVersion >= D3DPS_VERSION(1, 1)
             && caps.MaxVertexShaderConst >= 0x60)
    {
        sHardwareGeneration = 2;
    }
    else
    {
        sHardwareGeneration = 1;
    }

    SetMasterQuality(&_RenderSettings, sHardwareGeneration - 2);

    _NonMaskableCount = 0;

    if ((caps.TextureOpCaps & D3DTEXOPCAPS_BUMPENVMAP) && sHardwareGeneration > 1)
    {
        _RenderSettings.bumpMapping = true;
    }
    else
    {
        _RenderSettings.bumpMapping = false;
    }

    bool bAllCombosHaveDXT = true;
    D3DAdapterInfo* pAdapter = 0;
    D3DAdapterInfo* pOrdinalAdapter = 0;

    D3DADAPTER_IDENTIFIER9 identifier = RedRenderer::pcGetAdaptorIdentifier();

    PblList<D3DAdapterInfo>& adapterList = pcRedDeviceEnumerator::GetDeviceList();
    D3DAdapterInfo* pEndAdapter = adapterList._head._pObject;

    for (PblList<D3DAdapterInfo>::Node* pNode = adapterList.GetFirst();
         pNode->_pObject != pEndAdapter; pNode = pNode->_pNext)
    {
        D3DAdapterInfo* pInfo = pNode->_pObject;

        if (pInfo->AdapterIdentifier.VendorId == identifier.VendorId
            && pInfo->AdapterIdentifier.DeviceId == identifier.DeviceId)
        {
            pAdapter = pInfo;
        }

        if (pInfo->AdapterOrdinal == (int)gAdapter)
        {
            pOrdinalAdapter = pInfo;
        }
    }

    if (pOrdinalAdapter)
    {
        pAdapter = pOrdinalAdapter;
    }

    PblList<D3DDeviceInfo>& deviceList = pAdapter->DeviceInfoList;
    D3DDeviceInfo* pEndDevice = deviceList._head._pObject;

    for (PblList<D3DDeviceInfo>::Node* pDevNode = deviceList.GetFirst();
         pDevNode->_pObject != pEndDevice; pDevNode = pDevNode->_pNext)
    {
        D3DDeviceInfo* pDevice = pDevNode->_pObject;

        if (pDevice->AdapterOrdinal != caps.AdapterOrdinal)
        {
            continue;
        }

        PblList<D3DDeviceCombo>& comboList = pDevice->DeviceComboList;
        D3DDeviceCombo* pEndCombo = comboList._head._pObject;

        for (PblList<D3DDeviceCombo>::Node* pComboNode = comboList.GetFirst();
             pComboNode->_pObject != pEndCombo;
             pComboNode = pComboNode->_pNext)
        {
            D3DDeviceCombo* pCombo = pComboNode->_pObject;
            PblList<D3DFormat>& formatList = pCombo->TextureFormatList;
            D3DFormat* pEndFormat = formatList._head._pObject;
            bool bFound = false;

            for (PblList<D3DFormat>::Node* pFormatNode = formatList.GetFirst();
                 pFormatNode->_pObject != pEndFormat;
                 pFormatNode = pFormatNode->_pNext)
            {
                sLastTextureFourCC = (int)pFormatNode->_pObject->format;

                if (sLastTextureFourCC == (int)MAKEFOURCC('D', 'X', 'T', '1')
                    || sLastTextureFourCC == (int)MAKEFOURCC('D', 'X', 'T', '2')
                    || sLastTextureFourCC == (int)MAKEFOURCC('D', 'X', 'T', '3')
                    || sLastTextureFourCC == (int)MAKEFOURCC('D', 'X', 'T', '4')
                    || sLastTextureFourCC == (int)MAKEFOURCC('D', 'X', 'T', '5'))
                {
                    bFound = true;
                    break;
                }
            }

            if (!bFound)
            {
                bAllCombosHaveDXT = false;
            }
        }
    }

    if (bAllCombosHaveDXT)
    {
        _RenderSettings.textureQuality = TEXTURE_QUALITY_COMPRESSED;
    }

    HKEY hKey;

    _ProcessorSpeed = 800;
    _bAthlon = false;

    const LONG lCpuKey = RegCreateKeyExA(HKEY_LOCAL_MACHINE,
                        "Hardware\\Description\\System\\CentralProcessor\\0",
                        0, 0, REG_OPTION_VOLATILE, KEY_READ, 0, &hKey, 0);
#ifdef OPENSWBF2_TEST
    sCpuRegResult = lCpuKey;
#endif
    if (lCpuKey == ERROR_SUCCESS)
    {
        DWORD dwType;
        DWORD dwSize = 4;

        if (RegQueryValueExA(hKey, "~MHz", 0, &dwType, (BYTE*)&_ProcessorSpeed, &dwSize)
            != ERROR_SUCCESS)
        {
            _ProcessorSpeed = (int)GetCpuSpeed();
        }

        RegCloseKey(hKey);
    }

    float fSpeed = (float)_ProcessorSpeed;

    const LONG lCpuNameKey = RegCreateKeyExA(HKEY_LOCAL_MACHINE,
                        "Hardware\\Description\\System\\CentralProcessor\\0",
                        0, 0, REG_OPTION_VOLATILE, KEY_READ, 0, &hKey, 0);
#ifdef OPENSWBF2_TEST
    sCpuNameRegResult = lCpuNameKey;
#endif
    if (lCpuNameKey == ERROR_SUCCESS)
    {
        char acProcessorName[256];
        DWORD dwType;
        DWORD dwSize = 256;

        if (RegQueryValueExA(hKey, "ProcessorNameString", 0, &dwType,
                             (BYTE*)acProcessorName, &dwSize) == ERROR_SUCCESS)
        {

            if (strstr(acProcessorName, "Athlon"))
            {
                fSpeed *= 1.3f;
                _bAthlon = true;
            }
        }

        RegCloseKey(hKey);
    }

    int iGeneration = sHardwareGeneration;

    int iTier;
    bool bTail;

    if (1500.0f > fSpeed)
    {
        float t = (fSpeed - 800.0f) / 700.0f;
        float u = t * (0.25f - 0.0f);
        float fClamped = u;
        if (0.0f > fClamped)
        {
            fClamped = 0.0f;
        }

        if (_RenderSettings.mFarSceneRangeFactor > fClamped)
        {
            _RenderSettings.mFarSceneRangeFactor = fClamped;
        }

        if (_RenderSettings.shadowQuality == QUALITY2_HIGH)
        {
            _RenderSettings.shadowQuality = QUALITY2_LOW;
        }
        _RenderSettings.bumpMapping = false;
        if (_RenderSettings.waterQuality == QUALITY_HIGH)
        {
            _RenderSettings.waterQuality = QUALITY_MEDIUM;
        }
        if (_RenderSettings.particleQuality == QUALITY_HIGH)
        {
            _RenderSettings.particleQuality = QUALITY_MEDIUM;
        }

        if (iGeneration == 1)
        {
            float v = 0.0f + u;
            if (_RenderSettings.mNearSceneFadeFactor > v)
            {
                _RenderSettings.mNearSceneFadeFactor = v;
            }
            iTier = iGeneration;
            bTail = false;
        }
        else if (iGeneration == 2)
        {
            float v = 0.2f + t * (0.4f - 0.2f);
            if (_RenderSettings.mNearSceneFadeFactor > v)
            {
                _RenderSettings.mNearSceneFadeFactor = v;
            }
            iTier = iGeneration;
            bTail = true;
        }
        else
        {
            float v = 0.25f + u;
            if (_RenderSettings.mNearSceneFadeFactor > v)
            {
                _RenderSettings.mNearSceneFadeFactor = v;
            }
            iTier = (iGeneration > 2) ? 2 : iGeneration;
            bTail = iGeneration > 1;
        }
    }
    else if (2500.0f > fSpeed)
    {
        float t = (fSpeed - 1500.0f) / 1000.0f;
        float v = 0.25f + t * (0.7f - 0.25f);

        if (_RenderSettings.mFarSceneRangeFactor > v)
        {
            _RenderSettings.mFarSceneRangeFactor = v;
        }

        if (iGeneration == 1)
        {
            float w = 0.25f + t * (0.5f - 0.25f);
            if (_RenderSettings.mNearSceneFadeFactor > w)
            {
                _RenderSettings.mNearSceneFadeFactor = w;
            }

            if (_RenderSettings.waterQuality == QUALITY_HIGH)
            {
                _RenderSettings.waterQuality = QUALITY_MEDIUM;
            }
            _RenderSettings.bumpMapping = false;
            if (_RenderSettings.shadowQuality == QUALITY2_HIGH)
            {
                _RenderSettings.shadowQuality = QUALITY2_LOW;
            }

            iTier = iGeneration;
            bTail = false;
        }
        else if (iGeneration == 2)
        {
            float w = 0.4f + t * (0.6f - 0.4f);
            if (_RenderSettings.mNearSceneFadeFactor > w)
            {
                _RenderSettings.mNearSceneFadeFactor = w;
            }

            if (_RenderSettings.shadowQuality == QUALITY2_HIGH)
            {
                _RenderSettings.shadowQuality = QUALITY2_LOW;
            }
            _RenderSettings.bumpMapping = false;
            if (_RenderSettings.waterQuality == QUALITY_HIGH)
            {
                _RenderSettings.waterQuality = QUALITY_MEDIUM;
            }

            iTier = iGeneration;
            bTail = true;
        }
        else
        {
            float w = 0.5f + t * (0.7f - 0.5f);
            if (_RenderSettings.mNearSceneFadeFactor > w)
            {
                _RenderSettings.mNearSceneFadeFactor = w;
            }

            iTier = (iGeneration > 2) ? 2 : iGeneration;
            bTail = iGeneration > 1;
        }
    }
    else
    {

        iTier = (iGeneration > 2) ? 2 : iGeneration;
        bTail = iGeneration > 1;
    }

    _RenderSettings.masterQuality = 3;
    _RenderSettings.mGraphicsTier = iTier;
    _RenderSettings.mEnableHDR = bTail;

    _SetGeneration(&_RenderSettings);

    for (int i = 0; i < 3; ++i)
    {
        SetMasterQuality(&sCustomRenderPresets[i], i);
    }

    _LoadVendorDeviceOverrides();
}

}

// FUNCTION: SWBF2 0x006ea1c0
inline VidConfig* VidConfig::GetConfig(unsigned long ulVendorId, unsigned long ulDeviceId,
                                unsigned long ulHint)
{
    for (PblList<VidConfig>::Itor config(sConfigs); config; ++config)
    {
        if (config->mVendorId == ulVendorId && config->mDeviceId == ulDeviceId
            && config->mHint == ulHint)
        {
            return config;
        }
    }

    return 0;
}

// FUNCTION: SWBF2 0x006ea210
unsigned long GetCpuSpeed()
{
    unsigned int uiStart = 0;
    unsigned int uiEnd = 0;

    int aCpuInfo[4];

    DWORD dwT0 = timeGetTime();
    DWORD dwT1;

    do
    {
        dwT1 = timeGetTime();
    }
    while ((int)(dwT1 - dwT0) <= 1);

    __cpuid(aCpuInfo, 0);
    uiStart = (unsigned int)__rdtsc();

    while ((int)(timeGetTime() - dwT1) <= 1000)
        ;

    __cpuid(aCpuInfo, 0);
    uiEnd = (unsigned int)__rdtsc();

    return (uiEnd - uiStart) / 1000000;
}

inline bool VidConfig::VidModeTested(int iWidth, int iHeight, D3DMULTISAMPLE_TYPE eMultiSampleType,
                                     unsigned long ulMultiSampleQuality)
{
    for (PblList<VidMode>::Itor mode(VidModeList); mode; ++mode)
    {
        if (mode->Width == iWidth && mode->Height == iHeight
            && mode->MultiSampleType == eMultiSampleType
            && mode->MultiSampleQuality == ulMultiSampleQuality)
        {
            return true;
        }
    }

    return false;
}

// FUNCTION: SWBF2 0x006ea790
bool VidConfig::VidModeAvailable(int iWidth, int iHeight, D3DMULTISAMPLE_TYPE eMultiSampleType,
                                 unsigned long ulMultiSampleQuality)
{
    for (PblList<VidMode>::Itor mode(VidModeList); mode; ++mode)
    {
        if (mode->Width == iWidth && mode->Height == iHeight
            && mode->MultiSampleType == eMultiSampleType
            && mode->MultiSampleQuality == ulMultiSampleQuality)
        {
            return mode->bSupported;
        }
    }

    return false;
}

// FUNCTION: SWBF2 0x006ea330
bool VidConfig::GetMaxMultisamplingModeForScreenSize(int iWidth, int iHeight,
                                                     D3DMULTISAMPLE_TYPE& rMultiSampleType,
                                                     unsigned long& rMultiSampleQuality)
{
    bool bFound = false;
    rMultiSampleType = D3DMULTISAMPLE_NONE;
    rMultiSampleQuality = 0;

    for (PblList<VidMode>::Itor mode(VidModeList); mode; ++mode)
    {
        if (mode->Width == iWidth && mode->Height == iHeight && mode->bSupported
            && ((unsigned long)rMultiSampleType < (unsigned long)mode->MultiSampleType
                || (rMultiSampleType == mode->MultiSampleType
                    && rMultiSampleQuality < mode->MultiSampleQuality)))
        {
            rMultiSampleType = mode->MultiSampleType;
            rMultiSampleQuality = mode->MultiSampleQuality;
            bFound = true;
        }
    }

    return bFound;
}

// FUNCTION: SWBF2 0x006ea3b0
bool VidConfig::GetMaxScreenSizeForMultisamplingMode(D3DMULTISAMPLE_TYPE eMultiSampleType,
                                                     unsigned long ulMultiSampleQuality,
                                                     int& rWidth, int& rHeight)
{
    rHeight = 0;
    rWidth = 0;

    for (PblList<VidMode>::Itor mode(VidModeList); mode; ++mode)
    {
        if (mode->MultiSampleType == eMultiSampleType
            && mode->MultiSampleQuality == ulMultiSampleQuality && mode->bSupported
            && (rWidth < mode->Width
                || (rWidth == mode->Width && rHeight < mode->Height)))
        {
            rWidth = mode->Width;
            rHeight = mode->Height;
        }
    }

    return rWidth > 0;
}

// FUNCTION: SWBF2 0x006ea440
inline void VidConfig::LoadConfigFile()
{
    int iLen = 0;
    PblFile file;

    if (file.Open("Data\\_LVL_PC\\vidmode.ini", true, false, true)
        || file.Open("vidmode.ini", true, false, true))
    {
#ifdef OPENSWBF2_TEST
        RedVideoConfig::m_VidModeFileRead = true;
#endif
        VidConfig* pConfig = 0;
        int iSize = file.GetSize();

        if (iSize > 0)
        {
            char* pcLine = new char[iSize + 1];

            while (file.Tell() != iSize)
            {
                char cByte = (char)tolower(file.Read8());

                if (cByte != '\n')
                {
                    if (cByte != '\r')
                    {
                        pcLine[iLen++] = cByte;
                        pcLine[iLen] = '\0';
                    }
                }
                else if (iLen)
                {
                    if (pcLine[0] == '[' && pcLine[iLen - 1] == ']')
                    {
                        char const* pcVendor = strstr(pcLine, "0x") + 2;
                        char const* pcDevice = strstr(pcVendor, "0x") + 2;
                        char const* pcHint = strstr(pcDevice, "0x");

                        const unsigned long vendorId = axtoi(pcVendor, 4);
                        const unsigned long deviceId = axtoi(pcDevice, 4);
                        const unsigned long hint = axtoi(pcHint + 2, 8);
                        pConfig = new VidConfig(vendorId, deviceId, hint);
                    }
                    else
                    {
                        int iWidth;
                        int iHeight;
                        int iMultiSampleType;
                        int iMultiSampleQuality;
                        int iTested;

                        sscanf(pcLine, "%d %d %d %d %d", &iWidth, &iHeight,
                               &iMultiSampleType, &iMultiSampleQuality, &iTested);

                        pConfig->AddVidMode(iWidth, iHeight,
                                            (D3DMULTISAMPLE_TYPE)iMultiSampleType,
                                            iMultiSampleQuality, iTested == 1);
                    }

                    iLen = 0;
                }
            }

            file.Close();
            delete[] pcLine;
        }
    }
}

// FUNCTION: SWBF2 0x006ea620
void VidConfig::SaveConfigFile()
{
    PblFile file;
    char acBuffer[256];

    if (file.OpenCreate("Data\\_LVL_PC\\vidmode.ini", false, true, false)
        || file.OpenCreate("vidmode.ini", false, true, false))
    {
        for (PblList<VidConfig>::Itor config(sConfigs); config; ++config)
        {
            sprintf(acBuffer, "[Vendor 0x%04X Device 0x%04X Hint 0x%08X]\r\n",
                    config->mVendorId, config->mDeviceId, config->mHint);
            file.WriteString(acBuffer);

            for (PblList<VidMode>::Itor mode(config->VidModeList); mode; ++mode)
            {
                sprintf(acBuffer, "%d %d %d %d %d\r\n", mode->Width, mode->Height,
                        mode->MultiSampleType, mode->MultiSampleQuality,
                        mode->bSupported);
                file.WriteString(acBuffer);
            }

            file.WriteString("\r\n");
        }

        file.Close();
    }
}

namespace RedVideoConfig
{

// GLOBAL: SWBF2 0x009aba44
IDirect3D9* m_pD3D;
// GLOBAL: SWBF2 0x009aba48
// m_MultiSampleDriverControlled
bool m_MultiSampleDriverControlled;
// GLOBAL: SWBF2 0x009aba4c
unsigned int m_MemoryHint;
#ifdef OPENSWBF2_TEST
bool m_VidModeFileRead;
#endif

// FUNCTION: SWBF2 0x006ea7f0
void VidMode_ApplyRenderCapOverrides(RenderCapsT& rCaps)
{
    RedRenderCapOverrides::_LoadVendorDeviceRenderCapOverrides();
    RedRenderCapOverrides::_ApplyVendorDeviceRenderCapOverrides(rCaps);
}

// FUNCTION: SWBF2 0x006ea800
bool VidMode_GetMaxMultisamplingModeForScreenSize(int iWidth, int iHeight,
                                                  RedMultiSampleType& rMultiSampleType,
                                                  unsigned long& rMultiSampleQuality)
{
    D3DADAPTER_IDENTIFIER9 identifier = RedRenderer::pcGetAdaptorIdentifier();

    VidConfig* pConfig = VidConfig::GetConfig(identifier.VendorId, identifier.DeviceId,
                                              m_MemoryHint);
    if (!pConfig)
    {
        return true;
    }

    D3DMULTISAMPLE_TYPE eMultiSampleType = (D3DMULTISAMPLE_TYPE)rMultiSampleType;
    const bool bFound = pConfig->GetMaxMultisamplingModeForScreenSize(iWidth, iHeight,
                                                                      eMultiSampleType,
                                                                      rMultiSampleQuality);
    rMultiSampleType = (RedMultiSampleType)eMultiSampleType;
    return bFound;
}

// FUNCTION: SWBF2 0x006ea860
bool VidMode_GetMaxScreenSizeForMultisamplingMode(RedMultiSampleType eMultiSampleType,
                                                  unsigned long ulMultiSampleQuality,
                                                  int& rWidth, int& rHeight)
{
    D3DADAPTER_IDENTIFIER9 identifier = RedRenderer::pcGetAdaptorIdentifier();

    VidConfig* pConfig = VidConfig::GetConfig(identifier.VendorId, identifier.DeviceId,
                                              m_MemoryHint);
    if (!pConfig)
    {
        return true;
    }

    return pConfig->GetMaxScreenSizeForMultisamplingMode((D3DMULTISAMPLE_TYPE)eMultiSampleType,
                                                         ulMultiSampleQuality, rWidth, rHeight);
}

// FUNCTION: SWBF2 0x006ea8c0
char const* VidMode_GetMultiSampleDescription(RedMultiSampleType eMultiSampleType,
                                              unsigned long ulMultiSampleQuality)
{
    switch ((D3DMULTISAMPLE_TYPE)eMultiSampleType)
    {
    case D3DMULTISAMPLE_NONE:
        return "None";
    case D3DMULTISAMPLE_NONMASKABLE:
        if (ulMultiSampleQuality < RedAutoSettings::_NonMaskableCount)
        {
            return RedAutoSettings::_NonMaskableStr[ulMultiSampleQuality];
        }
        break;
    case D3DMULTISAMPLE_2_SAMPLES:  return "2x";
    case D3DMULTISAMPLE_3_SAMPLES:  return "3x";
    case D3DMULTISAMPLE_4_SAMPLES:  return "4x";
    case D3DMULTISAMPLE_5_SAMPLES:  return "5x";
    case D3DMULTISAMPLE_6_SAMPLES:  return "6x";
    case D3DMULTISAMPLE_7_SAMPLES:  return "7x";
    case D3DMULTISAMPLE_8_SAMPLES:  return "8x";
    case D3DMULTISAMPLE_9_SAMPLES:  return "9x";
    case D3DMULTISAMPLE_10_SAMPLES: return "10x";
    case D3DMULTISAMPLE_11_SAMPLES: return "11x";
    case D3DMULTISAMPLE_12_SAMPLES: return "12x";
    case D3DMULTISAMPLE_13_SAMPLES: return "13x";
    case D3DMULTISAMPLE_14_SAMPLES: return "14x";
    case D3DMULTISAMPLE_15_SAMPLES: return "15x";
    case D3DMULTISAMPLE_16_SAMPLES: return "16x";
    }

    return "Unsupported";
}

// FUNCTION: SWBF2 0x006ea9b0
int VidMode_GetNumMultiSampleQualityModes()
{
    return RedAutoSettings::_NonMaskableCount;
}

// FUNCTION: SWBF2 0x006ea9c0
void VidMode_Init(IDirect3D9* pD3D)
{
    IDirect3DDevice9* pDevice = 0;
    DWORD dwQualityLevels = 0;

    D3DCAPS9 caps;
    pD3D->GetDeviceCaps(gAdapter, D3DDEVTYPE_HAL, &caps);

    m_pD3D = pD3D;

    DWORD dwBehaviorFlags = (caps.DevCaps & D3DDEVCAPS_HWTRANSFORMANDLIGHT)
                                ? D3DCREATE_HARDWARE_VERTEXPROCESSING
                                : D3DCREATE_SOFTWARE_VERTEXPROCESSING;

    VidMode_StartupVoodoo(pD3D);
#ifdef OPENSWBF2_TEST
    if (!pcCrash::HandsOffRequested())
#endif
    {
        VidConfig::LoadConfigFile();
    }

    D3DADAPTER_IDENTIFIER9 identifier;
    m_pD3D->GetAdapterIdentifier(gAdapter, 0, &identifier);

    if (VidConfig::GetConfig(identifier.VendorId, identifier.DeviceId, m_MemoryHint))
    {
        return;
    }

    VidConfig* pConfig = new VidConfig(identifier.VendorId, identifier.DeviceId, m_MemoryHint);

    for (int iMultiSampleType = 0; iMultiSampleType <= 16; ++iMultiSampleType)
    {
        if (m_pD3D->CheckDeviceMultiSampleType(gAdapter, D3DDEVTYPE_HAL,
                                               D3DFMT_A8R8G8B8, TRUE,
                                               (D3DMULTISAMPLE_TYPE)iMultiSampleType,
                                               &dwQualityLevels) != D3D_OK)
        {
            continue;
        }

        for (unsigned int uiQuality = 0; uiQuality < dwQualityLevels; ++uiQuality)
        {
            UINT uiModeCount = m_pD3D->GetAdapterModeCount(gAdapter, D3DFMT_X8R8G8B8);

            unsigned int uiBestArea = 0;

            for (int iMode = (int)uiModeCount - 1; iMode >= 0; --iMode)
            {
                D3DDISPLAYMODE mode;
                m_pD3D->EnumAdapterModes(gAdapter, D3DFMT_X8R8G8B8, iMode, &mode);

                if (pConfig->VidModeTested((int)mode.Width, (int)mode.Height,
                                           (D3DMULTISAMPLE_TYPE)iMultiSampleType, uiQuality))
                {
                    continue;
                }

                if (mode.Width * mode.Height < uiBestArea)
                {

                    pConfig->AddVidMode((int)mode.Width, (int)mode.Height,
                                        (D3DMULTISAMPLE_TYPE)iMultiSampleType, uiQuality, true);
                    continue;
                }

                D3DPRESENT_PARAMETERS pp;
                memset(&pp, 0, sizeof(pp));
                pp.MultiSampleQuality = uiQuality;
                pp.Windowed = TRUE;
                pp.BackBufferCount = 1;
                pp.BackBufferWidth = mode.Width;
                pp.BackBufferHeight = mode.Height;
                pp.SwapEffect = D3DSWAPEFFECT_DISCARD;
                pp.BackBufferFormat = D3DFMT_A8R8G8B8;
                pp.EnableAutoDepthStencil = TRUE;
                pp.AutoDepthStencilFormat = D3DFMT_D24S8;
                pp.PresentationInterval = D3DPRESENT_INTERVAL_IMMEDIATE;
                pp.FullScreen_RefreshRateInHz = 0;
                pp.MultiSampleType = (D3DMULTISAMPLE_TYPE)iMultiSampleType;

                pDevice = 0;
                if (m_pD3D->CreateDevice(gAdapter, D3DDEVTYPE_HAL, hGlobalWnd, dwBehaviorFlags,
                                         &pp, &pDevice) != D3D_OK)
                {
                    pConfig->AddVidMode((int)mode.Width, (int)mode.Height,
                                        (D3DMULTISAMPLE_TYPE)iMultiSampleType, uiQuality, false);
                    continue;
                }

                D3DCAPS9 deviceCaps;
                pDevice->GetDeviceCaps(&deviceCaps);

                unsigned int uiTexWidth;
                unsigned int uiTexHeight;
                bool bNonPow2 = true;

                if ((deviceCaps.TextureCaps & D3DPTEXTURECAPS_POW2)
                    && !(deviceCaps.TextureCaps & D3DPTEXTURECAPS_NONPOW2CONDITIONAL))
                {

                    bNonPow2 = false;

                    unsigned int uiShift = 31;
                    for (;;)
                    {
                        uiTexWidth = 1u << uiShift;
                        if (uiTexWidth <= mode.Width && uiTexWidth <= deviceCaps.MaxTextureWidth)
                        {
                            break;
                        }
                        --uiShift;
                    }

                    uiShift = 31;
                    for (;;)
                    {
                        uiTexHeight = 1u << uiShift;
                        if (uiTexHeight <= mode.Height && uiTexHeight <= deviceCaps.MaxTextureHeight)
                        {
                            break;
                        }
                        --uiShift;
                    }
                }
                else
                {
                    uiTexWidth = mode.Width;
                    uiTexHeight = mode.Height;
                }

                IDirect3DTexture9* apTextures[12] = { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 };
                unsigned int auiTexWidth[12] = {
                    uiTexWidth, uiTexWidth, uiTexWidth, uiTexWidth,
                    512, 256, 16, 2,
                    256, 64, 4, uiTexWidth
                };
                unsigned int auiTexHeight[12] = {
                    uiTexHeight, uiTexHeight, uiTexHeight, uiTexHeight,
                    256, 256, 16, 2,
                    256, 64, 4, uiTexHeight
                };

                bool bAllSurfaces = true;

                for (int i = 0; i < 12; ++i)
                {
                    if (pDevice->CreateTexture(auiTexWidth[i], auiTexHeight[i], 1,
                                               D3DUSAGE_RENDERTARGET, D3DFMT_A8R8G8B8,
                                               D3DPOOL_DEFAULT, &apTextures[i], 0) != D3D_OK)
                    {
                        apTextures[i] = 0;
                        bAllSurfaces = false;
                        break;
                    }
                }

                IDirect3DSurface9* apDepthStencil[2] = { 0, 0 };
                unsigned int auiDepthWidth[2] = { uiTexWidth, 512 };
                unsigned int auiDepthHeight[2] = { uiTexHeight, 256 };

                for (int i = 0; i < 2; ++i)
                {
                    if (i == 0)
                    {

                        RedGpuCaps renderCaps = RedRenderer::pcGetDeviceCaps();
                        if (renderCaps.VertexShaderVersion < D3DVS_VERSION(1, 1))
                        {
                            continue;
                        }
                        if (renderCaps.PixelShaderVersion < D3DPS_VERSION(1, 1))
                        {
                            continue;
                        }
                        if (renderCaps.MaxVertexShaderConst < 0x60)
                        {
                            continue;
                        }
                    }
                    else if (i == 1)
                    {

                        if (iMultiSampleType == 0)
                        {
                            continue;
                        }
                        if (!bNonPow2)
                        {
                            continue;
                        }
                    }

                    if (pDevice->CreateDepthStencilSurface(
                            auiDepthWidth[i], auiDepthHeight[i], D3DFMT_D24S8,
                            D3DMULTISAMPLE_NONE, 0, TRUE, &apDepthStencil[i], 0) != D3D_OK)
                    {
                        apDepthStencil[i] = 0;
                        bAllSurfaces = false;
                        break;
                    }
                }

                IDirect3DTexture9* pAATex[1] = { 0 };

                if (iMultiSampleType != 0)
                {
                    if (pDevice->CreateTexture(uiTexWidth, uiTexHeight, 1,
                                               D3DUSAGE_RENDERTARGET, D3DFMT_A8R8G8B8,
                                               D3DPOOL_DEFAULT, &pAATex[0], 0) != D3D_OK)
                    {

                        pAATex[0] = 0;
                        bAllSurfaces = false;
                    }
                }

                if (bAllSurfaces)
                {
                    pConfig->AddVidMode((int)mode.Width, (int)mode.Height,
                                        (D3DMULTISAMPLE_TYPE)iMultiSampleType, uiQuality, true);
                    uiBestArea = mode.Width * mode.Height;
                }
                else
                {
                    pConfig->AddVidMode((int)mode.Width, (int)mode.Height,
                                        (D3DMULTISAMPLE_TYPE)iMultiSampleType, uiQuality, false);
                }

                for (int j = 0; j < 12; ++j)
                {
                    if (apTextures[j])
                    {
                        apTextures[j]->Release();
                    }
                }
                for (int j = 0; j < 2; ++j)
                {
                    if (apDepthStencil[j])
                    {
                        apDepthStencil[j]->Release();
                    }
                }
                if (pAATex[0])
                {
                    pAATex[0]->Release();
                }
                pDevice->Release();
            }
        }
    }

#ifdef OPENSWBF2_TEST
    if (pcCrash::HandsOffRequested())
    {
        LOG(LogRender, Inform,
            "Video mode probed vendor=0x%04X device=0x%04X hint=0x%08X kept=%d save=skipped",
            (unsigned int)identifier.VendorId, (unsigned int)identifier.DeviceId, m_MemoryHint,
            VidConfig::GetConfig(identifier.VendorId, identifier.DeviceId, m_MemoryHint) == pConfig
                ? 1
                : 0);
        return;
    }
#endif
    VidConfig::SaveConfigFile();
}

void VidMode_InitProbe()
{
    IDirect3D9* pD3D = Direct3DCreate9(D3D_SDK_VERSION);
    RedVideoConfig::VidMode_Init(pD3D);
    pD3D->Release();
}

void VidMode_InitBackend()
{
    RedVideoConfig::VidMode_Init(RedGetBackendD3D9().GetDirect3D());
}

// FUNCTION: SWBF2 0x006eb190
bool VidMode_IsDriverMultisampling()
{
    return m_MultiSampleDriverControlled;
}

// FUNCTION: SWBF2 0x006eb1a0
bool VidMode_MultisamplingModeUseable(RedMultiSampleType eMultiSampleType,
                                      unsigned long ulMultiSampleQuality)
{
    D3DADAPTER_IDENTIFIER9 identifier = RedRenderer::pcGetAdaptorIdentifier();

    VidConfig* pConfig = VidConfig::GetConfig(identifier.VendorId, identifier.DeviceId,
                                              m_MemoryHint);
    if (!pConfig)
    {
        return true;
    }

    return pConfig->MultisamplingModeAvailable((D3DMULTISAMPLE_TYPE)eMultiSampleType,
                                               ulMultiSampleQuality);
}

// FUNCTION: SWBF2 0x006eb220
void VidMode_StartupVoodoo(IDirect3D9* pD3D)
{
    IDirect3DDevice9* pDevice = 0;
    D3DCAPS9 caps;
    pD3D->GetDeviceCaps(gAdapter, D3DDEVTYPE_HAL, &caps);

    DWORD dwBehaviorFlags = (caps.DevCaps & D3DDEVCAPS_HWTRANSFORMANDLIGHT)
                                ? D3DCREATE_HARDWARE_VERTEXPROCESSING
                                : D3DCREATE_SOFTWARE_VERTEXPROCESSING;

    m_MultiSampleDriverControlled = false;
    m_MemoryHint = 0;

    D3DMULTISAMPLE_TYPE msType = D3DMULTISAMPLE_2_SAMPLES;
    DWORD dwMsQuality = 0;

    if (m_pD3D->CheckDeviceMultiSampleType(gAdapter, D3DDEVTYPE_HAL,
                                           D3DFMT_A8R8G8B8, TRUE,
                                           D3DMULTISAMPLE_2_SAMPLES, 0) != D3D_OK)
    {
        DWORD dwQualityLevels = 0;
        msType = D3DMULTISAMPLE_NONMASKABLE;
        if (m_pD3D->CheckDeviceMultiSampleType(gAdapter, D3DDEVTYPE_HAL,
                                               D3DFMT_A8R8G8B8, TRUE,
                                               D3DMULTISAMPLE_NONMASKABLE,
                                               &dwQualityLevels) != D3D_OK)
        {
            return;
        }
        if (dwQualityLevels == 0)
        {
            return;
        }
        dwMsQuality = dwQualityLevels - 1;
    }

    D3DPRESENT_PARAMETERS pp;
    memset(&pp, 0, sizeof(pp));
    pp.Windowed = TRUE;
    pp.BackBufferCount = 1;
    pp.BackBufferWidth = 640;
    pp.BackBufferHeight = 480;
    pp.SwapEffect = D3DSWAPEFFECT_DISCARD;
    pp.BackBufferFormat = D3DFMT_A8R8G8B8;
    pp.EnableAutoDepthStencil = TRUE;
    pp.AutoDepthStencilFormat = D3DFMT_D24S8;
    pp.PresentationInterval = D3DPRESENT_INTERVAL_IMMEDIATE;
    pp.FullScreen_RefreshRateInHz = 0;
    pp.MultiSampleType = D3DMULTISAMPLE_NONE;
    pp.MultiSampleQuality = 0;

    pDevice = 0;

    if (m_pD3D->CreateDevice(gAdapter, D3DDEVTYPE_HAL, hGlobalWnd, dwBehaviorFlags,
                             &pp, &pDevice) != D3D_OK)
    {
        return;
    }

    m_MemoryHint = pDevice->GetAvailableTextureMem();
    pDevice->Release();

    pp.MultiSampleType = msType;
    pp.MultiSampleQuality = dwMsQuality;

    if (m_pD3D->CreateDevice(gAdapter, D3DDEVTYPE_HAL, hGlobalWnd, dwBehaviorFlags,
                             &pp, &pDevice) != D3D_OK)
    {
        return;
    }

    UINT uiAfter = pDevice->GetAvailableTextureMem();
    pDevice->Release();

    if (m_MemoryHint == uiAfter)
    {
        m_MultiSampleDriverControlled = true;
    }
}

// FUNCTION: SWBF2 0x006eb430
bool VidMode_Usable(int iWidth, int iHeight, RedMultiSampleType eMultiSampleType,
                    unsigned long ulMultiSampleQuality)
{
    D3DADAPTER_IDENTIFIER9 identifier = RedRenderer::pcGetAdaptorIdentifier();

    VidConfig* pConfig = VidConfig::GetConfig(identifier.VendorId, identifier.DeviceId,
                                              m_MemoryHint);
    if (!pConfig)
    {
        return true;
    }

    if (pConfig->VidModeTested(iWidth, iHeight, (D3DMULTISAMPLE_TYPE)eMultiSampleType,
                               ulMultiSampleQuality)
        || g_bNoRender)
    {
        return pConfig->VidModeAvailable(iWidth, iHeight, (D3DMULTISAMPLE_TYPE)eMultiSampleType,
                                         ulMultiSampleQuality);
    }

    bool bInList = false;
    unsigned int uiCount = RedRenderer::pcGetValidDisplayModes(gAdapter, 0, 0, 0, 0);
    if (uiCount)
    {
        DisplayLogic::DisplayModeRec* pModes = new DisplayLogic::DisplayModeRec[uiCount];
        uiCount = RedRenderer::pcGetValidDisplayModes(gAdapter, pModes, uiCount, 0, 0);
        for (unsigned int i = 0; i < uiCount; ++i)
        {
            if (pModes[i].w == (unsigned int)iWidth && pModes[i].h == (unsigned int)iHeight)
            {
                bInList = true;
                break;
            }
        }
        delete[] pModes;
    }

    unsigned int uiDeskW = 0;
    unsigned int uiDeskH = 0;
    RedRenderer::pcGetAdapterDesktop(gAdapter, uiDeskW, uiDeskH);
    bool bIsDesktop = uiDeskW == (unsigned int)iWidth && uiDeskH == (unsigned int)iHeight;

    DWORD dwLevels = 0;
    bool bMsNone = eMultiSampleType == RED_MULTISAMPLE_NONE;
    if (!bMsNone && m_pD3D)
    {
        m_pD3D->CheckDeviceMultiSampleType(gAdapter, D3DDEVTYPE_HAL, D3DFMT_A8R8G8B8, TRUE,
                                           (D3DMULTISAMPLE_TYPE)eMultiSampleType, &dwLevels);
    }

    return DisplayLogic::UsableUncached(bInList, bIsDesktop, bMsNone, dwLevels,
                                        (unsigned int)ulMultiSampleQuality);
}

}

static const unsigned int HASH_NONMASKABLE     = 0x05f14b14u;
static const unsigned int HASH_MASTERQUALITY   = 0x0ae6a228u /* "masterQuality" */;
static const unsigned int HASH_SHADOWVOLUMES   = 0x00b4b3e8u;
static const unsigned int HASH_NONPOW2TEXTURES = 0x08657a18u /* "nonpow2textures" */;
static const unsigned int HASH_TEXTURECAPS     = 0x1373c7f5u /* "TextureCaps" */;
static const unsigned int HASH_GEOMETRYMODE    = 0x146f012eu /* "geometryMode" */;
static const unsigned int HASH_VOLUMEMAPS      = 0x18185ab4u /* "volumemaps" */;
static const unsigned int HASH_BUMPMAPPING     = 0x1cdb7895u /* "bumpmapping" */;
static const unsigned int HASH_TERRAINQUALITY  = 0x1d6194abu /* "terrainquality" */;
static const unsigned int HASH_SPECULARQUALITY = 0x2b24b6d1u /* "specularquality" */;
static const unsigned int HASH_SKINNING        = 0x496610feu /* "skinning" */;
static const unsigned int HASH_DEFAULTHEIGHT   = 0x4d51a215u /* "defaultHeight" */;
static const unsigned int HASH_WATERQUALITY    = 0x577bb6a1u /* "waterquality" */;
static const unsigned int HASH_SHADOWQUALITY   = 0x590f9cd2u /* "shadowquality" */;
static const unsigned int HASH_TEXTUREQUALITY  = 0x79f4f255u /* "texturequality" */;
static const unsigned int HASH_GENERATION      = 0x708174b7u /* "generation" */;

static const unsigned int HASH_ENABLE_HDR = 0x726f6d36u /* "lightbloom" */;
static const unsigned int HASH_PARTICLEQUALITY = 0x818751e4u /* "particlequality" */;
static const unsigned int HASH_VENDOR          = 0x97b0c453u /* "vendor" */;
static const unsigned int HASH_CUBEMAPS        = 0x9c96013fu /* "cubemaps" */;
static const unsigned int HASH_TEXTUREDETAIL   = 0xa6af22e5u /* "texturedetail" */;
static const unsigned int HASH_DEFAULTWIDTH    = 0xb58502bau /* "defaultWidth" */;
static const unsigned int HASH_DISTORTION      = 0xbc5efeaau /* "distortion" */;
static const unsigned int HASH_BACKBUFFERCOPY  = 0xbf962ad1u /* "backBufferCopy" */;
static const unsigned int HASH_DEVICE          = 0xd07076f3u /* "device" */;
static const unsigned int HASH_PIPELINE        = 0xd3442983u /* "pipeline" */;

namespace RedRenderCapOverrides
{

// GLOBAL: SWBF2 0x009aba4a
bool _bOverride_geometry;
// GLOBAL: SWBF2 0x009aba4b
bool _bOverride_pipeline;
// GLOBAL: SWBF2 0x009aba7c
RenderCapsT _RenderCapOverrides;
// GLOBAL: SWBF2 0x009aba9c
bool _bOverride_textureCaps;
// GLOBAL: SWBF2 0x009aba9d
bool _bOverride_skinning;
// GLOBAL: SWBF2 0x009aba9e
bool _bOverride_shadowVolume;
// GLOBAL: SWBF2 0x009aba9f
bool _bOverride_backBufferCopy;
// GLOBAL: SWBF2 0x009abaa0
bool _bOverride_cubemaps;
// GLOBAL: SWBF2 0x009abaa1
bool _bOverride_volumemaps;
// GLOBAL: SWBF2 0x009abaa2
bool _bOverride_nonpow2textures;

// FUNCTION: SWBF2 0x006eb490
void _ApplyVendorDeviceRenderCapOverrides(RenderCapsT& rCaps)
{
    if (_bOverride_geometry)
    {
        rCaps.geometry = _RenderCapOverrides.geometry;
    }
    if (_bOverride_pipeline)
    {
        rCaps.pipeline = _RenderCapOverrides.pipeline;
    }
    if (_bOverride_textureCaps)
    {
        rCaps.textureCaps = _RenderCapOverrides.textureCaps;
    }
    if (_bOverride_skinning)
    {
        rCaps.skinning = _RenderCapOverrides.skinning;
    }
    if (_bOverride_shadowVolume)
    {
        rCaps.shadowVolume = _RenderCapOverrides.shadowVolume;
    }
    if (_bOverride_backBufferCopy)
    {
        rCaps.backBufferCopy = _RenderCapOverrides.backBufferCopy;
    }
    if (_bOverride_cubemaps)
    {
        rCaps.cubemaps = _RenderCapOverrides.cubemaps;
    }
    if (_bOverride_volumemaps)
    {
        rCaps.volumemaps = _RenderCapOverrides.volumemaps;
    }
    if (_bOverride_nonpow2textures)
    {
        rCaps.nonpow2textures = _RenderCapOverrides.nonpow2textures;
    }
}

}

namespace RedAutoSettings
{

// FUNCTION: SWBF2 0x006eb530
void _LoadVendorDeviceOverrides()
{
    D3DADAPTER_IDENTIFIER9 identifier = RedRenderer::pcGetAdaptorIdentifier();

    char szToken[256];
    bool bDeviceMatched = false;
    unsigned int uiLen = 0;
    bool bVendorMatched = false;
    int iKey = 0;
    bool bDone = false;

    PblFile file;

    if (!file.Open(DeviceDefPath(), true, false, true))
    {
        return;
    }

    int iRenderWidth = 0;
    int iRenderHeight = 0;
    int iSize = file.GetSize();

    while (file.Tell() != iSize)
    {
        if (bDone)
        {
            break;
        }

        char c = (char)tolower(file.Read8());

        switch (c)
        {
        case '\t':
        case '\r':
            break;

        case '/':
            if (uiLen > 0 && szToken[uiLen - 1] == '/')
            {
                while (file.Read8() != '\n')
                    ;
                uiLen = 0;
                break;
            }
            szToken[uiLen++] = c;
            break;

        case ':':
        case '=':
            szToken[uiLen] = '\0';
            iKey = PblHash(szToken);
            uiLen = 0;
            break;

        case -1:
        case '\n':
            szToken[uiLen] = '\0';

            if (!iKey)
            {
                break;
            }

            switch (iKey)
            {
            case HASH_VENDOR:
                if (axtoi(szToken, 4) == (int)identifier.VendorId)
                {
                    bVendorMatched = true;
                }
                else if (bVendorMatched)
                {
                    bDone = true;
                }
                else
                {
                    fskip(file, "vendor:");
                    iKey = HASH_VENDOR;
                    uiLen = 0;
                    continue;
                }
                break;

            case HASH_DEVICE:
                if (bDeviceMatched)
                {
                    bDone = true;
                    break;
                }

                strtok(szToken, " ");

                char* pcId;
                do
                {
                    pcId = strtok(0, " ");
                } while (pcId && (int)identifier.DeviceId != axtoi(pcId, 4));

                if (pcId)
                {
                    bDeviceMatched = true;
                    optionsFounds_ = true;
                }
                else
                {
                    fskip(file, "device:");
                    iKey = HASH_DEVICE;
                    uiLen = 0;
                    continue;
                }
                break;

            case HASH_MASTERQUALITY:
                _RenderSettings.masterQuality = atoi(szToken);
                SetMasterQuality(&_RenderSettings, _RenderSettings.masterQuality);

                _RenderSettings.masterQuality = 3;
                break;

            case HASH_GENERATION:
                sHardwareGeneration = RenderTier::FloorGeneration(atoi(szToken));
                SetMasterQuality(&_RenderSettings, sHardwareGeneration - 2);
                break;

            case HASH_NONMASKABLE:
                _NonMaskableCount = 0;
                for (char* pcMode = strtok(szToken, ","); pcMode;
                     pcMode = strtok(0, ","))
                {
                    _NonMaskableStr[_NonMaskableCount] = PblCrtStrdup(pcMode);
                    ++_NonMaskableCount;

                    if (_NonMaskableCount == 8)
                    {
                        break;
                    }
                }
                break;

            case HASH_DEFAULTWIDTH:
                iRenderWidth = atoi(szToken);
                break;

            case HASH_DEFAULTHEIGHT:
                iRenderHeight = atoi(szToken);
                break;

            case HASH_DISTORTION:
                {
                    bool bDistortion = atob(szToken);

                    _RenderSettings.distortion = bDistortion;
                    sCustomRenderPresets[0].distortion = bDistortion;
                    sCustomRenderPresets[1].distortion = bDistortion;
                    sCustomRenderPresets[2].distortion = bDistortion;
                }
                break;

            case HASH_TEXTUREQUALITY:
                _RenderSettings.textureQuality = atotexq(szToken);
                break;

            case HASH_TEXTUREDETAIL:
                _RenderSettings.textureDetail = atoq(szToken);
                break;

            case HASH_WATERQUALITY:
                _RenderSettings.waterQuality = atoq(szToken);
                break;

            case HASH_PARTICLEQUALITY:
                _RenderSettings.particleQuality = atoq(szToken);
                break;

            case HASH_SHADOWQUALITY:
                _RenderSettings.shadowQuality = atoq2(szToken);
                break;

            case HASH_SPECULARQUALITY:
                _RenderSettings.specularQuality = atoq2(szToken);
                break;

            case HASH_TERRAINQUALITY:
                _RenderSettings.terrainQuality = atoq(szToken);
                break;

            case HASH_BUMPMAPPING:
                _RenderSettings.bumpMapping = atob(szToken);
                break;

            case HASH_ENABLE_HDR:
                _RenderSettings.mEnableHDR = atob(szToken);
                break;
            }
            uiLen = 0;
            iKey = 0;
            break;

        default:
            szToken[uiLen++] = c;
            break;
        }
    }

    if (iRenderWidth > 0 && iRenderHeight > 0
        && RedVideoConfig::VidMode_Usable(iRenderWidth, iRenderHeight,
                                          RED_MULTISAMPLE_NONE, 0))
    {
        _RenderSettings.defaultWidth = iRenderWidth;
        _RenderSettings.defaultHeight = iRenderHeight;
    }

    file.Close();
}

}

namespace RedRenderCapOverrides
{

// FUNCTION: SWBF2 0x006ebb70
void _LoadVendorDeviceRenderCapOverrides()
{
    D3DADAPTER_IDENTIFIER9 identifier = RedRenderer::pcGetAdaptorIdentifier();

    char szToken[256];
    bool bVendorMatched;
    bool bDeviceMatched;
    bool bDone;
    unsigned int uiLen = 0;
    int iKey = 0;
    bDone = bVendorMatched = bDeviceMatched = false;

    _bOverride_geometry = _bOverride_pipeline = _bOverride_textureCaps = _bOverride_skinning = _bOverride_shadowVolume = _bOverride_backBufferCopy = _bOverride_cubemaps = _bOverride_volumemaps = _bOverride_nonpow2textures = false;

    PblFile file;

    if (!file.Open(RedAutoSettings::DeviceDefPath(), true, false, true))
    {
        return;
    }

    int iSize = file.GetSize();

    while (file.Tell() != iSize)
    {
        if (bDone)
        {
            break;
        }

        char c = (char)tolower(file.Read8());

        switch (c)
        {
        case '\t':
        case '\r':

            break;

        case '/':
            if (uiLen > 0 && szToken[uiLen - 1] == '/')
            {
                while (file.Read8() != '\n')
                    ;
                uiLen = 0;
                break;
            }
            szToken[uiLen++] = c;
            break;

        case ':':
        case '=':
            szToken[uiLen] = '\0';
            iKey = PblHash(szToken);
            uiLen = 0;
            break;

        case -1:
        case '\n':
            szToken[uiLen] = '\0';

            if (!iKey)
            {
                break;
            }

            switch (iKey)
            {
            case HASH_VENDOR:
                if (axtoi(szToken, 4) == (int)identifier.VendorId)
                {
                    bVendorMatched = true;
                }
                else if (bVendorMatched)
                {
                    bDone = true;
                }
                else
                {
                    fskip(file, "vendor:");
                    iKey = HASH_VENDOR;
                    uiLen = 0;
                    continue;
                }
                break;

            case HASH_DEVICE:
                if (bDeviceMatched)
                {
                    bDone = true;
                    break;
                }

                strtok(szToken, " ");

                char* pcId;
                do
                {
                    pcId = strtok(0, " ");
                } while (pcId && (int)identifier.DeviceId != axtoi(pcId, 4));

                if (pcId)
                {
                    bDeviceMatched = true;
                }
                else
                {
                    fskip(file, "device:");
                    iKey = HASH_DEVICE;
                    uiLen = 0;
                    continue;
                }
                break;

            case HASH_GEOMETRYMODE:
                _bOverride_geometry = true;
                _RenderCapOverrides.geometry = atogeom(szToken);
                break;

            case HASH_PIPELINE:
            {
                const PipelineT ePipeline = atopipe(szToken);
                if (RenderTier::AcceptDevicePipeline(ePipeline, szToken))
                {
                    _bOverride_pipeline = true;
                    _RenderCapOverrides.pipeline = ePipeline;
                    _bOverride_geometry = true;
                    _RenderCapOverrides.geometry = GEOMETRYMODE_UNCOMPRESSED;
                    _bOverride_shadowVolume = true;
                    _RenderCapOverrides.shadowVolume = SHADOWVOLUME_SOFTWARE;
                }
                break;
            }

            case HASH_TEXTURECAPS:
                _bOverride_textureCaps = true;
                _RenderCapOverrides.textureCaps = atotexc(szToken);
                break;

            case HASH_SKINNING:
                _bOverride_skinning = true;
                _RenderCapOverrides.skinning = atoskin(szToken);
                break;

            case HASH_SHADOWVOLUMES:
                _bOverride_shadowVolume = true;
                _RenderCapOverrides.shadowVolume = atosv(szToken);
                break;

            case HASH_BACKBUFFERCOPY:
                _bOverride_backBufferCopy = true;
                _RenderCapOverrides.backBufferCopy = atobbc(szToken);
                break;

            case HASH_CUBEMAPS:
                _bOverride_cubemaps = true;
                _RenderCapOverrides.cubemaps = (atoi(szToken) != 0);
                break;

            case HASH_VOLUMEMAPS:
                _bOverride_volumemaps = true;
                _RenderCapOverrides.volumemaps = (atoi(szToken) != 0);
                break;

            case HASH_NONPOW2TEXTURES:
                _bOverride_nonpow2textures = true;
                _RenderCapOverrides.nonpow2textures = atotexpow2(szToken);
                break;

            case HASH_TEXTUREQUALITY:
                RedAutoSettings::_RenderSettings.textureQuality = atotexq(szToken);
                break;

            case HASH_TEXTUREDETAIL:
                RedAutoSettings::_RenderSettings.textureDetail = atoq(szToken);
                break;

            case HASH_WATERQUALITY:
                RedAutoSettings::_RenderSettings.waterQuality = atoq(szToken);
                break;

            case HASH_PARTICLEQUALITY:
                RedAutoSettings::_RenderSettings.particleQuality = atoq(szToken);
                break;

            case HASH_SHADOWQUALITY:
                RedAutoSettings::_RenderSettings.shadowQuality = atoq2(szToken);
                break;

            case HASH_SPECULARQUALITY:
                RedAutoSettings::_RenderSettings.specularQuality = atoq2(szToken);
                break;

            case HASH_TERRAINQUALITY:
                RedAutoSettings::_RenderSettings.terrainQuality = atoq(szToken);
                break;

            case HASH_BUMPMAPPING:
                RedAutoSettings::_RenderSettings.bumpMapping = atob(szToken);
                break;
            }
            uiLen = 0;
            iKey = 0;
            break;

        default:
            szToken[uiLen++] = c;
            break;
        }
    }

    file.Close();
}

}

namespace RedAutoSettings
{

static void SetDesktopDefault(RenderOptionsT* pOptions)
{
    unsigned int uiDeskW = 0;
    unsigned int uiDeskH = 0;
    RedRenderer::pcGetAdapterDesktop(gAdapter, uiDeskW, uiDeskH);

    DisplayLogic::DisplayModeRec* pModes = 0;
    unsigned int uiCount = RedRenderer::pcGetValidDisplayModes(gAdapter, 0, 0, 0, 0);
    if (uiCount)
    {
        pModes = new DisplayLogic::DisplayModeRec[uiCount];
        uiCount = RedRenderer::pcGetValidDisplayModes(gAdapter, pModes, uiCount, 0, 0);
    }

    unsigned int uiW = 0;
    unsigned int uiH = 0;
    DisplayLogic::DesktopDefault(pModes, uiCount, uiDeskW, uiDeskH, uiW, uiH);
    delete[] pModes;

    pOptions->defaultWidth = uiW;
    pOptions->defaultHeight = uiH;
}

// FUNCTION: SWBF2 0x006ec1e0
void SetMasterQuality(RenderOptionsT* pOptions, int iLevel)
{
    pOptions->masterQuality = iLevel;
    pOptions->mGraphicsTier = iLevel;
    pOptions->textureQuality = TEXTURE_QUALITY_COMPRESSED;

    switch (iLevel)
    {
    case 0:
        pOptions->textureDetail = QUALITY_LOW;
        pOptions->terrainQuality = QUALITY_LOW;
        pOptions->waterQuality = QUALITY_LOW;
        pOptions->particleQuality = QUALITY_LOW;
        pOptions->shadowQuality = QUALITY2_OFF;
        pOptions->specularQuality = QUALITY2_LOW;
        pOptions->bumpMapping = false;
        pOptions->motionBlur = false;
        pOptions->distortion = true;
        pOptions->mEnableHDR = false;
        pOptions->mNearSceneFadeFactor = 0.2f;
        pOptions->mFarSceneRangeFactor = 0.2f;
        break;

    case 1:
        pOptions->specularQuality = QUALITY2_HIGH;
        pOptions->motionBlur = true;
        pOptions->distortion = true;
        pOptions->textureDetail = QUALITY_MEDIUM;
        pOptions->terrainQuality = QUALITY_MEDIUM;
        pOptions->waterQuality = QUALITY_MEDIUM;
        pOptions->particleQuality = QUALITY_MEDIUM;
        pOptions->shadowQuality = QUALITY2_LOW;
        pOptions->bumpMapping = false;
        pOptions->mEnableHDR = false;
        pOptions->mNearSceneFadeFactor = 0.5f;
        pOptions->mFarSceneRangeFactor = 0.5f;

        if (pOptions == &_RenderSettings)
        {
            SetDesktopDefault(pOptions);
            _SetGeneration(pOptions);
            return;
        }

        if (RedVideoConfig::VidMode_Usable(1024, 768, RED_MULTISAMPLE_NONE, 0))
        {
            pOptions->defaultWidth = 1024;
            pOptions->defaultHeight = 768;
            _SetGeneration(pOptions);
            return;
        }
        break;

    default:
        pOptions->specularQuality = QUALITY2_HIGH;
        pOptions->motionBlur = true;
        pOptions->distortion = true;
        pOptions->textureDetail = QUALITY_HIGH;
        pOptions->terrainQuality = QUALITY_HIGH;
        pOptions->waterQuality = QUALITY_HIGH;
        pOptions->particleQuality = QUALITY_HIGH;
        pOptions->shadowQuality = QUALITY2_HIGH;
        pOptions->bumpMapping = true;
        pOptions->mEnableHDR = true;
        pOptions->mNearSceneFadeFactor = 0.7f;
        pOptions->mFarSceneRangeFactor = 0.7f;

        if (pOptions == &_RenderSettings)
        {
            SetDesktopDefault(pOptions);
            _SetGeneration(pOptions);
            return;
        }

        if (RedVideoConfig::VidMode_Usable(1280, 960, RED_MULTISAMPLE_NONE, 0))
        {
            pOptions->defaultWidth = 1280;
            pOptions->defaultHeight = 960;
            _SetGeneration(pOptions);
            return;
        }

        if (RedVideoConfig::VidMode_Usable(1024, 768, RED_MULTISAMPLE_NONE, 0))
        {
            pOptions->defaultWidth = 1024;
            pOptions->defaultHeight = 768;
            _SetGeneration(pOptions);
            return;
        }
        break;
    }

    if (pOptions == &_RenderSettings)
    {
        SetDesktopDefault(pOptions);
        _SetGeneration(pOptions);
        return;
    }

    pOptions->defaultWidth = 800;
    pOptions->defaultHeight = 600;
    _SetGeneration(pOptions);
}

}

// FUNCTION: SWBF2 0x006ec390
bool atob(char const* pszValue)
{
    if (!_stricmp(pszValue, "on"))
    {
        return true;
    }
    if (!_stricmp(pszValue, "off"))
    {
        return false;
    }
    return false;
}

// FUNCTION: SWBF2 0x006ec3d0
BackBufferCopyT atobbc(char const* pszValue)
{
    if (!_stricmp(pszValue, "stretch"))
    {
        return BACKBUFFERCOPY_CAN_STRETCH;
    }
    if (!_stricmp(pszValue, "copy"))
    {
        return BACKBUFFERCOPY_CAN_COPY;
    }
    if (!_stricmp(pszValue, "none"))
    {
        return BACKBUFFERCOPY_NONE;
    }
    return BACKBUFFERCOPY_NONE;
}

// FUNCTION: SWBF2 0x006ec420
GeometryModeT atogeom(char const* pszValue)
{
    if (!_stricmp(pszValue, "uncompressed"))
    {
        return GEOMETRYMODE_UNCOMPRESSED;
    }
    if (!_stricmp(pszValue, "compressed"))
    {
        return GEOMETRYMODE_COMPRESSED;
    }
    return GEOMETRYMODE_UNCOMPRESSED;
}

// FUNCTION: SWBF2 0x006ec460
PipelineT atopipe(char const* pszValue)
{
    if (!_stricmp(pszValue, "fixed"))
    {
        return PIPELINE_FIXED;
    }
    if (!_stricmp(pszValue, "1.1"))
    {
        return PIPELINE_PROG1;
    }
    if (!_stricmp(pszValue, "2.0"))
    {
        return PIPELINE_PROG2;
    }
    return PIPELINE_FIXED;
}

// FUNCTION: SWBF2 0x006ec4c0
Quality2T atoq2(char const* pszValue)
{
    if (!_stricmp(pszValue, "high"))
    {
        return QUALITY2_HIGH;
    }
    if (!_stricmp(pszValue, "medium"))
    {
        return QUALITY2_HIGH;
    }
    if (!_stricmp(pszValue, "low"))
    {
        return QUALITY2_LOW;
    }
    if (!_stricmp(pszValue, "off"))
    {
        return QUALITY2_OFF;
    }
    return QUALITY2_OFF;
}

// FUNCTION: SWBF2 0x006ec520
QualityT atoq(char const* pszValue)
{
    if (!_stricmp(pszValue, "high"))
    {
        return QUALITY_HIGH;
    }
    if (!_stricmp(pszValue, "medium"))
    {
        return QUALITY_MEDIUM;
    }
    if (!_stricmp(pszValue, "low"))
    {
        return QUALITY_LOW;
    }
    return QUALITY_LOW;
}

// FUNCTION: SWBF2 0x006ec570
SkinningModeT atoskin(char const* pszValue)
{
    if (!_stricmp(pszValue, "software"))
    {
        return SKINNING_SOFTWARE;
    }
    if (!_stricmp(pszValue, "hardware"))
    {
        return SKINNING_HARDWARE;
    }
    return SKINNING_SOFTWARE;
}

// FUNCTION: SWBF2 0x006ec5b0
ShadowVolumeModeT atosv(char const* pszValue)
{
    if (!_stricmp(pszValue, "software"))
    {
        return SHADOWVOLUME_SOFTWARE;
    }
    if (!_stricmp(pszValue, "mixed"))
    {
        return SHADOWVOLUME_SOFTWARE_SKINNED;
    }
    if (!_stricmp(pszValue, "hardware"))
    {
        return SHADOWVOLUME_HARDWARE;
    }
    return SHADOWVOLUME_SOFTWARE;
}

// FUNCTION: SWBF2 0x006ec610
TextureCapsT atotexc(char const* pszValue)
{
    if (!_stricmp(pszValue, "uncompressed"))
    {
        return TEXTURE_CAPS_UNCOMPRESSED;
    }
    if (!_stricmp(pszValue, "compressed"))
    {
        return TEXTURE_CAPS_COMPRESSED;
    }
    return TEXTURE_CAPS_UNCOMPRESSED;
}

// FUNCTION: SWBF2 0x006ec650
TextureNonPow2SupportT atotexpow2(char const* pszValue)
{
    if (!_stricmp(pszValue, "always"))
    {
        return TEXTURE_NONPOW2_ALWAYS;
    }
    if (!_stricmp(pszValue, "conditional"))
    {
        return TEXTURE_NONPOW2_CONDITIONAL;
    }
    if (!_stricmp(pszValue, "never"))
    {
        return TEXTURE_NONPOW2_NEVER;
    }
    return TEXTURE_NONPOW2_NEVER;
}

// FUNCTION: SWBF2 0x006ec6a0
TextureQualityT atotexq(char const* pszValue)
{
    if (!_stricmp(pszValue, "32"))
    {
        return TEXTURE_QUALITY_32BITS;
    }
    if (!_stricmp(pszValue, "16"))
    {
        return TEXTURE_QUALITY_16BITS;
    }
    if (!_stricmp(pszValue, "compressed"))
    {
        return TEXTURE_QUALITY_COMPRESSED;
    }
    return TEXTURE_QUALITY_16BITS;
}

// FUNCTION: SWBF2 0x006ec7c0
int fskip(PblFile& rFile, char const* pcToken)
{
    int iMatched = 0;
    int iLen = (int)strlen(pcToken);
    int iSize = rFile.GetSize();

    while (rFile.Tell() != iSize)
    {
        if ((char)tolower(rFile.Read8()) == pcToken[iMatched])
        {
            ++iMatched;
        }
        else
        {
            iMatched = 0;
        }

        if (iMatched == iLen)
        {
            return PblHash(pcToken);
        }
    }

    return 0;
}

// SYNTHETIC: SWBF2 0x00408b60
// PblMath::`dynamic initializer for 'fOneOverHalfPi''

// SYNTHETIC: SWBF2 0x00408b80
// PblMath::`dynamic initializer for 'fOneOverTwoPi''
