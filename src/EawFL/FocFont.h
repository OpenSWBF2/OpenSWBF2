#pragma once

#include <stddef.h>

namespace FocFont
{
struct Face
{
    char acName[64];
    unsigned char* pData;
    size_t uSize;
    size_t uExeOffset;
    bool bFromVfs;
};

bool Load(const char* pcInstall);
void Unload();

const char* Exe();
unsigned int Count();
const Face& At(unsigned int uIndex);
const Face* Find(const char* pcName);
}
