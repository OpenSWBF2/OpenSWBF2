#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <string>
#include <utility>

#include <RmlUi/Core/ComputedValues.h>
#include <RmlUi/Core/Core.h>
#include <RmlUi/Core/Element.h>
#include <RmlUi/Core/ElementDocument.h>
#include <RmlUi/Core/ElementText.h>
#include <RmlUi/Core/Property.h>
#include <RmlUi/Core/StyleSheetTypes.h>
#include <RmlUi/Core/SystemInterface.h>

#include "UiFlashy.h"
#include "UiSystem.h"
#include "FlashyTextElement.h"
#include "RedEngineFL/Interface/RedInterfaceScreen.h"

extern FlashyTextManager sFlashyTextManagerInstance;

namespace UiFlashy
{

namespace
{

const int kMaxActive = 256;
const int kMaxCandidates = 2048;
const int kMaxStyled = 1024;
const int kMaxCursors = 256;
const int kMaxFills = 256;
const int kMaxNative = 256;
const size_t kTextBytes = 512;
const int kMaxBgDepth = 2;
const float kMaxNativeDelay = 0.05f;
const float kMinNativeSpeed = 1.25f;
const float kMaxNativeSpeed = 2.25f;

const char kTextAttr[] = "data-fx-text";
const char kBgAttr[] = "data-fx-bg";
const char kCursorAttr[] = "data-fx-cursor";
const char kOpacityAttr[] = "data-fx-opacity";
const char kTransformAttr[] = "data-fx-transform";
const char kOriginAttr[] = "data-fx-origin";
const char kDecoratorAttr[] = "data-fx-decorator";
const char kPositionAttr[] = "data-fx-position";
const char kFillAttr[] = "data-fx-fill";
const char kNewAttr[] = "data-fx-new";
const char kStartAttr[] = "data-fx-start";
const char kDelayAttr[] = "data-fx-delay";
const char kSpeedAttr[] = "data-fx-speed";
const char kCursorDecorator[] = "image(lvl:#e336320f fill)";

struct Active
{
    FlashyTextElement* pElement;
    Rml::Element* pNative;
    unsigned int uiState;
    float fFraction;
    bool bDrawBG;
    float afText[4];
    float afCursor[4];
    float fFixedY;
    RedColor kColor;
    char acKey[24];
    char acText[kTextBytes];
    Rml::Element* pText;
    Rml::Element* pBg;
};

struct Candidate
{
    Rml::Element* pText;
    Rml::ElementText* pNode;
};

Active sakActive[kMaxActive];
int siActive = 0;
Candidate sakCandidates[kMaxCandidates];
int siCandidates = 0;
Rml::Element* sapStyledText[kMaxStyled];
int siStyledText = 0;
Rml::Element* sapStyledBg[kMaxStyled];
int siStyledBg = 0;
Rml::Element* sapCursors[kMaxCursors];
int siCursors = 0;
Rml::Element* sapFills[kMaxFills];
int siFills = 0;
Rml::Element* sapNative[kMaxNative];
int siNative = 0;
int siNativeHigh = 0;
bool sbAny = false;
bool sbWake = false;
unsigned int suSeed = 1;

void Normalize(const char* pcIn, char* pcOut, size_t uiOut)
{
    size_t uiLen = 0;
    for (; *pcIn && uiLen + 1 < uiOut; ++pcIn)
    {
        const char c = *pcIn;
        if (c != ' ' && c != '\t' && c != '\n' && c != '\r')
        {
            pcOut[uiLen++] = c;
        }
    }
    pcOut[uiLen] = 0;
}

bool SameText(const Rml::String& kText, const char* pcNormal)
{
    const char* pc = kText.c_str();
    for (;; ++pc)
    {
        while (*pc == ' ' || *pc == '\t' || *pc == '\n' || *pc == '\r')
        {
            ++pc;
        }
        if (*pc != *pcNormal)
        {
            return false;
        }
        if (!*pc)
        {
            return true;
        }
        ++pcNormal;
    }
}

class Collector : public RedLayoutVisitor
{
public:
    bool HeldVisible() const override { return true; }

    void Visit(RedInterfaceElement* pElement, const char* pcScreen, unsigned int uiGroup, const char* pcPath,
               const PblMatrix& mContext, float fSX, float fSY, bool bEnabled, bool bVisible, unsigned char ucAlpha,
               const RedColor& kColor) override
    {
        (void)pcScreen;
        (void)uiGroup;
        (void)pcPath;
        (void)fSX;
        (void)fSY;
        (void)bEnabled;
        (void)ucAlpha;
        if (!bVisible || !pElement->IsFlashyText() || siActive == kMaxActive)
        {
            return;
        }
        FlashyTextElement* pFlashy = static_cast<FlashyTextElement*>(pElement);
        if (!FlashyTextManager::IsElementActive(pFlashy) || pFlashy->mState >= FLASHY_STATE_DONE)
        {
            return;
        }
        Active& kOut = sakActive[siActive];
        kOut.pElement = pFlashy;
        kOut.pNative = 0;
        kOut.uiState = pFlashy->mState;
        const float fStateTime = pFlashy->GetStateTime();
        kOut.fFraction = fStateTime > 0.0f ? pFlashy->mTime / fStateTime : 1.0f;
        kOut.bDrawBG = pFlashy->mDrawBG != 0;
        kOut.kColor = kColor;
        kOut.pText = 0;
        kOut.pBg = 0;

        float fLeft, fTop, fRight, fBottom;
        pFlashy->GetRect(fLeft, fTop, fRight, fBottom);
        RedInterfaceScreen::ProjectRectBox(mContext, fLeft, fTop, fRight, fBottom, kOut.afText[0], kOut.afText[1],
                                           kOut.afText[2], kOut.afText[3]);

        FlashyTextElement::BGQuad akQuad[3];
        pFlashy->GetBGLayout(fLeft, fTop, fRight, fBottom, akQuad);
        const float fCursor = kOut.uiState == FLASHY_STATE_CURSOR ? kOut.fFraction : 0.0f;
        const float fX = (fRight - fLeft) * fCursor + fLeft;
        RedInterfaceScreen::ProjectRectBox(mContext, fX, fTop, (fBottom - fTop) + fX, fBottom, kOut.afCursor[0],
                                           kOut.afCursor[1], kOut.afCursor[2], kOut.afCursor[3]);

        const float fYAxis = mContext.m[1][1];
        const float fFixed = fYAxis != 0.0f ? -0.5f * (fBottom - fTop) / fYAxis : 0.0f;
        float fIgnore, fFixedY;
        RedInterfaceScreen::ProjectRectBox(mContext, fLeft, fFixed, fLeft, fFixed, fIgnore, fFixedY, fIgnore,
                                           fIgnore);
        kOut.fFixedY = fFixedY;

        _snprintf_s(kOut.acKey, sizeof(kOut.acKey), _TRUNCATE, "%llx",
                    (unsigned long long)(size_t)pFlashy);
        std::string kUtf8;
        UiSystem::TextToUtf8(pFlashy->m_text.GetData() ? pFlashy->m_text.GetData() : (const unsigned short*)L"",
                             (int)kTextBytes, kUtf8);
        Normalize(kUtf8.c_str(), kOut.acText, sizeof(kOut.acText));
        ++siActive;
    }
};

void Walk(Rml::Element* pElement, bool bVisible)
{
    const int iCount = pElement->GetNumChildren();
    for (int i = 0; i < iCount; ++i)
    {
        Rml::Element* pChild = pElement->GetChild(i);
        if (Rml::ElementText* pNode = dynamic_cast<Rml::ElementText*>(pChild))
        {
            if (bVisible && siCandidates < kMaxCandidates)
            {
                sakCandidates[siCandidates].pText = pElement;
                sakCandidates[siCandidates].pNode = pNode;
                ++siCandidates;
            }
            continue;
        }
        if (pChild->HasAttribute(kCursorAttr))
        {
            if (siCursors < kMaxCursors)
            {
                sapCursors[siCursors++] = pChild;
            }
            continue;
        }
        if (pChild->HasAttribute(kFillAttr))
        {
            if (siFills < kMaxFills)
            {
                sapFills[siFills++] = pChild;
            }
            continue;
        }
        if (pChild->GetComputedValues().display() == Rml::Style::Display::None)
        {
            continue;
        }
        if (pChild->HasAttribute(kNewAttr) && siNative < kMaxNative)
        {
            sapNative[siNative++] = pChild;
        }
        if (pChild->HasAttribute(kTextAttr) && siStyledText < kMaxStyled)
        {
            sapStyledText[siStyledText++] = pChild;
        }
        if (pChild->HasAttribute(kBgAttr) && siStyledBg < kMaxStyled)
        {
            sapStyledBg[siStyledBg++] = pChild;
        }
        Walk(pChild, bVisible);
    }
}

Active* FindActive(const Rml::String& kKey)
{
    for (int i = 0; i < siActive; ++i)
    {
        if (kKey == sakActive[i].acKey)
        {
            return &sakActive[i];
        }
    }
    return 0;
}

Rml::String LocalProperty(Rml::Element* pElement, const char* pcName)
{
    const Rml::Property* pProperty = pElement->GetLocalProperty(pcName);
    return pProperty ? pProperty->ToString() : Rml::String();
}

void SetOrRemove(Rml::Element* pElement, const char* pcName, const Rml::String& kValue)
{
    if (kValue.empty())
    {
        pElement->RemoveProperty(pcName);
    }
    else
    {
        pElement->SetProperty(pcName, kValue);
    }
}

void RestoreText(Rml::Element* pElement)
{
    SetOrRemove(pElement, "opacity", pElement->GetAttribute<Rml::String>(kOpacityAttr, ""));
    SetOrRemove(pElement, "transform", pElement->GetAttribute<Rml::String>(kTransformAttr, ""));
    SetOrRemove(pElement, "transform-origin", pElement->GetAttribute<Rml::String>(kOriginAttr, ""));
    pElement->RemoveAttribute(kTextAttr);
    pElement->RemoveAttribute(kOpacityAttr);
    pElement->RemoveAttribute(kTransformAttr);
    pElement->RemoveAttribute(kOriginAttr);
}

void RestoreBgStyle(Rml::Element* pElement)
{
    SetOrRemove(pElement, "decorator", pElement->GetAttribute<Rml::String>(kDecoratorAttr, ""));
    SetOrRemove(pElement, "position", pElement->GetAttribute<Rml::String>(kPositionAttr, ""));
}

void RestoreBg(Rml::Element* pElement)
{
    RestoreBgStyle(pElement);
    pElement->RemoveAttribute(kBgAttr);
    pElement->RemoveAttribute(kDecoratorAttr);
    pElement->RemoveAttribute(kPositionAttr);
}

bool HasDecorator(Rml::Element* pElement)
{
    const Rml::Property* pProperty = pElement->GetProperty(Rml::PropertyId::Decorator);
    if (!pProperty || pProperty->unit != Rml::Unit::DECORATOR)
    {
        return false;
    }
    const Rml::DecoratorsPtr kDecorators = pProperty->Get<Rml::DecoratorsPtr>();
    return kDecorators && !kDecorators->list.empty();
}

float Overlap(const float* afA, const float* afB)
{
    const float fW = (afA[2] < afB[2] ? afA[2] : afB[2]) - (afA[0] > afB[0] ? afA[0] : afB[0]);
    const float fH = (afA[3] < afB[3] ? afA[3] : afB[3]) - (afA[1] > afB[1] ? afA[1] : afB[1]);
    return fW > 0.0f && fH > 0.0f ? fW * fH : 0.0f;
}

void TextRect(const Candidate& kCandidate, float* afOut)
{
    const Rml::Vector2f kBox = kCandidate.pText->GetAbsoluteOffset(Rml::BoxArea::Border);
    const Rml::Vector2f kSize = kCandidate.pText->GetBox().GetSize(Rml::BoxArea::Border);
    const Rml::Vector2f kNode = kCandidate.pNode->GetAbsoluteOffset(Rml::BoxArea::Border);
    const Rml::ElementText::LineList& kLines = kCandidate.pNode->GetLines();
    afOut[0] = kBox.x;
    afOut[2] = kBox.x + kSize.x;
    bool bFirst = true;
    for (size_t i = 0; i < kLines.size(); ++i)
    {
        if (kLines[i].width <= 0)
        {
            continue;
        }
        const float fX0 = kNode.x + kLines[i].position.x;
        const float fX1 = fX0 + (float)kLines[i].width;
        afOut[0] = bFirst || fX0 < afOut[0] ? fX0 : afOut[0];
        afOut[2] = bFirst || fX1 > afOut[2] ? fX1 : afOut[2];
        bFirst = false;
    }
    afOut[1] = kBox.y;
    afOut[3] = kBox.y + kSize.y;
}

void Claim(Active& kActive, Rml::Element* pText)
{
    pText->SetAttribute(kOpacityAttr, LocalProperty(pText, "opacity"));
    pText->SetAttribute(kTransformAttr, LocalProperty(pText, "transform"));
    pText->SetAttribute(kOriginAttr, LocalProperty(pText, "transform-origin"));
    pText->SetAttribute(kTextAttr, Rml::String(kActive.acKey));
    kActive.pText = pText;
}

bool Clipped(Rml::Element* pElement, const float* afRect)
{
    for (Rml::Element* pParent = pElement->GetParentNode(); pParent; pParent = pParent->GetParentNode())
    {
        if (pParent->GetComputedValues().overflow_y() == Rml::Style::Overflow::Visible)
        {
            continue;
        }
        const Rml::Vector2f kOffset = pParent->GetAbsoluteOffset(Rml::BoxArea::Padding);
        const Rml::Vector2f kSize = pParent->GetBox().GetSize(Rml::BoxArea::Padding);
        if (afRect[0] < kOffset.x || afRect[1] < kOffset.y || afRect[2] > kOffset.x + kSize.x ||
            afRect[3] > kOffset.y + kSize.y)
        {
            return true;
        }
    }
    return false;
}

float Random01()
{
    suSeed = suSeed * 1103515245u + 12345u;
    return (float)((suSeed >> 16) & 0x7fff) / 32767.0f;
}

Rml::ElementText* TextNode(Rml::Element* pElement)
{
    Rml::ElementText* pNode = 0;
    for (int i = 0; i < pElement->GetNumChildren() && !pNode; ++i)
    {
        pNode = dynamic_cast<Rml::ElementText*>(pElement->GetChild(i));
    }
    return pNode;
}

void AddNative(Rml::Element* pElement, double dNow)
{
    if (pElement->GetAttribute<int>(kNewAttr, 0) > siNativeHigh)
    {
        pElement->SetAttribute(kStartAttr, dNow);
        pElement->SetAttribute(kDelayAttr, Random01() * kMaxNativeDelay);
        pElement->SetAttribute(kSpeedAttr, kMinNativeSpeed + Random01() * (kMaxNativeSpeed - kMinNativeSpeed));
    }
    if (!pElement->HasAttribute(kStartAttr))
    {
        return;
    }
    const float fSpeed = pElement->GetAttribute<float>(kSpeedAttr, 1.0f);
    const float fDelay = pElement->GetAttribute<float>(kDelayAttr, 0.0f) * fSpeed;
    float fTime = (float)(dNow - pElement->GetAttribute<double>(kStartAttr, dNow)) * fSpeed;
    unsigned int uiState = FLASHY_STATE_DELAY;
    while (uiState < FLASHY_STATE_DONE && fTime >= FlashyTextElement::GetStateTime(uiState, fDelay))
    {
        fTime -= FlashyTextElement::GetStateTime(uiState, fDelay);
        ++uiState;
    }
    if (uiState == FLASHY_STATE_DONE || siActive == kMaxActive)
    {
        pElement->RemoveAttribute(kStartAttr);
        pElement->RemoveAttribute(kDelayAttr);
        pElement->RemoveAttribute(kSpeedAttr);
        return;
    }
    Active& kOut = sakActive[siActive++];
    kOut.pElement = 0;
    kOut.pNative = pElement;
    kOut.uiState = uiState;
    const float fStateTime = FlashyTextElement::GetStateTime(uiState, fDelay);
    kOut.fFraction = fStateTime > 0.0f ? fTime / fStateTime : 1.0f;
    kOut.bDrawBG = false;
    kOut.pText = 0;
    kOut.pBg = 0;
    kOut.acText[0] = 0;
    _snprintf_s(kOut.acKey, sizeof(kOut.acKey), _TRUNCATE, "n%llx", (unsigned long long)(size_t)pElement);

    Candidate kCandidate = { pElement, TextNode(pElement) };
    for (int i = 0; i < pElement->GetNumChildren() && !kCandidate.pNode; ++i)
    {
        kCandidate.pText = pElement->GetChild(i);
        kCandidate.pNode = TextNode(kCandidate.pText);
    }
    float afText[4];
    if (kCandidate.pNode)
    {
        TextRect(kCandidate, afText);
    }
    if (kCandidate.pText != pElement || !kCandidate.pNode)
    {
        const Rml::Vector2f kBox = pElement->GetAbsoluteOffset(Rml::BoxArea::Border);
        const Rml::Vector2f kSize = pElement->GetBox().GetSize(Rml::BoxArea::Border);
        afText[0] = kBox.x;
        afText[2] = kBox.x + kSize.x;
        if (!kCandidate.pNode)
        {
            afText[1] = kBox.y;
            afText[3] = kBox.y + kSize.y;
        }
    }
    const float fCursor = uiState == FLASHY_STATE_CURSOR ? kOut.fFraction : 0.0f;
    const float fX = (afText[2] - afText[0]) * fCursor + afText[0];
    kOut.afCursor[0] = fX;
    kOut.afCursor[1] = afText[1];
    kOut.afCursor[2] = fX + (afText[3] - afText[1]);
    kOut.afCursor[3] = afText[3];
    kOut.fFixedY = (afText[1] + afText[3]) * 0.5f;
    const Rml::Colourb kColor = pElement->GetComputedValues().color();
    kOut.kColor = RedColor(kColor.red, kColor.green, kColor.blue, kColor.alpha);
}

void Match(Active& kActive)
{
    const float* afText = kActive.afText;
    int iBest = -1;
    float fBest = 0.0f;
    int iOnly = -1;
    int iSame = 0;
    for (int i = 0; i < siCandidates; ++i)
    {
        const Candidate& kCandidate = sakCandidates[i];
        if (kCandidate.pText->HasAttribute(kTextAttr) || !SameText(kCandidate.pNode->GetText(), kActive.acText))
        {
            continue;
        }
        iOnly = i;
        ++iSame;
        float afRect[4];
        TextRect(kCandidate, afRect);
        const float fArea = Overlap(afRect, afText);
        if (fArea > fBest)
        {
            fBest = fArea;
            iBest = i;
        }
    }
    if (iBest < 0 && iSame == 1 && kActive.acText[0])
    {
        iBest = iOnly;
    }
    if (iBest < 0)
    {
        return;
    }
    Rml::Element* pText = sakCandidates[iBest].pText;
    Claim(kActive, pText);
    if (!kActive.bDrawBG || kActive.pBg)
    {
        return;
    }
    Rml::Element* pBg = pText;
    for (int iDepth = 0; iDepth <= kMaxBgDepth && pBg; ++iDepth, pBg = pBg->GetParentNode())
    {
        if (HasDecorator(pBg) || pBg->HasAttribute(kBgAttr))
        {
            break;
        }
    }
    if (!pBg || pBg->HasAttribute(kBgAttr) || pBg == pText->GetOwnerDocument())
    {
        return;
    }
    pBg->SetAttribute(kDecoratorAttr, LocalProperty(pBg, "decorator"));
    pBg->SetAttribute(kPositionAttr, LocalProperty(pBg, "position"));
    pBg->SetAttribute(kBgAttr, Rml::String(kActive.acKey));
    kActive.pBg = pBg;
}

void Number(char* pcOut, size_t uiOut, const char* pcFormat, float fValue)
{
    _snprintf_s(pcOut, uiOut, _TRUNCATE, pcFormat, fValue);
}

void StyleText(const Active& kActive)
{
    Rml::Element* pText = kActive.pText;
    const Rml::String kOpacity = pText->GetAttribute<Rml::String>(kOpacityAttr, "");
    const Rml::String kTransform = pText->GetAttribute<Rml::String>(kTransformAttr, "");
    char acValue[96];
    if (kActive.uiState < FLASHY_STATE_EXPAND)
    {
        pText->SetProperty("opacity", "0");
        SetOrRemove(pText, "transform", kTransform);
        SetOrRemove(pText, "transform-origin", pText->GetAttribute<Rml::String>(kOriginAttr, ""));
        return;
    }
    if (kActive.uiState == FLASHY_STATE_EXPAND)
    {
        SetOrRemove(pText, "opacity", kOpacity);
        Number(acValue, sizeof(acValue), "scaleY(%.5f)", kActive.fFraction);
        pText->SetProperty("transform", kTransform.empty() ? Rml::String(acValue) : kTransform + " " + acValue);
        const float fTop = pText->GetAbsoluteOffset(Rml::BoxArea::Border).y;
        Number(acValue, sizeof(acValue), "0px %.3fpx 0px", kActive.fFixedY - fTop);
        pText->SetProperty("transform-origin", acValue);
        return;
    }
    const float fAlpha = (float)(unsigned char)(int)(kActive.fFraction * 255.0f) / 255.0f;
    Number(acValue, sizeof(acValue), "%.5f", fAlpha);
    pText->SetProperty("opacity", acValue);
    SetOrRemove(pText, "transform", kTransform);
    SetOrRemove(pText, "transform-origin", pText->GetAttribute<Rml::String>(kOriginAttr, ""));
}

Rml::Element* TakeFill(Rml::Element* pBg, bool* abUsed)
{
    for (int i = 0; i < siFills; ++i)
    {
        if (!abUsed[i] && sapFills[i]->GetParentNode() == pBg)
        {
            abUsed[i] = true;
            return sapFills[i];
        }
    }
    Rml::ElementPtr kFill = pBg->GetOwnerDocument()->CreateElement("div");
    if (!kFill)
    {
        return 0;
    }
    SetOrRemove(pBg, "decorator", pBg->GetAttribute<Rml::String>(kDecoratorAttr, ""));
    const Rml::Property* pDecorator = pBg->GetProperty(Rml::PropertyId::Decorator);
    if (pDecorator)
    {
        kFill->SetProperty(Rml::PropertyId::Decorator, *pDecorator);
    }
    kFill->SetAttribute(kFillAttr, "");
    kFill->SetProperty("position", "absolute");
    kFill->SetProperty("pointer-events", "none");
    kFill->SetProperty("left", "0px");
    kFill->SetProperty("top", "0px");
    return pBg->InsertBefore(std::move(kFill), pBg->GetFirstChild());
}

void StyleBg(const Active& kActive, bool* abFillUsed)
{
    Rml::Element* pBg = kActive.pBg;
    if (kActive.uiState > FLASHY_STATE_BG)
    {
        RestoreBgStyle(pBg);
        return;
    }
    Rml::Element* pFill = TakeFill(pBg, abFillUsed);
    pBg->SetProperty("decorator", "none");
    if (pBg->GetComputedValues().position() == Rml::Style::Position::Static)
    {
        pBg->SetProperty("position", "relative");
    }
    if (!pFill)
    {
        return;
    }
    if (kActive.uiState == FLASHY_STATE_DELAY)
    {
        pFill->SetProperty("display", "none");
        return;
    }
    const Rml::Vector2f kSize = pBg->GetBox().GetSize(Rml::BoxArea::Padding);
    const float fFull = kSize.x > kSize.y ? kSize.x - kSize.y : 0.0f;
    char acValue[64];
    Number(acValue, sizeof(acValue), "%.3fpx", (kSize.x > kSize.y ? kSize.y : kSize.x) + kActive.fFraction * fFull);
    pFill->SetProperty("width", acValue);
    Number(acValue, sizeof(acValue), "%.3fpx", kSize.y);
    pFill->SetProperty("height", acValue);
    const Rml::Colourb kColor = pBg->GetComputedValues().image_color();
    _snprintf_s(acValue, sizeof(acValue), _TRUNCATE, "rgba(%u,%u,%u,%u)", (unsigned int)kColor.red,
                (unsigned int)kColor.green, (unsigned int)kColor.blue, (unsigned int)kColor.alpha);
    pFill->SetProperty("image-color", acValue);
    pFill->SetProperty("display", "block");
}

void StyleCursor(Rml::Element* pCursor, const Active& kActive)
{
    Rml::ElementDocument* pDocument = pCursor->GetOwnerDocument();
    const Rml::Vector2f kOrigin = pDocument->GetAbsoluteOffset(Rml::BoxArea::Padding);
    char acValue[96];
    Number(acValue, sizeof(acValue), "%.3fpx", kActive.afCursor[0] - kOrigin.x);
    pCursor->SetProperty("left", acValue);
    Number(acValue, sizeof(acValue), "%.3fpx", kActive.afCursor[1] - kOrigin.y);
    pCursor->SetProperty("top", acValue);
    Number(acValue, sizeof(acValue), "%.3fpx", kActive.afCursor[2] - kActive.afCursor[0]);
    pCursor->SetProperty("width", acValue);
    Number(acValue, sizeof(acValue), "%.3fpx", kActive.afCursor[3] - kActive.afCursor[1]);
    pCursor->SetProperty("height", acValue);
    _snprintf_s(acValue, sizeof(acValue), _TRUNCATE, "rgba(%u,%u,%u,%u)", (unsigned int)kActive.kColor.r,
                (unsigned int)kActive.kColor.g, (unsigned int)kActive.kColor.b, (unsigned int)kActive.kColor.a);
    pCursor->SetProperty("image-color", acValue);
    pCursor->SetProperty("display", "block");
}

Rml::Element* TakeCursor(Rml::ElementDocument* pDocument, bool* abUsed)
{
    for (int i = 0; i < siCursors; ++i)
    {
        if (!abUsed[i] && sapCursors[i]->GetOwnerDocument() == pDocument)
        {
            abUsed[i] = true;
            return sapCursors[i];
        }
    }
    Rml::ElementPtr kCursor = pDocument->CreateElement("div");
    if (!kCursor)
    {
        return 0;
    }
    kCursor->SetAttribute(kCursorAttr, "");
    kCursor->SetProperty("position", "absolute");
    kCursor->SetProperty("pointer-events", "none");
    kCursor->SetProperty("decorator", kCursorDecorator);
    return pDocument->AppendChild(std::move(kCursor));
}

}

void Wake()
{
    sbWake = true;
}

void Reset()
{
    siNativeHigh = 0;
    sbWake = false;
}

bool Apply(Rml::ElementDocument* const* apDocuments, const bool* abVisible, int iCount, float fScaleX,
           float fScaleY)
{
    const bool bActive = sFlashyTextManagerInstance.mFTEList.GetCount() > 0;
    const bool bWake = sbWake;
    sbWake = false;
    if (!bActive && !sbAny && !bWake)
    {
        return false;
    }
    siActive = 0;
    if (bActive)
    {
        Collector kCollector;
        RedInterfaceScreen::VisitLayout(kCollector);
        for (int i = 0; i < siActive; ++i)
        {
            Active& kActive = sakActive[i];
            for (int j = 0; j < 4; j += 2)
            {
                kActive.afText[j] *= fScaleX;
                kActive.afText[j + 1] *= fScaleY;
                kActive.afCursor[j] *= fScaleX;
                kActive.afCursor[j + 1] *= fScaleY;
            }
            kActive.fFixedY *= fScaleY;
        }
    }
    siCandidates = 0;
    siStyledText = 0;
    siStyledBg = 0;
    siCursors = 0;
    siFills = 0;
    siNative = 0;
    for (int i = 0; i < iCount; ++i)
    {
        if (apDocuments[i])
        {
            Walk(apDocuments[i], abVisible[i]);
        }
    }
    const double dNow = Rml::GetSystemInterface()->GetElapsedTime();
    int iHigh = siNativeHigh;
    for (int i = 0; i < siNative; ++i)
    {
        const int iToken = sapNative[i]->GetAttribute<int>(kNewAttr, 0);
        iHigh = iToken > iHigh ? iToken : iHigh;
        AddNative(sapNative[i], dNow);
    }
    siNativeHigh = iHigh;
    for (int i = 0; i < siStyledText; ++i)
    {
        Active* pActive = FindActive(sapStyledText[i]->GetAttribute<Rml::String>(kTextAttr, ""));
        if (pActive && !pActive->pText)
        {
            pActive->pText = sapStyledText[i];
        }
        else
        {
            RestoreText(sapStyledText[i]);
        }
    }
    for (int i = 0; i < siStyledBg; ++i)
    {
        Active* pActive = FindActive(sapStyledBg[i]->GetAttribute<Rml::String>(kBgAttr, ""));
        if (pActive && !pActive->pBg)
        {
            pActive->pBg = sapStyledBg[i];
        }
        else
        {
            RestoreBg(sapStyledBg[i]);
        }
    }
    bool abUsed[kMaxCursors];
    memset(abUsed, 0, sizeof(abUsed));
    bool abFillUsed[kMaxFills];
    memset(abFillUsed, 0, sizeof(abFillUsed));
    bool bAny = false;
    for (int i = 0; i < siActive; ++i)
    {
        Active& kActive = sakActive[i];
        if (!kActive.pText)
        {
            if (kActive.pNative)
            {
                Claim(kActive, kActive.pNative);
            }
            else
            {
                Match(kActive);
            }
        }
        if (!kActive.pText)
        {
            continue;
        }
        bAny = true;
        StyleText(kActive);
        if (kActive.pBg)
        {
            StyleBg(kActive, abFillUsed);
        }
        if ((kActive.uiState == FLASHY_STATE_DELAY2 || kActive.uiState == FLASHY_STATE_CURSOR) &&
            !(kActive.pNative && Clipped(kActive.pNative, kActive.afCursor)))
        {
            Rml::Element* pCursor = TakeCursor(kActive.pText->GetOwnerDocument(), abUsed);
            if (pCursor)
            {
                StyleCursor(pCursor, kActive);
            }
        }
    }
    for (int i = 0; i < siCursors; ++i)
    {
        if (abUsed[i])
        {
            continue;
        }
        if (bAny)
        {
            sapCursors[i]->SetProperty("display", "none");
        }
        else
        {
            sapCursors[i]->GetParentNode()->RemoveChild(sapCursors[i]);
        }
    }
    for (int i = 0; i < siFills; ++i)
    {
        if (!abFillUsed[i])
        {
            sapFills[i]->GetParentNode()->RemoveChild(sapFills[i]);
        }
    }
    sbAny = bAny;
    return true;
}

}
