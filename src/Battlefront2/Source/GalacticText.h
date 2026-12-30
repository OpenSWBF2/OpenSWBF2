#pragma once

class RedTexture;
struct FT_MemoryRec_;

namespace GalacticText
{
const unsigned int kAtlasSize = 1024;

struct Label
{
    unsigned int uX;
    unsigned int uY;
    unsigned int uWidth;
    unsigned int uHeight;
    unsigned int uShineX;
    unsigned int uShineY;
    bool bShine;
};

const unsigned int kMaxFontPixels = 4096;

struct Ink
{
    float afTop[4];
    float afBottom[4];
    bool bOutline;
    bool bEmboss;
    unsigned int uPadding;
    double dStretch;
    unsigned int uScreenHeight;
    float fShineBright;
};

unsigned int TextHeight(unsigned int uScreenWidth, unsigned int uScreenHeight);
unsigned int FontPixels(unsigned int uScreenWidth, unsigned int uScreenHeight, float fPoint);
unsigned int FontPixelsAt(unsigned int uTextHeight, float fPoint);
bool Begin();
unsigned int Width(const wchar_t* pcText, unsigned int uLength, const char* pcFace, unsigned int uPixels);
bool Add(const wchar_t* pcText, unsigned int uLength, const char* pcFace, unsigned int uPixels, bool bOutline,
         const float afInk[3], Label* pOut, bool bEmboss = false, unsigned int uScreenHeight = 0);
unsigned int InkCell(const char* pcFace, unsigned int uPixels, double dStretch);
unsigned int InkWidth(const wchar_t* pcText, unsigned int uLength, const char* pcFace, unsigned int uPixels,
                      double dStretch, unsigned int uPadding);
bool AddInk(const wchar_t* pcText, unsigned int uLength, const char* pcFace, unsigned int uPixels, const Ink& kInk,
            Label* pBase, Label* pShine);
RedTexture* End();
void Release();
FT_MemoryRec_* FreeTypeMemory();
}
