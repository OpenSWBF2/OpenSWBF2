#include <stdio.h>
#include <string.h>

#include <new>
#include <utility>

#include <RmlUi/Core/Context.h>
#include <RmlUi/Core/Core.h>
#include <RmlUi/Core/DataModelHandle.h>
#include <RmlUi/Core/DataVariable.h>
#include <RmlUi/Core/Element.h>
#include <RmlUi/Core/ElementDocument.h>
#include <RmlUi/Core/Event.h>
#include <RmlUi/Core/EventListener.h>
#include <RmlUi/Core/Factory.h>
#include <RmlUi/Core/FontEffectInstancer.h>
#include <RmlUi/Core/PropertyDefinition.h>
#include <RmlUi/Core/StringUtilities.h>
#include "RmlUiFL/Source/Core/FontEffectBlur.h"
#include "RmlUiFL/Source/Core/FontEngineDefault/FontEngineInterfaceDefault.h"

#include "UiSystem.h"
#include "UiFiles.h"
#include "FLGuiManager.h"
#include "GameState.h"
#include "LuaHelper.h"
#include "RedEngineFL/Graphics/PC/pcDisplayLogic.h"
#include "RedEngineFL/Graphics/PC/pcRedBackendD3D11.h"
#include "RedEngineFL/Graphics/PC/pcRedUiRenderer.h"
#include "RedEngineFL/Memory/RedMemory.h"
#include "RedEngineFL/Util/RedLog.h"

#include <windows.h>

extern HWND hGlobalWnd;

namespace UiSystem
{

namespace
{

const unsigned int kShellState = 0x11E1FC01;
const unsigned int kShellWidth = 800;
const unsigned int kShellHeight = 600;
const int kMaxDocuments = 4;
const int kMaxFocus = 4;
const size_t kNameBytes = 64;
const size_t kMaxDocStem = 40;
const size_t kMaxKey = 40;
const int kMaxEvents = 64;
const char* const kapcEventTypes[] = { "mouseover", "mouseout", "mousemove" };
const char* const kapcFontEffects[] = { "glow", "outline", "shadow" };
const float kMaxBlurPixels = 4.0f;
const char* const kFontFamily = "Arial Black";
const unsigned int kUiHeapSize = 0x1000000;
const int kMaxFontPixels = 160;

int siHeap = -1;

class UiFontEngine : public Rml::FontEngineInterfaceDefault
{
public:
    UiFontEngine() : mbWarned(false)
    {
    }

    Rml::FontFaceHandle GetFontFaceHandle(const Rml::String& kFamily, Rml::Style::FontStyle eStyle,
                                          Rml::Style::FontWeight eWeight, int iSize) override
    {
        if (iSize > kMaxFontPixels)
        {
            if (!mbWarned)
            {
                mbWarned = true;
                LOG(LogRender, Warning, "Ui font size %d px clamped to %d px", iSize, kMaxFontPixels);
            }
            iSize = kMaxFontPixels;
        }
        return Rml::FontEngineInterfaceDefault::GetFontFaceHandle(kFamily, eStyle, eWeight, iSize);
    }

private:
    bool mbWarned;
};

class RefusedFontEffect : public Rml::FontEffectInstancer
{
public:
    RefusedFontEffect() : mbWarned(false)
    {
    }

    Rml::SharedPtr<Rml::FontEffect> InstanceFontEffect(const Rml::String& kName,
                                                       const Rml::PropertyDictionary& kProperties) override
    {
        (void)kProperties;
        if (!mbWarned)
        {
            mbWarned = true;
            LOG(LogRender, Warning, "Ui font-effect %.40s refused: ui files may not use font effects", kName.c_str());
        }
        return Rml::SharedPtr<Rml::FontEffect>();
    }

private:
    bool mbWarned;
};

class CappedBlurEffect : public Rml::FontEffectBlurInstancer
{
public:
    CappedBlurEffect() : mbWarned(false)
    {
    }

    Rml::SharedPtr<Rml::FontEffect> InstanceFontEffect(const Rml::String& kName,
                                                       const Rml::PropertyDictionary& kProperties) override
    {
        const Rml::PropertyDefinition* pDef = GetPropertySpecification().GetProperty("width");
        const Rml::Property* pWidth = pDef ? kProperties.GetProperty(pDef->GetId()) : 0;
        const float fWidth = pWidth ? pWidth->Get<float>() : -1.0f;
        if (!(fWidth >= 1.0f && fWidth <= kMaxBlurPixels))
        {
            if (!mbWarned)
            {
                mbWarned = true;
                LOG(LogRender, Warning, "Ui font-effect blur refused: width must be 1 to %d px", (int)kMaxBlurPixels);
            }
            return Rml::SharedPtr<Rml::FontEffect>();
        }
        return Rml::FontEffectBlurInstancer::InstanceFontEffect(kName, kProperties);
    }

private:
    bool mbWarned;
};

struct UiValue
{
    int iKind;
    double dNumber;
    bool bValue;
    Rml::String kText;
};

typedef Rml::Vector<std::pair<Rml::String, UiValue>> UiRecordData;
typedef Rml::Vector<UiRecordData> UiListData;

struct UiEvent
{
    char acType[16];
    char acId[48];
    float fValueX;
    float fValueY;
};

struct DocData;

class DocListener : public Rml::EventListener
{
public:
    explicit DocListener(DocData* pData) : mpData(pData)
    {
    }

    void ProcessEvent(Rml::Event& kEvent) override;

private:
    DocData* mpData;
};

struct DocData
{
    DocData() : iEventCount(0), bLoaded(false), kListener(this)
    {
    }

    Rml::String kModel;
    Rml::DataModelHandle kHandle;
    Rml::UnorderedMap<Rml::String, UiValue> kValues;
    Rml::UnorderedMap<Rml::String, UiListData> kLists;
    Rml::UnorderedSet<Rml::String> kWarned;
    UiEvent akEvents[kMaxEvents];
    int iEventCount;
    bool bLoaded;
    DocListener kListener;
};

struct Document
{
    Rml::ElementDocument* pDocument;
    DocData* pData;
    char acTable[kNameBytes];
    char aacFocus[kMaxFocus][kNameBytes];
    int iFocusCount;
    bool bShown;
    bool bVisible;
};

class EmptyDefinition : public Rml::VariableDefinition
{
public:
    EmptyDefinition() : Rml::VariableDefinition(Rml::DataVariableType::Scalar)
    {
    }

    bool Get(void* pPtr, Rml::Variant& kVariant) override
    {
        (void)pPtr;
        kVariant = Rml::String();
        return true;
    }

    bool Set(void* pPtr, const Rml::Variant& kVariant) override
    {
        (void)pPtr;
        (void)kVariant;
        return false;
    }

    int Size(void* pPtr) override
    {
        (void)pPtr;
        return 0;
    }

    Rml::DataVariable Child(void* pPtr, const Rml::DataAddressEntry& kAddress) override
    {
        if (kAddress.index < 0 && kAddress.name == "size")
        {
            return Rml::MakeLiteralIntVariable(0);
        }
        return Rml::DataVariable(this, pPtr);
    }
};

EmptyDefinition skEmptyDefinition;

class ScalarDefinition : public Rml::VariableDefinition
{
public:
    ScalarDefinition() : Rml::VariableDefinition(Rml::DataVariableType::Scalar)
    {
    }

    bool Get(void* pPtr, Rml::Variant& kVariant) override
    {
        const UiValue* pValue = static_cast<const UiValue*>(pPtr);
        if (pValue->iKind == UI_NUMBER)
        {
            kVariant = pValue->dNumber;
        }
        else if (pValue->iKind == UI_BOOL)
        {
            kVariant = pValue->bValue;
        }
        else
        {
            kVariant = pValue->kText;
        }
        return true;
    }

    bool Set(void* pPtr, const Rml::Variant& kVariant) override
    {
        (void)pPtr;
        (void)kVariant;
        return false;
    }
};

ScalarDefinition skScalarDefinition;

class RecordDefinition : public Rml::VariableDefinition
{
public:
    RecordDefinition() : Rml::VariableDefinition(Rml::DataVariableType::Struct)
    {
    }

    Rml::DataVariable Child(void* pPtr, const Rml::DataAddressEntry& kAddress) override
    {
        UiRecordData* pRecord = static_cast<UiRecordData*>(pPtr);
        for (size_t i = 0; i < pRecord->size(); ++i)
        {
            if ((*pRecord)[i].first == kAddress.name)
            {
                return Rml::DataVariable(&skScalarDefinition, &(*pRecord)[i].second);
            }
        }
        return Rml::DataVariable(&skEmptyDefinition, pPtr);
    }
};

RecordDefinition skRecordDefinition;

class ListDefinition : public Rml::VariableDefinition
{
public:
    ListDefinition() : Rml::VariableDefinition(Rml::DataVariableType::Array)
    {
    }

    int Size(void* pPtr) override
    {
        return (int)static_cast<UiListData*>(pPtr)->size();
    }

    Rml::DataVariable Child(void* pPtr, const Rml::DataAddressEntry& kAddress) override
    {
        UiListData* pList = static_cast<UiListData*>(pPtr);
        const int iSize = (int)pList->size();
        if (kAddress.index >= 0 && kAddress.index < iSize)
        {
            return Rml::DataVariable(&skRecordDefinition, &(*pList)[kAddress.index]);
        }
        if (kAddress.index < 0 && kAddress.name == "size")
        {
            return Rml::MakeLiteralIntVariable(iSize);
        }
        return Rml::DataVariable();
    }
};

ListDefinition skListDefinition;

class RootDefinition : public Rml::VariableDefinition
{
public:
    RootDefinition() : Rml::VariableDefinition(Rml::DataVariableType::Struct)
    {
    }

    Rml::DataVariable Child(void* pPtr, const Rml::DataAddressEntry& kAddress) override
    {
        DocData* pData = static_cast<DocData*>(pPtr);
        Rml::UnorderedMap<Rml::String, UiListData>::iterator itList = pData->kLists.find(kAddress.name);
        if (itList != pData->kLists.end())
        {
            return Rml::DataVariable(&skListDefinition, &itList->second);
        }
        Rml::UnorderedMap<Rml::String, UiValue>::iterator itValue = pData->kValues.find(kAddress.name);
        if (itValue != pData->kValues.end())
        {
            return Rml::DataVariable(&skScalarDefinition, &itValue->second);
        }
        if (pData->bLoaded && pData->kWarned.insert(kAddress.name).second)
        {
            LOG(LogRender, Warning, "Ui %s: no value v.%s", pData->kModel.c_str(), kAddress.name.c_str());
        }
        return Rml::DataVariable(&skEmptyDefinition, pPtr);
    }
};

RootDefinition skRootDefinition;

float Fraction(float fMouse, float fStart, float fSize)
{
    if (fSize <= 0.0f)
    {
        return 0.0f;
    }
    const float fValue = (fMouse - fStart) / fSize;
    return fValue < 0.0f ? 0.0f : (fValue > 1.0f ? 1.0f : fValue);
}

void DocListener::ProcessEvent(Rml::Event& kEvent)
{
    const Rml::String& kType = kEvent.GetType();
    UiEvent kOut;
    memset(&kOut, 0, sizeof(kOut));
    if (kType.size() >= sizeof(kOut.acType))
    {
        return;
    }
    memcpy(kOut.acType, kType.c_str(), kType.size());
    Rml::Element* pElement = kEvent.GetTargetElement();
    Rml::Element* pTop = pElement ? pElement->GetOwnerDocument() : 0;
    while (pElement && pElement != pTop && pElement->GetId().empty())
    {
        pElement = pElement->GetParentNode();
    }
    if (pElement && !pElement->GetId().empty())
    {
        const Rml::String& kId = pElement->GetId();
        if (kId.size() >= sizeof(kOut.acId))
        {
            return;
        }
        memcpy(kOut.acId, kId.c_str(), kId.size());
        const Rml::Vector2f kOffset = pElement->GetAbsoluteOffset(Rml::BoxArea::Border);
        const Rml::Vector2f kSize = pElement->GetBox().GetSize(Rml::BoxArea::Border);
        kOut.fValueX = Fraction(kEvent.GetParameter<float>("mouse_x", 0.0f), kOffset.x, kSize.x);
        kOut.fValueY = Fraction(kEvent.GetParameter<float>("mouse_y", 0.0f), kOffset.y, kSize.y);
    }
    if (mpData->iEventCount == kMaxEvents)
    {
        memmove(mpData->akEvents, mpData->akEvents + 1, sizeof(UiEvent) * (kMaxEvents - 1));
        mpData->iEventCount = kMaxEvents - 1;
    }
    mpData->akEvents[mpData->iEventCount++] = kOut;
}

Document saDocuments[kMaxDocuments];
UiFiles::FileInterface* spFiles = 0;
UiFiles::SystemInterface* spSystem = 0;
UiFontEngine* spFonts = 0;
RefusedFontEffect* spEffects = 0;
CappedBlurEffect* spBlur = 0;
RedUiRenderer* spRenderer = 0;
Rml::Vector<Rml::byte>* spFont = 0;
Rml::Context* spContext = 0;
bool sbRmlInitialised = false;
bool sbReady = false;
bool sbFailed = false;
DisplayLogic::PresentRect skRect;
unsigned int suiTargetW = 0;
unsigned int suiTargetH = 0;
bool sbHaveRect = false;

bool Visible(const Document& kDoc)
{
    if (!kDoc.pDocument || !kDoc.bShown)
    {
        return false;
    }
    GuiManager* pGui = GuiManager::Instance();
    const char* pcFocus = pGui ? pGui->GetCurrentFocus() : 0;
    if (!pcFocus)
    {
        return false;
    }
    if (strcmp(pcFocus, kDoc.acTable) == 0)
    {
        return true;
    }
    for (int i = 0; i < kDoc.iFocusCount; ++i)
    {
        if (strcmp(pcFocus, kDoc.aacFocus[i]) == 0)
        {
            return true;
        }
    }
    return false;
}

bool AnyVisible()
{
    for (int i = 0; i < kMaxDocuments; ++i)
    {
        if (saDocuments[i].bVisible)
        {
            return true;
        }
    }
    return false;
}

bool SameRect(const DisplayLogic::PresentRect& kA, const DisplayLogic::PresentRect& kB)
{
    return kA.uiLeft == kB.uiLeft && kA.uiTop == kB.uiTop && kA.uiWidth == kB.uiWidth && kA.uiHeight == kB.uiHeight;
}

void DropAll()
{
    spRenderer = 0;
    spEffects = 0;
    spBlur = 0;
    spFonts = 0;
    spSystem = 0;
    spFiles = 0;
    spFont = 0;
    spContext = 0;
    memset(saDocuments, 0, sizeof(saDocuments));
    sbRmlInitialised = false;
    sbReady = false;
    sbHaveRect = false;
    RedSetThrowingHeap(-1);
    if (siHeap >= 0)
    {
        RedDestroyHeap(siHeap);
        siHeap = -1;
    }
}

const char* const kHeapFull = "the Ui heap is full";
const unsigned int kUiShutdownBytes = 0x1000000;

void CloseDocument(Document& kDoc);

void Abandon(const char* pcWhy)
{
    LOG(LogRender, Error, "Ui disabled: %s, using the old screens", pcWhy);
    RedGetBackendD3D11().SetOverlay(0, 0, 0);
    if (spRenderer)
    {
        HeapScope kScope;
        delete spRenderer;
    }
    DropAll();
    sbFailed = true;
}

void CheckRenderer()
{
    if (spRenderer && spRenderer->Failed())
    {
        Abandon("the Ui renderer could not create a GPU resource within its limits");
    }
}

void OverlayCallback(void* pUser, ID3D11Device1* pDevice, ID3D11DeviceContext1* pContext,
                     ID3D11RenderTargetView* pTarget, unsigned int uiWidth, unsigned int uiHeight)
{
    (void)pUser;
    (void)pDevice;
    (void)pContext;
    if (!sbReady || !pTarget || GameState::GetState() != kShellState || !AnyVisible())
    {
        return;
    }
    const DisplayLogic::PresentRect kRect = DisplayLogic::ShellPresentRect(kShellWidth, kShellHeight, uiWidth, uiHeight);
    try
    {
        HeapScope kScope;
        suiTargetW = uiWidth;
        suiTargetH = uiHeight;
        if (!sbHaveRect || !SameRect(kRect, skRect))
        {
            skRect = kRect;
            sbHaveRect = true;
            spContext->SetDimensions(Rml::Vector2i((int)kRect.uiWidth, (int)kRect.uiHeight));
            spContext->SetDensityIndependentPixelRatio((float)kRect.uiHeight / (float)kShellHeight);
            Rml::ReleaseFontResources();
        }
        spRenderer->SetViewport((int)kRect.uiWidth, (int)kRect.uiHeight);
        if (spRenderer->BeginFrame())
        {
            spContext->Render();
            spRenderer->EndFrame(pTarget, (int)kRect.uiLeft, (int)kRect.uiTop);
        }
    }
    catch (const std::bad_alloc&)
    {
        Abandon(kHeapFull);
        return;
    }
    CheckRenderer();
}

bool OverlayActive(void* pUser)
{
    (void)pUser;
    return sbReady && GameState::GetState() == kShellState && AnyVisible();
}

void TearDown()
{
    RedGetBackendD3D11().SetOverlay(0, 0, 0);
    if (siHeap >= 0)
    {
        RedSetThrowingHeap(-1);
        RedRaiseHeapCap(siHeap, kUiHeapSize + kUiShutdownBytes);
        HeapScope kScope;
        if (sbRmlInitialised)
        {
            for (int i = 0; i < kMaxDocuments; ++i)
            {
                if (saDocuments[i].pDocument)
                {
                    CloseDocument(saDocuments[i]);
                }
            }
            if (spContext)
            {
                spContext->Update();
                Rml::RemoveContext(spContext->GetName());
                spContext = 0;
            }
            Rml::Shutdown();
        }
        Rml::SetRenderInterface(0);
        Rml::SetSystemInterface(0);
        Rml::SetFileInterface(0);
        Rml::SetFontEngineInterface(0);
        delete spEffects;
        delete spBlur;
        delete spFonts;
        delete spSystem;
        delete spFiles;
        delete spFont;
        delete spRenderer;
    }
    DropAll();
}

bool Fail(const char* pcWhat)
{
    LOG(LogRender, Error, "Ui disabled: %s", pcWhat);
    TearDown();
    sbFailed = true;
    return false;
}

const char* Initialise(ID3D11Device* pDevice, char* pcWhat, size_t uiWhat)
{
    HeapScope kScope;
    spRenderer = new RedUiRenderer(pDevice);
    if (!*spRenderer)
    {
        return "renderer setup failed";
    }
    spFiles = new UiFiles::FileInterface;
    spSystem = new UiFiles::SystemInterface;
    spFonts = new UiFontEngine;
    Rml::SetFileInterface(spFiles);
    Rml::SetSystemInterface(spSystem);
    Rml::SetRenderInterface(spRenderer);
    Rml::SetFontEngineInterface(spFonts);
    if (!Rml::Initialise())
    {
        return "RmlUi initialise failed";
    }
    sbRmlInitialised = true;
    spEffects = new RefusedFontEffect;
    for (size_t i = 0; i < sizeof(kapcFontEffects) / sizeof(kapcFontEffects[0]); ++i)
    {
        Rml::Factory::RegisterFontEffectInstancer(kapcFontEffects[i], spEffects);
    }
    spBlur = new CappedBlurEffect;
    Rml::Factory::RegisterFontEffectInstancer("blur", spBlur);
    spFont = new Rml::Vector<Rml::byte>;
    const char* pcFont = UiFiles::ReadSystemFont(*spFont);
    if (!pcFont && !Rml::LoadFontFace(Rml::Span<const Rml::byte>(spFont->data(), spFont->size()), kFontFamily,
                                      Rml::Style::FontStyle::Normal))
    {
        pcFont = "RmlUi could not load it";
    }
    if (pcFont)
    {
        _snprintf_s(pcWhat, uiWhat, _TRUNCATE, "Arial Black (%ls) %s, using the old screens",
                    UiFiles::kSystemFontName, pcFont);
        return pcWhat;
    }
    spContext = Rml::CreateContext("shell", Rml::Vector2i((int)kShellWidth, (int)kShellHeight));
    if (!spContext)
    {
        return "RmlUi context failed";
    }
    return 0;
}

bool EnsureInitialised()
{
    if (sbReady)
    {
        return true;
    }
    if (sbFailed)
    {
        return false;
    }
    ID3D11Device* pDevice = RedGetBackendD3D11().GetDevice();
    if (!pDevice)
    {
        return Fail("no Direct3D 11 device");
    }
    siHeap = RedCreateHeap((void*)0x10, (char*)0x10 + kUiHeapSize, 0x10, "Ui");
    if (siHeap < 0)
    {
        return Fail("no heap slot for the Ui heap");
    }
    RedSetThrowingHeap(siHeap);
    char acWhat[128];
    const char* pcWhy = 0;
    try
    {
        pcWhy = Initialise(pDevice, acWhat, sizeof(acWhat));
    }
    catch (const std::bad_alloc&)
    {
        Abandon(kHeapFull);
        return false;
    }
    if (pcWhy)
    {
        return Fail(pcWhy);
    }
    RedGetBackendD3D11().SetOverlay(OverlayCallback, OverlayActive, 0);
    sbReady = true;
    return true;
}

bool DocName(const char* pcDoc)
{
    if (!pcDoc)
    {
        return false;
    }
    const size_t uiLength = strlen(pcDoc);
    if (uiLength < 5 || uiLength > kMaxDocStem + 4 || strcmp(pcDoc + uiLength - 4, ".rml") != 0)
    {
        return false;
    }
    for (size_t i = 0; i < uiLength - 4; ++i)
    {
        const char c = pcDoc[i];
        if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_'))
        {
            return false;
        }
    }
    return true;
}

bool ShortName(const char* pcName)
{
    return pcName && pcName[0] && strlen(pcName) < kNameBytes;
}

Document* Find(int iHandle)
{
    if (iHandle < 1 || iHandle > kMaxDocuments)
    {
        return 0;
    }
    Document* pDoc = &saDocuments[iHandle - 1];
    return pDoc->pDocument ? pDoc : 0;
}

void CloseDocument(Document& kDoc)
{
    for (size_t i = 0; i < sizeof(kapcEventTypes) / sizeof(kapcEventTypes[0]); ++i)
    {
        kDoc.pDocument->RemoveEventListener(kapcEventTypes[i], &kDoc.pData->kListener);
    }
    kDoc.pDocument->Close();
    spContext->RemoveDataModel(kDoc.pData->kModel);
    delete kDoc.pData;
    memset(&kDoc, 0, sizeof(kDoc));
}

void WideToUtf8(const unsigned short* pusText, Rml::String& kOut)
{
    kOut.clear();
    for (int i = 0; i < kMaxTextUnits && pusText[i]; ++i)
    {
        unsigned int uiCode = pusText[i];
        if (uiCode >= 0xD800 && uiCode <= 0xDBFF)
        {
            const unsigned int uiLow = (i + 1 < kMaxTextUnits) ? pusText[i + 1] : 0;
            if (uiLow >= 0xDC00 && uiLow <= 0xDFFF)
            {
                uiCode = 0x10000 + ((uiCode - 0xD800) << 10) + (uiLow - 0xDC00);
                ++i;
            }
            else
            {
                uiCode = 0xFFFD;
            }
        }
        else if (uiCode >= 0xDC00 && uiCode <= 0xDFFF)
        {
            uiCode = 0xFFFD;
        }
        kOut += Rml::StringUtilities::ToUTF8((Rml::Character)uiCode);
    }
}

bool SameValue(const UiValue& kA, const UiValue& kB)
{
    if (kA.iKind != kB.iKind)
    {
        return false;
    }
    if (kA.iKind == UI_NUMBER)
    {
        return kA.dNumber == kB.dNumber;
    }
    if (kA.iKind == UI_BOOL)
    {
        return kA.bValue == kB.bValue;
    }
    return kA.kText == kB.kText;
}

bool MakeValue(const UiField& kField, UiValue& kOut)
{
    kOut.iKind = kField.iKind;
    kOut.dNumber = 0.0;
    kOut.bValue = false;
    kOut.kText.clear();
    if (kField.iKind == UI_NUMBER)
    {
        kOut.dNumber = kField.dNumber;
        return true;
    }
    if (kField.iKind == UI_BOOL)
    {
        kOut.bValue = kField.bValue;
        return true;
    }
    if (kField.iKind == UI_TEXT && kField.pusText)
    {
        WideToUtf8(kField.pusText, kOut.kText);
        return true;
    }
    return false;
}

bool SetValue(int iHandle, const char* pcKey, const UiField& kField)
{
    Document* pDoc = Find(iHandle);
    if (!pDoc || !ValidKey(pcKey))
    {
        return false;
    }
    try
    {
        HeapScope kScope;
        UiValue kValue;
        if (!MakeValue(kField, kValue))
        {
            return false;
        }
        DocData* pData = pDoc->pData;
        const Rml::String kKey(pcKey);
        Rml::UnorderedMap<Rml::String, UiValue>::iterator it = pData->kValues.find(kKey);
        if (it != pData->kValues.end() && SameValue(it->second, kValue))
        {
            return true;
        }
        pData->kLists.erase(kKey);
        pData->kValues[kKey] = std::move(kValue);
        pData->kHandle.DirtyVariable("v");
        return true;
    }
    catch (const std::bad_alloc&)
    {
        Abandon(kHeapFull);
        return false;
    }
}

bool SameRecord(const UiRecordData& kA, const UiRecordData& kB)
{
    if (kA.size() != kB.size())
    {
        return false;
    }
    for (size_t i = 0; i < kA.size(); ++i)
    {
        if (kA[i].first != kB[i].first || !SameValue(kA[i].second, kB[i].second))
        {
            return false;
        }
    }
    return true;
}

bool SameList(const UiListData& kA, const UiListData& kB)
{
    if (kA.size() != kB.size())
    {
        return false;
    }
    for (size_t i = 0; i < kA.size(); ++i)
    {
        if (!SameRecord(kA[i], kB[i]))
        {
            return false;
        }
    }
    return true;
}

bool MakeList(const UiRecord* pkRecords, int iRecordCount, UiListData& kList)
{
    if (iRecordCount < 0 || iRecordCount > kMaxRecords || (iRecordCount > 0 && !pkRecords))
    {
        return false;
    }
    kList.resize(iRecordCount);
    for (int i = 0; i < iRecordCount; ++i)
    {
        const UiRecord& kRecord = pkRecords[i];
        if (kRecord.iFieldCount < 0 || kRecord.iFieldCount > kMaxRecordFields)
        {
            return false;
        }
        kList[i].resize(kRecord.iFieldCount);
        for (int j = 0; j < kRecord.iFieldCount; ++j)
        {
            if (!ValidKey(kRecord.akFields[j].pcKey) || !MakeValue(kRecord.akFields[j], kList[i][j].second))
            {
                return false;
            }
            kList[i][j].first = kRecord.akFields[j].pcKey;
        }
    }
    return true;
}

void FeedMouse()
{
    if (!sbReady || !AnyVisible() || !hGlobalWnd)
    {
        return;
    }
    POINT kScreen = { 0, 0 };
    RECT kRc = { 0, 0, 0, 0 };
    if (!GetCursorPos(&kScreen) || !GetClientRect(hGlobalWnd, &kRc))
    {
        return;
    }
    POINT kClient = kScreen;
    ScreenToClient(hGlobalWnd, &kClient);
    const bool bInClient =
        kClient.x >= 0 && kClient.y >= 0 && kClient.x < kRc.right && kClient.y < kRc.bottom;
    int iX = kClient.x;
    int iY = kClient.y;
    DisplayLogic::PresentRect kRect;
    if (sbHaveRect)
    {
        DisplayLogic::MapClientToBackBuffer(kClient.x, kClient.y, (unsigned int)kRc.right, (unsigned int)kRc.bottom,
                                            suiTargetW, suiTargetH, iX, iY);
        kRect = skRect;
    }
    else
    {
        kRect = DisplayLogic::ShellPresentRect(kShellWidth, kShellHeight, (unsigned int)kRc.right,
                                               (unsigned int)kRc.bottom);
    }
    const int iLocalX = iX - (int)kRect.uiLeft;
    const int iLocalY = iY - (int)kRect.uiTop;
    try
    {
        HeapScope kScope;
        if (bInClient && iLocalX >= 0 && iLocalY >= 0 && iLocalX < (int)kRect.uiWidth &&
            iLocalY < (int)kRect.uiHeight)
        {
            spContext->ProcessMouseMove(iLocalX, iLocalY, 0);
        }
        else
        {
            spContext->ProcessMouseLeave();
        }
    }
    catch (const std::bad_alloc&)
    {
        Abandon(kHeapFull);
    }
}

void DispatchEvents()
{
    for (int iDoc = 0; iDoc < kMaxDocuments; ++iDoc)
    {
        Document& kDoc = saDocuments[iDoc];
        if (!kDoc.pData || kDoc.pData->iEventCount == 0)
        {
            continue;
        }
        char acTable[kNameBytes];
        UiEvent akEvents[kMaxEvents];
        const int iCount = kDoc.pData->iEventCount;
        memcpy(acTable, kDoc.acTable, sizeof(acTable));
        memcpy(akEvents, kDoc.pData->akEvents, sizeof(UiEvent) * iCount);
        kDoc.pData->iEventCount = 0;
        for (int i = 0; i < iCount; ++i)
        {
            if (!LuaHelper::CallTableProcWThis(acTable, "OnUiEvent", akEvents[i].acType, akEvents[i].acId,
                                               akEvents[i].fValueX, akEvents[i].fValueY))
            {
                break;
            }
        }
    }
}

}

HeapScope::HeapScope()
{
    mHeap = RedSetCurrentHeap(siHeap);
}

HeapScope::~HeapScope()
{
    RedSetCurrentHeap(mHeap);
}

bool Available()
{
    if (sbFailed || &RedGetBackend() != &RedGetBackendD3D11() || GameState::GetState() != kShellState)
    {
        return false;
    }
    return UiFiles::ResolveRoot() && EnsureInitialised();
}

int Heap()
{
    return siHeap;
}

bool ValidKey(const char* pcKey)
{
    if (!pcKey)
    {
        return false;
    }
    const size_t uiLength = strlen(pcKey);
    if (uiLength < 1 || uiLength > kMaxKey)
    {
        return false;
    }
    for (size_t i = 0; i < uiLength; ++i)
    {
        const char c = pcKey[i];
        if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_'))
        {
            return false;
        }
    }
    return true;
}

int Open(const char* pcDoc, const char* pcTable, const char* const* ppcFocus, int iFocusCount)
{
    if (!Available())
    {
        return 0;
    }
    bool bValid = DocName(pcDoc) && ShortName(pcTable) && iFocusCount >= 0 && iFocusCount <= kMaxFocus &&
                  (iFocusCount == 0 || ppcFocus);
    for (int i = 0; bValid && i < iFocusCount; ++i)
    {
        bValid = ShortName(ppcFocus[i]);
    }
    if (!bValid)
    {
        LOG(LogRender, Warning, "Ui open refused: bad document, table or focus names");
        return 0;
    }
    int iSlot = -1;
    for (int i = 0; i < kMaxDocuments && iSlot < 0; ++i)
    {
        if (!saDocuments[i].pDocument)
        {
            iSlot = i;
        }
    }
    if (iSlot < 0)
    {
        LOG(LogRender, Warning, "Ui open refused %s: %d documents already open", pcDoc, kMaxDocuments);
        return 0;
    }
    Rml::ElementDocument* pDocument = 0;
    DocData* pData = 0;
    try
    {
        HeapScope kScope;
        pData = new DocData;
        pData->kModel.assign(pcDoc, strlen(pcDoc) - 4);
        Rml::DataModelConstructor kConstructor = spContext->CreateDataModel(pData->kModel);
        if (!kConstructor ||
            !kConstructor.BindCustomDataVariable("v", Rml::DataVariable(&skRootDefinition, pData)))
        {
            if (kConstructor)
            {
                spContext->RemoveDataModel(pData->kModel);
            }
            delete pData;
            LOG(LogRender, Warning, "Ui open refused %s: data model not created", pcDoc);
            return 0;
        }
        pData->kHandle = kConstructor.GetModelHandle();
        spFiles->ExpectDocument(true);
        pDocument = spContext->LoadDocument(pcDoc);
        spFiles->ExpectDocument(false);
        if (!pDocument)
        {
            spContext->RemoveDataModel(pData->kModel);
            delete pData;
            return 0;
        }
        pData->bLoaded = true;
        for (size_t i = 0; i < sizeof(kapcEventTypes) / sizeof(kapcEventTypes[0]); ++i)
        {
            pDocument->AddEventListener(kapcEventTypes[i], &pData->kListener);
        }
    }
    catch (const std::bad_alloc&)
    {
        Abandon(kHeapFull);
        return 0;
    }
    Document& kDoc = saDocuments[iSlot];
    memset(&kDoc, 0, sizeof(kDoc));
    kDoc.pDocument = pDocument;
    kDoc.pData = pData;
    memcpy(kDoc.acTable, pcTable, strlen(pcTable) + 1);
    for (int i = 0; i < iFocusCount; ++i)
    {
        memcpy(kDoc.aacFocus[i], ppcFocus[i], strlen(ppcFocus[i]) + 1);
    }
    kDoc.iFocusCount = iFocusCount;
    return iSlot + 1;
}

void Close(int iHandle)
{
    Document* pDoc = Find(iHandle);
    if (!pDoc)
    {
        return;
    }
    try
    {
        HeapScope kScope;
        CloseDocument(*pDoc);
    }
    catch (const std::bad_alloc&)
    {
        Abandon(kHeapFull);
    }
}

void Show(int iHandle, bool bShow)
{
    Document* pDoc = Find(iHandle);
    if (pDoc)
    {
        pDoc->bShown = bShow;
    }
}

bool SetNumber(int iHandle, const char* pcKey, double dValue)
{
    UiField kField = { pcKey, UI_NUMBER, dValue, false, 0 };
    return SetValue(iHandle, pcKey, kField);
}

bool SetBool(int iHandle, const char* pcKey, bool bValue)
{
    UiField kField = { pcKey, UI_BOOL, 0.0, bValue, 0 };
    return SetValue(iHandle, pcKey, kField);
}

bool SetText(int iHandle, const char* pcKey, const unsigned short* pusText)
{
    UiField kField = { pcKey, UI_TEXT, 0.0, false, pusText };
    return SetValue(iHandle, pcKey, kField);
}

bool SetList(int iHandle, const char* pcKey, const UiRecord* pkRecords, int iRecordCount)
{
    Document* pDoc = Find(iHandle);
    if (!pDoc || !ValidKey(pcKey))
    {
        return false;
    }
    try
    {
        HeapScope kScope;
        UiListData kList;
        const bool bValid = MakeList(pkRecords, iRecordCount, kList);
        if (!bValid)
        {
            kList.clear();
        }
        DocData* pData = pDoc->pData;
        const Rml::String kKey(pcKey);
        Rml::UnorderedMap<Rml::String, UiListData>::iterator it = pData->kLists.find(kKey);
        if (it != pData->kLists.end() && SameList(it->second, kList))
        {
            return bValid;
        }
        pData->kValues.erase(kKey);
        pData->kLists[kKey] = std::move(kList);
        pData->kHandle.DirtyVariable("v");
        return bValid;
    }
    catch (const std::bad_alloc&)
    {
        Abandon(kHeapFull);
        return false;
    }
}

void BeginFrame()
{
    FeedMouse();
    DispatchEvents();
}

void Update(float fDeltaTime)
{
    (void)fDeltaTime;
    if (!sbReady)
    {
        return;
    }
    try
    {
        HeapScope kScope;
        for (int i = 0; i < kMaxDocuments; ++i)
        {
            Document& kDoc = saDocuments[i];
            if (!kDoc.pDocument)
            {
                continue;
            }
            const bool bVisible = Visible(kDoc);
            if (bVisible != kDoc.bVisible)
            {
                if (bVisible)
                {
                    kDoc.pDocument->Show(Rml::ModalFlag::None, Rml::FocusFlag::None);
                }
                else
                {
                    kDoc.pDocument->Hide();
                }
                kDoc.bVisible = bVisible;
            }
        }
        spContext->Update();
    }
    catch (const std::bad_alloc&)
    {
        Abandon(kHeapFull);
        return;
    }
    CheckRenderer();
}

void ReleaseShell()
{
    if (!sbReady)
    {
        return;
    }
    try
    {
        HeapScope kScope;
        for (int i = 0; i < kMaxDocuments; ++i)
        {
            if (saDocuments[i].pDocument)
            {
                CloseDocument(saDocuments[i]);
            }
        }
        spContext->Update();
        Rml::ReleaseTextures();
        Rml::ReleaseFontResources();
        sbHaveRect = false;
    }
    catch (const std::bad_alloc&)
    {
        Abandon(kHeapFull);
        return;
    }
    CheckRenderer();
}

void Shutdown()
{
    if (!sbReady)
    {
        return;
    }
    TearDown();
}

}

namespace
{

const size_t kFtHeader = 16;

}

extern "C" void* OpenSWBF2FtMalloc(size_t uiSize)
{
    const int iHeap = UiSystem::Heap();
    if (iHeap < 0 || uiSize > (size_t)-1 - kFtHeader)
    {
        return 0;
    }
    char* pcBlock = (char*)RedAllocFromHeap(iHeap, uiSize + kFtHeader, 0);
    if (!pcBlock)
    {
        return 0;
    }
    memcpy(pcBlock, &uiSize, sizeof(uiSize));
    return pcBlock + kFtHeader;
}

extern "C" void OpenSWBF2FtFree(void* pBlock)
{
    if (pBlock)
    {
        RedFreeToHeap(UiSystem::Heap(), (char*)pBlock - kFtHeader, 0);
    }
}

extern "C" void* OpenSWBF2FtCalloc(size_t uiCount, size_t uiSize)
{
    if (uiSize != 0 && uiCount > (size_t)-1 / uiSize)
    {
        return 0;
    }
    void* pBlock = OpenSWBF2FtMalloc(uiCount * uiSize);
    if (pBlock)
    {
        memset(pBlock, 0, uiCount * uiSize);
    }
    return pBlock;
}

extern "C" void* OpenSWBF2FtRealloc(void* pBlock, size_t uiSize)
{
    if (!pBlock)
    {
        return OpenSWBF2FtMalloc(uiSize);
    }
    void* pNew = OpenSWBF2FtMalloc(uiSize);
    if (!pNew)
    {
        return 0;
    }
    size_t uiOld = 0;
    memcpy(&uiOld, (char*)pBlock - kFtHeader, sizeof(uiOld));
    memcpy(pNew, pBlock, uiOld < uiSize ? uiOld : uiSize);
    OpenSWBF2FtFree(pBlock);
    return pNew;
}
