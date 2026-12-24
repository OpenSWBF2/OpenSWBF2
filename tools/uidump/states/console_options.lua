print("console_options platform=" .. tostring(ScriptCB_GetPlatform()) .. " gPlatformStr=" .. tostring(gPlatformStr))

ScriptCB_IsLoggedIn = function() return nil end
ScriptCB_GetLoginName = function() return "UiDumpPlayer" end
ScriptCB_StartLogin = function(nick, email, password, bCreate) print("co StartLogin refused") end
ScriptCB_IsLoginDone = function() return 0 end
ScriptCB_CancelLogin = function() end

function gUiDumpOpt_Str(u)
    if(not u) then
        return "nil"
    end
    return tostring(ScriptCB_ununicode(u))
end

gUiDumpOpt_Cur = "ifs_attract"
gUiDumpOpt_Screens = { "ifs_attract", "ifs_main", "ifs_opt_top", "ifs_opt_general", "ifs_opt_pcvideo", "ifs_opt_sound",
    "ifs_opt_contmode", "ifs_opt_pccontrols", "ifs_opt_mods", "ifs_opt_modsettings", "ifs_opt_modsettings_page",
    "ifs_mpgs_login" }
local i
for i = 1, table.getn(gUiDumpOpt_Screens) do
    local Name = gUiDumpOpt_Screens[i]
    local fnEnter = _G[Name].Enter
    _G[Name].Enter = function(this, bFwd)
        fnEnter(this, bFwd)
        gUiDumpOpt_Cur = Name
        print("co enter " .. Name .. " fwd=" .. tostring(bFwd))
    end
end

gUiDumpOpt_Popups = 0
gUiDumpOpt_OkActivate = Popup_Ok.fnActivate
Popup_Ok.fnActivate = function(this, vis)
    gUiDumpOpt_OkActivate(this, vis)
    if(vis) then
        gUiDumpOpt_Popups = gUiDumpOpt_Popups + 1
        print("co popup_ok " .. gUiDumpOpt_Popups)
    end
end
gUiDumpOpt_SetTitleUStr = gPopup_fnSetTitleUStr
gPopup_fnSetTitleUStr = function(this, u)
    print("co popup text " .. gUiDumpOpt_Str(u))
    return gUiDumpOpt_SetTitleUStr(this, u)
end
gUiDumpOpt_SetTitleStr = gPopup_fnSetTitleStr
gPopup_fnSetTitleStr = function(this, s)
    print("co popup text " .. gUiDumpOpt_Str(ScriptCB_getlocalizestr(s)))
    return gUiDumpOpt_SetTitleStr(this, s)
end

function gUiDumpOpt_Rows(Screen)
    local Rows = _G[Screen].Rows or {}
    local i
    for i = 1, table.getn(Rows) do
        local Id = (Rows[i].e and Rows[i].e.id) or Rows[i].kind or "row"
        print("co row " .. Screen .. " " .. i .. " " .. Id .. " = " .. gUiDumpOpt_Str(Rows[i].ustr))
    end
end

function gUiDumpOpt_Find(Screen, fnMatch)
    local Rows = _G[Screen].Rows or {}
    local i
    for i = 1, table.getn(Rows) do
        if(fnMatch(Rows[i])) then
            return i
        end
    end
    return nil
end

function gUiDumpOpt_Select(Screen, Idx)
    local Layout = _G[_G[Screen].LayoutName]
    Layout.SelectedIdx = Idx
    Layout.CursorIdx = Idx
end

function gUiDumpOpt_Top(Tag)
    ifs_opt_top.CurButton = Tag
    ifs_opt_top:Input_Accept()
end

function gUiDumpOpt_Back(Name)
    _G[Name]:Input_Back()
end

function gUiDumpOpt_ModRow(Name)
    return gUiDumpOpt_Find("ifs_opt_mods", function(Row) return Row.name == Name end)
end

function gUiDumpOpt_FlipMod(Name)
    gUiDumpOpt_Select("ifs_opt_mods", gUiDumpOpt_ModRow(Name))
    ifs_opt_mods:Input_Accept()
    gUiDumpOpt_Rows("ifs_opt_mods")
end

function gUiDumpOpt_Mods()
    local Mods = ScriptCB_GetModList()
    local i
    local s = ""
    for i = 1, table.getn(Mods) do
        s = s .. " " .. Mods[i].name .. "=" .. tostring(Mods[i].enabled)
    end
    return s
end

gUiDumpOpt_HudScale = nil
gUiDumpOpt_TestValue = nil

gUiDumpOpt_Walk = {
    { "ifs_attract", function() ScriptCB_PushScreen("ifs_main") end },
    { "ifs_main", function() print("co mods at start" .. gUiDumpOpt_Mods()) print("co save failed text " .. gUiDumpOpt_Str(ScriptCB_getlocalizestr(ifs_saveop.PlatformBaseStr .. ".save16"))) ifs_main.CurButton = "opts" ifs_main:Input_Accept() end },
    { "ifs_opt_top", function()
        local Rows = ifs_opt_top_vbutton_layout.buttonlist
        local i
        for i = 1, table.getn(Rows) do
            local Tag = Rows[i].tag
            print("co top " .. i .. " " .. Tag .. " hidden=" .. tostring(ifs_opt_top.buttons[Tag].hidden) .. " text=" .. gUiDumpOpt_Str(ScriptCB_getlocalizestr(Rows[i].string, 1) or ScriptCB_tounicode(Rows[i].string)))
        end
        gUiDumpOpt_Top("general")
    end },
    { "ifs_opt_general", function() gUiDumpOpt_Back("ifs_opt_general") end },
    { "ifs_opt_top", function() gUiDumpOpt_Top("pcvideo") end },
    { "ifs_opt_pcvideo", function()
        gUiDumpOpt_Rows("ifs_opt_pcvideo")
        gUiDumpOpt_Select("ifs_opt_pcvideo", gUiDumpOpt_Find("ifs_opt_pcvideo", function(Row) return Row.e and Row.e.id == "Core.HudScale" end))
        print("co hudscale before " .. tostring(Settings.Get("Core.HudScale")))
        ifs_opt_pcvideo:Input_GeneralRight()
        gUiDumpOpt_HudScale = Settings.Get("Core.HudScale")
        print("co hudscale set " .. tostring(gUiDumpOpt_HudScale))
        gUiDumpOpt_Back("ifs_opt_pcvideo")
    end },
    { "ifs_opt_top", function()
        print("co hudscale after back " .. tostring(Settings.Get("Core.HudScale")) .. " expect " .. tostring(gUiDumpOpt_HudScale))
        gUiDumpOpt_Top("sound")
    end },
    { "ifs_opt_sound", function() gUiDumpOpt_Back("ifs_opt_sound") end },
    { "ifs_opt_top", function() gUiDumpOpt_Top("cveh") end },
    { "ifs_opt_contmode", function() gUiDumpOpt_Back("ifs_opt_contmode") end },
    { "ifs_opt_top", function() gUiDumpOpt_Top("pccontrols") end },
    { "ifs_opt_pccontrols", function()
        gUiDumpOpt_Rows("ifs_opt_pccontrols")
        gUiDumpOpt_Select("ifs_opt_pccontrols", 1)
        ifs_opt_pccontrols:Input_GeneralRight()
        print("co control mode " .. tostring(ScriptCB_GetControlMode()) .. " " .. gUiDumpOpt_Str(ifs_opt_pccontrols.Rows[1].ustr))
        ifs_opt_pccontrols:Input_GeneralLeft()
        print("co control mode " .. tostring(ScriptCB_GetControlMode()))
        gUiDumpOpt_Select("ifs_opt_pccontrols", gUiDumpOpt_Find("ifs_opt_pccontrols", function(Row) return Row.e and Row.e.id == "Core.MouseSensitivity" end))
        print("co mousesens before " .. tostring(Settings.Get("Core.MouseSensitivity")))
        ifs_opt_pccontrols:Input_GeneralRight()
        print("co mousesens set " .. tostring(Settings.Get("Core.MouseSensitivity")))
        local iJoy = gUiDumpOpt_Find("ifs_opt_pccontrols", function(Row) return Row.e and Row.e.id == "Core.JoySensitivityX" end)
        gUiDumpOpt_Select("ifs_opt_pccontrols", iJoy)
        ifs_opt_pccontrols:Input_GeneralRight()
        print("co joysens set " .. tostring(Settings.Get("Core.JoySensitivityX")) .. " " .. tostring(Settings.Get("Core.JoySensitivityY")))
        gMouseOverHorz = { iRow = iJoy - (ifs_opt_pccontrols_layout.FirstShownIdx or 1) + 1, fHitX = 0.2 }
        ifs_opt_pccontrols:Input_Accept()
        gMouseOverHorz = nil
        print("co joysens click " .. tostring(Settings.Get("Core.JoySensitivityX")) .. " " .. tostring(Settings.Get("Core.JoySensitivityY")))
        gUiDumpOpt_Select("ifs_opt_pccontrols", gUiDumpOpt_Find("ifs_opt_pccontrols", function(Row) return Row.kind == "bind" end))
        ifs_opt_pccontrols:Input_Accept()
        print("co bind popup active=" .. tostring(gPopup_fnIsActive(ifs_opt_pccontrols_Popup_KeyPress)) .. " bind=" .. tostring(ifs_opt_pccontrols_iBind))
    end },
    { "ifs_opt_pccontrols", function()
        print("co bind popup still open, closing")
        ScriptCB_EnableCursor(true)
        gPopup_fnInput_Back(ifs_opt_pccontrols_Popup_KeyPress)
        gUiDumpOpt_Back("ifs_opt_pccontrols")
    end },
    { "ifs_opt_top", function() gUiDumpOpt_Top("mods") end },
    { "ifs_opt_mods", function()
        gUiDumpOpt_Rows("ifs_opt_mods")
        gUiDumpOpt_FlipMod("RmlUi")
        gUiDumpOpt_Back("ifs_opt_mods")
        print("co mods after back" .. gUiDumpOpt_Mods())
    end },
    { "ifs_opt_mods", function()
        print("co popup accept")
        Popup_Ok:Input_Accept(0)
    end },
    { "ifs_opt_top", function() gUiDumpOpt_Top("mods") end },
    { "ifs_opt_mods", function()
        gUiDumpOpt_Rows("ifs_opt_mods")
        gUiDumpOpt_FlipMod("RmlUi")
        gUiDumpOpt_Back("ifs_opt_mods")
        print("co mods after back" .. gUiDumpOpt_Mods())
    end },
    { "ifs_opt_mods", function()
        Popup_Ok:Input_Accept(0)
    end },
    { "ifs_opt_top", function()
        print("co popups " .. gUiDumpOpt_Popups .. " expect 2")
        if(ifs_opt_top.buttons.modsettings.hidden) then
            print("co modsettings hidden")
            gUiDumpOpt_Top("galaxylogin")
        else
            gUiDumpOpt_Top("modsettings")
        end
    end },
    { "ifs_opt_modsettings", ms = 1, function()
        ifs_opt_modsettings.CurButton = "owner1"
        ifs_opt_modsettings:Input_Accept()
    end },
    { "ifs_opt_modsettings_page", ms = 1, function()
        gUiDumpOpt_Rows("ifs_opt_modsettings_page")
        local Idx = gUiDumpOpt_Find("ifs_opt_modsettings_page", function(Row) return Row.e and Row.e.type == "slider" end)
        local Id = ifs_opt_modsettings_page.Rows[Idx].e.id
        gUiDumpOpt_Select("ifs_opt_modsettings_page", Idx)
        print("co modsetting before " .. Id .. " " .. tostring(Settings.Get(Id)))
        ifs_opt_modsettings_page:Input_GeneralRight()
        gUiDumpOpt_TestValue = Settings.Get(Id)
        print("co modsetting set " .. tostring(gUiDumpOpt_TestValue))
        Idx = gUiDumpOpt_Find("ifs_opt_modsettings_page", function(Row) return Row.e and Row.e.type == "switch" end)
        if(Idx) then
            gUiDumpOpt_Select("ifs_opt_modsettings_page", Idx)
            ifs_opt_modsettings_page:Input_Accept()
            print("co modsetting switch " .. ifs_opt_modsettings_page.Rows[Idx].e.id .. " " .. tostring(Settings.Get(ifs_opt_modsettings_page.Rows[Idx].e.id)))
        end
        gUiDumpOpt_Back("ifs_opt_modsettings_page")
        print("co modsetting after back " .. tostring(Settings.Get(Id)) .. " expect " .. tostring(gUiDumpOpt_TestValue))
    end },
    { "ifs_opt_modsettings", ms = 1, function() gUiDumpOpt_Back("ifs_opt_modsettings") end },
    { "ifs_opt_top", ms = 1, function() gUiDumpOpt_Top("galaxylogin") end },
    { "ifs_mpgs_login", function()
        print("co login bFromOptions=" .. tostring(ifs_mpgs_login.bFromOptions) .. " popup=" .. tostring(ScriptCB_IsPopupOpen()))
        gUiDumpOpt_Back("ifs_mpgs_login")
    end },
    { "ifs_opt_top", function()
        print("co back from login on ifs_opt_top bFromOptions=" .. tostring(ifs_mpgs_login.bFromOptions) .. " popup=" .. tostring(ScriptCB_IsPopupOpen()))
        ScriptCB_PopScreen()
    end },
    { "ifs_main", function() ScriptCB_PopScreen() end },
}

gUiDumpOpt_Step = 1
gUiDumpOpt_Wait = 0
gUiDumpOpt_Updates = 0

gUiDump_fnReady = function()
    gUiDumpOpt_Updates = gUiDumpOpt_Updates + 1
    local Step = gUiDumpOpt_Walk[gUiDumpOpt_Step]
    if(not Step) then
        if(gUiDumpOpt_Cur == "ifs_attract") then
            print("co walk done updates=" .. gUiDumpOpt_Updates)
            return true
        end
        return false
    end
    if(Step.ms and ifs_opt_top.buttons.modsettings.hidden) then
        gUiDumpOpt_Step = gUiDumpOpt_Step + 1
        return false
    end
    if(math.mod(gUiDumpOpt_Updates, 1000) == 0) then
        print("co waiting step " .. gUiDumpOpt_Step .. " for " .. Step[1] .. " cur=" .. tostring(gUiDumpOpt_Cur) .. " movietrans=" .. tostring(ScriptCB_IsScreenInStack("ifs_movietrans")))
    end
    if(gUiDumpOpt_Cur ~= Step[1]) then
        gUiDumpOpt_Wait = 0
        return false
    end
    gUiDumpOpt_Wait = gUiDumpOpt_Wait + 1
    if(gUiDumpOpt_Wait < 5) then
        return false
    end
    gUiDumpOpt_Wait = 0
    print("co step " .. gUiDumpOpt_Step .. " on " .. Step[1] .. " updates=" .. gUiDumpOpt_Updates)
    gUiDumpOpt_Step = gUiDumpOpt_Step + 1
    Step[2]()
    return false
end
