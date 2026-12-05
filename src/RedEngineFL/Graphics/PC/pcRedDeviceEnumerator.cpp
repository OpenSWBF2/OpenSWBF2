#include "pcRedDeviceEnumerator.h"
#include "pcRedBackend.h"

#ifdef OPENSWBF2_TEST
#include <stdio.h>
#include <string.h>
#endif

// GLOBAL: SWBF2 0x007857e0
// __xmm@00000016000000140000002800000033
// GLOBAL: SWBF2 0x00785800
// __xmm@0000001e000000180000001700000029
// GLOBAL: SWBF2 0x00785810
// __xmm@00000020000000150000002200000021
// GLOBAL: SWBF2 0x00785820
// __xmm@00000024355458443454584433545844
// GLOBAL: SWBF2 0x00785840
// __xmm@0000004b0000004d0000004900000050
// GLOBAL: SWBF2 0x00785860
// __xmm@32545844315458440000001f00000023
// GLOBAL: SWBF2 0x007857f0
// __xmm@00000017000000230000001600000015
// GLOBAL: SWBF2 0x00785830
// __xmm@000000340000001c000000320000001b
// GLOBAL: SWBF2 0x00785850
// __xmm@000000510000001d0000001a00000019

namespace pcRedDeviceEnumerator
{

// GLOBAL: SWBF2 0x007e2318
unsigned int AppMinFullscreenWidth = 640;
// GLOBAL: SWBF2 0x007e231c
unsigned int AppMinFullscreenHeight = 480;
// GLOBAL: SWBF2 0x007e2320
unsigned int AppMinColorChannelBits = 5;
// GLOBAL: SWBF2 0x007e2324
unsigned int AppMinAlphaChannelBits = 1;
// GLOBAL: SWBF2 0x007e2328
unsigned int AppMinDepthBits = 15;
// GLOBAL: SWBF2 0x007e232c
unsigned int AppMinStencilBits = 1;
// GLOBAL: SWBF2 0x007e2330
bool AppUsesDepthBuffer = true;

// GLOBAL: SWBF2 0x007e2334

PblList<D3DAdapterInfo> m_AdapterInfoList;

// GLOBAL: SWBF2 0x009cab00
bool AppUsesMixedVP = false;
// GLOBAL: SWBF2 0x009cab01
bool AppRequiresWindowed = false;
// GLOBAL: SWBF2 0x009cab02
bool AppRequiresFullscreen = false;
// GLOBAL: SWBF2 0x009cab04
// ConfirmDeviceCallback
bool (*ConfirmDeviceCallback)(D3DCAPS9* pCaps, VertexProcessingType vpType,
                              D3DFORMAT backBufferFormat) = 0;

}

// FUNCTION: SWBF2 0x00716aa0
static unsigned int ColorChannelBits(D3DFORMAT fmt)
{
    switch (fmt)
    {
    case D3DFMT_R8G8B8:
        return 8;
    case D3DFMT_A8R8G8B8:
        return 8;
    case D3DFMT_X8R8G8B8:
        return 8;
    case D3DFMT_R5G6B5:
        return 5;
    case D3DFMT_X1R5G5B5:
        return 5;
    case D3DFMT_A1R5G5B5:
        return 5;
    case D3DFMT_A4R4G4B4:
        return 4;
    case D3DFMT_R3G3B2:
        return 2;
    case D3DFMT_A8R3G3B2:
        return 2;
    case D3DFMT_X4R4G4B4:
        return 4;
    case D3DFMT_A2B10G10R10:
        return 10;
    case D3DFMT_A2R10G10B10:
        return 10;
    default:
        return 0;
    }
}

// FUNCTION: SWBF2 0x007162f0
static unsigned int AlphaChannelBits(D3DFORMAT fmt)
{
    switch (fmt)
    {
    case D3DFMT_R8G8B8:
        return 0;
    case D3DFMT_A8R8G8B8:
        return 8;
    case D3DFMT_X8R8G8B8:
        return 0;
    case D3DFMT_R5G6B5:
        return 0;
    case D3DFMT_X1R5G5B5:
        return 0;
    case D3DFMT_A1R5G5B5:
        return 1;
    case D3DFMT_A4R4G4B4:
        return 4;
    case D3DFMT_R3G3B2:
        return 0;
    case D3DFMT_A8R3G3B2:
        return 8;
    case D3DFMT_X4R4G4B4:
        return 0;
    case D3DFMT_A2B10G10R10:
        return 2;
    case D3DFMT_A2R10G10B10:
        return 2;
    default:
        return 0;
    }
}

// FUNCTION: SWBF2 0x00716b20
static unsigned int DepthBits(D3DFORMAT fmt)
{
    switch (fmt)
    {
    case D3DFMT_D16:
        return 16;
    case D3DFMT_D15S1:
        return 15;
    case D3DFMT_D24X8:
        return 24;
    case D3DFMT_D24S8:
        return 24;
    case D3DFMT_D24X4S4:
        return 24;
    case D3DFMT_D32:
        return 32;
    default:
        return 0;
    }
}

// FUNCTION: SWBF2 0x00717210
static unsigned int StencilBits(D3DFORMAT fmt)
{
    switch (fmt)
    {
    case D3DFMT_D16:
        return 0;
    case D3DFMT_D15S1:
        return 1;
    case D3DFMT_D24X8:
        return 0;
    case D3DFMT_D24S8:
        return 8;
    case D3DFMT_D24X4S4:
        return 4;
    case D3DFMT_D32:
        return 0;
    default:
        return 0;
    }
}

// FUNCTION: SWBF2 0x00715f00
D3DDeviceCombo::D3DDeviceCombo()
{
}

// FUNCTION: SWBF2 0x00716090
D3DDeviceCombo::~D3DDeviceCombo()
{
    while (DepthStencilFormatList.GetCount() > 0)
    {
        PblList<D3DFormat>::Node* pNode = DepthStencilFormatList.GetFirst();
        D3DFormat* pFormat = pNode->_pObject;
        DepthStencilFormatList.Remove(pNode);
        delete pFormat;
    }
    while (TextureFormatList.GetCount() > 0)
    {
        PblList<D3DFormat>::Node* pNode = TextureFormatList.GetFirst();
        D3DFormat* pFormat = pNode->_pObject;
        TextureFormatList.Remove(pNode);
        delete pFormat;
    }
    while (MultiSampleTypeList.GetCount() > 0)
    {
        PblList<D3DMultisampleType>::Node* pNode = MultiSampleTypeList.GetFirst();
        D3DMultisampleType* pType = pNode->_pObject;
        MultiSampleTypeList.Remove(pNode);
        delete pType;
    }
    while (MultiSampleQualityList.GetCount() > 0)
    {
        PblList<D3DMultisampleQuality>::Node* pNode = MultiSampleQualityList.GetFirst();
        D3DMultisampleQuality* pQuality = pNode->_pObject;
        MultiSampleQualityList.Remove(pNode);
        delete pQuality;
    }
    while (DSMSConflictList.GetCount() > 0)
    {
        PblList<D3DDSMSConflict>::Node* pNode = DSMSConflictList.GetFirst();
        D3DDSMSConflict* pConflict = pNode->_pObject;
        DSMSConflictList.Remove(pNode);
        delete pConflict;
    }
    while (VertexProcessingTypeList.GetCount() > 0)
    {
        PblList<D3DVertexProcessingType>::Node* pNode = VertexProcessingTypeList.GetFirst();
        D3DVertexProcessingType* pType = pNode->_pObject;
        VertexProcessingTypeList.Remove(pNode);
        delete pType;
    }
    while (PresentIntervalList.GetCount() > 0)
    {
        PblList<D3DPresentInterval>::Node* pNode = PresentIntervalList.GetFirst();
        D3DPresentInterval* pInterval = pNode->_pObject;
        PresentIntervalList.Remove(pNode);
        delete pInterval;
    }
}

// FUNCTION: SWBF2 0x00716290
D3DDeviceInfo::~D3DDeviceInfo()
{
    while (DeviceComboList.GetCount() > 0)
    {
        PblList<D3DDeviceCombo>::Node* pNode = DeviceComboList.GetFirst();
        D3DDeviceCombo* pDeviceCombo = pNode->_pObject;
        DeviceComboList.Remove(pNode);
        delete pDeviceCombo;
    }
}

// FUNCTION: SWBF2 0x00715fe0
D3DAdapterInfo::~D3DAdapterInfo()
{
    while (DisplayModeList.GetCount() > 0)
    {
        PblList<D3DDisplayMode>::Node* pNode = DisplayModeList.GetFirst();
        D3DDisplayMode* pDisplayMode = pNode->_pObject;
        DisplayModeList.Remove(pNode);
        delete pDisplayMode;
    }
    while (DeviceInfoList.GetCount() > 0)
    {
        PblList<D3DDeviceInfo>::Node* pNode = DeviceInfoList.GetFirst();
        D3DDeviceInfo* pDeviceInfo = pNode->_pObject;
        DeviceInfoList.Remove(pNode);
        delete pDeviceInfo;
    }
}

namespace pcRedDeviceEnumerator
{

// FUNCTION: SWBF2 0x007167a0
void BuildTextureFormatList(D3DDeviceCombo* pDeviceCombo)
{
    D3DFORMAT afmtTextureFormats[28];
    afmtTextureFormats[0] = D3DFMT_R3G3B2;
    afmtTextureFormats[1] = D3DFMT_L8;
    afmtTextureFormats[2] = D3DFMT_A8;
    afmtTextureFormats[3] = D3DFMT_A4L4;
    afmtTextureFormats[4] = D3DFMT_P8;
    afmtTextureFormats[5] = D3DFMT_R5G6B5;
    afmtTextureFormats[6] = D3DFMT_X1R5G5B5;
    afmtTextureFormats[7] = D3DFMT_X4R4G4B4;
    afmtTextureFormats[8] = D3DFMT_A1R5G5B5;
    afmtTextureFormats[9] = D3DFMT_A4R4G4B4;
    afmtTextureFormats[10] = D3DFMT_A8R3G3B2;
    afmtTextureFormats[11] = D3DFMT_L16;
    afmtTextureFormats[12] = D3DFMT_A8L8;
    afmtTextureFormats[13] = D3DFMT_A8P8;
    afmtTextureFormats[14] = D3DFMT_R8G8B8;
    afmtTextureFormats[15] = D3DFMT_X8R8G8B8;
    afmtTextureFormats[16] = D3DFMT_X8B8G8R8;
    afmtTextureFormats[17] = D3DFMT_G16R16;
    afmtTextureFormats[18] = D3DFMT_A8R8G8B8;
    afmtTextureFormats[19] = D3DFMT_A8B8G8R8;
    afmtTextureFormats[20] = D3DFMT_A2R10G10B10;
    afmtTextureFormats[21] = D3DFMT_A2B10G10R10;
    afmtTextureFormats[22] = D3DFMT_DXT1;
    afmtTextureFormats[23] = D3DFMT_DXT2;
    afmtTextureFormats[24] = D3DFMT_DXT3;
    afmtTextureFormats[25] = D3DFMT_DXT4;
    afmtTextureFormats[26] = D3DFMT_DXT5;
    afmtTextureFormats[27] = D3DFMT_A16B16G16R16;

    for (unsigned int ifmt = 0; ifmt < 28; ++ifmt)
    {
        const D3DFORMAT fmt = afmtTextureFormats[ifmt];

        if (FAILED(RedGetBackend().IsFormatSupported(pDeviceCombo->AdapterOrdinal,
                                                     (RedFormat)pDeviceCombo->AdapterFormat,
                                                     (RedFormat)pDeviceCombo->BackBufferFormat,
                                                     (RedFormat)fmt, RED_FORMAT_USE_TEXTURE)))
        {
            continue;
        }

        D3DFormat* pTextureFormat = new D3DFormat;
        pTextureFormat->format = fmt;
        pDeviceCombo->TextureFormatList.AddLast(&pTextureFormat->mNode, pTextureFormat);
    }
}

// FUNCTION: SWBF2 0x00716460
void BuildDepthStencilFormatList(D3DDeviceCombo* pDeviceCombo)
{
    D3DFORMAT afmtDepthStencilFormats[6];
    afmtDepthStencilFormats[0] = D3DFMT_D16;
    afmtDepthStencilFormats[1] = D3DFMT_D15S1;
    afmtDepthStencilFormats[2] = D3DFMT_D24X8;
    afmtDepthStencilFormats[3] = D3DFMT_D24S8;
    afmtDepthStencilFormats[4] = D3DFMT_D24X4S4;
    afmtDepthStencilFormats[5] = D3DFMT_D32;

    for (unsigned int ifmt = 0; ifmt < 6; ++ifmt)
    {
        const D3DFORMAT fmt = afmtDepthStencilFormats[ifmt];

        if (DepthBits(fmt) < AppMinDepthBits)
        {
            continue;
        }
        if (StencilBits(fmt) < AppMinStencilBits)
        {
            continue;
        }

        if (FAILED(RedGetBackend().IsFormatSupported(pDeviceCombo->AdapterOrdinal,
                                                     (RedFormat)pDeviceCombo->AdapterFormat,
                                                     (RedFormat)pDeviceCombo->BackBufferFormat,
                                                     (RedFormat)fmt, RED_FORMAT_USE_DEPTHSTENCIL)))
        {
            continue;
        }
        if (FAILED(RedGetBackend().IsFormatSupported(pDeviceCombo->AdapterOrdinal,
                                                     (RedFormat)pDeviceCombo->AdapterFormat,
                                                     (RedFormat)pDeviceCombo->BackBufferFormat,
                                                     (RedFormat)fmt, RED_FORMAT_USE_DEPTHMATCH)))
        {
            continue;
        }

        D3DFormat* pDepthStencilFormat = new D3DFormat;
        pDepthStencilFormat->format = fmt;
        pDeviceCombo->DepthStencilFormatList.AddLast(&pDepthStencilFormat->mNode,
                                                     pDepthStencilFormat);
    }
}

// FUNCTION: SWBF2 0x00716570
void BuildMultiSampleTypeList(D3DDeviceCombo* pDeviceCombo)
{
    D3DMULTISAMPLE_TYPE amsTypeArray[D3DMULTISAMPLE_16_SAMPLES + 1];
    for (int i = 0; i < D3DMULTISAMPLE_16_SAMPLES + 1; ++i)
    {
        amsTypeArray[i] = (D3DMULTISAMPLE_TYPE)i;
    }

    for (unsigned int ims = 0; ims < D3DMULTISAMPLE_16_SAMPLES + 1; ++ims)
    {
        const D3DMULTISAMPLE_TYPE msType = amsTypeArray[ims];
        DWORD dwMSQuality;

        if (FAILED(RedGetBackend().CheckMultiSampleType(pDeviceCombo->AdapterOrdinal,
                                                        (RedFormat)pDeviceCombo->BackBufferFormat,
                                                        pDeviceCombo->IsWindowed,
                                                        (RedMultiSampleType)msType, &dwMSQuality)))
        {
            continue;
        }

        D3DMultisampleType* pMultiSampleType = new D3DMultisampleType;
        pMultiSampleType->MSType = msType;
        D3DMultisampleQuality* pMultiSampleQuality = new D3DMultisampleQuality;
        pMultiSampleQuality->MSQuality = dwMSQuality;

        pDeviceCombo->MultiSampleTypeList.AddLast(&pMultiSampleType->mNode, pMultiSampleType);
        pDeviceCombo->MultiSampleQualityList.AddLast(&pMultiSampleQuality->mNode,
                                                     pMultiSampleQuality);
    }
}

// FUNCTION: SWBF2 0x00716370
void BuildDSMSConflictList(D3DDeviceCombo* pDeviceCombo)
{
    for (PblList<D3DFormat>::Itor idsf = pDeviceCombo->DepthStencilFormatList.Begin();
         idsf != pDeviceCombo->DepthStencilFormatList.End(); ++idsf)
    {
        const D3DFORMAT dsFmt = idsf->format;

        for (PblList<D3DMultisampleType>::Itor ims = pDeviceCombo->MultiSampleTypeList.Begin();
             ims != pDeviceCombo->MultiSampleTypeList.End(); ++ims)
        {
            const D3DMULTISAMPLE_TYPE msType = ims->MSType;

            if (SUCCEEDED(RedGetBackend().CheckMultiSampleType(pDeviceCombo->AdapterOrdinal,
                                                               (RedFormat)dsFmt,
                                                               pDeviceCombo->IsWindowed,
                                                               (RedMultiSampleType)msType, 0)))
            {
                continue;
            }

            D3DDSMSConflict* pDSMSConflict = new D3DDSMSConflict;
            pDSMSConflict->DSFormat = dsFmt;
            pDSMSConflict->MSType = msType;
            pDeviceCombo->DSMSConflictList.Add(&pDSMSConflict->mNode, pDSMSConflict);
        }
    }
}

// FUNCTION: SWBF2 0x007166d0
void BuildPresentIntervalList(D3DDeviceInfo* pDeviceInfo, D3DDeviceCombo* pDeviceCombo)
{
    UINT auiPresentIntervals[6];
    auiPresentIntervals[0] = D3DPRESENT_INTERVAL_IMMEDIATE;
    auiPresentIntervals[1] = D3DPRESENT_INTERVAL_DEFAULT;
    auiPresentIntervals[2] = D3DPRESENT_INTERVAL_ONE;
    auiPresentIntervals[3] = D3DPRESENT_INTERVAL_TWO;
    auiPresentIntervals[4] = D3DPRESENT_INTERVAL_THREE;
    auiPresentIntervals[5] = D3DPRESENT_INTERVAL_FOUR;

    for (unsigned int i = 0; i < 6; ++i)
    {
        const UINT uiInterval = auiPresentIntervals[i];

        if (pDeviceCombo->IsWindowed)
        {
            if (uiInterval == D3DPRESENT_INTERVAL_TWO ||
                uiInterval == D3DPRESENT_INTERVAL_THREE ||
                uiInterval == D3DPRESENT_INTERVAL_FOUR)
            {
                continue;
            }
        }

        if (uiInterval != D3DPRESENT_INTERVAL_DEFAULT &&
            !(pDeviceInfo->Caps.PresentationIntervals & uiInterval))
        {
            continue;
        }

        D3DPresentInterval* pPresentInterval = new D3DPresentInterval;
        pPresentInterval->presentInterval = uiInterval;
        pDeviceCombo->PresentIntervalList.AddLast(&pPresentInterval->mNode, pPresentInterval);
    }
}

// FUNCTION: SWBF2 0x007168a0
void BuildVertexProcessingTypeList(D3DDeviceInfo* pDeviceInfo, D3DDeviceCombo* pDeviceCombo)
{
    if (pDeviceInfo->Caps.DevCaps & D3DDEVCAPS_HWTRANSFORMANDLIGHT)
    {
        if (pDeviceInfo->Caps.DevCaps & D3DDEVCAPS_PUREDEVICE)
        {
            if (ConfirmDeviceCallback == 0 ||
                ConfirmDeviceCallback(&pDeviceInfo->Caps, PURE_HARDWARE_VP,
                                      pDeviceCombo->BackBufferFormat))
            {
                D3DVertexProcessingType* pVertexProcessingType = new D3DVertexProcessingType;
                pVertexProcessingType->vpType = PURE_HARDWARE_VP;
                pDeviceCombo->VertexProcessingTypeList.AddLast(&pVertexProcessingType->mNode,
                                                               pVertexProcessingType);
            }
        }

        if (ConfirmDeviceCallback == 0 ||
            ConfirmDeviceCallback(&pDeviceInfo->Caps, HARDWARE_VP,
                                  pDeviceCombo->BackBufferFormat))
        {
            D3DVertexProcessingType* pVertexProcessingType = new D3DVertexProcessingType;
            pVertexProcessingType->vpType = HARDWARE_VP;
            pDeviceCombo->VertexProcessingTypeList.AddLast(&pVertexProcessingType->mNode,
                                                           pVertexProcessingType);
        }

        if (AppUsesMixedVP)
        {
            if (ConfirmDeviceCallback == 0 ||
                ConfirmDeviceCallback(&pDeviceInfo->Caps, MIXED_VP,
                                      pDeviceCombo->BackBufferFormat))
            {
                D3DVertexProcessingType* pVertexProcessingType = new D3DVertexProcessingType;
                pVertexProcessingType->vpType = MIXED_VP;
                pDeviceCombo->VertexProcessingTypeList.AddLast(&pVertexProcessingType->mNode,
                                                               pVertexProcessingType);
            }
        }
    }

    if (ConfirmDeviceCallback == 0 ||
        ConfirmDeviceCallback(&pDeviceInfo->Caps, SOFTWARE_VP,
                              pDeviceCombo->BackBufferFormat))
    {
        D3DVertexProcessingType* pVertexProcessingType = new D3DVertexProcessingType;
        pVertexProcessingType->vpType = SOFTWARE_VP;
        pDeviceCombo->VertexProcessingTypeList.AddLast(&pVertexProcessingType->mNode,
                                                       pVertexProcessingType);
    }
}

// FUNCTION: SWBF2 0x00716f20
void EnumerateDeviceCombos(D3DDeviceInfo* pDeviceInfo, PblList<D3DFormat>* pAdapterFormatList)
{
    const D3DFORMAT afmtBackBufferFormats[6] = {
        D3DFMT_A8R8G8B8, D3DFMT_X8R8G8B8, D3DFMT_A2R10G10B10,
        D3DFMT_R5G6B5, D3DFMT_A1R5G5B5, D3DFMT_X1R5G5B5
    };

    bool abWindowed[2];
    abWindowed[0] = false;
    abWindowed[1] = true;

    for (PblList<D3DFormat>::Itor iaf = pAdapterFormatList->Begin();
         iaf != pAdapterFormatList->End(); ++iaf)
    {
        const D3DFORMAT adapterFormat = iaf->format;

        for (unsigned int ifmt = 0; ifmt < 6; ++ifmt)
        {
            const D3DFORMAT backBufferFormat = afmtBackBufferFormats[ifmt];

            if (AlphaChannelBits(backBufferFormat) < AppMinAlphaChannelBits)
            {
                continue;
            }

            for (unsigned int iwindowed = 0; iwindowed < 2; ++iwindowed)
            {
                const bool bWindowed = abWindowed[iwindowed];

                if (!bWindowed && AppRequiresWindowed)
                {
                    continue;
                }
                if (bWindowed && AppRequiresFullscreen)
                {
                    continue;
                }

                if (FAILED(RedGetBackend().CheckDeviceType(pDeviceInfo->AdapterOrdinal,
                                                           (RedFormat)adapterFormat,
                                                           (RedFormat)backBufferFormat, bWindowed)))
                {
                    continue;
                }

                D3DDeviceCombo* pDeviceCombo = new D3DDeviceCombo;
                if (pDeviceCombo == 0)
                {
                    return;
                }

                pDeviceCombo->AdapterOrdinal = pDeviceInfo->AdapterOrdinal;
                pDeviceCombo->DevType = pDeviceInfo->DevType;
                pDeviceCombo->AdapterFormat = adapterFormat;
                pDeviceCombo->BackBufferFormat = backBufferFormat;
                pDeviceCombo->IsWindowed = bWindowed;

                BuildTextureFormatList(pDeviceCombo);

                if (AppUsesDepthBuffer)
                {
                    BuildDepthStencilFormatList(pDeviceCombo);
                    if (pDeviceCombo->DepthStencilFormatList.GetCount() == 0)
                    {
                        delete pDeviceCombo;
                        continue;
                    }
                }

                BuildMultiSampleTypeList(pDeviceCombo);
                if (pDeviceCombo->MultiSampleTypeList.GetCount() == 0)
                {
                    delete pDeviceCombo;
                    continue;
                }

                BuildDSMSConflictList(pDeviceCombo);
                BuildVertexProcessingTypeList(pDeviceInfo, pDeviceCombo);
                if (pDeviceCombo->VertexProcessingTypeList.GetCount() == 0)
                {
                    delete pDeviceCombo;
                    continue;
                }

                BuildPresentIntervalList(pDeviceInfo, pDeviceCombo);
                pDeviceInfo->DeviceComboList.Add(&pDeviceCombo->mNode, pDeviceCombo);
            }
        }
    }
}

// FUNCTION: SWBF2 0x00717100
void EnumerateDevices(D3DAdapterInfo* pAdapterInfo, PblList<D3DFormat>* pAdapterFormatList)
{
    D3DDEVTYPE adevTypeArray[1];
    adevTypeArray[0] = D3DDEVTYPE_HAL;
    const unsigned int uiDevTypeArrayCount = sizeof(adevTypeArray) / sizeof(adevTypeArray[0]);

    for (unsigned int iDeviceType = 0; iDeviceType < uiDevTypeArrayCount; ++iDeviceType)
    {
        D3DDeviceInfo* pDeviceInfo = new D3DDeviceInfo;

        if (pDeviceInfo == 0)
        {
            return;
        }

        pDeviceInfo->AdapterOrdinal = pAdapterInfo->AdapterOrdinal;
        pDeviceInfo->DevType = adevTypeArray[iDeviceType];

        if (FAILED(RedGetBackend().GetAdapterCaps(pAdapterInfo->AdapterOrdinal,
                                                  *(RedGpuCaps*)&pDeviceInfo->Caps)))
        {
            delete pDeviceInfo;
            continue;
        }

        EnumerateDeviceCombos(pDeviceInfo, pAdapterFormatList);
        if (pDeviceInfo->DeviceComboList.GetCount() == 0)
        {
            delete pDeviceInfo;
            continue;
        }

        pAdapterInfo->DeviceInfoList.AddLast(&pDeviceInfo->mNode, pDeviceInfo);
    }
}

// FUNCTION: SWBF2 0x00716b80
void Enumerate(unsigned int uiMinColorChannelBits, unsigned int uiMinAlphaChannelBits,
               unsigned int uiMinDepthBits, unsigned int uiMinStencilBits)
{
    PblList<D3DFormat> adapterFormatList;

    AppMinColorChannelBits = uiMinColorChannelBits;
    AppMinAlphaChannelBits = uiMinAlphaChannelBits;
    AppMinDepthBits = uiMinDepthBits;
    AppMinStencilBits = uiMinStencilBits;

    const UINT uiNumAdapters = RedGetBackend().GetAdapterCount();
    for (UINT uiAdapter = 0; uiAdapter < uiNumAdapters; ++uiAdapter)
    {
        D3DAdapterInfo* pAdapterInfo = new D3DAdapterInfo;
        pAdapterInfo->AdapterOrdinal = uiAdapter;
        RedGetBackend().GetAdapterIdentifier(uiAdapter,
                                             (RedGpuAdapterId*)&pAdapterInfo->AdapterIdentifier);

        adapterFormatList.Clear();

        const UINT uiNumAdapterModes =
            RedGetBackend().GetAdapterModeCount(uiAdapter, RED_FMT_X8R8G8B8);
        for (UINT uiMode = 0; uiMode < uiNumAdapterModes; ++uiMode)
        {
            D3DDISPLAYMODE displayMode;
            RedGetBackend().EnumAdapterModes(uiAdapter, RED_FMT_X8R8G8B8, uiMode,
                                             (RedGpuDisplayMode*)&displayMode);

            if (displayMode.Width < AppMinFullscreenWidth)
            {
                continue;
            }
            if (displayMode.Height < AppMinFullscreenHeight)
            {
                continue;
            }
            if (ColorChannelBits(displayMode.Format) < AppMinColorChannelBits)
            {
                continue;
            }

            D3DDisplayMode* pDisplayMode = new D3DDisplayMode;
            pDisplayMode->displayMode = displayMode;

            for (PblList<D3DDisplayMode>::Node* pAt = pAdapterInfo->DisplayModeList.GetFirst();
                 pAt->_pObject != pAdapterInfo->DisplayModeList._head._pObject;
                 pAt = pAt->_pNext)
            {
                const D3DDISPLAYMODE& mode = pAt->_pObject->displayMode;
                if (mode.Width != pDisplayMode->displayMode.Width)
                {
                    if (mode.Width > pDisplayMode->displayMode.Width)
                    {
                        pAdapterInfo->DisplayModeList.AddBefore(pAt, &pDisplayMode->mNode, pDisplayMode);
                        break;
                    }
                    continue;
                }
                if (mode.Height != pDisplayMode->displayMode.Height)
                {
                    if (mode.Height > pDisplayMode->displayMode.Height)
                    {
                        pAdapterInfo->DisplayModeList.AddBefore(pAt, &pDisplayMode->mNode, pDisplayMode);
                        break;
                    }
                    continue;
                }
                if (mode.RefreshRate >= pDisplayMode->displayMode.RefreshRate)
                {
                    pAdapterInfo->DisplayModeList.AddBefore(pAt, &pDisplayMode->mNode, pDisplayMode);
                    break;
                }
            }
            if (pDisplayMode->mNode._pList == 0)
            {
                pAdapterInfo->DisplayModeList.Add(&pDisplayMode->mNode, pDisplayMode);
            }

            bool bFound = false;
            for (PblList<D3DFormat>::Itor it = adapterFormatList.Begin();
                 it != adapterFormatList.End(); ++it)
            {
                if (it->format == pDisplayMode->displayMode.Format)
                {
                    bFound = true;
                    break;
                }
            }
            if (!bFound)
            {
                D3DFormat* pAdapterFormat = new D3DFormat;
                pAdapterFormat->format = displayMode.Format;
                adapterFormatList.Add(&pAdapterFormat->mNode, pAdapterFormat);
            }
        }

        EnumerateDevices(pAdapterInfo, &adapterFormatList);

        if (pAdapterInfo->DeviceInfoList.GetCount() == 0)
        {
            delete pAdapterInfo;
        }
        else
        {
            m_AdapterInfoList.Add(&pAdapterInfo->mNode, pAdapterInfo);
        }
    }

    while (adapterFormatList.GetCount() > 0)
    {
        PblList<D3DFormat>::Node* pNode = adapterFormatList.GetFirst();
        D3DFormat* pFormat = pNode->_pObject;
        adapterFormatList.Remove(pNode);
        delete pFormat;
    }
}

// FUNCTION: SWBF2 0x007171f0
PblList<D3DAdapterInfo>& GetDeviceList()
{
    return m_AdapterInfoList;
}

#ifdef OPENSWBF2_TEST
static void Append(char* pcLine, size_t uSize, const char* pcFormat, unsigned int uiValue)
{
    const size_t uUsed = strlen(pcLine);
    if (uUsed + 1 < uSize)
    {
        _snprintf(pcLine + uUsed, uSize - uUsed - 1, pcFormat, uiValue);
    }
}

template <class TYPE, class FUNC>
static void AppendList(char* pcLine, size_t uSize, const char* pcName, const PblList<TYPE>& rList, FUNC fnValue)
{
    const size_t uUsed = strlen(pcLine);
    if (uUsed + 1 < uSize)
    {
        _snprintf(pcLine + uUsed, uSize - uUsed - 1, " %s=", pcName);
    }
    bool bFirst = true;
    for (typename PblList<TYPE>::Itor it = rList.Begin(); it != rList.End(); ++it)
    {
        Append(pcLine, uSize, bFirst ? "%u" : ",%u", fnValue(*it));
        bFirst = false;
    }
}

static unsigned int FormatOf(const D3DFormat& rFormat)
{
    return (unsigned int)rFormat.format;
}

static unsigned int MSTypeOf(const D3DMultisampleType& rType)
{
    return (unsigned int)rType.MSType;
}

static unsigned int MSQualityOf(const D3DMultisampleQuality& rQuality)
{
    return (unsigned int)rQuality.MSQuality;
}

static unsigned int ConflictOf(const D3DDSMSConflict& rConflict)
{
    return (unsigned int)rConflict.DSFormat * 100u + (unsigned int)rConflict.MSType;
}

static unsigned int VPTypeOf(const D3DVertexProcessingType& rType)
{
    return (unsigned int)rType.vpType;
}

static unsigned int IntervalOf(const D3DPresentInterval& rInterval)
{
    return (unsigned int)rInterval.presentInterval;
}

void DescribeLists(void (*pfnLine)(void* pUser, const char* pcLine), void* pUser)
{
    char acLine[2048];
    memset(acLine, 0, sizeof(acLine));
    Append(acLine, sizeof(acLine), "adapters=%u", (unsigned int)m_AdapterInfoList.GetCount());
    pfnLine(pUser, acLine);
    for (PblList<D3DAdapterInfo>::Itor ia = m_AdapterInfoList.Begin(); ia != m_AdapterInfoList.End(); ++ia)
    {
        memset(acLine, 0, sizeof(acLine));
        Append(acLine, sizeof(acLine), "adapter=%u", (unsigned int)ia->AdapterOrdinal);
        Append(acLine, sizeof(acLine), " modes=%u", (unsigned int)ia->DisplayModeList.GetCount());
        Append(acLine, sizeof(acLine), " devices=%u", (unsigned int)ia->DeviceInfoList.GetCount());
        Append(acLine, sizeof(acLine), " vendor=0x%08X", (unsigned int)ia->AdapterIdentifier.VendorId);
        Append(acLine, sizeof(acLine), " device=0x%08X", (unsigned int)ia->AdapterIdentifier.DeviceId);
        Append(acLine, sizeof(acLine), " name0=%u", (unsigned int)(unsigned char)ia->AdapterIdentifier.DeviceName[0]);
        pfnLine(pUser, acLine);
        for (PblList<D3DDisplayMode>::Itor im = ia->DisplayModeList.Begin(); im != ia->DisplayModeList.End(); ++im)
        {
            memset(acLine, 0, sizeof(acLine));
            Append(acLine, sizeof(acLine), "mode=%u", (unsigned int)im->displayMode.Width);
            Append(acLine, sizeof(acLine), "x%u", (unsigned int)im->displayMode.Height);
            Append(acLine, sizeof(acLine), "@%u", (unsigned int)im->displayMode.RefreshRate);
            Append(acLine, sizeof(acLine), " format=%u", (unsigned int)im->displayMode.Format);
            pfnLine(pUser, acLine);
        }
        for (PblList<D3DDeviceInfo>::Itor id = ia->DeviceInfoList.Begin(); id != ia->DeviceInfoList.End(); ++id)
        {
            memset(acLine, 0, sizeof(acLine));
            Append(acLine, sizeof(acLine), "devtype=%u", (unsigned int)id->DevType);
            Append(acLine, sizeof(acLine), " combos=%u", (unsigned int)id->DeviceComboList.GetCount());
            Append(acLine, sizeof(acLine), " devcaps=0x%08X", (unsigned int)id->Caps.DevCaps);
            Append(acLine, sizeof(acLine), " presentintervals=0x%08X", (unsigned int)id->Caps.PresentationIntervals);
            pfnLine(pUser, acLine);
            for (PblList<D3DDeviceCombo>::Itor ic = id->DeviceComboList.Begin(); ic != id->DeviceComboList.End(); ++ic)
            {
                memset(acLine, 0, sizeof(acLine));
                Append(acLine, sizeof(acLine), "combo windowed=%u", ic->IsWindowed ? 1u : 0u);
                Append(acLine, sizeof(acLine), " adapterformat=%u", (unsigned int)ic->AdapterFormat);
                Append(acLine, sizeof(acLine), " backbuffer=%u", (unsigned int)ic->BackBufferFormat);
                AppendList(acLine, sizeof(acLine), "depth", ic->DepthStencilFormatList, &FormatOf);
                AppendList(acLine, sizeof(acLine), "textures", ic->TextureFormatList, &FormatOf);
                AppendList(acLine, sizeof(acLine), "ms", ic->MultiSampleTypeList, &MSTypeOf);
                AppendList(acLine, sizeof(acLine), "msq", ic->MultiSampleQualityList, &MSQualityOf);
                AppendList(acLine, sizeof(acLine), "conflicts", ic->DSMSConflictList, &ConflictOf);
                AppendList(acLine, sizeof(acLine), "vp", ic->VertexProcessingTypeList, &VPTypeOf);
                AppendList(acLine, sizeof(acLine), "intervals", ic->PresentIntervalList, &IntervalOf);
                pfnLine(pUser, acLine);
            }
        }
    }
}
#endif
}
