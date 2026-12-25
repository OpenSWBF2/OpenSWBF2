print("console_p79 platform=" .. tostring(ScriptCB_GetPlatform()) .. " gPlatformStr=" .. tostring(gPlatformStr))

ifs_freeform_main.PlayVoice = function(this, name) end
ifs_freeform_main.PromptSave = function(this, force) return false end
ifs_campaign_main.PlayVoice = function(this, name) end
ifs_campaign_main.PromptSave = function(this, force) return false end
ScriptCB_EnterMission = function()
    if(not gUiDump79_EnterRefused) then
        gUiDump79_EnterRefused = 1
        print("UiDump state EnterMission refused")
    end
end
ScriptCB_LaunchDemo = function(m) print("UiDump state LaunchDemo refused", m) end

gUiDump79_PushScreen = ScriptCB_PushScreen
gUiDump79_Hold = {
    ifs_freeform_main = 1, ifs_freeform_battle_mode = 1, ifs_mp_main = 1, ifs_mp_maptype = 1,
    ifs_mpps2_dnas = 1, ifs_mpps2_patch = 1,
}

gUiDump79_ShouldCheckDNAS = ScriptCB_ShouldCheckDNAS
gUiDump79_HasSeenEula = ScriptCB_HasSeenDNASEULA
gUiDump79_IsDNASDone = ScriptCB_IsDNASDone
gUiDump79_GetDNASError = ScriptCB_GetDNASError
gUiDump79_IsPatchDone = ScriptCB_IsPS2PatchCheckDone
gUiDump79_Unlock = ScriptCB_UnlockUnlockable
gUiDump79_DnasVisit = 0

print("console_p79 ifs_kb=" .. tostring(ifs_kb) .. " ScriptCB_GetKeyInput=" .. tostring(ScriptCB_GetKeyInput))

gUiDump79_fnBeforeB = function(screen)
    if(screen == "ifs_mp_main") then
        gOnlineServiceStr = "GameSpy"
    end
    if(screen == "ifs_mpps2_dnas") then
        gUiDump79_DnasVisit = gUiDump79_DnasVisit + 1
        local fail = gUiDump79_DnasVisit > 1
        ScriptCB_HasSeenDNASEULA = function() return 1 end
        ScriptCB_ShouldCheckDNAS = function() return 1 end
        ScriptCB_IsDNASDone = function() return fail and -1 or 0 end
        ScriptCB_GetDNASError = function() return ScriptCB_tounicode("UiDump DNAS error line") end
    end
    if(screen == "ifs_mpps2_patch") then
        ScriptCB_IsPS2PatchCheckDone = function() return 0 end
    end
    if(screen == "ifs_viewtutorial") then
        ifs_viewtutorial.curItem = ifs_tutorials_vbutton_layout.buttonlist[1]
    end
    if(screen == "ifs_viewunlockable") then
        ifs_viewunlockable.curItem = ifs_unlockables_vbutton_layout.buttonlist[1]
    end
    if(screen == "ifs_dounlock") then
        ScriptCB_UnlockUnlockable = function(n) print("UiDump state UnlockUnlockable refused", n) end
        ifs_dounlock.unlockNum = 1
    end
end

gUiDump79_fnAfterB = function(screen)
    ScriptCB_HasSeenDNASEULA = gUiDump79_HasSeenEula
    ScriptCB_ShouldCheckDNAS = gUiDump79_ShouldCheckDNAS
    ScriptCB_IsDNASDone = gUiDump79_IsDNASDone
    ScriptCB_GetDNASError = gUiDump79_GetDNASError
    ScriptCB_IsPS2PatchCheckDone = gUiDump79_IsPatchDone
    ScriptCB_UnlockUnlockable = gUiDump79_Unlock
end

gUiDump79_NumControllers = ScriptCB_GetNumControllers
gUiDump79_StartVisit = 0
gUiDump79_StartSteps = {
    [3] = { {"wait", 1500} },
}
gUiDump79_LegalSteps = { {"wait", 100}, {"shot", "legal_a"}, {"wait", 21}, {"shot", "legal_b"}, {"wait", 17},
    {"shot", "legal_c"} }
gUiDump79_CreditSteps = { {"wait", 60}, {"shot", "roll_a"}, {"wait", 300}, {"shot", "roll_b"} }

gUiDump79_fnBeforeC = function(screen)
    gUiDumpSteps = gUiDumpSteps or {}
    if(screen == "ifs_credits") then
        gUiDumpSteps.ifs_credits = gUiDump79_CreditSteps
    end
    if(screen == "ifs_legal") then
        gUiDumpSteps.ifs_legal = gUiDump79_LegalSteps
        print("console_p79 legal page " .. tostring(ifs_legal.iOnPage) .. " timer " .. tostring(ifs_legal.Timer))
    end
    if(screen ~= "ifs_start") then
        return
    end
    gUiDump79_StartVisit = gUiDump79_StartVisit + 1
    local n = gUiDump79_StartVisit
    gUiDumpSteps.ifs_start = gUiDump79_StartSteps[n]
    if(n == 2) then
        ScriptCB_GetNumControllers = function() return 0 end
        ifs_movietrans_PushScreen(ifs_boot)
    elseif(n == 3) then
        ScriptCB_GetNumControllers = gUiDump79_NumControllers
        gMovieAttractMode = 1
    end
end

gUiDump79_fnAfterC = function(screen)
    if(screen ~= "ifs_start" or gUiDump79_StartVisit ~= 3) then
        return
    end
    gMovieAttractMode = nil
    if(gCurScreenTable == ifs_attract) then
        ifs_attract_fnStopAndReturn(ifs_attract)
    end
end

gUiDump79_MovieTrans = ifs_movietrans_PushScreen
gUiDump79_ProfileName = ScriptCB_GetCurrentProfileName
gUiDump79_Profile = nil
gUiDump79_LoginVisit = 0
gUiDump79_SplitVisit = 0
gUiDump79_KbVisit = 0

ScriptCB_GetCurrentProfileName = function()
    if(gUiDump79_Profile) then
        return gUiDump79_Profile
    end
    return gUiDump79_ProfileName()
end

gUiDump79_Reget = ifs_login_fnRegetListbox
ifs_login_fnRegetListbox = function(this)
    gUiDump79_Reget(this)
    local n = table.getn(ifs_login_listbox_contents)
    if(gUiDump79_LoginVisit == 2 and n > 0) then
        ifs_login_listbox_layout.FirstShownIdx = math.max(n + 1 - ifs_login_listbox_layout.showcount, 1)
        ifs_login_SetHilight(this, n)
    elseif(gUiDump79_LoginVisit == 3) then
        ifs_login_SetHilight(this, nil)
    end
end

gUiDump79_SplitEnter = ifs_split_profile.Enter
ifs_split_profile.Enter = function(this, bFwd)
    local bLoaded = this.bFromLoadFileList
    gUiDump79_SplitEnter(this, bFwd)
    if(gUiDump79_SplitVisit == 2 and bLoaded and this.Mode[1] == 2 and this.Mode[2] == 0) then
        this:Input_Start(1)
        local i
        for i = 1, 4 do
            this:Input_GeneralDown(1)
        end
        print("console_p79 split pane 2 mode " .. tostring(this.Mode[2]))
    end
end

gUiDump79_KbEnter = ifs_vkeyboard.Enter
ifs_vkeyboard.Enter = function(this, bFwd)
    gUiDump79_KbEnter(this, bFwd)
    if(gUiDump79_KbVisit == 2) then
        this:Input_Misc2()
        this.CursorX = 2
        this.CursorY = 3
        IFS_VKeyboard_MoveCursor(this)
    elseif(gUiDump79_KbVisit == 3) then
        this.CursorX = 7
        this.CursorY = 1
        IFS_VKeyboard_MoveCursor(this)
    end
end

gUiDump79_fnBeforeD = function(screen)
    if(screen == "ifs_login") then
        gUiDump79_LoginVisit = gUiDump79_LoginVisit + 1
    end
    if(screen == "ifs_saveop") then
        ifs_saveop.doOp = "LoadFileList"
        ifs_saveop.OnSuccess = function() print("console_p79 saveop LoadFileList success") end
        ifs_saveop.OnCancel = function() print("console_p79 saveop LoadFileList cancel") end
    end
    if(screen == "ifs_split_profile") then
        gUiDump79_SplitVisit = gUiDump79_SplitVisit + 1
        ScriptCB_GetLoginList("gUiDump79_Profiles")
        if(gUiDump79_Profiles[1]) then
            gUiDump79_Profile = gUiDump79_Profiles[1].showstr
        end
    end
    if(screen == "ifs_split_map") then
        ifs_movietrans_PushScreen = function(t) print("console_p79 held push ifs_split_map") end
    end
    if(screen == "ifs_vkeyboard") then
        gUiDump79_KbVisit = gUiDump79_KbVisit + 1
        local n = gUiDump79_KbVisit
        vkeyboard_specs.fnDone = function() print("console_p79 vkeyboard done " .. tostring(ifs_vkeyboard.WorkString)) end
        vkeyboard_specs.fnIsOk = function() return 1 end
        ifs_vkeyboard.CurString = ScriptCB_tounicode(n == 1 and "" or "Zed12")
        ifs_vkeyboard.bCursorOnLetters = 1
        IFText_fnSetString(ifs_vkeyboard.title, "ifs.vkeyboard.title_login")
    end
end

gUiDump79_fnAfterD = function(screen)
    gUiDump79_Profile = nil
    ifs_movietrans_PushScreen = gUiDump79_MovieTrans
end

gUiDump79_MsVisit = 0
gUiDump79_IoVisit = 0
gUiDump79_BrVisit = 0
gUiDump79_SetMissionNames = ScriptCB_SetMissionNames
gUiDump79_SetTeamNames = ScriptCB_SetTeamNames

ScriptCB_SetMissionNames = function(list, bRandom)
    local s = ""
    if(type(list) == "table") then
        local i
        for i = 1, table.getn(list) do
            s = s .. " " .. tostring(list[i].Map) .. "/" .. tostring(list[i].SideChar)
        end
    else
        s = " " .. tostring(list)
    end
    print("console_p79 SetMissionNames" .. s .. " random=" .. tostring(bRandom))
    gUiDump79_SetMissionNames(list, bRandom)
end

ScriptCB_SetTeamNames = function(a, b)
    print("console_p79 SetTeamNames " .. (a and ScriptCB_ununicode(a) or "nil") .. " " .. (b and ScriptCB_ununicode(b) or "nil"))
    gUiDump79_SetTeamNames(a, b)
end

function gUiDump79_fnMsPick(this, nMap, nMode, nEra)
    local i
    SetCurButton("add")
    this:Input_Accept()
    for i = 1, nMap do
        this:Input_GeneralDown()
    end
    this:Input_Accept()
    for i = 1, nMode do
        this:Input_GeneralDown()
    end
    this:Input_Accept()
    for i = 1, nEra do
        this:Input_GeneralDown()
    end
    this:Input_Accept()
end

gUiDump79_MsEnter = ifs_missionselect.Enter
ifs_missionselect.Enter = function(this, bFwd)
    gUiDump79_MsEnter(this, bFwd)
    local n = gUiDump79_MsVisit
    local i
    if(n == 2) then
        SetCurButton("add")
        this:Input_Accept()
        for i = 1, 20 do
            this:Input_GeneralDown()
        end
    elseif(n == 3) then
        SetCurButton("add")
        this:Input_Accept()
        this:Input_Accept()
        this:Input_GeneralDown()
    elseif(n == 4) then
        SetCurButton("add")
        this:Input_Accept()
        this:Input_Accept()
        this:Input_Accept()
    elseif(n == 5) then
        gUiDump79_fnMsPick(this, 1, 1, 0)
        gUiDump79_fnMsPick(this, 2, 0, 1)
    elseif(n == 6) then
        SetCurButton("remove")
        this:Input_Accept()
        this:Input_GeneralDown()
    elseif(n == 7) then
        this.fnDone = ifs_instant_fnSelectDone
        this.fnCancel = ifs_instant_fnSelectCancel
        SetCurButton("launch")
        this:Input_Accept()
    end
    print("console_p79 missionselect visit " .. n .. " state " .. tostring(this.iState) .. " button " ..
        tostring(this.CurButton) .. " playlist " .. table.getn(gPickedMapList))
end

gUiDump79_IoEnter = ifs_instant_options.Enter
ifs_instant_options.Enter = function(this, bFwd)
    gUiDump79_IoEnter(this, bFwd)
    if(gUiDump79_IoVisit == 2) then
        local i
        for i = 1, table.getn(this.CurTags) do
            this:Input_GeneralDown()
        end
        this:Input_GeneralRight()
        IFObj_fnSetVis(this.Helptext_Password, 1)
    end
end

gUiDump79_BrEnter = ifs_sp_briefing.Enter
ifs_sp_briefing.Enter = function(this, bFwd)
    gUiDump79_BrEnter(this, bFwd)
    if(gUiDump79_BrVisit == 2) then
        local i
        for i = 1, 9 do
            this:Input_GeneralDown()
        end
    end
end

gUiDump79_fnBeforeE = function(screen)
    if(screen == "ifs_missionselect") then
        gUiDump79_MsVisit = gUiDump79_MsVisit + 1
    end
    if(screen == "ifs_instant_options") then
        gUiDump79_IoVisit = gUiDump79_IoVisit + 1
        ifs_instant_options_SetOptionGroup(gUiDump79_IoVisit == 1 and "global" or "host")
    end
    if(screen == "ifs_sp_briefing") then
        gUiDump79_BrVisit = gUiDump79_BrVisit + 1
    end
end

gUiDump79_GcHold = {
    ifs_freeform_fleet = 1, ifs_freeform_focus = 1, ifs_freeform_summary = 1, ifs_freeform_result = 1,
    ifs_freeform_sides = 1, ifs_freeform_ai = 1, ifs_freeform_end = 1, ifs_freeform_purchase = 1,
    ifs_freeform_battle = 1,
}
gUiDump79_PopScreen = ScriptCB_PopScreen
gUiDump79_EndDone = ifs_freeform_end.Done
ifs_freeform_end.Done = function(this)
    print("console_p79 freeform end done held")
end

gUiDump79_fnBeforeF = function(screen)
    if(not gUiDump79_GcHold[screen]) then
        return
    end
    local m = ifs_freeform_main
    ScriptCB_PopScreen = function(name) print("console_p79 held pop", screen, tostring(name)) end
    if(screen == "ifs_freeform_result") then
        m.winnerTeam = m.playerTeam
        m.battleResources = { [1] = 40, [2] = 15 }
        m.planetResources = { [1] = 20, [2] = 0 }
    end
    if(screen == "ifs_freeform_end") then
        m.teamVictory = m.playerTeam
    end
    print("console_p79 gc " .. screen .. " team " .. tostring(m.playerTeam) .. " joystick " .. tostring(m.joystick) ..
        " selected " .. tostring(m.planetSelected))
end

gUiDump79_RoteHold = {
    ifs_campaign_main = 1, ifs_campaign_turn_intro = 1, ifs_campaign_battle = 1, ifs_campaign_battle_card = 1,
    ifs_campaign_battle_intro = 1, ifs_campaign_summary = 1, ifs_campaign_end = 1, ifs_freeform_customsetup = 1,
    ifs_freeform_load = 1, ifs_campaign_load = 1,
}
gUiDump79_LoadVisit = { ifs_freeform_load = 0, ifs_campaign_load = 0 }
gUiDump79_LoadRows = 0
gUiDump79_LoadCurrent = 1
gUiDump79_MetaList = ScriptCB_GetSavedMetagameList
gUiDump79_CampList = ScriptCB_GetSavedCampaignList
gUiDump79_EndDoneC = ifs_campaign_end.Done
ifs_campaign_end.Done = function(this)
    print("console_p79 campaign end done held")
end

function gUiDump79_fnFakeSaves(savemode)
    local list = {}
    local i
    for i = 1, gUiDump79_LoadRows do
        list[i] = {
            filename = ScriptCB_tounicode("uidump" .. i),
            namestr = ScriptCB_tounicode("Save " .. i),
            datestr = ScriptCB_tounicode("12/" .. string.format("%02d", i) .. "/05 10:" .. string.format("%02d", i)),
        }
        if(i == gUiDump79_LoadCurrent) then
            list[i].isCurrent = true
        end
    end
    print("console_p79 fake saves " .. gUiDump79_LoadRows .. " current " .. gUiDump79_LoadCurrent .. " save " ..
        tostring(savemode))
    return list, 1024
end

function gUiDump79_fnWrapLoad(screen, fill)
    local fnEnter = screen.Enter
    screen.Enter = function(this, bFwd)
        fnEnter(this, bFwd)
        if(gUiDump79_LoadActive) then
            fill(this)
            print("console_p79 load " .. tostring(this.Mode) .. " rows " .. table.getn(this.listbox.Contents or {}) ..
                " first " .. tostring(this.listbox.Layout.FirstShownIdx) .. " sel " .. tostring(this.listbox.Layout.SelectedIdx))
        end
    end
end

gUiDump79_fnWrapLoad(ifs_freeform_load, function(this) ifs_freeform_load_fnGetSavedGameList(this) end)
gUiDump79_fnWrapLoad(ifs_campaign_load, function(this) ifs_campaign_load_fnGetSavedGameList(this) end)

gUiDump79_LoadSetups = {
    ifs_freeform_load = { { "Load", 12, 1 }, { "Load", 0, 1 } },
    ifs_campaign_load = { { "Save", 12, 3 }, { "Load", 12, 1 } },
}

gUiDump79_fnBeforeG = function(screen)
    if(not gUiDump79_RoteHold[screen]) then
        return
    end
    ScriptCB_PopScreen = function(name) print("console_p79 held pop", screen, tostring(name)) end
    local setups = gUiDump79_LoadSetups[screen]
    if(setups) then
        gUiDump79_LoadVisit[screen] = gUiDump79_LoadVisit[screen] + 1
        local s = setups[gUiDump79_LoadVisit[screen]]
        local t = (screen == "ifs_freeform_load") and ifs_freeform_load or ifs_campaign_load
        t.Mode = s[1]
        t.SkipPromptSave = 1
        gUiDump79_LoadRows = s[2]
        gUiDump79_LoadCurrent = s[3]
        gUiDump79_LoadActive = 1
        ScriptCB_GetSavedMetagameList = gUiDump79_fnFakeSaves
        ScriptCB_GetSavedCampaignList = gUiDump79_fnFakeSaves
    end
    if(screen == "ifs_campaign_battle_card") then
        local c = ifs_campaign_main
        c.playerTeam = 1
        c.playerSide = "rep"
        c.teamName = { [1] = "common.sides.rep.name", [2] = "common.sides.cis.name" }
        gUiDump79_Using = ifs_purchase_tech_using[1]
        ifs_purchase_tech_using[1] = { 1, 2, 3 }
        gUiDump79_TechTable = ifs_purchase_tech_table
        ifs_purchase_tech_table = ifs_purchase_tech_table or ifs_purchase_tech_table_freeform
    end
    local c = ifs_campaign_main
    print("console_p79 rote " .. screen .. " turn " .. tostring(c.turnNumber) .. " selected " .. tostring(c.planetSelected))
end

gUiDump79_fnAfterG = function(screen)
    gUiDump79_LoadActive = nil
    ScriptCB_GetSavedMetagameList = gUiDump79_MetaList
    ScriptCB_GetSavedCampaignList = gUiDump79_CampList
    if(screen == "ifs_campaign_battle_card") then
        ifs_purchase_tech_using[1] = gUiDump79_Using
        ifs_campaign_battle_card.displayTimer = nil
        ifs_purchase_tech_table = gUiDump79_TechTable
    end
end

gUiDumpUnskip = { ifs_mp_lobby_quick = 1, ifs_mp_autonet = 1, ifs_legal = 1 }
gUiDump79_NetHold = { ifs_mp_sessionlist = 1, ifs_mp_lobby = 1, ifs_mp_lobby_quick = 1, ifs_mp_autonet = 1 }
gUiDump79_NetVisit = { ifs_mp_sessionlist = 0, ifs_mp_lobby = 0 }
gUiDump79_NetSaved = {}
gUiDump79_SessionMaps = { "tat2g_con", "nab2c_con", "kas2c_ctf", "zzz9c_con", "hot1g_con", "end1g_con", "geo1c_con",
    "yav1c_con", "cor1c_con", "dag1c_con" }
gUiDump79_LobbyNames = { "Alpha", "Bravo", "WWWWWWWWWWWWWWWW", "Delta", "Echo", "Foxtrot", "Golf", "Hotel", "India",
    "Juliet", "Kilo", "Lima", "Mike", "November", "Oscar", "Papa", "Quebec", "Romeo", "Sierra", "Tango", "Uniform",
    "Victor", "Whiskey", "Xray", "Yankee", "Zulu" }

function gUiDump79_fnNetStub(name, fn)
    if(gUiDump79_NetSaved[name] == nil) then
        gUiDump79_NetSaved[name] = _G[name] or false
    end
    _G[name] = fn
end

function gUiDump79_fnSessionRows(n)
    local t = {}
    local i
    for i = 1, n do
        local m = gUiDump79_SessionMaps[math.mod(i - 1, table.getn(gUiDump79_SessionMaps)) + 1]
        t[i] = { indexstr = tostring(i), namestr = "Server " .. i, numplayers = math.mod(i * 3, 17) .. "/16",
            mapname = m, pingint = 30 + i * 7, servertype = math.mod(i, 6) + 1 }
        if(math.mod(i, 3) == 1) then
            t[i].bFavorite = 1
        end
        if(i == 2) then
            t[i].bLocked = 1
        elseif(i == 3) then
            t[i].bWrongVer = 1
        elseif(i == 5) then
            t[i].pingint = 9999
        end
    end
    return t
end

function gUiDump79_fnServerInfo()
    local keys = { "Game Name", "Reinforcements 150", "Bots 8", "Unused", "Autoassign On", "Team Damage Off",
        "AI Difficulty Normal", "Autoaim On", "Show Names On", "Heroes On", "Invincible 3" }
    local t = {}
    local i
    for i = 1, table.getn(keys) do
        t[i] = { text = ScriptCB_tounicode(keys[i]) }
    end
    return t
end

function gUiDump79_fnLobbyFill()
    local t = {}
    local i
    local n = table.getn(gUiDump79_LobbyNames)
    for i = 1, n do
        t[i] = { indexstr = i, namestr = gUiDump79_LobbyNames[i], pingstr = tostring(20 + i * 3),
            killsstr = tostring(math.mod(i * 7, 31)), iQOS = 3, iTeam = math.mod(i, 2), bIsLocal = (i == 4) }
        if(i == 4) then
            t[i].iViewport = 0
        end
    end
    ifs_mp_lobby_listbox_contents = t
end

gUiDump79_SlEnter = ifs_mp_sessionlist.Enter
ifs_mp_sessionlist.Enter = function(this, bFwd)
    gUiDump79_SlEnter(this, bFwd)
    if(gUiDump79_NetVisit.ifs_mp_sessionlist == 2) then
        local i
        for i = 1, 10 do
            this:Input_GeneralDown()
        end
        this:Input_GeneralRight()
    end
    print("console_p79 sessionlist visit " .. gUiDump79_NetVisit.ifs_mp_sessionlist .. " rows " ..
        table.getn(mpsessionlist_listbox_contents) .. " sel " .. tostring(mpsessionlist_listbox_layout.SelectedIdx) ..
        " sort " .. tostring(this.iSortMode))
end

gUiDump79_LbEnter = ifs_mp_lobby.Enter
ifs_mp_lobby.Enter = function(this, bFwd)
    gUiDump79_LbEnter(this, bFwd)
    if(gUiDump79_NetVisit.ifs_mp_lobby == 1) then
        this:Input_GeneralDown()
    elseif(gUiDump79_NetVisit.ifs_mp_lobby == 2) then
        local i
        for i = 1, 15 do
            this:Input_GeneralDown()
        end
    end
    print("console_p79 lobby visit " .. gUiDump79_NetVisit.ifs_mp_lobby .. " rows " ..
        table.getn(ifs_mp_lobby_listbox_contents) .. " sel " .. tostring(lobby_listbox_layout.SelectedIdx) ..
        " host " .. tostring(this.bAmHost))
end

gUiDump79_fnBeforeI = function(screen)
    if(not gUiDump79_NetHold[screen]) then
        return
    end
    gUiDump79_NetOnline = gOnlineServiceStr
    ScriptCB_PopScreen = function(name) print("console_p79 held pop", screen, tostring(name)) end
    gUiDump79_fnNetStub("ifs_movietrans_PushScreen", function(t) print("console_p79 held movietrans", screen) end)
    gUiDump79_fnNetStub("ScriptCB_SetInNetGame", function(b) print("console_p79 SetInNetGame", tostring(b)) end)
    if(gUiDump79_NetVisit[screen]) then
        gUiDump79_NetVisit[screen] = gUiDump79_NetVisit[screen] + 1
    end
    local n = gUiDump79_NetVisit[screen]
    if(screen == "ifs_mp_sessionlist") then
        local rows = gUiDump79_fnSessionRows(n == 1 and 12 or 20)
        gOnlineServiceStr = (n == 1) and "GameSpy" or "LAN"
        mpsessionlist_listbox_contents = rows
        mpsessionlist_serverinfo_contents = {}
        gUiDump79_fnNetStub("ScriptCB_BeginSessionList", function()
            mpsessionlist_listbox_contents = rows
            return nil
        end)
        gUiDump79_fnNetStub("ScriptCB_UpdateSessionList", function() return 0 end)
        gUiDump79_fnNetStub("ScriptCB_CancelSessionList", function() end)
        gUiDump79_fnNetStub("ScriptCB_PauseSessionList", function() end)
        gUiDump79_fnNetStub("ScriptCB_GetSessionListPercent", function() return 101 end)
        gUiDump79_fnNetStub("ScriptCB_GetSessionSortMode", function() return 2 end)
        gUiDump79_fnNetStub("ScriptCB_IsSessionReady", function() return 1 end)
        gUiDump79_fnNetStub("ScriptCB_GetExtraSessionInfo", function()
            if(n == 1) then
                mpsessionlist_serverinfo_contents = gUiDump79_fnServerInfo()
                ifs_mp_sessionlist:RepaintExtraInfo()
            end
        end)
    elseif(screen == "ifs_mp_lobby" or screen == "ifs_mp_lobby_quick") then
        gOnlineServiceStr = "GameSpy"
        gUiDump79_fnNetStub("ScriptCB_BeginLobby", function() gUiDump79_fnLobbyFill() end)
        gUiDump79_fnNetStub("ScriptCB_UpdateLobby", function(b) if(b) then gUiDump79_fnLobbyFill() end end)
        gUiDump79_fnNetStub("ScriptCB_CancelLobby", function() print("console_p79 CancelLobby") end)
        gUiDump79_fnNetStub("ScriptCB_LaunchLobby", function()
            if(not gUiDump79_LaunchRefused) then
                gUiDump79_LaunchRefused = 1
                print("console_p79 LaunchLobby refused")
            end
        end)
        gUiDump79_fnNetStub("ScriptCB_GetAmHost", function() return (n == 1) and 1 or nil end)
        gUiDump79_fnNetStub("ScriptCB_GetShellActive", function() return 1 end)
        gUiDump79_fnNetStub("ScriptCB_GetIPAddr", function() return "192.0.2.10" end)
        gUiDump79_fnNetStub("ScriptCB_GetGameName", function() return "UiDump Server" end)
        gUiDump79_fnNetStub("ScriptCB_GetTeamName", function(i)
            return ScriptCB_getlocalizestr((i == 1) and "common.sides.rep.name" or "common.sides.cis.name")
        end)
        gUiDump79_fnNetStub("ScriptCB_GetLobbyPlayerFlags", function(name, idx) return nil, nil, 1, nil, 1 end)
        gUiDump79_fnNetStub("ScriptCB_GetVoiceSendStatus", function(i) return math.mod(tonumber(i) or 0, 6) + 1 end)
        gUiDump79_fnNetStub("ScriptCB_GetVoiceReceiveStatus", function(i) return math.mod((tonumber(i) or 0) + 2, 6) + 1 end)
        gUiDump79_fnNetStub("ScriptCB_SkipToPlayerList", function() return nil end)
    elseif(screen == "ifs_mp_autonet") then
        local names = { "ScriptCB_StartLoginDedicatedServer", "ScriptCB_SetConnectType", "ScriptCB_SetNetLoginName",
            "ScriptCB_OpenNetShell", "ScriptCB_UpdateNetConfigs", "ScriptCB_ConnectUsingEntry", "ScriptCB_StartDNAS",
            "ScriptCB_GetConnectSocketsStatus", "ScriptCB_SetupAutoNetMissions", "ScriptCB_SetAmHost",
            "ScriptCB_SetGameName", "ScriptCB_SetGameRules", "ScriptCB_SetNetGameDefaults", "ScriptCB_SetDedicated",
            "ScriptCB_BeginLobby", "ScriptCB_UpdateLobby", "ScriptCB_LaunchLobby", "ScriptCB_BeginSessionList",
            "ScriptCB_SetSplitscreen" }
        local i
        for i = 1, table.getn(names) do
            local nm = names[i]
            gUiDump79_fnNetStub(nm, function() print("console_p79 autonet held " .. nm) end)
        end
        gUiDump79_fnNetStub("ScriptCB_GetAutoNetMode", function() return 1 end)
        gUiDump79_fnNetStub("ScriptCB_SetupAutoNetIsLan", function() return 1 end)
        gUiDump79_fnNetStub("ScriptCB_GetAutoNetScript", function() return "client" end)
        gUiDump79_fnNetStub("ScriptCB_GetAutoNetGameName", function() return ScriptCB_tounicode("UiDump") end)
        gUiDump79_fnNetStub("ScriptCB_GetNetGameDefaults", function() return 0 end)
        gUiDump79_fnNetStub("ScriptCB_AutoNetJoin", function() return nil end)
        ps2netconfig_listbox_contents = ps2netconfig_listbox_contents or {}
        ps2netconfig_listbox_contents[1] = ps2netconfig_listbox_contents[1] or { combostr = "uidump" }
    end
    print("console_p79 net " .. screen .. " visit " .. tostring(n))
end

gUiDump79_fnAfterI = function(screen)
    if(not gUiDump79_NetHold[screen]) then
        return
    end
    local k, v
    for k, v in pairs(gUiDump79_NetSaved) do
        _G[k] = v or nil
    end
    gUiDump79_NetSaved = {}
    gOnlineServiceStr = gUiDump79_NetOnline
end

gUiDump79_NetHold.ifs_mpgs_login = 1
gUiDump79_NetHold.ifs_mpgs_friends = 1
gUiDump79_NetHold.ifs_mpps2_netconfig = 1
gUiDump79_NetHold.ifs_mpps2_optimatch = 1
gUiDump79_NetVisit.ifs_mpgs_login = 0
gUiDump79_NetVisit.ifs_mpgs_friends = 0
gUiDump79_NetVisit.ifs_mpps2_netconfig = 0
gUiDump79_NetVisit.ifs_mpps2_optimatch = 0
gUiDump79_FriendNames = { "Friend Alpha", "Friend Bravo", "Friend Charlie", "WWWWWWWWWWWWWWWW", "Friend Echo",
    "Friend Foxtrot", "Friend Golf", "Friend Hotel", "Friend India" }

function gUiDump79_fnFriendFill()
    local t = {}
    local i
    for i = 1, table.getn(gUiDump79_FriendNames) do
        t[i] = { name = gUiDump79_FriendNames[i], VoiceIcon = 0, StateIcon = 0 }
    end
    friends_listbox_contents = t
end

function gUiDump79_fnNetConfigs()
    ps2netconfig_listbox_contents = {
        { IndexStr = "1", ManufacturerStr = "UiDump Ethernet", DeviceStr = "USB Ethernet Adapter (DHCP)",
            CommentStr = "Home network", combostr = "uidump1" },
        { IndexStr = "2", ManufacturerStr = "UiDump Modem", DeviceStr = "Network Adaptor (PPPoE)",
            CommentStr = "A long comment line that should wrap onto the second line of the comment field",
            combostr = "uidump2", ispppoe = 1 },
        { IndexStr = "3", ManufacturerStr = "UiDump AOL", DeviceStr = "Dial-up", CommentStr = "",
            combostr = "uidump3", isaol = 1 },
        { IndexStr = "4", ManufacturerStr = "UiDump Spare", DeviceStr = "Network Adaptor (Static IP)",
            CommentStr = "Office", combostr = "uidump4" },
    }
end

gUiDump79_LgEnter = ifs_mpgs_login.Enter
ifs_mpgs_login.Enter = function(this, bFwd)
    gUiDump79_LgEnter(this, bFwd)
    print("console_p79 mpgs_login visit " .. tostring(gUiDump79_NetVisit.ifs_mpgs_login) .. " lang " ..
        tostring(gLangStr) .. " font " .. tostring(this.UseFont) .. " cur " .. tostring(this.CurButton) ..
        " width " .. tostring(ifs_mpgs_login_vbutton_layout.width))
end

gUiDump79_FdEnter = ifs_mpgs_friends.Enter
ifs_mpgs_friends.Enter = function(this, bFwd)
    gUiDump79_FdEnter(this, bFwd)
    local n = gUiDump79_NetVisit.ifs_mpgs_friends
    local i
    if(n == 1) then
        for i = 1, 7 do
            this:Input_GeneralDown()
        end
    elseif(n == 2) then
        for i = 1, 2 do
            this:Input_GeneralDown()
        end
        this:Input_Accept()
    end
    print("console_p79 friends visit " .. tostring(n) .. " sel " .. tostring(gsfriends_listbox_layout.SelectedIdx) ..
        " list " .. tostring(this.bShowListbox) .. " cur " .. tostring(this.CurButton))
end

gUiDump79_NcEnter = ifs_mpps2_netconfig.Enter
ifs_mpps2_netconfig.Enter = function(this, bFwd)
    local bUpdated = this.JustUpdated
    gUiDump79_NcEnter(this, bFwd)
    local n = gUiDump79_NetVisit.ifs_mpps2_netconfig
    if(n == 2 and bUpdated) then
        local i
        for i = 1, 3 do
            this:Input_GeneralDown()
        end
    end
    print("console_p79 netconfig visit " .. tostring(n) .. " updated " .. tostring(bUpdated) .. " sel " ..
        tostring(ps2netconfig_listbox_layout.SelectedIdx) .. " showcount " .. tostring(ps2netconfig_listbox_layout.showcount))
end

gUiDump79_OmEnter = ifs_mpps2_optimatch.Enter
ifs_mpps2_optimatch.Enter = function(this, bFwd)
    gUiDump79_OmEnter(this, bFwd)
    local n = gUiDump79_NetVisit.ifs_mpps2_optimatch
    if(n == 2) then
        this.iFilter_NumPlayers = 8
        this.iFilter_MaxPing = 250
        this.sFilter_Era = "common.era.cw"
        this.sFilter_GameName = "UiDump"
        ifs_mpps2_optimatch_fnSetListboxContents(this)
        this:Input_GeneralDown()
        this:Input_GeneralDown()
    end
    print("console_p79 optimatch visit " .. tostring(n) .. " sel " .. tostring(ifs_mpps2_optimatch_layout.SelectedIdx))
end

gUiDump79_fnBeforeJ = function(screen)
    local n = gUiDump79_NetVisit[screen]
    if(screen == "ifs_mpgs_login") then
        local info = (n == 1) and { "UiDumpNick", "uidump.player@example.com", "secret12", 1, 0 } or
            { "UiDumpNickname", "", "", 2, 0 }
        gUiDump79_fnNetStub("ScriptCB_GetGSProfileInfo", function()
            return info[1], info[2], info[3], info[4], info[5]
        end)
        gUiDump79_fnNetStub("ScriptCB_SetGSProfileInfo", function() print("console_p79 SetGSProfileInfo held") end)
        gUiDump79_fnNetStub("ScriptCB_InNetGame", function() return nil end)
        gUiDump79_fnNetStub("ScriptCB_StartLogin", function() print("console_p79 StartLogin held") end)
        gUiDump79_fnNetStub("ScriptCB_IsLoginDone", function() return 0 end)
        gUiDump79_fnNetStub("ScriptCB_CancelLogin", function() end)
        gUiDump79_fnNetStub("ScriptCB_SetNetLoginName", function() end)
    elseif(screen == "ifs_mpgs_friends") then
        gUiDump79_fnNetStub("ScriptCB_IsLoggedIn", function() return 1 end)
        gUiDump79_fnNetStub("ScriptCB_BeginFriends", function() gUiDump79_fnFriendFill() end)
        gUiDump79_fnNetStub("ScriptCB_UpdateFriends", function() return nil end)
        gUiDump79_fnNetStub("ScriptCB_CancelFriends", function() end)
        gUiDump79_fnNetStub("ScriptCB_UpdateLobby", function() end)
        gUiDump79_fnNetStub("ScriptCB_InNetSession", function() return nil end)
        gUiDump79_fnNetStub("ScriptCB_GetFriendStateStr", function()
            local f = friends_listbox_contents and friends_listbox_contents[gsfriends_listbox_layout.SelectedIdx or 1]
            return ScriptCB_tounicode((f and f.name or "nobody") .. " is online in the UiDump lobby")
        end)
        gUiDump79_fnNetStub("ScriptCB_GetFriendActions", function() return { JOIN = 1, ACCEPT = 1, REMOVE = 1 } end)
        gUiDump79_fnNetStub("ScriptCB_DoFriendAction", function(a, b) print("console_p79 FriendAction held", a) end)
    elseif(screen == "ifs_mpps2_netconfig") then
        gUiDump79_fnNetStub("ScriptCB_NeedToSelectNetConfig", function() return 1 end)
        gUiDump79_NcPulled = nil
        gUiDump79_fnNetStub("ScriptCB_IsMemoryCardInsertted", function()
            return (not gUiDump79_NcPulled) and 1 or nil
        end)
        if(n == 4) then
            local fnOrig = Popup_Ok_Large.fnActivate
            Popup_Ok_Large.fnActivate = function(self, bOn)
                fnOrig(self, bOn)
                if(bOn and self.fnDone == ifs_mpps2_netconfig_NoConfigs_ok) then
                    Popup_Ok_Large.fnActivate = fnOrig
                    gUiDump79_NcPulled = 1
                    print("console_p79 netconfig noconfigs ok with the card pulled")
                    fnOrig(self, nil)
                    ifs_mpps2_netconfig_NoConfigs_ok()
                end
            end
        end
        gUiDump79_fnNetStub("ScriptCB_CheckMemoryCardMark", function() return 1 end)
        gUiDump79_fnNetStub("ScriptCB_MarkMemoryCard", function() end)
        gUiDump79_fnNetStub("ScriptCB_UpdateNetConfigs", function()
            if(n == 4) then
                ps2netconfig_listbox_contents = {}
                return nil, 1
            end
            gUiDump79_fnNetConfigs()
            return nil, nil
        end)
        gUiDump79_fnNetStub("ScriptCB_ResetSkipToNTGUI", function() end)
        gUiDump79_fnNetStub("ScriptCB_JumpToNTGUI", function() print("console_p79 JumpToNTGUI held") end)
        gUiDump79_fnNetStub("ScriptCB_ConnectUsingEntry", function() print("console_p79 ConnectUsingEntry held") end)
        gUiDump79_fnNetStub("ScriptCB_SetNoticeNoCable", function() end)
    elseif(screen == "ifs_mpps2_optimatch") then
        gUiDump79_fnNetStub("ScriptCB_SetFilters", function() print("console_p79 SetFilters held") end)
        gUiDump79_fnNetStub("ScriptCB_ApplyFilters", function() print("console_p79 ApplyFilters held") end)
    end
end

gUiDump79_CareerVisit = 0
gUiDump79_CareerStats = ScriptCB_GetCareerPersonalStats
gUiDump79_CareerMedals = ScriptCB_GetCareerMedals
gUiDump79_CsEnter = ifs_careerstats.Enter
ifs_careerstats.Enter = function(this, bFwd)
    gUiDump79_CareerVisit = gUiDump79_CareerVisit + 1
    local n = gUiDump79_CareerVisit
    if(n == 2) then
        ScriptCB_GetCareerPersonalStats = function(idx, page)
            gUiDump79_CareerStats(idx, page)
            if(page == 0 and stats_listbox_contents[1]) then
                stats_listbox_contents[1].labelustr = ScriptCB_tounicode("UiDump career stat label long enough to shrink")
                stats_listbox_contents[3].contentsstr = "123456"
            end
        end
        ScriptCB_GetCareerMedals = function(idx, page)
            gUiDump79_CareerMedals(idx, page)
            if(page == 1 and stats_medalbox_right_contents[2]) then
                stats_medalbox_right_contents[2].labelustr = ScriptCB_tounicode("UiDump medal label that is far too long")
                stats_medalbox_right_contents[2].val1str = "42"
                stats_medalbox_right_contents[2].val2str = "3"
            end
        end
    end
    gUiDump79_CsEnter(this, bFwd)
    ScriptCB_GetCareerPersonalStats = gUiDump79_CareerStats
    ScriptCB_GetCareerMedals = gUiDump79_CareerMedals
    if(n == 2) then
        this:Input_GeneralRight()
        this:Input_GeneralDown()
    end
    print("console_p79 careerstats visit " .. n .. " left " .. tostring(this.bCursorOnLeft) .. " sel " ..
        tostring(CareerStats_medalbox_rightcolumn_layout.SelectedIdx))
end

gUiDump_fnBefore = function(screen, popup)
    gUiDump79_fnBeforeI(screen)
    gUiDump79_fnBeforeJ(screen)
    gUiDump79_fnBeforeG(screen)
    gUiDump79_fnBeforeF(screen)
    gUiDump79_fnBeforeB(screen)
    gUiDump79_fnBeforeC(screen)
    gUiDump79_fnBeforeD(screen)
    gUiDump79_fnBeforeE(screen)
    if(screen == "ifs_freeform_main") then
        ifs_freeform_start_rep(ifs_freeform_main)
    end
    if(screen == "ifs_freeform_cheat") then
        ifs_freeform_cheat.main = ifs_freeform_main
    end
    if(screen == "ifs_freeform_battle_mode") then
        local m = ifs_freeform_main
        gUiDump79_Selected = m.planetSelected
        gUiDump79_Missions = m.planetMission.cor
        m.planetSelected = "cor"
        m.planetMission.cor = { con = "cor1c_con", ctf = "cor1c_ctf", tdm = "cor1c_tdm" }
    end
    if(gUiDump79_Hold[screen] or gUiDump79_GcHold[screen] or gUiDump79_RoteHold[screen] or
        gUiDump79_NetHold[screen]) then
        ScriptCB_PushScreen = function(name) print("console_p79 held push", screen, name) end
    end
end

gUiDump_fnAfter = function(screen, popup)
    ScriptCB_PushScreen = gUiDump79_PushScreen
    ScriptCB_PopScreen = gUiDump79_PopScreen
    gUiDump79_fnAfterG(screen)
    gUiDump79_fnAfterI(screen)
    gUiDump79_fnAfterB(screen)
    gUiDump79_fnAfterC(screen)
    gUiDump79_fnAfterD(screen)
    if(screen == "ifs_freeform_battle_mode") then
        ifs_freeform_main.planetSelected = gUiDump79_Selected
        ifs_freeform_main.planetMission.cor = gUiDump79_Missions
    end
end
