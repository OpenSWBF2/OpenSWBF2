#include <stdio.h>

#include "HUDElementVehicleSeating.h"
#include "CameraManager.h"
#include "Character.h"
#include "Controllable.h"
#include "GameObject.h"
#include "NetGame.h"
#include "RedEngineFL/Graphics/RedModel.h"
#include "RedEngineFL/Interface/RedFont.h"
#include "RedEngineFL/Interface/RedInterfaceScreen.h"
#include "RedEngineFL/Util/RedLocalizeDB.h"

static const unsigned int kModel3DHash = 0x1eccdefd /* "Model3D" */;
static const unsigned int kTextHash = 0xbde64e3e /* "Text" */;

// GLOBAL: SWBF2 0x00789bd0
const char* const HUD::ElementVehicleSeating::sMarkerNames[4] = { "Empty", "Self", "Player", "AI" };

// GLOBAL: SWBF2 0x00789b80
const char* const HUD::ElementVehicleSeating::sMarkerTextNames[4] = { "EmptyText", "SelfText", "PlayerText",
                                                                      "AIText" };

// GLOBAL: SWBF2 0x00789b90
const unsigned int HUD::ElementVehicleSeating::sHPNames[16] = {
    0x963caf2a /* "hp_1" */, 0x9b7f89f3 /* "hp_2" */, 0x9fbe9444 /* "hp_3" */, 0x81f9c441 /* "hp_4" */, 0x8538d9f6 /* "hp_5" */, 0x887bff2f /* "hp_6" */, 0x8cbae298 /* "hp_7" */, 0xb4f55f25 /* "hp_8" */,
    0xb0344292 /* "hp_9" */, 0x66f171f7 /* "hp_10" */, 0x62306c40 /* "hp_11" */, 0x6f734a99 /* "hp_12" */, 0x6bb2572e /* "hp_13" */, 0x75f5072b /* "hp_14" */, 0x71341a9c /* "hp_15" */, 0x7c773c45 /* "hp_16" */ };

// FUNCTION: SWBF2 0x0055ca40
HUD::ElementVehicleSeating::Factory::Factory()
    : HUD::ElementGroupPlayer::Factory(0x6A89B43Au /* "VehicleSeating" */)
{
    mName = "VehicleSeating";
}


// FUNCTION: SWBF2 0x0055c940
bool HUD::ElementVehicleSeating::SeatingMarker::SetProperty(const unsigned int uHashID, const void* pValue)
{
    bool bResult = ElementModel3D::SetProperty(uHashID, pValue);
    if (bResult && mSeatingDisplay)
    {
        mSeatingDisplay->Clear();
    }
    return bResult;
}

// FUNCTION: SWBF2 0x0055c970
bool HUD::ElementVehicleSeating::SeatingText::SetProperty(const unsigned int uHashID, const void* pValue)
{
    bool bResult = ElementText::SetProperty(uHashID, pValue);
    if (bResult && mSeatingDisplay)
    {
        mSeatingDisplay->Clear();
    }
    return bResult;
}

// FUNCTION: SWBF2 0x0055c9a0
void* HUD::ElementVehicleSeating::GetParent()
{
    return this;
}




// SYNTHETIC: SWBF2 0x0055cdb0
// HUD::ElementVehicleSeating::`scalar deleting destructor'

// SYNTHETIC: SWBF2 0x0055d8db
// ??_EElementVehicleSeating@HUD@@WBIA@AEPAXI@Z
// FUNCTION: SWBF2 0x0055ce20
HUD::ElementVehicleSeating::~ElementVehicleSeating()
{
}

// FUNCTION: SWBF2 0x0055c8a0
HUD::Item* HUD::ElementVehicleSeating::Factory::CreateItem(const char* const pName, ItemCallback pCallback,
                                                           void* const pUserData)
{
    HUD::Item* pItem = new ElementVehicleSeating(pName, pCallback, pUserData);
    if (pItem)
    {
        return pItem->SetFactory(this);
    }
    return 0;
}

// FUNCTION: SWBF2 0x0055ca90
HUD::ElementVehicleSeating::ElementVehicleSeating(const char* const pName, Factory::ItemCallback pCallback,
                                                  void* const pUserData)
    : HUD::ElementGroupPlayer(*(RedGroupElement*)this, pName, pCallback, pUserData)
{
    mChanged = false;

    const HUD::Item::Factory* pMarkerFactory = HUD::Item::Factory::FindByHashID(kModel3DHash);
    const HUD::Item::Factory* pTextFactory = HUD::Item::Factory::FindByHashID(kTextHash);

    unsigned int i;
    for (i = 0; i < 4; ++i)
    {
        mMarkerTemplates[i].HUD::Item::SetName(sMarkerNames[i]);
        mMarkerTemplates[i].SetDynamicallyAllocated(false);
        mMarkerTemplates[i].SetWriteEnabled(false);
        mMarkerTemplates[i].mSeatingDisplay = this;
        SeatingMarker* pMarker = &mMarkerTemplates[i];
        if (pMarker)
            ((HUD::Item*)pMarker)->SetFactory(pMarkerFactory);

        mMarkerTextTemplate[i].HUD::Item::SetName(sMarkerTextNames[i]);
        mMarkerTextTemplate[i].SetDynamicallyAllocated(false);
        mMarkerTextTemplate[i].SetWriteEnabled(false);
        mMarkerTextTemplate[i].mSeatingDisplay = this;
        SeatingText* pText = &mMarkerTextTemplate[i];
        if (pText)
            ((HUD::Item*)pText)->SetFactory(pTextFactory);
    }

    for (i = 0; i < 10; ++i)
    {
        SeatingMarker* pMarker = &mSeatingMarkers[i];
        pMarker->SetDynamicallyAllocated(false);
        pMarker->SetWriteEnabled(false);
        pMarker->SetFactory(pMarkerFactory);
        RedGroupElement::AddElement(pMarker);

        SeatingText* pText = &mSeatingText[i];
        pText->SetDynamicallyAllocated(false);
        pText->SetWriteEnabled(false);
        pText->SetFactory(pTextFactory);
        RedGroupElement::AddElement(pText);

        mSeatingState[i] = seatingState_None;
    }

    mBackdrop.HUD::Item::SetName("Backdrop");
    mBackdrop.SetDynamicallyAllocated(false);
    mBackdrop.SetWriteEnabled(false);
    mBackdrop.SetFactory(pMarkerFactory);
    RedGroupElement::AddElement(&mBackdrop);

    sSeatingDisplays.AddLast(&mNode);
}

// FUNCTION: SWBF2 0x0055d4b0
void HUD::ElementVehicleSeating::Read(PblConfig& config, Factory::ItemCallback pCallback,
                                      void* const pUserData)
{
    while (!config.IsDone())
    {
        PblConfig::Data data = config.ReadNextData();
        if (config.m_pChunk->PeekNextChildId() == CHUNK_ID('S', 'C', 'O', 'P'))
        {
            bool bFound = false;
            for (unsigned int i = 0; i < 4; ++i)
            {
                if (mMarkerTemplates[i].GetNameHash() == data.GetId())
                {
                    PblConfig scope(config.ReadNextScope(), true);
                    mMarkerTemplates[i].Read(scope, 0, 0);
                    bFound = true;
                    break;
                }
                if (mMarkerTextTemplate[i].GetNameHash() == data.GetId())
                {
                    PblConfig scope(config.ReadNextScope(), true);
                    mMarkerTextTemplate[i].Read(scope, 0, 0);
                    bFound = true;
                    break;
                }
            }

            if (!bFound)
            {
                if (mBackdrop.GetNameHash() == data.GetId())
                {
                    PblConfig scope(config.ReadNextScope(), true);
                    mBackdrop.Read(scope, 0, 0);
                }
                else
                {
                    ReadChild(config, data, pCallback, pUserData);
                }
            }
        }
        else
        {
            ReadData(config, data);
        }
    }

    const PblVector3& vPos = RedGroupElement::GetPosition();
    float fX = vPos.x;
    if (CameraManager::Instance()->GetNumCameras() <= 1)
    {
        fX = ConvertWideScreenX(fX, sViewportWidth, sViewportHeight);
    }
    RedGroupElement::SetPosition(fX, vPos.y, vPos.z);

    PostReadSetup();
}

// FUNCTION: SWBF2 0x0055d6b0
void HUD::ElementVehicleSeating::PostReadSetup()
{
    char buffer[256];
    for (unsigned int i = 0; i < 4; ++i)
    {
        _snprintf(buffer, sizeof(buffer), "%s.%s", GetName(), mMarkerTemplates[i].GetName());
        mMarkerTemplates[i].SetDisplayName(buffer);
        _snprintf(buffer, sizeof(buffer), "%s.%s", GetName(), mMarkerTextTemplate[i].GetName());
        mMarkerTextTemplate[i].SetDisplayName(buffer);
    }
    _snprintf(buffer, sizeof(buffer), "%s.%s", GetName(), mBackdrop.GetName());
    mBackdrop.SetDisplayName(buffer);
}

// FUNCTION: SWBF2 0x0055d7c0
bool HUD::ElementVehicleSeating::ReadData(PblConfig& config, PblConfig::Data& data)
{
    return HUD::ElementGroupPlayer::ReadData(config, data);
}

// FUNCTION: SWBF2 0x0055cf50
void HUD::ElementVehicleSeating::UpdateSeatingState(unsigned int uSeat, SeatingState eState,
                                                    const unsigned short* const pText)
{
    if (mSeatingState[uSeat] == eState)
    {
        return;
    }

    const bool bEnable = eState != seatingState_None;
    PblVector3 vOffset;
    vOffset.x = 0.0f;
    vOffset.y = 0.0f;
    vOffset.z = 0.0f;
    float fTextOffset = 0.0f;
    SeatingMarker& rMarker = mSeatingMarkers[uSeat];
    SeatingText& rText = mSeatingText[uSeat];

    if (bEnable)
    {
        rMarker.HUD::Element::Enable(false);
        rMarker = mMarkerTemplates[eState - 1];
        rMarker.RedInterfaceElement::SetMatrix(mMarkerTemplates[eState - 1].m_mLocal);
        rText.HUD::Element::Enable(false);
        rText.HUD::ElementText::operator=(mMarkerTextTemplate[eState - 1]);
        rText.RedInterfaceElement::SetMatrix(mMarkerTextTemplate[eState - 1].m_mLocal);

        const RedModel* pModel = mBackdrop.GetModel();
        if (pModel)
        {
            PblMatrix mHardpoint;
            if (pModel->GetBoneMatrix(sHPNames[uSeat], mHardpoint))
            {
                float fDepth = mBackdrop.GetDepth();
                fDepth *= RedInterfaceScreen::GetHudModelDepthMultiplier();
                vOffset = mHardpoint.GetTranslation();
                vOffset.x = (1.0f / fDepth) * vOffset.x;
                vOffset.y = -((1.0f / fDepth) * vOffset.y);
            }
        }
        else
        {
            float fY = 0.0f;
            unsigned int i = uSeat;
            while (i > 0)
            {
                --i;
                const RedFont* pFont = mSeatingText[i].GetFont();
                fY -= pFont ? (float)pFont->GetHeight() : 0.0f;
            }
            vOffset.y = fY;
        }

        const RedFont* pFont = mSeatingText[uSeat].GetFont();
        fTextOffset = vOffset.y - (pFont ? (float)pFont->GetHeight() * 0.5f : 0.0f);
    }

    const PblVector3& vMarkerPos = rMarker.RedInterfaceElement::GetPosition();
    rMarker.RedInterfaceElement::SetPosition(
        PblVector3(vMarkerPos.x + vOffset.x, vMarkerPos.y + vOffset.y, vMarkerPos.z + vOffset.z));
    rMarker.RedInterfaceElement::Scale(0.4f, 0.4f);
    rMarker.HUD::Element::Enable(bEnable);

    const PblVector3& vTextPos = rText.RedInterfaceElement::GetPosition();
    rText.RedInterfaceElement::SetPosition(
        PblVector3(vTextPos.x + 0.0f, vTextPos.y + fTextOffset, vTextPos.z + 0.0f));
    rText.HUD::Element::Enable(pText && bEnable);
    rText.RedTextElement::SetText(pText, true);

    mSeatingState[uSeat] = eState;
    mChanged = true;
}

// FUNCTION: SWBF2 0x0055d290
unsigned int HUD::ElementVehicleSeating::UpdateSeatingMarkers(const Character* const pCharacter,
                                                              const GameObject* const pObject)
{
    unsigned int uNumSeats = 0;
    unsigned int uSeat = 0;
    if (pObject)
    {
        for (PblList<Controllable>::Itor itor(pObject->GetControllableList()); (Controllable*)itor; ++itor)
        {
            if (uSeat >= 10)
            {
                return uNumSeats;
            }

            Controllable* pSeat = itor;
            const Controllable* pPilot = pSeat->GetPilot();
            const ControllableClass* pClass = pSeat->GetControllableClass();

            SeatingState eState;
            const Character* pPilotCharacter;
            if (pPilot)
            {
                if (pPilot->GetPlayerId() >= 0)
                {
                    pPilotCharacter = pPilot->mCharacter;
                    eState = pPilotCharacter != pCharacter ? seatingState_Player : seatingState_Self;
                }
                else
                {
                    eState = seatingState_AI;
                    pPilotCharacter = pPilot->mCharacter;
                }
            }
            else
            {
                eState = seatingState_Empty;
                pPilotCharacter = 0;
            }

            const unsigned short* pText;
            if (pClass)
            {
                if (eState != seatingState_Empty && pPilotCharacter)
                {
                    pText = pPilotCharacter->GetName();
                }
                else
                {
                    pText = RedLocalizeDB::Find(pClass->mLocalNameID, true);
                }
            }
            else
            {
                pText = 0;
            }

            UpdateSeatingState(uSeat, eState, pText);
            ++uSeat;
            ++uNumSeats;
        }
        if (uSeat >= 10)
        {
            return uNumSeats;
        }
    }

    for (; uSeat < 10; ++uSeat)
    {
        UpdateSeatingState(uSeat, seatingState_None, 0);
    }
    return uNumSeats;
}

// FUNCTION: SWBF2 0x0055d3c0
void HUD::ElementVehicleSeating::Update(const float fElapsed)
{
    if (mPlayerIndex >= 0)
    {
        unsigned int uNumSeats = 0;
        Character* pCharacter = NetGame::GetLocalPlayer(mPlayerIndex);
        if (pCharacter)
        {
            const Controllable* pControllable = pCharacter->GetControllable();
            const Controllable* pPilot = 0;
            if (pControllable)
            {
                pPilot = pControllable->GetPilot();
            }
            const GameObject* pPilotObject = pPilot ? pPilot->GetGameObject() : 0;
            const GameObject* pVehicle = pControllable ? pControllable->GetGameObject() : 0;
            uNumSeats = UpdateSeatingMarkers(pCharacter, pPilotObject == pVehicle ? 0 : pVehicle);
            if (!uNumSeats)
            {
                mBackdrop.SetModel(0u);
            }
        }
        mBackdrop.HUD::Element::Enable(uNumSeats != 0);
    }
    HUD::Element::Update(fElapsed);
}

// FUNCTION: SWBF2 0x0055d8b0
HUD::ElementVehicleSeating* HUD::ElementVehicleSeating::FindByPlayerIndex(const int playerIndex)
{
    for (PblListSingle::Itor itor(sSeatingDisplays); itor.GetNode() != sSeatingDisplays.GetTerminator(); ++itor)
    {
        ElementVehicleSeating* pDisplay = (ElementVehicleSeating*)(
            itor.GetNode()->GetObjectA(&sSeatingDisplays, offsetof(ElementVehicleSeating, mNode)));
        if (pDisplay->mPlayerIndex == playerIndex)
        {
            return pDisplay;
        }
    }
    return 0;
}

// FUNCTION: SWBF2 0x0055d260
void HUD::ElementVehicleSeating::Clear()
{
    for (unsigned int i = 0; i < 10; ++i)
    {
        UpdateSeatingState(i, seatingState_None, 0);
    }
}

// FUNCTION: SWBF2 0x0055d7a0
bool HUD::ElementVehicleSeating::SetProperty(const unsigned int uHashID, const void* pValue)
{
    return HUD::ElementGroupPlayer::SetProperty(uHashID, pValue);
}

// FUNCTION: SWBF2 0x0055d7b0
bool HUD::ElementVehicleSeating::GetProperty(const unsigned int uHashID, void* pValue)
{
    return HUD::ElementGroupPlayer::GetProperty(uHashID, pValue);
}

// FUNCTION: SWBF2 0x0055d7d0
void HUD::ElementVehicleSeating::WriteData(HUD::File& file, unsigned int uTabs)
{
    float fX;
    if (CameraManager::sInstance->GetNumCameras() > 1)
    {
        fX = RedGroupElement::GetPosition().x;
    }
    else
    {
        fX = HUD::ConvertXForWideScreen(RedGroupElement::GetPosition().x, GetContainerViewWidth(), GetContainerViewHeight());
    }
    const PblVector3& vPosition = RedGroupElement::GetPosition();
    RedGroupElement::SetPosition(fX, vPosition.y, vPosition.z);
    HUD::ElementGroupPlayer::WriteData(file, uTabs);
    mBackdrop.Write(file, uTabs, mBackdrop.GetName());
    for (unsigned int i = 0; i < 4; ++i)
    {
        mMarkerTemplates[i].Write(file, uTabs, mMarkerTemplates[i].GetName());
        mMarkerTextTemplate[i].Write(file, uTabs, mMarkerTextTemplate[i].GetName());
    }
}

// SYNTHETIC: SWBF2 0x00403fe0
// `dynamic initializer for 'HUD::ElementVehicleSeating::sSeatingDisplays''
// SYNTHETIC: SWBF2 0x00768b70
// `dynamic atexit destructor for 'HUD::ElementVehicleSeating::sSeatingDisplays''

// GLOBAL: SWBF2 0x007eba58
// HUD::ElementVehicleSeating::sSeatingDisplays
PblListSingle HUD::ElementVehicleSeating::sSeatingDisplays;
