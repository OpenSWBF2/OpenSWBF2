#include "pcShaderPrograms.h"

#include <string.h>

namespace pcShaderPrograms
{

namespace
{

typedef unsigned char BYTE;

#include "ShaderProgramArrays.inc"

const ProgramT sPrograms[] =
{
#include "ShaderProgramRows.inc"
    { { 0 }, 0, KIND_VERTEX, 0, 0, 0, 0, 0, 0, 0, 0, 0 }
};

const unsigned int NUM_PROGRAMS = sizeof(sPrograms) / sizeof(sPrograms[0]) - 1;

}

const ProgramT* Find(const unsigned char* pSha256)
{
    for (unsigned int i = 0; i < NUM_PROGRAMS; ++i)
    {
        if (sPrograms[i].pcName == 0 && memcmp(sPrograms[i].aucHash, pSha256, HASH_BYTES) == 0)
        {
            return &sPrograms[i];
        }
    }
    return 0;
}

unsigned int FindVariants(const unsigned char* pSha256, const ProgramT** apOut, unsigned int uiMax)
{
    unsigned int uiCount = 0;
    for (unsigned int i = 0; i < NUM_PROGRAMS && uiCount < uiMax; ++i)
    {
        if (sPrograms[i].pcName == 0 && memcmp(sPrograms[i].aucHash, pSha256, HASH_BYTES) == 0)
        {
            apOut[uiCount++] = &sPrograms[i];
        }
    }
    return uiCount;
}

const ProgramT* FindNamed(const char* pcName)
{
    for (unsigned int i = 0; i < NUM_PROGRAMS; ++i)
    {
        if (sPrograms[i].pcName != 0 && strcmp(sPrograms[i].pcName, pcName) == 0)
        {
            return &sPrograms[i];
        }
    }
    return 0;
}

const ProgramT* FindBySm3(const void* pBytes)
{
    if (pBytes == 0)
    {
        return 0;
    }
    for (unsigned int i = 0; i < NUM_PROGRAMS; ++i)
    {
        if (sPrograms[i].pBytes == pBytes)
        {
            return &sPrograms[i];
        }
    }
    return 0;
}

unsigned int Count()
{
    return NUM_PROGRAMS;
}

const ProgramT* Row(unsigned int uiRow)
{
    if (uiRow >= NUM_PROGRAMS)
    {
        return 0;
    }
    return &sPrograms[uiRow];
}

}
