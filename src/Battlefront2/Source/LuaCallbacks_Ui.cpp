#include <stdio.h>
#include <string.h>

#include "LuaCallbacks_Ui.h"
#include "LuaCallbacks_IFace.h"
#include "LuaHelper.h"
#include "LuaWideString.h"
#include "UiSystem.h"
#include "LuaFL/include/lauxlib.h"
#include "RedEngineFL/Interface/RedInterfaceElement.h"
#include "RedEngineFL/Graphics/PC/pcRedTexture.h"
#include "RedEngineFL/Interface/RedFont.h"
#include "RedEngineFL/Interface/RedInterfaceScreen.h"
#include "RedEngineFL/Interface/RedTextElement.h"
#include "RedEngineFL/Util/RedLog.h"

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

const char* CheckedString(lua_State* L, int iIndex)
{
    if (lua_type(L, iIndex) != LUA_TSTRING)
    {
        return 0;
    }
    const char* pcValue = lua_tostring(L, iIndex);
    if (!pcValue || strlen(pcValue) != lua_strlen(L, iIndex))
    {
        return 0;
    }
    return pcValue;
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
        const char* pcKey = CheckedString(L, -2);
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
bool sbLogSet = false;
bool sbLogSetList = false;
bool sbLogSetListRecord = false;
bool sbLogSetListLong = false;
bool sbLogSetListStore = false;
bool sbLogMagic = false;
bool sbLogFrame = false;
bool sbLogLive = false;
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
    return 5;
}

int ScriptCB_UiOpen(lua_State* L)
{
    const char* const pcFunc = "ScriptCB_UiOpen";
    const int iTop = lua_gettop(L);
    const char* pcDoc = iTop >= 2 ? CheckedString(L, 1) : 0;
    const char* pcTable = iTop >= 2 ? CheckedString(L, 2) : 0;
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

int ScriptCB_UiSet(lua_State* L)
{
    const char* const pcFunc = "ScriptCB_UiSet";
    int iHandle = 0;
    const char* pcKey = lua_gettop(L) >= 2 ? CheckedString(L, 2) : 0;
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
    const char* pcKey = lua_gettop(L) >= 3 ? CheckedString(L, 2) : 0;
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
        LuaHelper::PushBool(Refuse(sbLogSetListLong, pcFunc, "a list may hold at most 64 records"));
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

bool MagicTexture(const RedTexture* pTexture)
{
    const CustomFontData& kData = RedFont::GetMagicCharFontData();
    for (unsigned int i = 0; kData.textureHashes_ && i < kData.numTextures_; ++i)
    {
        if (kData.textureHashes_[i] == pTexture->GetName())
        {
            return true;
        }
    }
    return false;
}

int ScriptCB_UiMagic(lua_State* L)
{
    RedInterfaceElement* pElement = 0;
    int iArg = 0;
    const char* pcName = lua_gettop(L) == 2 ? CheckedString(L, 2) : 0;
    if (!MagicName(pcName) || lua_type(L, 1) != LUA_TLIGHTUSERDATA ||
        !Util_GetRedInterfaceElement(1, pElement, iArg, true) ||
        (!pElement->IsText() && !pElement->IsFlashyText()))
    {
        Refuse(sbLogMagic, "ScriptCB_UiMagic", "expected a text element and a magic name of at most 255 ASCII characters");
        lua_pushnil(L);
        return 1;
    }
    const RedTextElement* pText = (const RedTextElement*)pElement;
    const RedFont* pFont = pText->GetFont();
    const unsigned short uChar = RedTextElement::FindMagicChar(pcName);
    if (!pFont || !uChar)
    {
        lua_pushnil(L);
        return 1;
    }
    const RedFont::Glyph* pGlyph = pFont->FindGlyph(uChar);
    if (!pGlyph)
    {
        lua_pushboolean(L, 0);
        return 1;
    }
    const RedTexture* pTexture = pFont->GetTexture(pGlyph->texnum);
    if (!pTexture || !MagicTexture(pTexture) || pGlyph->bottom <= pGlyph->top)
    {
        const unsigned short ausChar[2] = { uChar, 0 };
        LuaHelper::PushString(ausChar);
        return 1;
    }
    const float fFit = (float)pText->GetTextHeight() / (float)(pGlyph->bottom - pGlyph->top) * 1.2f;
    const float fScale = fFit < 1.0f ? fFit : 1.0f;
    const float fScaleX = fScale * pText->m_fScaleX;
    const float fScaleY = fScale * pText->m_fScaleY;
    lua_pushnumber(L, pGlyph->left * fScaleX);
    lua_pushnumber(L, pGlyph->top * fScaleY);
    lua_pushnumber(L, pGlyph->right * fScaleX);
    lua_pushnumber(L, pGlyph->bottom * fScaleY);
    lua_pushnumber(L, (int)(pGlyph->width * fScaleX + 0.5f) + pText->m_iSpacing);
    char acTexture[16];
    _snprintf_s(acTexture, sizeof(acTexture), _TRUNCATE, "#%08x", pTexture->GetName());
    lua_pushstring(L, acTexture);
    return 6;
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

const CallbackEntryT sUiCallbacks[] =
{
    { "ScriptCB_UiAvailable", ScriptCB_UiAvailable },
    { "ScriptCB_UiFrame", ScriptCB_UiFrame },
    { "ScriptCB_UiOpen", ScriptCB_UiOpen },
    { "ScriptCB_UiClose", ScriptCB_UiClose },
    { "ScriptCB_UiShow", ScriptCB_UiShow },
    { "ScriptCB_UiSet", ScriptCB_UiSet },
    { "ScriptCB_UiSetList", ScriptCB_UiSetList },
    { "ScriptCB_UiWrapText", ScriptCB_UiWrapText },
    { "ScriptCB_UiMagic", ScriptCB_UiMagic },
    { "ScriptCB_UiLive", ScriptCB_UiLive },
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
