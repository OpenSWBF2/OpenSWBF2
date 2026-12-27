#include <math.h>
#include <string.h>

#include "GalacticText.h"

#include "EawFL/EawCore.h"
#include "EawFL/FocFont.h"
#include "RedEngineFL/Graphics/PC/pcRedBackend.h"
#include "RedEngineFL/Graphics/PC/pcRedTexture.h"
#include "RedEngineFL/Util/RedLog.h"

#include <ft2build.h>
#include FT_FREETYPE_H
#include FT_MODULE_H
#include FT_TRUETYPE_TABLES_H

namespace
{

const unsigned int kMaxFaces = 8;
const unsigned int kMaxText = 256;
const unsigned int kPadding = 1;

struct OpenFace
{
    char acName[64];
    FT_Face pFace;
};

FT_Library spLibrary;
OpenFace sakFaces[kMaxFaces];
unsigned int suFaces;
unsigned int* spPixels;
unsigned int suShelfX;
unsigned int suShelfY;
unsigned int suShelfHeight;
RedTexture* spAtlas;

void* FtAlloc(FT_Memory, long lSize)
{
    return lSize > 0 ? EawAlloc((size_t)lSize) : 0;
}

void FtFree(FT_Memory, void* p)
{
    EawFree(p);
}

void* FtRealloc(FT_Memory, long lOld, long lNew, void* p)
{
    void* const pNew = lNew > 0 ? EawAlloc((size_t)lNew) : 0;
    if (pNew && p)
    {
        memcpy(pNew, p, (size_t)(lOld < lNew ? lOld : lNew));
    }
    if (pNew || lNew <= 0)
    {
        EawFree(p);
    }
    return pNew;
}

FT_MemoryRec_ skMemory = { 0, FtAlloc, FtFree, FtRealloc };

FT_Face Face(const char* pcName)
{
    for (unsigned int i = 0; i < suFaces; ++i)
    {
        if (_stricmp(sakFaces[i].acName, pcName) == 0)
        {
            return sakFaces[i].pFace;
        }
    }
    const FocFont::Face* const pData = FocFont::Find(pcName);
    if (!pData || suFaces == kMaxFaces || strlen(pcName) >= sizeof(sakFaces[0].acName))
    {
        LOG(LogEaw, Error, "galactic text: font %s is not available", pcName);
        return 0;
    }
    FT_Face pFace = 0;
    const FT_Error iError = FT_New_Memory_Face(spLibrary, pData->pData, (FT_Long)pData->uSize, 0, &pFace);
    if (iError != 0)
    {
        LOG(LogEaw, Error, "galactic text: font %s did not open, FT_New_Memory_Face error %d", pcName, iError);
        return 0;
    }
    strcpy(sakFaces[suFaces].acName, pcName);
    sakFaces[suFaces].pFace = pFace;
    ++suFaces;
    return pFace;
}

struct Metrics
{
    unsigned int uEm;
    int iAscent;
    unsigned int uCell;
    unsigned int uNotdef;
};

bool Measure(FT_Face pFace, unsigned int uPixels, Metrics* pOut)
{
    if (FT_Set_Pixel_Sizes(pFace, 0, uPixels) != 0)
    {
        return false;
    }
    const unsigned int uUnits = pFace->units_per_EM ? pFace->units_per_EM : 1;
    const TT_OS2* const pOs2 = (const TT_OS2*)FT_Get_Sfnt_Table(pFace, FT_SFNT_OS2);
    const unsigned int uWinAscent = pOs2 ? pOs2->usWinAscent : 0;
    const unsigned int uWinDescent = pOs2 ? pOs2->usWinDescent : 0;
    pOut->uEm = uPixels;
    int iAscent = (int)ceil((double)uWinAscent * uPixels / uUnits);
    pOut->iAscent = iAscent ? iAscent : (int)ceil(uPixels * 0.8);
    int iDescent = (int)ceil((double)uWinDescent * uPixels / uUnits);
    iDescent = iDescent ? iDescent : (int)ceil(uPixels * 0.2);
    const int iCell = pOut->iAscent + iDescent;
    pOut->uCell = iCell > 0 ? (unsigned int)iCell : 1;
    pOut->uNotdef = 0;
    if (FT_Load_Glyph(pFace, 0, FT_LOAD_NO_SCALE) == 0)
    {
        pOut->uNotdef = (unsigned int)floor((double)pFace->glyph->metrics.horiAdvance * uPixels / uUnits + 0.5);
    }
    return FT_Set_Pixel_Sizes(pFace, 0, uPixels) == 0;
}

bool Blank(wchar_t ch)
{
    return ch < 32 || ch == 173;
}

unsigned int Advance(FT_Face pFace, const Metrics& kMetrics, wchar_t ch)
{
    if (Blank(ch))
    {
        return kMetrics.uNotdef;
    }
    if (ch >= 128 && ch < 160)
    {
        return 0;
    }
    if (FT_Load_Glyph(pFace, FT_Get_Char_Index(pFace, ch), FT_LOAD_DEFAULT) != 0)
    {
        return 0;
    }
    const FT_Pos iAdvance = pFace->glyph->advance.x;
    return iAdvance > 0 ? (unsigned int)((iAdvance + 32) >> 6) : 0;
}

void DrawGlyph(FT_Face pFace, const Metrics& kMetrics, wchar_t ch, unsigned int uCursor, unsigned int uAdvance,
               unsigned char* pucMask, unsigned int uWidth)
{
    if (!uAdvance || Blank(ch) || (ch >= 128 && ch < 160))
    {
        return;
    }
    if (FT_Load_Glyph(pFace, FT_Get_Char_Index(pFace, ch), FT_LOAD_DEFAULT) != 0 ||
        FT_Render_Glyph(pFace->glyph, FT_RENDER_MODE_NORMAL) != 0)
    {
        return;
    }
    const FT_Bitmap& kBitmap = pFace->glyph->bitmap;
    if (kBitmap.pixel_mode != FT_PIXEL_MODE_GRAY || !kBitmap.buffer)
    {
        return;
    }
    const int iLeft = (int)uCursor + pFace->glyph->bitmap_left;
    const int iTop = kMetrics.iAscent - pFace->glyph->bitmap_top;
    const int iClipRight = (int)(uCursor + uAdvance < uWidth ? uCursor + uAdvance : uWidth);
    for (unsigned int r = 0; r < kBitmap.rows; ++r)
    {
        const int y = iTop + (int)r;
        if (y < 0 || y >= (int)kMetrics.uCell)
        {
            continue;
        }
        const unsigned char* const pucRow = kBitmap.buffer + (ptrdiff_t)r * kBitmap.pitch;
        for (unsigned int c = 0; c < kBitmap.width; ++c)
        {
            const int x = iLeft + (int)c;
            if (x < (int)uCursor || x >= iClipRight)
            {
                continue;
            }
            unsigned char& rucDst = pucMask[(size_t)y * uWidth + x];
            rucDst = pucRow[c] > rucDst ? pucRow[c] : rucDst;
        }
    }
}

unsigned char Byte(float f)
{
    return (unsigned char)(f <= 0.0f ? 0 : f >= 255.0f ? 255 : (int)(f + 0.5f));
}

void Close()
{
    delete[] spPixels;
    spPixels = 0;
    for (unsigned int i = 0; i < suFaces; ++i)
    {
        FT_Done_Face(sakFaces[i].pFace);
    }
    suFaces = 0;
    if (spLibrary)
    {
        FT_Done_Library(spLibrary);
        spLibrary = 0;
    }
}

bool Place(unsigned int uWidth, unsigned int uHeight, unsigned int* puX, unsigned int* puY)
{
    if (uWidth + kPadding > GalacticText::kAtlasSize || uHeight + kPadding > GalacticText::kAtlasSize)
    {
        return false;
    }
    if (suShelfX + uWidth + kPadding > GalacticText::kAtlasSize)
    {
        suShelfX = 0;
        suShelfY += suShelfHeight;
        suShelfHeight = 0;
    }
    if (suShelfY + uHeight + kPadding > GalacticText::kAtlasSize)
    {
        return false;
    }
    *puX = suShelfX;
    *puY = suShelfY;
    suShelfX += uWidth + kPadding;
    suShelfHeight = uHeight + kPadding > suShelfHeight ? uHeight + kPadding : suShelfHeight;
    return true;
}

}

unsigned int GalacticText::FontPixels(unsigned int uScreenWidth, unsigned int uScreenHeight, float fPoint)
{
    const unsigned int uByWidth = (unsigned int)(((unsigned long long)uScreenWidth * 768) / 1024);
    const unsigned int uHeight = uScreenHeight < uByWidth ? uScreenHeight : uByWidth;
    const float fDpi = (float)((float)uHeight * 96.0f) * 0.0016666667f;
    const double dPixels = floor((double)(int)fDpi * fPoint / 72.0);
    return dPixels >= 1.0 ? (unsigned int)dPixels : 1;
}

bool GalacticText::Begin()
{
    Release();
    if (FT_New_Library(&skMemory, &spLibrary) != 0)
    {
        spLibrary = 0;
        LOG(LogEaw, Error, "galactic text: FT_New_Library failed");
        return false;
    }
    FT_Add_Default_Modules(spLibrary);
    spPixels = new unsigned int[kAtlasSize * kAtlasSize];
    memset(spPixels, 0, sizeof(unsigned int) * kAtlasSize * kAtlasSize);
    suShelfX = suShelfY = suShelfHeight = 0;
    return true;
}

bool GalacticText::Add(const wchar_t* pcText, unsigned int uLength, const char* pcFace, unsigned int uPixels,
                       bool bOutline, const float afInk[3], Label* pOut)
{
    memset(pOut, 0, sizeof(*pOut));
    if (!spLibrary || !spPixels || !pcText || !pcFace || uLength > kMaxText)
    {
        return false;
    }
    FT_Face const pFace = Face(pcFace);
    Metrics kMetrics;
    if (!pFace || !Measure(pFace, uPixels, &kMetrics))
    {
        return false;
    }
    unsigned int auAdvance[kMaxText];
    unsigned int uTotal = 0;
    for (unsigned int i = 0; i < uLength; ++i)
    {
        auAdvance[i] = Advance(pFace, kMetrics, pcText[i]);
        uTotal += auAdvance[i];
    }
    const unsigned int uMaskWidth = ((uTotal + 1) / 2) * 2 > 2 ? ((uTotal + 1) / 2) * 2 : 2;
    const unsigned int w = uMaskWidth + 1;
    const unsigned int h = kMetrics.uCell;
    if (w > kAtlasSize || h > kAtlasSize)
    {
        return false;
    }
    unsigned char* const pucMask = new unsigned char[(size_t)uMaskWidth * h];
    memset(pucMask, 0, (size_t)uMaskWidth * h);
    unsigned int uCursor = 0;
    for (unsigned int i = 0; i < uLength; ++i)
    {
        DrawGlyph(pFace, kMetrics, pcText[i], uCursor, auAdvance[i], pucMask, uMaskWidth);
        uCursor += auAdvance[i];
    }
    unsigned char* const pucData = new unsigned char[(size_t)w * h];
    for (unsigned int y = 0; y < h; ++y)
    {
        for (unsigned int x = 0; x < w; ++x)
        {
            const unsigned char ucHere = x < uMaskWidth ? pucMask[(size_t)y * uMaskWidth + x] : 0;
            const unsigned char ucLeft = x > 0 ? pucMask[(size_t)y * uMaskWidth + x - 1] : 0;
            pucData[(size_t)y * w + x] = ucHere > ucLeft ? ucHere : ucLeft;
        }
    }
    delete[] pucMask;
    const unsigned int d = bOutline ? 1 : 0;
    const unsigned int uOutWidth = w + (bOutline ? 2 : 0);
    const unsigned int uOutHeight = h + (bOutline ? 2 : 0);
    unsigned int uX = 0;
    unsigned int uY = 0;
    if (!Place(uOutWidth, uOutHeight, &uX, &uY))
    {
        delete[] pucData;
        LOG(LogEaw, Warning, "galactic text: the text atlas is full, a %ux%u label is not drawn", uOutWidth, uOutHeight);
        return false;
    }
    unsigned char* const pucRgba = new unsigned char[(size_t)uOutWidth * uOutHeight * 4];
    memset(pucRgba, 0, (size_t)uOutWidth * uOutHeight * 4);
    if (bOutline)
    {
        for (unsigned int y = 0; y < h; ++y)
        {
            for (unsigned int x = 0; x < w; ++x)
            {
                const unsigned char m = pucData[(size_t)y * w + x];
                if (!m)
                {
                    continue;
                }
                for (unsigned int j = 0; j < 3; ++j)
                {
                    for (unsigned int i = 0; i < 3; ++i)
                    {
                        unsigned char& rucA = pucRgba[(((size_t)y + j) * uOutWidth + x + i) * 4 + 3];
                        rucA = m > rucA ? m : rucA;
                    }
                }
            }
        }
        for (unsigned int y = 1; y <= h; ++y)
        {
            pucRgba[((size_t)y * uOutWidth + w + 1) * 4 + 3] = pucData[(size_t)(y - 1) * w + w - 1];
        }
        for (unsigned int x = 1; x <= w; ++x)
        {
            pucRgba[(((size_t)h + 1) * uOutWidth + x) * 4 + 3] = pucData[(size_t)(h - 1) * w + x - 1];
        }
        pucRgba[(((size_t)h + 1) * uOutWidth + w + 1) * 4 + 3] = 0;
    }
    for (unsigned int y = 0; y < h; ++y)
    {
        for (unsigned int x = 0; x < w; ++x)
        {
            const unsigned char m = pucData[(size_t)y * w + x];
            if (!m)
            {
                continue;
            }
            unsigned char* const p = &pucRgba[(((size_t)y + d) * uOutWidth + x + d) * 4];
            for (int c = 0; c < 3; ++c)
            {
                p[c] = Byte(m * (afInk[c] * 255.0f) / 255.0f);
            }
            p[3] = m;
        }
    }
    delete[] pucData;
    for (unsigned int y = 0; y < uOutHeight; ++y)
    {
        for (unsigned int x = 0; x < uOutWidth; ++x)
        {
            const unsigned int uAtX = uX + x;
            const unsigned int uAtY = uY + y;
            if (uAtX >= kAtlasSize || uAtY >= kAtlasSize)
            {
                continue;
            }
            const unsigned char* const p = &pucRgba[((size_t)y * uOutWidth + x) * 4];
            spPixels[(size_t)uAtY * kAtlasSize + uAtX] =
                ((unsigned int)p[3] << 24) | ((unsigned int)p[0] << 16) | ((unsigned int)p[1] << 8) | p[2];
        }
    }
    delete[] pucRgba;
    pOut->uX = uX;
    pOut->uY = uY;
    pOut->uWidth = uOutWidth;
    pOut->uHeight = uOutHeight;
    return true;
}

bool GalacticText::End()
{
    bool bOk = false;
    if (spPixels)
    {
        spAtlas = new RedTexture(kAtlasSize, kAtlasSize, RED_FMT_A8R8G8B8, 1, 0, RED_POOL_MANAGED, 0);
        RedGpuLockedRect kRect;
        if (spAtlas->m_pTexture &&
            SUCCEEDED(RedGetBackend().LockRect((RedGpuTexture*)spAtlas->m_pTexture, 0, &kRect, 0)) && kRect.pBits &&
            (unsigned int)kRect.Pitch >= kAtlasSize * 4)
        {
            for (unsigned int y = 0; y < kAtlasSize; ++y)
            {
                memcpy((unsigned char*)kRect.pBits + (size_t)y * kRect.Pitch, spPixels + (size_t)y * kAtlasSize,
                       kAtlasSize * 4);
            }
            RedGetBackend().UnlockRect((RedGpuTexture*)spAtlas->m_pTexture, 0);
            bOk = true;
        }
        else
        {
            LOG(LogEaw, Error, "galactic text: the text atlas was not created");
            delete spAtlas;
            spAtlas = 0;
        }
    }
    Close();
    return bOk;
}

void GalacticText::Release()
{
    Close();
    delete spAtlas;
    spAtlas = 0;
}

RedTexture* GalacticText::Atlas()
{
    return spAtlas;
}

FT_MemoryRec_* GalacticText::FreeTypeMemory()
{
    return &skMemory;
}
