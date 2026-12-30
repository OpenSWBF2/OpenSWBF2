#include "EawFL/FocDatabase.h"

#include "EawFL/EawCore.h"
#include "EawFL/FocNumbers.h"
#include "EawFL/FocVfs.h"
#include "EawFL/FocXml.h"

#include "pugixml.hpp"

#include <float.h>
#include <math.h>
#include <string.h>

namespace
{
const unsigned int kMaxDepth = 32;
const unsigned int kMaxChain = 64;
const unsigned int kMaxListed = 4096;
const unsigned int kMaxLoggedParents = 32;
const unsigned int kMaxIndex = 0x7FFFFFFFu;
const size_t kChunkBytes = 256 * 1024;
const size_t kKeySize = 260;

template <typename T>
struct Array
{
    T* p;
    unsigned int uCount;
    unsigned int uCap;

    bool Push(const T& kValue)
    {
        if (uCount == uCap)
        {
            const unsigned int uNewCap = uCap ? uCap * 2 : 64;
            if (uNewCap > kMaxIndex || (size_t)uNewCap > ((size_t)-1) / sizeof(T))
            {
                return false;
            }
            T* const pNew = (T*)EawAlloc((size_t)uNewCap * sizeof(T));
            if (!pNew)
            {
                return false;
            }
            if (uCount)
            {
                memcpy(pNew, p, (size_t)uCount * sizeof(T));
            }
            EawFree(p);
            p = pNew;
            uCap = uNewCap;
        }
        p[uCount++] = kValue;
        return true;
    }

    void Release()
    {
        EawFree(p);
        p = 0;
        uCount = 0;
        uCap = 0;
    }
};

struct Chunk
{
    Chunk* pNext;
    size_t uUsed;
    size_t uSize;
};

struct Slot
{
    unsigned int uHash;
    unsigned int uValue;
};

struct Table
{
    Slot* p;
    unsigned int uCap;
    unsigned int uCount;
};

struct NodeRec
{
    const char* pcText;
    const char* pcName;
    unsigned int uTag;
    unsigned int uChild;
    unsigned int uNext;
    unsigned int uLeaf;
};

struct FileRec
{
    const char* pcKey;
    FocDatabase::Node uRoot;
};

struct ObjRec
{
    FocDatabase::Node uNode;
    FocDatabase::Object uParent;
    unsigned int uCatalog;
};

struct CatalogRec
{
    Array<FocDatabase::Object> kOrder;
    Table kNames;
};

enum Rules
{
    kRuleWrapper = 1,
    kRuleNonLeafText = 2
};

const unsigned int kCatalogRules[FocDatabase::CatalogCount] = {
    kRuleWrapper,
    kRuleWrapper,
    kRuleWrapper,
    kRuleWrapper,
    kRuleWrapper,
    0,
    0,
    0,
    0,
    kRuleNonLeafText,
};

Chunk* spChunks;
Array<const char*> sStrings;
Table sTexts;
Array<const char*> sTagNames;
Table sTags;
Array<NodeRec> sNodes;
Array<FileRec> sFiles;
Table sFileKeys;
Array<ObjRec> sObjects;
CatalogRec sCatalogs[FocDatabase::CatalogCount];
Array<char> sScratch;
FocDatabase::Stats sStats;
unsigned int suFileTag = FocDatabase::kNone;
unsigned int suVariantTag = FocDatabase::kNone;
unsigned int sauBehaviorTags[3] = {FocDatabase::kNone, FocDatabase::kNone, FocDatabase::kNone};
unsigned int suLoggedParents;
bool sbFailed;

char Upper(char ch)
{
    return (ch >= 'a' && ch <= 'z') ? (char)(ch - 'a' + 'A') : ch;
}

unsigned int Hash(const char* p, size_t uLen, bool bNoCase)
{
    unsigned int uHash = 2166136261u;
    for (size_t i = 0; i < uLen; ++i)
    {
        uHash ^= (unsigned char)(bNoCase ? Upper(p[i]) : p[i]);
        uHash *= 16777619u;
    }
    return uHash;
}

bool SameText(const char* pcStored, const char* p, size_t uLen, bool bNoCase)
{
    for (size_t i = 0; i < uLen; ++i)
    {
        const char a = pcStored[i];
        if (!a)
        {
            return false;
        }
        if (bNoCase ? Upper(a) != Upper(p[i]) : a != p[i])
        {
            return false;
        }
    }
    return pcStored[uLen] == 0;
}

char* ArenaAlloc(size_t uBytes)
{
    if (!spChunks || spChunks->uSize - spChunks->uUsed < uBytes)
    {
        const size_t uSize = uBytes > kChunkBytes ? uBytes : kChunkBytes;
        if (uSize > ((size_t)-1) - sizeof(Chunk))
        {
            return 0;
        }
        Chunk* const pChunk = (Chunk*)EawAlloc(sizeof(Chunk) + uSize);
        if (!pChunk)
        {
            return 0;
        }
        pChunk->uUsed = 0;
        pChunk->uSize = uSize;
        if (spChunks && uBytes > kChunkBytes)
        {
            pChunk->pNext = spChunks->pNext;
            spChunks->pNext = pChunk;
            pChunk->uUsed = uBytes;
            return (char*)(pChunk + 1);
        }
        pChunk->pNext = spChunks;
        spChunks = pChunk;
    }
    char* const p = (char*)(spChunks + 1) + spChunks->uUsed;
    spChunks->uUsed += uBytes;
    return p;
}

template <typename Eq>
Slot* Probe(Table& kTable, unsigned int uHash, Eq fnEq)
{
    if (!kTable.uCap)
    {
        return 0;
    }
    unsigned int i = uHash & (kTable.uCap - 1);
    for (;;)
    {
        Slot& kSlot = kTable.p[i];
        if (kSlot.uValue == FocDatabase::kNone || (kSlot.uHash == uHash && fnEq(kSlot.uValue)))
        {
            return &kSlot;
        }
        i = (i + 1) & (kTable.uCap - 1);
    }
}

bool Reserve(Table& kTable)
{
    if (kTable.uCap && (kTable.uCount + 1) * 2 <= kTable.uCap)
    {
        return true;
    }
    const unsigned int uNewCap = kTable.uCap ? kTable.uCap * 2 : 256;
    if (uNewCap > kMaxIndex)
    {
        return false;
    }
    Slot* const pNew = (Slot*)EawAlloc((size_t)uNewCap * sizeof(Slot));
    if (!pNew)
    {
        return false;
    }
    for (unsigned int i = 0; i < uNewCap; ++i)
    {
        pNew[i].uValue = FocDatabase::kNone;
    }
    for (unsigned int i = 0; i < kTable.uCap; ++i)
    {
        const Slot& kOld = kTable.p[i];
        if (kOld.uValue != FocDatabase::kNone)
        {
            unsigned int j = kOld.uHash & (uNewCap - 1);
            while (pNew[j].uValue != FocDatabase::kNone)
            {
                j = (j + 1) & (uNewCap - 1);
            }
            pNew[j] = kOld;
        }
    }
    EawFree(kTable.p);
    kTable.p = pNew;
    kTable.uCap = uNewCap;
    return true;
}

void ReleaseTable(Table& kTable)
{
    EawFree(kTable.p);
    kTable.p = 0;
    kTable.uCap = 0;
    kTable.uCount = 0;
}

const char* Intern(Array<const char*>& kStrings, Table& kTable, const char* p, size_t uLen, bool bNoCase,
                   unsigned int* puIndex)
{
    if (!Reserve(kTable))
    {
        return 0;
    }
    const unsigned int uHash = Hash(p, uLen, bNoCase);
    Slot* const pSlot = Probe(kTable, uHash, [&](unsigned int uValue) {
        return SameText(kStrings.p[uValue], p, uLen, bNoCase);
    });
    if (pSlot->uValue == FocDatabase::kNone)
    {
        char* const pcCopy = ArenaAlloc(uLen + 1);
        if (!pcCopy || !kStrings.Push(pcCopy))
        {
            return 0;
        }
        memcpy(pcCopy, p, uLen);
        pcCopy[uLen] = 0;
        pSlot->uHash = uHash;
        pSlot->uValue = kStrings.uCount - 1;
        ++kTable.uCount;
    }
    if (puIndex)
    {
        *puIndex = pSlot->uValue;
    }
    return kStrings.p[pSlot->uValue];
}

const char* InternText(const char* p, size_t uLen)
{
    return Intern(sStrings, sTexts, p, uLen, false, 0);
}

unsigned int InternTag(const char* pcTag)
{
    unsigned int uIndex = FocDatabase::kNone;
    return Intern(sTagNames, sTags, pcTag, strlen(pcTag), true, &uIndex) ? uIndex : FocDatabase::kNone;
}

unsigned int FindTag(const char* pcTag)
{
    if (!pcTag)
    {
        return FocDatabase::kNone;
    }
    const size_t uLen = strlen(pcTag);
    const Slot* const pSlot = Probe(sTags, Hash(pcTag, uLen, true), [&](unsigned int uValue) {
        return SameText(sTagNames.p[uValue], pcTag, uLen, true);
    });
    return pSlot ? pSlot->uValue : FocDatabase::kNone;
}

bool AppendScratch(const char* p)
{
    for (; *p; ++p)
    {
        if (!sScratch.Push(*p))
        {
            return false;
        }
    }
    return true;
}

FocDatabase::Node CopyElement(const char* pcKey, pugi::xml_node kElem, unsigned int uDepth)
{
    if (uDepth >= kMaxDepth)
    {
        EawLog("xml: %s refused: elements nested deeper than %u", pcKey, kMaxDepth);
        return FocDatabase::kNone;
    }
    const unsigned int uTag = InternTag(kElem.name());
    NodeRec kRec = {"", 0, uTag, FocDatabase::kNone, FocDatabase::kNone, 1};
    pugi::xml_attribute kName;
    for (pugi::xml_attribute kAttribute = kElem.first_attribute(); kAttribute && !kName;
         kAttribute = kAttribute.next_attribute())
    {
        if (_stricmp(kAttribute.name(), "Name") == 0)
        {
            kName = kAttribute;
        }
    }
    if (kName)
    {
        const char* const pcName = kName.value();
        kRec.pcName = InternText(pcName, strlen(pcName));
    }
    if (uTag == FocDatabase::kNone || (kName && !kRec.pcName) || !sNodes.Push(kRec))
    {
        sbFailed = true;
        return FocDatabase::kNone;
    }
    const FocDatabase::Node uNode = sNodes.uCount - 1;
    FocDatabase::Node uLast = FocDatabase::kNone;
    sScratch.uCount = 0;
    for (pugi::xml_node kChild = kElem.first_child(); kChild; kChild = kChild.next_sibling())
    {
        if (kChild.type() == pugi::node_pcdata)
        {
            if (!AppendScratch(kChild.value()))
            {
                sbFailed = true;
                return FocDatabase::kNone;
            }
        }
    }
    const char* pcBegin = sScratch.p ? sScratch.p : "";
    const char* pcEnd = pcBegin + sScratch.uCount;
    while (pcBegin < pcEnd && FocNumbers::IsSpace(*pcBegin))
    {
        ++pcBegin;
    }
    while (pcEnd > pcBegin && FocNumbers::IsSpace(pcEnd[-1]))
    {
        --pcEnd;
    }
    const char* const pcText = InternText(pcBegin, (size_t)(pcEnd - pcBegin));
    if (!pcText)
    {
        sbFailed = true;
        return FocDatabase::kNone;
    }
    sNodes.p[uNode].pcText = pcText;
    for (pugi::xml_node kChild = kElem.first_child(); kChild; kChild = kChild.next_sibling())
    {
        if (kChild.type() != pugi::node_element)
        {
            continue;
        }
        const FocDatabase::Node uChild = CopyElement(pcKey, kChild, uDepth + 1);
        if (uChild == FocDatabase::kNone)
        {
            return FocDatabase::kNone;
        }
        if (uLast == FocDatabase::kNone)
        {
            sNodes.p[uNode].uChild = uChild;
        }
        else
        {
            sNodes.p[uLast].uNext = uChild;
        }
        sNodes.p[uNode].uLeaf = 0;
        uLast = uChild;
    }
    return uNode;
}

void LoadFile(const char* pcKey, size_t uSize, void* pUser)
{
    (void)uSize;
    (void)pUser;
    if (sbFailed)
    {
        return;
    }
    size_t uRead = 0;
    char* const pcData = (char*)FocVfs::Read(pcKey, &uRead);
    if (!pcData)
    {
        ++sStats.uRefused;
        return;
    }
    FocDatabase::Node uRoot = FocDatabase::kNone;
    {
        pugi::xml_document kDoc;
        const FocXml::Result eResult = FocXml::Parse(pcKey, pcData, uRead, kDoc);
        if (eResult == FocXml::Retried)
        {
            ++sStats.uRetried;
        }
        if (eResult != FocXml::Refused)
        {
            const pugi::xml_node kElem = kDoc.document_element();
            if (kElem)
            {
                uRoot = CopyElement(pcKey, kElem, 0);
            }
            else
            {
                EawLog("xml: %s refused: no document element", pcKey);
            }
        }
    }
    FocVfs::Free(pcData);
    if (sbFailed)
    {
        EawLog("xml: out of memory at %s", pcKey);
        return;
    }
    if (uRoot == FocDatabase::kNone)
    {
        ++sStats.uRefused;
        return;
    }
    const size_t uLen = strlen(pcKey);
    const char* const pcCopy = InternText(pcKey, uLen);
    const FileRec kFile = {pcCopy, uRoot};
    if (!pcCopy || !Reserve(sFileKeys) || !sFiles.Push(kFile))
    {
        sbFailed = true;
        return;
    }
    const unsigned int uHash = Hash(pcKey, uLen, true);
    Slot* const pSlot = Probe(sFileKeys, uHash, [&](unsigned int uValue) {
        return SameText(sFiles.p[uValue].pcKey, pcKey, uLen, true);
    });
    if (pSlot->uValue == FocDatabase::kNone)
    {
        ++sFileKeys.uCount;
    }
    pSlot->uHash = uHash;
    pSlot->uValue = sFiles.uCount - 1;
    ++sStats.uFiles;
}

bool MakeKey(const char* pcName, char* acKey, size_t uSize)
{
    static const char kPrefix[] = "DATA\\XML\\";
    const size_t uPrefix = sizeof(kPrefix) - 1;
    const size_t uLen = strlen(pcName);
    if (!uLen || uPrefix + uLen >= uSize)
    {
        return false;
    }
    memcpy(acKey, kPrefix, uPrefix);
    for (size_t i = 0; i <= uLen; ++i)
    {
        const char ch = pcName[i] == '/' ? '\\' : pcName[i];
        acKey[uPrefix + i] = Upper(ch);
    }
    return true;
}

bool IsVariantRecord(const ObjRec& kObj)
{
    if (kObj.uCatalog != FocDatabase::GameObjects || suVariantTag == FocDatabase::kNone)
    {
        return false;
    }
    for (FocDatabase::Node n = sNodes.p[kObj.uNode].uChild; n != FocDatabase::kNone; n = sNodes.p[n].uNext)
    {
        if (sNodes.p[n].uTag == suVariantTag && sNodes.p[n].uLeaf && !FocNumbers::IsPlaceholder(sNodes.p[n].pcText))
        {
            return true;
        }
    }
    return false;
}

bool LastOccurrenceOnly(const ObjRec& kObj, unsigned int uTag)
{
    for (unsigned int i = 0; i < 3; ++i)
    {
        if (uTag == sauBehaviorTags[i])
        {
            return IsVariantRecord(kObj);
        }
    }
    return false;
}

template <typename Fn>
void VisitAllOwnValues(const ObjRec& kObj, unsigned int uTag, Fn fnVisit)
{
    const unsigned int uRules = kCatalogRules[kObj.uCatalog];
    for (FocDatabase::Node n = sNodes.p[kObj.uNode].uChild; n != FocDatabase::kNone; n = sNodes.p[n].uNext)
    {
        const NodeRec& kRec = sNodes.p[n];
        if (kRec.uTag != uTag)
        {
            continue;
        }
        if (kRec.uLeaf)
        {
            if (!FocNumbers::IsPlaceholder(kRec.pcText))
            {
                fnVisit(kRec.pcText);
            }
        }
        else if (uRules & kRuleWrapper)
        {
            for (FocDatabase::Node c = kRec.uChild; c != FocDatabase::kNone; c = sNodes.p[c].uNext)
            {
                const NodeRec& kInner = sNodes.p[c];
                if (kInner.uTag == uTag && kInner.uLeaf && !FocNumbers::IsPlaceholder(kInner.pcText))
                {
                    fnVisit(kInner.pcText);
                }
            }
        }
        else if ((uRules & kRuleNonLeafText) && !FocNumbers::IsPlaceholder(kRec.pcText))
        {
            fnVisit(kRec.pcText);
        }
    }
}

template <typename Fn>
void VisitOwnValues(FocDatabase::Object uObject, unsigned int uTag, Fn fnVisit)
{
    const ObjRec& kObj = sObjects.p[uObject];
    if (!LastOccurrenceOnly(kObj, uTag))
    {
        VisitAllOwnValues(kObj, uTag, fnVisit);
        return;
    }
    const char* pcLast = 0;
    VisitAllOwnValues(kObj, uTag, [&](const char* pcValue) {
        pcLast = pcValue;
    });
    if (pcLast)
    {
        fnVisit(pcLast);
    }
}

unsigned int CountOwnValues(FocDatabase::Object uObject, unsigned int uTag)
{
    unsigned int uCount = 0;
    VisitOwnValues(uObject, uTag, [&](const char*) {
        ++uCount;
    });
    return uCount;
}

FocDatabase::Object ValuesOwner(FocDatabase::Object uObject, unsigned int uTag, unsigned int* puCount)
{
    *puCount = 0;
    if (uObject >= sObjects.uCount || uTag == FocDatabase::kNone)
    {
        return FocDatabase::kNone;
    }
    FocDatabase::Object o = uObject;
    for (unsigned int uHop = 0; o != FocDatabase::kNone && uHop <= kMaxChain; ++uHop)
    {
        const unsigned int uCount = CountOwnValues(o, uTag);
        if (uCount)
        {
            *puCount = uCount;
            return o;
        }
        o = sObjects.p[o].uParent;
    }
    return FocDatabase::kNone;
}

unsigned int CountOwnSubs(FocDatabase::Object uObject, unsigned int uTag)
{
    unsigned int uCount = 0;
    for (FocDatabase::Node n = sNodes.p[sObjects.p[uObject].uNode].uChild; n != FocDatabase::kNone;
         n = sNodes.p[n].uNext)
    {
        if (sNodes.p[n].uTag == uTag && !sNodes.p[n].uLeaf)
        {
            ++uCount;
        }
    }
    return uCount;
}

FocDatabase::Object SubsOwner(FocDatabase::Object uObject, unsigned int uTag, unsigned int* puCount)
{
    *puCount = 0;
    if (uObject >= sObjects.uCount || uTag == FocDatabase::kNone)
    {
        return FocDatabase::kNone;
    }
    FocDatabase::Object o = uObject;
    for (unsigned int uHop = 0; o != FocDatabase::kNone && uHop <= kMaxChain; ++uHop)
    {
        const unsigned int uCount = CountOwnSubs(o, uTag);
        if (uCount)
        {
            *puCount = uCount;
            return o;
        }
        o = sObjects.p[o].uParent;
    }
    return FocDatabase::kNone;
}

Slot* FindName(CatalogRec& kCatalog, const char* pcName, size_t uLen)
{
    return Probe(kCatalog.kNames, Hash(pcName, uLen, true), [&](unsigned int uValue) {
        return SameText(sNodes.p[sObjects.p[kCatalog.kOrder.p[uValue]].uNode].pcName, pcName, uLen, true);
    });
}

bool Register(FocDatabase::Catalog eCatalog, FocDatabase::Node uNode)
{
    CatalogRec& kCatalog = sCatalogs[eCatalog];
    const ObjRec kObj = {uNode, FocDatabase::kNone, (unsigned int)eCatalog};
    if (!Reserve(kCatalog.kNames) || !sObjects.Push(kObj))
    {
        return false;
    }
    const FocDatabase::Object uObject = sObjects.uCount - 1;
    const char* const pcName = sNodes.p[uNode].pcName;
    const size_t uLen = strlen(pcName);
    Slot* const pSlot = FindName(kCatalog, pcName, uLen);
    if (pSlot->uValue != FocDatabase::kNone)
    {
        if (eCatalog == FocDatabase::Hardpoints || eCatalog == FocDatabase::TradeRoutes)
        {
            kCatalog.kOrder.p[pSlot->uValue] = uObject;
        }
        return true;
    }
    if (!kCatalog.kOrder.Push(uObject))
    {
        return false;
    }
    pSlot->uHash = Hash(pcName, uLen, true);
    pSlot->uValue = kCatalog.kOrder.uCount - 1;
    ++kCatalog.kNames.uCount;
    return true;
}

bool ReadObjects(FocDatabase::Catalog eCatalog, const char* pcKey)
{
    const FocDatabase::Node uRoot = FocDatabase::FileRoot(pcKey);
    if (uRoot == FocDatabase::kNone)
    {
        ++sStats.uListedMissing;
        EawLog("xml: listed file %s not loaded", pcKey);
        return true;
    }
    for (FocDatabase::Node n = sNodes.p[uRoot].uChild; n != FocDatabase::kNone; n = sNodes.p[n].uNext)
    {
        const char* const pcName = sNodes.p[n].pcName;
        if (pcName && pcName[0] && !Register(eCatalog, n))
        {
            return false;
        }
    }
    return true;
}

bool WalkList(FocDatabase::Node uNode, Array<const char*>& kOut, unsigned int* puDropped)
{
    for (FocDatabase::Node n = sNodes.p[uNode].uChild; n != FocDatabase::kNone; n = sNodes.p[n].uNext)
    {
        if (sNodes.p[n].uTag == suFileTag)
        {
            if (kOut.uCount >= kMaxListed)
            {
                ++*puDropped;
            }
            else if (!kOut.Push(sNodes.p[n].pcText))
            {
                return false;
            }
        }
        else if (!WalkList(n, kOut, puDropped))
        {
            return false;
        }
    }
    return true;
}

bool ReadCatalog(FocDatabase::Catalog eCatalog, const char* pcManifest, const char* const* apcFallback,
                 unsigned int uFallback)
{
    char acKey[kKeySize];
    Array<const char*> kList = {};
    if (MakeKey(pcManifest, acKey, sizeof(acKey)))
    {
        const FocDatabase::Node uRoot = FocDatabase::FileRoot(acKey);
        unsigned int uDropped = 0;
        if (uRoot != FocDatabase::kNone && !WalkList(uRoot, kList, &uDropped))
        {
            EawLog("xml: out of memory reading the list %s", acKey);
            kList.Release();
            sbFailed = true;
            return false;
        }
        if (uDropped)
        {
            EawLog("xml: %s lists %u files over the limit of %u, ignored", acKey, uDropped, kMaxListed);
        }
    }
    if (!kList.uCount)
    {
        for (unsigned int i = 0; i < uFallback; ++i)
        {
            if (!kList.Push(apcFallback[i]))
            {
                kList.Release();
                sbFailed = true;
                return false;
            }
        }
    }
    for (unsigned int i = 0; i < kList.uCount; ++i)
    {
        if (!MakeKey(kList.p[i], acKey, sizeof(acKey)))
        {
            ++sStats.uListedMissing;
            continue;
        }
        if (!ReadObjects(eCatalog, acKey))
        {
            kList.Release();
            return false;
        }
    }
    kList.Release();
    return true;
}

bool ReadSingle(FocDatabase::Catalog eCatalog, const char* pcFile)
{
    char acKey[kKeySize];
    return MakeKey(pcFile, acKey, sizeof(acKey)) && ReadObjects(eCatalog, acKey);
}

bool IsLive(FocDatabase::Object uObject)
{
    const ObjRec& kObj = sObjects.p[uObject];
    const char* const pcName = sNodes.p[kObj.uNode].pcName;
    return pcName && FocDatabase::Find((FocDatabase::Catalog)kObj.uCatalog, pcName) == uObject;
}

void LinkParent(FocDatabase::Object uObject, unsigned int uTag)
{
    const char* const pcParent = FocDatabase::Get(uObject, sTagNames.p[uTag]);
    if (!pcParent || !pcParent[0])
    {
        return;
    }
    const ObjRec& kObj = sObjects.p[uObject];
    const FocDatabase::Object uParent = FocDatabase::Find((FocDatabase::Catalog)kObj.uCatalog, pcParent);
    const char* const pcName = sNodes.p[kObj.uNode].pcName;
    if (uParent == FocDatabase::kNone)
    {
        ++sStats.uMissingParents;
        if (suLoggedParents++ < kMaxLoggedParents)
        {
            EawLog("xml: %s names missing parent %s", pcName, pcParent);
        }
        return;
    }
    unsigned int uHops = 0;
    for (FocDatabase::Object p = uParent; p != FocDatabase::kNone; p = sObjects.p[p].uParent)
    {
        if (p == uObject || ++uHops > kMaxChain)
        {
            ++sStats.uCycles;
            EawLog("xml: %s parent %s refused: %s", pcName, pcParent,
                   p == uObject ? "cycle" : "chain too long");
            return;
        }
    }
    sObjects.p[uObject].uParent = uParent;
}

void ResolveVariants()
{
    const unsigned int uVariant = FindTag("Variant_Of_Existing_Type");
    const unsigned int uPreset = FindTag("Use_Preset");
    if (uVariant != FocDatabase::kNone)
    {
        for (FocDatabase::Object o = 0; o < sObjects.uCount; ++o)
        {
            const unsigned int uCatalog = sObjects.p[o].uCatalog;
            if ((uCatalog == FocDatabase::GameObjects || uCatalog == FocDatabase::Hardpoints) && IsLive(o))
            {
                LinkParent(o, uVariant);
            }
        }
    }
    if (uPreset != FocDatabase::kNone)
    {
        const CatalogRec& kSfx = sCatalogs[FocDatabase::SfxEvents];
        for (unsigned int i = 0; i < kSfx.kOrder.uCount; ++i)
        {
            LinkParent(kSfx.kOrder.p[i], uPreset);
        }
    }
}

bool BuildCatalogs()
{
    static const char* const kFactionFallback[] = {"Factions.xml", "Expansion_Factions.xml"};
    static const char* const kPointerFallback[] = {"MousePointers.xml"};
    if (!ReadCatalog(FocDatabase::GameObjects, "GameObjectFiles.xml", 0, 0) ||
        !ReadCatalog(FocDatabase::Hardpoints, "HardPointDataFiles.xml", 0, 0) ||
        !ReadCatalog(FocDatabase::SfxEvents, "SFXEventFiles.xml", 0, 0) ||
        !ReadCatalog(FocDatabase::Factions, "FactionFiles.xml", kFactionFallback, 2) ||
        !ReadSingle(FocDatabase::Music, "MusicEvents.xml") ||
        !ReadCatalog(FocDatabase::Campaigns, "CampaignFiles.xml", 0, 0) ||
        !ReadCatalog(FocDatabase::TradeRoutes, "TradeRouteFiles.xml", 0, 0) ||
        !ReadSingle(FocDatabase::TradeRouteLines, "TradeRouteLines.xml") ||
        !ReadCatalog(FocDatabase::MousePointers, "MousePointerFiles.xml", kPointerFallback, 1))
    {
        return false;
    }
    char acKey[kKeySize];
    if (MakeKey("GameConstants.xml", acKey, sizeof(acKey)))
    {
        const FocDatabase::Node uRoot = FocDatabase::FileRoot(acKey);
        const ObjRec kObj = {uRoot, FocDatabase::kNone, FocDatabase::Constants};
        if (uRoot != FocDatabase::kNone)
        {
            if (!sObjects.Push(kObj) || !sCatalogs[FocDatabase::Constants].kOrder.Push(sObjects.uCount - 1))
            {
                return false;
            }
        }
        else
        {
            ++sStats.uListedMissing;
            EawLog("xml: %s not loaded", acKey);
        }
    }
    ResolveVariants();
    return true;
}
}

bool FocDatabase::Load()
{
    Unload();
    suFileTag = InternTag("File");
    suVariantTag = InternTag("Variant_Of_Existing_Type");
    sauBehaviorTags[0] = InternTag("Behavior");
    sauBehaviorTags[1] = InternTag("LandBehavior");
    sauBehaviorTags[2] = InternTag("SpaceBehavior");
    FocVfs::ForEach("Data\\XML\\", ".XML", LoadFile, 0);
    if (sbFailed || !BuildCatalogs())
    {
        EawLog("xml: database load failed");
        Unload();
        return false;
    }
    sScratch.Release();
    for (unsigned int c = 0; c < CatalogCount; ++c)
    {
        sStats.uObjects += sCatalogs[c].kOrder.uCount;
        for (unsigned int i = 0; i < sCatalogs[c].kOrder.uCount; ++i)
        {
            if (sObjects.p[sCatalogs[c].kOrder.p[i]].uParent != kNone)
            {
                ++sStats.uVariants;
            }
        }
    }
    sStats.uNodes = sNodes.uCount;
    sStats.uStrings = sStrings.uCount;
    return true;
}

void FocDatabase::Unload()
{
    while (spChunks)
    {
        Chunk* const pNext = spChunks->pNext;
        EawFree(spChunks);
        spChunks = pNext;
    }
    sStrings.Release();
    ReleaseTable(sTexts);
    sTagNames.Release();
    ReleaseTable(sTags);
    sNodes.Release();
    sFiles.Release();
    ReleaseTable(sFileKeys);
    sObjects.Release();
    for (unsigned int c = 0; c < CatalogCount; ++c)
    {
        sCatalogs[c].kOrder.Release();
        ReleaseTable(sCatalogs[c].kNames);
    }
    sScratch.Release();
    memset(&sStats, 0, sizeof(sStats));
    suFileTag = kNone;
    suVariantTag = kNone;
    for (unsigned int i = 0; i < 3; ++i)
    {
        sauBehaviorTags[i] = kNone;
    }
    suLoggedParents = 0;
    sbFailed = false;
}

const FocDatabase::Stats& FocDatabase::GetStats()
{
    return sStats;
}

FocDatabase::Object FocDatabase::Find(Catalog eCatalog, const char* pcName)
{
    if ((unsigned int)eCatalog >= CatalogCount || !pcName)
    {
        return kNone;
    }
    while (FocNumbers::IsSpace(*pcName))
    {
        ++pcName;
    }
    size_t uLen = strlen(pcName);
    while (uLen && FocNumbers::IsSpace(pcName[uLen - 1]))
    {
        --uLen;
    }
    CatalogRec& kCatalog = sCatalogs[eCatalog];
    const Slot* const pSlot = FindName(kCatalog, pcName, uLen);
    return (pSlot && pSlot->uValue != kNone) ? kCatalog.kOrder.p[pSlot->uValue] : kNone;
}

unsigned int FocDatabase::Count(Catalog eCatalog)
{
    return (unsigned int)eCatalog < CatalogCount ? sCatalogs[eCatalog].kOrder.uCount : 0;
}

unsigned int FocDatabase::ObjectCount()
{
    return sObjects.uCount;
}

FocDatabase::Object FocDatabase::At(Catalog eCatalog, unsigned int uIndex)
{
    return uIndex < Count(eCatalog) ? sCatalogs[eCatalog].kOrder.p[uIndex] : kNone;
}

FocDatabase::Object FocDatabase::TheConstants()
{
    return At(Constants, 0);
}

const char* FocDatabase::Name(Object uObject)
{
    if (uObject >= sObjects.uCount)
    {
        return "";
    }
    const char* const pcName = sNodes.p[sObjects.p[uObject].uNode].pcName;
    return pcName ? pcName : sTagNames.p[sNodes.p[sObjects.p[uObject].uNode].uTag];
}

const char* FocDatabase::Element(Object uObject)
{
    return uObject < sObjects.uCount ? sTagNames.p[sNodes.p[sObjects.p[uObject].uNode].uTag] : "";
}

FocDatabase::Object FocDatabase::Parent(Object uObject)
{
    return uObject < sObjects.uCount ? sObjects.p[uObject].uParent : kNone;
}

unsigned int FocDatabase::CountValues(Object uObject, const char* pcTag)
{
    unsigned int uCount = 0;
    ValuesOwner(uObject, FindTag(pcTag), &uCount);
    return uCount;
}

const char* FocDatabase::Value(Object uObject, const char* pcTag, unsigned int uIndex)
{
    const unsigned int uTag = FindTag(pcTag);
    unsigned int uCount = 0;
    const Object uOwner = ValuesOwner(uObject, uTag, &uCount);
    if (uOwner == kNone || uIndex >= uCount)
    {
        return 0;
    }
    const char* pcResult = 0;
    unsigned int i = 0;
    VisitOwnValues(uOwner, uTag, [&](const char* pcValue) {
        if (i++ == uIndex)
        {
            pcResult = pcValue;
        }
    });
    return pcResult;
}

const char* FocDatabase::Get(Object uObject, const char* pcTag)
{
    const unsigned int uCount = CountValues(uObject, pcTag);
    return uCount ? Value(uObject, pcTag, uCount - 1) : 0;
}

bool FocDatabase::Has(Object uObject, const char* pcTag)
{
    const unsigned int uCount = CountValues(uObject, pcTag);
    for (unsigned int i = 0; i < uCount; ++i)
    {
        const char* const pcValue = Value(uObject, pcTag, i);
        if (pcValue && pcValue[0])
        {
            return true;
        }
    }
    return false;
}

float FocDatabase::GetFloat(Object uObject, const char* pcTag, float fDefault)
{
    const char* const pcValue = Get(uObject, pcTag);
    if (FocNumbers::IsPlaceholder(pcValue))
    {
        return fDefault;
    }
    double dValue = 0.0;
    if (!FocNumbers::ParseNumber(pcValue, &dValue))
    {
        const char* p = pcValue;
        while (FocNumbers::IsSpace(*p))
        {
            ++p;
        }
        const bool bNegative = *p == '-';
        if (*p == '+' || *p == '-')
        {
            ++p;
        }
        if (_strnicmp(p, "inf", 3) != 0)
        {
            return 0.0f;
        }
        dValue = bNegative ? -HUGE_VAL : HUGE_VAL;
    }
    if (dValue > FLT_MAX)
    {
        return FLT_MAX;
    }
    if (dValue < -FLT_MAX)
    {
        return -FLT_MAX;
    }
    return (float)dValue;
}

int FocDatabase::GetInt(Object uObject, const char* pcTag, int iDefault)
{
    int iValue = 0;
    return FocNumbers::ParseInt(Get(uObject, pcTag), &iValue) ? iValue : iDefault;
}

bool FocDatabase::GetBool(Object uObject, const char* pcTag, bool bDefault)
{
    return FocNumbers::ParseBool(Get(uObject, pcTag), bDefault);
}

unsigned int FocDatabase::GetFloatList(Object uObject, const char* pcTag, float* afOut, unsigned int uMax)
{
    const char* const pcValue = Get(uObject, pcTag);
    return pcValue ? FocNumbers::ParseFloatList(pcValue, afOut, uMax) : 0;
}

unsigned int FocDatabase::CountSubs(Object uObject, const char* pcTag)
{
    unsigned int uCount = 0;
    SubsOwner(uObject, FindTag(pcTag), &uCount);
    return uCount;
}

FocDatabase::Node FocDatabase::Sub(Object uObject, const char* pcTag, unsigned int uIndex)
{
    const unsigned int uTag = FindTag(pcTag);
    unsigned int uCount = 0;
    const Object uOwner = SubsOwner(uObject, uTag, &uCount);
    if (uOwner == kNone || uIndex >= uCount)
    {
        return kNone;
    }
    unsigned int i = 0;
    for (Node n = sNodes.p[sObjects.p[uOwner].uNode].uChild; n != kNone; n = sNodes.p[n].uNext)
    {
        if (sNodes.p[n].uTag == uTag && !sNodes.p[n].uLeaf && i++ == uIndex)
        {
            return n;
        }
    }
    return kNone;
}

FocDatabase::Node FocDatabase::FileRoot(const char* pcKey)
{
    if (!pcKey)
    {
        return kNone;
    }
    const size_t uLen = strlen(pcKey);
    const Slot* const pSlot = Probe(sFileKeys, Hash(pcKey, uLen, true), [&](unsigned int uValue) {
        return SameText(sFiles.p[uValue].pcKey, pcKey, uLen, true);
    });
    return (pSlot && pSlot->uValue != kNone) ? sFiles.p[pSlot->uValue].uRoot : kNone;
}

FocDatabase::Node FocDatabase::FirstChild(Node uNode)
{
    return uNode < sNodes.uCount ? sNodes.p[uNode].uChild : kNone;
}

FocDatabase::Node FocDatabase::NextSibling(Node uNode)
{
    return uNode < sNodes.uCount ? sNodes.p[uNode].uNext : kNone;
}

const char* FocDatabase::NodeTag(Node uNode)
{
    return uNode < sNodes.uCount ? sTagNames.p[sNodes.p[uNode].uTag] : "";
}

const char* FocDatabase::NodeText(Node uNode)
{
    return uNode < sNodes.uCount ? sNodes.p[uNode].pcText : "";
}

const char* FocDatabase::NodeName(Node uNode)
{
    return (uNode < sNodes.uCount && sNodes.p[uNode].pcName) ? sNodes.p[uNode].pcName : "";
}

FocDatabase::Node FocDatabase::NodeChild(Node uNode, const char* pcTag)
{
    const unsigned int uTag = FindTag(pcTag);
    if (uNode >= sNodes.uCount || uTag == kNone)
    {
        return kNone;
    }
    for (Node n = sNodes.p[uNode].uChild; n != kNone; n = sNodes.p[n].uNext)
    {
        if (sNodes.p[n].uTag == uTag)
        {
            return n;
        }
    }
    return kNone;
}
