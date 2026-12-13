ifs_campaign_main.PlayVoice = function(this, name) end
ifs_campaign_main.PromptSave = function(this, force) return false end
ScriptCB_EnterMission = function()
    if(not gUiDumpEnterRefused) then
        gUiDumpEnterRefused = 1
        print("UiDump state EnterMission refused")
    end
end
ScriptCB_LaunchDemo = function(m) print("UiDump state LaunchDemo refused", m) end

ScriptCB_PushScreen("ifs_campaign_main")

gUiDumpRotePopped = nil
gUiDumpRotePushScreen = ScriptCB_PushScreen
gUiDumpRoteHold = { ifs_campaign_battle_card = 1, ifs_campaign_end = 1 }

gUiDump_fnReady = function()
    if(ScriptCB_IsScreenInStack("ifs_campaign_turn_intro") and not gUiDumpRotePopped) then
        gUiDumpRotePopped = 1
        ScriptCB_PopScreen("ifs_campaign_main")
        return nil
    end
    return gUiDumpRotePopped
end

gUiDump_fnBefore = function(screen, popup)
    if(gUiDumpRoteHold[screen]) then
        ScriptCB_PushScreen = function(name) end
    end
end

gUiDump_fnAfter = function(screen, popup)
    ScriptCB_PushScreen = gUiDumpRotePushScreen
end
