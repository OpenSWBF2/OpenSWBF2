#pragma once

class RedTexture;

namespace FocDialog
{
const unsigned int kMaxDialogs = 512;
const unsigned int kMaxControls = 8192;
const unsigned int kMaxOpen = 4;

enum GadgetKind
{
    kPushButton,
    kDefPushButton,
    kLText,
    kCText,
    kRText,
    kGroupBox,
    kEditText,
    kComboBox,
    kListBox,
    kScrollBar,
    kCustom,
    kGadgetKinds
};

struct Gadget
{
    unsigned int uKind;
    const char* pcText;
    const char* pcId;
    const char* pcClass;
    const char* pcStyle;
    int iX;
    int iY;
    int iW;
    int iH;
};

struct Dialog
{
    const char* pcId;
    unsigned int uW;
    unsigned int uH;
    unsigned int uFirst;
    unsigned int uGadgets;
};

typedef void (*Press)(int iDialog);
typedef void (*Change)(int iDialog, const char* pcId, int iValue);

bool Load();
void Release();
const Dialog* At(unsigned int uDialog);
const Gadget* GadgetAt(unsigned int uGadget);
const char* KindName(unsigned int uKind);
int Find(const char* pcDialog);
int Open(const char* pcDialog, int iAnchor = -1);
void Close(int iDialog);
bool IsOpen(int iDialog);
unsigned int OpenCount();
int Control(int iDialog, const char* pcId);
void SetText(int iDialog, const char* pcId, const wchar_t* pcText);
void SetTextList(int iDialog, const char* pcId, const wchar_t* const* ppcLines, unsigned int uLines,
                 bool bFollow = false);
bool SetImage(int iDialog, const char* pcId, const char* pcTexture);
void Show(int iDialog, const char* pcId, bool bShow);
void OnPress(int iDialog, const char* pcId, Press pfn);
void ImageText(int iDialog, const char* pcId, const wchar_t* pcText);
void ImageFrame(int iDialog, const char* pcId, bool bOn);
void ImageOpaque(int iDialog, const char* pcId, bool bOn);
void Scroll(int iDialog, const char* pcId, int iMax, Change pfn, const int* piWheelRect, int iValue = 0);
void Radios(int iDialog, const char* const* ppcIds, unsigned int uIds, int iCurrent, Change pfn);
void Check(int iDialog, const char* pcId, bool bOn, Change pfn);
void SetTextColours(int iDialog, const char* pcId, const unsigned int* puRgba, unsigned int uLines,
                    const unsigned int* puBottom = 0);
void OnLine(int iDialog, const char* pcId, int iSelected, Change pfn);
void SetTint(int iDialog, const char* pcId, unsigned int uRgba);
void SetImageTarget(int iDialog, const char* pcId, RedTexture* pTarget);
void SetImagePolys(int iDialog, const char* pcId, const float* pfCorners, const unsigned int* puRgba,
                   unsigned int uPolys);
void SetImageLabels(int iDialog, const char* pcId, const wchar_t* const* ppcText, const float* pfEnds,
                    const unsigned int* puRgba, unsigned int uLabels);
void OnHover(int iDialog, const char* pcId, Change pfn);
void Veil(int iDialog, bool bOn);
void Wheel(int iX, int iY, int iNotches);
void Hover(int iX, int iY, bool bDown, float fSeconds);
void Draw(unsigned int uWidth, unsigned int uHeight);
bool HitTest(int iX, int iY, int iButton);
void Up(int iX, int iY);
}
