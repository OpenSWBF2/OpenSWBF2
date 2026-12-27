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

unsigned int FontPixels(unsigned int uScreenWidth, unsigned int uScreenHeight, float fPoint);
bool Begin();
bool Add(const wchar_t* pcText, unsigned int uLength, const char* pcFace, unsigned int uPixels, bool bOutline,
         const float afInk[3], Label* pOut);
bool End();
void Release();
RedTexture* Atlas();
FT_MemoryRec_* FreeTypeMemory();
}
