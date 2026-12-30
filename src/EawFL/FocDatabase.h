#pragma once

#include <stddef.h>

namespace FocDatabase
{
enum Catalog
{
    GameObjects,
    Hardpoints,
    SfxEvents,
    Factions,
    Music,
    Campaigns,
    TradeRoutes,
    TradeRouteLines,
    MousePointers,
    Constants,
    CatalogCount
};

typedef unsigned int Object;
typedef unsigned int Node;
const unsigned int kNone = 0xFFFFFFFFu;

struct Stats
{
    unsigned int uFiles;
    unsigned int uRetried;
    unsigned int uRefused;
    unsigned int uListedMissing;
    unsigned int uObjects;
    unsigned int uVariants;
    unsigned int uMissingParents;
    unsigned int uCycles;
    unsigned int uNodes;
    unsigned int uStrings;
};

bool Load();
void Unload();
const Stats& GetStats();

Object Find(Catalog eCatalog, const char* pcName);
unsigned int Count(Catalog eCatalog);
unsigned int ObjectCount();
Object At(Catalog eCatalog, unsigned int uIndex);
Object TheConstants();

const char* Name(Object uObject);
const char* Element(Object uObject);
Object Parent(Object uObject);

unsigned int CountValues(Object uObject, const char* pcTag);
const char* Value(Object uObject, const char* pcTag, unsigned int uIndex);
const char* Get(Object uObject, const char* pcTag);
bool Has(Object uObject, const char* pcTag);
float GetFloat(Object uObject, const char* pcTag, float fDefault);
int GetInt(Object uObject, const char* pcTag, int iDefault);
bool GetBool(Object uObject, const char* pcTag, bool bDefault);
unsigned int GetFloatList(Object uObject, const char* pcTag, float* afOut, unsigned int uMax);

unsigned int CountSubs(Object uObject, const char* pcTag);
Node Sub(Object uObject, const char* pcTag, unsigned int uIndex);

Node FileRoot(const char* pcKey);
Node FirstChild(Node uNode);
Node NextSibling(Node uNode);
const char* NodeTag(Node uNode);
const char* NodeText(Node uNode);
const char* NodeName(Node uNode);
Node NodeChild(Node uNode, const char* pcTag);
}
