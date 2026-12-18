--
-- Copyright (c) 2005 Pandemic Studios, LLC. All rights reserved.
--

ifs_opt_general_vbutton_layout = {
--	yTop = -150,
	yHeight = 35,
	ySpacing = 0, 
-- 	width = 350, -- calculated below based on screen size
	font = "gamefont_small",
	LeftJustify = 1,
	RightJustifyT = 1,
	flashy = 0,
	buttonlist = {
		-- Title is for the left column, string the option (filled in by code later)
		{ tag = "persp", title = "ifs.gameopt.camera", string = "", },
		{ tag = "rumble", title = "ifs.gameopt.rumble", string = "" },
		{ tag = "friendlyfire", title = "ifs.gameopt.friendlyfire", string = "" },
		{ tag = "autoaim", title = "ifs.gameopt.autoaim", string = "" },
		{ tag = "aimassist", title = "ifs.gameopt.aimassist", string = "" },
		{ tag = "stickyreticule", title = "ifs.gameopt.stickyreticule", string = "" },
--		{ tag = "hero", title = "ifs.gameopt.hero", string = "" },
		{ tag = "diff", title = "ifs.gameopt.difficulty", string = "" },
		{ tag = "ttstate", title = "ifs.gameopt.ttstate", string = "" },
		{ tag = "ttreset", title = "", string = "ifs.gameopt.ttreset" },
	},
	nocreatebackground = 1,
}

----------------------------------------------------------------------------------------
-- save the profile in slot 1
----------------------------------------------------------------------------------------

function ifs_opt_general_StartSaveProfile()
	--print("ifs_opt_general_StartSaveProfile")
	
	ifs_saveop.doOp = "SaveProfile"
	ifs_saveop.OnSuccess = ifs_opt_general_SaveProfileSuccess
	ifs_saveop.OnCancel = ifs_opt_general_SaveProfileCancel
	local iProfileIdx = 1 + ScriptCB_GetPrimaryController()
	ifs_saveop.saveName = ScriptCB_GetProfileName(iProfileIdx)
	ifs_saveop.saveProfileNum = iProfileIdx
	ifs_movietrans_PushScreen(ifs_saveop)
end

function ifs_opt_general_SaveProfileSuccess()
	--print("ifs_opt_general_SaveProfileSuccess")
	local this = ifs_opt_general
	
	-- exit ifs_saveop
	ScriptCB_PopScreen()

	-- Replace current screen with next screen from tabs
	if(this.NextScreen ~= -1) then
		ScriptCB_SetIFScreen(this.NextScreen)
	else
		this:Input_Back(1)
	end
	this.NextScreen = nil
end

function ifs_opt_general_SaveProfileCancel()
	local this = ifs_opt_general
	
	-- exit ifs_saveop
	ScriptCB_PopScreen()

	-- Replace current screen with next screen from tabs
	if(this.NextScreen ~= -1) then
		ScriptCB_SetIFScreen(this.NextScreen)
	else
		this:Input_Back(1)
	end
	this.NextScreen = nil
end

function ifs_opt_general_fnGetOpts()
	local iToolTips = Settings.Get("Core.ToolTips")
	return {
		bFirstPerson = Settings.Get("Core.FirstPerson"),
		bFirstPersonFlyer = Settings.Get("Core.FirstPersonFlyer"),
		bRumble = Settings.Get("Core.Rumble"),
		bAutoAim = Settings.Get("Core.AutoAim"),
		iFriendlyFire = Settings.Get("Core.FriendlyFire"),
		bHeroes = Settings.Get("Core.Heroes"),
		iDifficulty = Settings.Get("Core.Difficulty"),
		bToolTips = iToolTips == 3,
		bToolTipAuto = iToolTips == 2,
		bAimAssist = Settings.Get("Core.AimAssist"),
		bStickyReticule = Settings.Get("Core.StickyReticule"),
		bFlyerRolling = Settings.Get("Core.FlyerRolling"),
		bObjectiveDetails = Settings.Get("Core.ObjectiveDetails"),
		bMovieSubtitles = Settings.Get("Core.MovieSubtitles"),
		bSoldierHints = Settings.Get("Core.SoldierHints"),
		iReticuleAlpha = Settings.Get("Core.ReticuleAlpha"),
	}
end

function ifs_opt_general_fnSetOpts(opts)
	Settings.Set({
		["Core.FirstPerson"] = opts.bFirstPerson,
		["Core.FirstPersonFlyer"] = opts.bFirstPersonFlyer,
		["Core.Rumble"] = opts.bRumble,
		["Core.AutoAim"] = opts.bAutoAim,
		["Core.FriendlyFire"] = opts.iFriendlyFire,
		["Core.Heroes"] = opts.bHeroes,
		["Core.AimAssist"] = opts.bAimAssist,
		["Core.StickyReticule"] = opts.bStickyReticule,
		["Core.FlyerRolling"] = opts.bFlyerRolling,
		["Core.ObjectiveDetails"] = opts.bObjectiveDetails,
		["Core.MovieSubtitles"] = opts.bMovieSubtitles,
		["Core.SoldierHints"] = opts.bSoldierHints,
		["Core.ReticuleAlpha"] = opts.iReticuleAlpha,
		["Core.Difficulty"] = opts.iDifficulty,
	})
end

-- Helper function, sets text of all the strings
function ifs_opt_general_fnUpdateStrings(this)
	this.GeneralOpts = ifs_opt_general_fnGetOpts()

	if(this.Helptext_Accept) then
		if(this.CurButton == "ttreset") then
			IFText_fnSetString(this.Helptext_Accept.helpstr,"common.select")
		else
			IFText_fnSetString(this.Helptext_Accept.helpstr,"common.change")
		end
		gHelptext_fnMoveIcon(this.Helptext_Accept)
	end
	
	if(gPlatformStr == "PC") and this.bShellMode then
		IFObj_fnSetVis(this.cancelbutton, ScriptCB_HasProfileChanged())
	end
end

function ifs_opt_general_fnUiSync(this)
	if(not this.bUi) then
		return
	end
	local h = this.uiHandle
	local c = this.formcontainergeneral
	local form = c.form
	local bFull = (c.UseSafezone == 0)
	local ox = gUi_fnScreenX(c.ScreenRelativeX or 0, 0, bFull)
	local oy = gUi_fnScreenY(c.ScreenRelativeY or 0, 0, bFull)
	local bLists = ScriptCB_UiSetList(h, "rows", (Form_UiRows(this, form, oy)))
	bLists = ScriptCB_UiSetList(h, "tabs1", ifelem_tabmanager_fnUiTabs(this, gPCMainTabsLayout, nil)) and bLists
	bLists = ScriptCB_UiSetList(h, "tabs2", ifelem_tabmanager_fnUiTabs(this, gPCOptionsTabsLayout, 1)) and bLists
	bLists = ScriptCB_UiSetList(h, "bb", gUi_fnBottomRow(this, gUi_tOptBottom)) and bLists
	if(not bLists) then
		gUi_fnRefused(this)
		return
	end
	ScriptCB_UiSet(h, "fw", gUi_fWu)
	ScriptCB_UiSet(h, "fh", gUi_fHu)
	ScriptCB_UiSet(h, "tab_h", ifelem_tabmanager_fnUiTabH(this, 1))
	Form_UiGeo(this, form, ox, oy)
	ScriptCB_UiSet(h, "title_show", not this.bPCTitleHidden)
	ScriptCB_UiSet(h, "title_profile", this.uiTitleProfile or gUi_fnText(""))
	ScriptCB_UiSet(h, "title_version", this.uiTitleVersion or gUi_fnText(""))
end

function ifs_opt_general_fnUiMap(this, target)
	local id = this.uiHover
	if(not id) then
		return
	end
	local _, _, kind, rest = string.find(id, "^(%a%a)_(.+)$")
	if(not gUi_fnMapCommon(this, target, kind, rest)) then
		ifelem_tabmanager_fnUiMap(this, kind, rest)
	end
end

function ifs_opt_general_ShowHideButtons( this )
	ShowHideVerticalText(this.buttonlabels,ifs_opt_general_vbutton_layout)
	ShowHideVerticalButtons(this.buttons,ifs_opt_general_vbutton_layout)
end

local image_background = nil
if( 1 ) then
--if( gPCBetaBuild ) then
	if( ScriptCB_GetShellActive() ) then
		--print("set background iface_bg_1")
		image_background = "iface_bg_1"
	end
end

function ifs_opt_general_fnBoolToSelValue(bValue)
	if ( bValue == true ) then
		return 2
	else
		return 1
	end
end

function ifs_opt_general_fnApplySettings(this)
	local generalForm = this.formcontainergeneral.form
	this.GeneralOpts = ifs_opt_general_fnGetOpts()
	
	this.GeneralOpts = ifs_opt_general_fnGetOpts()

	local ff = 2
	if ( this.GeneralOpts.iFriendlyFire < 1 ) then
		ff = 1
	end
	local tt = 1
	if ( this.GeneralOpts.bToolTips ) then
		tt = 3
	elseif ( this.GeneralOpts.bToolTipAuto ) then
		tt = 2
	end

	generalForm.elements["diff"].selValue = this.GeneralOpts.iDifficulty - 1
	generalForm.elements["persp"].selValue = ifs_opt_general_fnBoolToSelValue(not this.GeneralOpts.bFirstPerson)
	generalForm.elements["rumble"].selValue = ifs_opt_general_fnBoolToSelValue(this.GeneralOpts.bRumble)
	generalForm.elements["friendlyfire"].selValue = ff
	generalForm.elements["autoaim"].selValue = ifs_opt_general_fnBoolToSelValue(this.GeneralOpts.bAutoAim)
	generalForm.elements["aimassist"].selValue = ifs_opt_general_fnBoolToSelValue(this.GeneralOpts.bAimAssist)
	generalForm.elements["stickyreticule"].selValue = ifs_opt_general_fnBoolToSelValue(this.GeneralOpts.bStickyReticule)
	generalForm.elements["soldierhints"].selValue = ifs_opt_general_fnBoolToSelValue(this.GeneralOpts.bSoldierHints)
	generalForm.elements["reticulealpha"].selValue = 1 - this.GeneralOpts.iReticuleAlpha
	generalForm.elements["subtitles"].selValue = ifs_opt_general_fnBoolToSelValue(this.GeneralOpts.bMovieSubtitles)
	--generalForm.elements["hero"].selValue = ifs_opt_general_fnBoolToSelValue(this.GeneralOpts.bHeroes)
	generalForm.elements["ttstate"].selValue = tt
	--generalForm.elements["ttreset"].selValue = 1
end

ifs_opt_general = NewIFShellScreen {
	nologo = 1,
    movieIntro      = nil, -- played before the screen is displayed
    movieBackground = nil, -- played while the screen is displayed
	bNohelptext_backPC = 1,
	bg_texture = image_background,
	OnUiEvent = gUi_fnOnEvent,

	uiParts = function(this)
		return { this.formcontainergeneral, this.resetbutton, this.donebutton, this.cancelbutton }
	end,

	HandleMouse = function(this, x, y)
		if(not this.bUi) then
			gIFShellScreenTemplate_fnHandleMouse(this, x, y)
			return
		end
		gUi_fnMouse(this, x, y, gIFShellScreenTemplate_fnHandleMouse, ifs_opt_general_fnUiMap, ifs_opt_general)
	end,

--	title = NewIFText {
--		string = "ifs.GameOpt.title",
--		font = "gamefont_large",
--		y = 5,
--		textw = 460, -- center on screen. Fixme: do real centering!
--		ScreenRelativeX = 0.5, -- center
--		ScreenRelativeY = 0, -- top
--		inert = 1, -- delete out of Lua mem when pushed to C
--		nocreatebackground = 1,
--	},

	-- When entering this screen, check if we need to save (triggered
	-- by a subscreen or something). If so, start that process.
	Enter = function(this, bFwd)
		Settings.Begin("General")
		this.bResetProfile = nil --default to not resetting the profile
		
		if(gPlatformStr == "PC") then
			-- use shell mode?
			this.bShellMode = 
				ScriptCB_GetShellActive() and 
				ScriptCB_GetGameRules() ~= "metagame" and 
				ScriptCB_GetGameRules() ~= "campaign"
			if(gUi_fnEnter(this, "opt_general.rml", "ifs_opt_general")) then
				this.uiForms = { this.formcontainergeneral.form }
				this.uiButtons = { back = this.cancelbutton, reset = this.resetbutton, ok = this.donebutton }
			end

			-- if in the shell...
			if( this.bShellMode ) then
				-- hide done and cancel buttons
				IFObj_fnSetVis(this.donebutton, 1)
				IFObj_fnSetVis(this.cancelbutton, false)
				
				-- show options and general tabs
				ifs_main.option_mp = nil		-- set to option			
				ifelem_tabmanager_SetSelected(this, gPCMainTabsLayout, "_tab_options")
				ifelem_tabmanager_SetSelected(this, gPCOptionsTabsLayout, "_tab_general", 1)
				
				-- set pc profile & title version text
				UpdatePCTitleText(this)
			else
				-- show done and cancel buttons
				IFObj_fnSetVis(this.donebutton, true)
				IFObj_fnSetVis(this.cancelbutton, true)
				
				-- show general tabs
                ifelem_tabmanager_SelectTabGroup(this, nil, 1, nil)
                ifelem_tabmanager_SetSelected(this, gPCOptionsTabsLayout, "_tab_general", 1)
                
                -- hide PC profile & title version text
                HidePCTitleText(this)
			end
			
			-- dim tabs for PC Demo
			ifs_DimTabsPCDemo(this)
			gUi_fnViews(this)
		end
		
		local generalForm = this.formcontainergeneral.form
		gIFShellScreenTemplate_fnEnter(this, bFwd) -- call default enter function      
		Form_Enter(generalForm, bFwd)

		--this:ApplySettings()
		ifs_opt_general_fnApplySettings(this)

		generalForm.elements["persp"].hidden = true
		generalForm.elements["rumble"].hidden = (gPlatformStr == "PC")
		generalForm.elements["friendlyfire"].hidden = not ScriptCB_GetShellActive() or gDemoBuild
		generalForm.elements["aimassist"].hidden = (gPlatformStr == "PC")
		generalForm.elements["autoaim"].hidden = ScriptCB_IsNetworkOn() or (gPlatformStr == "PC")
		generalForm.elements["stickyreticule"].hidden = (gPlatformStr == "PC")
		--generalForm.elements["ttreset"].hidden = (gPlatformStr == "PC")
		
		SetCurButton(this.CurButton)
		Form_ShowHideElements(generalForm)

		--AnimationMgr_AddAnimation(this.buttonlabels, {fStartAlpha = 0, fEndAlpha = 1,})
		ifs_opt_general_fnUpdateStrings(this)
		
		Form_SetValues(generalForm)
		Form_SyncSettingsBlock(generalForm)
		ifs_opt_general_fnUiSync(this)

		-- For foreign languages, 'reset tooltips' may need a switch to a
		-- smaller font
		--RoundIFButtonLabel_fnSetString(this.buttons.ttreset,"ifs.gameopt.ttreset")

----		this.buttons.rumble.hidden = (gPlatformStr == "PC")
----		this.buttonlabels.rumble.hidden = (gPlatformStr == "PC")
----		this.buttons.friendlyfire.hidden = not ScriptCB_GetShellActive() or gDemoBuild	
----		this.buttonlabels.friendlyfire.hidden = not ScriptCB_GetShellActive() or gDemoBuild
		--this.buttonlabels.autoaim.hidden = ScriptCB_IsNetworkOn() --or (gPlatformStr == "PC")
----		this.buttons.autoaim.hidden = ScriptCB_IsNetworkOn() --or (gPlatformStr == "PC")

		-- removed from PC because the higher-ups said so.
----		this.buttons.aimassist.hidden = (gPlatformStr == "PC")
----		this.buttonlabels.aimassist.hidden = (gPlatformStr == "PC")
----		this.buttons.stickyreticule.hidden = (gPlatformStr == "PC")
----		this.buttonlabels.stickyreticule.hidden = (gPlatformStr == "PC")
		
		-- if we're in the game, hide the "hero" option, since we can't change that mid game
-- 		this.buttons.hero.hidden = not ScriptCB_GetShellActive() or gDemoBuild
-- 		this.buttonlabels.hero.hidden = not ScriptCB_GetShellActive() or gDemoBuild

----		this.buttons.ttreset.hidden = (gPlatformStr == "PC")
----		this.buttonlabels.ttreset.hidden = (gPlatformStr == "PC")
--		this.buttons.ttstate.hidden = (gPlatformStr == "PC")
--		this.buttonlabels.ttstate.hidden = (gPlatformStr == "PC")

----		this.buttonlabels.rumble.hidden = (gPlatformStr == "PC")
		--this.buttons.autoaim.hidden = (gPlatformStr == "PC")
	end, -- function Enter()
	
	Exit = function(this)
		if( this.bResetProfile ) then
			Settings.Cancel("General")
		else
			Settings.Apply("General", true)
		end
		if(gCurHiliteButton) then
			IFButton_fnSelect(gCurHiliteButton,nil)
		end
		gUi_fnExit(this)
	end,

	Input_Accept = function(this) 
		-- If base class handled this work, then we're done
		--if(gShellScreen_fnDefaultInputAccept(this)) then
		--	return
		--end

		-- If the tab manager handled this event, then we're done
		if(gPlatformStr == "PC") then
			-- Check tabs to see if we have a hit
			this.NextScreen = ifelem_tabmanager_HandleInputAccept(this, gPCOptionsTabsLayout, 1, 1)
			if(not this.NextScreen) then
				this.NextScreen = ifelem_tabmanager_HandleInputAccept(this, gPCMainTabsLayout, nil, 1)
			end
			
			-- If nextscreen was handled via a callback, we're done
			if(this.NextScreen == -1) then
				this.NextScreen = nil
				return
			end
			
			if(this.NextScreen) then
				if(ScriptCB_IsCurProfileDirty()) then
					ifs_opt_general_StartSaveProfile()
					return
				else
					-- No need to save. Just jump there
					ScriptCB_SetIFScreen(this.NextScreen)
					this.NextScreen = nil
					return
				end
			end -- this.Nextscreen is valid (i.e. clicked on a tab)
		end -- cur platform == PC
		
		if (Form_InputAccept(this.formcontainergeneral.form) == true) then
			return
		end

		if (this.CurButton == "_back") then
 			this.bResetProfile = 1
 			this:Input_Back(1)
 		elseif (this.CurButton == "_ok") then
			ifelm_shellscreen_fnPlaySound(this.acceptSound)
			this.bResetProfile = nil
			Settings.Apply("General")
			if(ScriptCB_IsCurProfileDirty()) then
				this.NextScreen = -1 -- flag special behavior
				ifs_opt_general_StartSaveProfile()
			else
				this:Input_Back(1)
			end
		elseif (this.CurButton == "reset") then
			ifelm_shellscreen_fnPlaySound(this.acceptSound)
			ScriptCB_ResetGameOptionsToDefault()
			ifs_opt_general_fnUpdateStrings(this)
			--this:ApplySettings()
			ifs_opt_general_fnApplySettings(this)
			Form_SetValues(this.formcontainergeneral.form)
			Form_ResetSettingsBlock(this.formcontainergeneral.form)
		else
			-- Act like 'right' was hit. This reduces duplicated code.
			--this:Input_GeneralRight()
 		end
	end,

	ApplySettings = function(this)
	end,
	
	UpdateGeneralOptionBools = function(this)
		local opts = this.GeneralOpts
		local generalForm = this.formcontainergeneral.form
		opts.bFirstPerson = ( generalForm.elements["persp"].selValue == 1 )
		opts.bRumble = generalForm.elements["rumble"].selValue == 2
		opts.bAutoAim = generalForm.elements["autoaim"].selValue == 2
		opts.bAimAssist = generalForm.elements["aimassist"].selValue == 2
		opts.bStickyReticule = generalForm.elements["stickyreticule"].selValue == 2
		opts.bSoldierHints = generalForm.elements["soldierhints"].selValue == 2
		opts.bMovieSubtitles = generalForm.elements["subtitles"].selValue == 2
	end,

	OnRadioChanged = function(buttongroup, btnNum)
		local this = ifs_opt_general
		local generalForm = this.formcontainergeneral.form

		if ( buttongroup.tag == "friendlyfire" ) then
			this.GeneralOpts.iFriendlyFire = 100 - this.GeneralOpts.iFriendlyFire
		elseif ( buttongroup.tag == "diff" ) then
			-- 'easy' is 1, but there is no easy.
			this.GeneralOpts.iDifficulty = btnNum + 1
		elseif ( buttongroup.tag == "ttstate" ) then
			Settings.Set("Core.ToolTips", btnNum)
		end

		generalForm.elements[buttongroup.tag].selValue = btnNum
		this:UpdateGeneralOptionBools()

		Form_SetValues(this.formcontainergeneral.form)
		ifs_opt_general_fnSetOpts(this.GeneralOpts)
		ifs_opt_general_fnUpdateStrings(this)
	end,

    OnElementChanged = function(form, element)
		local this = ifs_opt_general
		local generalForm = this.formcontainergeneral.form
		this.GeneralOpts = ifs_opt_general_fnGetOpts()
		
		if ( element.tag == "reticulealpha" ) then
			ScriptCB_SetReticuleTransparency(1 - element.selValue)
			this.GeneralOpts.iReticuleAlpha = 1 - element.selValue
		end
		
		ifs_opt_general_fnSetOpts(this.GeneralOpts)
		Form_SetValues(this.formcontainergeneral.form)
		ifs_opt_general_fnUpdateStrings(this)
	end,


	Input_GeneralLeft = function(this)
	end,

	Input_Back = function(this)
		if (gPlatformStr == "PC") and this.bShellMode then
			-- rethink interface state, but don't leave
			this:Exit(false)
			this:Enter(true)
		else
				ScriptCB_PopScreen()
		end
	end,

	Input_Start = function(this)
		if not this.bShellMode then
 			this.bResetProfile = 1
			ScriptCB_PopScreen()
		end
	end,
	
	Input_GeneralRight = function(this)
		local button_changed = nil
		if(this.CurButton == "persp") then
			this.GeneralOpts.bFirstPerson = not this.GeneralOpts.bFirstPerson
			button_changed = 1
		elseif (this.CurButton == "rumble") then
			this.GeneralOpts.bRumble = not this.GeneralOpts.bRumble
			button_changed = 1
		elseif (this.CurButton == "friendlyfire") then
			this.GeneralOpts.iFriendlyFire = 100 - this.GeneralOpts.iFriendlyFire
			button_changed = 1
		elseif (this.CurButton == "autoaim") then
			this.GeneralOpts.bAutoAim = not this.GeneralOpts.bAutoAim
			button_changed = 1
		elseif (this.CurButton == "aimassist") then
			this.GeneralOpts.bAimAssist = not this.GeneralOpts.bAimAssist
			button_changed = 1
		elseif (this.CurButton == "stickyreticule") then
			this.GeneralOpts.bStickyReticule = not this.GeneralOpts.bStickyReticule
			button_changed = 1
-- 		elseif (this.CurButton == "hero") then
-- 			this.GeneralOpts.bHeroes = not this.GeneralOpts.bHeroes
-- 			button_changed = 1
		elseif (this.CurButton == "diff") then
			local CurDiff = this.GeneralOpts.iDifficulty
			local NewDiff
			if(CurDiff < 3) then
				NewDiff = 3 -- hard
			else
				NewDiff = 2 -- medium
			end
			this.GeneralOpts.iDifficulty = NewDiff
			button_changed = 1
		elseif (this.CurButton == "ttstate") then
			ScriptCB_NextToolTipState();
			button_changed = 1
		end
		ifs_opt_general_fnSetOpts(this.GeneralOpts)
		ifs_opt_general_fnUpdateStrings(this)
		
		Form_SetValues(this.formcontainergeneral.form)
		
		if button_changed then
			ifelm_shellscreen_fnPlaySound(this.acceptSound)
		end
	end,

	Input_GeneralUp = function(this)
		-- If base class handled this work, then we're done
		if(gShellScreen_fnDefaultInputUp(this)) then
			return
		end

		gDefault_Input_GeneralUp(this)
	end,

	Input_GeneralDown = function(this)
		-- If base class handled this work, then we're done
		if(gShellScreen_fnDefaultInputDown(this)) then
			return
		end

		gDefault_Input_GeneralDown(this)
	end,
	
    Update = function(this, fDt)
        gIFShellScreenTemplate_fnUpdate(this, fDt)  -- always call base class
        Form_Update(this.formcontainergeneral.form, fDt)
		ifs_opt_general_fnUiSync(this)
	end
}

ifs_opt_general_layout = {
	yTop = 25,
	yHeight = 30,
	ySpacing = 5,
	bUseYSpacing = 1,
	xSpacing = 20,
	font = "gamefont_small",
	flashy = 0,
	width = 300,
	elements = {
		{ tag = "diff", title = "ifs.gameopt.difficulty", fnChanged = ifs_opt_general.OnRadioChanged, selValue = 1, control = "radio", values = {"ifs.difficulty.medium", "ifs.difficulty.hard"}},
		{ tag = "persp", title = "ifs.gameopt.camera", fnChanged = ifs_opt_general.OnRadioChanged, selValue = 1, control = "radio", values = {"ifs.GameOpt.cam_cockpit", "ifs.GameOpt.cam_forward"}},
		{ tag = "rumble", title = "ifs.gameopt.rumble", fnChanged = ifs_opt_general.OnRadioChanged, selValue = 1, control = "radio", values = {"common.off", "common.on"}},
		{ tag = "friendlyfire", title = "ifs.gameopt.friendlyfire", fnChanged = ifs_opt_general.OnRadioChanged, selValue = 1, control = "radio", values = {"common.off", "common.on"}},
		{ tag = "autoaim", title = "ifs.gameopt.autoaim", fnChanged = ifs_opt_general.OnRadioChanged, selValue = 1, control = "radio", values = {"common.off", "common.on"}},
		{ tag = "aimassist", title = "ifs.gameopt.aimassist", fnChanged = ifs_opt_general.OnRadioChanged, selValue = 1, control = "radio", values = {"common.off", "common.on"}},
		{ tag = "stickyreticule", title = "ifs.gameopt.stickyreticule", fnChanged = ifs_opt_general.OnRadioChanged, selValue = 1, control = "radio", values = {"common.off", "common.on"}},
		{ tag = "soldierhints", title = "ifs.gameopt.soldierhint", fnChanged = ifs_opt_general.OnRadioChanged, selValue = 1, control = "radio", values = {"common.off", "common.on"}},
--		{ tag = "hero", title = "ifs.gameopt.hero", string = "" },
		{ tag = "ttstate", title = "ifs.gameopt.ttstate", fnChanged = ifs_opt_general.OnRadioChanged, selValue = 1, control = "radio", values = {"ifs.GameOpt.tt_off", "ifs.GameOpt.tt_auto", "ifs.GameOpt.tt_on"}},
        --{ tag = "lightingquality", title = "ifs.videoopt.lightingquality", selValue = 1, control = "dropdown", values = {"ifs.VideoOpt.low", "ifs.VideoOpt.med", "ifs.VideoOpt.high"} },
        { tag = "subtitles", title = "ifs.gameopt.moviesubtitles", fnChanged = ifs_opt_general.OnRadioChanged, selValue = 1, control = "radio", values = {"common.off", "common.on"}, },
		--{ tag = "ttreset", title = "", fnChanged = ifs_opt_general.OnRadioChanged, selValue = 1, control = "radio", values = {"common.select", "common.change"}},
        --{ tag = "viewdistance", title = "ifs.VideoOpt.viewdistance", selValue = 0.5, control = "slider", minValue = 0.0, maxValue = 1.0 },
		{ tag = "reticulealpha", title = "ifs.gameopt.reticulealpha", fnChanged = ifs_opt_general.OnElementChanged, selValue = 1.0, control = "slider", minValue = 0.0, maxValue = 1.0},
	}
}


function ifs_opt_general_fnBuildScreen(this)
	local w
	local h
	w,h = ScriptCB_GetSafeScreenInfo()
	
	-- add pc profile & title version text
	AddPCTitleText( this )
	
	ifs_opt_general_layout.width = w * 0.5
	this.formcontainergeneral = NewIFContainer {
		ScreenRelativeX = 0.5,
		ScreenRelativeY = 0.28,
		x = 0,
		y = 0,
	}
	for i, element in ipairs(ifs_opt_general_layout.elements) do
		if element.tag == "ttstate" then
			element.width = w * 0.75 * 0.5
		end
	end
	Form_AppendSettingsBlock(this.formcontainergeneral, ifs_opt_general_layout, "General")
	Form_CreateVertical(this.formcontainergeneral, ifs_opt_general_layout)
	this.formcontainergeneral.form.radiobuttons.x = 0
	this.formcontainergeneral.form.sliders.x = ifs_opt_general_layout.width * 0.5 
	this.formcontainergeneral.form.buttons.x = ifs_opt_general_layout.width + 35
	Form_UiPin(this.formcontainergeneral.form)

	if( not ScriptCB_GetShellActive() ) then	
		local aw, ah, av, awide, sw = ScriptCB_GetScreenInfo()
		this.Background = NewIFImage 
		{
 				ZPos = 255, 
 				x = w/2,  --centered on the x
 				y = h/2, -- inertUVs = 1,
 				alpha = 1,
 				localpos_l = -sw, localpos_t = -h/1.5,
 				localpos_r = sw, localpos_b =  h/1.5,
				texture = "opaque_black",
				ColorR = 0, ColorG = 0, ColorB = 0, -- black
 		}
 	end
 	
	-- Accept/Cancel buttons are PC only
	if(gPlatformStr == "PC") then

		-- Add tabs to screen
		ifelem_tabmanager_Create(this, gPCMainTabsLayout, gPCOptionsTabsLayout)

		local BackButtonW = 150 -- made 130 to fix 6198 on PC - NM 8/18/04
		local BackButtonH = 25
		
		this.cancelbutton =	NewPCIFButton -- NewRoundIFButton 
		{
			ScreenRelativeX = 0.0, -- left
			ScreenRelativeY = 1.0, -- bottom
			y = -15, -- just above bottom
			x = BackButtonW * 0.5,
			btnw = BackButtonW, 
			btnh = BackButtonH,
			font = "gamefont_medium", 
			bg_width = BackButtonW, 
			noTransitionFlash = 1,
			tag = "_back",
			bInertPos = 1,
			string = "common.cancel",
		}
        
		this.resetbutton = NewPCIFButton
		{
			ScreenRelativeX = 0.5, -- right
			ScreenRelativeY = 1.0, -- bottom
			x = 0,
			y = -15, -- just above bottom						
			btnw = BackButtonW * 1.5,
			btnh = BackButtonH,
			font = "gamefont_medium",
			noTransitionFlash = 1,
			tag = "reset",
			bInertPos = 1,
			string = "common.reset",
		}
		
		this.donebutton = NewPCIFButton -- NewRoundIFButton 
		{
			ScreenRelativeX = 1.0, -- right
			ScreenRelativeY = 1.0, -- bottom
			y = -15, -- just above bottom
			x = -BackButtonW * 0.5,
			btnw = BackButtonW, 
			btnh = BackButtonH,
			font = "gamefont_medium", 
			bg_width = BackButtonW, 
			noTransitionFlash = 1,
			tag = "_ok",
			bInertPos = 1,
			string = "common.accept"
		}
	end
end

ifs_opt_general_fnBuildScreen(ifs_opt_general)
ifs_opt_general_fnBuildScreen = nil
AddIFScreen(ifs_opt_general,"ifs_opt_general")
ifs_opt_general = DoPostDelete(ifs_opt_general)

ifs_opt_mods_iMaxRows = 256

function ifs_opt_mods_fnTabOn()
	local i
	for i = 1, table.getn(gPCOptionsTabsLayout or {}) do
		if(gPCOptionsTabsLayout[i].tag == "_tab_mods") then
			return true
		end
	end
	return false
end

function ifs_opt_mods_fnRegistries()
	local out = {}
	local regs = Settings.Registries()
	local i, j
	for i = 1, table.getn(regs) do
		local list = Settings.List(regs[i].name) or {}
		local mine = {}
		for j = 1, table.getn(list) do
			if(list[j].owner ~= "Core") then
				table.insert(mine, list[j])
			end
		end
		if(table.getn(mine) > 0) then
			table.insert(out, { name = regs[i].name, label = regs[i].label, depth = regs[i].depth, entries = mine })
		end
	end
	return out
end

function ifs_opt_mods_fnNumber(e, v)
	local step = Form_SettingsStep(e)
	local d = 0
	if(math.abs(step - math.floor(step + 0.5)) > 0.0001) then
		d = 1
		if(math.abs(step * 10 - math.floor(step * 10 + 0.5)) > 0.0001) then
			d = 2
		end
	end
	return gUi_fnUStr(string.format("%." .. d .. "f", v) .. (e.suffix or ""))
end

function ifs_opt_mods_fnHoverRow(this)
	local _, _, kind, n = string.find(this.uiHover or "", "^m(%a%a)_(%d+)")
	return kind, tonumber(n)
end

function ifs_opt_mods_fnBuild(this)
	local regs = ifs_opt_mods_fnRegistries()
	local list = {}
	local i, j
	for i = 1, table.getn(regs) do
		local reg = regs[i]
		local shown = {}
		for j = 1, table.getn(reg.entries) do
			if(reg.entries[j].visible) then
				table.insert(shown, reg.entries[j])
			end
		end
		if(table.getn(shown) > 0) then
			table.insert(list, { header = reg })
			for j = 1, table.getn(shown) do
				table.insert(list, { e = shown[j] })
			end
		end
	end
	if(table.getn(list) > ifs_opt_mods_iMaxRows) then
		if(not this.bLoggedCap) then
			this.bLoggedCap = 1
			print("ifs_opt_mods: " .. table.getn(list) .. " rows, only the first " .. ifs_opt_mods_iMaxRows .. " are shown")
		end
		for i = table.getn(list), ifs_opt_mods_iMaxRows + 1, -1 do
			list[i] = nil
		end
	end
	return list
end

function ifs_opt_mods_fnFocus(this, list)
	local old = this.focusId
	local idx = nil
	local i
	for i = 1, table.getn(list) do
		local e = list[i].e
		if(e and e.enabled and e.id == old) then
			idx = i
		end
	end
	if(not idx) then
		local from = this.focusIdx or 1
		for i = from, table.getn(list) do
			if(not idx and list[i].e and list[i].e.enabled) then
				idx = i
			end
		end
		for i = math.min(from, table.getn(list)), 1, -1 do
			if(not idx and list[i].e and list[i].e.enabled) then
				idx = i
			end
		end
	end
	this.focusIdx = idx
	this.focusId = idx and list[idx].e.id
	return idx
end

function ifs_opt_mods_fnMove(this, d)
	local list = this.uiList or {}
	local i = (this.focusIdx or 0) + d
	while(list[i]) do
		if(list[i].e and list[i].e.enabled) then
			this.focusIdx = i
			this.focusId = list[i].e.id
			this.uiScrollTo = "row_" .. i
			ifelm_shellscreen_fnPlaySound(this.selectSound)
			return
		end
		i = i + d
	end
end

function ifs_opt_mods_fnStep(this, e, d)
	if(not e or not e.enabled) then
		return
	end
	if(e.type == "slider") then
		Settings.Set(e.id, Form_SettingsSnap(e, Form_SettingsSnap(e, e.value or e.min) + d * Form_SettingsStep(e)))
	elseif(e.type == "switch") then
		Settings.Set(e.id, d > 0)
	else
		local opts = Form_SettingsOptions(e)
		local k = Form_SettingsSel(e, e.value) + d
		if(opts[k]) then
			Settings.Set(e.id, opts[k].value)
		end
	end
	ifelm_shellscreen_fnPlaySound(this.selectSound)
end

function ifs_opt_mods_fnOpen(this, n)
	local r = this.uiList and this.uiList[n]
	local e = r and r.e
	local count = e and table.getn(Form_SettingsOptions(e)) or 0
	if(count == 0 or not e.enabled) then
		return
	end
	this.listOpen = n
	this.listCursor = Form_SettingsSel(e, e.value)
	this.listFirst = 1
	this.uiScrollTo = "row_" .. n
	ifelm_shellscreen_fnPlaySound(this.acceptSound)
end

function ifs_opt_mods_fnPick(this, k)
	local r = this.uiList and this.uiList[this.listOpen]
	this.listOpen = nil
	local opts = r and r.e and Form_SettingsOptions(r.e) or {}
	if(k and opts[k]) then
		Settings.Set(r.e.id, opts[k].value)
		ifelm_shellscreen_fnPlaySound(this.acceptSound)
	end
end

function ifs_opt_mods_fnRowAccept(this)
	local id = this.uiHover or ""
	if(this.listOpen) then
		local _, _, li = string.find(id, "^li_(%d+)$")
		ifs_opt_mods_fnPick(this, tonumber(li))
		return 1
	end
	local _, _, kind, n, b = string.find(id, "^m(%a%a)_(%d+)_?(%d*)$")
	local r = kind and this.uiList and this.uiList[tonumber(n)]
	if(not r) then
		return nil
	end
	local e = r.e
	if(not e or not e.enabled) then
		return 1
	end
	if(kind == "sl") then
		Settings.Set(e.id, Form_SettingsSnap(e, e.min + (this.uiHoverX or 0) * (e.max - e.min)))
	elseif(kind == "rb" and (b == "1" or b == "2")) then
		ifelm_shellscreen_fnPlaySound(this.acceptSound)
		Settings.Set(e.id, b == "2")
	elseif(kind == "dd") then
		ifs_opt_mods_fnOpen(this, tonumber(n))
	end
	return 1
end

function ifs_opt_mods_fnKeyAccept(this)
	if(this.listOpen) then
		ifs_opt_mods_fnPick(this, this.listCursor)
		return
	end
	local r = this.uiList and this.focusIdx and this.uiList[this.focusIdx]
	local e = r and r.e
	if(not e or not e.enabled) then
		return
	end
	if(e.type == "choice") then
		ifs_opt_mods_fnOpen(this, this.focusIdx)
	elseif(e.type == "switch") then
		Settings.Set(e.id, not e.value)
		ifelm_shellscreen_fnPlaySound(this.acceptSound)
	end
end

function ifs_opt_mods_fnEach(this, fn)
	local i
	for i = 1, table.getn(this.modRegs or {}) do
		fn(this.modRegs[i], true)
	end
end

function ifs_opt_mods_fnReset(this)
	local list = this.uiList or {}
	local i
	this.listOpen = nil
	for i = 1, table.getn(list) do
		local e = list[i].e
		if(e and e.visible and e.enabled and e.value ~= e.default) then
			Settings.Set(e.id, e.default)
		end
	end
end

function ifs_opt_mods_fnLeave(this)
	if(this.bShellMode) then
		this:Exit(false)
		this:Enter(true)
	else
		ScriptCB_PopScreen()
	end
end

function ifs_opt_mods_fnUiSync(this)
	if(not this.bUi) then
		return
	end
	local h = this.uiHandle
	local gc = ifs_opt_general.formcontainergeneral
	local gform = gc.form
	local bFull = (gc.UseSafezone == 0)
	local ox = gUi_fnScreenX(gc.ScreenRelativeX or 0, 0, bFull)
	local oy = gUi_fnScreenY(gc.ScreenRelativeY or 0, 0, bFull)
	local font = "gamefont_small"
	local pitch = ScriptCB_GetFontHeight(font) + gButtonHeightPad + gButtonGutter
	local half = pitch * 0.5
	local slider = gform.sliders[Form_UiFirst(gform, "slider")]
	local group = gform.radiobuttons[Form_UiFirst(gform, "radio")]
	local bw = slider.width
	local bb = gUi_fnBottomRow(this, gUi_tOptBottom)
	local cx = gUi_fWu * 0.5
	local wl, ww = cx - 480, 960
	if(gUi_fWu < 1040) then
		wl, ww = 48, gUi_fWu - 96
	end
	local wt = 120
	local infoT = bb[2].at - 8 - 17
	local wh = infoT - 8 - wt

	local list = ifs_opt_mods_fnBuild(this)
	this.uiList = list
	local kHover, nHover = ifs_opt_mods_fnHoverRow(this)
	if(this.uiHover ~= this.uiLastHover and nHover and list[nHover] and list[nHover].e and list[nHover].e.enabled and
			not this.listOpen) then
		this.focusIdx = nHover
		this.focusId = list[nHover].e.id
	end
	this.uiLastHover = this.uiHover
	if(this.listOpen and not (list[this.listOpen] and list[this.listOpen].e and list[this.listOpen].e.enabled)) then
		this.listOpen = nil
	end
	local focus = ifs_opt_mods_fnFocus(this, list)
	local info = gUi_fnText("")
	local rows = {}
	local tops = {}
	local y = 0
	local i
	for i = 1, table.getn(list) do
		local item = list[i]
		local rec = { n = i, kind = 0, g = 0, label = gUi_fnText(""), value = gUi_fnText(""), lock = false,
			foc = false, t = 0, sel = 0, rf = 0, sub = false }
		if(item.header) then
			if(i > 1) then
				rec.g = 8
			end
			local reg = item.header
			rec.sub = reg.depth > 0
			rec.label = gUi_fnText((reg.label ~= "" and reg.label) or reg.name)
		else
			local e = item.e
			rec.label = gUi_fnText(e.label)
			rec.lock = not e.enabled
			rec.foc = (i == focus)
			if(e.type == "slider") then
				rec.kind = 1
				local v = e.value or e.min
				if(e.max > e.min) then
					rec.t = (v - e.min) / (e.max - e.min)
				end
				rec.value = ifs_opt_mods_fnNumber(e, v)
			elseif(e.type == "choice") then
				rec.kind = 2
				rec.value = Form_SettingsOptionText(Form_SettingsOptions(e)[Form_SettingsSel(e, e.value)])
			else
				rec.kind = 3
				rec.sel = e.value and 2 or 1
				if(rec.foc) then
					rec.rf = rec.sel
				end
				if(nHover == i and kHover == "rb") then
					local _, _, b = string.find(this.uiHover, "_(%d)$")
					rec.rf = tonumber(b) or rec.rf
				end
			end
			if(nHover == i and not e.enabled) then
				info = gUi_fnText(e.reason ~= "" and e.reason or "Not available right now.")
			end
		end
		rec.h = pitch + rec.g
		tops[i] = y
		y = y + rec.h
		rows[i] = rec
	end

	local drop = { btnw = bw, btnh = 20 }
	local rl = gUi_fnSnapX(gUi_fnSnapX(ox + (Form_UiPos(gform.radiobuttons))) + (Form_UiPos(group)))
	local dl, dt, dw, dh, dlx = gUi_fnDropArt(drop, rl + bw * 0.5, 0, font, true)
	local items = {}
	local lb, total
	local open = this.listOpen and list[this.listOpen]
	if(open) then
		local opts = Form_SettingsOptions(open.e)
		local count = table.getn(opts)
		local shown = math.min(count, outputmodelist_layout.showcount)
		local cur = this.listCursor or 1
		local first = this.listFirst or 1
		if(cur < first) then
			first = cur
		elseif(cur >= first + shown) then
			first = cur - shown + 1
		end
		this.listFirst = first
		local _, _, li = string.find(this.uiHover or "", "^li_(%d+)$")
		local layout = { showcount = shown, FirstShownIdx = first, SelectedIdx = Form_SettingsSel(open.e, open.e.value),
			CursorIdx = tonumber(li) or cur }
		items = ListManager_fnUiRows(layout, count, function(idx, bSel, bHover)
			return { n = idx, text = Form_SettingsOptionText(opts[idx]), sel = bSel, hover = bHover }
		end)
		local lay = outputmodelist_layout
		total = shown * (lay.yHeight + lay.ySpacing)
		lb = { width = bw, height = total + 10,
			Layout = { showcount = shown, yHeight = lay.yHeight, ySpacing = lay.ySpacing, x = lay.x, width = bw } }
	end

	local bLists = ScriptCB_UiSetList(h, "rows", rows)
	bLists = ScriptCB_UiSetList(h, "list", items) and bLists
	bLists = ScriptCB_UiSetList(h, "tabs1", ifelem_tabmanager_fnUiTabs(this, gPCMainTabsLayout, nil)) and bLists
	bLists = ScriptCB_UiSetList(h, "tabs2", ifelem_tabmanager_fnUiTabs(this, gPCOptionsTabsLayout, 1)) and bLists
	bLists = ScriptCB_UiSetList(h, "bb", bb) and bLists
	if(not bLists) then
		gUi_fnRefused(this)
		return
	end
	ScriptCB_UiSet(h, "fw", gUi_fWu)
	ScriptCB_UiSet(h, "fh", gUi_fHu)
	ScriptCB_UiSet(h, "tab_h", ifelem_tabmanager_fnUiTabH(this, 1))
	Form_UiGeo(this, gform, ox, oy)
	ScriptCB_UiSet(h, "w_l", wl)
	ScriptCB_UiSet(h, "w_t", wt)
	ScriptCB_UiSet(h, "w_w", ww)
	ScriptCB_UiSet(h, "w_h", wh)
	ScriptCB_UiSet(h, "half", half)
	ScriptCB_UiSet(h, "mid", gUi_fnTextOffset(font, 0, "vcenter"))
	ScriptCB_UiSet(h, "hmid", gUi_fnTextOffset("gamefont_medium", 0, "vcenter"))
	ScriptCB_UiSet(h, "kt", slider.height * -0.5)
	ScriptCB_UiSet(h, "rs", group[2] and (gUi_fnImg(group[2].radiobutton)) or 0)
	ScriptCB_UiSet(h, "rw", group[1].radiotext.uiTextW or 0)
	ScriptCB_UiSet(h, "md_l", dl - ox)
	ScriptCB_UiSet(h, "md_w", dw)
	ScriptCB_UiSet(h, "md_h", dh)
	ScriptCB_UiSet(h, "md_cl", dlx - dl)
	ScriptCB_UiSet(h, "md_cw", bw)
	ScriptCB_UiSet(h, "md_ct", gUi_fnTextShift(font))
	ScriptCB_UiSet(h, "t_off", gUi_fnText("common.off"))
	ScriptCB_UiSet(h, "t_on", gUi_fnText("common.on"))
	ScriptCB_UiSet(h, "info", info)
	ScriptCB_UiSet(h, "info_t", infoT)
	ScriptCB_UiSet(h, "empty", table.getn(rows) == 0)
	ScriptCB_UiSet(h, "e1", gUi_fnText("No mod settings to show."))
	ScriptCB_UiSet(h, "e2", gUi_fnText("Settings that depend on others may be hidden. Press Cancel to go back."))
	ScriptCB_UiSet(h, "list_open", open and true or false)
	ScriptCB_UiSet(h, "title_show", not this.bPCTitleHidden)
	ScriptCB_UiSet(h, "title_profile", this.uiTitleProfile or gUi_fnText(""))
	ScriptCB_UiSet(h, "title_version", this.uiTitleVersion or gUi_fnText(""))

	local scroll, lx, ly = ScriptCB_UiScroll(h, "ms_list", this.uiScrollTo)
	if(scroll) then
		this.uiScrollTo = nil
	end
	scroll = scroll or 0
	ly = ly or (wt + 11)
	ScriptCB_UiSet(h, "dx", ox - (lx or (wl + 7)))
	if(open) then
		local rowY = ly + tops[this.listOpen] + half - scroll
		gUi_fnListRule(h, lb, dlx + bw * 0.5, rowY - (dt + dh * 0.5) + total * 0.5 + 15, 3 + gUi_fnTextShift("gamefont_tiny"))
	else
		gUi_fnNoListRule(h)
	end
end

function ifs_opt_mods_fnUiMap(this, target)
	local id = this.uiHover
	if(not id) then
		return
	end
	if(string.find(id, "^m%a%a_") or string.find(id, "^li_")) then
		if(string.find(id, "^msl_")) then
			gbWantMousedownEvents = 1
		end
		return
	end
	local _, _, kind, rest = string.find(id, "^(%a%a)_(.+)$")
	if(not gUi_fnMapCommon(this, target, kind, rest)) then
		ifelem_tabmanager_fnUiMap(this, kind, rest)
	end
end

function ifs_opt_mods_fnBuildScreen(this)
	local w, h = ScriptCB_GetSafeScreenInfo()
	AddPCTitleText(this)
	if(not ScriptCB_GetShellActive()) then
		local aw, ah, av, awide, sw = ScriptCB_GetScreenInfo()
		this.Background = NewIFImage {
			ZPos = 255,
			x = w / 2,
			y = h / 2,
			alpha = 1,
			localpos_l = -sw, localpos_t = -h / 1.5,
			localpos_r = sw, localpos_b = h / 1.5,
			texture = "opaque_black",
			ColorR = 0, ColorG = 0, ColorB = 0,
		}
	end
	ifelem_tabmanager_Create(this, gPCMainTabsLayout, gPCOptionsTabsLayout)
	local BackButtonW = 150
	local BackButtonH = 25
	this.cancelbutton = NewPCIFButton {
		ScreenRelativeX = 0.0,
		ScreenRelativeY = 1.0,
		y = -15,
		x = BackButtonW * 0.5,
		btnw = BackButtonW,
		btnh = BackButtonH,
		font = "gamefont_medium",
		bg_width = BackButtonW,
		noTransitionFlash = 1,
		tag = "_back",
		bInertPos = 1,
		string = "common.cancel",
	}
	this.resetbutton = NewPCIFButton {
		ScreenRelativeX = 0.5,
		ScreenRelativeY = 1.0,
		x = 0,
		y = -15,
		btnw = BackButtonW * 1.5,
		btnh = BackButtonH,
		font = "gamefont_medium",
		noTransitionFlash = 1,
		tag = "reset",
		bInertPos = 1,
		string = "common.reset",
	}
	this.donebutton = NewPCIFButton {
		ScreenRelativeX = 1.0,
		ScreenRelativeY = 1.0,
		y = -15,
		x = -BackButtonW * 0.5,
		btnw = BackButtonW,
		btnh = BackButtonH,
		font = "gamefont_medium",
		bg_width = BackButtonW,
		noTransitionFlash = 1,
		tag = "_ok",
		bInertPos = 1,
		string = "common.accept",
	}
end

if(gPlatformStr == "PC" and ifs_opt_mods_fnTabOn()) then
	ifs_opt_mods = NewIFShellScreen {
		nologo = 1,
		bNohelptext_backPC = 1,
		bg_texture = image_background,
		OnUiEvent = gUi_fnOnEvent,

		uiParts = function(this)
			return { this.resetbutton, this.donebutton, this.cancelbutton }
		end,

		HandleMouse = function(this, x, y)
			if(not this.bUi) then
				gIFShellScreenTemplate_fnHandleMouse(this, x, y)
				return
			end
			gUi_fnMouse(this, x, y, gIFShellScreenTemplate_fnHandleMouse, ifs_opt_mods_fnUiMap, ifs_opt_mods)
		end,

		Enter = function(this, bFwd)
			local regs = ifs_opt_mods_fnRegistries()
			local i
			this.modRegs = {}
			for i = 1, table.getn(regs) do
				this.modRegs[i] = regs[i].name
			end
			ifs_opt_mods_fnEach(this, Settings.Begin)
			this.bCancel = nil
			this.listOpen = nil
			this.focusId = nil
			this.focusIdx = nil
			this.uiScrollTo = "row_1"
			this.bShellMode = ScriptCB_GetShellActive() and ScriptCB_GetGameRules() ~= "metagame" and
				ScriptCB_GetGameRules() ~= "campaign"
			if(gUi_fnEnter(this, "opt_mods.rml", "ifs_opt_mods")) then
				this.uiButtons = { back = this.cancelbutton, reset = this.resetbutton, ok = this.donebutton }
			end
			if(this.bShellMode) then
				IFObj_fnSetVis(this.donebutton, 1)
				IFObj_fnSetVis(this.cancelbutton, false)
				ifs_main.option_mp = nil
				ifelem_tabmanager_SetSelected(this, gPCMainTabsLayout, "_tab_options")
				ifelem_tabmanager_SetSelected(this, gPCOptionsTabsLayout, "_tab_mods", 1)
				UpdatePCTitleText(this)
			else
				IFObj_fnSetVis(this.donebutton, true)
				IFObj_fnSetVis(this.cancelbutton, true)
				ifelem_tabmanager_SelectTabGroup(this, nil, 1, nil)
				ifelem_tabmanager_SetSelected(this, gPCOptionsTabsLayout, "_tab_mods", 1)
				HidePCTitleText(this)
			end
			ifs_DimTabsPCDemo(this)
			gUi_fnViews(this)
			gIFShellScreenTemplate_fnEnter(this, bFwd)
			ifs_opt_mods_fnUiSync(this)
		end,

		Exit = function(this)
			if(this.bCancel) then
				ifs_opt_mods_fnEach(this, Settings.Cancel)
			end
			this.bCancel = nil
			this.listOpen = nil
			if(gCurHiliteButton) then
				IFButton_fnSelect(gCurHiliteButton, nil)
			end
			gUi_fnExit(this)
		end,

		Input_Accept = function(this)
			this.NextScreen = ifelem_tabmanager_HandleInputAccept(this, gPCOptionsTabsLayout, 1, 1)
			if(not this.NextScreen) then
				this.NextScreen = ifelem_tabmanager_HandleInputAccept(this, gPCMainTabsLayout, nil, 1)
			end
			if(this.NextScreen == -1) then
				this.NextScreen = nil
				return
			end
			if(this.NextScreen) then
				ifs_opt_mods_fnEach(this, Settings.Apply)
				ScriptCB_SetIFScreen(this.NextScreen)
				this.NextScreen = nil
				return
			end
			if(ifs_opt_mods_fnRowAccept(this)) then
				return
			end
			if(this.CurButton == "_back") then
				this.bCancel = 1
				ifs_opt_mods_fnLeave(this)
			elseif(this.CurButton == "_ok") then
				ifelm_shellscreen_fnPlaySound(this.acceptSound)
				ifs_opt_mods_fnEach(this, Settings.Apply)
				ifs_opt_mods_fnLeave(this)
			elseif(this.CurButton == "reset") then
				ifelm_shellscreen_fnPlaySound(this.acceptSound)
				ifs_opt_mods_fnReset(this)
			else
				ifs_opt_mods_fnKeyAccept(this)
			end
		end,

		Input_Back = function(this)
			if(this.listOpen) then
				this.listOpen = nil
				return
			end
			this.bCancel = 1
			ifs_opt_mods_fnLeave(this)
		end,

		Input_Start = function(this)
			if(not this.bShellMode) then
				this.bCancel = 1
				ScriptCB_PopScreen()
			end
		end,

		Input_GeneralUp = function(this)
			if(this.listOpen) then
				this.listCursor = math.max(1, (this.listCursor or 1) - 1)
			else
				ifs_opt_mods_fnMove(this, -1)
			end
		end,

		Input_GeneralDown = function(this)
			if(this.listOpen) then
				local r = this.uiList[this.listOpen]
				this.listCursor = math.min(table.getn(Form_SettingsOptions(r.e)), (this.listCursor or 1) + 1)
			else
				ifs_opt_mods_fnMove(this, 1)
			end
		end,

		Input_GeneralLeft = function(this)
			local r = not this.listOpen and this.uiList and this.focusIdx and this.uiList[this.focusIdx]
			ifs_opt_mods_fnStep(this, r and r.e, -1)
		end,

		Input_GeneralRight = function(this)
			local r = not this.listOpen and this.uiList and this.focusIdx and this.uiList[this.focusIdx]
			ifs_opt_mods_fnStep(this, r and r.e, 1)
		end,

		Update = function(this, fDt)
			gIFShellScreenTemplate_fnUpdate(this, fDt)
			ifs_opt_mods_fnUiSync(this)
		end,
	}
	ifs_opt_mods_fnBuildScreen(ifs_opt_mods)
	ifs_opt_mods_fnBuildScreen = nil
	AddIFScreen(ifs_opt_mods, "ifs_opt_mods")
	ifs_opt_mods = DoPostDelete(ifs_opt_mods)
end
