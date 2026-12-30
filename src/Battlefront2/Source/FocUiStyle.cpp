#include <float.h>
#include <math.h>
#include <string.h>

#include "FocUi.h"
#include "FocUiStyle.h"
#include "GalacticMarkers.h"
#include "GalacticMaterial.h"
#include "EawFL/FocDatabase.h"
#include "EawFL/FocNumbers.h"
#include "EawFL/JsMath.h"
#include "RedEngineFL/Graphics/PC/pcRedTexture.h"
#include "RedEngineFL/Util/RedLog.h"

namespace
{
const char kAtlasKey[] = "Data\\Art\\Textures\\MT_COMMANDBAR.MTD";
const char kSeparators[] = " \t\r\n";

bool Nth(const char* pcText, unsigned int uIndex, char* acOut, size_t uSize)
{
    acOut[0] = 0;
    const char* pc = pcText;
    for (unsigned int i = 0; pc && i <= uIndex; ++i)
    {
        pc = FocNumbers::NextToken(pc, kSeparators, acOut, uSize);
        if (!pc)
        {
            acOut[0] = 0;
        }
    }
    return acOut[0] != 0;
}
}

const char* FocUiStyle::Value(const char* pcComponent, const char* pcTag)
{
    const FocDatabase::Node uComponent = GalacticMarkers::Component(pcComponent);
    if (uComponent == FocDatabase::kNone)
    {
        return 0;
    }
    const FocDatabase::Node uNode = FocDatabase::NodeChild(uComponent, pcTag);
    return uNode != FocDatabase::kNone ? FocDatabase::NodeText(uNode) : 0;
}

bool FocUiStyle::Yes(const char* pcComponent, const char* pcTag)
{
    return FocNumbers::ParseBool(Value(pcComponent, pcTag), false);
}

unsigned int FocUiStyle::Floats(const char* pcComponent, const char* pcTag, float* afOut, unsigned int uMax)
{
    const char* const pc = Value(pcComponent, pcTag);
    return pc ? FocNumbers::ParseFloatList(pc, afOut, uMax) : 0;
}

float FocUiStyle::Number(const char* pcComponent, const char* pcTag, float fDefault)
{
    float f = 0.0f;
    return FocNumbers::ParseFloat(Value(pcComponent, pcTag), &f) && _finite(f) ? f : fDefault;
}

bool FocUiStyle::TextureName(const char* pcComponent, const char* pcTag, unsigned int uIndex, char* acOut,
                             size_t uSize)
{
    acOut[0] = 0;
    const FocDatabase::Node uComponent = GalacticMarkers::Component(pcComponent);
    if (uComponent == FocDatabase::kNone)
    {
        return false;
    }
    char acLast[96] = "";
    unsigned int uSeen = 0;
    for (FocDatabase::Node n = FocDatabase::FirstChild(uComponent); n != FocDatabase::kNone;
         n = FocDatabase::NextSibling(n))
    {
        const char* const pcNodeTag = FocDatabase::NodeTag(n);
        if (!pcNodeTag || _stricmp(pcNodeTag, pcTag) != 0)
        {
            continue;
        }
        char acToken[96];
        for (const char* pc = FocDatabase::NodeText(n);
             pc && (pc = FocNumbers::NextToken(pc, kSeparators, acToken, sizeof(acToken))) != 0;)
        {
            strcpy(acLast, acToken);
            if (uSeen++ == uIndex)
            {
                strncpy(acOut, acToken, uSize - 1);
                acOut[uSize - 1] = 0;
                return acOut[0] != 0;
            }
        }
    }
    strncpy(acOut, acLast, uSize - 1);
    acOut[uSize - 1] = 0;
    return acOut[0] != 0;
}

bool FocUiStyle::ValueToken(const char* pcComponent, const char* pcTag, unsigned int uIndex, char* acOut,
                            size_t uSize)
{
    return Nth(Value(pcComponent, pcTag), uIndex, acOut, uSize);
}

bool FocUiStyle::LoadArt(Art* pArt)
{
    pArt->bAtlas = FocMtd::Load(kAtlasKey, &pArt->kAtlas);
    pArt->pTexture = pArt->bAtlas ? GalacticMaterial::LoadTexture(pArt->kAtlas.acTexture) : 0;
    if (!pArt->bAtlas || !pArt->pTexture)
    {
        LOG(LogEaw, Error, "focui: %s or its texture did not load", kAtlasKey);
    }
    return pArt->bAtlas && pArt->pTexture;
}

void FocUiStyle::FreeArt(Art* pArt)
{
    if (pArt->bAtlas)
    {
        FocMtd::Free(&pArt->kAtlas);
    }
    pArt->bAtlas = false;
    pArt->pTexture = 0;
}

void FocUiStyle::LoadArtIcon(const Art& kArt, const char* pcName, Icon* pOut)
{
    pOut->bLoaded = false;
    if (!kArt.bAtlas || !kArt.pTexture || !pcName || !pcName[0])
    {
        return;
    }
    const FocMtd::Entry* const pEntry = FocMtd::Find(kArt.kAtlas, pcName);
    if (!pEntry)
    {
        LOG(LogEaw, Warning, "focui: icon %s is not in %s", pcName, kAtlasKey);
        return;
    }
    FocMtd::Uv(*pEntry, kArt.pTexture->GetWidth(), kArt.pTexture->GetHeight(), pOut->afUv);
    pOut->afSize[0] = (float)pEntry->uWidth;
    pOut->afSize[1] = (float)pEntry->uHeight;
    pOut->bLoaded = true;
}

void FocUiStyle::ReadStyle(const char* pcName, bool bSecondary, Style* pOut)
{
    memset(pOut, 0, sizeof(*pOut));
    const FocDatabase::Object uConstants = FocDatabase::TheConstants();
    const float fDefaultPoint =
        (float)JsMath::Trunc(FocDatabase::GetFloat(uConstants, "Text_Button_Default_Font_Size", 7.0f));
    char acOwn[48];
    FocNumbers::Trim(Value(pcName, "Font_Name"), acOwn, sizeof(acOwn));
    pOut->bOwnFace = acOwn[0] != 0;
    if (pOut->bOwnFace)
    {
        strcpy(pOut->acFace, acOwn);
        pOut->fPoint = (float)JsMath::Trunc(Number(pcName, "Font_Point_Size", fDefaultPoint));
    }
    else
    {
        FocNumbers::Trim(FocDatabase::Get(uConstants, "Text_Button_Default_Font_Name"), pOut->acFace,
                         sizeof(pOut->acFace));
        if (!pOut->acFace[0])
        {
            strcpy(pOut->acFace, "EmpireAtWar-Medium");
        }
        pOut->fPoint = fDefaultPoint;
    }
    pOut->fPoint = pOut->fPoint > kMaxPoint ? kMaxPoint : pOut->fPoint;
    float afColor[4] = { 255.0f, 255.0f, 255.0f, 255.0f };
    Floats(pcName, bSecondary ? "Text_Color2" : "Text_Color", afColor, 4);
    for (int i = 0; i < 4; ++i)
    {
        pOut->afColor[i] = afColor[i] / 255.0f;
    }
    pOut->iAlign = Yes(pcName, "Left_Justified") ? 1 : Yes(pcName, "Right_Justified") ? 2 : 0;
    pOut->bOutline = Yes(pcName, "Text_Outline");
    pOut->bEmboss = Yes(pcName, "Text_Emboss");
    Floats(pcName, bSecondary ? "Text_Offset2" : "Text_Offset", pOut->afOffset, 2);
    for (int i = 0; i < 2; ++i)
    {
        pOut->afOffset[i] = _finite(pOut->afOffset[i]) ? pOut->afOffset[i] : 0.0f;
    }
    pOut->fMaxWidth = Number(pcName, "Max_Text_Width", 0.0f);
    pOut->fScale = Number(pcName, "Scale", 1.0f);
}

bool FocUiStyle::AddText(const wchar_t* pcText, unsigned int uLength, const Style& kStyle, const float afInk[3],
                         GalacticText::Label* pOut)
{
    const float s = FocUi::Scale();
    return s > 0.0f &&
           AddTextAt(pcText, uLength, kStyle, afInk, s, (unsigned int)floorf(s * 768.0f + 0.5f), pOut);
}

bool FocUiStyle::AddTextAt(const wchar_t* pcText, unsigned int uLength, const Style& kStyle, const float afInk[3],
                           float s, unsigned int uHeight, GalacticText::Label* pOut)
{
    if (!uLength || kStyle.fScale == 0.0f || !(s > 0.0f))
    {
        return false;
    }
    for (float fPoint = kStyle.fPoint;; fPoint -= 1.0f)
    {
        const unsigned int uPixels = GalacticText::FontPixelsAt(uHeight, fPoint);
        if (kStyle.bOwnFace && kStyle.fMaxWidth != 0.0f && fPoint > 6.0f &&
            (float)GalacticText::Width(pcText, uLength, kStyle.acFace, uPixels) / s * kStyle.fScale > kStyle.fMaxWidth)
        {
            continue;
        }
        return GalacticText::Add(pcText, uLength, kStyle.acFace, uPixels, kStyle.bOutline, afInk, pOut,
                                 kStyle.bEmboss, uHeight);
    }
}

void FocUiStyle::DrawLabel(const GalacticMath::Matrix& kScreen, RedTexture* pText, const GalacticText::Label& kLabel,
                          const Style& kStyle, int iWidget, float fAlpha)
{
    if (!pText || iWidget < 0)
    {
        return;
    }
    const FocUi::Widget& w = FocUi::At((unsigned int)iWidget);
    const float s = FocUi::Scale();
    const float fAtlas = (float)GalacticText::kAtlasSize;
    const float fW = (float)kLabel.uWidth * kStyle.fScale;
    const float fH = (float)kLabel.uHeight * kStyle.fScale;
    float fX = w.afOrigin[0] + kStyle.afOffset[0] * s;
    const float fY = w.afOrigin[1] - kStyle.afOffset[1] * s - fH * 0.5f;
    fX -= kStyle.iAlign == 1 ? 0.0f : kStyle.iAlign == 2 ? fW : fW * 0.5f;
    const float afUv[4] = { kLabel.uX / fAtlas, kLabel.uY / fAtlas, (kLabel.uX + kLabel.uWidth) / fAtlas,
                            (kLabel.uY + kLabel.uHeight) / fAtlas };
    GalacticMaterial::PrimVertex akQuad[6];
    GalacticMarkers::ScreenQuad(floorf(fX + 0.5f), floorf(fY + 0.5f), fW, fH, afUv,
                                GalacticMaterial::Color(1.0f, 1.0f, 1.0f, fAlpha), akQuad);
    GalacticMaterial::DrawPrims(false, false, GalacticMaterial::PrimLinear, kScreen, pText, akQuad, 2);
    DrawShine(kScreen, pText, kLabel, floorf(fX + 0.5f), floorf(fY + 0.5f), fW, fH, fAlpha);
}

void FocUiStyle::DrawShine(const GalacticMath::Matrix& kScreen, RedTexture* pText, const GalacticText::Label& kLabel,
                           float fX, float fY, float fW, float fH, float fAlpha)
{
    if (!pText || !kLabel.bShine)
    {
        return;
    }
    const float fAtlas = (float)GalacticText::kAtlasSize;
    const float afUv[4] = { kLabel.uShineX / fAtlas, kLabel.uShineY / fAtlas,
                            (kLabel.uShineX + kLabel.uWidth) / fAtlas, (kLabel.uShineY + kLabel.uHeight) / fAtlas };
    GalacticMaterial::PrimVertex akQuad[6];
    GalacticMarkers::ScreenQuad(fX, fY, fW, fH, afUv, GalacticMaterial::Color(fAlpha, fAlpha, fAlpha, 1.0f), akQuad);
    GalacticMaterial::DrawPrims(true, false, GalacticMaterial::PrimLinear, kScreen, pText, akQuad, 2);
}
