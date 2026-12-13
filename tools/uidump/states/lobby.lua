gUiDumpLobbyNames = { "Alpha", "Bravo", "WWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWM", "Delta", "Echo", "Foxtrot", "Golf", "Hotel",
    "India", "Juliet", "Kilo", "Lima", "Mike", "November", "Oscar", "Papa", "Quebec", "Romeo", "Sierra", "Tango",
    "Uniform", "Victor", "Whiskey", "Xray", "Yankee", "Zulu", "Anvil", "Beacon", "Comet", "Dagger", "Ember",
    "Falcon", "Granite", "Harbor", "Iron", "Jade", "Kestrel", "Lantern", "Meteor", "Nomad" }

function gUiDumpLobbyFill()
    local t = {}
    local i
    for i = 1, 40 do
        t[i] = { indexstr = i, namestr = gUiDumpLobbyNames[i], pingstr = tostring(20 + i * 3),
            killsstr = tostring(math.mod(i * 7, 31)), bwstr = "8K", iQOS = 3, iTeam = math.mod(i, 2),
            bIsLocal = (i == 4) }
        if(i == 4) then
            t[i].iViewport = 0
        end
    end
    ifs_mp_lobby_listbox_contents = t
end

ScriptCB_BeginLobby = function() gUiDumpLobbyFill() end
ScriptCB_UpdateLobby = function(b) if(b) then gUiDumpLobbyFill() end end
ScriptCB_GetAmHost = function()
    return (lobby_listbox_layout and (lobby_listbox_layout.SelectedIdx or 1) >= 20) and 1 or nil
end
ScriptCB_GetLobbyPlayerFlags = function(name, idx) return nil, nil, 1, nil, 1 end
ScriptCB_LobbyAction = function(a, b, c, d) print("UiDump state LobbyAction", a, b, c, d) end
ScriptCB_GetVoiceCaptureConnected = function() return 1 end
ScriptCB_GetVoiceRenderConnected = function() return 1 end
ScriptCB_GetVoiceSendStatus = function() return 3 end
ScriptCB_GetVoiceReceiveStatus = function() return 3 end
gUiDumpVoiceSend = 1
gUiDumpVoiceRecv = 1
ScriptCB_GetVoiceSendPreset = function() return gUiDumpVoiceSend end
ScriptCB_GetVoiceReceivePreset = function() return gUiDumpVoiceRecv end
ScriptCB_SetVoiceSendPreset = function(v) gUiDumpVoiceSend = v print("UiDump state SendPreset", v) end
ScriptCB_SetVoiceReceivePreset = function(v) gUiDumpVoiceRecv = v print("UiDump state RecvPreset", v) end
ScriptCB_SetVoiceSendEnable = function(a, b) print("UiDump state SendEnable", a, b) end
ScriptCB_SetVoiceReceiveEnable = function(a, b) print("UiDump state RecvEnable", a, b) end

ScriptCB_GetLoginName = function() return "UiDumpPlayer" end
ScriptCB_BeginFriends = function()
    friends_listbox_contents = {
        { name = "Friend Alpha", VoiceIcon = 0, StateIcon = 0 },
        { name = "Friend Bravo", VoiceIcon = 0, StateIcon = 0 },
        { name = "Friend Charlie", VoiceIcon = 0, StateIcon = 0 } }
end
ScriptCB_UpdateFriends = function() return nil end
ScriptCB_CancelFriends = function() end
ScriptCB_GetFriendActions = function()
    if(friends_listbox_contents and table.getn(friends_listbox_contents) > 0) then
        return { JOIN = 1, REMOVE = 1, ACCEPT = 1, DECLINE = 1 }
    end
    return {}
end
ScriptCB_DoFriendAction = function(a, b) print("UiDump state FriendAction", a, b) end

gUiDumpSideSel = ScriptCB_GetSideSelectButtonSetting
ScriptCB_GetSideSelectButtonSetting = function()
    local a, b, c = gUiDumpSideSel()
    return a, b, c, 2
end

gUiDumpInNetGame = ScriptCB_InNetGame
gUiDumpIsLoggedIn = ScriptCB_IsLoggedIn
gUiDumpNetScreens = { ifs_pausemenu = 1, ifs_mp_lobby = 1, ifs_mpgs_friends = 1 }

gUiDump_fnBefore = function(screen, popup)
    if(gUiDumpNetScreens[screen]) then
        ScriptCB_InNetGame = function() return 1 end
        ScriptCB_IsLoggedIn = function() return 1 end
    end
end

gUiDump_fnAfter = function(screen, popup)
    ScriptCB_InNetGame = gUiDumpInNetGame
    ScriptCB_IsLoggedIn = gUiDumpIsLoggedIn
end

gUiDump_fnOpenPopup = function(screen, popup)
    if(screen ~= "ifs_mp_lobby") then
        return
    end
    ifs_mp_lobby:Input_GeneralDown()
    if(popup == "Popup_Vote") then
        ifs_mp_lobby_DoPopupVootBoot(nil)
    elseif(popup == "Popup_LobbyOpts") then
        local Selection = ifs_mp_lobby_listbox_contents[lobby_listbox_layout.SelectedIdx]
        IFText_fnSetString(Popup_LobbyOpts.title, Selection.namestr)
        Popup_LobbyOpts.bIsMe = Selection.bIsLocal and (Selection.iViewport == ScriptCB_GetPausingViewport())
        local NumEntries = table.getn(ifs_mp_lobby_listbox_contents)
        Popup_LobbyOpts.bIsSameTeam = nil
        for i = 1, NumEntries do
            if(ifs_mp_lobby_listbox_contents[i].bIsLocal) then
                if(Selection.iTeam == ifs_mp_lobby_listbox_contents[i].iTeam) then
                    Popup_LobbyOpts.bIsSameTeam = 1
                end
            end
        end
        Popup_LobbyOpts.bIsMuted,
        Popup_LobbyOpts.bIsFriend,
        Popup_LobbyOpts.bCanBoot,
        Popup_LobbyOpts.bIsGuest,
        Popup_LobbyOpts.bCanAddFriend =
            ScriptCB_GetLobbyPlayerFlags(Selection.namestr, Selection.indexstr)
        Popup_LobbyOpts.bOnlyForPlayer = 1
        Popup_LobbyOpts.fnDone = ifs_mp_lobby_fnLobbyOptionsPopupDone
        Popup_LobbyOpts.playerIndex = Selection.indexstr
        Popup_LobbyOpts:fnActivate(1)
    end
end
