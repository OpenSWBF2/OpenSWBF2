print("console_mouse platform=" .. tostring(ScriptCB_GetPlatform()) .. " gPlatformStr=" .. tostring(gPlatformStr))

ifs_freeform_main.PlayVoice = function(this, name) end
ifs_freeform_main.PromptSave = function(this, force) return false end

gUiDumpMouseSnd = ScriptCB_SndPlaySound
ScriptCB_SndPlaySound = function(...)
    print("cm snd " .. tostring(arg[1]))
    return gUiDumpMouseSnd(unpack(arg))
end

function gUiDumpMouseName(t)
    local k, v
    for k, v in _G do
        if(v == t and string.find(k, "^ifs_")) then
            return k
        end
    end
    return tostring(t)
end

gUiDumpMouseState = ""
gUiDumpMouseHandle = gHandleMouse
gHandleMouse = function(this, x, y)
    gUiDumpMouseHandle(this, x, y)
    local ListStr = "nil"
    if(gMouseListBox) then
        ListStr = tostring(gMouseListBox.Layout.SelectedIdx)
    end
    local HorzStr = "nil"
    if(gMouseOverHorz) then
        HorzStr = tostring(gMouseOverHorz.tag) .. string.format(":%.2f", gMouseOverHorz.fHitX or -1)
    end
    local State = "button=" .. tostring(this.CurButton) .. " list=" .. ListStr .. " horz=" .. HorzStr
    if(State ~= gUiDumpMouseState) then
        gUiDumpMouseState = State
        print("cm focus " .. State)
    end
end

gUiDumpMouseScreens = { "ifs_main", "ifs_opt_top", "ifs_opt_sound", "ifs_mp_sessionlist", "ifs_freeform_main", "ifs_vkeyboard" }
local i
for i = 1, table.getn(gUiDumpMouseScreens) do
    local Name = gUiDumpMouseScreens[i]
    local fnAccept = _G[Name].Input_Accept
    _G[Name].Input_Accept = function(this)
        print("cm accept " .. Name .. " " .. tostring(this.CurButton))
        return fnAccept(this)
    end
end

gUiDumpMouseNavUp = ListManager_fnNavUp
ListManager_fnNavUp = function(Dest, Source, Layout)
    gUiDumpMouseNavUp(Dest, Source, Layout)
    print("cm navup " .. tostring((Layout or Dest.Layout).SelectedIdx))
end
gUiDumpMouseNavDown = ListManager_fnNavDown
ListManager_fnNavDown = function(Dest, Source, Layout)
    gUiDumpMouseNavDown(Dest, Source, Layout)
    print("cm navdown " .. tostring((Layout or Dest.Layout).SelectedIdx))
end

gUiDumpMouseKeyDown = ifs_vkeyboard.Input_KeyDown
ifs_vkeyboard.Input_KeyDown = function(this, iKey)
    gUiDumpMouseKeyDown(this, iKey)
    print("cm vkey " .. tostring(iKey) .. " work=" .. tostring(this.WorkString))
end

gUiDumpMouseRows = {}
for i = 1, 20 do
    gUiDumpMouseRows[i] = { indexstr = tostring(i), namestr = "Server " .. i, numplayers = "1/16", mapname = "tat2", }
end

gUiDumpMouseSaved = {}
function gUiDumpMouseStub(name, fn)
    gUiDumpMouseSaved[name] = _G[name]
    _G[name] = fn
end

gUiDump_fnBefore = function(screen, popup)
    gUiDumpMouseStub("ScriptCB_PushScreen", function(name) print("cm push " .. tostring(name)) end)
    gUiDumpMouseStub("ifs_movietrans_PushScreen", function(t) print("cm push " .. gUiDumpMouseName(t)) end)
    if(screen == "ifs_mp_sessionlist") then
        gOnlineServiceStr = "LAN"
        gUiDumpMouseStub("ScriptCB_BeginSessionList", function() end)
        gUiDumpMouseStub("ScriptCB_UpdateSessionList", function()
            if(mpsessionlist_listbox_contents ~= gUiDumpMouseRows) then
                mpsessionlist_listbox_contents = gUiDumpMouseRows
                ListManager_fnFillContents(ifs_mp_sessionlist.listbox, mpsessionlist_listbox_contents, mpsessionlist_listbox_layout)
            end
        end)
        gUiDumpMouseStub("ScriptCB_CancelSessionList", function() end)
    end
    if(screen == "ifs_freeform_main") then
        ifs_freeform_start_rep(ifs_freeform_main)
    end
    if(screen == "ifs_vkeyboard") then
        vkeyboard_specs.fnDone = function() print("cm vkeyboard done " .. tostring(ifs_vkeyboard.WorkString)) end
        vkeyboard_specs.fnIsOk = function() return 1 end
        ifs_vkeyboard.CurString = ScriptCB_tounicode("")
    end
    print("cm item " .. screen)
end

gUiDump_fnAfter = function(screen, popup)
    local k, v
    for k, v in gUiDumpMouseSaved do
        _G[k] = v
    end
    gUiDumpMouseSaved = {}
end

gUiDumpSteps = {
    ifs_main = {
        {"hover", "ifs_main.buttons.sp.label"}, {"wait", 2},
        {"hover", "ifs_main.buttons.mp.label"}, {"wait", 2},
        {"hover", "ifs_main.buttons.split.label"}, {"wait", 2},
        {"hover", "ifs_main.buttons.opts.label"}, {"wait", 2},
        {"hover", "ifs_main.buttons.opts.label"}, {"wait", 2},
        {"click", "ifs_main.buttons.opts.label"}, {"wait", 2},
    },
    ifs_opt_top = {
        {"hover", "ifs_opt_top.buttons.sound.label"}, {"wait", 2},
        {"hover", "ifs_opt_top.buttons.general.label"}, {"wait", 2},
        {"click", "ifs_opt_top.buttons.general.label"}, {"wait", 2},
    },
    ifs_opt_sound = {
        {"hover", "ifs_opt_sound.sliders.music.sliderbg@0.5"}, {"wait", 2},
        {"press", "ifs_opt_sound.sliders.music.sliderbg@0.2"}, {"wait", 2},
        {"hover", "ifs_opt_sound.sliders.music.sliderbg@0.5"}, {"wait", 2},
        {"hover", "ifs_opt_sound.sliders.music.sliderbg@0.8"}, {"wait", 2},
        {"release"}, {"wait", 2},
    },
    ifs_mp_sessionlist = {
        {"hover", "ifs_mp_sessionlist.listbox.2"}, {"wait", 2},
        {"wheel", 1}, {"wait", 2},
        {"wheel", 1}, {"wait", 2},
        {"wheel", -1}, {"wait", 2},
        {"hover", "ifs_mp_sessionlist.listbox.5"}, {"wait", 2},
    },
    ifs_vkeyboard = {
        {"text", "abc"}, {"wait", 2},
        {"key", "backspace"}, {"wait", 2},
        {"key", "enter"}, {"wait", 2},
    },
}
