#pragma once

namespace Settings
{

enum Type
{
    kSlider,
    kChoice,
    kSwitch
};

enum Store
{
    kLocal,
    kProfile
};

const int kMaxRegistries = 64;
const int kMaxEntries = 512;
const int kIdChars = 64;
const int kLabelChars = 96;
const int kMaxOptions = 32;
const int kOptionChars = 48;
const int kReasonChars = 96;
const int kOwnerChars = 64;
const int kKeyChars = 64;
const int kSuffixChars = 16;
const int kProviderChars = 32;
const int kMaxOptionTotal = 2048;
const int kMaxDepends = 4;

struct Option
{
    float fValue;
    char acLabel[kOptionChars];
};

struct EditState
{
    bool bVisible;
    bool bEnabled;
    char acDisabledReason[kReasonChars];
    char acHiddenReason[kReasonChars];
};

struct Registry
{
    char acName[kIdChars];
    char acOwner[kOwnerChars];
    char acLabel[kLabelChars];
    float fOrder;
    int iParent;
    int iDepth;
};

struct Entry
{
    char acId[kIdChars];
    char acOwner[kOwnerChars];
    int iRegistry;
    Type eType;
    Store eStore;
    char acKey[kKeyChars];
    char acLabel[kLabelChars];
    char acSuffix[kSuffixChars];
    float fDefault;
    float fMin;
    float fMax;
    float fStep;
    float fInitial;
    int iBinding;
    char acProvider[kProviderChars];
    int iFirstOption;
    int iOptionCount;
    int iEnabledRef;
    int iVisibleRef;
    int iDependsCount;
    char aacDependsOn[kMaxDepends][kIdChars];
    char acReason[kReasonChars];
    EditState kState;
    int iModRow;
    bool bConditionLogged;
};

bool ValidName(const char* pcName, bool bDots);
int CreateRegistry(const char* pcOwner, const char* pcName, const char* pcLabel, float fOrder);
int FindRegistry(const char* pcName);
int RegistryCount();
const Registry& RegistryAt(int i);
int OrderedRegistries(int* piOut, int iCap);
bool AddEntry(const char* pcRegistry, const char* pcLocalId, Entry& rEntry, const Option* pkOptions,
              int iOptionCount);
struct Checkpoint
{
    int iRegistries;
    int iEntries;
    int iOptions;
    int iRows;
};

Checkpoint Mark();
void RollBack(const Checkpoint& rMark);
int Find(const char* pcId);
int Count();
const Entry& At(int i);
const Option& OptionAt(int i);
bool GetValue(int i, float& fValue);
float GetFloat(int i);
int GetInt(int i);
bool GetBool(int i);
const char* CheckValue(const Entry& rEntry, float fValue);

struct Change
{
    int iEntry;
    float fValue;
};

bool SetBatch(const Change* pkChanges, int iCount, bool bDefaults);
void Begin(const char* pcRegistry, bool bModsOnly = false);
void Cancel(const char* pcRegistry, bool bModsOnly = false);
unsigned int Apply(const char* pcRegistry, bool bModsOnly = false);

}

namespace Lua_Callbacks
{

void InitSettings();

}
