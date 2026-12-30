#include <windows.h>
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
const DWORD kMaxSystemFontBytes = 32u * 1024u * 1024u;
const DWORD kCollectionTag = 0x66637474;

struct OpenFace
{
    char acName[64];
    FT_Face pFace;
    unsigned char* pSystemData;
};

FT_Library spLibrary;
OpenFace sakFaces[kMaxFaces];
unsigned int suFaces;
unsigned int* spPixels;
unsigned int suShelfX;
unsigned int suShelfY;
unsigned int suShelfHeight;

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

FT_Face Remember(const char* pcName, FT_Face pFace, unsigned char* pSystemData)
{
    strcpy(sakFaces[suFaces].acName, pcName);
    sakFaces[suFaces].pFace = pFace;
    sakFaces[suFaces].pSystemData = pSystemData;
    ++suFaces;
    return pFace;
}

HFONT SystemHandle(const char* pcFace)
{
    return CreateFontA(0, 0, 0, 0, FW_BOLD, 0, 0, 0, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                       ANTIALIASED_QUALITY, VARIABLE_PITCH, pcFace);
}

unsigned char* FontBytes(HDC hDc, DWORD uTable, size_t* puSize)
{
    const DWORD uSize = GetFontData(hDc, uTable, 0, 0, 0);
    if (uSize == GDI_ERROR || uSize == 0 || uSize > kMaxSystemFontBytes)
    {
        return 0;
    }
    unsigned char* pucData = (unsigned char*)EawAlloc(uSize);
    if (pucData && GetFontData(hDc, uTable, 0, pucData, uSize) != uSize)
    {
        EawFree(pucData);
        pucData = 0;
    }
    *puSize = uSize;
    return pucData;
}

long CollectionIndex(const unsigned char* pucData, size_t uSize, const char* pcFamily, bool bBold)
{
    FT_Face pFace = 0;
    if (FT_New_Memory_Face(spLibrary, pucData, (FT_Long)uSize, -1, &pFace) != 0)
    {
        return -1;
    }
    const FT_Long lFaces = pFace->num_faces;
    FT_Done_Face(pFace);
    long lFamily = -1;
    for (FT_Long i = 0; i < lFaces; ++i)
    {
        if (FT_New_Memory_Face(spLibrary, pucData, (FT_Long)uSize, i, &pFace) != 0)
        {
            continue;
        }
        const bool bFamily = pFace->family_name && _stricmp(pFace->family_name, pcFamily) == 0;
        const bool bStyle = ((pFace->style_flags & FT_STYLE_FLAG_BOLD) != 0) == bBold;
        FT_Done_Face(pFace);
        if (bFamily && bStyle)
        {
            return (long)i;
        }
        lFamily = bFamily && lFamily < 0 ? (long)i : lFamily;
    }
    return lFamily;
}

unsigned char* SystemFont(const char* pcName, size_t* puSize, long* plWeight, long* plIndex)
{
    const int iWeight = FW_BOLD;
    *plIndex = 0;
    HDC const hDc = CreateCompatibleDC(0);
    if (!hDc)
    {
        LOG(LogEaw, Error, "galactic text: font %s is not available, CreateCompatibleDC failed (GDI)", pcName);
        return 0;
    }
    HFONT hFont = SystemHandle(pcName);
    if (!hFont)
    {
        LOG(LogEaw, Error, "galactic text: font %s is not available, CreateFontA failed (GDI)", pcName);
        DeleteDC(hDc);
        return 0;
    }
    HGDIOBJ const hOld = SelectObject(hDc, hFont);
    char acFace[LF_FACESIZE] = "";
    if (!GetTextFaceA(hDc, sizeof(acFace), acFace))
    {
        acFace[0] = 0;
    }
    if (_stricmp(acFace, pcName) != 0 && strcmp(pcName, "Arial") != 0)
    {
        HFONT const hArial = SystemHandle("Arial");
        if (hArial)
        {
            SelectObject(hDc, hArial);
            DeleteObject(hFont);
            hFont = hArial;
            LOG(LogEaw, Warning, "galactic text: GDI has no face %s (it offered %s), using Arial", pcName,
                acFace[0] ? acFace : "none");
            if (!GetTextFaceA(hDc, sizeof(acFace), acFace))
            {
                acFace[0] = 0;
            }
        }
    }
    TEXTMETRICA kMetrics = {};
    if (!GetTextMetricsA(hDc, &kMetrics))
    {
        kMetrics.tmWeight = iWeight;
    }
    *plWeight = (long)kMetrics.tmWeight;
    size_t uSize = 0;
    unsigned char* pucData = FontBytes(hDc, kCollectionTag, &uSize);
    if (pucData)
    {
        const long lIndex = CollectionIndex(pucData, uSize, acFace, kMetrics.tmWeight >= FW_SEMIBOLD);
        if (lIndex >= 0)
        {
            *plIndex = lIndex;
        }
        else
        {
            EawFree(pucData);
            pucData = 0;
        }
    }
    if (!pucData)
    {
        pucData = FontBytes(hDc, 0, &uSize);
    }
    if (pucData)
    {
        *puSize = uSize;
    }
    else
    {
        LOG(LogEaw, Error, "galactic text: font %s is not available, GetFontData gave no data (GDI)", pcName);
    }
    SelectObject(hDc, hOld);
    DeleteObject(hFont);
    DeleteDC(hDc);
    return pucData;
}

FT_Face Face(const char* pcName)
{
    for (unsigned int i = 0; i < suFaces; ++i)
    {
        if (_stricmp(sakFaces[i].acName, pcName) == 0)
        {
            return sakFaces[i].pFace;
        }
    }
    if (suFaces == kMaxFaces || strlen(pcName) >= sizeof(sakFaces[0].acName))
    {
        LOG(LogEaw, Error, "galactic text: font %s is not available", pcName);
        return 0;
    }
    const FocFont::Face* const pData = FocFont::Find(pcName);
    unsigned char* pSystemData = 0;
    const unsigned char* pucBytes = 0;
    size_t uBytes = 0;
    long lWeight = 0;
    long lIndex = 0;
    if (pData)
    {
        pucBytes = pData->pData;
        uBytes = pData->uSize;
    }
    else
    {
        pSystemData = SystemFont(pcName, &uBytes, &lWeight, &lIndex);
        if (!pSystemData)
        {
            return Remember(pcName, 0, 0);
        }
        pucBytes = pSystemData;
    }
    FT_Face pFace = 0;
    const FT_Error iError = FT_New_Memory_Face(spLibrary, pucBytes, (FT_Long)uBytes, lIndex, &pFace);
    if (iError != 0)
    {
        LOG(LogEaw, Error, "galactic text: font %s did not open, FT_New_Memory_Face error %d", pcName, iError);
        EawFree(pSystemData);
        return Remember(pcName, 0, 0);
    }
    if (pSystemData)
    {
        LOG(LogEaw, Inform, "galactic text: %s resolved to %s %s weight %ld face %ld (GDI)", pcName,
            pFace->family_name ? pFace->family_name : "?", pFace->style_name ? pFace->style_name : "?", lWeight,
            lIndex);
    }
    return Remember(pcName, pFace, pSystemData);
}

struct Metrics
{
    unsigned int uEm;
    int iAscent;
    unsigned int uCell;
    unsigned int uNotdef;
};

unsigned int EmOf(unsigned int uPixels, double dStretch)
{
    const float fStretch = (float)dStretch;
    if (fStretch >= 1.0001f || fStretch <= 0.9999f)
    {
        const double dEm = floor((double)uPixels * dStretch + 0.5);
        return dEm >= (double)GalacticText::kMaxFontPixels ? GalacticText::kMaxFontPixels
               : dEm >= 1.0                                 ? (unsigned int)dEm
                                                            : 1;
    }
    return uPixels;
}

bool Measure(FT_Face pFace, unsigned int uPixels, double dStretch, Metrics* pOut)
{
    const unsigned int uEm = EmOf(uPixels, dStretch);
    if (FT_Set_Pixel_Sizes(pFace, uPixels, uEm) != 0)
    {
        return false;
    }
    const unsigned int uUnits = pFace->units_per_EM ? pFace->units_per_EM : 1;
    const TT_OS2* const pOs2 = (const TT_OS2*)FT_Get_Sfnt_Table(pFace, FT_SFNT_OS2);
    const unsigned int uWinAscent = pOs2 ? pOs2->usWinAscent : 0;
    const unsigned int uWinDescent = pOs2 ? pOs2->usWinDescent : 0;
    pOut->uEm = uEm;
    int iAscent = (int)ceil((double)uWinAscent * uEm / uUnits);
    pOut->iAscent = iAscent ? iAscent : (int)ceil(uEm * 0.8);
    int iDescent = (int)ceil((double)uWinDescent * uEm / uUnits);
    iDescent = iDescent ? iDescent : (int)ceil(uEm * 0.2);
    const int iCell = pOut->iAscent + iDescent;
    pOut->uCell = iCell > 0 ? (unsigned int)iCell : 1;
    pOut->uNotdef = 0;
    if (FT_Load_Glyph(pFace, 0, FT_LOAD_NO_SCALE) == 0)
    {
        pOut->uNotdef = (unsigned int)floor((double)pFace->glyph->metrics.horiAdvance * uPixels / uUnits + 0.5);
    }
    return FT_Set_Pixel_Sizes(pFace, uPixels, uEm) == 0;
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
    return (unsigned char)(!(f > 0.0f) ? 0 : f >= 255.0f ? 255 : (int)(f + 0.5f));
}

void Close()
{
    delete[] spPixels;
    spPixels = 0;
    for (unsigned int i = 0; i < suFaces; ++i)
    {
        if (sakFaces[i].pFace)
        {
            FT_Done_Face(sakFaces[i].pFace);
        }
        EawFree(sakFaces[i].pSystemData);
        sakFaces[i].pSystemData = 0;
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

void Blit(const unsigned char* pucRgba, unsigned int uWidth, unsigned int uHeight, unsigned int uX, unsigned int uY)
{
    for (unsigned int y = 0; y < uHeight; ++y)
    {
        for (unsigned int x = 0; x < uWidth; ++x)
        {
            const unsigned int uAtX = uX + x;
            const unsigned int uAtY = uY + y;
            if (uAtX >= GalacticText::kAtlasSize || uAtY >= GalacticText::kAtlasSize)
            {
                continue;
            }
            const unsigned char* const p = &pucRgba[((size_t)y * uWidth + x) * 4];
            spPixels[(size_t)uAtY * GalacticText::kAtlasSize + uAtX] =
                ((unsigned int)p[3] << 24) | ((unsigned int)p[0] << 16) | ((unsigned int)p[1] << 8) | p[2];
        }
    }
}

bool PlaceAndBlit(const unsigned char* pucRgba, unsigned int uWidth, unsigned int uHeight, GalacticText::Label* pOut)
{
    unsigned int uX = 0;
    unsigned int uY = 0;
    if (!Place(uWidth, uHeight, &uX, &uY))
    {
        LOG(LogEaw, Warning, "galactic text: the text atlas is full, a %ux%u label is not drawn", uWidth, uHeight);
        return false;
    }
    Blit(pucRgba, uWidth, uHeight, uX, uY);
    pOut->uX = uX;
    pOut->uY = uY;
    pOut->uWidth = uWidth;
    pOut->uHeight = uHeight;
    return true;
}

unsigned char Clamp8(double d)
{
    return (unsigned char)(!(d > 0.0) ? 0 : d >= 255.0 ? 255 : (int)nearbyint(d));
}

void OutlineAlpha(const unsigned char* pucData, unsigned int w, unsigned int h, unsigned char* pucRgba,
                  unsigned int uOutWidth)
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

void ShadowAlpha(const unsigned char* pucMask, unsigned int w, unsigned int h, unsigned char* pucRgba,
                 unsigned int uOutWidth)
{
    for (unsigned int y = 0; y < h; ++y)
    {
        for (unsigned int x = 0; x < w; ++x)
        {
            const unsigned char m = pucMask[(size_t)y * w + x];
            if (m)
            {
                pucRgba[((size_t)y * uOutWidth + x) * 4 + 3] = (unsigned char)(m / 2);
            }
        }
    }
}

int ShineLevel(const unsigned char* pucMask, unsigned int w, unsigned int h, unsigned int x, unsigned int y, int n)
{
    unsigned int uMin = 255;
    if ((int)y < (int)h - n)
    {
        for (int i = 1; i <= n; ++i)
        {
            const unsigned int uBelow = pucMask[((size_t)y + i) * w + x];
            uMin = uBelow < uMin ? uBelow : uMin;
        }
    }
    return (int)(float)((255.0 - (double)uMin) * 0.2509804);
}

bool PlaceWithShine(const unsigned char* pucRgba, const unsigned char* pucShine, unsigned int uWidth,
                    unsigned int uHeight, GalacticText::Label* pBase, GalacticText::Label* pShine)
{
    if (!PlaceAndBlit(pucRgba, uWidth, uHeight, pBase))
    {
        return false;
    }
    if (pucShine && !PlaceAndBlit(pucShine, uWidth, uHeight, pShine))
    {
        LOG(LogEaw, Warning, "galactic text: shine refused, atlas full; the %ux%u label is drawn without it", uWidth,
            uHeight);
    }
    return true;
}

}

unsigned int GalacticText::TextHeight(unsigned int uScreenWidth, unsigned int uScreenHeight)
{
    const unsigned int uByWidth = (unsigned int)(((unsigned long long)uScreenWidth * 768) / 1024);
    return uScreenHeight < uByWidth ? uScreenHeight : uByWidth;
}

unsigned int GalacticText::FontPixels(unsigned int uScreenWidth, unsigned int uScreenHeight, float fPoint)
{
    return FontPixelsAt(TextHeight(uScreenWidth, uScreenHeight), fPoint);
}

unsigned int GalacticText::FontPixelsAt(unsigned int uTextHeight, float fPoint)
{
    const float fDpi = (float)((float)uTextHeight * 96.0f) * 0.0016666667f;
    const double dPixels = floor((double)(int)fDpi * fPoint / 72.0);
    return dPixels >= (double)kMaxFontPixels ? kMaxFontPixels : dPixels >= 1.0 ? (unsigned int)dPixels : 1;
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

unsigned int GalacticText::Width(const wchar_t* pcText, unsigned int uLength, const char* pcFace, unsigned int uPixels)
{
    if (!spLibrary || !pcText || !pcFace)
    {
        return 0;
    }
    FT_Face const pFace = Face(pcFace);
    Metrics kMetrics;
    if (!pFace || !Measure(pFace, uPixels, 1.0, &kMetrics))
    {
        return 0;
    }
    unsigned int uTotal = 0;
    for (unsigned int i = 0; i < uLength; ++i)
    {
        uTotal += Advance(pFace, kMetrics, pcText[i]);
    }
    return uTotal;
}

bool GalacticText::Add(const wchar_t* pcText, unsigned int uLength, const char* pcFace, unsigned int uPixels,
                       bool bOutline, const float afInk[3], Label* pOut, bool bEmboss,
                       unsigned int uScreenHeight)
{
    memset(pOut, 0, sizeof(*pOut));
    if (!spLibrary || !spPixels || !pcText || !pcFace || uLength > kMaxText)
    {
        return false;
    }
    FT_Face const pFace = Face(pcFace);
    Metrics kMetrics;
    if (!pFace || !Measure(pFace, uPixels, 1.0, &kMetrics))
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
    const bool bShine = bEmboss && !bOutline;
    const unsigned int d = bOutline ? 1 : 0;
    const unsigned int dy = bOutline || bEmboss ? 1 : 0;
    const unsigned int uOutWidth = w + (bOutline ? 2 : bShine ? 1 : 0);
    const unsigned int uOutHeight = h + (bOutline ? 2 : bShine ? 1 : 0);
    const size_t uBytes = (size_t)uOutWidth * uOutHeight * 4;
    unsigned char* const pucRgba = new unsigned char[uBytes];
    unsigned char* const pucShine = bShine ? new unsigned char[uBytes] : 0;
    memset(pucRgba, 0, uBytes);
    if (pucShine)
    {
        memset(pucShine, 0, uBytes);
    }
    const int n = (int)((double)(float)((double)uScreenHeight / 600.0) + 0.5);
    if (bOutline)
    {
        OutlineAlpha(pucData, w, h, pucRgba, uOutWidth);
    }
    else if (bShine)
    {
        ShadowAlpha(pucData, w, h, pucRgba, uOutWidth);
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
            const size_t uAt = (((size_t)y + dy) * uOutWidth + x + d) * 4;
            unsigned char* const p = &pucRgba[uAt];
            for (int c = 0; c < 3; ++c)
            {
                p[c] = Byte(m * (afInk[c] * 255.0f) / 255.0f);
            }
            p[3] = m;
            if (pucShine)
            {
                const unsigned char q = (unsigned char)ShineLevel(pucData, w, h, x, y, n);
                pucShine[uAt] = pucShine[uAt + 1] = pucShine[uAt + 2] = q;
                pucShine[uAt + 3] = q;
            }
        }
    }
    delete[] pucData;
    Label kShine;
    memset(&kShine, 0, sizeof(kShine));
    const bool bPlaced = PlaceWithShine(pucRgba, pucShine, uOutWidth, uOutHeight, pOut, &kShine);
    pOut->uShineX = kShine.uX;
    pOut->uShineY = kShine.uY;
    pOut->bShine = kShine.uWidth != 0;
    delete[] pucRgba;
    delete[] pucShine;
    return bPlaced;
}

unsigned int GalacticText::InkCell(const char* pcFace, unsigned int uPixels, double dStretch)
{
    FT_Face const pFace = spLibrary && pcFace ? Face(pcFace) : 0;
    Metrics kMetrics;
    return pFace && Measure(pFace, uPixels, dStretch, &kMetrics) ? kMetrics.uCell : 0;
}

unsigned int GalacticText::InkWidth(const wchar_t* pcText, unsigned int uLength, const char* pcFace,
                                    unsigned int uPixels, double dStretch, unsigned int uPadding)
{
    FT_Face const pFace = spLibrary && pcText && pcFace ? Face(pcFace) : 0;
    Metrics kMetrics;
    if (!pFace || !Measure(pFace, uPixels, dStretch, &kMetrics))
    {
        return 0;
    }
    unsigned int uTotal = 0;
    for (unsigned int i = 0; i < uLength; ++i)
    {
        uTotal += Advance(pFace, kMetrics, pcText[i]) + uPadding;
    }
    return uTotal;
}

bool GalacticText::AddInk(const wchar_t* pcText, unsigned int uLength, const char* pcFace, unsigned int uPixels,
                          const Ink& kInk, Label* pBase, Label* pShine)
{
    memset(pBase, 0, sizeof(*pBase));
    memset(pShine, 0, sizeof(*pShine));
    if (!spLibrary || !spPixels || !pcText || !pcFace || uLength > kMaxText)
    {
        return false;
    }
    FT_Face const pFace = Face(pcFace);
    Metrics kMetrics;
    if (!pFace || !Measure(pFace, uPixels, kInk.dStretch, &kMetrics))
    {
        return false;
    }
    unsigned int auAdvance[kMaxText];
    unsigned int uTotal = 0;
    for (unsigned int i = 0; i < uLength; ++i)
    {
        auAdvance[i] = Advance(pFace, kMetrics, pcText[i]);
        uTotal += auAdvance[i] + kInk.uPadding;
    }
    const unsigned int w = ((uTotal + 1) / 2) * 2 > 2 ? ((uTotal + 1) / 2) * 2 : 2;
    const unsigned int h = kMetrics.uCell;
    const bool bOutline = kInk.bOutline;
    const bool bEmboss = kInk.bEmboss && !bOutline;
    const unsigned int dx = bOutline ? 1 : 0;
    const unsigned int dy = bOutline || kInk.bEmboss ? 1 : 0;
    const unsigned int uWidth = w + (bOutline ? 2 : bEmboss ? 1 : 0);
    const unsigned int uHeight = h + (bOutline ? 2 : bEmboss ? 1 : 0);
    if (uWidth > kAtlasSize || uHeight > kAtlasSize)
    {
        return false;
    }
    unsigned char* const pucMask = new unsigned char[(size_t)w * h];
    memset(pucMask, 0, (size_t)w * h);
    unsigned int uCursor = 0;
    for (unsigned int i = 0; i < uLength; ++i)
    {
        DrawGlyph(pFace, kMetrics, pcText[i], uCursor, auAdvance[i], pucMask, w);
        uCursor += auAdvance[i] + kInk.uPadding;
    }
    const size_t uBytes = (size_t)uWidth * uHeight * 4;
    unsigned char* const pucRgba = new unsigned char[uBytes];
    unsigned char* const pucShine = bEmboss ? new unsigned char[uBytes] : 0;
    memset(pucRgba, 0, uBytes);
    if (pucShine)
    {
        memset(pucShine, 0, uBytes);
    }
    double adTop[4];
    double adBottom[4];
    for (int c = 0; c < 4; ++c)
    {
        adTop[c] = kInk.afTop[c];
        adBottom[c] = kInk.afBottom[c];
    }
    const int n = (int)((double)(float)((double)kInk.uScreenHeight / 600.0) + 0.5);
    if (bOutline)
    {
        OutlineAlpha(pucMask, w, h, pucRgba, uWidth);
    }
    else if (bEmboss)
    {
        ShadowAlpha(pucMask, w, h, pucRgba, uWidth);
    }
    for (unsigned int y = 0; y < h; ++y)
    {
        for (unsigned int x = 0; x < w; ++x)
        {
            const unsigned char m = pucMask[(size_t)y * w + x];
            if (!m)
            {
                continue;
            }
            const size_t uAt = (((size_t)y + dy) * uWidth + x + dx) * 4;
            const double t = ((double)(y + dy) + 0.5) / uHeight;
            const double dAlpha = (adTop[3] + (adBottom[3] - adTop[3]) * t) / 255.0;
            for (int c = 0; c < 3; ++c)
            {
                pucRgba[uAt + c] = Clamp8(m * (adTop[c] + (adBottom[c] - adTop[c]) * t) / 255.0);
            }
            pucRgba[uAt + 3] = m;
            if (pucShine)
            {
                const int q = ShineLevel(pucMask, w, h, x, y, n);
                const unsigned char ucShine = Clamp8(q * dAlpha);
                pucShine[uAt] = pucShine[uAt + 1] = pucShine[uAt + 2] = Clamp8(ucShine * kInk.fShineBright);
                pucShine[uAt + 3] = ucShine;
            }
        }
    }
    delete[] pucMask;
    for (unsigned int y = 0; y < uHeight; ++y)
    {
        const double dAlpha = (adTop[3] + (adBottom[3] - adTop[3]) * ((double)y + 0.5) / uHeight) / 255.0;
        for (unsigned int x = 0; x < uWidth; ++x)
        {
            unsigned char& rucA = pucRgba[((size_t)y * uWidth + x) * 4 + 3];
            rucA = Clamp8(rucA * dAlpha);
        }
    }
    const bool bPlaced = PlaceWithShine(pucRgba, pucShine, uWidth, uHeight, pBase, pShine);
    delete[] pucRgba;
    delete[] pucShine;
    return bPlaced;
}

RedTexture* GalacticText::End()
{
    RedTexture* pAtlas = 0;
    if (spPixels)
    {
        pAtlas = new RedTexture(kAtlasSize, kAtlasSize, RED_FMT_A8R8G8B8, 1, 0, RED_POOL_MANAGED, 0);
        RedGpuLockedRect kRect;
        if (pAtlas->m_pTexture &&
            SUCCEEDED(RedGetBackend().LockRect((RedGpuTexture*)pAtlas->m_pTexture, 0, &kRect, 0)) && kRect.pBits &&
            (unsigned int)kRect.Pitch >= kAtlasSize * 4)
        {
            for (unsigned int y = 0; y < kAtlasSize; ++y)
            {
                memcpy((unsigned char*)kRect.pBits + (size_t)y * kRect.Pitch, spPixels + (size_t)y * kAtlasSize,
                       kAtlasSize * 4);
            }
            RedGetBackend().UnlockRect((RedGpuTexture*)pAtlas->m_pTexture, 0);
        }
        else
        {
            LOG(LogEaw, Error, "galactic text: the text atlas was not created");
            delete pAtlas;
            pAtlas = 0;
        }
    }
    Close();
    return pAtlas;
}

void GalacticText::Release()
{
    Close();
}

FT_MemoryRec_* GalacticText::FreeTypeMemory()
{
    return &skMemory;
}
