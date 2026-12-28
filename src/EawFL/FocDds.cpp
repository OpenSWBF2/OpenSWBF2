#include "EawFL/FocDds.h"

#include "EawFL/EawCore.h"
#include "EawFL/FocVfs.h"

#include <stdio.h>
#include <string.h>

namespace
{
typedef unsigned __int64 u64;

const unsigned int kMagicDds = 0x20534444;
const unsigned int kFourCcDx10 = 0x30315844;
const unsigned int kFourCcDxt2 = 0x32545844;
const unsigned int kFourCcDxt4 = 0x34545844;
const unsigned int kHeaderBytes = 128;
const int kMaxEdge = 16384;
const u64 kMaxPixels = 8192ull * 8192ull;

unsigned int U16(const unsigned char* p)
{
    return p[0] | (p[1] << 8);
}

unsigned int U32(const unsigned char* p)
{
    return p[0] | (p[1] << 8) | (p[2] << 16) | ((unsigned int)p[3] << 24);
}

int I32(const unsigned char* p)
{
    return (int)U32(p);
}

unsigned int Shift(unsigned int uMask)
{
    unsigned int s = 0;
    if (!uMask)
    {
        return 0;
    }
    while (!((uMask >> s) & 1))
    {
        ++s;
    }
    return s;
}

double Scale(unsigned int uMask)
{
    const unsigned int v = uMask >> Shift(uMask);
    return v ? 255.0 / v : 0.0;
}

unsigned char Channel(unsigned int v, unsigned int uMask, unsigned int uShift, double fScale)
{
    return (unsigned char)(unsigned int)(((v & uMask) >> uShift) * fScale);
}

unsigned int FullChain(unsigned int uWidth, unsigned int uHeight)
{
    unsigned int uLevels = 1;
    unsigned int uEdge = uWidth > uHeight ? uWidth : uHeight;
    while (uEdge > 1)
    {
        uEdge >>= 1;
        ++uLevels;
    }
    return uLevels;
}

unsigned int Half(unsigned int uEdge)
{
    return uEdge > 1 ? uEdge >> 1 : 1;
}

void ClearImage(FocDds::Image* pImage)
{
    memset(pImage, 0, sizeof(*pImage));
}

bool Refuse(const char* pcName, const char* pcWhy)
{
    EawLog("texture %s: refused, %s", pcName, pcWhy);
    return false;
}

bool DecodeDds(const unsigned char* b, size_t uSize, const char* pcName, FocDds::Image* pImage, void** ppOut)
{
    if (uSize < kHeaderBytes)
    {
        return Refuse(pcName, "short DDS header");
    }
    const int iHeight = I32(b + 12);
    const int iWidth = I32(b + 16);
    if (iWidth <= 0 || iHeight <= 0 || iWidth > kMaxEdge || iHeight > kMaxEdge)
    {
        return Refuse(pcName, "DDS dimensions out of range");
    }
    const unsigned int uWidth = (unsigned int)iWidth;
    const unsigned int uHeight = (unsigned int)iHeight;
    const int iMips = (U32(b + 8) & 0x20000) ? I32(b + 28) : 1;
    unsigned int uLevels = iMips > 1 ? (unsigned int)iMips : 1;
    pImage->uDeclaredLevels = uLevels;
    const unsigned int uFull = FullChain(uWidth, uHeight);
    if (uLevels > uFull)
    {
        uLevels = uFull;
    }
    const unsigned int uPfFlags = U32(b + 80);
    const unsigned int uFourCc = U32(b + 84);
    const unsigned int uBits = U32(b + 88);
    const unsigned int uRMask = U32(b + 92);
    const unsigned int uGMask = U32(b + 96);
    const unsigned int uBMask = U32(b + 100);
    const unsigned int uAMask = U32(b + 104);
    const unsigned int uCaps2 = U32(b + 112);
    if (uCaps2 & 0x200000)
    {
        return Refuse(pcName, "volume DDS");
    }
    const bool bCube = (uCaps2 & 0x200) != 0;
    if (bCube && ((uCaps2 & 0xFC00) != 0xFC00 || uWidth != uHeight))
    {
        return Refuse(pcName, "partial or non-square cube DDS");
    }
    const unsigned int uFaces = bCube ? 6 : 1;
    pImage->uWidth = uWidth;
    pImage->uHeight = uHeight;
    pImage->uLevels = uLevels;
    pImage->uFaces = uFaces;

    if (uPfFlags & 0x4)
    {
        unsigned int uBlock = 0;
        if (uFourCc == FocDds::kFormatDxt1)
        {
            uBlock = 8;
            pImage->eSource = FocDds::SourceDxt1;
        }
        else if (uFourCc == FocDds::kFormatDxt3)
        {
            uBlock = 16;
            pImage->eSource = FocDds::SourceDxt3;
        }
        else if (uFourCc == FocDds::kFormatDxt5)
        {
            uBlock = 16;
            pImage->eSource = FocDds::SourceDxt5;
        }
        else if (uFourCc == kFourCcDxt2 || uFourCc == kFourCcDxt4)
        {
            return Refuse(pcName, "premultiplied DXT2/DXT4");
        }
        else if (uFourCc == kFourCcDx10)
        {
            return Refuse(pcName, "DX10 header");
        }
        else
        {
            char acWhy[48];
            _snprintf(acWhy, sizeof(acWhy), "fourCC 0x%08x", uFourCc);
            acWhy[sizeof(acWhy) - 1] = 0;
            return Refuse(pcName, acWhy);
        }
        u64 uChain = 0;
        unsigned int w = uWidth;
        unsigned int h = uHeight;
        for (unsigned int i = 0; i < uLevels; ++i)
        {
            uChain += (u64)((w + 3) >> 2) * ((h + 3) >> 2) * uBlock;
            w = Half(w);
            h = Half(h);
        }
        if (kHeaderBytes + uChain * uFaces > uSize)
        {
            return Refuse(pcName, "short DDS mip chain");
        }
        size_t uAt = kHeaderBytes;
        for (unsigned int f = 0; f < uFaces; ++f)
        {
            w = uWidth;
            h = uHeight;
            for (unsigned int i = 0; i < uLevels; ++i)
            {
                FocDds::Level& kLevel = pImage->akLevels[f * uLevels + i];
                kLevel.uPitch = ((w + 3) >> 2) * uBlock;
                kLevel.uSize = (size_t)kLevel.uPitch * ((h + 3) >> 2);
                kLevel.pData = b + uAt;
                kLevel.uWidth = w;
                kLevel.uHeight = h;
                uAt += kLevel.uSize;
                w = Half(w);
                h = Half(h);
            }
        }
        pImage->uFormat = uFourCc;
        pImage->bAlpha = uFourCc != FocDds::kFormatDxt1;
        *ppOut = 0;
        return true;
    }

    const unsigned int uBpp = uBits >> 3;
    if (uBpp < 1 || uBpp > 4)
    {
        return Refuse(pcName, "DDS bit count");
    }
    if ((u64)uWidth * uHeight > kMaxPixels)
    {
        return Refuse(pcName, "DDS larger than 8192x8192 pixels");
    }
    u64 uPixels = 0;
    unsigned int w = uWidth;
    unsigned int h = uHeight;
    for (unsigned int i = 0; i < uLevels; ++i)
    {
        uPixels += (u64)w * h;
        w = Half(w);
        h = Half(h);
    }
    if (kHeaderBytes + uPixels * uBpp * uFaces > uSize)
    {
        return Refuse(pcName, "short DDS mip chain");
    }
    unsigned char* const pOut = (unsigned char*)EawAlloc((size_t)(uPixels * 4 * uFaces));
    if (!pOut)
    {
        return Refuse(pcName, "out of memory");
    }
    const unsigned int rs = Shift(uRMask), gs = Shift(uGMask), bs = Shift(uBMask), as = Shift(uAMask);
    const double rk = Scale(uRMask), gk = Scale(uGMask), bk = Scale(uBMask), ak = Scale(uAMask);
    const bool bLum = (uPfFlags & 0x20000) != 0 || (uGMask == 0 && uBMask == 0 && uRMask != 0);
    const bool bAlphaOnly = uRMask == 0 && uGMask == 0 && uBMask == 0 && uAMask != 0;
    size_t uSrc = kHeaderBytes;
    size_t uDst = 0;
    for (unsigned int f = 0; f < uFaces; ++f)
    {
        w = uWidth;
        h = uHeight;
        for (unsigned int i = 0; i < uLevels; ++i)
        {
            const size_t n = (size_t)w * h;
            FocDds::Level& kLevel = pImage->akLevels[f * uLevels + i];
            kLevel.pData = pOut + uDst;
            kLevel.uSize = n * 4;
            kLevel.uWidth = w;
            kLevel.uHeight = h;
            kLevel.uPitch = w * 4;
            for (size_t j = 0; j < n; ++j, uSrc += uBpp, uDst += 4)
            {
                unsigned int v = 0;
                for (unsigned int k = 0; k < uBpp; ++k)
                {
                    v |= (unsigned int)b[uSrc + k] << (8 * k);
                }
                unsigned char* const o = pOut + uDst;
                if (bAlphaOnly)
                {
                    o[0] = o[1] = o[2] = 255;
                }
                else
                {
                    const unsigned char r = Channel(v, uRMask, rs, rk);
                    o[2] = r;
                    o[1] = bLum ? r : Channel(v, uGMask, gs, gk);
                    o[0] = bLum ? r : Channel(v, uBMask, bs, bk);
                }
                o[3] = uAMask ? Channel(v, uAMask, as, ak) : 255;
            }
            w = Half(w);
            h = Half(h);
        }
    }
    pImage->uFormat = FocDds::kFormatA8R8G8B8;
    pImage->eSource = FocDds::SourceDdsRgb;
    pImage->bAlpha = uAMask != 0;
    *ppOut = pOut;
    return true;
}

unsigned char* OneLevel(FocDds::Image* pImage, unsigned int uWidth, unsigned int uHeight)
{
    const u64 uBytes = (u64)uWidth * uHeight * 4;
    if (uBytes > kMaxPixels * 4 || uBytes > (u64)(size_t)-1)
    {
        return 0;
    }
    unsigned char* const pOut = (unsigned char*)EawAlloc((size_t)uBytes);
    if (!pOut)
    {
        return 0;
    }
    pImage->uFormat = FocDds::kFormatA8R8G8B8;
    pImage->uWidth = uWidth;
    pImage->uHeight = uHeight;
    pImage->uLevels = 1;
    pImage->uFaces = 1;
    FocDds::Level& kLevel = pImage->akLevels[0];
    kLevel.pData = pOut;
    kLevel.uSize = (size_t)uBytes;
    kLevel.uWidth = uWidth;
    kLevel.uHeight = uHeight;
    kLevel.uPitch = uWidth * 4;
    return pOut;
}

bool DecodeBmp(const unsigned char* b, size_t uSize, const char* pcName, FocDds::Image* pImage, void** ppOut)
{
    if (uSize < 54)
    {
        return Refuse(pcName, "short BMP header");
    }
    const unsigned int uAt = U32(b + 10);
    const int iWidth = I32(b + 18);
    const int iHeight = I32(b + 22);
    const unsigned int uBpp = U16(b + 28);
    const unsigned int uCompression = U32(b + 30);
    if ((uCompression != 0 && uCompression != 3) || (uBpp != 32 && uBpp != 24))
    {
        return Refuse(pcName, "unsupported bitmap");
    }
    if (iWidth <= 0 || iHeight == 0 || iHeight == (int)0x80000000)
    {
        return Refuse(pcName, "BMP dimensions out of range");
    }
    const unsigned int w = (unsigned int)iWidth;
    const unsigned int h = (unsigned int)(iHeight < 0 ? -iHeight : iHeight);
    if ((u64)w * h > kMaxPixels)
    {
        return Refuse(pcName, "BMP larger than 8192x8192 pixels");
    }
    const unsigned int px = uBpp >> 3;
    const u64 uRow = ((u64)w * px + 3) & ~3ull;
    if ((u64)uAt + (h - 1) * uRow + (u64)w * px > uSize)
    {
        return Refuse(pcName, "short BMP pixels");
    }
    unsigned char* const pOut = OneLevel(pImage, w, h);
    if (!pOut)
    {
        return Refuse(pcName, "out of memory");
    }
    for (unsigned int y = 0; y < h; ++y)
    {
        const unsigned char* p = b + uAt + y * uRow;
        unsigned char* o = pOut + (size_t)(iHeight > 0 ? h - 1 - y : y) * w * 4;
        for (unsigned int x = 0; x < w; ++x, p += px, o += 4)
        {
            o[0] = p[0];
            o[1] = p[1];
            o[2] = p[2];
            o[3] = px == 4 ? p[3] : 255;
        }
    }
    pImage->eSource = FocDds::SourceBmp;
    pImage->bAlpha = px == 4;
    *ppOut = pOut;
    return true;
}

bool DecodeTga(const unsigned char* b, size_t uSize, const char* pcName, FocDds::Image* pImage, void** ppOut)
{
    if (uSize < 18)
    {
        return Refuse(pcName, "short TGA header");
    }
    const unsigned int uIdLen = b[0];
    const unsigned int uType = b[2];
    const unsigned int w = U16(b + 12);
    const unsigned int h = U16(b + 14);
    const unsigned int uBpp = b[16];
    const bool bTopDown = (b[17] & 0x20) != 0;
    if ((uType != 2 && uType != 10) || (uBpp != 32 && uBpp != 24))
    {
        return Refuse(pcName, "unsupported TGA");
    }
    if (w == 0 || h == 0)
    {
        return Refuse(pcName, "TGA dimensions out of range");
    }
    if ((u64)w * h > kMaxPixels)
    {
        return Refuse(pcName, "TGA larger than 8192x8192 pixels");
    }
    const unsigned int px = uBpp >> 3;
    const size_t uTotal = (size_t)w * h;
    size_t p = 18 + uIdLen;
    if (uType == 2 && (u64)p + (u64)uTotal * px > uSize)
    {
        return Refuse(pcName, "short TGA pixels");
    }
    unsigned char* const pOut = OneLevel(pImage, w, h);
    if (!pOut)
    {
        return Refuse(pcName, "out of memory");
    }
    size_t i = 0;
    while (i < uTotal)
    {
        size_t n = 1;
        bool bRun = false;
        if (uType == 10)
        {
            if (p >= uSize)
            {
                break;
            }
            const unsigned int uHead = b[p++];
            n = (uHead & 127) + 1;
            bRun = (uHead & 128) != 0;
            if (n > uTotal - i)
            {
                n = uTotal - i;
            }
            if ((u64)p + (bRun ? px : (u64)n * px) > uSize)
            {
                break;
            }
        }
        for (size_t k = 0; k < n; ++k, ++i)
        {
            const unsigned char* const q = b + p;
            const size_t uRow = bTopDown ? i / w : h - 1 - i / w;
            unsigned char* const o = pOut + (uRow * w + i % w) * 4;
            o[0] = q[0];
            o[1] = q[1];
            o[2] = q[2];
            o[3] = px == 4 ? q[3] : 255;
            if (!bRun)
            {
                p += px;
            }
        }
        if (bRun)
        {
            p += px;
        }
    }
    if (i < uTotal)
    {
        EawFree(pOut);
        return Refuse(pcName, "short TGA RLE data");
    }
    pImage->eSource = FocDds::SourceTga;
    pImage->bAlpha = px == 4;
    *ppOut = pOut;
    return true;
}

bool EndsWithTga(const char* pcName)
{
    const size_t uLen = strlen(pcName);
    return uLen >= 4 && _stricmp(pcName + uLen - 4, ".TGA") == 0;
}
}

bool FocDds::Resolve(const char* pcName, char* acKey, size_t uSize)
{
    if (!pcName || strlen(pcName) + 1 > uSize)
    {
        return false;
    }
    strcpy(acKey, pcName);
    if (FocVfs::Exists(acKey))
    {
        return true;
    }
    if (EndsWithTga(acKey))
    {
        memcpy(acKey + strlen(acKey) - 4, ".DDS", 4);
        if (FocVfs::Exists(acKey))
        {
            return true;
        }
    }
    acKey[0] = 0;
    return false;
}

bool FocDds::Load(const char* pcName, Image* pImage, char* acKey, size_t uKeySize)
{
    ClearImage(pImage);
    char acLocal[260];
    char* const acUse = acKey ? acKey : acLocal;
    const size_t uUse = acKey ? uKeySize : sizeof(acLocal);
    if (!Resolve(pcName, acUse, uUse))
    {
        EawLog("texture %s: not found", pcName ? pcName : "");
        return false;
    }
    size_t uSize = 0;
    void* const pFile = FocVfs::Read(acUse, &uSize);
    if (!pFile)
    {
        return false;
    }
    return Decode(pFile, uSize, acUse, pImage);
}

bool FocDds::Decode(void* pFile, size_t uSize, const char* pcName, Image* pImage)
{
    ClearImage(pImage);
    const unsigned char* const b = (const unsigned char*)pFile;
    void* pOut = 0;
    bool bOk = false;
    if (uSize >= 4 && U32(b) == kMagicDds)
    {
        bOk = DecodeDds(b, uSize, pcName, pImage, &pOut);
    }
    else if (uSize >= 2 && b[0] == 'B' && b[1] == 'M')
    {
        bOk = DecodeBmp(b, uSize, pcName, pImage, &pOut);
    }
    else
    {
        bOk = DecodeTga(b, uSize, pcName, pImage, &pOut);
    }
    if (!bOk)
    {
        EawFree(pFile);
        ClearImage(pImage);
        return false;
    }
    if (pOut)
    {
        EawFree(pFile);
        pImage->pBuffer = pOut;
    }
    else
    {
        pImage->pBuffer = pFile;
    }
    return true;
}

const FocDds::Level& FocDds::At(const Image& kImage, unsigned int uFace, unsigned int uLevel)
{
    const unsigned int uFaceUse = uFace < kImage.uFaces ? uFace : 0;
    const unsigned int uLevelUse = uLevel < kImage.uLevels ? uLevel : 0;
    return kImage.akLevels[uFaceUse * kImage.uLevels + uLevelUse];
}

unsigned int FocDds::Alpha(const Image& kImage, unsigned int uX, unsigned int uY)
{
    if (!kImage.uLevels)
    {
        return 0;
    }
    const Level& k = At(kImage, 0, 0);
    if (!k.pData || uX >= k.uWidth || uY >= k.uHeight)
    {
        return 0;
    }
    if (kImage.uFormat == kFormatA8R8G8B8)
    {
        const size_t uAt = (size_t)uY * k.uPitch + (size_t)uX * 4 + 3;
        return uAt < k.uSize ? k.pData[uAt] : 0;
    }
    const unsigned int uBlock = kImage.uFormat == kFormatDxt1 ? 8 : 16;
    const size_t uAt = (size_t)(uY >> 2) * k.uPitch + (size_t)(uX >> 2) * uBlock;
    if (uAt + uBlock > k.uSize)
    {
        return 0;
    }
    const unsigned char* const b = k.pData + uAt;
    const unsigned int uTexel = (uY & 3) * 4 + (uX & 3);
    if (kImage.uFormat == kFormatDxt1)
    {
        const unsigned int c0 = b[0] | (b[1] << 8);
        const unsigned int c1 = b[2] | (b[3] << 8);
        const unsigned int uIndex = (b[4 + (uTexel >> 2)] >> ((uTexel & 3) * 2)) & 3;
        return c0 <= c1 && uIndex == 3 ? 0 : 255;
    }
    if (kImage.uFormat == kFormatDxt3)
    {
        return ((b[uTexel >> 1] >> ((uTexel & 1) * 4)) & 15) * 17;
    }
    if (kImage.uFormat == kFormatDxt5)
    {
        const unsigned int a0 = b[0];
        const unsigned int a1 = b[1];
        const unsigned int uBit = uTexel * 3;
        unsigned long long uBits = 0;
        for (int i = 5; i >= 0; --i)
        {
            uBits = (uBits << 8) | b[2 + i];
        }
        const unsigned int uIndex = (unsigned int)(uBits >> uBit) & 7;
        if (uIndex == 0)
        {
            return a0;
        }
        if (uIndex == 1)
        {
            return a1;
        }
        if (a0 > a1)
        {
            return ((8 - uIndex) * a0 + (uIndex - 1) * a1) / 7;
        }
        return uIndex == 6 ? 0 : uIndex == 7 ? 255 : ((6 - uIndex) * a0 + (uIndex - 1) * a1) / 5;
    }
    return 255;
}

void FocDds::Free(Image* pImage)
{
    if (pImage)
    {
        EawFree(pImage->pBuffer);
        ClearImage(pImage);
    }
}
