print("console_flow platform=" .. tostring(ScriptCB_GetPlatform()) .. " gPlatformStr=" .. tostring(gPlatformStr))

ScriptCB_IsLoggedIn = function() return nil end
ScriptCB_GetLoginName = function() return "UiDumpPlayer" end
ScriptCB_StartLogin = function(nick, email, password, bCreate) print("UiDump state StartLogin refused") end
ScriptCB_IsLoginDone = function() return 0 end
ScriptCB_CancelLogin = function() end
ScriptCB_SearchStatsRank = function() end
ScriptCB_BeginFriends = function() friends_listbox_contents = {} end
ScriptCB_UpdateFriends = function() return nil end
ScriptCB_CancelFriends = function() end

gUiDumpFlowProfile = nil
gUiDumpFlowGetProfileName = ScriptCB_GetCurrentProfileName
ScriptCB_GetCurrentProfileName = function()
    if(gUiDumpFlowProfile) then
        return gUiDumpFlowProfile
    end
    return gUiDumpFlowGetProfileName()
end

gUiDumpFlowHasSeenEula = ScriptCB_HasSeenDNASEULA

gUiDump_fnBefore = function(screen, popup)
    gOnlineServiceStr = "GameSpy"
    if(screen == "ifs_saveop") then
        ifs_saveop.doOp = "LoadFileList"
        ifs_saveop.OnSuccess = function() print("UiDump state saveop LoadFileList success") end
        ifs_saveop.OnCancel = function() print("UiDump state saveop LoadFileList cancel") end
    end
    if(screen == "ifs_mpps2_netconfig") then
        ScriptCB_HasSeenDNASEULA = function() return 1 end
    end
    if(screen == "ifs_split_profile") then
        ScriptCB_GetLoginList("gUiDumpFlowProfiles")
        if(gUiDumpFlowProfiles[1]) then
            gUiDumpFlowProfile = gUiDumpFlowProfiles[1].showstr
        end
    end
end

gUiDump_fnAfter = function(screen, popup)
    gUiDumpFlowProfile = nil
    ScriptCB_HasSeenDNASEULA = gUiDumpFlowHasSeenEula
end
