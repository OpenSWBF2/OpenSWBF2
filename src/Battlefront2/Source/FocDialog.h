#pragma once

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
int Open(const char* pcDialog);
void Close(int iDialog);
bool IsOpen(int iDialog);
unsigned int OpenCount();
int Control(int iDialog, const char* pcId);
void SetText(int iDialog, const char* pcId, const wchar_t* pcText);
void SetTextList(int iDialog, const char* pcId, const wchar_t* const* ppcLines, unsigned int uLines);
void SetImage(int iDialog, const char* pcId, const char* pcTexture);
void Show(int iDialog, const char* pcId, bool bShow);
void OnPress(int iDialog, const char* pcId, Press pfn);
void ImageText(int iDialog, const char* pcId, const wchar_t* pcText);
void ImageFrame(int iDialog, const char* pcId, bool bOn);
void Scroll(int iDialog, const char* pcId, int iMax, Change pfn, const int* piWheelRect);
void Wheel(int iX, int iY, int iNotches);
void Hover(int iX, int iY, bool bDown);
void Draw(unsigned int uWidth, unsigned int uHeight);
bool HitTest(int iX, int iY, int iButton);
void Up(int iX, int iY);
}
