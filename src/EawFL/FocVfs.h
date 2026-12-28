#pragma once

#include <stddef.h>

namespace FocVfs
{
struct RootCounts
{
    unsigned int uArchives;
    unsigned int uSkipped;
    unsigned int uRefused;
    unsigned int uKeys;
    unsigned int uLoose;
};

typedef void (*Visitor)(const char* pcKey, size_t uSize, void* pUser);

bool Mount(const char* pcRoot);
bool MountUnder(const char* pcInstall, const char* pcName);
void Unmount();
unsigned int RootCount();
const RootCounts* Counts(unsigned int uRoot);

bool ValidKey(const char* pcKey);
bool Exists(const char* pcKey);
size_t Size(const char* pcKey);
void* Read(const char* pcKey, size_t* puSize);
void Free(void* p);
bool Where(const char* pcKey, char* acOut, size_t uSize);
void ForEach(const char* pcPrefix, const char* pcExt, Visitor pfnVisit, void* pUser);

const char* RootPath(unsigned int uRoot);
void* ReadInRoot(unsigned int uRoot, const char* pcKey, size_t* puSize);
void ForEachInRoot(unsigned int uRoot, const char* pcPrefix, const char* pcExt, Visitor pfnVisit, void* pUser);
}
