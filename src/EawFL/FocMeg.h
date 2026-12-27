#pragma once

#include <stddef.h>

struct FocMegEntry
{
    const char* pcKey;
    unsigned int uOffset;
    unsigned int uSize;
};

class FocMeg
{
public:
    FocMeg();
    ~FocMeg();

    bool Open(const char* pcPath);
    void Close();

    const FocMegEntry* Find(const char* pcKey) const;
    bool ReadRange(const FocMegEntry& kEntry, void* pDst) const;

    unsigned int Count() const
    {
        return muCount;
    }
    const FocMegEntry& Entry(unsigned int uIndex) const
    {
        return mpEntries[uIndex];
    }
    const char* Path() const
    {
        return mpcPath;
    }

private:
    FocMeg(const FocMeg&);
    FocMeg& operator=(const FocMeg&);

    void* mhFile;
    char* mpcPath;
    char* mpcPool;
    FocMegEntry* mpEntries;
    unsigned int muCount;
};
