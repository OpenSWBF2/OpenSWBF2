#pragma once

#include <stddef.h>

namespace FocDds
{
const unsigned int kFormatA8R8G8B8 = 21;
const unsigned int kFormatDxt1 = 0x31545844;
const unsigned int kFormatDxt3 = 0x33545844;
const unsigned int kFormatDxt5 = 0x35545844;

const unsigned int kMaxLevels = 16;
const unsigned int kMaxFaces = 6;

enum Source
{
    SourceDxt1,
    SourceDxt3,
    SourceDxt5,
    SourceDdsRgb,
    SourceTga,
    SourceBmp,
    SourceCount
};

struct Level
{
    const unsigned char* pData;
    size_t uSize;
    unsigned int uWidth;
    unsigned int uHeight;
    unsigned int uPitch;
};

struct Image
{
    unsigned int uFormat;
    unsigned int uWidth;
    unsigned int uHeight;
    unsigned int uLevels;
    unsigned int uDeclaredLevels;
    unsigned int uFaces;
    Source eSource;
    bool bAlpha;
    Level akLevels[kMaxFaces * kMaxLevels];
    void* pBuffer;
};

bool Resolve(const char* pcName, char* acKey, size_t uSize);
bool Load(const char* pcName, Image* pImage, char* acKey, size_t uKeySize);
bool Decode(void* pFile, size_t uSize, const char* pcName, Image* pImage);
const Level& At(const Image& kImage, unsigned int uFace, unsigned int uLevel);
unsigned int Alpha(const Image& kImage, unsigned int uX, unsigned int uY);
void Free(Image* pImage);
}
