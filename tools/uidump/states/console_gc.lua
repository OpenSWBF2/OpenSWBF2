print("console_gc platform=" .. tostring(ScriptCB_GetPlatform()) .. " gPlatformStr=" .. tostring(gPlatformStr))

ifs_freeform_main.PlayVoice = function(this, name) end
ifs_freeform_main.PromptSave = function(this, force) return false end
ifs_campaign_main.PlayVoice = function(this, name) end
ifs_campaign_main.PromptSave = function(this, force) return false end
ScriptCB_EnterMission = function()
    if(not gUiDumpEnterRefused) then
        gUiDumpEnterRefused = 1
        print("UiDump state EnterMission refused")
    end
end
ScriptCB_LaunchDemo = function(m) print("UiDump state LaunchDemo refused", m) end

gUiDumpConsolePushScreen = ScriptCB_PushScreen
gUiDumpConsoleHold = { ifs_freeform_main = 1, ifs_campaign_main = 1 }

gUiDump_fnBefore = function(screen, popup)
    if(screen == "ifs_freeform_main") then
        ifs_freeform_start_rep(ifs_freeform_main)
    end
    if(gUiDumpConsoleHold[screen]) then
        ScriptCB_PushScreen = function(name) print("console_gc held push", screen, name) end
    end
end

gUiDump_fnAfter = function(screen, popup)
    ScriptCB_PushScreen = gUiDumpConsolePushScreen
end
