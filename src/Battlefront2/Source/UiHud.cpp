#include <math.h>
#include <stdio.h>
#include <string.h>

#include <utility>

#include <RmlUi/Core/Context.h>
#include <RmlUi/Core/Element.h>
#include <RmlUi/Core/ElementDocument.h>
#include <RmlUi/Core/ElementInstancer.h>
#include <RmlUi/Core/ElementText.h>
#include <RmlUi/Core/Geometry.h>
#include <RmlUi/Core/Mesh.h>
#include <RmlUi/Core/Property.h>
#include <RmlUi/Core/RenderManager.h>
#include <RmlUi/Core/StyleTypes.h>
#include <RmlUi/Core/Texture.h>

#include "UiHud.h"
#include "UiSystem.h"
#include "CameraManager.h"
#include "ChatMessageDisplay.h"
#include "RedEngineFL/Application/pc/pcFLRender.h"
#include "HUDElement.h"
#include "HUDManager.h"
#include "PebbleFL/Common/PblHashTable.h"
#include "PebbleFL/Common/PblUnicode.h"
#include "RedEngineFL/Graphics/PC/pcRedRenderer.h"
#include "RedEngineFL/Graphics/PC/pcRedShader.h"
#include "RedEngineFL/Graphics/PC/pcRedTexture.h"
#include "RedEngineFL/Interface/Red3DModelElementLite.h"
#include "RedEngineFL/Interface/RedBitmapElement.h"
#include "RedEngineFL/Interface/RedBorderElement.h"
#include "RedEngineFL/Interface/RedFont.h"
#include "RedEngineFL/Interface/RedInterfaceScreen.h"
#include "RedEngineFL/Interface/RedMagicStrings.h"
#include "RedEngineFL/Interface/RedTextElement.h"
#include "RedEngineFL/Util/RedLog.h"

namespace UiHud
{

namespace
{

enum Kind
{
    kKindBitmap,
    kKindBorder,
    kKindText,
    kKindModel,
    kKindMasked,
    kKindOther
};

const unsigned int kSlots = 1024;
const unsigned int kMaxMaps = 8;
const unsigned int kMaxDepth = 64;
const unsigned int kPasses = RedInterfaceScreen::kMirrorPasses;
const unsigned int kMaxVertices = RedBorderElement::kNumVertices;
const unsigned int kMaxIndices = 54;

struct FontClass
{
    const unsigned int* puiHash;
    const char* pcClass;
    float fSize;
};

const FontClass kaFonts[] = {
    { &RedFont::GAMEFONT_LARGE, "hudtext hf-large", 14.0f },
    { &RedFont::GAMEFONT_MEDIUM, "hudtext hf-medium", 12.6f },
    { &RedFont::GAMEFONT_SMALL, "hudtext hf-small", 11.9f },
    { &RedFont::GAMEFONT_TINY, "hudtext hf-tiny", 8.4f },
    { &RedFont::GAMEFONT_SUPER_TINY, "hudtext hf-tiny", 8.4f },
};

class Quad : public Rml::Element
{
public:
    struct Line
    {
        Quad* pText;
        Quad* pShadow;
        unsigned int uiHash;
        float fLeft;
        float fTop;
        float fShadowLeft;
        float fShadowTop;
        int iSize;
        bool bOn;
        bool bShadowOn;
        bool bIcons;
    };

    explicit Quad(const Rml::String& kTag)
        : Rml::Element(kTag), muiCount(0), muiTexture(0), muiFrame(0), miPos(-1), muiKey(0),
          muiLines(0), miAlign(-1), mfWidth(-1.0f), mfIconWidth(-1.0f), miFont(-1), miSoft(0),
          mbBox(false), mbBuilt(false), mbHidden(false), mbIcon(false), mbLine(false), mbDraw(false)
    {
        memset(&mkGlyph, 0, sizeof(mkGlyph));
        memset(maucTint, 0, sizeof(maucTint));
        memset(maucColor, 0, sizeof(maucColor));
    }

    void IsolateDisplayLeaf()
    {
        ForceLocalStackingContext();
    }

    void DrawDisplayLeaf()
    {
        Render();
    }

    void LineColor(Rml::Colourb kColor, bool bTwoCoats)
    {
        maucColor[0] = kColor.red;
        maucColor[1] = kColor.green;
        maucColor[2] = kColor.blue;
        maucColor[3] = kColor.alpha;
        if (bTwoCoats)
        {
            kColor.alpha = (Rml::byte)(255.0f * (1.0f - sqrtf(1.0f - kColor.alpha / 255.0f)) + 0.5f);
        }
        Tint(kColor.ToPremultiplied(1.0f));
    }

    void Tint(Rml::ColourbPremultiplied kTint)
    {
        maucTint[0] = kTint.red;
        maucTint[1] = kTint.green;
        maucTint[2] = kTint.blue;
        maucTint[3] = kTint.alpha;
    }

    void Hide()
    {
        mbDraw = false;
        if (mbBox && !mbHidden)
        {
            mbHidden = true;
            SetProperty(Rml::PropertyId::Visibility, Rml::Property(Rml::Style::Visibility::Hidden));
        }
    }

    void ShowBox()
    {
        mbBox = true;
        if (mbHidden)
        {
            mbHidden = false;
            RemoveProperty(Rml::PropertyId::Visibility);
        }
    }

    void Set(const Rml::Vertex* pVertices, unsigned int uiCount, const int* piIndices,
             unsigned int uiIndices, unsigned int uiTexture, Rml::Vector2f kTranslation,
             Rml::ColourbPremultiplied kTint)
    {
        Rml::RenderManager* pManager = GetRenderManager();
        if (!pManager)
        {
            mbDraw = false;
            return;
        }
        mkTranslation = kTranslation;
        Tint(kTint);
        if (uiTexture != muiTexture)
        {
            muiTexture = uiTexture;
            mkTexture = Rml::Texture();
            if (uiTexture)
            {
                char acSource[16];
                snprintf(acSource, sizeof(acSource), "lvl:#%08x", uiTexture);
                mkTexture = pManager->LoadTexture(acSource);
            }
        }
        if (!mkGeometry || uiCount != muiCount ||
            memcmp(pVertices, maVertices, uiCount * sizeof(Rml::Vertex)) != 0)
        {
            muiCount = uiCount;
            memcpy(maVertices, pVertices, uiCount * sizeof(Rml::Vertex));
            Rml::Mesh kMesh = mkGeometry.Release(Rml::Geometry::ReleaseMode::ClearMesh);
            kMesh.vertices.assign(pVertices, pVertices + uiCount);
            kMesh.indices.assign(piIndices, piIndices + uiIndices);
            mkGeometry = pManager->MakeGeometry(std::move(kMesh));
        }
        mbDraw = true;
    }

    bool Mesh(float* pfRect, float* pfUv, unsigned char* pucColor)
    {
        if (!mbDraw || !muiCount)
        {
            return false;
        }
        const Rml::Vector2f kAt = mkTranslation + GetAbsoluteOffset(Rml::BoxArea::Border);
        for (unsigned int i = 0; i < muiCount; ++i)
        {
            const Rml::Vector2f kPos = maVertices[i].position + kAt;
            pfRect[0] = i && pfRect[0] < kPos.x ? pfRect[0] : kPos.x;
            pfRect[1] = i && pfRect[1] < kPos.y ? pfRect[1] : kPos.y;
            pfRect[2] = i && pfRect[2] > kPos.x ? pfRect[2] : kPos.x;
            pfRect[3] = i && pfRect[3] > kPos.y ? pfRect[3] : kPos.y;
        }
        pfUv[0] = maVertices[0].tex_coord.x;
        pfUv[1] = maVertices[0].tex_coord.y;
        pfUv[2] = maVertices[muiCount - 1].tex_coord.x;
        pfUv[3] = maVertices[muiCount - 1].tex_coord.y;
        memcpy(pucColor, maucTint, sizeof(maucTint));
        return true;
    }

    unsigned int muiCount;
    unsigned int muiTexture;
    unsigned int muiFrame;
    int miPos;
    Rml::Vector<Line> mkLines;
    UiSystem::UiMagicGlyph mkGlyph;
    unsigned int muiKey;
    unsigned int muiLines;
    unsigned char maucTint[4];
    unsigned char maucColor[4];
    int miAlign;
    float mfWidth;
    float mfIconWidth;
    int miFont;
    int miSoft;
    bool mbBox;
    bool mbBuilt;
    bool mbHidden;
    bool mbIcon;
    bool mbLine;

protected:
    virtual void OnRender()
    {
        if (mbLine)
        {
            UiSystem::HudTint(maucTint);
        }
        else if (mbDraw && mkGeometry)
        {
            UiSystem::HudTint(maucTint);
            mkGeometry.Render(mkTranslation + GetAbsoluteOffset(Rml::BoxArea::Border), mkTexture);
            const Quad* pLine = mbIcon ? dynamic_cast<const Quad*>(GetParentNode()) : 0;
            if (pLine)
            {
                UiSystem::HudTint(pLine->maucTint);
            }
        }
    }

private:
    Rml::Geometry mkGeometry;
    Rml::Texture mkTexture;
    Rml::Vector2f mkTranslation;
    Rml::Vertex maVertices[kMaxVertices];
    bool mbDraw;
};

struct Record
{
    RedInterfaceElement* pElement;
    PblMatrix mContext;
    RedColor kColor;
    float afBox[4];
    float afShadow[4];
    unsigned int uiStamp;
    unsigned int uiSkipped;
    Quad* pQuad;
    Quad* pShadow;
    unsigned char ucKind;
    unsigned char ucPass;
    bool bMirror;
};

struct Entry
{
    float afBox[4];
    int iRecord;
    bool bKept;
};

Record saRecords[kSlots];
Record saSpare[kSlots];
unsigned int suiRecords = 0;
Entry saEntries[kSlots];
unsigned int suiEntries = 0;
unsigned int sauKept[kSlots];
bool sbPassOverflow = false;
bool sbOverflowLogged = false;
const RedInterfaceElement* sapMaps[kMaxMaps];
unsigned int suiMaps = 0;
const RedInterfaceElement* spTip = 0;
unsigned int suiStamp = 1;
bool sbRegistered = false;
int saiMirror[kPasses][kSlots];
unsigned int sauMirrored[kPasses];
unsigned int sauVisited[kPasses];
unsigned int suiDisplayStart;

unsigned int Slot(const RedInterfaceElement* pElement)
{
    const size_t uiKey = (size_t)pElement >> 4;
    return (unsigned int)((uiKey * 2654435761u) & (kSlots - 1));
}

int FindOrAdd(Record* pTable, RedInterfaceElement* pElement, unsigned int& ruiCount)
{
    unsigned int uiSlot = Slot(pElement);
    for (unsigned int i = 0; i < kSlots; ++i, uiSlot = (uiSlot + 1) & (kSlots - 1))
    {
        if (pTable[uiSlot].pElement == pElement)
        {
            return (int)uiSlot;
        }
        if (!pTable[uiSlot].pElement)
        {
            memset(&pTable[uiSlot], 0, sizeof(pTable[uiSlot]));
            pTable[uiSlot].pElement = pElement;
            ++ruiCount;
            return (int)uiSlot;
        }
    }
    return -1;
}

void Compact()
{
    if (suiRecords < kSlots / 4 * 3)
    {
        return;
    }
    memset(saSpare, 0, sizeof(saSpare));
    unsigned int uiCount = 0;
    for (unsigned int i = 0; i < kSlots; ++i)
    {
        if (saRecords[i].pElement && (saRecords[i].uiStamp + 1 >= suiStamp || saRecords[i].pQuad))
        {
            const int iSlot = FindOrAdd(saSpare, saRecords[i].pElement, uiCount);
            saSpare[iSlot] = saRecords[i];
        }
    }
    memcpy(saRecords, saSpare, sizeof(saRecords));
    suiRecords = uiCount;
}

void LogOverflow()
{
    if (!sbOverflowLogged)
    {
        sbOverflowLogged = true;
        LOG(LogRender, Warning, "Ui HUD mirror: more than %u HUD leaves, the rest stay engine-drawn",
            kSlots);
    }
}

void FindElements()
{
    suiMaps = 0;
    spTip = 0;
    const unsigned int uiMap = PblHash("map");
    const unsigned int uiTip = PblHash("player1tooltipsTEXT");
    for (HUD::Element* pElement = HUD::Element::GetFirst(); pElement; pElement = HUD::Element::GetNext(pElement))
    {
        if (pElement->GetNameHash() == uiTip)
        {
            spTip = pElement->mElement;
        }
        const HUD::Item::Factory* pFactory = pElement->GetFactory();
        if (suiMaps < kMaxMaps && pFactory && pFactory->mHashID == uiMap && pElement->mElement)
        {
            sapMaps[suiMaps++] = pElement->mElement;
        }
    }
}

bool InMap(const RedInterfaceElement* pElement)
{
    const RedInterfaceElement* pAt = pElement;
    for (unsigned int uiDepth = 0; pAt && uiDepth < kMaxDepth; ++uiDepth)
    {
        for (unsigned int i = 0; i < suiMaps; ++i)
        {
            if (sapMaps[i] == pAt)
            {
                return true;
            }
        }
        if (pAt->IsScreenGroup())
        {
            return false;
        }
        pAt = pAt->GetGroup();
    }
    return false;
}

void Clear4(float* pfBox)
{
    pfBox[0] = pfBox[1] = pfBox[2] = pfBox[3] = 0.0f;
}

void Bounds(const float* pfX, const float* pfY, unsigned int uiStride, unsigned int uiCount,
            float* pfLocal)
{
    for (unsigned int i = 0; i < uiCount; ++i)
    {
        const float fX = *(const float*)((const char*)pfX + i * uiStride);
        const float fY = *(const float*)((const char*)pfY + i * uiStride);
        pfLocal[0] = i && pfLocal[0] < fX ? pfLocal[0] : fX;
        pfLocal[1] = i && pfLocal[1] < fY ? pfLocal[1] : fY;
        pfLocal[2] = i && pfLocal[2] > fX ? pfLocal[2] : fX;
        pfLocal[3] = i && pfLocal[3] > fY ? pfLocal[3] : fY;
    }
}

unsigned char Measure(RedInterfaceElement* pElement, const PblMatrix& mContext, float* pfBox,
                      float* pfShadow)
{
    Clear4(pfBox);
    Clear4(pfShadow);
    float afLocal[4];
    float afIgnore[4];
    if (pElement->IsModel())
    {
        RedInterfaceScreen::ProjectModelBox(*static_cast<Red3DModelElementLite*>(pElement),
                                            mContext, pfBox);
        return kKindModel;
    }
    if (pElement->IsBitmap())
    {
        const RedBitmapElement* pBitmap = static_cast<RedBitmapElement*>(pElement);
        const RedBitmapElement::BitmapVertexT* pVertices = pBitmap->GetDrawnVertices();
        Bounds(&pVertices[0].x, &pVertices[0].y, sizeof(pVertices[0]), 4, afLocal);
        RedInterfaceScreen::ProjectDrawnBox(mContext, afLocal[0], afLocal[1], afLocal[2],
                                            afLocal[3], pfBox,
                                            pBitmap->GetStyle() == RedBitmapElement::BITMAP_STYLE_SHADOW
                                                ? pfShadow
                                                : afIgnore);
        return pElement->IsMaskedBitmap() ? kKindMasked : kKindBitmap;
    }
    if (pElement->IsBorderElement())
    {
        const RedBorderElement* pBorder = static_cast<RedBorderElement*>(pElement);
        if (pBorder->CanRender())
        {
            const RedBorderElement::Vertex* pVertices = pBorder->GetDrawnVertices();
            Bounds(&pVertices[0].x, &pVertices[0].y, sizeof(pVertices[0]),
                   RedBorderElement::kNumVertices, afLocal);
            RedInterfaceScreen::ProjectDrawnBox(mContext, afLocal[0], afLocal[1], afLocal[2],
                                                afLocal[3], pfBox,
                                                pBorder->IsShadowed() ? pfShadow : afIgnore);
        }
        return kKindBorder;
    }
    if (pElement->IsText())
    {
        const RedTextElement* pText = static_cast<RedTextElement*>(pElement);
        if (pText->GetDrawnRect(afLocal[0], afLocal[1], afLocal[2], afLocal[3]))
        {
            RedInterfaceScreen::ProjectDrawnBox(
                mContext, afLocal[0], afLocal[1], afLocal[2], afLocal[3], pfBox,
                pText->m_eStyle == RedGlyphCacheElement::TEXT_STYLE_SHADOW ? pfShadow : afIgnore);
        }
        return kKindText;
    }
    pfBox[2] = (float)RedInterfaceScreen::GetScreenWidth();
    pfBox[3] = (float)RedInterfaceScreen::GetScreenHeight();
    return kKindOther;
}

void Union(const float* pfA, const float* pfB, float* pfOut)
{
    const bool bA = pfA[0] < pfA[2] && pfA[1] < pfA[3];
    const bool bB = pfB[0] < pfB[2] && pfB[1] < pfB[3];
    for (unsigned int i = 0; i < 4; ++i)
    {
        const float fA = pfA[i];
        const float fB = pfB[i];
        const float fJoin = i < 2 ? (fA < fB ? fA : fB) : (fA > fB ? fA : fB);
        pfOut[i] = bA && bB ? fJoin : (bA ? fA : fB);
    }
}

bool Overlap(const float* pfA, const float* pfB)
{
    return pfA[0] < pfB[2] && pfB[0] < pfA[2] && pfA[1] < pfB[3] && pfB[1] < pfA[3];
}

int FontIndex(const RedFont* pFont)
{
    for (unsigned int i = 0; pFont && i < sizeof(kaFonts) / sizeof(kaFonts[0]); ++i)
    {
        if (pFont->m_crcName == *kaFonts[i].puiHash)
        {
            return (int)i;
        }
    }
    return -1;
}

const unsigned int kMaxTextLines = 80;

bool TextDrawable(const RedTextElement* pText, const float* pfBox)
{
    if (!(pfBox[0] < pfBox[2] && pfBox[1] < pfBox[3]) || FontIndex(pText->GetFont()) < 0 ||
        pText->GetBlendMode() == RedInterfaceElement::BLEND_ADDITIVE ||
        pText->m_uiCursorPos != 0xffff || pText->m_uiNumLines >= kMaxTextLines)
    {
        return false;
    }
    if (pText->m_uiWidth)
    {
        const int iExtent = pText->m_uiNumLines > 1 ? (int)pText->m_uiMaxLineExtent
                                                    : (int)pText->m_iTextExtent;
        if (iExtent - pText->m_iSpacing > (int)pText->m_uiWidth)
        {
            return false;
        }
    }
    return true;
}

bool Drawable(RedInterfaceElement* pElement, unsigned char ucKind, const float* pfBox)
{
    if (ucKind == kKindBitmap)
    {
        return static_cast<RedBitmapElement*>(pElement)->m_pInterfaceBitmapShader != 0;
    }
    if (ucKind == kKindText)
    {
        return TextDrawable(static_cast<RedTextElement*>(pElement), pfBox);
    }
    return ucKind == kKindBorder && static_cast<RedBorderElement*>(pElement)->CanRender();
}

void Unflag(RedInterfaceElement* pElement, unsigned int uiDepth)
{
    pElement->SetMirrored(false);
    if (!pElement->IsGroup() || uiDepth >= kMaxDepth)
    {
        return;
    }
    RedGroupElement* pGroup = static_cast<RedGroupElement*>(pElement);
    for (PblList<RedInterfaceElement>::Itor it = pGroup->m_children.Begin();
         it != pGroup->m_children.End(); ++it)
    {
        Unflag(it, uiDepth + 1);
    }
}

void Renumber(Rml::ElementDocument* pDocument)
{
    const int iCount = pDocument->GetNumChildren();
    for (int i = 0; i < iCount; ++i)
    {
        Quad* pQuad = dynamic_cast<Quad*>(pDocument->GetChild(i));
        if (pQuad)
        {
            pQuad->miPos = i;
        }
    }
}

Quad* Place(Quad*& rpQuad, int& riLast, Rml::ElementDocument* pDocument)
{
    if (!rpQuad)
    {
        Rml::ElementPtr pNew = pDocument->CreateElement("hudquad");
        Quad* pQuad = dynamic_cast<Quad*>(pNew.get());
        if (!pQuad)
        {
            return 0;
        }
        if (pDocument == UiSystem::HudDocument(RedInterfaceScreen::kCppHudPass))
        {
            pQuad->IsolateDisplayLeaf();
        }
        pDocument->InsertBefore(std::move(pNew), pDocument->GetChild(riLast + 1));
        rpQuad = pQuad;
        Renumber(pDocument);
    }
    else if (rpQuad->miPos <= riLast)
    {
        Rml::ElementPtr pMoved = pDocument->RemoveChild(rpQuad);
        pDocument->InsertBefore(std::move(pMoved), pDocument->GetChild(riLast));
        Renumber(pDocument);
    }
    rpQuad->muiFrame = suiStamp;
    riLast = rpQuad->miPos;
    return rpQuad;
}

Rml::ColourbPremultiplied Premultiply(const RedColor& kColor, bool bAdditive)
{
    const unsigned int uiA = kColor.a;
    return Rml::ColourbPremultiplied((Rml::byte)((kColor.r * uiA + 127) / 255),
                                     (Rml::byte)((kColor.g * uiA + 127) / 255),
                                     (Rml::byte)((kColor.b * uiA + 127) / 255),
                                     (Rml::byte)(bAdditive ? 0 : uiA));
}

void Fill(const Record& rRecord, Rml::Vertex* pVertices, Rml::Vertex* pShadow,
          Rml::Vector2f& rkAt, Rml::Vector2f& rkShadowAt, unsigned int& ruiCount, int* piIndices,
          unsigned int& ruiIndices, unsigned int& ruiTexture, bool& rbShadow,
          Rml::ColourbPremultiplied& rkTint, Rml::ColourbPremultiplied& rkShadowTint)
{
    float afX[kMaxVertices];
    float afY[kMaxVertices];
    float afU[kMaxVertices];
    float afV[kMaxVertices];
    bool bAdditive;
    if (rRecord.ucKind == kKindBitmap)
    {
        const RedBitmapElement* pBitmap = static_cast<RedBitmapElement*>(rRecord.pElement);
        const RedBitmapElement::BitmapVertexT* pDrawn = pBitmap->GetDrawnVertices();
        ruiCount = 4;
        for (unsigned int i = 0; i < 4; ++i)
        {
            afX[i] = pDrawn[i].x;
            afY[i] = pDrawn[i].y;
            afU[i] = pDrawn[i].u0;
            afV[i] = pDrawn[i].v0;
        }
        static const int saiStrip[6] = { 0, 1, 2, 2, 1, 3 };
        memcpy(piIndices, saiStrip, sizeof(saiStrip));
        ruiIndices = 6;
        ruiTexture = pBitmap->GetTextureHash();
        bAdditive = pBitmap->GetBlendMode() == RedInterfaceElement::BLEND_ADDITIVE;
        rbShadow = pBitmap->GetStyle() == RedBitmapElement::BITMAP_STYLE_SHADOW;
    }
    else
    {
        const RedBorderElement* pBorder = static_cast<RedBorderElement*>(rRecord.pElement);
        const RedBorderElement::Vertex* pDrawn = pBorder->GetDrawnVertices();
        ruiCount = RedBorderElement::kNumVertices;
        for (unsigned int i = 0; i < ruiCount; ++i)
        {
            afX[i] = pDrawn[i].x;
            afY[i] = pDrawn[i].y;
            afU[i] = pDrawn[i].u;
            afV[i] = pDrawn[i].v;
        }
        ruiIndices = 0;
        for (int r = 0; r < 3; ++r)
        {
            for (int c = 0; c < 3; ++c)
            {
                const int iTop = r * 4 + c;
                const int iBottom = iTop + 4;
                piIndices[ruiIndices++] = iTop;
                piIndices[ruiIndices++] = iBottom;
                piIndices[ruiIndices++] = iTop + 1;
                piIndices[ruiIndices++] = iTop + 1;
                piIndices[ruiIndices++] = iBottom;
                piIndices[ruiIndices++] = iBottom + 1;
            }
        }
        ruiTexture = pBorder->GetTextureHash();
        bAdditive = pBorder->GetBlendMode() == RedInterfaceElement::BLEND_ADDITIVE;
        rbShadow = pBorder->IsShadowed();
    }
    rbShadow = rbShadow && !bAdditive;
    rkTint = Premultiply(rRecord.kColor, bAdditive);
    rkShadowTint = Rml::ColourbPremultiplied(0, 0, 0, (Rml::byte)(rRecord.kColor.a >> 1));
    const Rml::ColourbPremultiplied kWhite(255, 255, 255, 255);
    for (unsigned int i = 0; i < ruiCount; ++i)
    {
        float fX, fY, fSX, fSY;
        RedInterfaceScreen::ProjectPoint(rRecord.mContext, afX[i], afY[i], fX, fY, fSX, fSY);
        if (i == 0)
        {
            rkAt = Rml::Vector2f(floorf(fX + 0.5f), floorf(fY + 0.5f));
            rkShadowAt = Rml::Vector2f(floorf(fSX + 0.5f), floorf(fSY + 0.5f));
        }
        pVertices[i].position = Rml::Vector2f(fX, fY) - rkAt;
        pVertices[i].colour = kWhite;
        pVertices[i].tex_coord = Rml::Vector2f(afU[i], afV[i]);
        pShadow[i].position = Rml::Vector2f(fSX, fSY) - rkShadowAt;
        pShadow[i].colour = kWhite;
        pShadow[i].tex_coord = pVertices[i].tex_coord;
    }
}

void Show(Quad* pQuad, bool bDraw, const Rml::Vertex* pVertices, unsigned int uiCount,
          const int* piIndices, unsigned int uiIndices, unsigned int uiTexture,
          Rml::Vector2f kAt, Rml::ColourbPremultiplied kTint)
{
    if (!pQuad)
    {
        return;
    }
    if (bDraw)
    {
        pQuad->Set(pVertices, uiCount, piIndices, uiIndices, uiTexture, kAt, kTint);
    }
    else
    {
        pQuad->Hide();
    }
}

const unsigned int kWrapUnits = 1024;
const unsigned int kMaxIcons = 32;

unsigned int Mix(unsigned int uiHash, unsigned int uiValue)
{
    for (unsigned int i = 0; i < 4; ++i, uiValue >>= 8)
    {
        uiHash = (uiHash ^ (uiValue & 0xFF)) * 16777619u;
    }
    return uiHash;
}

unsigned int MixFloat(unsigned int uiHash, float fValue)
{
    unsigned int uiBits;
    memcpy(&uiBits, &fValue, sizeof(uiBits));
    return Mix(uiHash, uiBits);
}

unsigned int TextKey(RedTextElement* pText)
{
    unsigned int uiHash = 2166136261u;
    const unsigned short* pusText = pText->m_text.GetData();
    for (unsigned int i = 0; pusText && i < kWrapUnits && pusText[i]; ++i)
    {
        uiHash = Mix(uiHash, pusText[i]);
    }
    uiHash = Mix(uiHash, (unsigned int)(size_t)pText->GetFont());
    uiHash = Mix(uiHash, pText->m_uiWidth | ((unsigned int)pText->m_uiHeight << 16));
    uiHash = MixFloat(uiHash, pText->m_fScaleX);
    uiHash = MixFloat(uiHash, pText->m_fScaleY);
    uiHash = Mix(uiHash, (unsigned short)pText->m_iSpacing | ((unsigned int)(unsigned short)pText->m_leading << 16));
    uiHash = Mix(uiHash, pText->m_halign | (pText->m_valign << 2) | (pText->m_break << 4) |
                             ((unsigned int)pText->m_eStyle << 8) | ((unsigned int)pText->m_bUnknown0090 << 16));
    uiHash = Mix(uiHash, pText->m_uiTabSpacing | ((unsigned int)pText->m_uiNumLines << 16));
    uiHash = Mix(uiHash, (unsigned short)pText->m_iTextExtent | ((unsigned int)pText->m_uiMaxLineExtent << 16));
    return uiHash;
}

unsigned short AnyMagicChar(const char* pcName)
{
    return RedTextElement::FindMagicChar(pcName);
}

void ClearChildren(Rml::Element* pElement)
{
    while (pElement->GetNumChildren() > 0)
    {
        pElement->RemoveChild(pElement->GetChild(0));
    }
}

void SetOn(Rml::Element* pElement, bool& rbOn, bool bOn)
{
    if (pElement && rbOn != bOn)
    {
        rbOn = bOn;
        if (bOn)
        {
            pElement->RemoveProperty(Rml::PropertyId::Display);
        }
        else
        {
            pElement->SetProperty(Rml::PropertyId::Display, Rml::Property(Rml::Style::Display::None));
        }
    }
}

Rml::Style::TextAlign Align(int iAlign)
{
    if (iAlign == RedTextElement::TEXT_HALIGN_RIGHT)
    {
        return Rml::Style::TextAlign::Right;
    }
    return iAlign == RedTextElement::TEXT_HALIGN_CENTER ? Rml::Style::TextAlign::Center
                                                         : Rml::Style::TextAlign::Left;
}

Quad* AddLine(Rml::ElementDocument* pDocument, Rml::Element* pParent, Rml::Element* pBefore)
{
    Rml::ElementPtr pNew = pDocument->CreateElement("hudquad");
    Quad* pLine = dynamic_cast<Quad*>(pNew.get());
    if (!pLine)
    {
        return 0;
    }
    pLine->mbLine = true;
    if (pBefore)
    {
        pParent->InsertBefore(std::move(pNew), pBefore);
    }
    else
    {
        pParent->AppendChild(std::move(pNew));
    }
    return pLine;
}

void StyleDiv(Quad* pBox, Rml::Element* pDiv)
{
    if (!pDiv)
    {
        return;
    }
    if (pBox->miFont >= 0)
    {
        pDiv->SetClassNames(kaFonts[pBox->miFont].pcClass);
    }
    if (pBox->miAlign >= 0)
    {
        pDiv->SetProperty(Rml::PropertyId::TextAlign, Rml::Property(Align(pBox->miAlign)));
        pDiv->SetProperty(Rml::PropertyId::Width, Rml::Property(pBox->mfWidth, Rml::Unit::PX));
    }
}

void SetContent(Rml::Element* pDiv, const unsigned short* pusRun, unsigned int uiRun,
                const unsigned int* puiCut, const UiSystem::UiMagicGlyph* pkIcons, unsigned int uiIcons,
                Rml::ElementDocument* pDocument)
{
    Rml::String kUtf8;
    if (!uiIcons)
    {
        UiSystem::TextToUtf8(pusRun, (int)uiRun, kUtf8);
        Rml::ElementText* pNode =
            pDiv->GetNumChildren() == 1 ? dynamic_cast<Rml::ElementText*>(pDiv->GetChild(0)) : 0;
        if (pNode)
        {
            if (pNode->GetText() != kUtf8)
            {
                pNode->SetText(kUtf8);
            }
            return;
        }
        ClearChildren(pDiv);
        pDiv->AppendChild(pDocument->CreateTextNode(kUtf8));
        return;
    }
    ClearChildren(pDiv);
    unsigned int uiAt = 0;
    for (unsigned int k = 0; k <= uiIcons; ++k)
    {
        const unsigned int uiEnd = k < uiIcons ? puiCut[k] : uiRun;
        if (uiEnd > uiAt)
        {
            UiSystem::TextToUtf8(pusRun + uiAt, (int)(uiEnd - uiAt), kUtf8);
            pDiv->AppendChild(pDocument->CreateTextNode(kUtf8));
            uiAt = uiEnd;
        }
        if (k == uiIcons)
        {
            break;
        }
        Rml::ElementPtr pNew = pDocument->CreateElement("hudquad");
        Quad* pIcon = dynamic_cast<Quad*>(pNew.get());
        if (pIcon)
        {
            pIcon->mbIcon = true;
            pIcon->mkGlyph = pkIcons[k];
            pDiv->AppendChild(std::move(pNew));
        }
    }
}

void BuildLine(Quad* pBox, unsigned int uiLine, const unsigned short* pusLine, unsigned int uiCount,
               bool bResolve, bool bShadow, const RedFont* pFont, Rml::ElementDocument* pDocument)
{
    unsigned short ausRun[kWrapUnits];
    unsigned int auCut[kMaxIcons];
    UiSystem::UiMagicGlyph akIcons[kMaxIcons];
    unsigned int uiRun = 0;
    unsigned int uiIcons = 0;
    unsigned short ausName[256];
    unsigned int uiName = 0;
    bool bInMagic = false;
    bool bOverlong = false;
    for (unsigned int i = 0; i < uiCount && uiRun + 1 < kWrapUnits; ++i)
    {
        const unsigned short c = pusLine[i];
        if (!bResolve)
        {
            ausRun[uiRun++] = c;
        }
        else if (c == '{')
        {
            bInMagic = true;
            bOverlong = false;
            uiName = 0;
        }
        else if (!bInMagic)
        {
            ausRun[uiRun++] = c;
        }
        else if (c != '}')
        {
            if (uiName < 255)
            {
                ausName[uiName++] = c;
            }
            else
            {
                bOverlong = true;
            }
        }
        else
        {
            bInMagic = false;
            UiSystem::UiMagicGlyph kGlyph;
            bool bFound = false;
            if (!bOverlong)
            {
                char acName[256];
                ausName[uiName] = 0;
                PblUnicode::ustrncnv(acName, ausName, 256);
                bFound = UiSystem::MagicGlyph(pFont, acName, kGlyph);
            }
            if (!bFound)
            {
                ausRun[uiRun++] = ' ';
            }
            else if (kGlyph.bGlyph && !kGlyph.uiTexture)
            {
                ausRun[uiRun++] = kGlyph.uChar;
            }
            else if (kGlyph.bGlyph && uiIcons < kMaxIcons)
            {
                auCut[uiIcons] = uiRun;
                akIcons[uiIcons++] = kGlyph;
            }
        }
    }
    unsigned int uiHash = 2166136261u;
    for (unsigned int i = 0; i < uiRun; ++i)
    {
        uiHash = Mix(uiHash, ausRun[i]);
    }
    for (unsigned int k = 0; k < uiIcons; ++k)
    {
        uiHash = Mix(uiHash, auCut[k]);
        uiHash = Mix(uiHash, akIcons[k].uiTexture);
        uiHash = Mix(uiHash, akIcons[k].uChar);
    }
    while (pBox->mkLines.size() <= uiLine)
    {
        Quad::Line kLine;
        memset(&kLine, 0, sizeof(kLine));
        kLine.bOn = true;
        kLine.pText = AddLine(pDocument, pBox, 0);
        if (!kLine.pText)
        {
            return;
        }
        StyleDiv(pBox, kLine.pText);
        pBox->mkLines.push_back(kLine);
    }
    Quad::Line& rLine = pBox->mkLines[uiLine];
    if (bShadow && !rLine.pShadow)
    {
        rLine.pShadow = AddLine(pDocument, pBox, pBox->mkLines[0].pText);
        if (!rLine.pShadow)
        {
            return;
        }
        rLine.bShadowOn = true;
        rLine.uiHash = uiHash + 1;
        StyleDiv(pBox, rLine.pShadow);
    }
    SetOn(rLine.pText, rLine.bOn, true);
    SetOn(rLine.pShadow, rLine.bShadowOn, bShadow);
    if (rLine.uiHash == uiHash && rLine.pText->GetNumChildren() > 0)
    {
        return;
    }
    rLine.uiHash = uiHash;
    rLine.bIcons = uiIcons > 0;
    SetContent(rLine.pText, ausRun, uiRun, auCut, akIcons, uiIcons, pDocument);
    if (rLine.pShadow)
    {
        SetContent(rLine.pShadow, ausRun, uiRun, auCut, akIcons, uiIcons, pDocument);
    }
}

void BuildLines(Quad* pBox, RedTextElement* pText, Rml::ElementDocument* pDocument)
{
    unsigned short ausWrapped[kWrapUnits];
    const unsigned int uiUnits = pText->GetWrappedText(ausWrapped, kWrapUnits);
    const unsigned short* pusRaw = pText->m_text.GetData();
    bool bResolve = false;
    if (pText->m_bUnknown0090 && pusRaw && PblUnicode::ustrlen(pusRaw) < 0x3ff)
    {
        unsigned short ausReplaced[kWrapUnits];
        bResolve = ReplaceMagicStrings(pusRaw, ausReplaced, kWrapUnits, AnyMagicChar) > 0;
    }
    const bool bShadow = pText->m_eStyle == RedGlyphCacheElement::TEXT_STYLE_SHADOW;
    unsigned int uiLine = 0;
    unsigned int uiStart = 0;
    for (unsigned int i = 0; uiUnits && i <= uiUnits && uiLine < kMaxTextLines; ++i)
    {
        if (i == uiUnits || ausWrapped[i] == '\n')
        {
            BuildLine(pBox, uiLine++, ausWrapped + uiStart, i - uiStart, bResolve, bShadow,
                      pText->GetFont(), pDocument);
            uiStart = i + 1;
        }
    }
    for (unsigned int k = uiLine; k < pBox->mkLines.size(); ++k)
    {
        SetOn(pBox->mkLines[k].pText, pBox->mkLines[k].bOn, false);
        SetOn(pBox->mkLines[k].pShadow, pBox->mkLines[k].bShadowOn, false);
    }
    pBox->muiLines = uiLine;
}

void SetLeftTop(Rml::Element* pDiv, float& rfLeft, float& rfTop, float fLeft, float fTop)
{
    if (rfLeft != fLeft)
    {
        rfLeft = fLeft;
        pDiv->SetProperty(Rml::PropertyId::Left, Rml::Property(fLeft, Rml::Unit::PX));
    }
    if (rfTop != fTop)
    {
        rfTop = fTop;
        pDiv->SetProperty(Rml::PropertyId::Top, Rml::Property(fTop, Rml::Unit::PX));
    }
}

void PlaceIcons(Rml::Element* pDiv, const RedTextElement* pText, float fBaseOffset, float fUnitX,
                float fUnitY, Rml::ColourbPremultiplied kTint)
{
    static const int saiQuad[6] = { 0, 1, 2, 2, 1, 3 };
    const int iCount = pDiv->GetNumChildren();
    for (int i = 0; i < iCount; ++i)
    {
        Quad* pIcon = dynamic_cast<Quad*>(pDiv->GetChild(i));
        if (!pIcon || !pIcon->mbIcon)
        {
            continue;
        }
        const UiSystem::UiMagicGlyph& kGlyph = pIcon->mkGlyph;
        const float fFit = (float)pText->GetTextHeight() / (float)(kGlyph.iBottom - kGlyph.iTop) * 1.2f;
        const float fScale = fFit < 1.0f ? fFit : 1.0f;
        const float fScaleX = fScale * pText->m_fScaleX;
        const float fScaleY = fScale * pText->m_fScaleY;
        const float fX0 = floorf(kGlyph.iLeft * fScaleX + 0.5f) * fUnitX;
        const float fX1 = floorf(kGlyph.iRight * fScaleX + 0.5f) * fUnitX;
        const float fY0 = (floorf(kGlyph.iTop * fScaleY + 0.5f) - fBaseOffset) * fUnitY;
        const float fY1 = (floorf(kGlyph.iBottom * fScaleY + 0.5f) - fBaseOffset) * fUnitY;
        const float fAdvance =
            (float)((int)(kGlyph.iWidth * fScaleX + 0.5f) + pText->m_iSpacing) * fUnitX;
        if (pIcon->mfIconWidth != fAdvance)
        {
            pIcon->mfIconWidth = fAdvance;
            pIcon->SetProperty(Rml::PropertyId::Width, Rml::Property(fAdvance, Rml::Unit::PX));
        }
        if (!RedTexture::Find(kGlyph.uiTexture))
        {
            pIcon->Hide();
            continue;
        }
        Rml::Vertex akVertices[4];
        const float afX[4] = { fX0, fX1, fX0, fX1 };
        const float afY[4] = { fY0, fY0, fY1, fY1 };
        const float afU[4] = { kGlyph.fU0, kGlyph.fU1, kGlyph.fU0, kGlyph.fU1 };
        const float afV[4] = { kGlyph.fV0, kGlyph.fV0, kGlyph.fV1, kGlyph.fV1 };
        for (unsigned int v = 0; v < 4; ++v)
        {
            akVertices[v].position = Rml::Vector2f(afX[v], afY[v]);
            akVertices[v].colour = Rml::ColourbPremultiplied(255, 255, 255, 255);
            akVertices[v].tex_coord = Rml::Vector2f(afU[v], afV[v]);
        }
        pIcon->Set(akVertices, 4, saiQuad, 6, kGlyph.uiTexture, Rml::Vector2f(0.0f, 0.0f), kTint);
    }
}

void SetSoft(Quad* pBox, float fScale)
{
    const int iSoft = fScale < 1.5f || pBox->IsClassSet("hud-chat") ? 0 : (fScale < 2.5f ? 2 : (fScale < 3.5f ? 3 : 4));
    if (iSoft == pBox->miSoft)
    {
        return;
    }
    pBox->miSoft = iSoft;
    pBox->SetClass("hud-soft", iSoft != 0);
    pBox->SetClass("hud-soft2", iSoft == 2);
    pBox->SetClass("hud-soft3", iSoft == 3);
    pBox->SetClass("hud-soft4", iSoft == 4);
}

void PlaceLines(Quad* pBox, const Record& rRecord, RedTextElement* pText, float fContextWidth)
{
    const RedFont* pFont = pText->GetFont();
    const int iAlign = pText->m_halign;
    const float fWidth = 2.0f * fContextWidth;
    if (iAlign != pBox->miAlign || fWidth != pBox->mfWidth)
    {
        pBox->miAlign = iAlign;
        pBox->mfWidth = fWidth;
        for (unsigned int i = 0; i < pBox->mkLines.size(); ++i)
        {
            StyleDiv(pBox, pBox->mkLines[i].pText);
            StyleDiv(pBox, pBox->mkLines[i].pShadow);
        }
    }
    const RedColor& kColor = rRecord.kColor;
    const Rml::Colourb kText(kColor.r, kColor.g, kColor.b, kColor.a);
    const Rml::Colourb kBlack(0, 0, 0, (Rml::byte)(kColor.a >> 1));
    const float fCell = pFont->m_uiHeight * pText->m_fScaleY;
    const unsigned int uiTextHeight = pText->GetTextHeight();
    const int iLines = (int)pBox->muiLines;
    int iTop = 0;
    if (pText->m_valign == RedTextElement::TEXT_VALIGN_BOTTOM)
    {
        iTop = (int)pText->m_uiHeight - (int)(iLines * uiTextHeight);
    }
    else if (pText->m_valign == RedTextElement::TEXT_VALIGN_CENTER)
    {
        iTop = ((int)pText->m_uiHeight - (int)(iLines * uiTextHeight)) / 2;
    }
    else if (pText->m_valign == RedTextElement::TEXT_VALIGN_BASELINE)
    {
        iTop = -(int)(pFont->m_iAscent * pText->m_fScaleY + 0.5f);
    }
    const float fBaseOffset = floorf(UiSystem::FontBaseline(pFont) * pText->m_fScaleY + 0.5f);
    float fAnchor = 0.0f;
    float fShift = 0.0f;
    if (iAlign == RedTextElement::TEXT_HALIGN_RIGHT)
    {
        fAnchor = (float)pText->m_uiWidth;
        fShift = fWidth;
    }
    else if (iAlign == RedTextElement::TEXT_HALIGN_CENTER)
    {
        fAnchor = (float)pText->m_uiWidth * 0.5f;
        fShift = fWidth * 0.5f;
    }
    const Rml::ColourbPremultiplied kIcon = Premultiply(kColor, false);
    const Rml::ColourbPremultiplied kIconShadow(0, 0, 0, (Rml::byte)(kColor.a >> 1));
    const float fSize = kaFonts[pBox->miFont].fSize * pText->m_fScaleY;
    const bool bShadow = pText->m_eStyle == RedGlyphCacheElement::TEXT_STYLE_SHADOW;
    for (int i = 0; i < iLines; ++i)
    {
        Quad::Line& rLine = pBox->mkLines[i];
        const float fBase = (float)(iTop + i * (int)uiTextHeight) + fBaseOffset;
        float fX, fY, fSX, fSY, fX1, fY1, fIgnoreX, fIgnoreY;
        RedInterfaceScreen::ProjectPoint(rRecord.mContext, fAnchor, fBase, fX, fY, fSX, fSY);
        RedInterfaceScreen::ProjectPoint(rRecord.mContext, fAnchor, fBase - fCell, fIgnoreX, fY1, fIgnoreX,
                                         fIgnoreY);
        RedInterfaceScreen::ProjectPoint(rRecord.mContext, fAnchor + 1.0f, fBase, fX1, fIgnoreY, fIgnoreX,
                                         fIgnoreY);
        const float fUnitY = fCell > 0.0f ? (fY - fY1) / fCell : 0.0f;
        const float fUnitX = fX1 - fX;
        int iSize = (int)(fSize * fUnitY + 0.5f);
        iSize = iSize < 1 ? 1 : iSize;
        SetSoft(pBox, (float)iSize / kaFonts[pBox->miFont].fSize);
        float fAscent = 0.0f;
        float fDescent = 0.0f;
        if (!UiSystem::FaceMetrics(iSize, fAscent, fDescent))
        {
            SetOn(rLine.pText, rLine.bOn, false);
            SetOn(rLine.pShadow, rLine.bShadowOn, false);
            continue;
        }
        SetOn(rLine.pText, rLine.bOn, true);
        SetOn(rLine.pShadow, rLine.bShadowOn, bShadow);
        const float fTop = fY - (0.5f * ((float)iSize - (fAscent + fDescent)) + fAscent);
        const float fLeft = fX - fShift;
        if (rLine.iSize != iSize)
        {
            rLine.iSize = iSize;
            const Rml::Property kSize((float)iSize, Rml::Unit::PX);
            rLine.pText->SetProperty(Rml::PropertyId::FontSize, kSize);
            if (rLine.pShadow)
            {
                rLine.pShadow->SetProperty(Rml::PropertyId::FontSize, kSize);
            }
        }
        SetLeftTop(rLine.pText, rLine.fLeft, rLine.fTop, fLeft, fTop);
        if (rLine.pShadow)
        {
            SetLeftTop(rLine.pShadow, rLine.fShadowLeft, rLine.fShadowTop, fLeft + (fSX - fX), fTop + (fSY - fY));
        }
        if (rLine.bIcons)
        {
            PlaceIcons(rLine.pText, pText, fBaseOffset, fUnitX, fUnitY, kIcon);
            if (rLine.pShadow)
            {
                PlaceIcons(rLine.pShadow, pText, fBaseOffset, fUnitX, fUnitY, kIconShadow);
            }
        }
    }
    for (unsigned int i = 0; i < pBox->mkLines.size(); ++i)
    {
        pBox->mkLines[i].pText->LineColor(kText, pBox->miSoft != 0);
        if (pBox->mkLines[i].pShadow)
        {
            pBox->mkLines[i].pShadow->LineColor(kBlack, pBox->miSoft != 0);
        }
    }
}

void SyncText(Record& rRecord, int& riLast, Rml::ElementDocument* pDocument)
{
    Quad* pBox = Place(rRecord.pQuad, riLast, pDocument);
    if (!pBox)
    {
        return;
    }
    pBox->ShowBox();
    RedTextElement* pText = static_cast<RedTextElement*>(rRecord.pElement);
    const int iFont = FontIndex(pText->GetFont());
    if (iFont < 0)
    {
        pBox->Hide();
        return;
    }
    if (iFont != pBox->miFont)
    {
        pBox->miFont = iFont;
        for (unsigned int i = 0; i < pBox->mkLines.size(); ++i)
        {
            StyleDiv(pBox, pBox->mkLines[i].pText);
            StyleDiv(pBox, pBox->mkLines[i].pShadow);
        }
    }
    const unsigned int uiKey = TextKey(pText);
    if (!pBox->mbBuilt || uiKey != pBox->muiKey)
    {
        pBox->mbBuilt = true;
        pBox->muiKey = uiKey;
        const ChatMessageDisplay* pChat = ChatMessageDisplay::Instance();
        pBox->SetClass("hud-chat", pChat && (pText == &pChat->mTextElement || pText == &pChat->mTextElementPrompt));
        pBox->SetClass("hud-tip", pText == spTip);
        pBox->SetClass("hud-zero-spacing", rRecord.ucPass == RedInterfaceScreen::kCppHudPass && pText->m_iSpacing == 0);
        BuildLines(pBox, pText, pDocument);
    }
    const Rml::Context* pContext = pDocument->GetContext();
    PlaceLines(pBox, rRecord, pText, pContext ? (float)pContext->GetDimensions().x : 0.0f);
}

struct Visitor : RedMirrorVisitor
{
    virtual void Visit(RedInterfaceElement* pElement, const char*, unsigned int, const char*,
                       const PblMatrix& mContext, float, float, bool, bool, unsigned char,
                       const RedColor& kColor)
    {
        if (pElement->IsGroup())
        {
            return;
        }
        if (!kColor.a)
        {
            pElement->SetMirrored(false);
            return;
        }
        if (suiEntries >= kSlots)
        {
            pElement->SetMirrored(false);
            sbPassOverflow = true;
            return;
        }
        Entry& rEntry = saEntries[suiEntries++];
        float afBox[4];
        float afShadow[4];
        const unsigned char ucKind = Measure(pElement, mContext, afBox, afShadow);
        Union(afBox, afShadow, rEntry.afBox);
        rEntry.bKept = !Drawable(pElement, ucKind, afBox) || InMap(pElement);
        rEntry.iRecord = FindOrAdd(saRecords, pElement, suiRecords);
        if (rEntry.iRecord < 0)
        {
            pElement->SetMirrored(false);
            rEntry.bKept = true;
            LogOverflow();
            return;
        }
        Record& rRecord = saRecords[rEntry.iRecord];
        rRecord.mContext = mContext;
        rRecord.kColor = kColor;
        memcpy(rRecord.afBox, afBox, sizeof(afBox));
        memcpy(rRecord.afShadow, afShadow, sizeof(afShadow));
        rRecord.uiStamp = suiStamp;
        rRecord.ucKind = ucKind;
    }

    virtual void Visited(unsigned int uiPass)
    {
        const bool bDisplay = uiPass == RedInterfaceScreen::kCppHudPass;
        suiDisplayStart = bDisplay ? sauMirrored[uiPass] : 0;
        if (suiEntries > kSlots - suiDisplayStart)
        {
            sbPassOverflow = true;
        }
        if (sbPassOverflow)
        {
            LogOverflow();
        }
        const bool bReady = uiPass < kPasses && UiSystem::HudDocument(uiPass) != 0;
        unsigned int uiKept = 0;
        for (unsigned int i = suiEntries; i-- > 0;)
        {
            Entry& rEntry = saEntries[i];
            rEntry.bKept = rEntry.bKept || sbPassOverflow || !bReady;
            for (unsigned int k = 0; k < uiKept && !rEntry.bKept; ++k)
            {
                rEntry.bKept = Overlap(rEntry.afBox, saEntries[sauKept[k]].afBox);
            }
            if (rEntry.bKept)
            {
                sauKept[uiKept++] = i;
            }
        }
        unsigned int uiMirrored = suiDisplayStart;
        for (unsigned int i = 0; i < suiEntries; ++i)
        {
            const Entry& rEntry = saEntries[i];
            if (rEntry.iRecord < 0)
            {
                continue;
            }
            Record& rRecord = saRecords[rEntry.iRecord];
            rRecord.bMirror = !rEntry.bKept;
            rRecord.ucPass = (unsigned char)uiPass;
            rRecord.pElement->SetMirrored(rRecord.bMirror);
            if (rRecord.bMirror)
            {
                rRecord.uiSkipped = suiStamp;
                saiMirror[uiPass][uiMirrored++] = rEntry.iRecord;
            }
        }
        if (bReady)
        {
            sauMirrored[uiPass] = uiMirrored;
            sauVisited[uiPass] = suiStamp;
        }
        suiEntries = 0;
        sbPassOverflow = false;
    }

    virtual void Rendered(unsigned int uiPass)
    {
        if (uiPass != RedInterfaceScreen::kCppHudPass || sauMirrored[uiPass] > suiDisplayStart)
        {
            UiSystem::HudPass(uiPass);
        }
    }
};

Visitor sVisitor;

void SetColor(UiHudPart& rPart, const RedColor& kColor, bool bShadow)
{
    rPart.aucColor[0] = bShadow ? 0 : kColor.r;
    rPart.aucColor[1] = bShadow ? 0 : kColor.g;
    rPart.aucColor[2] = bShadow ? 0 : kColor.b;
    rPart.aucColor[3] = bShadow ? (unsigned char)(kColor.a >> 1) : kColor.a;
}

void VisitQuad(UiHudVisitor& rVisitor, UiHudPart& rPart, Quad* pQuad, int iKind)
{
    rPart.iKind = iKind;
    rPart.pRml = pQuad;
    rPart.uiTexture = pQuad->muiTexture;
    rPart.bMesh = pQuad->Mesh(rPart.afRect, rPart.afUv, rPart.aucVertex);
    rVisitor.Part(rPart);
}

void VisitText(UiHudVisitor& rVisitor, UiHudPart& rPart, Quad* pBox)
{
    if (pBox->mbHidden || pBox->miFont < 0)
    {
        return;
    }
    const char* pcClass = kaFonts[pBox->miFont].pcClass;
    const char* pcSpace = strrchr(pcClass, ' ');
    rPart.pcFont = pcSpace ? pcSpace + 1 : pcClass;
    for (unsigned int i = 0; i < pBox->muiLines && i < pBox->mkLines.size(); ++i)
    {
        const Quad::Line& rLine = pBox->mkLines[i];
        for (unsigned int s = 0; s < 2; ++s)
        {
            Quad* pDiv = s == 0 ? rLine.pShadow : rLine.pText;
            if (!pDiv || !(s == 0 ? rLine.bShadowOn : rLine.bOn))
            {
                continue;
            }
            rPart.uiLine = i;
            rPart.bShadow = s == 0;
            memcpy(rPart.aucColor, pDiv->maucColor, sizeof(rPart.aucColor));
            rPart.iKind = PART_TEXT;
            rPart.pRml = pDiv;
            rPart.uiTexture = 0;
            rPart.bMesh = false;
            rVisitor.Part(rPart);
            const int iCount = pDiv->GetNumChildren();
            for (int c = 0; c < iCount; ++c)
            {
                Quad* pIcon = dynamic_cast<Quad*>(pDiv->GetChild(c));
                if (pIcon && pIcon->mbIcon)
                {
                    VisitQuad(rVisitor, rPart, pIcon, PART_ICON);
                }
            }
        }
    }
}

void Register(bool bOn)
{
    RedInterfaceScreen::SetMirror(0, bOn ? &HUD::gScreenGroup[1] : 0, bOn ? &sVisitor : 0);
    RedInterfaceScreen::SetMirror(1, bOn ? &HUD::gScreenGroup[0] : 0, bOn ? &sVisitor : 0);
    RedInterfaceScreen::SetMirror(RedInterfaceScreen::kCppHudPass, 0, bOn ? &sVisitor : 0);
    sbRegistered = bOn;
}

}

void Frame()
{
    const CameraManager* pCameras = CameraManager::Instance();
    if (UiSystem::HudOpen() && HUD::gScreenGroup && pCameras && pCameras->GetNumCameras() == 1)
    {
        if (!sbRegistered)
        {
            FindElements();
            Register(true);
        }
        for (unsigned int i = 0; i < RedInterfaceScreen::kCppHudPass; ++i)
        {
            if (sauMirrored[i] && sauVisited[i] != suiStamp)
            {
                sauMirrored[i] = 0;
                Unflag(&HUD::gScreenGroup[RedInterfaceScreen::kCppHudPass - 1 - i], 0);
            }
        }
        sauMirrored[RedInterfaceScreen::kCppHudPass] = 0;
        Compact();
        ++suiStamp;
        return;
    }
    if (sbRegistered)
    {
        Clear();
    }
}

void Clear()
{
    if (sbRegistered)
    {
        RedInterfaceScreen* apScreens[] = { FLRenderer::m_pViewInterfaceScreen[0], &RedInterfaceScreen::s_screenFull };
        for (RedInterfaceScreen* pScreen : apScreens)
        {
            if (pScreen)
            {
                for (auto it = pScreen->m_children.Begin(); it != pScreen->m_children.End(); ++it)
                {
                    if (it->m_bCppHud)
                    {
                        Unflag(it, 0);
                    }
                }
            }
        }
    }
    Register(false);
    suiEntries = 0;
    sbPassOverflow = false;
    memset(sauMirrored, 0, sizeof(sauMirrored));
    if (HUD::gScreenGroup)
    {
        for (unsigned int i = 0; i < RedInterfaceScreen::kCppHudPass; ++i)
        {
            Unflag(&HUD::gScreenGroup[i], 0);
        }
    }
}

void Release()
{
    Clear();
    memset(saRecords, 0, sizeof(saRecords));
    suiRecords = 0;
    suiMaps = 0;
    sbOverflowLogged = false;
    UiSystem::HudRelease();
}

void Sync(unsigned int uiPass, Rml::ElementDocument* pDocument)
{
    if (uiPass >= kPasses || !pDocument)
    {
        return;
    }
    Rml::Vertex akVertices[kMaxVertices];
    Rml::Vertex akShadow[kMaxVertices];
    int aiIndices[kMaxIndices];
    int iLast = -1;
    const bool bDisplay = uiPass == RedInterfaceScreen::kCppHudPass;
    for (unsigned int k = bDisplay ? suiDisplayStart : 0; k < sauMirrored[uiPass]; ++k)
    {
        Record& rRecord = saRecords[saiMirror[uiPass][k]];
        if (rRecord.uiSkipped != suiStamp)
        {
            continue;
        }
        if (rRecord.ucKind == kKindText)
        {
            SyncText(rRecord, iLast, pDocument);
            continue;
        }
        Rml::Vector2f kAt;
        Rml::Vector2f kShadowAt;
        unsigned int uiCount = 0;
        unsigned int uiIndices = 0;
        unsigned int uiTexture = 0;
        bool bShadow = false;
        Rml::ColourbPremultiplied kTint;
        Rml::ColourbPremultiplied kShadowTint;
        Fill(rRecord, akVertices, akShadow, kAt, kShadowAt, uiCount, aiIndices, uiIndices,
             uiTexture, bShadow, kTint, kShadowTint);
        const bool bDraw = !uiTexture || RedTexture::Find(uiTexture);
        if (bShadow)
        {
            Show(Place(rRecord.pShadow, iLast, pDocument), bDraw, akShadow, uiCount, aiIndices,
                 uiIndices, uiTexture, kShadowAt, kShadowTint);
        }
        Show(Place(rRecord.pQuad, iLast, pDocument), bDraw, akVertices, uiCount, aiIndices,
             uiIndices, uiTexture, kAt, kTint);
    }
    if (bDisplay)
    {
        return;
    }
    const int iCount = pDocument->GetNumChildren();
    for (int i = 0; i < iCount; ++i)
    {
        Quad* pQuad = dynamic_cast<Quad*>(pDocument->GetChild(i));
        if (pQuad && pQuad->muiFrame != suiStamp)
        {
            pQuad->Hide();
        }
    }
}

void RenderDisplayGroup(Rml::Context& rContext)
{
    Rml::RenderManager& rManager = rContext.GetRenderManager();
    rManager.PrepareRender(rContext.GetDimensions());
    const unsigned int uiPass = RedInterfaceScreen::kCppHudPass;
    for (unsigned int i = suiDisplayStart; i < sauMirrored[uiPass]; ++i)
    {
        Record& r = saRecords[saiMirror[uiPass][i]];
        if (r.pShadow && r.pShadow->muiFrame == suiStamp)
        {
            r.pShadow->DrawDisplayLeaf();
        }
        if (r.pQuad && r.pQuad->muiFrame == suiStamp)
        {
            r.pQuad->DrawDisplayLeaf();
        }
    }
    rManager.ResetState();
}

void RedrawSkipped(unsigned int uiPass)
{
    if (uiPass < kPasses)
    {
        const unsigned int uiStart = uiPass == RedInterfaceScreen::kCppHudPass ? suiDisplayStart : 0;
        for (unsigned int k = uiStart; k < sauMirrored[uiPass]; ++k)
        {
            Record& rRecord = saRecords[saiMirror[uiPass][k]];
            if (rRecord.uiSkipped != suiStamp || !rRecord.pElement)
            {
                continue;
            }
            rRecord.uiSkipped = 0;
            rRecord.pElement->SetMirrored(false);
            if (rRecord.ucKind == kKindBitmap)
            {
                static_cast<RedBitmapElement*>(rRecord.pElement)
                    ->DrawUsingContext(rRecord.mContext, rRecord.kColor);
            }
            else if (rRecord.ucKind == kKindBorder)
            {
                static_cast<RedBorderElement*>(rRecord.pElement)
                    ->DrawUsingContext(rRecord.mContext, rRecord.kColor);
            }
            else if (rRecord.ucKind == kKindText)
            {
                static_cast<RedTextElement*>(rRecord.pElement)
                    ->DrawUsingContext(rRecord.mContext, rRecord.kColor);
            }
        }
        RedRenderer::pcFlush(RENDERPHASE_ALL);
    }
    Clear();
}

void ForgetElements()
{
    for (unsigned int i = 0; i < kSlots; ++i)
    {
        saRecords[i].pQuad = 0;
        saRecords[i].pShadow = 0;
    }
}

bool Visit(UiHudVisitor& rVisitor)
{
    if (!sbRegistered || !UiSystem::HudDocument(0))
    {
        return false;
    }
    for (unsigned int uiPass = 0; uiPass < kPasses; ++uiPass)
    {
        if (sauVisited[uiPass] != suiStamp)
        {
            continue;
        }
        for (unsigned int k = 0; k < sauMirrored[uiPass]; ++k)
        {
            const Record& rRecord = saRecords[saiMirror[uiPass][k]];
            if (rRecord.uiSkipped != suiStamp || !rRecord.pElement || !rRecord.pQuad ||
                rRecord.pQuad->muiFrame != suiStamp)
            {
                continue;
            }
            UiHudPart kPart;
            memset(&kPart, 0, sizeof(kPart));
            kPart.pElement = rRecord.pElement;
            kPart.uiPass = uiPass;
            if (rRecord.ucKind == kKindText)
            {
                VisitText(rVisitor, kPart, rRecord.pQuad);
                continue;
            }
            kPart.bAdditive = rRecord.pElement->GetBlendMode() == RedInterfaceElement::BLEND_ADDITIVE;
            if (rRecord.pShadow && rRecord.pShadow->muiFrame == suiStamp)
            {
                kPart.bShadow = true;
                SetColor(kPart, rRecord.kColor, true);
                VisitQuad(rVisitor, kPart, rRecord.pShadow, PART_QUAD);
            }
            kPart.bShadow = false;
            SetColor(kPart, rRecord.kColor, false);
            VisitQuad(rVisitor, kPart, rRecord.pQuad, PART_QUAD);
        }
    }
    return true;
}

Rml::ElementInstancer* NewQuadInstancer()
{
    return new Rml::ElementInstancerGeneric<Quad>;
}

}
