#pragma once

#include <stddef.h>

#include "GalacticText.h"
#include "EawFL/FocMtd.h"

class RedTexture;

namespace GalacticMath
{
struct Matrix;
}

namespace FocUiStyle
{
struct Icon
{
    float afUv[4];
    float afSize[2];
    bool bLoaded;
};

struct Art
{
    FocMtd::Atlas kAtlas;
    bool bAtlas;
    RedTexture* pTexture;
};

struct Style
{
    char acFace[48];
    bool bOwnFace;
    float fPoint;
    float afColor[4];
    int iAlign;
    bool bOutline;
    bool bEmboss;
    float afOffset[2];
    float fMaxWidth;
    float fScale;
};

const float kMaxPoint = 200.0f;

const char* Value(const char* pcComponent, const char* pcTag);
bool Yes(const char* pcComponent, const char* pcTag);
unsigned int Floats(const char* pcComponent, const char* pcTag, float* afOut, unsigned int uMax);
float Number(const char* pcComponent, const char* pcTag, float fDefault);
bool TextureName(const char* pcComponent, const char* pcTag, unsigned int uIndex, char* acOut, size_t uSize);
bool ValueToken(const char* pcComponent, const char* pcTag, unsigned int uIndex, char* acOut, size_t uSize);
bool LoadArt(Art* pArt);
void FreeArt(Art* pArt);
void LoadArtIcon(const Art& kArt, const char* pcName, Icon* pOut);
void ReadStyle(const char* pcName, bool bSecondary, Style* pOut);
bool AddText(const wchar_t* pcText, unsigned int uLength, const Style& kStyle, const float afInk[3],
             GalacticText::Label* pOut);
bool AddTextAt(const wchar_t* pcText, unsigned int uLength, const Style& kStyle, const float afInk[3], float fScale,
               unsigned int uTextHeight, GalacticText::Label* pOut);
void DrawLabel(const GalacticMath::Matrix& kScreen, RedTexture* pText, const GalacticText::Label& kLabel,
              const Style& kStyle, int iWidget, float fAlpha);
void DrawShine(const GalacticMath::Matrix& kScreen, RedTexture* pText, const GalacticText::Label& kLabel, float fX,
               float fY, float fW, float fH, float fAlpha);
}
