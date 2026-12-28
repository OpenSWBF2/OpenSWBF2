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
};

const unsigned int kMaxFontPixels = 4096;

unsigned int TextHeight(unsigned int uScreenWidth, unsigned int uScreenHeight);
unsigned int FontPixels(unsigned int uScreenWidth, unsigned int uScreenHeight, float fPoint);
unsigned int FontPixelsAt(unsigned int uTextHeight, float fPoint);
bool Begin();
unsigned int Width(const wchar_t* pcText, unsigned int uLength, const char* pcFace, unsigned int uPixels);
bool Add(const wchar_t* pcText, unsigned int uLength, const char* pcFace, unsigned int uPixels, bool bOutline,
         const float afInk[3], Label* pOut);
RedTexture* End();
void Release();
FT_MemoryRec_* FreeTypeMemory();
}
