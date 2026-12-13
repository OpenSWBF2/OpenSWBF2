#pragma once

namespace UiSystem
{

class HeapScope
{
public:
    HeapScope();
    ~HeapScope();

private:
    int mHeap;
};

enum UiKind
{
    UI_NUMBER,
    UI_BOOL,
    UI_TEXT
};

const int kMaxRecords = 64;
const int kMaxRecordFields = 16;
const int kMaxTextUnits = 512;
const int kMaxHandle = 0x3FFFFF;

struct UiField
{
    const char* pcKey;
    int iKind;
    double dNumber;
    bool bValue;
    const unsigned short* pusText;
};

struct UiRecord
{
    UiField akFields[kMaxRecordFields];
    int iFieldCount;
};

bool Available();
int Heap();
bool ValidKey(const char* pcKey);
int Open(const char* pcDoc, const char* pcTable);
void Close(int iHandle);
void Show(int iHandle, bool bShow);
bool SetNumber(int iHandle, const char* pcKey, double dValue);
bool SetBool(int iHandle, const char* pcKey, bool bValue);
bool SetText(int iHandle, const char* pcKey, const unsigned short* pusText);
bool SetList(int iHandle, const char* pcKey, const UiRecord* pkRecords, int iRecordCount);
void BeginFrame();
void Update(float fDeltaTime);
float FrameScale();
void ReleaseDocuments();
void Shutdown();

}
