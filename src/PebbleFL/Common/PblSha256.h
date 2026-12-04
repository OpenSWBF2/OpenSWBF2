#pragma once

#include <stddef.h>

enum
{
    PBL_SHA256_BYTES = 32
};

void PblSha256(const void* pData, size_t uiSize, unsigned char* pucHash);
