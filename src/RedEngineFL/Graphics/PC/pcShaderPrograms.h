#pragma once

namespace pcShaderPrograms
{

enum KindT
{
    KIND_VERTEX,
    KIND_PIXEL
};

enum
{
    HASH_BYTES = 32
};

struct ProgramT
{
    unsigned char aucHash[HASH_BYTES];
    const char* pcName;
    KindT eKind;
    const unsigned char* pBytes;
    unsigned int uiSize;
    const char* pcTypes;
    const unsigned char* pBytes5;
    unsigned int uiSize5;
    const unsigned char* pBytes5i;
    unsigned int uiSize5i;
    const unsigned char* pBytes5t;
    unsigned int uiSize5t;
};

const ProgramT* Find(const unsigned char* pSha256);

unsigned int FindVariants(const unsigned char* pSha256, const ProgramT** apOut, unsigned int uiMax);

const ProgramT* FindNamed(const char* pcName);

const ProgramT* FindBySm3(const void* pBytes);

unsigned int Count();

const ProgramT* Row(unsigned int uiRow);

}
