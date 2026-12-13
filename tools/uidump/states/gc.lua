ifs_freeform_main.PlayVoice = function(this, name) end
ifs_freeform_main.PromptSave = function(this, force) return false end
ScriptCB_EnterMission = function()
    if(not gUiDumpEnterRefused) then
        gUiDumpEnterRefused = 1
        print("UiDump state EnterMission refused")
    end
end
ScriptCB_LaunchDemo = function(m) print("UiDump state LaunchDemo refused", m) end

ifs_freeform_start_rep(ifs_freeform_main)
ScriptCB_PushScreen("ifs_freeform_main")

gUiDumpGcPlanet = "dag"
gUiDumpGcPopped = nil
gUiDumpGcSaved = {}
gUiDumpGcPushScreen = ScriptCB_PushScreen
gUiDumpGcBattle = { ifs_freeform_battle = 1, ifs_freeform_battle_mode = 1, ifs_freeform_battle_card = 1,
    ifs_freeform_result = 1 }

gUiDump_fnReady = function()
    if(ScriptCB_IsScreenInStack("ifs_freeform_fleet") and not gUiDumpGcPopped) then
        gUiDumpGcPopped = 1
        ScriptCB_PopScreen("ifs_freeform_main")
        return nil
    end
    return gUiDumpGcPopped
end

gUiDump_fnBefore = function(screen, popup)
    local main = ifs_freeform_main
    local planet = gUiDumpGcPlanet
    if(gUiDumpGcBattle[screen]) then
        main:SelectPlanet(nil, planet)
        main.planetNext = planet
    end
    if(screen == "ifs_freeform_battle_mode") then
        gUiDumpGcSaved.modes = main.planetMission[planet]
        main.planetMission[planet] = { con = planet .. "1c_con", ctf = planet .. "1c_ctf" }
    elseif(screen == "ifs_freeform_battle_card") then
        main:SetLaunchMission(main.planetMission[planet].con)
        ifs_freeform_battle_card.defending = nil
        gUiDumpGcSaved.using = ifs_purchase_tech_using[main.playerTeam]
        ifs_purchase_tech_using[main.playerTeam] = { 1, 2, 3 }
    elseif(screen == "ifs_freeform_purchase") then
        ScriptCB_PushScreen = function(name) end
    elseif(screen == "ifs_freeform_result") then
        main:ApplyBattleResult(planet, main.playerTeam)
    elseif(screen == "ifs_freeform_end") then
        main.teamVictory = main.playerTeam
    elseif(screen == "ifs_freeform_ai") then
        main:SetActiveTeam(3 - main.playerTeam)
    end
end

gUiDump_fnAfter = function(screen, popup)
    local main = ifs_freeform_main
    if(screen == "ifs_freeform_battle_mode") then
        main.planetMission[gUiDumpGcPlanet] = gUiDumpGcSaved.modes
    elseif(screen == "ifs_freeform_battle_card") then
        ifs_purchase_tech_using[main.playerTeam] = gUiDumpGcSaved.using
        ifs_freeform_battle_card.defending = nil
    elseif(screen == "ifs_freeform_purchase") then
        ScriptCB_PushScreen = gUiDumpGcPushScreen
    elseif(screen == "ifs_freeform_end") then
        main.teamVictory = nil
    end
end
