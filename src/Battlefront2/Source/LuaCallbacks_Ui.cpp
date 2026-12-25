#include <stdio.h>
#include <string.h>

#include "LuaCallbacks_Ui.h"
#include "LuaCallbacks_IFace.h"
#include "FLInputManager.h"
#include "FLJoystick.h"
#include "LuaHelper.h"
#include "LuaWideString.h"
#include "Mods.h"
#include "UiSystem.h"
#include "FlashyTextElement.h"
#include "Battlefront2/Platform/Pc/pcSpawnDisplay.h"
#include "LuaFL/include/lauxlib.h"
#include "RedEngineFL/Interface/RedInterfaceElement.h"
#include "RedEngineFL/Interface/RedFont.h"
#include "RedEngineFL/Interface/RedInterfaceScreen.h"
#include "RedEngineFL/Interface/RedTextElement.h"
#include "RedEngineFL/Util/RedLog.h"
#include "RedEngineFL/input/pc/pcRedInputManager.h"

namespace Lua_Callbacks
{

namespace
{

const size_t kMaxNameBytes = 63;
const size_t kMaxMagicBytes = 255;

bool Refuse(bool& bLogged, const char* pcFunc, const char* pcWhy)
{
    if (!bLogged)
    {
        bLogged = true;
        LOG(LogLua, Warning, "%s refused: %s", pcFunc, pcWhy);
    }
    return false;
}

bool TableName(const char* pcName)
{
    if (!pcName)
    {
        return false;
    }
    const size_t uiLength = strlen(pcName);
    if (uiLength < 1 || uiLength > kMaxNameBytes)
    {
        return false;
    }
    for (size_t i = 0; i < uiLength; ++i)
    {
        const char c = pcName[i];
        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_'))
        {
            return false;
        }
    }
    return true;
}

bool CheckedHandle(lua_State* L, int iIndex, int& iHandle)
{
    if (lua_type(L, iIndex) != LUA_TNUMBER)
    {
        return false;
    }
    const lua_Number fValue = lua_tonumber(L, iIndex);
    if (fValue < 1 || fValue > UiSystem::kMaxHandle || fValue != (lua_Number)(int)fValue)
    {
        return false;
    }
    iHandle = (int)fValue;
    return true;
}

bool ReadField(lua_State* L, int iValue, const char* pcKey, UiSystem::UiField& kField)
{
    kField.pcKey = pcKey;
    kField.iKind = UiSystem::UI_NUMBER;
    kField.dNumber = 0.0;
    kField.bValue = false;
    kField.pusText = 0;
    const int iType = lua_type(L, iValue);
    if (iType == LUA_TNUMBER)
    {
        kField.dNumber = lua_tonumber(L, iValue);
        return true;
    }
    if (iType == LUA_TBOOLEAN)
    {
        kField.iKind = UiSystem::UI_BOOL;
        kField.bValue = lua_toboolean(L, iValue) != 0;
        return true;
    }
    if (iType == LUA_TSTRING)
    {
        const char* pcData = lua_tostring(L, iValue);
        if (!LuaWideString::HasWideTerminator(pcData, (unsigned int)lua_strlen(L, iValue)))
        {
            return false;
        }
        kField.iKind = UiSystem::UI_TEXT;
        kField.pusText = (const unsigned short*)pcData;
        return true;
    }
    return false;
}

bool ReadRecord(lua_State* L, int iTable, UiSystem::UiRecord& kRecord)
{
    kRecord.iFieldCount = 0;
    lua_pushnil(L);
    while (lua_next(L, iTable) != 0)
    {
        const char* pcKey = LuaHelper::CheckedString(L, -2);
        if (!pcKey || !UiSystem::ValidKey(pcKey) || kRecord.iFieldCount == UiSystem::kMaxRecordFields ||
            !ReadField(L, lua_gettop(L), pcKey, kRecord.akFields[kRecord.iFieldCount]))
        {
            lua_pop(L, 2);
            return false;
        }
        ++kRecord.iFieldCount;
        lua_pop(L, 1);
    }
    return true;
}

bool sbLogOpen = false;
bool sbLogClose = false;
bool sbLogShow = false;
bool sbLogScroll = false;
bool sbLogSet = false;
bool sbLogSetList = false;
bool sbLogSetListRecord = false;
bool sbLogSetListLong = false;
bool sbLogSetListStore = false;
bool sbLogMagic = false;
bool sbLogFrame = false;
bool sbLogLive = false;
bool sbLogBaseline = false;
bool sbLogSpan = false;
bool sbLogFaceInk = false;
bool sbLogWritable = false;
bool sbLogFocus = false;
bool sbLogOwnInput = false;
bool sbLogAcceptSide = false;
bool sbLogHeight = false;
bool sbLogSelectOpen = false;
bool sbLogSelectIsOpen = false;
bool sbLogSetModsEnabled = false;
UiSystem::UiRecord sakRecords[UiSystem::kMaxRecords];

int ScriptCB_UiAvailable(lua_State* L)
{
    (void)L;
    LuaHelper::PushBool(UiSystem::Available());
    return 1;
}

int ScriptCB_UiFrame(lua_State* L)
{
    if (lua_gettop(L) != 0)
    {
        Refuse(sbLogFrame, "ScriptCB_UiFrame", "takes no arguments");
        lua_pushnil(L);
        return 1;
    }
    const float fWidth = (float)RedInterfaceScreen::GetScreenWidth();
    const float fHeight = (float)RedInterfaceScreen::GetScreenHeight();
    LuaHelper::PushFloat(RedInterfaceScreen::ScreenToLayout(fWidth));
    LuaHelper::PushFloat(RedInterfaceScreen::GetLayoutHeight());
    LuaHelper::PushFloat(RedInterfaceScreen::ScreenToLayout(fWidth * RedInterfaceScreen::GetScreenSafeAreaWidth()));
    LuaHelper::PushFloat(RedInterfaceScreen::ScreenToLayout(fHeight * RedInterfaceScreen::GetScreenSafeAreaHeight()));
    LuaHelper::PushFloat(UiSystem::FrameScale());
    lua_pushnumber(L, (lua_Number)UiSystem::kMaxRecords);
    return 6;
}

int ScriptCB_UiFontBaseline(lua_State* L)
{
    const char* pcFont = lua_gettop(L) == 1 ? LuaHelper::CheckedString(L, 1) : 0;
    if (!pcFont)
    {
        Refuse(sbLogBaseline, "ScriptCB_UiFontBaseline", "expected a font name");
        lua_pushnil(L);
        return 1;
    }
    lua_pushnumber(L, (lua_Number)UiSystem::FontBaseline(RedFont::Find(pcFont)));
    return 1;
}

int ScriptCB_UiFontSpan(lua_State* L)
{
    if (lua_gettop(L) != 1 || lua_type(L, 1) != LUA_TNUMBER)
    {
        Refuse(sbLogSpan, "ScriptCB_UiFontSpan", "expected a font size");
        lua_pushnil(L);
        return 1;
    }
    float fSpan = 0.0f;
    if (UiSystem::FaceSpan((float)lua_tonumber(L, 1), fSpan))
    {
        lua_pushnumber(L, (lua_Number)fSpan);
    }
    else
    {
        lua_pushnil(L);
    }
    return 1;
}

int ScriptCB_UiFaceInk(lua_State* L)
{
    if (lua_gettop(L) != 1 || lua_type(L, 1) != LUA_TNUMBER)
    {
        Refuse(sbLogFaceInk, "ScriptCB_UiFaceInk", "expected a font size");
        lua_pushnil(L);
        return 1;
    }
    float fInk = 0.0f;
    if (UiSystem::FaceInk((float)lua_tonumber(L, 1), fInk))
    {
        lua_pushnumber(L, (lua_Number)fInk);
    }
    else
    {
        lua_pushnil(L);
    }
    return 1;
}

int ScriptCB_UiOpen(lua_State* L)
{
    const char* const pcFunc = "ScriptCB_UiOpen";
    const int iTop = lua_gettop(L);
    const char* pcDoc = iTop >= 2 ? LuaHelper::CheckedString(L, 1) : 0;
    const char* pcTable = iTop >= 2 ? LuaHelper::CheckedString(L, 2) : 0;
    if (!pcDoc || !TableName(pcTable))
    {
        Refuse(sbLogOpen, pcFunc, "expected a document name and a table name");
        lua_pushnil(L);
        return 1;
    }
    if (iTop >= 3 && lua_type(L, 3) != LUA_TNIL)
    {
        Refuse(sbLogOpen, pcFunc, "ScriptCB_UiOpen takes two arguments");
        lua_pushnil(L);
        return 1;
    }
    const int iHandle = UiSystem::Open(pcDoc, pcTable);
    if (iHandle == 0)
    {
        lua_pushnil(L);
        return 1;
    }
    lua_pushnumber(L, (lua_Number)iHandle);
    return 1;
}

int ScriptCB_UiClose(lua_State* L)
{
    int iHandle = 0;
    if (lua_gettop(L) < 1 || !CheckedHandle(L, 1, iHandle))
    {
        Refuse(sbLogClose, "ScriptCB_UiClose", "expected a document handle");
        return 0;
    }
    UiSystem::Close(iHandle);
    return 0;
}

int ScriptCB_UiShow(lua_State* L)
{
    int iHandle = 0;
    if (lua_gettop(L) < 2 || !CheckedHandle(L, 1, iHandle) || lua_type(L, 2) != LUA_TBOOLEAN)
    {
        Refuse(sbLogShow, "ScriptCB_UiShow", "expected a document handle and a boolean");
        return 0;
    }
    UiSystem::Show(iHandle, lua_toboolean(L, 2) != 0);
    return 0;
}

int ScriptCB_UiScroll(lua_State* L)
{
    int iHandle = 0;
    const char* pcList = lua_gettop(L) >= 2 ? LuaHelper::CheckedString(L, 2) : 0;
    const char* pcRow = lua_gettop(L) >= 3 ? LuaHelper::CheckedString(L, 3) : 0;
    float fTop = 0.0f;
    float fLeft = 0.0f;
    float fOriginY = 0.0f;
    if (!CheckedHandle(L, 1, iHandle) || !pcList || (lua_gettop(L) >= 3 && !lua_isnil(L, 3) && !pcRow))
    {
        Refuse(sbLogScroll, "ScriptCB_UiScroll", "expected a document handle, a list id and an optional row id");
        lua_pushnil(L);
        return 1;
    }
    if (!UiSystem::Scroll(iHandle, pcList, pcRow, fTop, fLeft, fOriginY))
    {
        lua_pushnil(L);
        return 1;
    }
    lua_pushnumber(L, fTop);
    lua_pushnumber(L, fLeft);
    lua_pushnumber(L, fOriginY);
    return 3;
}

int ScriptCB_UiWritable(lua_State* L)
{
    int iHandle = 0;
    const char* pcKey = lua_gettop(L) == 2 ? LuaHelper::CheckedString(L, 2) : 0;
    if (!CheckedHandle(L, 1, iHandle) || !UiSystem::ValidKey(pcKey))
    {
        Refuse(sbLogWritable, "ScriptCB_UiWritable", "expected a document handle and a key of [a-z0-9_]");
        lua_pushnil(L);
        return 1;
    }
    if (!UiSystem::SetWritable(iHandle, pcKey))
    {
        lua_pushnil(L);
        return 1;
    }
    LuaHelper::PushBool(true);
    return 1;
}

int ScriptCB_UiFocus(lua_State* L)
{
    int iHandle = 0;
    const int iTop = lua_gettop(L);
    const char* pcId = iTop == 2 ? LuaHelper::CheckedString(L, 2) : 0;
    if (iTop < 1 || iTop > 2 || !CheckedHandle(L, 1, iHandle) || (iTop == 2 && !lua_isnil(L, 2) && !pcId))
    {
        Refuse(sbLogFocus, "ScriptCB_UiFocus", "expected a document handle and an element id, nil or \"\"");
        lua_pushnil(L);
        return 1;
    }
    if (!UiSystem::Focus(iHandle, pcId ? pcId : ""))
    {
        lua_pushnil(L);
        return 1;
    }
    LuaHelper::PushBool(true);
    return 1;
}

int ScriptCB_UiOwnInput(lua_State* L)
{
    int iHandle = 0;
    if (lua_gettop(L) != 2 || !CheckedHandle(L, 1, iHandle) || lua_type(L, 2) != LUA_TBOOLEAN)
    {
        Refuse(sbLogOwnInput, "ScriptCB_UiOwnInput", "expected a document handle and a boolean");
        return 0;
    }
    UiSystem::SetOwnInput(iHandle, lua_toboolean(L, 2) != 0);
    return 0;
}

int ScriptCB_UiAcceptSide(lua_State* L)
{
    if (lua_gettop(L) != 0)
    {
        Refuse(sbLogAcceptSide, "ScriptCB_UiAcceptSide", "expected no arguments");
        return 0;
    }
    SpawnDisplay* pDisplay = SpawnDisplay::Instance(0);
    LuaHelper::PushBool(pDisplay && pDisplay->AcceptSideFromUi());
    return 1;
}

int ScriptCB_UiHeight(lua_State* L)
{
    int iHandle = 0;
    const char* pcId = lua_gettop(L) == 2 ? LuaHelper::CheckedString(L, 2) : 0;
    float fHeight = 0.0f;
    if (!CheckedHandle(L, 1, iHandle) || !pcId)
    {
        Refuse(sbLogHeight, "ScriptCB_UiHeight", "expected a document handle and an element id");
        lua_pushnil(L);
        return 1;
    }
    if (!UiSystem::Height(iHandle, pcId, fHeight))
    {
        lua_pushnil(L);
        return 1;
    }
    lua_pushnumber(L, fHeight);
    return 1;
}

int ScriptCB_UiSelectOpen(lua_State* L)
{
    int iHandle = 0;
    const char* pcId = lua_gettop(L) == 3 ? LuaHelper::CheckedString(L, 2) : 0;
    if (!CheckedHandle(L, 1, iHandle) || !pcId || lua_type(L, 3) != LUA_TBOOLEAN)
    {
        Refuse(sbLogSelectOpen, "ScriptCB_UiSelectOpen", "expected a document handle, a select id and a boolean");
        lua_pushnil(L);
        return 1;
    }
    LuaHelper::PushBool(UiSystem::SelectOpen(iHandle, pcId, lua_toboolean(L, 3) != 0));
    return 1;
}

int ScriptCB_UiSelectIsOpen(lua_State* L)
{
    int iHandle = 0;
    const char* pcId = lua_gettop(L) == 2 ? LuaHelper::CheckedString(L, 2) : 0;
    if (!CheckedHandle(L, 1, iHandle) || !pcId)
    {
        Refuse(sbLogSelectIsOpen, "ScriptCB_UiSelectIsOpen", "expected a document handle and a select id");
        lua_pushnil(L);
        return 1;
    }
    LuaHelper::PushBool(UiSystem::SelectIsOpen(iHandle, pcId));
    return 1;
}

int ScriptCB_UiSet(lua_State* L)
{
    const char* const pcFunc = "ScriptCB_UiSet";
    int iHandle = 0;
    const char* pcKey = lua_gettop(L) >= 2 ? LuaHelper::CheckedString(L, 2) : 0;
    if (!CheckedHandle(L, 1, iHandle) || !UiSystem::ValidKey(pcKey))
    {
        LuaHelper::PushBool(Refuse(sbLogSet, pcFunc, "expected a document handle and a key of [a-z0-9_]"));
        return 1;
    }
    bool bResult = false;
    const int iType = lua_type(L, 3);
    if (iType == LUA_TNUMBER)
    {
        bResult = UiSystem::SetNumber(iHandle, pcKey, lua_tonumber(L, 3));
    }
    else if (iType == LUA_TBOOLEAN || iType == LUA_TNIL || iType == LUA_TNONE)
    {
        bResult = UiSystem::SetBool(iHandle, pcKey, lua_toboolean(L, 3) != 0);
    }
    else if (iType == LUA_TSTRING)
    {
        bResult = UiSystem::SetText(iHandle, pcKey, LuaWideString::Check(L, 3));
    }
    else
    {
        Refuse(sbLogSet, pcFunc, "value must be a number, boolean, nil or game string");
    }
    LuaHelper::PushBool(bResult);
    return 1;
}

int ScriptCB_UiSetList(lua_State* L)
{
    const char* const pcFunc = "ScriptCB_UiSetList";
    int iHandle = 0;
    const char* pcKey = lua_gettop(L) >= 3 ? LuaHelper::CheckedString(L, 2) : 0;
    if (!CheckedHandle(L, 1, iHandle) || !UiSystem::ValidKey(pcKey) || !lua_istable(L, 3))
    {
        LuaHelper::PushBool(Refuse(sbLogSetList, pcFunc, "expected a document handle, a key and a list"));
        return 1;
    }
    UiSystem::UiRecord* const akRecords = sakRecords;
    int iCount = 0;
    for (int i = 1; iCount < UiSystem::kMaxRecords; ++i)
    {
        lua_rawgeti(L, 3, i);
        if (lua_type(L, -1) == LUA_TNIL)
        {
            lua_pop(L, 1);
            break;
        }
        const bool bRecord = lua_istable(L, -1) && ReadRecord(L, lua_gettop(L), akRecords[iCount]);
        lua_pop(L, 1);
        if (!bRecord)
        {
            UiSystem::SetList(iHandle, pcKey, akRecords, 0);
            char acWhy[128];
            _snprintf_s(acWhy, sizeof(acWhy), _TRUNCATE,
                        "records must map at most %d keys of [a-z0-9_] to numbers, booleans or game strings",
                        UiSystem::kMaxRecordFields);
            LuaHelper::PushBool(Refuse(sbLogSetListRecord, pcFunc, acWhy));
            return 1;
        }
        ++iCount;
    }
    lua_rawgeti(L, 3, UiSystem::kMaxRecords + 1);
    const bool bOverLimit = iCount == UiSystem::kMaxRecords && lua_type(L, -1) != LUA_TNIL;
    lua_pop(L, 1);
    if (bOverLimit)
    {
        UiSystem::SetList(iHandle, pcKey, akRecords, 0);
        LuaHelper::PushBool(Refuse(sbLogSetListLong, pcFunc, "a list may hold at most 256 records"));
        return 1;
    }
    const bool bStored = UiSystem::SetList(iHandle, pcKey, akRecords, iCount);
    LuaHelper::PushBool(bStored || Refuse(sbLogSetListStore, pcFunc, "the document is closed or a field is invalid"));
    return 1;
}

int ScriptCB_UiWrapText(lua_State* L)
{
    RedInterfaceElement* pElement = 0;
    int iArg = 0;
    if (lua_gettop(L) != 1 || lua_type(L, 1) != LUA_TLIGHTUSERDATA ||
        !Util_GetRedInterfaceElement(0, pElement, iArg, true) ||
        (!pElement->IsText() && !pElement->IsFlashyText()))
    {
        lua_pushnil(L);
        return 1;
    }
    unsigned short ausText[1024];
    if (!((RedTextElement*)pElement)->GetWrappedText(ausText, sizeof(ausText) / sizeof(ausText[0])))
    {
        lua_pushnil(L);
        return 1;
    }
    LuaHelper::PushString(ausText);
    return 1;
}

int ScriptCB_UiFlashyBg(lua_State* L)
{
    RedInterfaceElement* pElement = 0;
    int iArg = 0;
    if (lua_gettop(L) != 1 || lua_type(L, 1) != LUA_TLIGHTUSERDATA ||
        !Util_GetRedInterfaceElement(0, pElement, iArg, true) || !pElement->IsFlashyText())
    {
        lua_pushnil(L);
        return 1;
    }
    FlashyTextElement* pText = (FlashyTextElement*)pElement;
    float fLeft, fTop, fRight, fBottom;
    pText->GetRect(fLeft, fTop, fRight, fBottom);
    RedTextElement::TextHAlignT eHAlign;
    RedTextElement::TextVAlignT eVAlign;
    pText->GetTextAlign(eHAlign, eVAlign);
    const float fTextWidth = fRight - fLeft;
    const float fBgWidth = pText->mWidth ? (float)pText->mWidth : fTextWidth;
    if (eHAlign != RedTextElement::TEXT_HALIGN_LEFT)
    {
        fLeft -= pText->mRightJustifyBG ? fBgWidth - fTextWidth : (fBgWidth - fTextWidth) * 0.5f;
    }
    const float fX = (float)pText->mBGOffsetX + fLeft - (float)pText->mBGExpandX;
    const float fY = (float)pText->mBGOffsetY + fTop - (float)pText->mBGExpandY;
    const float fWidth = (float)(pText->mBGExpandX * 2) + fBgWidth + (float)pText->mTail;
    const float fHeight = (float)(pText->mBGExpandY * 2) + (fBottom - fTop);
    lua_pushnumber(L, fX);
    lua_pushnumber(L, fY);
    lua_pushnumber(L, fX + fWidth + fHeight);
    lua_pushnumber(L, fY + fHeight);
    lua_pushnumber(L, fTop);
    return 5;
}

bool MagicName(const char* pcName)
{
    if (!pcName)
    {
        return false;
    }
    const size_t uiLength = strlen(pcName);
    if (uiLength > kMaxMagicBytes)
    {
        return false;
    }
    for (size_t i = 0; i < uiLength; ++i)
    {
        if ((unsigned char)pcName[i] >= 0x80)
        {
            return false;
        }
    }
    return true;
}

int ScriptCB_UiMagic(lua_State* L)
{
    RedInterfaceElement* pElement = 0;
    int iArg = 0;
    const char* pcName = lua_gettop(L) == 2 ? LuaHelper::CheckedString(L, 2) : 0;
    if (!MagicName(pcName) || lua_type(L, 1) != LUA_TLIGHTUSERDATA ||
        !Util_GetRedInterfaceElement(1, pElement, iArg, true) ||
        (!pElement->IsText() && !pElement->IsFlashyText()))
    {
        Refuse(sbLogMagic, "ScriptCB_UiMagic", "expected a text element and a magic name of at most 255 ASCII characters");
        lua_pushnil(L);
        return 1;
    }
    const RedTextElement* pText = (const RedTextElement*)pElement;
    UiSystem::UiMagicGlyph kGlyph;
    if (!UiSystem::MagicGlyph(pText->GetFont(), pcName, kGlyph))
    {
        lua_pushnil(L);
        return 1;
    }
    if (!kGlyph.bGlyph)
    {
        lua_pushboolean(L, 0);
        return 1;
    }
    if (!kGlyph.uiTexture)
    {
        const unsigned short ausChar[2] = { kGlyph.uChar, 0 };
        LuaHelper::PushString(ausChar);
        if (!kGlyph.ausText[0])
        {
            return 1;
        }
        LuaHelper::PushString(kGlyph.ausText);
        return 2;
    }
    const float fFit = (float)pText->GetTextHeight() / (float)(kGlyph.iBottom - kGlyph.iTop) * 1.2f;
    const float fScale = fFit < 1.0f ? fFit : 1.0f;
    const float fScaleX = fScale * pText->m_fScaleX;
    const float fScaleY = fScale * pText->m_fScaleY;
    lua_pushnumber(L, kGlyph.iLeft * fScaleX);
    lua_pushnumber(L, kGlyph.iTop * fScaleY);
    lua_pushnumber(L, kGlyph.iRight * fScaleX);
    lua_pushnumber(L, kGlyph.iBottom * fScaleY);
    lua_pushnumber(L, (int)(kGlyph.iWidth * fScaleX + 0.5f) + pText->m_iSpacing);
    char acTexture[16];
    _snprintf_s(acTexture, sizeof(acTexture), _TRUNCATE, "#%08x", kGlyph.uiTexture);
    lua_pushstring(L, acTexture);
    const unsigned short ausChar[2] = { kGlyph.uChar, 0 };
    LuaHelper::PushString(ausChar);
    return 7;
}

int ScriptCB_UiLive(lua_State* L)
{
    RedInterfaceElement* pElement = 0;
    int iArg = 0;
    if (lua_gettop(L) != 2 || lua_type(L, 1) != LUA_TLIGHTUSERDATA || lua_type(L, 2) != LUA_TBOOLEAN ||
        !Util_GetRedInterfaceElement(1, pElement, iArg, true))
    {
        LuaHelper::PushBool(Refuse(sbLogLive, "ScriptCB_UiLive", "expected an interface element and a boolean"));
        return 1;
    }
    if (pElement->IsGroup())
    {
        LuaHelper::PushBool(false);
        return 1;
    }
    pElement->SetMirrored(lua_toboolean(L, 2) != 0);
    LuaHelper::PushBool(true);
    return 1;
}

int ScriptCB_UiHold(lua_State* L)
{
    RedInterfaceElement* pElement = 0;
    int iArg = 0;
    if (lua_gettop(L) != 2 || lua_type(L, 1) != LUA_TLIGHTUSERDATA || lua_type(L, 2) != LUA_TBOOLEAN ||
        !Util_GetRedInterfaceElement(1, pElement, iArg, true))
    {
        LuaHelper::PushBool(Refuse(sbLogLive, "ScriptCB_UiHold", "expected an interface element and a boolean"));
        return 1;
    }
    pElement->SetHeld(lua_toboolean(L, 2) != 0);
    LuaHelper::PushBool(true);
    return 1;
}

bool sbLogGuiKeyName = false;

int ScriptCB_GetInputDevice(lua_State* L)
{
    switch (FLInputManager::GetMenuDevice())
    {
    case FLInputManager::MENU_DEVICE_PLAYSTATION:
        lua_pushstring(L, "playstation");
        break;
    case FLInputManager::MENU_DEVICE_XBOX:
        lua_pushstring(L, "xbox");
        break;
    default:
        lua_pushstring(L, "keyboard");
        break;
    }
    return 1;
}

int ScriptCB_GetGuiKeyName(lua_State* L)
{
    static const struct
    {
        const char* pcTag;
        int iGuiInput;
    } s_aTags[] =
    {
        { "accept", eGUIINPUT_Accept },
        { "back", eGUIINPUT_Back },
        { "misc1", eGUIINPUT_Misc1 },
        { "misc2", eGUIINPUT_Misc2 },
        { "select", eGUIINPUT_Select },
        { "start", eGUIINPUT_Start },
        { "l1", eGUIINPUT_LeftTrigger },
        { "r1", eGUIINPUT_RightTrigger },
    };
    const char* pcTag = lua_gettop(L) == 1 ? LuaHelper::CheckedString(L, 1) : 0;
    int iGuiInput = eGUIINPUT_NONE;
    for (unsigned int i = 0; pcTag && i < sizeof(s_aTags) / sizeof(s_aTags[0]); ++i)
    {
        if (strcmp(pcTag, s_aTags[i].pcTag) == 0)
        {
            iGuiInput = s_aTags[i].iGuiInput;
        }
    }
    if (iGuiInput == eGUIINPUT_NONE)
    {
        Refuse(sbLogGuiKeyName, "ScriptCB_GetGuiKeyName", "expected accept, back, misc1, misc2, select, start, l1 or r1");
        lua_pushnil(L);
        return 1;
    }
    unsigned short ausName[256];
    if (!FLInputManager::GetGuiKeyName(iGuiInput, ausName, 256))
    {
        lua_pushnil(L);
        return 1;
    }
    char acName[256];
    unsigned int i = 0;
    for (; ausName[i] && i < 255; ++i)
    {
        acName[i] = ausName[i] < 0x100 ? (char)ausName[i] : '?';
    }
    acName[i] = 0;
    lua_pushstring(L, acName);
    return 1;
}

bool sbHasNewPatch = false;

int ScriptCB_StartDNAS(lua_State*)
{
    return 0;
}

int ScriptCB_IsDNASDone(lua_State* L)
{
    lua_pushnumber(L, 1.0f);
    return 1;
}

int ScriptCB_GetDNASError(lua_State* L)
{
    const unsigned short usEmpty = 0;
    lua_pushlstring(L, (const char*)&usEmpty, sizeof(usEmpty));
    return 1;
}

int ScriptCB_CancelDNAS(lua_State*)
{
    return 0;
}

int ScriptCB_StartPS2PatchCheck(lua_State*)
{
    return 0;
}

int ScriptCB_IsPS2PatchCheckDone(lua_State* L)
{
    lua_pushnumber(L, -1.0f);
    return 1;
}

int ScriptCB_GetPS2PatchCheckError(lua_State* L)
{
    lua_pushstring(L, "");
    lua_pushnumber(L, 4.0f);
    return 2;
}

int ScriptCB_HasNewPatch(lua_State* L)
{
    lua_pushboolean(L, sbHasNewPatch);
    return 1;
}

int ScriptCB_SetHasNewPatch(lua_State*)
{
    sbHasNewPatch = true;
    return 0;
}

int ScriptCB_UpdateNetConfigs(lua_State* L)
{
    static const char* const s_apcFields[][2] =
    {
        { "IndexStr", "1" },
        { "ManufacturerStr", "" },
        { "DeviceStr", "" },
        { "CommentStr", "" },
        { "combostr", "Combination1" },
    };
    lua_pushstring(L, "ps2netconfig_listbox_contents");
    lua_newtable(L);
    lua_newtable(L);
    for (unsigned int i = 0; i < sizeof(s_apcFields) / sizeof(s_apcFields[0]); ++i)
    {
        lua_pushstring(L, s_apcFields[i][0]);
        lua_pushstring(L, s_apcFields[i][1]);
        lua_settable(L, -3);
    }
    lua_rawseti(L, -2, 1);
    lua_settable(L, LUA_GLOBALSINDEX);
    lua_pushboolean(L, false);
    lua_pushboolean(L, false);
    return 2;
}

int ScriptCB_NeedToSelectNetConfig(lua_State* L)
{
    lua_pushboolean(L, false);
    return 1;
}

int ScriptCB_ConnectUsingEntry(lua_State*)
{
    return 0;
}

int ScriptCB_GetConnectSocketsStatus(lua_State* L)
{
    lua_pushnumber(L, 1.0f);
    return 1;
}

int ScriptCB_CancelConnectSockets(lua_State* L)
{
    lua_pushboolean(L, false);
    return 1;
}

int ScriptCB_JumpToNTGUI(lua_State*)
{
    return 0;
}

int ScriptCB_GetUnusedControllerPort(lua_State* L)
{
    int iPort = 0;
    const unsigned int uiSlots = sizeof(RedInputManager::m_joysticks) / sizeof(RedInputManager::m_joysticks[0]);
    for (unsigned int uiPort = 0; iPort == 0 && uiPort < uiSlots; ++uiPort)
    {
        if (uiPort >= RedInputManager::GetNumJoystickPorts() || !RedInputManager::m_joysticks[uiPort].m_connected)
        {
            iPort = (int)uiPort + 1;
        }
    }
    lua_pushnumber(L, (float)iPort);
    return 1;
}

const int kMaxModEntries = 64;

int ScriptCB_GetModList(lua_State* L)
{
    static Mods::ModEntry sakEntries[kMaxModEntries];
    const int iCount = Mods::ListAll(sakEntries, kMaxModEntries);
    lua_newtable(L);
    for (int i = 0; i < iCount; ++i)
    {
        lua_newtable(L);
        lua_pushstring(L, "name");
        lua_pushstring(L, sakEntries[i].acName);
        lua_settable(L, -3);
        lua_pushstring(L, "enabled");
        lua_pushboolean(L, sakEntries[i].bEnabled);
        lua_settable(L, -3);
        lua_rawseti(L, -2, i + 1);
    }
    return 1;
}

int ScriptCB_SetModsEnabled(lua_State* L)
{
    if (lua_gettop(L) != 1 || lua_type(L, 1) != LUA_TTABLE)
    {
        LuaHelper::PushBool(Refuse(sbLogSetModsEnabled, "ScriptCB_SetModsEnabled", "expected a table"));
        return 1;
    }
    const int iCount = luaL_getn(L, 1);
    if (iCount < 0 || iCount > kMaxModEntries)
    {
        LuaHelper::PushBool(Refuse(sbLogSetModsEnabled, "ScriptCB_SetModsEnabled", "more than 64 entries"));
        return 1;
    }
    static char sacNames[kMaxModEntries][kMaxNameBytes + 1];
    static const char* sapcNames[kMaxModEntries];
    static bool sabEnabled[kMaxModEntries];
    for (int i = 0; i < iCount; ++i)
    {
        lua_rawgeti(L, 1, i + 1);
        if (lua_type(L, -1) != LUA_TTABLE)
        {
            lua_pop(L, 1);
            LuaHelper::PushBool(Refuse(sbLogSetModsEnabled, "ScriptCB_SetModsEnabled", "entry is not a table"));
            return 1;
        }
        lua_pushstring(L, "name");
        lua_gettable(L, -2);
        const char* pcName = LuaHelper::CheckedString(L, -1);
        if (!pcName || strlen(pcName) < 1 || strlen(pcName) > kMaxNameBytes)
        {
            lua_pop(L, 2);
            LuaHelper::PushBool(Refuse(sbLogSetModsEnabled, "ScriptCB_SetModsEnabled", "entry name is not a mod name"));
            return 1;
        }
        strcpy(sacNames[i], pcName);
        sapcNames[i] = sacNames[i];
        lua_pop(L, 1);
        lua_pushstring(L, "enabled");
        lua_gettable(L, -2);
        sabEnabled[i] = lua_toboolean(L, -1) != 0;
        lua_pop(L, 2);
    }
    LuaHelper::PushBool(Mods::WriteEnabled(sapcNames, sabEnabled, iCount));
    return 1;
}

const CallbackEntryT sUiCallbacks[] =
{
    { "ScriptCB_UiAvailable", ScriptCB_UiAvailable },
    { "ScriptCB_UiFrame", ScriptCB_UiFrame },
    { "ScriptCB_UiFontBaseline", ScriptCB_UiFontBaseline },
    { "ScriptCB_UiFontSpan", ScriptCB_UiFontSpan },
    { "ScriptCB_UiFaceInk", ScriptCB_UiFaceInk },
    { "ScriptCB_UiOpen", ScriptCB_UiOpen },
    { "ScriptCB_UiClose", ScriptCB_UiClose },
    { "ScriptCB_UiShow", ScriptCB_UiShow },
    { "ScriptCB_UiScroll", ScriptCB_UiScroll },
    { "ScriptCB_UiSet", ScriptCB_UiSet },
    { "ScriptCB_UiSetList", ScriptCB_UiSetList },
    { "ScriptCB_UiWritable", ScriptCB_UiWritable },
    { "ScriptCB_UiFocus", ScriptCB_UiFocus },
    { "ScriptCB_UiOwnInput", ScriptCB_UiOwnInput },
    { "ScriptCB_UiAcceptSide", ScriptCB_UiAcceptSide },
    { "ScriptCB_UiHeight", ScriptCB_UiHeight },
    { "ScriptCB_UiSelectOpen", ScriptCB_UiSelectOpen },
    { "ScriptCB_UiSelectIsOpen", ScriptCB_UiSelectIsOpen },
    { "ScriptCB_UiWrapText", ScriptCB_UiWrapText },
    { "ScriptCB_UiFlashyBg", ScriptCB_UiFlashyBg },
    { "ScriptCB_UiMagic", ScriptCB_UiMagic },
    { "ScriptCB_UiLive", ScriptCB_UiLive },
    { "ScriptCB_UiHold", ScriptCB_UiHold },
    { "ScriptCB_GetInputDevice", ScriptCB_GetInputDevice },
    { "ScriptCB_GetGuiKeyName", ScriptCB_GetGuiKeyName },
    { "ScriptCB_StartDNAS", ScriptCB_StartDNAS },
    { "ScriptCB_IsDNASDone", ScriptCB_IsDNASDone },
    { "ScriptCB_GetDNASError", ScriptCB_GetDNASError },
    { "ScriptCB_CancelDNAS", ScriptCB_CancelDNAS },
    { "ScriptCB_StartPS2PatchCheck", ScriptCB_StartPS2PatchCheck },
    { "ScriptCB_IsPS2PatchCheckDone", ScriptCB_IsPS2PatchCheckDone },
    { "ScriptCB_GetPS2PatchCheckError", ScriptCB_GetPS2PatchCheckError },
    { "ScriptCB_HasNewPatch", ScriptCB_HasNewPatch },
    { "ScriptCB_SetHasNewPatch", ScriptCB_SetHasNewPatch },
    { "ScriptCB_UpdateNetConfigs", ScriptCB_UpdateNetConfigs },
    { "ScriptCB_NeedToSelectNetConfig", ScriptCB_NeedToSelectNetConfig },
    { "ScriptCB_ConnectUsingEntry", ScriptCB_ConnectUsingEntry },
    { "ScriptCB_GetConnectSocketsStatus", ScriptCB_GetConnectSocketsStatus },
    { "ScriptCB_CancelConnectSockets", ScriptCB_CancelConnectSockets },
    { "ScriptCB_JumpToNTGUI", ScriptCB_JumpToNTGUI },
    { "ScriptCB_GetUnusedControllerPort", ScriptCB_GetUnusedControllerPort },
    { "ScriptCB_GetModList", ScriptCB_GetModList },
    { "ScriptCB_SetModsEnabled", ScriptCB_SetModsEnabled },
};

}

void InitUi()
{
    for (unsigned int i = 0; i < sizeof(sUiCallbacks) / sizeof(sUiCallbacks[0]); ++i)
    {
        LuaHelper::Register(sUiCallbacks[i].pcName, sUiCallbacks[i].pfnCallback, 0);
    }
}

}
