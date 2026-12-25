#pragma once

#include <string>

#include "RedEngineFL/Interface/RedFont.h"

namespace Rml
{
class Element;
class ElementDocument;
}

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
    UI_TEXT,
    UI_LIST
};

const int kMaxRecords = 256;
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

struct UiDumpValue
{
    const char* pcKey;
    int iKind;
    int iRecord;
    double dNumber;
    bool bValue;
    const char* pcText;
};

struct UiDocInfo
{
    const char* pcModel;
    const char* pcTable;
    bool bPopup;
    bool bVisible;
    const UiDumpValue* pkValues;
    int iValueCount;
    Rml::ElementDocument* pDocument;
};

class UiDocVisitor
{
public:
    virtual void Frame(bool bHaveRect, int iLeft, int iTop, int iWidth, int iHeight, float fDpRatio) = 0;
    virtual void Document(const UiDocInfo& kInfo) = 0;
};

bool Available();
bool DumpPointAt(const char* pcId, int& riX, int& riY);
void DumpPointer(int iX, int iY, bool bDown);
void DumpWheel(float fNotches);
bool DumpKey(const char* pcName);
void DumpText(const char* pcText);
bool WantsKeys();
bool OwnsMouse();
bool IsEscSwallowed();
bool IsAcceptSwallowed();
bool ReadyForWindowResize();
int DocumentTables(const char** apcTables, int iMax);
enum VisitResult
{
    VISIT_UNAVAILABLE,
    VISIT_OK,
    VISIT_HEAP_FULL
};

VisitResult VisitDocuments(UiDocVisitor& kVisitor);
int Heap();
bool ValidKey(const char* pcKey);
int Open(const char* pcDoc, const char* pcTable);
void Close(int iHandle);
void Show(int iHandle, bool bShow);
bool Scroll(int iHandle, const char* pcList, const char* pcRow, float& rfTop, float& rfLeft, float& rfOriginY);
bool SetWritable(int iHandle, const char* pcKey);
bool Focus(int iHandle, const char* pcId);
bool Height(int iHandle, const char* pcId, float& rfDp);
bool SelectOpen(int iHandle, const char* pcId, bool bOpen);
bool SelectIsOpen(int iHandle, const char* pcId);
void SetOwnInput(int iHandle, bool bOwn);
bool SetNumber(int iHandle, const char* pcKey, double dValue);
bool SetBool(int iHandle, const char* pcKey, bool bValue);
bool SetText(int iHandle, const char* pcKey, const unsigned short* pusText);
bool SetList(int iHandle, const char* pcKey, const UiRecord* pkRecords, int iRecordCount);
void BeginFrame();
void Update(float fDeltaTime);

struct UiMagicGlyph
{
    unsigned short uChar;
    unsigned short ausText[RedFont::kGlyphTextChars];
    bool bGlyph;
    unsigned int uiTexture;
    float fU0;
    float fV0;
    float fU1;
    float fV1;
    int iLeft;
    int iTop;
    int iRight;
    int iBottom;
    int iWidth;
};

float FrameScale();
int FontBaseline(const RedFont* pFont);
const char* FaceName(Rml::Element* pElement);
bool MagicGlyph(const RedFont* pFont, const char* pcName, UiMagicGlyph& kOut);
void TextToUtf8(const unsigned short* pusText, int iMaxUnits, std::string& kOut);
bool FaceMetrics(int iSize, float& rfAscent, float& rfDescent);
bool FaceSpan(float fSizeDp, float& rfSpanDp);
bool FaceInk(float fSizeDp, float& rfInkDp);
bool HudOpen();
Rml::ElementDocument* HudDocument(unsigned int uiPass);
void HudPass(unsigned int uiPass);
void HudRelease();
void HudTint(const unsigned char* pucTint);
int OpenLoadScreen();
void CloseLoadScreen(int iHandle);
void ReleaseDocuments();
void Shutdown();

}
