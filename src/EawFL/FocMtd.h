#pragma once

#include <stddef.h>

namespace FocMtd
{
struct Entry
{
    char acName[65];
    unsigned int uX;
    unsigned int uY;
    unsigned int uWidth;
    unsigned int uHeight;
    bool bAlpha;
    unsigned int uIndex;
};

struct Atlas
{
    Entry* pEntries;
    unsigned int uCount;
    unsigned int uRecords;
    char acTexture[260];
};

bool Load(const char* pcKey, Atlas* pAtlas);
void Free(Atlas* pAtlas);
const Entry* Find(const Atlas& kAtlas, const char* pcName);
void Uv(const Entry& kEntry, unsigned int uTextureWidth, unsigned int uTextureHeight, float afUv[4]);
}
