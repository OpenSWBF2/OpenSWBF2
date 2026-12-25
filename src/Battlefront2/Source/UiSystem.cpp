#include <limits.h>
#include <stdio.h>
#include <string.h>

#include <algorithm>
#include <new>
#include <utility>

#include <RmlUi/Core/ComputedValues.h>
#include <RmlUi/Core/Context.h>
#include <RmlUi/Core/Core.h>
#include <RmlUi/Core/DataModelHandle.h>
#include <RmlUi/Core/DataVariable.h>
#include <RmlUi/Core/Element.h>
#include <RmlUi/Core/ElementDocument.h>
#include <RmlUi/Core/Elements/ElementFormControlInput.h>
#include <RmlUi/Core/Elements/ElementFormControlSelect.h>
#include <RmlUi/Core/ElementInstancer.h>
#include <RmlUi/Core/Event.h>
#include <RmlUi/Core/EventListener.h>
#include <RmlUi/Core/Factory.h>
#include <RmlUi/Core/FontEffectInstancer.h>
#include <RmlUi/Core/FontMetrics.h>
#include <RmlUi/Core/Mesh.h>
#include <RmlUi/Core/MeshUtilities.h>
#include <RmlUi/Core/RenderManager.h>
#include <RmlUi/Core/StringUtilities.h>
#include "RmlUiFL/Source/Core/DataModel.h"
#include "RmlUiFL/Source/Core/FontEngineDefault/FontEngineInterfaceDefault.h"
#include "RmlUiFL/Source/Core/FontEngineDefault/FontFaceHandleDefault.h"

#include "UiSystem.h"
#include "UiBlurEffect.h"
#include "UiFiles.h"
#include "UiFlashy.h"
#include "UiHud.h"
#include "CameraManager.h"
#include "CommandLine.h"
#include "FLGuiManager.h"
#include "GameState.h"
#include "LuaHelper.h"
#include "RedEngineFL/Graphics/PC/pcDisplayLogic.h"
#include "RedEngineFL/Graphics/PC/pcRedBackendD3D11.h"
#include "RedEngineFL/Graphics/PC/pcRedRenderer.h"
#include "RedEngineFL/Graphics/PC/pcRedShader.h"
#include "RedEngineFL/Graphics/PC/pcRedUiRenderer.h"
#include "RedEngineFL/Graphics/PC/pcRedTexture.h"
#include "RedEngineFL/Interface/RedFont.h"
#include "RedEngineFL/Interface/RedInterfaceScreen.h"
#include "RedEngineFL/Interface/RedTextElement.h"
#include "RedEngineFL/input/RedMouse.h"
#include "RedEngineFL/input/pc/pcRedInputManager.h"
#include "RedEngineFL/Memory/RedMemory.h"
#include "RedEngineFL/Util/RedLog.h"

#include <windows.h>

extern HWND hGlobalWnd;

namespace Rml
{
extern float (*font_thinning)(const String& family);
}

namespace UiSystem
{

float DpRatio();

namespace
{

const unsigned int kShellState = 0x11E1FC01;
const unsigned int kMissionState = 0x8FF60339;
const unsigned int kShellWidth = 800;
const unsigned int kShellHeight = 600;
const int kMaxDocuments = 32;
const int kSlotBits = 6;
const int kSlotMask = (1 << kSlotBits) - 1;
const int kGenerationMask = kMaxHandle >> kSlotBits;
static_assert(kMaxDocuments <= kSlotMask, "a handle's slot bits must hold every document slot");
const char* const kapcPopupDocuments[] = { "popup.rml", "ps2_popup.rml" };
const size_t kNameBytes = 64;
const size_t kMaxDocStem = 40;
const size_t kMaxKey = 40;
const int kMaxEvents = 64;
const char* const kapcEventTypes[] = { "mouseover", "mouseout", "mousemove", "mousedown", "click", "dblclick", "dragstart", "drag",
                                       "dragdrop", "dragend", "animationend", "transitionend" };
const size_t kMaxCallText = 47;
const char* const kapcFontEffects[] = { "glow", "outline", "shadow" };
const char* const kFontFamily = "Arial Black";
const char* const kShellFamily = "Arial Black Shell";

struct FontFamily
{
    const char* pcName;
    float fThinning;
};

const FontFamily kaFontFamilies[] = {
    { kFontFamily, 0.04f },
    { "Arial Black Chat", 0.0f },
    { "Arial Black Hud", 0.01f },
    { "Arial Black Hud Small", 0.02f },
    { kShellFamily, 0.02f },
};

float FamilyThinning(const Rml::String& kFamily)
{
    for (const FontFamily& kEntry : kaFontFamilies)
    {
        if (kFamily == kEntry.pcName)
        {
            return kEntry.fThinning;
        }
    }
    return 0.0f;
}
const unsigned int kUiHeapSize = 0x800000 * (unsigned int)sizeof(void*);
const unsigned int kParkedHeapLimit = kUiHeapSize / 4 * 3;
const int kListTextUnitsPerField = 96;
const int kMaxFontPixels = 160;

int siHeap = -1;

const char* const kapcRedFamilies[] = { "gamefont_large", "gamefont_medium", "gamefont_small", "gamefont_tiny" };
const int kMaxRedFaces = 128;
const float kMaxRedScaleX = 4.0f;
const unsigned int kMaxRedPages = 256;

struct RedFace
{
    const char* pcName;
    const RedFont* pFont;
    int iSize;
    int iDp;
    float fDpRatio;
    float fScale;
    float fScaleX;
    int iBase;
    int iVersion;
    Rml::FontMetrics kMetrics;
};

class UiFontEngine : public Rml::FontEngineInterfaceDefault
{
public:
    UiFontEngine() : mbWarned(false), mbFontWarned(false), mbFacesWarned(false), miFaces(0)
    {
    }

    Rml::FontFaceHandle GetFontFaceHandle(const Rml::String& kFamily, Rml::Style::FontStyle eStyle,
                                          Rml::Style::FontWeight eWeight, int iSize) override
    {
        const size_t uMark = kFamily.find("-x");
        const Rml::String kBase = uMark == Rml::String::npos ? kFamily : kFamily.substr(0, uMark);
        float fScaleX = 1.0f;
        if (uMark != Rml::String::npos)
        {
            const char* pcScale = kFamily.c_str() + uMark + 2;
            char* pcEnd = 0;
            fScaleX = strtof(pcScale, &pcEnd);
            if (pcEnd == pcScale || *pcEnd || !(fScaleX > 0.0f) || fScaleX > kMaxRedScaleX)
            {
                return DefaultHandle(kFamily, eStyle, eWeight, iSize);
            }
        }
        for (const char* pcName : kapcRedFamilies)
        {
            if (kBase == pcName)
            {
                const Rml::FontFaceHandle hFace = RedFaceHandle(pcName, iSize, fScaleX);
                return hFace ? hFace : DefaultHandle(kFontFamily, eStyle, eWeight, iSize);
            }
        }
        return DefaultHandle(kFamily, eStyle, eWeight, iSize);
    }

    Rml::FontEffectsHandle PrepareFontEffects(Rml::FontFaceHandle hFace, const Rml::FontEffectList& kEffects) override
    {
        if (Face(hFace))
        {
            return 0;
        }
        return Rml::FontEngineInterfaceDefault::PrepareFontEffects(hFace, kEffects);
    }

    const Rml::FontMetrics& GetFontMetrics(Rml::FontFaceHandle hFace) override
    {
        if (RedFace* pFace = Face(hFace))
        {
            Refresh(*pFace);
            return pFace->kMetrics;
        }
        return Rml::FontEngineInterfaceDefault::GetFontMetrics(hFace);
    }

    int GetStringWidth(Rml::FontFaceHandle hFace, Rml::StringView kString, const Rml::TextShapingContext& kShaping,
                       Rml::Character ePrior) override
    {
        if (RedFace* pFace = Face(hFace))
        {
            Refresh(*pFace);
            return Layout(*pFace, kString, kShaping.letter_spacing, 0, Rml::Vector2f(0.0f, 0.0f),
                          Rml::ColourbPremultiplied(), 0);
        }
        return Rml::FontEngineInterfaceDefault::GetStringWidth(hFace, kString, kShaping, ePrior);
    }

    int GenerateString(Rml::RenderManager& kRender, Rml::FontFaceHandle hFace, Rml::FontEffectsHandle hEffects,
                       Rml::StringView kString, Rml::Vector2f kPosition, Rml::ColourbPremultiplied kColour, float fOpacity,
                       const Rml::TextShapingContext& kShaping, Rml::TexturedMeshList& kMeshes) override
    {
        if (RedFace* pFace = Face(hFace))
        {
            Refresh(*pFace);
            return Layout(*pFace, kString, kShaping.letter_spacing, &kRender, kPosition, kColour, &kMeshes);
        }
        return Rml::FontEngineInterfaceDefault::GenerateString(kRender, hFace, hEffects, kString, kPosition, kColour,
                                                               fOpacity, kShaping, kMeshes);
    }

    int GetVersion(Rml::FontFaceHandle hFace) override
    {
        if (RedFace* pFace = Face(hFace))
        {
            Refresh(*pFace);
            return pFace->iVersion;
        }
        return Rml::FontEngineInterfaceDefault::GetVersion(hFace);
    }

    void ReleaseFontResources() override
    {
        miFaces = 0;
        Rml::FontEngineInterfaceDefault::ReleaseFontResources();
    }

    const char* FaceName(Rml::FontFaceHandle hFace)
    {
        const RedFace* pFace = Face(hFace);
        return pFace ? pFace->pcName : 0;
    }

private:
    Rml::FontFaceHandle DefaultHandle(const Rml::String& kFamily, Rml::Style::FontStyle eStyle,
                                      Rml::Style::FontWeight eWeight, int iSize)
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

    RedFace* Face(Rml::FontFaceHandle hFace)
    {
        const uintptr_t uFirst = (uintptr_t)&maFaces[0];
        const uintptr_t uEnd = (uintptr_t)&maFaces[kMaxRedFaces];
        if (hFace < uFirst || hFace >= uEnd || (hFace - uFirst) % sizeof(RedFace) != 0)
        {
            return 0;
        }
        return (RedFace*)hFace;
    }

    Rml::FontFaceHandle RedFaceHandle(const char* pcName, int iSize, float fScaleX)
    {
        const RedFont* pFont = RedFont::Find(pcName);
        const float fDpRatio = DpRatio();
        if (!pFont || !pFont->GetHeight() || !(fDpRatio > 0.0f) || iSize < 1)
        {
            if (!mbFontWarned)
            {
                mbFontWarned = true;
                LOG(LogRender, Warning, "Ui font %s is not loaded, drawing it with %s", pcName, kFontFamily);
            }
            return 0;
        }
        for (int i = 0; i < miFaces; ++i)
        {
            const RedFace& kFace = maFaces[i];
            if (kFace.pcName == pcName && kFace.iSize == iSize && kFace.fDpRatio == fDpRatio &&
                kFace.fScaleX == fScaleX)
            {
                return (Rml::FontFaceHandle)&maFaces[i];
            }
        }
        const int iSlot = FreeSlot();
        if (iSlot < 0)
        {
            if (!mbFacesWarned)
            {
                mbFacesWarned = true;
                LOG(LogRender, Warning, "Ui font faces over %d in use, %s drawn with %s", kMaxRedFaces, pcName,
                    kFontFamily);
            }
            return 0;
        }
        RedFace& kFace = maFaces[iSlot];
        kFace.iVersion = iSlot < miFaces ? kFace.iVersion + 1 : 0;
        miFaces = iSlot < miFaces ? miFaces : iSlot + 1;
        kFace.pcName = pcName;
        kFace.pFont = 0;
        kFace.iSize = iSize;
        kFace.iDp = (int)((float)iSize / fDpRatio + 0.5f);
        kFace.iDp = kFace.iDp < 1 ? 1 : kFace.iDp;
        kFace.fDpRatio = fDpRatio;
        kFace.fScaleX = fScaleX;
        Bind(kFace, pFont);
        return (Rml::FontFaceHandle)&kFace;
    }

    int FreeSlot()
    {
        if (miFaces < kMaxRedFaces)
        {
            return miFaces;
        }
        bool abUsed[kMaxRedFaces] = {};
        for (int i = 0; i < Rml::GetNumContexts(); ++i)
        {
            if (Rml::Context* pContext = Rml::GetContext(i))
            {
                MarkFaces(pContext->GetRootElement(), abUsed);
            }
        }
        for (int i = 0; i < kMaxRedFaces; ++i)
        {
            if (!abUsed[i])
            {
                return i;
            }
        }
        return -1;
    }

    void MarkFaces(Rml::Element* pElement, bool* pbUsed)
    {
        if (!pElement)
        {
            return;
        }
        if (const RedFace* pFace = Face(pElement->GetFontFaceHandle()))
        {
            pbUsed[pFace - maFaces] = true;
        }
        const int iChildren = pElement->GetNumChildren(true);
        for (int i = 0; i < iChildren; ++i)
        {
            MarkFaces(pElement->GetChild(i), pbUsed);
        }
    }

    void Bind(RedFace& kFace, const RedFont* pFont)
    {
        kFace.pFont = pFont;
        memset(&kFace.kMetrics, 0, sizeof(kFace.kMetrics));
        kFace.kMetrics.size = kFace.iSize;
        if (!pFont || !pFont->GetHeight())
        {
            kFace.pFont = 0;
            kFace.fScale = 0.0f;
            kFace.iBase = 0;
            return;
        }
        const int iHeight = pFont->GetHeight();
        const float fScale = kFace.fDpRatio * (float)kFace.iDp / (float)iHeight;
        kFace.fScale = fScale;
        kFace.iBase = FontBaseline(pFont);
        kFace.kMetrics.ascent = (float)kFace.iBase * fScale;
        kFace.kMetrics.descent = (float)(iHeight - kFace.iBase) * fScale;
        kFace.kMetrics.line_spacing = (float)iHeight * fScale;
        const RedFont::Glyph* pX = pFont->FindGlyph('x');
        kFace.kMetrics.x_height = pX && pX->top < kFace.iBase ? (float)(kFace.iBase - pX->top) * fScale
                                                              : kFace.kMetrics.ascent * 0.5f;
        kFace.kMetrics.underline_position = kFace.kMetrics.descent * 0.5f;
        kFace.kMetrics.underline_thickness = fScale;
        kFace.kMetrics.has_ellipsis = pFont->FindGlyph(0x2026) != 0;
    }

    void Refresh(RedFace& kFace)
    {
        const RedFont* pFont = RedFont::Find(kFace.pcName);
        if (pFont != kFace.pFont)
        {
            Bind(kFace, pFont);
            ++kFace.iVersion;
        }
    }

    void Emit(const RedFace& kFace, const RedFont::Glyph& kGlyph, int iX, float fFitX, float fFit, float fSpacing,
              Rml::RenderManager& kRender, Rml::Vector2f kPosition, Rml::ColourbPremultiplied kColour,
              Rml::TexturedMeshList& kMeshes, int* piMesh)
    {
        const RedFont* pFont = kFace.pFont;
        unsigned int uiPage = kGlyph.texnum;
        if (kGlyph.value >= 0x7fff)
        {
            uiPage = uiPage - 128 + pFont->GetBaseNumTextures();
        }
        if (uiPage >= pFont->GetNumTextures() || uiPage >= kMaxRedPages)
        {
            return;
        }
        if (piMesh[uiPage] < 0)
        {
            const RedTexture* pTexture = pFont->GetTexture((unsigned char)uiPage);
            if (!pTexture)
            {
                return;
            }
            char acSource[16];
            _snprintf_s(acSource, sizeof(acSource), _TRUNCATE, "lvl:#%08x", pTexture->GetName());
            const Rml::Texture kTexture = kRender.LoadTexture(acSource);
            size_t i = 0;
            while (i < kMeshes.size() && !(kMeshes[i].texture == kTexture))
            {
                ++i;
            }
            if (i == kMeshes.size())
            {
                kMeshes.emplace_back();
                kMeshes.back().texture = kTexture;
            }
            piMesh[uiPage] = (int)i;
        }
        const float fScale = kFace.fScale;
        const float fX0 = floorf(kGlyph.left * fFitX + (float)iX + 0.5f);
        const float fX1 = floorf(kGlyph.right * fFitX + (float)iX + 0.5f);
        const float fY0 = floorf(kGlyph.top * fFit + 0.5f) - (float)kFace.iBase;
        const float fY1 = floorf(kGlyph.bottom * fFit + 0.5f) - (float)kFace.iBase;
        const Rml::Vector2f kMin(floorf(kPosition.x + fX0 * fScale + fSpacing + 0.5f),
                                 floorf(kPosition.y + fY0 * fScale + 0.5f));
        const Rml::Vector2f kMax(floorf(kPosition.x + fX1 * fScale + fSpacing + 0.5f),
                                 floorf(kPosition.y + fY1 * fScale + 0.5f));
        if (!(kMax.x > kMin.x) || !(kMax.y > kMin.y))
        {
            return;
        }
        Rml::MeshUtilities::GenerateQuad(kMeshes[(size_t)piMesh[uiPage]].mesh, kMin, kMax - kMin, kColour,
                                         Rml::Vector2f(kGlyph.uLeft, kGlyph.vTop),
                                         Rml::Vector2f(kGlyph.uRight, kGlyph.vBottom));
    }

    int Layout(const RedFace& kFace, Rml::StringView kString, float fLetterSpacing, Rml::RenderManager* pRender,
               Rml::Vector2f kPosition, Rml::ColourbPremultiplied kColour, Rml::TexturedMeshList* pMeshes)
    {
        const RedFont* pFont = kFace.pFont;
        if (!pFont)
        {
            return 0;
        }
        int aiMesh[kMaxRedPages];
        if (pRender)
        {
            for (unsigned int i = 0; i < kMaxRedPages; ++i)
            {
                aiMesh[i] = -1;
            }
        }
        int iX = 0;
        float fSpacing = 0.0f;
        for (Rml::StringIteratorU8 it(kString); it; ++it)
        {
            const unsigned int uiChar = (unsigned int)*it;
            if (uiChar > 0xffffu)
            {
                continue;
            }
            const unsigned short usChar = (unsigned short)uiChar;
            if (const unsigned short* pusText = RedFont::GetGlyphText(usChar))
            {
                for (; *pusText; ++pusText)
                {
                    const RedFont::Glyph* pGlyph = pFont->FindGlyph(*pusText);
                    if (!pGlyph)
                    {
                        continue;
                    }
                    if (pRender && pFont->IsPrintingChar(*pusText))
                    {
                        Emit(kFace, *pGlyph, iX, kFace.fScaleX, 1.0f, fSpacing, *pRender, kPosition, kColour, *pMeshes,
                             aiMesh);
                    }
                    iX += (int)(pGlyph->width * kFace.fScaleX + 0.5f);
                    fSpacing += fLetterSpacing;
                }
                continue;
            }
            const RedFont::Glyph* pGlyph = pFont->FindGlyph(usChar);
            if (!pGlyph)
            {
                continue;
            }
            const float fRatio = pGlyph->bottom > pGlyph->top
                                     ? (float)kFace.iDp / (float)(pGlyph->bottom - pGlyph->top) * 1.2f
                                     : 1.0f;
            const float fFit = fRatio < 1.0f ? fRatio : 1.0f;
            const float fFitX = fFit * kFace.fScaleX;
            if (pRender && pFont->IsPrintingChar(usChar))
            {
                Emit(kFace, *pGlyph, iX, fFitX, fFit, fSpacing, *pRender, kPosition, kColour, *pMeshes, aiMesh);
            }
            iX += (int)(pGlyph->width * fFitX + 0.5f);
            fSpacing += fLetterSpacing;
        }
        const int iWidth = (int)floorf((float)iX * kFace.fScale + fSpacing + 0.5f);
        return iWidth > 0 ? iWidth : 0;
    }

    bool mbWarned;
    bool mbFontWarned;
    bool mbFacesWarned;
    int miFaces;
    RedFace maFaces[kMaxRedFaces];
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
    char acHandler[kMaxCallText + 1];
    int iArgKind;
    double dArg;
    char acArg[kMaxCallText + 1];
};

struct UiChange
{
    char acKey[kMaxKey + 1];
    char acField[kMaxKey + 1];
    int iRecord;
    int iKind;
    double dNumber;
    bool bValue;
    unsigned short ausText[kMaxTextUnits + 1];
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

class ChangeGuard : public Rml::EventListener
{
public:
    explicit ChangeGuard(DocData* pData) : mpData(pData)
    {
    }

    void ProcessEvent(Rml::Event& kEvent) override;

private:
    DocData* mpData;
};

struct ChangeArm
{
    const Rml::Event* pEvent;
    UiValue* pValue;
};

const int kMaxArms = 8;
ChangeArm sakArms[kMaxArms];
int siArms = 0;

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

bool WriteValue(DocData* pData, UiValue* pValue, const Rml::Variant& kVariant);

class ScalarDefinition : public Rml::VariableDefinition
{
public:
    explicit ScalarDefinition(DocData* pData) : Rml::VariableDefinition(Rml::DataVariableType::Scalar), mpData(pData)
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
        return WriteValue(mpData, static_cast<UiValue*>(pPtr), kVariant);
    }

private:
    DocData* mpData;
};

class RecordDefinition : public Rml::VariableDefinition
{
public:
    explicit RecordDefinition(ScalarDefinition* pScalar)
        : Rml::VariableDefinition(Rml::DataVariableType::Struct), mpScalar(pScalar)
    {
    }

    Rml::DataVariable Child(void* pPtr, const Rml::DataAddressEntry& kAddress) override
    {
        UiRecordData* pRecord = static_cast<UiRecordData*>(pPtr);
        for (size_t i = 0; i < pRecord->size(); ++i)
        {
            if ((*pRecord)[i].first == kAddress.name)
            {
                return Rml::DataVariable(mpScalar, &(*pRecord)[i].second);
            }
        }
        return Rml::DataVariable(&skEmptyDefinition, pPtr);
    }

private:
    ScalarDefinition* mpScalar;
};

class ListDefinition : public Rml::VariableDefinition
{
public:
    explicit ListDefinition(RecordDefinition* pRecord)
        : Rml::VariableDefinition(Rml::DataVariableType::Array), mpRecord(pRecord)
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
            return Rml::DataVariable(mpRecord, &(*pList)[kAddress.index]);
        }
        if (kAddress.index < 0 && kAddress.name == "size")
        {
            return Rml::MakeLiteralIntVariable(iSize);
        }
        return Rml::DataVariable();
    }

private:
    RecordDefinition* mpRecord;
};

struct DocData
{
    DocData()
        : iEventCount(0), iChangeCount(0), bLoaded(false), kListener(this), kGuard(this), kScalar(this),
          kRecord(&kScalar), kList(&kRecord)
    {
        acFocus[0] = 0;
    }

    Rml::String kModel;
    Rml::DataModelHandle kHandle;
    Rml::UnorderedMap<Rml::String, UiValue> kValues;
    Rml::UnorderedMap<Rml::String, UiListData> kLists;
    Rml::UnorderedSet<Rml::String> kWarned;
    Rml::UnorderedSet<Rml::String> kStale;
    Rml::UnorderedSet<Rml::String> kWritable;
    UiEvent akEvents[kMaxEvents];
    int iEventCount;
    UiChange akChanges[kMaxEvents];
    int iChangeCount;
    char acFocus[48];
    bool bLoaded;
    DocListener kListener;
    ChangeGuard kGuard;
    ScalarDefinition kScalar;
    RecordDefinition kRecord;
    ListDefinition kList;
};

struct Document
{
    Rml::ElementDocument* pDocument;
    DocData* pData;
    char acTable[kNameBytes];
    int iHandle;
    bool bPopup;
    bool bShown;
    bool bVisible;
    bool bOwnsInput;
    unsigned int uiParkOrder;
    unsigned int uiSerial;
};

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
            return Rml::DataVariable(&pData->kList, &itList->second);
        }
        Rml::UnorderedMap<Rml::String, UiValue>::iterator itValue = pData->kValues.find(kAddress.name);
        if (itValue != pData->kValues.end())
        {
            return Rml::DataVariable(&pData->kScalar, &itValue->second);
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

Rml::Element* IdElement(Rml::Element* pElement)
{
    Rml::Element* pTop = pElement ? pElement->GetOwnerDocument() : 0;
    while (pElement && pElement != pTop && pElement->GetId().empty())
    {
        pElement = pElement->GetParentNode();
    }
    return pElement && !pElement->GetId().empty() ? pElement : 0;
}

UiEvent* QueueEvent(DocData* pData, const Rml::String& kType, Rml::Element* pElement, float fMouseX, float fMouseY)
{
    UiEvent kOut;
    memset(&kOut, 0, sizeof(kOut));
    if (kType.size() >= sizeof(kOut.acType))
    {
        return 0;
    }
    memcpy(kOut.acType, kType.c_str(), kType.size());
    if (pElement)
    {
        const Rml::String& kId = pElement->GetId();
        if (kId.size() >= sizeof(kOut.acId))
        {
            return 0;
        }
        memcpy(kOut.acId, kId.c_str(), kId.size());
        const Rml::Vector2f kOffset = pElement->GetAbsoluteOffset(Rml::BoxArea::Border);
        const Rml::Vector2f kSize = pElement->GetBox().GetSize(Rml::BoxArea::Border);
        kOut.fValueX = Fraction(fMouseX, kOffset.x, kSize.x);
        kOut.fValueY = Fraction(fMouseY, kOffset.y, kSize.y);
    }
    if (pData->iEventCount == kMaxEvents)
    {
        memmove(pData->akEvents, pData->akEvents + 1, sizeof(UiEvent) * (kMaxEvents - 1));
        pData->iEventCount = kMaxEvents - 1;
    }
    pData->akEvents[pData->iEventCount] = kOut;
    return &pData->akEvents[pData->iEventCount++];
}

const int kNoCapture = -1;
int siCaptureSlot = kNoCapture;
int siCaptureHandle = 0;
char sacCaptureId[sizeof(((UiEvent*)0)->acId)];
bool sbPrimaryDown = false;
bool sbDumpPointer = false;
bool sbDumpDown = false;
int siDumpX = 0;
int siDumpY = 0;
int siLastLocalX = 0;
int siLastLocalY = 0;
int siLastWheelZ = 0;
bool sbHaveWheelZ = false;
float sfDumpWheel = 0.0f;
bool sbRmlDown = false;

const int kMaxKeys = 64;
KeyStroke sakKeys[kMaxKeys];
int siKeyCount = 0;
bool sbEscLatch = false;
bool sbAcceptLatch = false;

void QueueKey(unsigned char ucKey, unsigned char ucAscii, unsigned short usFlags)
{
    if (siKeyCount == kMaxKeys)
    {
        memmove(sakKeys, sakKeys + 1, sizeof(KeyStroke) * (kMaxKeys - 1));
        siKeyCount = kMaxKeys - 1;
    }
    KeyStroke& kKey = sakKeys[siKeyCount++];
    kKey.key = ucKey;
    kKey.ascii = ucAscii;
    kKey.flags = usFlags;
}

class KeyQueue : public RedInputEventHandler
{
public:
    KeyQueue() : mbAdded(false)
    {
    }

    void Add()
    {
        if (!mbAdded)
        {
            RedInputEventHandler::AddEventHandler(this);
            mbAdded = true;
        }
    }

    void Remove()
    {
        if (mbAdded)
        {
            RedInputEventHandler::RemoveEventHandler(this);
            mbAdded = false;
        }
        siKeyCount = 0;
        sbEscLatch = false;
        sbAcceptLatch = false;
    }

private:
    void KeyboardEvent(RedInputEventType eType, RedKeyboard*, unsigned char ucKey, unsigned char ucAscii,
                       unsigned short usFlags) override
    {
        if (eType == KEYCHAR)
        {
            QueueKey(ucKey, ucAscii, usFlags);
        }
    }

    bool mbAdded;
};

KeyQueue skKeyQueue;

struct KeyName
{
    const char* pcName;
    unsigned char ucKey;
    Rml::Input::KeyIdentifier eRml;
};

const KeyName kakKeys[] = {
    { "a", DIK_A, Rml::Input::KI_A }, { "b", DIK_B, Rml::Input::KI_B }, { "c", DIK_C, Rml::Input::KI_C },
    { "d", DIK_D, Rml::Input::KI_D }, { "e", DIK_E, Rml::Input::KI_E }, { "f", DIK_F, Rml::Input::KI_F },
    { "g", DIK_G, Rml::Input::KI_G }, { "h", DIK_H, Rml::Input::KI_H }, { "i", DIK_I, Rml::Input::KI_I },
    { "j", DIK_J, Rml::Input::KI_J }, { "k", DIK_K, Rml::Input::KI_K }, { "l", DIK_L, Rml::Input::KI_L },
    { "m", DIK_M, Rml::Input::KI_M }, { "n", DIK_N, Rml::Input::KI_N }, { "o", DIK_O, Rml::Input::KI_O },
    { "p", DIK_P, Rml::Input::KI_P }, { "q", DIK_Q, Rml::Input::KI_Q }, { "r", DIK_R, Rml::Input::KI_R },
    { "s", DIK_S, Rml::Input::KI_S }, { "t", DIK_T, Rml::Input::KI_T }, { "u", DIK_U, Rml::Input::KI_U },
    { "v", DIK_V, Rml::Input::KI_V }, { "w", DIK_W, Rml::Input::KI_W }, { "x", DIK_X, Rml::Input::KI_X },
    { "y", DIK_Y, Rml::Input::KI_Y }, { "z", DIK_Z, Rml::Input::KI_Z }, { "0", DIK_0, Rml::Input::KI_0 },
    { "1", DIK_1, Rml::Input::KI_1 }, { "2", DIK_2, Rml::Input::KI_2 }, { "3", DIK_3, Rml::Input::KI_3 },
    { "4", DIK_4, Rml::Input::KI_4 }, { "5", DIK_5, Rml::Input::KI_5 }, { "6", DIK_6, Rml::Input::KI_6 },
    { "7", DIK_7, Rml::Input::KI_7 }, { "8", DIK_8, Rml::Input::KI_8 }, { "9", DIK_9, Rml::Input::KI_9 },
    { "left", DIK_LEFT, Rml::Input::KI_LEFT }, { "right", DIK_RIGHT, Rml::Input::KI_RIGHT },
    { "up", DIK_UP, Rml::Input::KI_UP }, { "down", DIK_DOWN, Rml::Input::KI_DOWN },
    { "home", DIK_HOME, Rml::Input::KI_HOME }, { "end", DIK_END, Rml::Input::KI_END },
    { "backspace", DIK_BACK, Rml::Input::KI_BACK }, { "delete", DIK_DELETE, Rml::Input::KI_DELETE },
    { "enter", DIK_RETURN, Rml::Input::KI_RETURN },
};

float TakeWheel()
{
    if (gUiDumpDir[0])
    {
        const float fNotches = sfDumpWheel;
        sfDumpWheel = 0.0f;
        return fNotches;
    }
    RedMouse* pMouse = RedInputManager::GetMouse(0);
    if (!pMouse)
    {
        return 0.0f;
    }
    const int iZ = pMouse->m_Z;
    const int iDelta = sbHaveWheelZ ? iZ - siLastWheelZ : 0;
    siLastWheelZ = iZ;
    sbHaveWheelZ = true;
    return (float)-iDelta / (float)WHEEL_DELTA;
}

Rml::ObserverPtr<Rml::Element> skDragRow;
int siDragTo = 0;
float sfDragX = 0.0f;
float sfDragY = 0.0f;

bool IsDragRow(Rml::Element* pElement)
{
    return pElement->IsClassSet("dragrow") && pElement->GetComputedValues().display() != Rml::Style::Display::None;
}

int DragRowIndex(Rml::Element* pRow)
{
    Rml::Element* pParent = pRow->GetParentNode();
    int iIndex = 0;
    for (int i = 0; i < pParent->GetNumChildren(); ++i)
    {
        Rml::Element* pChild = pParent->GetChild(i);
        if (pChild == pRow)
        {
            return iIndex;
        }
        iIndex += IsDragRow(pChild) ? 1 : 0;
    }
    return iIndex;
}

Rml::Element* LayoutDragRows(Rml::Element* pRow, float fMouseY, bool bClear)
{
    Rml::Element* pParent = pRow->GetParentNode();
    const int iFrom = DragRowIndex(pRow);
    const float fHeight = pRow->GetBox().GetSize(Rml::BoxArea::Margin).y;
    int iCount = 0;
    for (int i = 0; i < pParent->GetNumChildren(); ++i)
    {
        iCount += IsDragRow(pParent->GetChild(i)) ? 1 : 0;
    }
    const float fTop = pRow->GetAbsoluteOffset(Rml::BoxArea::Margin).y - (float)iFrom * fHeight;
    int iTo = fHeight > 0.0f ? (int)floorf((fMouseY - fTop) / fHeight) : iFrom;
    iTo = iTo < 0 ? 0 : (iTo >= iCount ? iCount - 1 : iTo);
    int iIndex = 0;
    Rml::Element* pTargetRow = pRow;
    for (int i = 0; i < pParent->GetNumChildren(); ++i)
    {
        Rml::Element* pChild = pParent->GetChild(i);
        if (!IsDragRow(pChild))
        {
            continue;
        }
        const int iRow = iIndex++;
        float fShift = 0.0f;
        if (iRow == iTo)
        {
            pTargetRow = pChild;
        }
        if (pChild == pRow)
        {
            fShift = (float)(iTo - iFrom) * fHeight;
        }
        else if (iFrom < iRow && iRow <= iTo)
        {
            fShift = -fHeight;
        }
        else if (iTo <= iRow && iRow < iFrom)
        {
            fShift = fHeight;
        }
        if (bClear || fShift == 0.0f)
        {
            pChild->RemoveProperty(Rml::PropertyId::Transform);
        }
        else
        {
            pChild->SetProperty(Rml::PropertyId::Transform,
                                Rml::Transform::MakeProperty({Rml::Transforms::TranslateY(fShift, Rml::Unit::PX)}));
        }
    }
    siDragTo = iTo;
    return pTargetRow;
}

void DocListener::ProcessEvent(Rml::Event& kEvent)
{
    if (siCaptureSlot != kNoCapture)
    {
        return;
    }
    Rml::Element* pTarget = kEvent.GetTargetElement();
    const Rml::EventId eId = kEvent.GetId();
    const float fMouseX = kEvent.GetParameter<float>("mouse_x", 0.0f);
    const float fMouseY = kEvent.GetParameter<float>("mouse_y", 0.0f);
    Rml::Element* pDragRow = skDragRow.get();
    if (eId == Rml::EventId::Dragstart && pTarget && pTarget->IsClassSet("dragrow"))
    {
        pTarget->SetProperty(Rml::PropertyId::Width,
                             Rml::Property(pTarget->GetBox().GetSize(Rml::BoxArea::Content).x, Rml::Unit::PX));
        pTarget->SetPseudoClass("dragging", true);
        pTarget->GetOwnerDocument()->SetClass("dragactive", true);
        skDragRow = pTarget->GetObserverPtr();
        siDragTo = DragRowIndex(pTarget);
        sfDragX = fMouseX;
        sfDragY = fMouseY;
        QueueEvent(mpData, "mouseout", pTarget, fMouseX, fMouseY);
        QueueEvent(mpData, "dragstart", pTarget, fMouseX, fMouseY);
        return;
    }
    if (!pDragRow)
    {
        if (eId != Rml::EventId::Drag && eId != Rml::EventId::Dragdrop && eId != Rml::EventId::Dragend)
        {
            QueueEvent(mpData, kEvent.GetType(), IdElement(pTarget), fMouseX, fMouseY);
        }
        return;
    }
    if (eId == Rml::EventId::Drag && pTarget == pDragRow)
    {
        LayoutDragRows(pDragRow, fMouseY, false);
    }
    else if (eId == Rml::EventId::Dragend && pTarget == pDragRow)
    {
        const int iFrom = DragRowIndex(pDragRow);
        Rml::Element* pTo = LayoutDragRows(pDragRow, fMouseY, true);
        pDragRow->RemoveProperty(Rml::PropertyId::Width);
        pDragRow->SetPseudoClass("dragging", false);
        pDragRow->GetOwnerDocument()->SetClass("dragactive", false);
        skDragRow.reset();
        if (siDragTo != iFrom)
        {
            QueueEvent(mpData, "dragdrop", pTo, fMouseX, fMouseY);
        }
        else if (fabsf(fMouseX - sfDragX) <= 4.0f && fabsf(fMouseY - sfDragY) <= 4.0f)
        {
            QueueEvent(mpData, "click", pDragRow, fMouseX, fMouseY);
        }
        QueueEvent(mpData, "dragend", pDragRow, fMouseX, fMouseY);
    }
}

Document saDocuments[kMaxDocuments];
int siGeneration = 0;
UiFiles::FileInterface* spFiles = 0;

class FontHeightBody : public Rml::ElementInstancerGeneric<Rml::ElementDocument>
{
public:
    Rml::ElementPtr InstanceElement(Rml::Element* pParent, const Rml::String& kTag,
                                    const Rml::XMLAttributes& kAttributes) override
    {
        Rml::ElementPtr pBody = Rml::ElementInstancerGeneric<Rml::ElementDocument>::InstanceElement(pParent, kTag, kAttributes);
        for (const char* pcName : kapcRedFamilies)
        {
            const RedFont* pFont = RedFont::Find(pcName);
            char acHeight[16];
            snprintf(acHeight, sizeof(acHeight), "%udp", pFont ? (unsigned int)pFont->GetHeight() : 16u);
            pBody->SetProperty(Rml::String("--") + pcName, acHeight);
        }
        return pBody;
    }
};

UiFiles::SystemInterface* spSystem = 0;
UiFontEngine* spFonts = 0;
float safFaceAscent[kMaxFontPixels + 1];
float safFaceDescent[kMaxFontPixels + 1];
bool sabFaceMetrics[kMaxFontPixels + 1];
float safFaceInk[kMaxFontPixels + 1];
bool sabFaceInk[kMaxFontPixels + 1];
RefusedFontEffect* spEffects = 0;
UiBlurEffectInstancer* spBlur = 0;
Rml::ElementInstancer* spHudQuads = 0;
FontHeightBody* spBody = 0;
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
bool sbDataDirty = false;
float sfDpRatio = 0.0f;
const unsigned int kHudPasses = RedInterfaceScreen::kMirrorPasses;
const char* const kHudContext[kHudPasses] = { "hud", "hudfull", "huddisplay" };
const char* const kHudPassClass[kHudPasses] = { "view", "full", "display" };
const char kHudDocument[] = "hud.rml";
const char kHudStyle[] = "hud.rcss";
Rml::Context* spHudContext[kHudPasses];
Rml::ElementDocument* spHudDocument[kHudPasses];
unsigned int suiHudW[kHudPasses];
unsigned int suiHudH[kHudPasses];
unsigned int suiHudPass = 0;
bool sbHudTried = false;
bool sbInHudPass = false;

const char kLoadTable[] = "loaddisplay";
bool sbLoadScreen = false;

bool UiState()
{
    const unsigned int uiState = GameState::GetState();
    return uiState == kShellState || uiState == kMissionState;
}

float EngineHalfPixel(unsigned int uiPresentHeight)
{
    const unsigned int uiEngineHeight = RedInterfaceScreen::GetScreenHeight();
    if (uiEngineHeight == 0 || uiPresentHeight == 0)
    {
        return 0.5f;
    }
    return 0.5f * (float)uiPresentHeight / (float)uiEngineHeight;
}

DisplayLogic::PresentRect FrameRect(unsigned int uiWidth, unsigned int uiHeight, float& fDpRatio)
{
    if (sbLoadScreen)
    {
        const DisplayLogic::PresentRect kRect = { 0, 0, uiWidth, uiHeight };
        fDpRatio = (float)uiHeight / (float)kShellHeight;
        return kRect;
    }
    if (GameState::GetState() == kShellState)
    {
        const DisplayLogic::PresentRect kRect = DisplayLogic::ShellPresentRect(kShellWidth, kShellHeight, uiWidth, uiHeight);
        fDpRatio = (float)kRect.uiHeight / (float)kShellHeight;
        return kRect;
    }
    const DisplayLogic::PresentRect kRect = { 0, 0, uiWidth, uiHeight };
    fDpRatio = FrameScale();
    return kRect;
}

bool Visible(const Document& kDoc, bool bScreenVisible)
{
    if (!kDoc.pDocument || !kDoc.bShown)
    {
        return false;
    }
    const bool bLoadDocument = strcmp(kDoc.acTable, kLoadTable) == 0;
    if (sbLoadScreen || bLoadDocument)
    {
        return sbLoadScreen && bLoadDocument;
    }
    GuiManager* pGui = GuiManager::Instance();
    if (!pGui)
    {
        return false;
    }
    if (kDoc.bPopup)
    {
        return bScreenVisible && (pGui->IsPopupOpen() || pGui->IsErrorOpen());
    }
    const char* pcScreen = pGui->GetCurrentScreen();
    return pcScreen && strcmp(pcScreen, kDoc.acTable) == 0;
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

bool PopupShown()
{
    for (int i = 0; i < kMaxDocuments; ++i)
    {
        if (saDocuments[i].pDocument && saDocuments[i].bPopup && saDocuments[i].bVisible)
        {
            return true;
        }
    }
    return false;
}

bool ApplyFocus(Document& kDoc)
{
    if (!kDoc.pData->acFocus[0])
    {
        Rml::Element* pFocus = spContext->GetFocusElement();
        if (pFocus && pFocus != kDoc.pDocument && pFocus->GetOwnerDocument() == kDoc.pDocument)
        {
            pFocus->Blur();
        }
        return true;
    }
    if (!kDoc.bPopup && PopupShown())
    {
        return true;
    }
    spContext->Update();
    Rml::Element* pElement = kDoc.pDocument->GetElementById(kDoc.pData->acFocus);
    const bool bWasFocused = pElement && spContext->GetFocusElement() == pElement;
    if (!pElement || !pElement->Focus())
    {
        return false;
    }
    Rml::ElementFormControlInput* pInput = dynamic_cast<Rml::ElementFormControlInput*>(pElement);
    if (pInput && !bWasFocused)
    {
        const Rml::String kType = pInput->GetAttribute<Rml::String>("type", "text");
        if (kType == "text" || kType == "password")
        {
            pInput->SetSelectionRange(INT_MAX, INT_MAX);
        }
    }
    pElement->ScrollIntoView(Rml::ScrollIntoViewOptions(Rml::ScrollAlignment::Nearest, Rml::ScrollAlignment::Nearest,
                                                        Rml::ScrollBehavior::Instant, Rml::ScrollParentage::Closest));
    return true;
}

bool ApplyVisibility()
{
    bool bChanged = false;
    bool bScreenVisible = false;
    bool bPopupHidden = false;
    for (int iPass = 0; iPass < 2; ++iPass)
    {
        const bool bPopupPass = iPass == 1;
        for (int i = 0; i < kMaxDocuments; ++i)
        {
            Document& kDoc = saDocuments[i];
            if (!kDoc.pDocument || kDoc.bPopup != bPopupPass)
            {
                continue;
            }
            const bool bVisible = Visible(kDoc, bScreenVisible);
            if (bVisible && !bPopupPass)
            {
                bScreenVisible = true;
            }
            if (bVisible != kDoc.bVisible)
            {
                if (bVisible)
                {
                    kDoc.pDocument->Show(Rml::ModalFlag::None, Rml::FocusFlag::None);
                }
                else
                {
                    kDoc.pDocument->Hide();
                    bPopupHidden = bPopupHidden || bPopupPass;
                }
                kDoc.bVisible = bVisible;
                bChanged = true;
            }
            if (bVisible && bPopupPass)
            {
                kDoc.pDocument->PullToFront();
            }
        }
    }
    for (int i = 0; bPopupHidden && i < kMaxDocuments; ++i)
    {
        Document& kDoc = saDocuments[i];
        if (kDoc.pDocument && !kDoc.bPopup && kDoc.bVisible && kDoc.pData->acFocus[0])
        {
            ApplyFocus(kDoc);
        }
    }
    return bChanged;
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
    spHudQuads = 0;
    spBody = 0;
    spFonts = 0;
    memset(sabFaceMetrics, 0, sizeof(sabFaceMetrics));
    memset(sabFaceInk, 0, sizeof(sabFaceInk));
    spSystem = 0;
    spFiles = 0;
    spFont = 0;
    spContext = 0;
    UiHud::ForgetElements();
    memset(spHudContext, 0, sizeof(spHudContext));
    memset(spHudDocument, 0, sizeof(spHudDocument));
    memset(suiHudW, 0, sizeof(suiHudW));
    memset(suiHudH, 0, sizeof(suiHudH));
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
const unsigned int kUiShutdownBytes = 0x400000 * (unsigned int)sizeof(void*);

void CloseDocument(Document& kDoc);
void DropParked();

void Abandon(const char* pcWhy)
{
    LOG(LogRender, Error, "Ui disabled: %s, using the old screens", pcWhy);
    if (!sbInHudPass)
    {
        UiHud::Clear();
    }
    RedGetBackendD3D11().SetOverlay(0, 0, 0);
    RedGetBackendD3D11().SetHudPass(0, 0, 0);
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
    if (!sbReady || !pTarget || !UiState() || !AnyVisible())
    {
        return;
    }
    float fDpRatio = 0.0f;
    const DisplayLogic::PresentRect kRect = FrameRect(uiWidth, uiHeight, fDpRatio);
    try
    {
        HeapScope kScope;
        suiTargetW = uiWidth;
        suiTargetH = uiHeight;
        if (!sbHaveRect || !SameRect(kRect, skRect) || fDpRatio != sfDpRatio)
        {
            skRect = kRect;
            sfDpRatio = fDpRatio;
            sbHaveRect = true;
            DropParked();
            spContext->SetDimensions(Rml::Vector2i((int)kRect.uiWidth, (int)kRect.uiHeight));
            spContext->SetDensityIndependentPixelRatio(fDpRatio);
            UiBlurEffect::SetDpRatio(fDpRatio);
            Rml::ReleaseFontResources();
        }
        spRenderer->SetViewport((int)kRect.uiWidth, (int)kRect.uiHeight);
        spRenderer->SetGameTexelOffset(EngineHalfPixel(kRect.uiHeight));
        if (spRenderer->BeginFrame())
        {
            spContext->Render();
            spRenderer->EndFrame(pTarget, (int)kRect.uiLeft, (int)kRect.uiTop, true);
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
    if (!sbReady || !UiState())
    {
        return false;
    }
    try
    {
        HeapScope kScope;
        if (ApplyVisibility())
        {
            spContext->Update();
        }
        const unsigned int uiScreenW = RedInterfaceScreen::GetScreenWidth();
        const unsigned int uiScreenH = RedInterfaceScreen::GetScreenHeight();
        if (sbHaveRect && uiScreenW && uiScreenH)
        {
            Rml::ElementDocument* apDocuments[kMaxDocuments];
            bool abVisible[kMaxDocuments];
            for (int i = 0; i < kMaxDocuments; ++i)
            {
                apDocuments[i] = saDocuments[i].pDocument;
                abVisible[i] = saDocuments[i].bVisible;
            }
            if (UiFlashy::Apply(apDocuments, abVisible, kMaxDocuments, (float)skRect.uiWidth / (float)uiScreenW,
                                (float)skRect.uiHeight / (float)uiScreenH))
            {
                spContext->Update();
            }
        }
    }
    catch (const std::bad_alloc&)
    {
        Abandon(kHeapFull);
        return false;
    }
    return AnyVisible();
}

bool HudPassCallback(void* pUser, ID3D11Device1* pDevice, ID3D11DeviceContext1* pContext,
                     ID3D11RenderTargetView* pTarget, unsigned int uiWidth, unsigned int uiHeight)
{
    (void)pUser;
    (void)pDevice;
    (void)pContext;
    const unsigned int uiPass = suiHudPass;
    Rml::Context* const pHud = sbReady && uiPass < kHudPasses ? spHudContext[uiPass] : 0;
    if (!pHud || !spHudDocument[uiPass] || !pTarget || uiWidth == 0 || uiHeight == 0)
    {
        return false;
    }
    sbInHudPass = true;
    bool bDrawn = false;
    try
    {
        HeapScope kScope;
        if (uiWidth != suiHudW[uiPass] || uiHeight != suiHudH[uiPass])
        {
            suiHudW[uiPass] = uiWidth;
            suiHudH[uiPass] = uiHeight;
            pHud->SetDimensions(Rml::Vector2i((int)uiWidth, (int)uiHeight));
        }
        UiHud::Sync(uiPass, spHudDocument[uiPass]);
        pHud->Update();
        spRenderer->SetViewport((int)uiWidth, (int)uiHeight);
        spRenderer->SetGameTexelOffset(EngineHalfPixel(uiHeight));
        if (spRenderer->BeginFrame())
        {
            if (uiPass == RedInterfaceScreen::kCppHudPass)
            {
                UiHud::RenderDisplayGroup(*pHud);
            }
            else
            {
                pHud->Render();
            }
            spRenderer->EndFrame(pTarget, 0, 0, false);
            bDrawn = true;
        }
    }
    catch (const std::bad_alloc&)
    {
        Abandon(kHeapFull);
        sbInHudPass = false;
        return false;
    }
    CheckRenderer();
    sbInHudPass = false;
    return bDrawn && sbReady;
}

void HudPassFallback(void* pUser)
{
    (void)pUser;
    UiHud::RedrawSkipped(suiHudPass);
}

void CloseHud()
{
    UiHud::ForgetElements();
    for (unsigned int i = 0; i < kHudPasses; ++i)
    {
        if (spHudDocument[i])
        {
            spHudDocument[i]->Close();
            spHudDocument[i] = 0;
        }
        if (spHudContext[i])
        {
            spHudContext[i]->Update();
            Rml::RemoveContext(spHudContext[i]->GetName());
            spHudContext[i] = 0;
        }
        suiHudW[i] = 0;
        suiHudH[i] = 0;
    }
}

bool AdmitFile(const char* pcName, bool bDocument)
{
    spFiles->ExpectDocument(bDocument);
    const Rml::FileHandle hFile = spFiles->Open(pcName);
    if (!hFile)
    {
        return false;
    }
    spFiles->Close(hFile);
    return true;
}

void TearDown()
{
    RedGetBackendD3D11().SetOverlay(0, 0, 0);
    RedGetBackendD3D11().SetHudPass(0, 0, 0);
    skKeyQueue.Remove();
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
            CloseHud();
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
        delete spHudQuads;
        delete spBody;
        delete spFonts;
        memset(sabFaceMetrics, 0, sizeof(sabFaceMetrics));
    memset(sabFaceInk, 0, sizeof(sabFaceInk));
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
    spBlur = new UiBlurEffectInstancer;
    Rml::Factory::RegisterFontEffectInstancer("blur", spBlur);
    spHudQuads = UiHud::NewQuadInstancer();
    Rml::Factory::RegisterElementInstancer("hudquad", spHudQuads);
    spBody = new FontHeightBody;
    Rml::Factory::RegisterElementInstancer("body", spBody);
    spFont = new Rml::Vector<Rml::byte>;
    const char* pcFont = UiFiles::ReadSystemFont(*spFont);
    if (!pcFont)
    {
        const Rml::Span<const Rml::byte> kBytes(spFont->data(), spFont->size());
        Rml::font_thinning = FamilyThinning;
        for (const FontFamily& kEntry : kaFontFamilies)
        {
            if (!Rml::LoadFontFace(kBytes, kEntry.pcName, Rml::Style::FontStyle::Normal))
            {
                pcFont = "RmlUi could not load it";
                break;
            }
        }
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
    RedGetBackendD3D11().SetHudPass(HudPassCallback, HudPassFallback, 0);
    sbReady = true;
    skKeyQueue.Add();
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
    const int iSlot = (iHandle & kSlotMask) - 1;
    if (iHandle < 1 || iHandle > kMaxHandle || iSlot < 0 || iSlot >= kMaxDocuments)
    {
        return 0;
    }
    Document* pDoc = &saDocuments[iSlot];
    return pDoc->pDocument && pDoc->iHandle == iHandle ? pDoc : 0;
}

void WatchChanges(Rml::ElementDocument* pDocument, ChangeGuard* pGuard, bool bWatch)
{
    if (bWatch)
    {
        pDocument->AddEventListener(Rml::EventId::Change, pGuard, true);
        pDocument->AddEventListener(Rml::EventId::Change, pGuard, false);
    }
    else
    {
        pDocument->RemoveEventListener(Rml::EventId::Change, pGuard, true);
        pDocument->RemoveEventListener(Rml::EventId::Change, pGuard, false);
    }
}

void CloseDocument(Document& kDoc)
{
    for (size_t i = 0; i < sizeof(kapcEventTypes) / sizeof(kapcEventTypes[0]); ++i)
    {
        kDoc.pDocument->RemoveEventListener(kapcEventTypes[i], &kDoc.pData->kListener);
    }
    WatchChanges(kDoc.pDocument, &kDoc.pData->kGuard, false);
    siArms = 0;
    kDoc.pDocument->Close();
    spContext->RemoveDataModel(kDoc.pData->kModel);
    delete kDoc.pData;
    memset(&kDoc, 0, sizeof(kDoc));
}

bool Parked(const Document& kDoc)
{
    return kDoc.pDocument && kDoc.iHandle == 0;
}

void ParkDocument(Document& kDoc)
{
    static unsigned int suiParkOrder = 0;
    kDoc.uiParkOrder = ++suiParkOrder;
    kDoc.iHandle = 0;
    kDoc.bShown = false;
    kDoc.bOwnsInput = false;
    kDoc.pData->iEventCount = 0;
    kDoc.pData->iChangeCount = 0;
    kDoc.pData->acFocus[0] = 0;
    HeapScope kScope;
    kDoc.pData->kWritable.clear();
}

int OldestParked()
{
    int iOldest = -1;
    for (int i = 0; i < kMaxDocuments; ++i)
    {
        if (Parked(saDocuments[i]) &&
            (iOldest < 0 || saDocuments[i].uiParkOrder < saDocuments[iOldest].uiParkOrder))
        {
            iOldest = i;
        }
    }
    return iOldest;
}

void DropParked()
{
    for (int i = OldestParked(); i >= 0; i = OldestParked())
    {
        CloseDocument(saDocuments[i]);
    }
}

void TrimParked()
{
    const int iOldest = OldestParked();
    RedHeapStats kStats;
    if (iOldest >= 0 && RedGetHeapStats(siHeap, &kStats) && kStats.uUsed > kParkedHeapLimit)
    {
        CloseDocument(saDocuments[iOldest]);
    }
}

void SuspendParked()
{
    for (int i = 0; i < kMaxDocuments; ++i)
    {
        Document& kDoc = saDocuments[i];
        if (Parked(kDoc) && !kDoc.bVisible && !kDoc.pDocument->HasAttribute("suspended"))
        {
            kDoc.pDocument->SetAttribute("suspended", true);
        }
    }
}

int AssignHandle(int iSlot, const char* pcTable)
{
    Document& kDoc = saDocuments[iSlot];
    memcpy(kDoc.acTable, pcTable, strlen(pcTable) + 1);
    siGeneration = (siGeneration + 1) & kGenerationMask;
    kDoc.iHandle = (siGeneration << kSlotBits) | (iSlot + 1);
    return kDoc.iHandle;
}

int Unpark(const char* pcDoc, const char* pcTable)
{
    const Rml::String kModel(pcDoc, strlen(pcDoc) - 4);
    for (int i = 0; i < kMaxDocuments; ++i)
    {
        Document& kDoc = saDocuments[i];
        if (!Parked(kDoc) || kDoc.pData->kModel != kModel)
        {
            continue;
        }
        DocData* pData = kDoc.pData;
        kDoc.pDocument->RemoveAttribute("suspended");
        pData->kWarned.clear();
        pData->kStale.clear();
        for (const auto& kValue : pData->kValues)
        {
            pData->kStale.insert(kValue.first);
        }
        for (const auto& kList : pData->kLists)
        {
            pData->kStale.insert(kList.first);
        }
        return AssignHandle(i, pcTable);
    }
    return 0;
}

void DropStaleValues()
{
    for (int i = 0; i < kMaxDocuments; ++i)
    {
        Document& kDoc = saDocuments[i];
        if (!kDoc.pDocument || Parked(kDoc) || kDoc.pData->kStale.empty())
        {
            continue;
        }
        for (const Rml::String& kKey : kDoc.pData->kStale)
        {
            kDoc.pData->kValues.erase(kKey);
            kDoc.pData->kLists.erase(kKey);
        }
        kDoc.pData->kStale.clear();
        kDoc.pData->kHandle.DirtyVariable("v");
        sbDataDirty = true;
    }
}

unsigned int C1Code(unsigned int uiUnit)
{
    static unsigned short sausCodes[0x20];
    static bool sbCodes = false;
    if (uiUnit < 0x80 || uiUnit > 0x9F)
    {
        return uiUnit;
    }
    if (!sbCodes)
    {
        for (unsigned int b = 0; b < 0x20; ++b)
        {
            const char c = (char)(0x80 + b);
            wchar_t wc = 0;
            const bool bMapped = MultiByteToWideChar(CP_ACP, MB_ERR_INVALID_CHARS, &c, 1, &wc, 1) == 1 && wc != 0;
            sausCodes[b] = bMapped ? (unsigned short)wc : (unsigned short)(0x80 + b);
        }
        sbCodes = true;
    }
    return sausCodes[uiUnit - 0x80];
}

unsigned int C1Unit(unsigned int uiCode)
{
    if (uiCode < 0x100)
    {
        return uiCode;
    }
    for (unsigned int uiUnit = 0x80; uiUnit <= 0x9F; ++uiUnit)
    {
        if (C1Code(uiUnit) == uiCode)
        {
            return uiUnit;
        }
    }
    return uiCode;
}

void WideToUtf8(const unsigned short* pusText, int iMaxUnits, Rml::String& kOut)
{
    kOut.clear();
    for (int i = 0; i < iMaxUnits && pusText[i]; ++i)
    {
        unsigned int uiCode = pusText[i];
        if (uiCode >= 0xD800 && uiCode <= 0xDBFF)
        {
            const unsigned int uiLow = (i + 1 < iMaxUnits) ? pusText[i + 1] : 0;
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
        else
        {
            uiCode = C1Code(uiCode);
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

bool MakeValue(const UiField& kField, int iMaxUnits, UiValue& kOut)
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
        WideToUtf8(kField.pusText, iMaxUnits, kOut.kText);
        return true;
    }
    return false;
}

bool NumberVariant(const Rml::Variant& kVariant, double& rdOut)
{
    const Rml::Variant::Type eType = kVariant.GetType();
    if (eType != Rml::Variant::FLOAT && eType != Rml::Variant::DOUBLE && eType != Rml::Variant::INT &&
        eType != Rml::Variant::INT64 && eType != Rml::Variant::UINT && eType != Rml::Variant::UINT64)
    {
        return false;
    }
    return kVariant.GetInto(rdOut) && _finite(rdOut) != 0;
}

bool ReadVariant(int iKind, const Rml::Variant& kVariant, UiValue& kOut)
{
    kOut.iKind = iKind;
    kOut.dNumber = 0.0;
    kOut.bValue = false;
    kOut.kText.clear();
    if (iKind == UI_NUMBER)
    {
        if (kVariant.GetType() != Rml::Variant::STRING)
        {
            return NumberVariant(kVariant, kOut.dNumber);
        }
        const Rml::String kText = kVariant.Get<Rml::String>();
        const char* pcText = kText.c_str();
        char* pcEnd = 0;
        kOut.dNumber = strtod(pcText, &pcEnd);
        return pcEnd != pcText && *pcEnd == 0 && _finite(kOut.dNumber) != 0;
    }
    if (iKind == UI_BOOL)
    {
        return kVariant.GetType() == Rml::Variant::BOOL && kVariant.GetInto(kOut.bValue);
    }
    if (iKind == UI_TEXT)
    {
        return kVariant.GetType() == Rml::Variant::STRING && kVariant.GetInto(kOut.kText);
    }
    return false;
}

bool Utf8ToWide(const Rml::String& kText, unsigned short* pusOut, int iMaxUnits)
{
    int iUnits = 0;
    for (Rml::StringIteratorU8 it(kText); it; ++it)
    {
        const unsigned int uiCode = C1Unit((unsigned int)*it);
        const int iNeed = uiCode >= 0x10000 ? 2 : 1;
        if (uiCode == 0 || iUnits + iNeed > iMaxUnits)
        {
            return false;
        }
        if (iNeed == 2)
        {
            pusOut[iUnits++] = (unsigned short)(0xD800 + ((uiCode - 0x10000) >> 10));
            pusOut[iUnits++] = (unsigned short)(0xDC00 + ((uiCode - 0x10000) & 0x3FF));
        }
        else
        {
            pusOut[iUnits++] = (unsigned short)uiCode;
        }
    }
    pusOut[iUnits] = 0;
    return true;
}

bool FindValue(DocData* pData, const UiValue* pValue, const Rml::String*& rpKey, const Rml::String*& rpField,
               int& riRecord)
{
    for (Rml::UnorderedMap<Rml::String, UiValue>::const_iterator it = pData->kValues.begin(); it != pData->kValues.end();
         ++it)
    {
        if (&it->second == pValue)
        {
            rpKey = &it->first;
            rpField = 0;
            riRecord = 0;
            return true;
        }
    }
    for (Rml::UnorderedMap<Rml::String, UiListData>::const_iterator it = pData->kLists.begin(); it != pData->kLists.end();
         ++it)
    {
        for (size_t r = 0; r < it->second.size(); ++r)
        {
            const UiRecordData& kRecord = it->second[r];
            for (size_t f = 0; f < kRecord.size(); ++f)
            {
                if (&kRecord[f].second == pValue)
                {
                    rpKey = &it->first;
                    rpField = &kRecord[f].first;
                    riRecord = (int)r + 1;
                    return true;
                }
            }
        }
    }
    return false;
}

void WarnWrite(DocData* pData, const Rml::String& kKey, const char* pcWhy)
{
    if (pData->kWarned.insert("=" + kKey).second)
    {
        LOG(LogRender, Warning, "Ui %s: write to v.%s refused: %s", pData->kModel.c_str(), kKey.c_str(), pcWhy);
    }
}

UiValue* BoundValue(DocData* pData, Rml::Element* pElement)
{
    Rml::DataModel* pModel = pElement ? pElement->GetDataModel() : 0;
    if (!pModel)
    {
        return 0;
    }
    Rml::String kBinding = pElement->GetAttribute<Rml::String>("data-value", "");
    if (kBinding.empty())
    {
        kBinding = pElement->GetAttribute<Rml::String>("data-checked", "");
    }
    if (kBinding.empty())
    {
        return 0;
    }
    const Rml::DataAddress kAddress = pModel->ResolveAddress(kBinding, pElement);
    if (kAddress.size() < 2 || kAddress[0].name != "v" || kAddress[1].index >= 0)
    {
        return 0;
    }
    if (kAddress.size() == 2)
    {
        Rml::UnorderedMap<Rml::String, UiValue>::iterator it = pData->kValues.find(kAddress[1].name);
        return it != pData->kValues.end() ? &it->second : 0;
    }
    if (kAddress.size() != 4 || kAddress[2].index < 0 || kAddress[3].index >= 0)
    {
        return 0;
    }
    Rml::UnorderedMap<Rml::String, UiListData>::iterator it = pData->kLists.find(kAddress[1].name);
    if (it == pData->kLists.end() || kAddress[2].index >= (int)it->second.size())
    {
        return 0;
    }
    UiRecordData& kRecord = it->second[kAddress[2].index];
    for (size_t f = 0; f < kRecord.size(); ++f)
    {
        if (kRecord[f].first == kAddress[3].name)
        {
            return &kRecord[f].second;
        }
    }
    return 0;
}

void ChangeGuard::ProcessEvent(Rml::Event& kEvent)
{
    if (kEvent.GetPhase() == Rml::EventPhase::Capture)
    {
        if (siArms < kMaxArms)
        {
            const ChangeArm kArm = { &kEvent, BoundValue(mpData, kEvent.GetTargetElement()) };
            sakArms[siArms++] = kArm;
        }
        return;
    }
    for (int i = siArms; i-- > 0;)
    {
        if (sakArms[i].pEvent == &kEvent)
        {
            siArms = i;
            return;
        }
    }
}

bool ArmedWrite(const UiValue* pValue, const Rml::Variant& kVariant)
{
    if (siArms == 0 || !pValue || sakArms[siArms - 1].pValue != pValue)
    {
        return false;
    }
    const Rml::Dictionary& kParams = sakArms[siArms - 1].pEvent->GetParameters();
    Rml::Dictionary::const_iterator it = kParams.find("data-binding-override-value");
    if (it == kParams.end())
    {
        it = kParams.find("value");
    }
    if (it == kParams.end() || !(it->second == kVariant))
    {
        return false;
    }
    sakArms[siArms - 1].pValue = 0;
    return true;
}

bool WriteValue(DocData* pData, UiValue* pValue, const Rml::Variant& kVariant)
{
    const Rml::String* pKey = 0;
    const Rml::String* pField = 0;
    int iRecord = 0;
    if (!FindValue(pData, pValue, pKey, pField, iRecord))
    {
        return false;
    }
    UiValue kNew;
    const bool bRead = ReadVariant(pValue->iKind, kVariant, kNew);
    if (bRead && SameValue(*pValue, kNew))
    {
        return false;
    }
    if (!ArmedWrite(pValue, kVariant))
    {
        WarnWrite(pData, *pKey, "only the control bound to the key may write it");
        return false;
    }
    if (pData->kWritable.find(*pKey) == pData->kWritable.end())
    {
        WarnWrite(pData, *pKey, "the key is not writable");
        return false;
    }
    if (!bRead)
    {
        WarnWrite(pData, *pKey, "the value does not fit the stored kind");
        return false;
    }
    UiChange kOut;
    kOut.iKind = kNew.iKind;
    kOut.dNumber = kNew.dNumber;
    kOut.bValue = kNew.bValue;
    kOut.iRecord = iRecord;
    kOut.ausText[0] = 0;
    if (kNew.iKind == UI_TEXT && !Utf8ToWide(kNew.kText, kOut.ausText, kMaxTextUnits))
    {
        WarnWrite(pData, *pKey, "the text is too long");
        return false;
    }
    strlcpy(kOut.acKey, pKey->c_str(), sizeof(kOut.acKey));
    strlcpy(kOut.acField, pField ? pField->c_str() : "", sizeof(kOut.acField));
    *pValue = std::move(kNew);
    sbDataDirty = true;
    if (pData->iChangeCount == kMaxEvents)
    {
        memmove(pData->akChanges, pData->akChanges + 1, sizeof(UiChange) * (kMaxEvents - 1));
        pData->iChangeCount = kMaxEvents - 1;
    }
    pData->akChanges[pData->iChangeCount++] = kOut;
    return true;
}

bool HandlerName(const Rml::String& kName)
{
    if (kName.empty() || kName.size() > kMaxCallText || (kName[0] >= '0' && kName[0] <= '9'))
    {
        return false;
    }
    for (size_t i = 0; i < kName.size(); ++i)
    {
        const char c = kName[i];
        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_'))
        {
            return false;
        }
    }
    return true;
}

void QueueCall(DocData* pData, Rml::Event& kEvent, const Rml::VariantList& kArgs)
{
    const size_t uiCount = kArgs.size();
    bool bOk = (uiCount == 1 || uiCount == 2) && kArgs[0].GetType() == Rml::Variant::STRING &&
               HandlerName(kArgs[0].Get<Rml::String>());
    int iArgKind = LuaHelper::CALLARG_NIL;
    double dArg = 0.0;
    Rml::String kArg;
    if (bOk && uiCount == 2)
    {
        if (kArgs[1].GetType() == Rml::Variant::STRING)
        {
            kArg = kArgs[1].Get<Rml::String>();
            iArgKind = LuaHelper::CALLARG_STRING;
            bOk = kArg.size() <= kMaxCallText && kArg.find('\0') == Rml::String::npos;
        }
        else
        {
            iArgKind = LuaHelper::CALLARG_NUMBER;
            bOk = NumberVariant(kArgs[1], dArg);
        }
    }
    if (!bOk)
    {
        if (pData->kWarned.insert("call()").second)
        {
            LOG(LogRender, Warning,
                "Ui %s: call refused: expected a handler name of [A-Za-z_][A-Za-z0-9_]* (1 to %u bytes) and an optional "
                "number or string of at most %u bytes",
                pData->kModel.c_str(), (unsigned int)kMaxCallText, (unsigned int)kMaxCallText);
        }
        return;
    }
    UiEvent* pOut = QueueEvent(pData, "call", IdElement(kEvent.GetCurrentElement()),
                               kEvent.GetParameter<float>("mouse_x", 0.0f), kEvent.GetParameter<float>("mouse_y", 0.0f));
    if (!pOut)
    {
        return;
    }
    const Rml::String kHandler = kArgs[0].Get<Rml::String>();
    memcpy(pOut->acHandler, kHandler.c_str(), kHandler.size() + 1);
    pOut->iArgKind = iArgKind;
    pOut->dArg = dArg;
    memcpy(pOut->acArg, kArg.c_str(), kArg.size() + 1);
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
        if (!MakeValue(kField, kMaxTextUnits, kValue))
        {
            return false;
        }
        DocData* pData = pDoc->pData;
        const Rml::String kKey(pcKey);
        Rml::UnorderedMap<Rml::String, UiValue>::iterator it = pData->kValues.find(kKey);
        pData->kStale.erase(kKey);
        if (it != pData->kValues.end() && SameValue(it->second, kValue))
        {
            return true;
        }
        pData->kLists.erase(kKey);
        pData->kValues[kKey] = std::move(kValue);
        pData->kHandle.DirtyVariable("v");
        sbDataDirty = true;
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

int TextUnits(const unsigned short* pusText, int iMaxUnits)
{
    int iUnits = 0;
    while (iUnits < iMaxUnits && pusText[iUnits])
    {
        ++iUnits;
    }
    return iUnits;
}

bool MakeList(const UiRecord* pkRecords, int iRecordCount, UiListData& kList)
{
    if (iRecordCount < 0 || iRecordCount > kMaxRecords || (iRecordCount > 0 && !pkRecords))
    {
        return false;
    }
    int iTextFields = 0;
    int iTextUnits = 0;
    for (int i = 0; i < iRecordCount; ++i)
    {
        const UiRecord& kRecord = pkRecords[i];
        if (kRecord.iFieldCount < 0 || kRecord.iFieldCount > kMaxRecordFields)
        {
            return false;
        }
        for (int j = 0; j < kRecord.iFieldCount; ++j)
        {
            const UiField& kField = kRecord.akFields[j];
            if (kField.iKind == UI_TEXT && kField.pusText)
            {
                ++iTextFields;
                iTextUnits += TextUnits(kField.pusText, kMaxTextUnits);
            }
        }
    }
    const int iMaxUnits =
        iTextUnits <= iTextFields * kListTextUnitsPerField ? kMaxTextUnits : kListTextUnitsPerField;
    kList.resize(iRecordCount);
    for (int i = 0; i < iRecordCount; ++i)
    {
        const UiRecord& kRecord = pkRecords[i];
        kList[i].resize(kRecord.iFieldCount);
        for (int j = 0; j < kRecord.iFieldCount; ++j)
        {
            if (!ValidKey(kRecord.akFields[j].pcKey) ||
                !MakeValue(kRecord.akFields[j], iMaxUnits, kList[i][j].second))
            {
                return false;
            }
            kList[i][j].first = kRecord.akFields[j].pcKey;
        }
    }
    return true;
}

Rml::Element* CaptureElement()
{
    if (siCaptureSlot == kNoCapture)
    {
        return 0;
    }
    const Document& kDoc = saDocuments[siCaptureSlot];
    if (!kDoc.pDocument || !kDoc.pData || kDoc.iHandle != siCaptureHandle || !kDoc.bVisible)
    {
        return 0;
    }
    return kDoc.pDocument->GetElementById(sacCaptureId);
}

void BeginCapture()
{
    Rml::Element* pElement = IdElement(spContext->GetHoverElement());
    if (!pElement || pElement->GetId().compare(0, 3, "ls_") != 0 ||
        pElement->GetId().size() >= sizeof(sacCaptureId))
    {
        return;
    }
    for (int i = 0; i < kMaxDocuments; ++i)
    {
        if (saDocuments[i].pDocument == pElement->GetOwnerDocument() && saDocuments[i].pData)
        {
            siCaptureSlot = i;
            siCaptureHandle = saDocuments[i].iHandle;
            memcpy(sacCaptureId, pElement->GetId().c_str(), pElement->GetId().size() + 1);
            return;
        }
    }
}

void EndCapture()
{
    Rml::Element* pElement = CaptureElement();
    if (pElement && IdElement(spContext->GetHoverElement()) != pElement)
    {
        QueueEvent(saDocuments[siCaptureSlot].pData, "mouseout", pElement, 0.0f, 0.0f);
    }
    siCaptureSlot = kNoCapture;
}

void TrackCapture(bool bDown, int iLocalX, int iLocalY, bool bMoved)
{
    if (bDown && !sbPrimaryDown)
    {
        BeginCapture();
    }
    else if (!bDown && siCaptureSlot != kNoCapture)
    {
        EndCapture();
    }
    sbPrimaryDown = bDown;
    if (siCaptureSlot == kNoCapture)
    {
        return;
    }
    Rml::Element* pElement = CaptureElement();
    if (!pElement)
    {
        siCaptureSlot = kNoCapture;
        return;
    }
    if (bMoved)
    {
        QueueEvent(saDocuments[siCaptureSlot].pData, "mousemove", pElement, (float)iLocalX, (float)iLocalY);
    }
}

void FeedMouse()
{
    if (!sbReady || !AnyVisible() || !hGlobalWnd || (gUiDumpDir[0] && !sbDumpPointer))
    {
        siCaptureSlot = kNoCapture;
        sbPrimaryDown = false;
        if (sbRmlDown && sbReady)
        {
            spContext->ProcessMouseButtonUp(0, 0);
        }
        sbRmlDown = false;
        return;
    }
    POINT kScreen = { 0, 0 };
    RECT kRc = { 0, 0, 0, 0 };
    if ((!gUiDumpDir[0] && !GetCursorPos(&kScreen)) || !GetClientRect(hGlobalWnd, &kRc))
    {
        return;
    }
    POINT kClient = kScreen;
    if (gUiDumpDir[0])
    {
        kClient.x = siDumpX;
        kClient.y = siDumpY;
    }
    else
    {
        ScreenToClient(hGlobalWnd, &kClient);
    }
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
        float fDpRatio = 0.0f;
        kRect = FrameRect((unsigned int)kRc.right, (unsigned int)kRc.bottom, fDpRatio);
    }
    const int iLocalX = iX - (int)kRect.uiLeft;
    const int iLocalY = iY - (int)kRect.uiTop;
    const bool bDown = gUiDumpDir[0] ? sbDumpDown : (GetAsyncKeyState(VK_LBUTTON) & 0x8000) != 0;
    try
    {
        HeapScope kScope;
        const float fWheel = TakeWheel();
        if (bInClient && iLocalX >= 0 && iLocalY >= 0 && iLocalX < (int)kRect.uiWidth &&
            iLocalY < (int)kRect.uiHeight)
        {
            spContext->ProcessMouseMove(iLocalX, iLocalY, 0);
            if (fWheel != 0.0f)
            {
                spContext->ProcessMouseWheel(fWheel, 0);
            }
        }
        else
        {
            spContext->ProcessMouseLeave();
        }
        if (bDown != sbRmlDown)
        {
            if (!bDown)
            {
                spContext->ProcessMouseButtonUp(0, 0);
            }
            else if (spContext->GetHoverElement())
            {
                spContext->ProcessMouseButtonDown(0, 0);
            }
            sbRmlDown = bDown;
        }
        const bool bMoved = iLocalX != siLastLocalX || iLocalY != siLastLocalY;
        siLastLocalX = iLocalX;
        siLastLocalY = iLocalY;
        TrackCapture(bDown, iLocalX, iLocalY, bMoved);
    }
    catch (const std::bad_alloc&)
    {
        Abandon(kHeapFull);
    }
}

UiEvent sakDispatchEvents[kMaxEvents];
UiChange sakDispatchChanges[kMaxEvents];
bool sbDispatching = false;

void DispatchEvents()
{
    if (sbDispatching)
    {
        return;
    }
    sbDispatching = true;
    for (int iDoc = 0; iDoc < kMaxDocuments; ++iDoc)
    {
        Document& kDoc = saDocuments[iDoc];
        if (!kDoc.pData || (kDoc.pData->iEventCount == 0 && kDoc.pData->iChangeCount == 0))
        {
            continue;
        }
        if (Parked(kDoc))
        {
            kDoc.pData->iEventCount = 0;
            kDoc.pData->iChangeCount = 0;
            continue;
        }
        char acTable[kNameBytes];
        UiEvent* const akEvents = sakDispatchEvents;
        UiChange* const akChanges = sakDispatchChanges;
        const int iCount = kDoc.pData->iEventCount;
        const int iChanges = kDoc.pData->iChangeCount;
        memcpy(acTable, kDoc.acTable, sizeof(acTable));
        memcpy(akEvents, kDoc.pData->akEvents, sizeof(UiEvent) * iCount);
        memcpy(akChanges, kDoc.pData->akChanges, sizeof(UiChange) * iChanges);
        kDoc.pData->iEventCount = 0;
        kDoc.pData->iChangeCount = 0;
        bool bCalled = true;
        for (int i = 0; i < iChanges && bCalled; ++i)
        {
            const UiChange& kChange = akChanges[i];
            const LuaHelper::CallArg kField = { LuaHelper::CALLARG_STRING, 0.0, false, kChange.acField, 0 };
            LuaHelper::CallArg kValue = { LuaHelper::CALLARG_NUMBER, kChange.dNumber, kChange.bValue, 0, 0 };
            if (kChange.iKind == UI_BOOL)
            {
                kValue.iKind = LuaHelper::CALLARG_BOOL;
            }
            else if (kChange.iKind == UI_TEXT)
            {
                kValue.iKind = LuaHelper::CALLARG_WIDE;
                kValue.pusText = kChange.ausText;
            }
            bCalled = LuaHelper::CallTableProcWThis(acTable, "OnUiEvent", "change", kChange.acKey, (float)kChange.iRecord,
                                                    0.0f, kField, kValue);
        }
        for (int i = 0; i < iCount && bCalled; ++i)
        {
            const UiEvent& kEvent = akEvents[i];
            const bool bCall = strcmp(kEvent.acType, "call") == 0;
            const LuaHelper::CallArg kHandler = { bCall ? LuaHelper::CALLARG_STRING : LuaHelper::CALLARG_NIL, 0.0, false,
                                                  kEvent.acHandler, 0 };
            const LuaHelper::CallArg kArg = { bCall ? kEvent.iArgKind : LuaHelper::CALLARG_NIL, kEvent.dArg, false,
                                              kEvent.acArg, 0 };
            bCalled = LuaHelper::CallTableProcWThis(acTable, "OnUiEvent", kEvent.acType, kEvent.acId, kEvent.fValueX,
                                                    kEvent.fValueY, kHandler, kArg);
        }
    }
    sbDispatching = false;
}

#ifndef NDEBUG
const DWORD kReloadPollMs = 250;

struct Watch
{
    unsigned int uiSerial;
    unsigned long long ullTime;
};

Watch sakWatch[kMaxDocuments];
unsigned long long sullStyleTime = 0;
DWORD suLastPoll = 0;

unsigned long long WriteTime(const FILETIME& kTime)
{
    return ((unsigned long long)kTime.dwHighDateTime << 32) | kTime.dwLowDateTime;
}

const size_t kWatchPathChars = 1024;

unsigned long long DocTime(const Rml::String& kModel)
{
    const Rml::String kName = kModel + ".rml";
    wchar_t acPath[kWatchPathChars];
    WIN32_FILE_ATTRIBUTE_DATA kData;
    return UiFiles::FindPath(kName.c_str(), acPath, kWatchPathChars) >= 0 &&
                   GetFileAttributesExW(acPath, GetFileExInfoStandard, &kData)
               ? WriteTime(kData.ftLastWriteTime)
               : 0;
}

unsigned long long StyleTime(Rml::Vector<Rml::String>& kNames)
{
    kNames.clear();
    unsigned long long ullNewest = 0;
    for (int iRoot = 0; iRoot < UiFiles::RootCount(); ++iRoot)
    {
        wchar_t acPattern[kWatchPathChars];
        if (!UiFiles::RootPath(iRoot, "*.rcss", acPattern, kWatchPathChars))
        {
            continue;
        }
        WIN32_FIND_DATAW kFind;
        HANDLE hFind = FindFirstFileW(acPattern, &kFind);
        if (hFind == INVALID_HANDLE_VALUE)
        {
            continue;
        }
        do
        {
            Rml::String kName;
            for (const wchar_t* pc = kFind.cFileName; *pc && *pc < 0x80; ++pc)
            {
                kName += (char)*pc;
            }
            if ((kFind.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) == 0 && kName.size() == wcslen(kFind.cFileName))
            {
                const unsigned long long ullTime = WriteTime(kFind.ftLastWriteTime);
                ullNewest = ullTime > ullNewest ? ullTime : ullNewest;
                if (std::find(kNames.begin(), kNames.end(), kName) == kNames.end())
                {
                    kNames.push_back(kName);
                }
            }
        } while (FindNextFileW(hFind, &kFind));
        FindClose(hFind);
    }
    return ullNewest;
}

void Reopen(Document& kDoc)
{
    const Rml::String kPath = kDoc.pData->kModel + ".rml";
    Rml::Factory::ClearStyleSheetCache();
    Rml::Factory::ClearTemplateCache();
    const int iProblems = spSystem->Problems();
    spFiles->ExpectDocument(true);
    Rml::ElementDocument* pNew = spContext->LoadDocument(kPath);
    spFiles->ExpectDocument(false);
    if (!pNew || spSystem->Problems() != iProblems)
    {
        if (pNew)
        {
            pNew->Close();
        }
        LOG(LogRender, Warning, "Ui reload of %s failed, keeping the old document", kPath.c_str());
        return;
    }
    for (size_t i = 0; i < sizeof(kapcEventTypes) / sizeof(kapcEventTypes[0]); ++i)
    {
        kDoc.pDocument->RemoveEventListener(kapcEventTypes[i], &kDoc.pData->kListener);
        pNew->AddEventListener(kapcEventTypes[i], &kDoc.pData->kListener);
    }
    WatchChanges(kDoc.pDocument, &kDoc.pData->kGuard, false);
    WatchChanges(pNew, &kDoc.pData->kGuard, true);
    siArms = 0;
    kDoc.pDocument->Close();
    kDoc.pDocument = pNew;
    kDoc.bVisible = false;
    if (kDoc.pData->acFocus[0])
    {
        ApplyFocus(kDoc);
    }
    LOG(LogRender, Inform, "Ui reloaded %s", kPath.c_str());
}

void ReloadStyles(const Rml::Vector<Rml::String>& kNames)
{
    Rml::Factory::ClearStyleSheetCache();
    const int iProblems = spSystem->Problems();
    bool bLoaded = true;
    for (size_t i = 0; i < kNames.size(); ++i)
    {
        bLoaded = Rml::Factory::InstanceStyleSheetFile(kNames[i]) && bLoaded;
    }
    if (!bLoaded || spSystem->Problems() != iProblems)
    {
        LOG(LogRender, Warning, "Ui style sheet reload failed, keeping the old styles");
        return;
    }
    int iCount = 0;
    for (int i = 0; i < kMaxDocuments; ++i)
    {
        if (saDocuments[i].pDocument)
        {
            spFiles->ExpectDocument(true);
            saDocuments[i].pDocument->ReloadStyleSheet();
            spFiles->ExpectDocument(false);
            ++iCount;
        }
    }
    LOG(LogRender, Inform, "Ui reloaded style sheets of %d documents", iCount);
}

void PollReload()
{
    const DWORD uNow = GetTickCount();
    if (uNow - suLastPoll < kReloadPollMs)
    {
        return;
    }
    suLastPoll = uNow;
    for (int i = 0; i < kMaxDocuments; ++i)
    {
        Document& kDoc = saDocuments[i];
        const unsigned long long ullTime = kDoc.pDocument ? DocTime(kDoc.pData->kModel) : 0;
        if (ullTime == 0)
        {
            continue;
        }
        Watch& kWatch = sakWatch[i];
        if (kWatch.uiSerial != kDoc.uiSerial)
        {
            kWatch.uiSerial = kDoc.uiSerial;
            kWatch.ullTime = ullTime;
        }
        else if (kWatch.ullTime != ullTime)
        {
            kWatch.ullTime = ullTime;
            Reopen(kDoc);
        }
    }
    Rml::Vector<Rml::String> kNames;
    const unsigned long long ullStyle = StyleTime(kNames);
    if (ullStyle != 0 && ullStyle != sullStyleTime)
    {
        const bool bFirst = sullStyleTime == 0;
        sullStyleTime = ullStyle;
        if (!bFirst)
        {
            ReloadStyles(kNames);
        }
    }
}
#endif

}

HeapScope::HeapScope()
{
    mHeap = RedSetCurrentHeap(siHeap);
}

HeapScope::~HeapScope()
{
    RedSetCurrentHeap(mHeap);
}

bool ReadyForWindowResize()
{
    return sbReady && UiState();
}

bool DumpPointAt(const char* pcId, int& riX, int& riY)
{
    if (!sbReady || !pcId || !pcId[0])
    {
        return false;
    }
    for (int i = kMaxDocuments - 1; i >= 0; --i)
    {
        const Document& kDoc = saDocuments[i];
        if (!kDoc.pDocument || !kDoc.bVisible)
        {
            continue;
        }
        Rml::ElementList kFound;
        kDoc.pDocument->QuerySelectorAll(kFound, Rml::String("#") + pcId);
        Rml::Element* pElement = 0;
        for (size_t j = 0; j < kFound.size() && !pElement; ++j)
        {
            pElement = kFound[j]->IsVisible(true) ? kFound[j] : 0;
        }
        if (!pElement)
        {
            continue;
        }
        RECT kRc = { 0, 0, 0, 0 };
        if (!hGlobalWnd || !GetClientRect(hGlobalWnd, &kRc))
        {
            return false;
        }
        const Rml::Vector2f kOffset = pElement->GetAbsoluteOffset(Rml::BoxArea::Border);
        const Rml::Vector2f kSize = pElement->GetBox().GetSize(Rml::BoxArea::Border);
        float fDpRatio = 0.0f;
        const DisplayLogic::PresentRect kRect =
            sbHaveRect ? skRect : FrameRect((unsigned int)kRc.right, (unsigned int)kRc.bottom, fDpRatio);
        riX = (int)kRect.uiLeft + (int)(kOffset.x + kSize.x * 0.5f);
        riY = (int)kRect.uiTop + (int)(kOffset.y + kSize.y * 0.5f);
        if (sbHaveRect)
        {
            DisplayLogic::MapClientToBackBuffer(riX, riY, suiTargetW, suiTargetH, (unsigned int)kRc.right,
                                                (unsigned int)kRc.bottom, riX, riY);
        }
        return true;
    }
    return false;
}

void DumpPointer(int iX, int iY, bool bDown)
{
    sbDumpPointer = true;
    siDumpX = iX;
    siDumpY = iY;
    sbDumpDown = bDown;
}

void DumpWheel(float fNotches)
{
    sfDumpWheel += fNotches;
}

bool Available()
{
    if (sbFailed || &RedGetBackend() != &RedGetBackendD3D11() || !UiState())
    {
        return false;
    }
    if (!UiFiles::ResolveRoot() || !EnsureInitialised())
    {
        return false;
    }
    if (UiFiles::RefreshOverlay())
    {
        HeapScope kScope;
        Rml::Factory::ClearStyleSheetCache();
    }
    return true;
}

int DocumentTables(const char** apcTables, int iMax)
{
    int iCount = 0;
    for (int i = 0; i < kMaxDocuments && iCount < iMax; ++i)
    {
        if (saDocuments[i].pDocument && !Parked(saDocuments[i]))
        {
            apcTables[iCount++] = saDocuments[i].acTable;
        }
    }
    return iCount;
}

static bool DumpValueLess(const UiDumpValue& kA, const UiDumpValue& kB)
{
    return strcmp(kA.pcKey, kB.pcKey) < 0;
}

static void DumpScalar(const char* pcKey, const UiValue& kValue, int iRecord, Rml::Vector<UiDumpValue>& kOut)
{
    UiDumpValue kEntry = { pcKey, kValue.iKind, iRecord, kValue.dNumber, kValue.bValue,
                           kValue.iKind == UI_TEXT ? kValue.kText.c_str() : 0 };
    kOut.push_back(kEntry);
}

static void PasswordKeys(Rml::Element* pElement, Rml::Vector<Rml::String>& kKeys)
{
    if (pElement->GetTagName() == "input" && pElement->GetAttribute<Rml::String>("type", "") == "password")
    {
        const Rml::String kBind = pElement->GetAttribute<Rml::String>("data-value", "");
        if (kBind.compare(0, 2, "v.") == 0)
        {
            kKeys.push_back(kBind.substr(2));
        }
    }
    for (int i = 0; i < pElement->GetNumChildren(); ++i)
    {
        PasswordKeys(pElement->GetChild(i), kKeys);
    }
}

static void MaskValues(Rml::Element* pDocument, Rml::Vector<UiDumpValue>& kValues, Rml::Vector<Rml::String>& kMasks)
{
    Rml::Vector<Rml::String> kKeys;
    PasswordKeys(pDocument, kKeys);
    kMasks.reserve(kKeys.size());
    for (size_t i = 0; i < kValues.size(); ++i)
    {
        UiDumpValue& kValue = kValues[i];
        if (kValue.iRecord != -1 || kValue.iKind != UI_TEXT || !kValue.pcText ||
            std::find(kKeys.begin(), kKeys.end(), Rml::String(kValue.pcKey)) == kKeys.end() ||
            kMasks.size() == kMasks.capacity())
        {
            continue;
        }
        kMasks.push_back(Rml::String(Rml::StringUtilities::LengthUTF8(Rml::String(kValue.pcText)), '*'));
        kValue.pcText = kMasks.back().c_str();
    }
}

static void DumpValues(const DocData& kData, Rml::Vector<UiDumpValue>& kOut)
{
    Rml::Vector<UiDumpValue> kKeys;
    for (Rml::UnorderedMap<Rml::String, UiValue>::const_iterator it = kData.kValues.begin(); it != kData.kValues.end(); ++it)
    {
        DumpScalar(it->first.c_str(), it->second, -1, kKeys);
    }
    for (Rml::UnorderedMap<Rml::String, UiListData>::const_iterator it = kData.kLists.begin(); it != kData.kLists.end(); ++it)
    {
        UiDumpValue kEntry = { it->first.c_str(), UI_LIST, -1, (double)it->second.size(), false, 0 };
        kKeys.push_back(kEntry);
    }
    std::sort(kKeys.begin(), kKeys.end(), DumpValueLess);
    for (size_t i = 0; i < kKeys.size(); ++i)
    {
        kOut.push_back(kKeys[i]);
        if (kKeys[i].iKind != UI_LIST)
        {
            continue;
        }
        const UiListData& kList = kData.kLists.find(Rml::String(kKeys[i].pcKey))->second;
        for (size_t r = 0; r < kList.size(); ++r)
        {
            const size_t uiFirst = kOut.size();
            for (size_t f = 0; f < kList[r].size(); ++f)
            {
                DumpScalar(kList[r][f].first.c_str(), kList[r][f].second, (int)r, kOut);
            }
            std::sort(kOut.begin() + uiFirst, kOut.end(), DumpValueLess);
        }
    }
}

VisitResult VisitDocuments(UiDocVisitor& kVisitor)
{
    if (!sbReady)
    {
        return VISIT_UNAVAILABLE;
    }
    try
    {
        HeapScope kScope;
        kVisitor.Frame(sbHaveRect, (int)skRect.uiLeft, (int)skRect.uiTop, (int)skRect.uiWidth, (int)skRect.uiHeight,
                       sfDpRatio);
        for (int i = 0; i < kMaxDocuments; ++i)
        {
            const Document& kDoc = saDocuments[i];
            if (!kDoc.pDocument || Parked(kDoc))
            {
                continue;
            }
            Rml::Vector<UiDumpValue> kValues;
            DumpValues(*kDoc.pData, kValues);
            Rml::Vector<Rml::String> kMasks;
            MaskValues(kDoc.pDocument, kValues, kMasks);
            UiDocInfo kInfo = { kDoc.pData->kModel.c_str(), kDoc.acTable, kDoc.bPopup, kDoc.bVisible,
                                kValues.empty() ? 0 : &kValues[0], (int)kValues.size(), kDoc.pDocument };
            kVisitor.Document(kInfo);
        }
    }
    catch (const std::bad_alloc&)
    {
        return VISIT_HEAP_FULL;
    }
    return VISIT_OK;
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

int Open(const char* pcDoc, const char* pcTable)
{
    if (!Available())
    {
        return 0;
    }
    if (!DocName(pcDoc) || !ShortName(pcTable))
    {
        LOG(LogRender, Warning, "Ui open refused: bad document or table name");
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
    const int iParked = OldestParked();
    if (iSlot < 0 && iParked < 0)
    {
        LOG(LogRender, Warning, "Ui open refused %s: %d documents already open", pcDoc, kMaxDocuments);
        return 0;
    }
    Rml::ElementDocument* pDocument = 0;
    DocData* pData = 0;
    try
    {
        HeapScope kScope;
        const int iReused = Unpark(pcDoc, pcTable);
        if (iReused != 0)
        {
            return iReused;
        }
        if (iSlot < 0)
        {
            CloseDocument(saDocuments[iParked]);
            iSlot = iParked;
        }
        pData = new DocData;
        pData->kModel.assign(pcDoc, strlen(pcDoc) - 4);
        Rml::DataModelConstructor kConstructor = spContext->CreateDataModel(pData->kModel);
        DocData* const pBound = pData;
        if (!kConstructor ||
            !kConstructor.BindCustomDataVariable("v", Rml::DataVariable(&skRootDefinition, pData)) ||
            !kConstructor.BindEventCallback("call", [pBound](Rml::DataModelHandle, Rml::Event& kEvent,
                                                             const Rml::VariantList& kArgs) {
                QueueCall(pBound, kEvent, kArgs);
            }))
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
        WatchChanges(pDocument, &pData->kGuard, true);
    }
    catch (const std::bad_alloc&)
    {
        Abandon(kHeapFull);
        return 0;
    }
    Document& kDoc = saDocuments[iSlot];
    memset(&kDoc, 0, sizeof(kDoc));
    static unsigned int suiSerial = 0;
    kDoc.pDocument = pDocument;
    kDoc.pData = pData;
    kDoc.uiSerial = ++suiSerial;
    for (size_t i = 0; i < sizeof(kapcPopupDocuments) / sizeof(kapcPopupDocuments[0]); ++i)
    {
        kDoc.bPopup = kDoc.bPopup || strcmp(pcDoc, kapcPopupDocuments[i]) == 0;
    }
    return AssignHandle(iSlot, pcTable);
}

void Close(int iHandle)
{
    Document* pDoc = Find(iHandle);
    if (pDoc)
    {
        ParkDocument(*pDoc);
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

bool Scroll(int iHandle, const char* pcList, const char* pcRow, float& rfTop, float& rfLeft, float& rfOriginY)
{
    rfTop = 0.0f;
    rfLeft = 0.0f;
    rfOriginY = 0.0f;
    Document* pDoc = Find(iHandle);
    Rml::Element* pList = pDoc && pcList ? pDoc->pDocument->GetElementById(pcList) : 0;
    if (!pList)
    {
        return false;
    }
    if (pcRow)
    {
        try
        {
            HeapScope kScope;
            spContext->Update();
        }
        catch (const std::bad_alloc&)
        {
            Abandon(kHeapFull);
            return false;
        }
    }
    Rml::Element* pRow = pcRow ? pDoc->pDocument->GetElementById(pcRow) : 0;
    if (pRow)
    {
        try
        {
            HeapScope kScope;
            pRow->ScrollIntoView(Rml::ScrollIntoViewOptions(Rml::ScrollAlignment::Nearest,
                                                            Rml::ScrollAlignment::Nearest, Rml::ScrollBehavior::Instant,
                                                            Rml::ScrollParentage::Closest));
        }
        catch (const std::bad_alloc&)
        {
            Abandon(kHeapFull);
            return false;
        }
    }
    const float fRatio = spContext->GetDensityIndependentPixelRatio();
    if (fRatio <= 0.0f)
    {
        return false;
    }
    const Rml::Vector2f kOrigin = pList->GetAbsoluteOffset(Rml::BoxArea::Content);
    rfTop = pList->GetScrollTop() / fRatio;
    rfLeft = kOrigin.x / fRatio;
    rfOriginY = kOrigin.y / fRatio;
    return true;
}

bool SetWritable(int iHandle, const char* pcKey)
{
    Document* pDoc = Find(iHandle);
    if (!pDoc || !ValidKey(pcKey))
    {
        return false;
    }
    try
    {
        HeapScope kScope;
        pDoc->pData->kWritable.insert(Rml::String(pcKey));
        return true;
    }
    catch (const std::bad_alloc&)
    {
        Abandon(kHeapFull);
        return false;
    }
}

bool Focus(int iHandle, const char* pcId)
{
    Document* pDoc = Find(iHandle);
    const size_t uiLength = pcId ? strlen(pcId) : 0;
    if (!pDoc || uiLength >= sizeof(pDoc->pData->acFocus))
    {
        return false;
    }
    memcpy(pDoc->pData->acFocus, pcId ? pcId : "", uiLength + 1);
    try
    {
        HeapScope kScope;
        return ApplyFocus(*pDoc);
    }
    catch (const std::bad_alloc&)
    {
        Abandon(kHeapFull);
        return false;
    }
}

bool Height(int iHandle, const char* pcId, float& rfDp)
{
    rfDp = 0.0f;
    Document* pDoc = Find(iHandle);
    if (!pDoc || !pcId || !pDoc->pDocument->GetElementById(pcId))
    {
        return false;
    }
    try
    {
        HeapScope kScope;
        spContext->Update();
    }
    catch (const std::bad_alloc&)
    {
        Abandon(kHeapFull);
        return false;
    }
    Rml::Element* pElement = pDoc->pDocument->GetElementById(pcId);
    const float fRatio = spContext->GetDensityIndependentPixelRatio();
    if (!pElement || fRatio <= 0.0f)
    {
        return false;
    }
    rfDp = pElement->GetBox().GetSize(Rml::BoxArea::Border).y / fRatio;
    return true;
}

bool SelectOpen(int iHandle, const char* pcId, bool bOpen)
{
    Document* pDoc = Find(iHandle);
    if (!pDoc || !pcId)
    {
        return false;
    }
    Rml::ElementFormControlSelect* pSelect =
        dynamic_cast<Rml::ElementFormControlSelect*>(pDoc->pDocument->GetElementById(pcId));
    if (!pSelect || pSelect->GetTagName() != "select")
    {
        return false;
    }
    try
    {
        HeapScope kScope;
        if (bOpen)
        {
            pSelect->ShowSelectBox();
        }
        else
        {
            pSelect->HideSelectBox();
        }
        return pSelect->IsSelectBoxVisible();
    }
    catch (const std::bad_alloc&)
    {
        Abandon(kHeapFull);
        return false;
    }
}

bool SelectIsOpen(int iHandle, const char* pcId)
{
    Document* pDoc = Find(iHandle);
    if (!pDoc || !pcId)
    {
        return false;
    }
    try
    {
        HeapScope kScope;
        Rml::ElementFormControlSelect* pSelect =
            dynamic_cast<Rml::ElementFormControlSelect*>(pDoc->pDocument->GetElementById(pcId));
        return pSelect && pSelect->IsSelectBoxVisible();
    }
    catch (const std::bad_alloc&)
    {
        Abandon(kHeapFull);
        return false;
    }
}

void SetOwnInput(int iHandle, bool bOwn)
{
    Document* pDoc = Find(iHandle);
    if (pDoc)
    {
        pDoc->bOwnsInput = bOwn;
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
        pData->kStale.erase(kKey);
        if (it != pData->kLists.end() && SameList(it->second, kList))
        {
            return bValid;
        }
        pData->kValues.erase(kKey);
        pData->kLists[kKey] = std::move(kList);
        pData->kHandle.DirtyVariable("v");
        sbDataDirty = true;
        return bValid;
    }
    catch (const std::bad_alloc&)
    {
        Abandon(kHeapFull);
        return false;
    }
}

namespace
{

Document* OwningDocument(Rml::Element* pElement)
{
    Rml::ElementDocument* pDocument = pElement ? pElement->GetOwnerDocument() : 0;
    for (int i = 0; pDocument && i < kMaxDocuments; ++i)
    {
        Document& kDoc = saDocuments[i];
        if (kDoc.pDocument == pDocument)
        {
            return kDoc.bVisible && kDoc.bOwnsInput ? &kDoc : 0;
        }
    }
    return 0;
}

Rml::Element* KeyFocus()
{
    if (!sbReady || !spContext)
    {
        return 0;
    }
    Rml::Element* pFocus = spContext->GetFocusElement();
    const Document* pDoc = OwningDocument(pFocus);
    return pDoc && (pDoc->bPopup || !PopupShown()) ? pFocus : 0;
}

Rml::ElementFormControlSelect* OpenSelect(Rml::Element* pFocus)
{
    Rml::ElementFormControlSelect* pSelect = dynamic_cast<Rml::ElementFormControlSelect*>(pFocus);
    return pSelect && pSelect->IsSelectBoxVisible() ? pSelect : 0;
}

bool DraggedRange(Rml::Element* pFocus)
{
    if (pFocus->GetAttribute<Rml::String>("type", "") != "range")
    {
        return false;
    }
    for (int i = 0; i < pFocus->GetNumChildren(true); ++i)
    {
        Rml::Element* pChild = pFocus->GetChild(i);
        if (pChild->GetTagName() == "sliderbar" && pChild->IsPseudoClassSet("active"))
        {
            return true;
        }
    }
    return false;
}

bool KeyDown(unsigned char ucKey)
{
    RedKeyboard* pKeyboard = RedInputManager::GetKeyboard(0);
    return pKeyboard && (pKeyboard->pc_DownKeys[ucKey] & 0x80);
}

int RmlModifiers(unsigned short usFlags)
{
    return (usFlags & 0x7) | ((usFlags & 0x38) << 1);
}

void FeedKeys()
{
    if (!WantsKeys())
    {
        siKeyCount = 0;
        return;
    }
    const int iCount = siKeyCount;
    KeyStroke akKeys[kMaxKeys];
    memcpy(akKeys, sakKeys, sizeof(KeyStroke) * iCount);
    siKeyCount = 0;
    for (int i = 0; i < iCount; ++i)
    {
        const KeyStroke& kKey = akKeys[i];
        if (kKey.key == DIK_ESCAPE)
        {
            Rml::ElementFormControlSelect* pSelect = OpenSelect(KeyFocus());
            if (pSelect)
            {
                pSelect->HideSelectBox();
                sbEscLatch = true;
            }
            continue;
        }
        if (kKey.key == DIK_RETURN || kKey.key == DIK_NUMPADENTER)
        {
            if (OpenSelect(KeyFocus()))
            {
                spContext->ProcessKeyDown(kKey.key == DIK_RETURN ? Rml::Input::KI_RETURN : Rml::Input::KI_NUMPADENTER,
                                          RmlModifiers(kKey.flags));
                sbAcceptLatch = true;
            }
            continue;
        }
        if (kKey.key == DIK_TAB)
        {
            continue;
        }
        for (size_t k = 0; k < sizeof(kakKeys) / sizeof(kakKeys[0]); ++k)
        {
            if (kakKeys[k].ucKey == kKey.key)
            {
                spContext->ProcessKeyDown(kakKeys[k].eRml, RmlModifiers(kKey.flags));
                break;
            }
        }
        if (kKey.ascii >= 32 && kKey.ascii <= 254)
        {
            spContext->ProcessTextInput(Rml::Character(C1Code(kKey.ascii)));
        }
    }
}

}

bool WantsKeys()
{
    Rml::Element* pFocus = KeyFocus();
    if (!pFocus)
    {
        return false;
    }
    if (pFocus->GetTagName() == "input")
    {
        const Rml::String kType = pFocus->GetAttribute<Rml::String>("type", "text");
        return kType == "text" || kType == "password" || DraggedRange(pFocus);
    }
    return OpenSelect(pFocus) != 0;
}

bool OwnsMouse()
{
    if (!sbReady)
    {
        return false;
    }
    const Document* pScreen = 0;
    for (int i = 0; i < kMaxDocuments; ++i)
    {
        const Document& kDoc = saDocuments[i];
        if (!kDoc.pDocument || !kDoc.bVisible)
        {
            continue;
        }
        if (kDoc.bPopup)
        {
            return kDoc.bOwnsInput;
        }
        if (!pScreen)
        {
            pScreen = &kDoc;
        }
    }
    return pScreen && pScreen->bOwnsInput;
}

bool IsEscSwallowed()
{
    if (sbEscLatch && !KeyDown(DIK_ESCAPE))
    {
        sbEscLatch = false;
    }
    return sbEscLatch || OpenSelect(KeyFocus()) != 0;
}

bool IsAcceptSwallowed()
{
    if (sbAcceptLatch && !KeyDown(DIK_RETURN) && !KeyDown(DIK_NUMPADENTER))
    {
        sbAcceptLatch = false;
    }
    return sbAcceptLatch || OpenSelect(KeyFocus()) != 0;
}

bool DumpKey(const char* pcName)
{
    for (size_t k = 0; pcName && k < sizeof(kakKeys) / sizeof(kakKeys[0]); ++k)
    {
        if (!strcmp(kakKeys[k].pcName, pcName))
        {
            QueueKey(kakKeys[k].ucKey, pcName[1] ? 0 : (unsigned char)pcName[0], 0);
            return true;
        }
    }
    return false;
}

void DumpText(const char* pcText)
{
    for (; pcText && *pcText; ++pcText)
    {
        QueueKey(0, (unsigned char)*pcText, 0);
    }
}

void BeginFrame()
{
    siArms = 0;
    if (sbReady)
    {
        try
        {
            HeapScope kScope;
            FeedKeys();
        }
        catch (const std::bad_alloc&)
        {
            Abandon(kHeapFull);
            return;
        }
    }
    else
    {
        siKeyCount = 0;
    }
    FeedMouse();
    DispatchEvents();
}

void Update(float fDeltaTime)
{
    (void)fDeltaTime;
    if (gUiDumpDir[0])
    {
        ++gUiDumpUpdates;
    }
    if (!sbReady)
    {
        return;
    }
    try
    {
        HeapScope kScope;
#ifndef NDEBUG
        PollReload();
#endif
        DropStaleValues();
        ApplyVisibility();
        spContext->Update();
        if (sbDataDirty)
        {
            sbDataDirty = false;
            UiFlashy::Wake();
        }
        SuspendParked();
        TrimParked();
    }
    catch (const std::bad_alloc&)
    {
        Abandon(kHeapFull);
        return;
    }
    CheckRenderer();
}

float FrameScale()
{
    return GameState::GetState() == kShellState ? 1.0f : RedInterfaceScreen::GetLayoutScale();
}

int FontBaseline(const RedFont* pFont)
{
    if (!pFont)
    {
        return 0;
    }
    const RedFont::Glyph* pGlyph = pFont->FindGlyph('H');
    if (pGlyph)
    {
        return pGlyph->bottom;
    }
    int iBottom = 0;
    for (unsigned short c = 'A'; c <= 'Z'; ++c)
    {
        pGlyph = pFont->FindGlyph(c);
        if (pGlyph && pGlyph->bottom > iBottom)
        {
            iBottom = pGlyph->bottom;
        }
    }
    return iBottom;
}

const char* FaceName(Rml::Element* pElement)
{
    if (!spFonts || !pElement)
    {
        return 0;
    }
    const Rml::FontFaceHandle hFace = pElement->GetFontFaceHandle();
    return hFace ? spFonts->FaceName(hFace) : 0;
}

void TextToUtf8(const unsigned short* pusText, int iMaxUnits, std::string& kOut)
{
    WideToUtf8(pusText, iMaxUnits, kOut);
}

Rml::FontFaceHandle FaceHandle(const char* pcFamily, int iSize)
{
    if (!spFonts || iSize < 1 || iSize > kMaxFontPixels)
    {
        return 0;
    }
    char acFamily[32];
    size_t i = 0;
    for (; pcFamily[i] && i + 1 < sizeof(acFamily); ++i)
    {
        const char c = pcFamily[i];
        acFamily[i] = (c >= 'A' && c <= 'Z') ? (char)(c - 'A' + 'a') : c;
    }
    acFamily[i] = 0;
    return spFonts->GetFontFaceHandle(acFamily, Rml::Style::FontStyle::Normal, Rml::Style::FontWeight::Normal, iSize);
}

bool FaceMetrics(int iSize, float& rfAscent, float& rfDescent)
{
    if (!spFonts || iSize < 1 || iSize > kMaxFontPixels)
    {
        return false;
    }
    if (!sabFaceMetrics[iSize])
    {
        const Rml::FontFaceHandle hFace = FaceHandle(kFontFamily, iSize);
        if (!hFace)
        {
            return false;
        }
        const Rml::FontMetrics& kMetrics = spFonts->GetFontMetrics(hFace);
        safFaceAscent[iSize] = kMetrics.ascent;
        safFaceDescent[iSize] = kMetrics.descent;
        sabFaceMetrics[iSize] = true;
    }
    rfAscent = safFaceAscent[iSize];
    rfDescent = safFaceDescent[iSize];
    return true;
}

bool ColumnInk(const unsigned char* pucAlpha, int iStride, int iRows, double& rdInk, double& rdMid)
{
    bool bIn = false;
    rdInk = 0.0;
    rdMid = 0.0;
    for (int y = 0; y < iRows; ++y)
    {
        const double dA = pucAlpha[y * iStride] / 255.0;
        if (dA > 0.0)
        {
            bIn = true;
            rdInk += dA;
            rdMid += dA * (y + 0.5);
        }
        else if (bIn)
        {
            break;
        }
    }
    if (!(rdInk > 0.0))
    {
        return false;
    }
    rdMid /= rdInk;
    return true;
}

int DensestColumn(const unsigned char* pucAlpha, int iStride, int iColumns, int iRows)
{
    int iBest = -1;
    double dBest = -1.0;
    for (int x = 0; x < iColumns; ++x)
    {
        double dSum = 0.0;
        for (int y = 0; y < iRows; ++y)
        {
            dSum += pucAlpha[y * iStride + x];
        }
        if (dSum > dBest)
        {
            dBest = dSum;
            iBest = x;
        }
    }
    return iBest;
}

bool FaceInkPixels(int iSize, float& rfInk)
{
    if (!spFonts || iSize < 1 || iSize > kMaxFontPixels)
    {
        return false;
    }
    if (!sabFaceInk[iSize])
    {
        const Rml::FontFaceHandle hFace = FaceHandle(kShellFamily, iSize);
        if (!hFace)
        {
            return false;
        }
        static const Rml::String skLanguage;
        const Rml::TextShapingContext kShaping = { skLanguage };
        spFonts->GetStringWidth(hFace, "H", kShaping, Rml::Character::Null);
        const Rml::FontGlyphMap& kGlyphs = reinterpret_cast<Rml::FontFaceHandleDefault*>(hFace)->GetGlyphs();
        const Rml::FontGlyphMap::const_iterator it = kGlyphs.find(Rml::Character('H'));
        if (it == kGlyphs.end())
        {
            return false;
        }
        const Rml::FontGlyph& kGlyph = it->second;
        const int iW = kGlyph.bitmap_dimensions.x;
        const int iH = kGlyph.bitmap_dimensions.y;
        if (!kGlyph.bitmap_data || kGlyph.color_format != Rml::ColorFormat::A8 || iW < 1 || iH < 1)
        {
            return false;
        }
        const int iColumn = DensestColumn(kGlyph.bitmap_data, iW, iW, iH);
        double dInk = 0.0;
        double dMid = 0.0;
        if (iColumn < 0 || !ColumnInk(kGlyph.bitmap_data + iColumn, iW, iH, dInk, dMid))
        {
            return false;
        }
        safFaceInk[iSize] = (float)((double)kGlyph.bearing.y - dMid);
        sabFaceInk[iSize] = true;
    }
    rfInk = safFaceInk[iSize];
    return true;
}

float DpRatio()
{
    if (sbHaveRect)
    {
        return sfDpRatio;
    }
    RECT kRc = { 0, 0, 0, 0 };
    if (!hGlobalWnd || !GetClientRect(hGlobalWnd, &kRc) || kRc.right <= 0 || kRc.bottom <= 0)
    {
        return 0.0f;
    }
    float fDpRatio = 0.0f;
    FrameRect((unsigned int)kRc.right, (unsigned int)kRc.bottom, fDpRatio);
    return fDpRatio;
}

bool FaceSpan(float fSizeDp, float& rfSpanDp)
{
    const float fDpRatio = DpRatio();
    if (!(fSizeDp > 0.0f) || !(fDpRatio > 0.0f) || !sbReady)
    {
        return false;
    }
    float fAscent = 0.0f;
    float fDescent = 0.0f;
    try
    {
        HeapScope kScope;
        if (!FaceMetrics((int)(fSizeDp * fDpRatio + 0.5f), fAscent, fDescent))
        {
            return false;
        }
    }
    catch (const std::bad_alloc&)
    {
        Abandon(kHeapFull);
        return false;
    }
    rfSpanDp = (fAscent - fDescent) / fDpRatio;
    return true;
}

bool FaceInk(float fSizeDp, float& rfInkDp)
{
    const float fDpRatio = DpRatio();
    if (!(fSizeDp > 0.0f) || !(fDpRatio > 0.0f) || !sbReady)
    {
        return false;
    }
    float fInk = 0.0f;
    try
    {
        HeapScope kScope;
        if (!FaceInkPixels((int)(fSizeDp * fDpRatio + 0.5f), fInk))
        {
            return false;
        }
    }
    catch (const std::bad_alloc&)
    {
        Abandon(kHeapFull);
        return false;
    }
    rfInkDp = fInk / fDpRatio;
    return true;
}

bool MagicGlyph(const RedFont* pFont, const char* pcName, UiMagicGlyph& kOut)
{
    memset(&kOut, 0, sizeof(kOut));
    kOut.uChar = RedTextElement::FindMagicChar(pcName);
    if (!pFont || !kOut.uChar)
    {
        return false;
    }
    if (const unsigned short* pusText = RedFont::GetGlyphText(kOut.uChar))
    {
        size_t i = 0;
        for (; pusText[i] && i < RedFont::kGlyphTextChars - 1; ++i)
        {
            kOut.ausText[i] = pusText[i];
        }
        kOut.ausText[i] = 0;
        kOut.bGlyph = true;
        return true;
    }
    const RedFont::Glyph* pGlyph = pFont->FindGlyph(kOut.uChar);
    if (!pGlyph)
    {
        return true;
    }
    kOut.bGlyph = true;
    kOut.iLeft = pGlyph->left;
    kOut.iTop = pGlyph->top;
    kOut.iRight = pGlyph->right;
    kOut.iBottom = pGlyph->bottom;
    kOut.iWidth = pGlyph->width;
    kOut.fU0 = pGlyph->uLeft;
    kOut.fV0 = pGlyph->vTop;
    kOut.fU1 = pGlyph->uRight;
    kOut.fV1 = pGlyph->vBottom;
    const RedTexture* pTexture = pFont->GetTexture(pGlyph->texnum);
    if (!pTexture || pGlyph->bottom <= pGlyph->top)
    {
        return true;
    }
    const CustomFontData& kData = RedFont::GetMagicCharFontData();
    for (unsigned int i = 0; kData.textureHashes_ && i < kData.numTextures_; ++i)
    {
        if (kData.textureHashes_[i] == pTexture->GetName())
        {
            kOut.uiTexture = pTexture->GetName();
            break;
        }
    }
    return true;
}

bool HudOpen()
{
    if (spHudContext[0])
    {
        return true;
    }
    if (sbHudTried || !Available())
    {
        return false;
    }
    sbHudTried = true;
    const CameraManager* pCameras = CameraManager::Instance();
    if (!pCameras || pCameras->GetNumCameras() != 1)
    {
        return false;
    }
    try
    {
        HeapScope kScope;
        if (!AdmitFile(kHudDocument, true) || !AdmitFile(kHudStyle, false))
        {
            return false;
        }
        const unsigned int uiWidth = RedInterfaceScreen::GetScreenWidth();
        const unsigned int uiHeight = RedInterfaceScreen::GetScreenHeight();
        for (unsigned int i = 0; i < kHudPasses; ++i)
        {
            spHudContext[i] = Rml::CreateContext(
                kHudContext[i],
                Rml::Vector2i(uiWidth ? (int)uiWidth : 1, uiHeight ? (int)uiHeight : 1));
            if (!spHudContext[i])
            {
                CloseHud();
                LOG(LogRender, Warning, "Ui HUD context not created, using the old HUD");
                return false;
            }
            spFiles->ExpectDocument(true);
            Rml::ElementDocument* pDocument = spHudContext[i]->LoadDocument(kHudDocument);
            spFiles->ExpectDocument(false);
            if (!pDocument)
            {
                CloseHud();
                LOG(LogRender, Warning, "Ui HUD document %s not loaded, using the old HUD",
                    kHudDocument);
                return false;
            }
            pDocument->SetClass(kHudPassClass[i], true);
            pDocument->Show(Rml::ModalFlag::None, Rml::FocusFlag::None);
            spHudDocument[i] = pDocument;
        }
    }
    catch (const std::bad_alloc&)
    {
        Abandon(kHeapFull);
        return false;
    }
    return true;
}

Rml::ElementDocument* HudDocument(unsigned int uiPass)
{
    return uiPass < kHudPasses ? spHudDocument[uiPass] : 0;
}

void HudPass(unsigned int uiPass)
{
    if (!sbReady || uiPass >= kHudPasses || !spHudContext[uiPass])
    {
        UiHud::RedrawSkipped(uiPass);
        return;
    }
    suiHudPass = uiPass;
    RedRenderer::pcFlush(RENDERPHASE_ALL);
    RedGetBackendD3D11().RunHudPass();
}

void HudTint(const unsigned char* pucTint)
{
    if (sbInHudPass && spRenderer)
    {
        spRenderer->SetTint(Rml::ColourbPremultiplied(pucTint[0], pucTint[1], pucTint[2], pucTint[3]));
    }
}

void HudRelease()
{
    sbHudTried = false;
    if (!sbReady || !spHudContext[0])
    {
        return;
    }
    try
    {
        HeapScope kScope;
        CloseHud();
    }
    catch (const std::bad_alloc&)
    {
        Abandon(kHeapFull);
    }
}

int OpenLoadScreen()
{
    const int iHandle = Open("load.rml", kLoadTable);
    if (iHandle)
    {
        Show(iHandle, true);
        sbLoadScreen = true;
    }
    return iHandle;
}

void CloseLoadScreen(int iHandle)
{
    sbLoadScreen = false;
    Close(iHandle);
}

void ReleaseDocuments()
{
    if (!sbReady)
    {
        return;
    }
    UiFlashy::Reset();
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
