#include <new>
#include <string.h>

#include "HUDManager.h"

#include "RedEngineFL/Application/pc/pcFLRender.h"
#include "RedEngineFL/Interface/RedInterfaceScreen.h"
#include "RedEngineFL/Memory/RedMemory.h"
#include "CameraManager.h"
#include "FLInputManager.h"
#include "GameMemory.h"
#include "HUDBorderedBox.h"
#include "HUDEditor.h"
#include "HUDElement.h"
#include "HUDElementBarBitmap.h"
#include "HUDElementBarSegmented.h"
#include "HUDElementBitmap.h"
#include "HUDElementGroup.h"
#include "HUDElementMap.h"
#include "HUDElementModel3D.h"
#include "HUDElementMultilineText.h"
#include "HUDElementTarget.h"
#include "HUDElementText.h"
#include "HUDElementVehicleSeating.h"
#include "HUDGameEvents.h"
#include "HUDObjectiveList.h"
#include "HUDProceduralBarBitmap.h"
#include "HUDSound.h"
#include "HUDTransformNameMesh.h"
#include "HUDTransformNumberColor.h"
#include "HUDTransformNumberColorBlend.h"
#include "HUDTransformNumberVector3.h"
#include "HUDViewPort.h"
#include "RedEngineFL/Graphics/PC/pcDisplaySettings.h"
#include "RedEngineFL/Util/RedLog.h"

static float ApplyHudReferenceLayout(RedScreenGroupElement* pGroup)
{
    pGroup->m_bHudReferenceLayout = true;
    const float fRes = RedInterfaceScreen::FixHudReferenceScale();
    PblVector3 vPos = pGroup->GetPosition();
    pGroup->SetMatrixPosScale(vPos.x, vPos.y, fRes, fRes);
    return fRes;
}

// FUNCTION: SWBF2 0x00565060
void AdjustScreenGroupAspect(RedScreenGroupElement* pGroup)
{
    const float fRes = ApplyHudReferenceLayout(pGroup);
    const float fHeight = (float)(int)RedInterfaceScreen::GetScreenHeight();
    const float fStretch = 0.75f * (float)(int)RedInterfaceScreen::GetScreenWidth() / fHeight;
    PblVector3 vPos = pGroup->GetPosition();
    pGroup->SetMatrixPosScale(vPos.x, fHeight * 0.5f * (1.0f - 1.0f / fStretch), fRes,
                              fRes / fStretch);
}

#pragma warning(disable : 4316)

// FUNCTION: SWBF2 0x00564cf0
HUD::Item* HUD::Manager::ConfigFile::Factory::CreateItem(const char* const pName, ItemCallback pCallback,
                                                         void* const pUserData)
{
    HUD::Item* pItem = new ConfigFile(pName, pCallback, pUserData);
    if (pItem)
    {
        return pItem->SetFactory(this);
    }
    return 0;
}

// FUNCTION: SWBF2 0x00564d80
bool HUD::Manager::ConfigFile::SetProperty(const unsigned int uHashID, const void* pValue)
{
    return false;
}

// FUNCTION: SWBF2 0x00564d90
bool HUD::Manager::ConfigFile::GetProperty(const unsigned int uHashID, void* pValue)
{
    return false;
}

// FUNCTION: SWBF2 0x00564da0
const char* HUD::Manager::ConfigFile::PropertyTranslateEnum(const unsigned int uHashID, const unsigned int uValue)
{
    return 0;
}

// GLOBAL: SWBF2 0x007e6988
char* gSplitModes[2] = { "Horizontal", "Vertical" };

// FUNCTION: SWBF2 0x00564db0
bool HUD::Manager::ConfigFile::ReadData(PblConfig& config, PblConfig::Data& data)
{
    switch (data.GetId())
    {
    case 0x70e37eec: /* "SplitMode" */
    {
        int iNumArgs = data.GetNumArgs();
        if (iNumArgs < 0)
        {
            iNumArgs = 0;
        }
        else if (iNumArgs > 2)
        {
            iNumArgs = 2;
        }
        mNumSupportedSplitModes = 0;
        for (unsigned int i = 0; i < iNumArgs; ++i)
        {

            const char* pName = (const char*)data.m_auiArgs + data.m_auiArgs[i];
            unsigned int uMode = TranslateString(gSplitModes, 2, pName);
            if (uMode < 2)
            {
                mSupportedSplitModes[mNumSupportedSplitModes++] = uMode;
            }
        }
        return true;
    }
    case 0xaa56e310: /* "Viewports" */
    {
        int iNumArgs = data.GetNumArgs();
        if (iNumArgs < 0)
        {
            iNumArgs = 0;
        }
        else if (iNumArgs > 4)
        {
            iNumArgs = 4;
        }
        mNumSupportedViewPorts = 0;
        for (unsigned int i = 0; i < iNumArgs; ++i)
        {
            mSupportedViewPorts[mNumSupportedViewPorts++] = (unsigned int)data.GetFloatArg(i);
        }
        return true;
    }
    case 0xf5dc47f6: /* "Widescreen" */
        mWidescreen = data.GetFloatArg(0) != 0.0f;
        mWidescreenSet = true;
        return true;
    }
    return false;
}

// FUNCTION: SWBF2 0x00564ed0
void HUD::Manager::ConfigFile::PostReadSetup()
{
}

// FUNCTION: SWBF2 0x00564ee0
void HUD::Manager::ConfigFile::WriteData(HUD::File& file, unsigned int uTabs)
{
    if (mNumSupportedSplitModes)
    {
        file.WriteTabs(uTabs);
        file.WriteString("SplitMode(");
        for (unsigned int i = 0; i < mNumSupportedSplitModes; ++i)
        {
            file.WriteStringf("\"%s\"", gSplitModes[mSupportedSplitModes[i]]);
            if (i < mNumSupportedViewPorts - 1)
            {
                file.WriteString(", ");
            }
        }
        file.WriteString(")\n\n");
    }
    if (mNumSupportedViewPorts)
    {
        file.WriteTabs(uTabs);
        file.WriteString("Viewports(");
        for (unsigned int i = 0; i < mNumSupportedViewPorts; ++i)
        {
            file.WriteStringf("%d", mSupportedViewPorts[i]);
            if (i < mNumSupportedViewPorts - 1)
            {
                file.WriteString(", ");
            }
        }
        file.WriteString(")\n\n");
    }
    if (mWidescreenSet)
    {
        file.WriteTabs(uTabs);
        file.WriteStringf("Widescreen(%d)\n\n", mWidescreen);
    }
}

namespace HUD
{
// GLOBAL: SWBF2 0x007e69c8
bool gScreenGroupEditEnabled = true;
// GLOBAL: SWBF2 0x007e69cc
int gEditHeap = -1;
// GLOBAL: SWBF2 0x01e56fbc
void* gEditHeapMem;
// GLOBAL: SWBF2 0x01e573c8
RedScreenGroupElement* gScreenGroup;
// GLOBAL: SWBF2 0x01e573cc
RedScreenGroupElement* gScreenGroupEdit;
}

// GLOBAL: SWBF2 0x01e573c0
HUD::Editor* gEditor;
namespace HUD
{
// GLOBAL: SWBF2 0x01e573c4
int gNumConfigFiles;
}

void HUD::Manager::OpenEditHeap()
{
    if (HUD::gEditHeapMem || __RedDebugHeap == -1)
    {
        return;
    }
    HUD::gEditHeapMem = RedAllocFromHeap(__RedDebugHeap, 0x100000, 0);
    if (HUD::gEditHeapMem)
    {
        HUD::gEditHeap = RedCreateHeap(HUD::gEditHeapMem,
                                       (char*)HUD::gEditHeapMem + 0xFFFFF,
                                       0x10, "HUDEditHeap");
        if (HUD::gEditHeap < 0)
        {
            RedFreeToHeap(__RedDebugHeap, HUD::gEditHeapMem, 0);
            HUD::gEditHeapMem = 0;
            HUD::gEditHeap = -1;
        }
    }
}

static bool sHudScaleLogged;

// FUNCTION: SWBF2 0x00565140
void HUD::Manager::Open()
{
    int iOldHeap = RedSetCurrentHeap(GameMemory::RunTimeHeap);

    new HUD::ElementGroup::Factory;
    new HUD::ElementText::Factory;
    new HUD::ElementBitmap::Factory;
    new HUD::ElementBitmapMasked::Factory;
    new HUD::ElementModel3D::Factory;
    new HUD::ElementMap::Factory;
    new HUD::ElementTarget::Factory;
    new HUD::ElementTarget::Target::Factory;
    new HUD::TransformNumberColor::Factory;
    new HUD::TransformNumberColorBlend::Factory;
    new HUD::TransformNameMesh::Factory;
    new HUD::TransformNumberVector3::Factory;
    new HUD::ObjectiveList::Factory;
    new HUD::BorderedBox::Factory;
    new HUD::ElementMultilineText::Factory;
    new HUD::ElementBarBitmap::Factory;
    new HUD::ProceduralBarBitmap::Factory;
    new HUD::ElementBarSegmented::Factory;
    new HUD::ElementVehicleSeating::Factory;
    new HUD::ViewPort::Factory;
    new HUD::Sound::Factory;
    new HUD::Manager::ConfigFile::Factory;

    gEditor = new HUD::Editor;

    HUD::gScreenGroup = new RedScreenGroupElement[5];
    HUD::gScreenGroupEdit = new RedScreenGroupElement[5];

    HUD::gScreenGroup->SetZOrder(50);
    HUD::gScreenGroup->m_fScreenRelativeX = 0.0f;
    HUD::gScreenGroup->m_fScreenRelativeY = 0.0f;
    HUD::gScreenGroup->Enable(true);
    HUD::gScreenGroup->SetUseSafezone(false);
    HUD::gScreenGroup->m_bUsePerspectiveHack = true;
    HUD::gScreenGroup->AddToRedScreen();

    HUD::gScreenGroupEdit->SetZOrder(50);
    HUD::gScreenGroupEdit->m_fScreenRelativeX = 0.0f;
    HUD::gScreenGroupEdit->m_fScreenRelativeY = 0.0f;
    HUD::gScreenGroupEdit->Enable(HUD::gScreenGroupEditEnabled);
    HUD::gScreenGroupEdit->SetUseSafezone(false);
    HUD::gScreenGroupEdit->m_bUsePerspectiveHack = true;
    HUD::gScreenGroupEdit->AddToRedScreen();

    HUD::gNumConfigFiles = 0;
    sHudScaleLogged = false;
    RedInterfaceScreen::FixHudWidth();

    HUD::GameEvents::Open();

    RedSetCurrentHeap(iOldHeap);
}

// FUNCTION: SWBF2 0x00565740
void HUD::Manager::Close()
{
    int iOldHeap = RedSetCurrentHeap(GameMemory::RunTimeHeap);

    HUD::GameEvents::Close();
    HUD::Item::Factory::DestroyAll();
    HUD::Element::DestroyAll();
    HUD::Transform::DestroyAll();
    HUD::Sound::DestroyAll();
    HUD::EventClass::DestroyAll();
    HUD::Item::sList.Clear();

    HUD::gScreenGroup->Enable(false);
    HUD::gScreenGroup->RemoveFromRedScreen();
    HUD::gScreenGroupEdit->Enable(false);
    HUD::gScreenGroupEdit->RemoveFromRedScreen();

    unsigned int uNumViews = CameraManager::Instance()->m_iNumCam;
    for (unsigned int i = 0; i < uNumViews; ++i)
    {
        const unsigned int uGroup = i + 1;
        HUD::gScreenGroup[uGroup].Enable(false);
        FLRenderer::RemoveInterfaceElement(i, &HUD::gScreenGroup[uGroup]);
        HUD::gScreenGroupEdit[uGroup].Enable(false);
        FLRenderer::RemoveInterfaceElement(i, &HUD::gScreenGroupEdit[uGroup]);
    }

    delete[] HUD::gScreenGroup;
    delete[] HUD::gScreenGroupEdit;
    HUD::gScreenGroup = 0;
    HUD::gScreenGroupEdit = 0;

    delete gEditor;
    gEditor = 0;

    if (HUD::gEditHeapMem)
    {
        RedPurgeHeapHandles(HUD::gEditHeap, "HUDEdit");
        RedDestroyHeap(HUD::gEditHeap);
        RedFreeToHeap(__RedDebugHeap, HUD::gEditHeapMem, 0);
        HUD::gEditHeapMem = 0;
        HUD::gEditHeap = -1;
    }

    RedSetCurrentHeap(iOldHeap);
}

namespace HUD
{
namespace Manager
{

// FUNCTION: SWBF2 0x005658e0
void Update(float fDeltaTime)
{
    float fScale = 1.0f;
    if (gEditor)
    {
        gEditor->Update(FLInputManager::Instance()->GetPlayerJoystick(0), fDeltaTime);
        if (gEditor->mEnabled)
        {
            fScale = 0.0001f;
        }
    }
    HUD::Element::UpdateAll(fScale * fDeltaTime);
}
}
}

// FUNCTION: SWBF2 0x00565c10
bool HUD::Manager::Write()
{
    HUD::File file;
    unsigned int uConfig = 0;
    bool bResult = true;
    for (Element* pElement = Element::GetFirst(); pElement; pElement = Element::GetNext(pElement))
    {
        pElement->RestoreHudLayout();
    }
    for (Item* pItem = Item::GetFirst(); pItem; pItem = Item::GetNext(pItem))
    {
        if ((Item*)gConfigFiles[uConfig] == pItem)
        {
            char acName[0x400];
            _snprintf(acName, sizeof(acName) - 1, "data\\%s.hud", pItem->GetName());
            acName[sizeof(acName) - 1] = 0;
            if (file.IsOpen())
            {
                file.Close();
            }
            if (!file.OpenCreate(acName, false, true, false))
            {
                bResult = false;
                break;
            }
            ++uConfig;
        }
        if (file.IsOpen() && pItem->WriteEnabled())
        {
            pItem->Write(file, 0, 0);
        }
    }
    if (file.IsOpen())
    {
        file.Close();
    }
    for (Element* pElement = Element::GetFirst(); pElement; pElement = Element::GetNext(pElement))
    {
        pElement->ReapplyHudLayout();
    }
    return bResult;
}

static unsigned int sLoadNumViews;

void HUD::Manager::RefreshViewport()
{
    for (Element* pElement = Element::GetFirst(); pElement; pElement = Element::GetNext(pElement))
    {
        pElement->RestoreHudLayout();
    }
    HUD::Element::SetupViewportDimensions(sLoadNumViews, false);
    if (HUD::gScreenGroup && HUD::gScreenGroupEdit)
    {
        for (unsigned int uGroup = 0; uGroup <= sLoadNumViews && uGroup < 5; ++uGroup)
        {
            HUD::gScreenGroup[uGroup].m_fScreenRelativeX = RedInterfaceScreen::GetHudLeftRelative();
            HUD::gScreenGroupEdit[uGroup].m_fScreenRelativeX = RedInterfaceScreen::GetHudLeftRelative();
            AdjustScreenGroupAspect(&HUD::gScreenGroup[uGroup]);
            ApplyHudReferenceLayout(&HUD::gScreenGroupEdit[uGroup]);
        }
    }
    for (Element* pElement = Element::GetFirst(); pElement; pElement = Element::GetNext(pElement))
    {
        pElement->ReapplyHudLayout();
    }
}

// FUNCTION: SWBF2 0x00565950
void HUD::Manager::Load(PblFileChunk& chunk)
{
    PblConfig config(chunk);

    unsigned int uNumViews = CameraManager::Instance()->m_iNumCam;
    sLoadNumViews = uNumViews;
    HUD::Element::SetupViewportDimensions(uNumViews, false);
    unsigned int uGroup = 1;
    for (unsigned int i = 0; i < uNumViews; ++i, ++uGroup)
    {
        if (!HUD::gScreenGroup[uGroup].GetGroup())
        {
            HUD::gScreenGroup[uGroup].SetZOrder(50);
            HUD::gScreenGroup[uGroup].m_fScreenRelativeX = 0.0f;
            HUD::gScreenGroup[uGroup].m_fScreenRelativeY = 0.0f;
            HUD::gScreenGroup[uGroup].Enable(true);
            HUD::gScreenGroup[uGroup].SetUseSafezone(false);
            HUD::gScreenGroup[uGroup].m_bUsePerspectiveHack = true;
            AdjustScreenGroupAspect(&HUD::gScreenGroup[uGroup]);
            FLRenderer::AddInterfaceElement(i, &HUD::gScreenGroup[uGroup], RedInterfaceScreen::LEFT,
                                            RedInterfaceScreen::TOP, false);
        }
        HUD::gScreenGroup[uGroup].m_fScreenRelativeX = RedInterfaceScreen::GetHudLeftRelative();
        if (!HUD::gScreenGroupEdit[uGroup].GetGroup())
        {
            HUD::gScreenGroupEdit[uGroup].SetZOrder(50);
            HUD::gScreenGroupEdit[uGroup].m_fScreenRelativeX = 0.0f;
            HUD::gScreenGroupEdit[uGroup].m_fScreenRelativeY = 0.0f;
            HUD::gScreenGroupEdit[uGroup].Enable(HUD::gScreenGroupEditEnabled);
            HUD::gScreenGroupEdit[uGroup].SetUseSafezone(false);
            HUD::gScreenGroupEdit[uGroup].m_bUsePerspectiveHack = true;
            FLRenderer::AddInterfaceElement(i, &HUD::gScreenGroupEdit[uGroup], RedInterfaceScreen::LEFT,
                                            RedInterfaceScreen::TOP, false);
        }
        HUD::gScreenGroupEdit[uGroup].m_fScreenRelativeX = RedInterfaceScreen::GetHudLeftRelative();
        ApplyHudReferenceLayout(&HUD::gScreenGroupEdit[uGroup]);
    }
    HUD::gScreenGroup->m_fScreenRelativeX = RedInterfaceScreen::GetHudLeftRelative();
    HUD::gScreenGroupEdit->m_fScreenRelativeX = RedInterfaceScreen::GetHudLeftRelative();
    ApplyHudReferenceLayout(HUD::gScreenGroupEdit);
    AdjustScreenGroupAspect(HUD::gScreenGroup);
    if (!sHudScaleLogged)
    {
        sHudScaleLogged = true;
        LOG(LogRender, Inform, "HUD scale %u applied", DisplayCfg::gDisplay.uiHudScale);
        LOG(LogRender, Inform, "HUD width %u applied", RedInterfaceScreen::GetHudWidthPercent());
    }

    while (!config.IsDone())
    {
        PblConfig::Data data = config.ReadNextData();
        unsigned int uId = data.GetId();
        HUD::Item::Factory* pFactory = HUD::Item::Factory::FindByHashID(uId);
        if (!pFactory)
        {
            continue;
        }

        HUD::Item* pItem = pFactory->CreateItem(data.GetNumArgs() ? data.GetStringArg(0) : "Unnamed", 0, 0);
        if (pItem)
        {
            PblConfig scope(config.ReadNextScope(), true);
            pItem->Read(scope, 0, 0);
            if (pFactory->GetType() == HUD::Item::Factory::type_Element)
            {
                ((HUD::Element*)pItem)->ApplyHudLayout();
            }
        }

        if (uId == 0xD4E0C797 /* "FileInfo" */)
        {
            HUD::Manager::ConfigFile* pFile = (HUD::Manager::ConfigFile*)pItem;
            if (!pFile->SplitSupported() || !pFile->ViewportsSupported() || !pFile->Widescreen())
            {
                delete pFile;
                return;
            }
            HUD::gConfigFiles[HUD::gNumConfigFiles++] = pFile;
        }
    }
}

#include "PebbleFL/Common/PblFile.h"
#include "Cloth.h"
#include "CollisionMesh.h"
#include "GameModel.h"
#include "Music.h"
#include "PebbleFL/Common/PblChunk.h"
#include "PebbleFL/Common/PblConfig.h"
#include "PebbleFL/Common/PblHashTable.h"
#include "RedEngineFL/Graphics/RedLight.h"
#include "RedEngineFL/Graphics/RedColor.h"
#include "RedEngineFL/Graphics/RedDirectionalLight.h"
#include "RedEngineFL/Graphics/RedLight.h"
#include "RedEngineFL/Memory/RedMemoryPool.h"
#include "RedEngineFL/Util/ext/basearray.h"
#include "RedEngineFL/Util/RedAnimation.h"
#include "Zephyr/Source/ZephyrAnimBank.h"
#include "Zephyr/Source/ZephyrAnimBankReader.h"
#include "Zephyr/Source/ZephyrAnimJoint.h"
#include "Zephyr/Source/ZephyrCommon.h"
#include "Zephyr/Source/ZephyrFile.h"
#include "Zephyr/Source/ZephyrSkeletonShared.h"
#include "Zephyr/Source/ZephyrSkinReader.h"
#include "Zephyr/Source/ZephyrSkinShared.h"

// FUNCTION: SWBF2 0x00565d30
unsigned int HUD::Objective::GetTextHashID() const
{
    return _textHashID;
}

// GLOBAL: SWBF2 0x01e56fc0
HUD::Manager::ConfigFile* HUD::gConfigFiles[256];
