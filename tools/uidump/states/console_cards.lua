print("console_cards platform=" .. tostring(ScriptCB_GetPlatform()) .. " gPlatformStr=" .. tostring(gPlatformStr))

ifs_freeform_main.PlayVoice = function(this, name) end
ifs_freeform_main.PromptSave = function(this, force) return false end
ifs_campaign_main.PlayVoice = function(this, name) end
ScriptCB_EnterMission = function() print("cc refused EnterMission") end
ScriptCB_LaunchDemo = function(m) print("cc refused LaunchDemo") end
ActivateBonus = function(team, bonus) print("cc bonus " .. tostring(team) .. " " .. tostring(bonus)) end

gUiDumpCardsSnd = ScriptCB_SndPlaySound
ScriptCB_SndPlaySound = function(...)
    print("cc snd " .. tostring(arg[1]))
    return gUiDumpCardsSnd(unpack(arg))
end

gUiDumpCardsPushScreen = ScriptCB_PushScreen
gUiDumpCardsSetScreen = ScriptCB_SetIFScreen
gUiDumpCardsHeld = { ifs_freeform_main = 1, ifs_freeform_purchase_tech = 1, ifs_freeform_purchase_unit = 1,
    ifs_freeform_battle_card = 1, ifs_campaign_battle_card = 1 }
gUiDumpCardsPlanet = "dag"
gUiDumpCardsSaved = {}

function gUiDumpCardsWrap(Screen, Name)
    local fnAccept = Screen.Input_Accept
    Screen.Input_Accept = function(this, joystick)
        print("cc accept " .. Name .. " " .. tostring(this.CurButton) .. " focus=" .. tostring(this.focus) .. " sel=" .. tostring(this.selected) .. " at=" .. tostring(this.iMouse_x) .. "," .. tostring(this.iMouse_y))
        return fnAccept(this, joystick)
    end
end

gUiDumpCardsWrap(ifs_freeform_purchase_tech, "tech")
gUiDumpCardsWrap(ifs_freeform_purchase_unit, "unit")
gUiDumpCardsWrap(ifs_freeform_battle_card, "card")
gUiDumpCardsWrap(ifs_campaign_battle_card, "ccard")

gUiDumpCardsTechSelected = ifs_freeform_purchase_tech.SetSelected
ifs_freeform_purchase_tech.SetSelected = function(this, i)
    gUiDumpCardsTechSelected(this, i)
    print("cc tech selected " .. tostring(i))
end
gUiDumpCardsTechCursor = ifs_freeform_purchase_tech.SetCursor
ifs_freeform_purchase_tech.SetCursor = function(this, i)
    gUiDumpCardsTechCursor(this, i)
    print("cc tech cursor " .. tostring(i))
end
gUiDumpCardsTechPlace = ifs_freeform_purchase_tech.PlaceUsing
ifs_freeform_purchase_tech.PlaceUsing = function(this, team, position, index)
    gUiDumpCardsTechPlace(this, team, position, index)
    print("cc tech placed " .. tostring(position) .. " " .. tostring(index))
end
gUiDumpCardsUnitSelected = ifs_freeform_purchase_unit.SetSelected
ifs_freeform_purchase_unit.SetSelected = function(this, i)
    gUiDumpCardsUnitSelected(this, i)
    print("cc unit selected " .. tostring(i))
end
gUiDumpCardsBonus = ifs_freeform_battle_card.AcceptBonus
ifs_freeform_battle_card.AcceptBonus = function(this)
    print("cc card accept " .. tostring(this.selected))
    return gUiDumpCardsBonus(this)
end
gUiDumpCardsUpdate = ifs_freeform_battle_card.UpdateAction
ifs_freeform_battle_card.UpdateAction = function(this)
    gUiDumpCardsUpdate(this)
    print("cc card selected " .. tostring(this.selected))
end

gUiDumpCardsCampaignUpdate = ifs_campaign_battle_card.UpdateAction
ifs_campaign_battle_card.UpdateAction = function(this)
    gUiDumpCardsCampaignUpdate(this)
    print("cc ccard selected " .. tostring(this.selected))
end

gUiDump_fnBefore = function(screen, popup)
    local main = ifs_freeform_main
    if(screen == "ifs_freeform_main") then
        ifs_freeform_start_rep(main)
    end
    if(gUiDumpCardsHeld[screen]) then
        ScriptCB_PushScreen = function(name) print("cc held push " .. screen .. " " .. tostring(name)) end
        ScriptCB_SetIFScreen = function(name) print("cc held set " .. screen .. " " .. tostring(name)) end
    end
    if(screen == "ifs_freeform_purchase_tech" or screen == "ifs_freeform_purchase_unit") then
        main:AddResources(nil, 1000)
    elseif(screen == "ifs_freeform_battle_card") then
        main:SelectPlanet(nil, gUiDumpCardsPlanet)
        main.planetNext = gUiDumpCardsPlanet
        main.launchMission = gUiDumpCardsPlanet .. "1c_con"
        ifs_freeform_battle_card.defending = nil
        gUiDumpCardsSaved.using = ifs_purchase_tech_using[main.playerTeam]
        ifs_purchase_tech_using[main.playerTeam] = { 1, 2, 3 }
    elseif(screen == "ifs_campaign_battle_card") then
        local campaign = ifs_campaign_main
        campaign.playerTeam = 1
        campaign.playerSide = "rep"
        campaign.teamName = { [1] = "common.sides.rep.name", [2] = "common.sides.cis.name" }
        gUiDumpCardsSaved.using = ifs_purchase_tech_using[1]
        ifs_purchase_tech_using[1] = { 1, 2, 3 }
    end
    print("cc item " .. screen)
end

gUiDump_fnAfter = function(screen, popup)
    ScriptCB_PushScreen = gUiDumpCardsPushScreen
    ScriptCB_SetIFScreen = gUiDumpCardsSetScreen
    if(screen == "ifs_freeform_battle_card") then
        ifs_purchase_tech_using[ifs_freeform_main.playerTeam] = gUiDumpCardsSaved.using
        ifs_freeform_battle_card.defending = nil
    elseif(screen == "ifs_campaign_battle_card") then
        ifs_purchase_tech_using[1] = gUiDumpCardsSaved.using
        ifs_campaign_battle_card.displayTimer = nil
    end
end

gUiDumpSteps = {
    ifs_freeform_purchase_tech = {
        {"hover", "ifs_freeform_purchase_tech.purchaseItems.2.card"}, {"wait", 60},
        {"hover", "ifs_freeform_purchase_tech.purchaseItems.2.card"}, {"wait", 2},
        {"click", "ifs_freeform_purchase_tech.purchaseItems.2.card"}, {"wait", 60},
        {"hover", "ifs_freeform_purchase_tech.useItems.2.card"}, {"wait", 2},
        {"hover", "ifs_freeform_purchase_tech.useItems.3.card"}, {"wait", 2},
        {"click", "ifs_freeform_purchase_tech.useItems.3.card"}, {"wait", 60},
        {"hover", "ifs_freeform_purchase_tech.purchaseItems.3.card"}, {"wait", 60},
        {"click", "ifs_freeform_purchase_tech.useItems.2.card"}, {"wait", 60},
    },
    ifs_freeform_purchase_unit = {
        {"hover", "ifs_freeform_purchase_unit.purchaseItems.3.body"}, {"wait", 60},
        {"hover", "ifs_freeform_purchase_unit.purchaseItems.3.body"}, {"wait", 2},
        {"click", "ifs_freeform_purchase_unit.purchaseItems.3.body"}, {"wait", 30},
        {"hover", "ifs_freeform_purchase_unit.purchaseItems.2.body"}, {"wait", 60},
    },
    ifs_freeform_battle_card = {
        {"hover", "ifs_freeform_battle_card.useItems.2"}, {"wait", 2},
        {"hover", "ifs_freeform_battle_card.useItems.3"}, {"wait", 2},
        {"hover", "ifs_freeform_battle_card.useItems.3"}, {"wait", 2},
        {"click", "ifs_freeform_battle_card.useItems.3"}, {"wait", 10},
    },
    ifs_campaign_battle_card = {
        {"hover", "ifs_campaign_battle_card.useItems.2"}, {"wait", 2},
        {"hover", "ifs_campaign_battle_card.useItems.3"}, {"wait", 2},
        {"hover", "ifs_campaign_battle_card.useItems.3"}, {"wait", 2},
        {"hover", "ifs_campaign_battle_card.useItems.1"}, {"wait", 2},
        {"click", "ifs_campaign_battle_card.useItems.2"}, {"wait", 10},
    },
}
