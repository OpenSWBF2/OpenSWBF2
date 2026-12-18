--
-- Copyright (c) 2005 Pandemic Studios, LLC. All rights reserved.
--

local dim_backdrop = 1
local image_background = nil
if( ScriptCB_GetShellActive() ) then
	--print("set background iface_bg_1")
	image_background = "iface_bg_1"
	dim_backdrop = nil
end

function ifs_opt_pcvideo_StartSaveProfile()
	--  print("ifs_opt_top_StartSaveProfile")
	
	ifs_saveop.doOp = "SaveProfile"
	ifs_saveop.OnSuccess = ifs_opt_pcvideo_SaveProfileSuccess
	ifs_saveop.OnCancel = ifs_opt_pcvideo_SaveProfileCancel
	local iProfileIdx = 1 + ScriptCB_GetPrimaryController()
	ifs_saveop.saveName = ScriptCB_GetProfileName(iProfileIdx)
	ifs_saveop.saveProfileNum = iProfileIdx
	ifs_movietrans_PushScreen(ifs_saveop)
end

function ifs_opt_pcvideo_SaveProfileSuccess()
	--  print("ifs_opt_top_SaveProfileSuccess")
	local this = ifs_opt_pcvideo
	
	-- exit ifs_saveop
	ScriptCB_PopScreen()

	-- Replace current screen with next screen from tabs
	if(this.NextScreen ~= -1) then
		ScriptCB_SetIFScreen(this.NextScreen)
	else
		if(this.bShellMode) then
			-- rethink interface state, but don't leave
			this:Exit(false)
			this:Enter(true)
		else
			ScriptCB_PopScreen()
		end
	end
	this.NextScreen = nil
end

function ifs_opt_pcvideo_SaveProfileCancel()
	--  print("ifs_opt_top_SaveProfileCancel")
	local this = ifs_opt_pcvideo
	
	-- exit ifs_saveop
	ScriptCB_PopScreen()

	-- Replace current screen with next screen from tabs
	if(this.NextScreen ~= -1) then
		ScriptCB_SetIFScreen(this.NextScreen)
	else
		if(this.bShellMode) then
			-- rethink interface state, but don't leave
			this:Exit(false)
			this:Enter(true)
		else
			ScriptCB_PopScreen()
		end
	end
	this.NextScreen = nil
end

function ifs_opt_pcvideo_fnSelData(form, tag, fallback)
	local element = form.elements[tag]
	local item = element.values[element.selValue]
	if(type(item) == "table" and item.data) then
		return item.data
	end
	return fallback or 0
end

function ifs_opt_pcvideo_fnGetDisplay(this)
	local element = this.formcontainercustom.form.elements["resolution"]
	local item = element.values[element.selValue]
	if(type(item) == "table" and type(item.data) == "table") then
		return ScriptCB_GetDisplayOptions(item.data.resX, item.data.resY)
	end
	return ScriptCB_GetDisplayOptions()
end

function ifs_opt_pcvideo_fnFillList(form, tag, list, data)
	if(type(list) ~= "table" or table.getn(list) == 0) then
		return
	end
	local element = form.elements[tag]
	element.values = list
	element.selValue = 1
	local i
	for i = 1, table.getn(list) do
		if(list[i].data == data) then
			element.selValue = i
			break
		end
	end
	ListManager_fnFillContents(form.dropdowns[tag].listbox, element.values, form.dropdowns[tag].listbox.Layout)
	Form_UpdateElement(form, tag)
end

function ifs_opt_pcvideo_fnShowRows(this, display)
	local generalForm = this.formcontainergeneral.form
	local customForm = this.formcontainercustom.form
	display = display or ifs_opt_pcvideo_fnGetDisplay(this)
	if(display) then
		generalForm.elements["hudwidth"].hidden = (not display.ultrawide) and 1 or nil
	end
	if(not generalForm.elements["framecap"].hidden) then
		local element = generalForm.elements["framecap"]
		if(generalForm.elements["vsync"].selValue == 2) then
			if(not element.locked) then
				this.iFrameCap = ifs_opt_pcvideo_fnSelData(generalForm, "framecap", -1)
			end
			element.locked = 1
			element.values = { { label = ScriptCB_tounicode("Vsync on"), data = this.iFrameCap } }
			element.selValue = 1
			ListManager_fnFillContents(generalForm.dropdowns["framecap"].listbox, element.values, generalForm.dropdowns["framecap"].listbox.Layout)
			Form_UpdateElement(generalForm, "framecap")
		elseif(element.locked) then
			element.locked = nil
			ifs_opt_pcvideo_fnFillList(generalForm, "framecap", this.framecapList, this.iFrameCap)
			Form_UpdateElement(generalForm, "framecap")
		end
		Form_SetValues(generalForm)
	end
	Form_ShowHideElements(generalForm)
	Form_ShowHideElements(customForm)
end

function ifs_opt_pcvideo_fnFillMultisample(this, bKeep)
	local generalForm = this.formcontainergeneral.form
	local customForm = this.formcontainercustom.form
	local bWindowed = nil
	if(bKeep and ScriptCB_GetShellActive()) then
		bWindowed = generalForm.elements["displaymode"].selValue ~= 1
	end
	local index = ScriptCB_FillMultisampleTable(this.resX, this.resY, bWindowed)
	local element = customForm.elements["multisample"]
	element.values = ifs_opt_pcvideo_fsaalistbox_contents
	element.selValue = index
	if(bKeep) then
		local i
		for i = 1, table.getn(element.values) do
			local data = element.values[i].data
			if(data.multisampleType == this.iMultiSample and data.multisampleQuality == this.iMultiSampleQuality) then
				element.selValue = i
				break
			end
		end
	end
	if(not element.values[element.selValue]) then
		element.selValue = 1
	end
	this.iMultiSample = element.values[element.selValue].data.multisampleType
	this.iMultiSampleQuality = element.values[element.selValue].data.multisampleQuality
	ListManager_fnFillContents(customForm.dropdowns["multisample"].listbox, element.values, customForm.dropdowns["multisample"].listbox.Layout)
	Form_UpdateElement(customForm, "multisample")
	Form_SetValues(customForm)
end

function ifs_opt_pcvideo_fnReadDisplay(this)
	local generalForm = this.formcontainergeneral.form
	local customForm = this.formcontainercustom.form
	local display = ifs_opt_pcvideo_fnGetDisplay(this)
	if(display) then
		local iVsync = Settings.Get("Core.Vsync")
		generalForm.elements["displaymode"].selValue = Settings.Get("Core.DisplayMode")
		this.bVsyncHalf = (iVsync == 3)
		if(iVsync == 1) then
			generalForm.elements["vsync"].selValue = 1
		else
			generalForm.elements["vsync"].selValue = 2
		end
		generalForm.elements["futureframes"].selValue = Settings.Get("Core.FutureFrames")
		this.framecapList = display.fpscaps
		this.iFrameCap = Settings.Get("Core.FrameCap")
		this.iDisplayFov = Settings.Get("Core.Fov")
		this.iDisplayHudScale = Settings.Get("Core.HudScale")
		this.iDisplayHudWidth = Settings.Get("Core.HudWidth")
		this.iDisplayAnisotropy = nil
		generalForm.elements["fov"].selValue = this.iDisplayFov
		generalForm.elements["hudsize"].selValue = this.iDisplayHudScale
		generalForm.elements["hudwidth"].selValue = this.iDisplayHudWidth
		generalForm.elements["framecap"].locked = nil
		ifs_opt_pcvideo_fnFillList(generalForm, "adapter", display.adapters, Settings.Get("Core.Monitor") - 1)
		ifs_opt_pcvideo_fnFillList(generalForm, "framecap", display.fpscaps, this.iFrameCap)
		ifs_opt_pcvideo_fnFillList(generalForm, "anisotropy", display.anisotropies, Settings.Get("Core.Anisotropy"))
	end
	ifs_opt_pcvideo_fnShowRows(this, display)
	Form_SetValues(generalForm)
	Form_SetValues(customForm)
end

function ifs_opt_pcvideo_fnSaveFailed(fnNext)
	Popup_Ok.fnDone = function()
		Popup_Ok.fnDone = nil
		if(fnNext) then
			fnNext()
		end
	end
	Popup_Ok:fnActivate(1)
	gPopup_fnSetTitleStr(Popup_Ok, "Display settings could not be saved.")
end

function ifs_opt_pcvideo_fnSaveDisplay(fnNext)
	if(Settings.Apply("Video") == 2) then
		ifs_opt_pcvideo_fnSaveFailed(fnNext)
	elseif(fnNext) then
		fnNext()
	end
end

function ifs_opt_pcvideo_fnLeaveTab()
	local this = ifs_opt_pcvideo
	if(ScriptCB_IsCurProfileDirty()) then
		ifs_opt_pcvideo_StartSaveProfile()
	else
		ScriptCB_SetIFScreen(this.NextScreen)
		this.NextScreen = nil
	end
end

function ifs_opt_pcvideo_fnAfterApply()
	local this = ifs_opt_pcvideo
	if(ScriptCB_IsCurProfileDirty()) then
		this.NextScreen = -1
		ifs_opt_pcvideo_StartSaveProfile()
	elseif((gPlatformStr == "PC") and this.bShellMode) then
		this:Exit(false)
		this:Enter(true)
	else
		ScriptCB_PopScreen()
	end
end

function ifs_opt_pcvideo_fnApply(this)
	this:ApplySettings()
	local generalForm = this.formcontainergeneral.form
	this.fOriginalBrightness = generalForm.elements["brightness"].selValue
	this.fOriginalContrast = generalForm.elements["contrast"].selValue
	ifs_opt_pcvideo_fnSaveDisplay(ifs_opt_pcvideo_fnAfterApply)
end

function ifs_opt_pcvideo_fnMark(this)
	if(ScriptCB_PollDisplayConfirm() ~= 0) then
		this.bMarkPending = 1
		return
	end
	this.bMarkPending = nil
	Settings.Begin("Video")
end

function ifs_opt_pcvideo_fnConfirmEnded(this)
	if(ScriptCB_GetShellActive()) then
		local customForm = this.formcontainercustom.form
		local element = customForm.elements["resolution"]
		local index = ScriptCB_FillResolutionTable(nil, nil)
		element.values = ifs_opt_pcvideo_reslistbox_contents
		element.selValue = index
		local item = element.values[index]
		if(type(item) == "table" and type(item.data) == "table") then
			this.resX = item.data.resX
			this.resY = item.data.resY
		end
		ifs_opt_pcvideo_fnReadDisplay(this)
		this.iMultiSample = nil
		this.iMultiSampleQuality = nil
		ifs_opt_pcvideo_fnFillMultisample(this, true)
		element.selValue = ScriptCB_FillResolutionTable(this.iMultiSample, this.iMultiSampleQuality)
		element.values = ifs_opt_pcvideo_reslistbox_contents
		ListManager_fnFillContents(customForm.dropdowns["resolution"].listbox, element.values, customForm.dropdowns["resolution"].listbox.Layout)
		Form_UpdateElement(customForm, "resolution")
	else
		ifs_opt_pcvideo_fnReadDisplay(this)
	end
	if(this.bMarkPending) then
		ifs_opt_pcvideo_fnMark(this)
	end
end

function ifs_opt_pcvideo_fnConfirmClose()
	local this = ifs_opt_pcvideo
	RoundIFButtonLabel_fnSetString(Popup_YesNo.buttons.yes, "common.yes")
	RoundIFButtonLabel_fnSetString(Popup_YesNo.buttons.no, "common.no")
	if(this.fnSavedYesNoBack) then
		Popup_YesNo.Input_Back = this.fnSavedYesNoBack
		this.fnSavedYesNoBack = nil
	end
	Popup_YesNo.Input_Start = this.fnSavedYesNoStart
	this.fnSavedYesNoStart = nil
	Popup_YesNo.fnDone = nil
	Popup_YesNo.CurButton = this.SavedYesNoButton
	this.SavedYesNoButton = nil
	this.bConfirmOpen = nil
	this.iConfirmSecs = nil
end

function ifs_opt_pcvideo_fnConfirmDone(bKeep)
	local this = ifs_opt_pcvideo
	ScriptCB_EndDisplayConfirm(bKeep == true)
	ifs_opt_pcvideo_fnConfirmClose()
	local state, secs, result, keepsave = ScriptCB_PollDisplayConfirm()
	this.iConfirmResult = result
	this.iKeepSave = keepsave
	ifs_opt_pcvideo_fnConfirmEnded(this)
	if(keepsave == 2) then
		ifs_opt_pcvideo_fnSaveFailed()
	end
end

function ifs_opt_pcvideo_fnConfirmRevert(popup)
	popup.CurButton = "no"
	gPopup_YesNo_fnInput_Accept(popup)
end

function ifs_opt_pcvideo_fnConfirmOpen(this)
	this.SavedYesNoButton = Popup_YesNo.CurButton
	this.fnSavedYesNoBack = Popup_YesNo.Input_Back
	this.fnSavedYesNoStart = Popup_YesNo.Input_Start
	Popup_YesNo.CurButton = "no"
	RoundIFButtonLabel_fnSetString(Popup_YesNo.buttons.yes, "Keep")
	RoundIFButtonLabel_fnSetString(Popup_YesNo.buttons.no, "Revert")
	Popup_YesNo.Input_Back = ifs_opt_pcvideo_fnConfirmRevert
	Popup_YesNo.Input_Start = ifs_opt_pcvideo_fnConfirmRevert
	Popup_YesNo.fnDone = ifs_opt_pcvideo_fnConfirmDone
	Popup_YesNo:fnActivate(1)
	this.bConfirmOpen = 1
	this.iConfirmSecs = nil
end

function ifs_opt_pcvideo_fnConfirmUpdate(this)
	local state, secs, result, keepsave = ScriptCB_PollDisplayConfirm()
	if(state == 2) then
		if(not this.bConfirmOpen) then
			ifs_opt_pcvideo_fnConfirmOpen(this)
		end
		if(secs ~= this.iConfirmSecs) then
			this.iConfirmSecs = secs
			local text = "Keep these display settings? Reverting in 1 second."
			if(secs ~= 1) then
				text = string.format("Keep these display settings? Reverting in %d seconds.", secs)
			end
			gPopup_fnSetTitleUStr(Popup_YesNo, ScriptCB_tounicode(text))
		end
	elseif(state == 0) then
		if(this.bConfirmOpen) then
			Popup_YesNo:fnActivate(nil)
			ifs_opt_pcvideo_fnConfirmClose()
			ifs_opt_pcvideo_fnConfirmEnded(this)
		elseif(this.iConfirmResult and result ~= this.iConfirmResult and result ~= 0) then
			ifs_opt_pcvideo_fnConfirmEnded(this)
		end
		if(this.bMarkPending) then
			ifs_opt_pcvideo_fnMark(this)
		end
		if(this.iKeepSave and this.iKeepSave ~= 2 and keepsave == 2) then
			ifs_opt_pcvideo_fnSaveFailed()
		end
	end
	this.iConfirmResult = result
	this.iKeepSave = keepsave
end

function ifs_opt_pcvideo_fnSetCancelVis(this, bVis)
	IFObj_fnSetVis(this.cancelbutton, bVis)
end

function ifs_opt_pcvideo_fnUiSync(this)
	if(not this.bUi) then
		return
	end
	local h = this.uiHandle
	local gc = this.formcontainergeneral
	local cc = this.formcontainercustom
	local generalForm = gc.form
	local customForm = cc.form
	local gx = gUi_fnScreenX(gc.ScreenRelativeX or 0, gc.x or 0, gc.UseSafezone == 0)
	local gy = gUi_fnScreenY(gc.ScreenRelativeY or 0, gc.y or 0, gc.UseSafezone == 0)
	local cx = gUi_fnScreenX(cc.ScreenRelativeX or 0, cc.x or 0, cc.UseSafezone == 0)
	local cy = gUi_fnScreenY(cc.ScreenRelativeY or 0, cc.y or 0, cc.UseSafezone == 0)
	local generalRows, generalOpen = Form_UiRows(this, generalForm, gy)
	local customRows, customOpen = Form_UiRows(this, customForm, cy)
	local bLists = ScriptCB_UiSetList(h, "general", generalRows)
	bLists = ScriptCB_UiSetList(h, "custom", customRows) and bLists
	bLists = ScriptCB_UiSetList(h, "tabs1", ifelem_tabmanager_fnUiTabs(this, gPCMainTabsLayout, nil)) and bLists
	bLists = ScriptCB_UiSetList(h, "tabs2", ifelem_tabmanager_fnUiTabs(this, gPCOptionsTabsLayout, 1)) and bLists
	bLists = ScriptCB_UiSetList(h, "bb", gUi_fnBottomRow(this, gUi_tVideoBottom)) and bLists
	if(generalOpen) then
		bLists = Form_UiList(this, generalForm, generalOpen, 0) and bLists
	elseif(customOpen) then
		bLists = Form_UiList(this, customForm, customOpen, 1) and bLists
	else
		bLists = Form_UiNoList(this) and bLists
	end
	if(not bLists) then
		gUi_fnRefused(this)
		return
	end
	ScriptCB_UiSet(h, "fw", gUi_fWu)
	ScriptCB_UiSet(h, "fh", gUi_fHu)
	ScriptCB_UiSet(h, "tab_h", ifelem_tabmanager_fnUiTabH(this, 1))
	Form_UiGeo(this, generalForm, gx, gy, "f_")
	Form_UiGeo(this, customForm, cx, cy, "c_")
	if(customOpen) then
		Form_UiListGeo(this, customForm, customOpen, cx, cy)
	else
		Form_UiListGeo(this, generalForm, generalOpen, gx, gy)
	end
	ScriptCB_UiSet(h, "list_open", (generalOpen or customOpen) ~= nil)
	ScriptCB_UiSet(h, "tg_l", gx - (gc.title.uiTextW or 0) * 0.5)
	ScriptCB_UiSet(h, "tc_l", cx - (cc.title.uiTextW or 0) * 0.5)
	ScriptCB_UiSet(h, "tg_w", gc.title.uiTextW or 0)
	ScriptCB_UiSet(h, "tc_w", cc.title.uiTextW or 0)
	ScriptCB_UiSet(h, "tg_t", gUi_fnTextTop("gamefont_medium", gy + Form_UiY(gc.title), gc.title.uiTextH, "vcenter"))
	ScriptCB_UiSet(h, "tc_t", gUi_fnTextTop("gamefont_medium", cy + Form_UiY(cc.title), cc.title.uiTextH, "vcenter"))
	ScriptCB_UiSet(h, "title_general", gUi_fnText("ifs.videoopt.titlegeneral"))
	ScriptCB_UiSet(h, "title_custom", gUi_fnText("ifs.videoopt.titlecustom"))
	ScriptCB_UiSet(h, "title_show", not this.bPCTitleHidden)
	ScriptCB_UiSet(h, "title_profile", this.uiTitleProfile or gUi_fnText(""))
	ScriptCB_UiSet(h, "title_version", this.uiTitleVersion or gUi_fnText(""))
end

function ifs_opt_pcvideo_fnUiMap(this, target)
	local id = this.uiHover
	if(not id) then
		return
	end
	local _, _, kind, rest = string.find(id, "^(%a%a)_(.+)$")
	if(not gUi_fnMapCommon(this, target, kind, rest)) then
		ifelem_tabmanager_fnUiMap(this, kind, rest)
	end
end

ifs_opt_pcvideo = NewIFShellScreen {
    nologo = 1,
    movieIntro      = nil, -- played before the screen is displayed
    movieBackground = nil, -- played while the screen is displayed
    bNohelptext_backPC = 1,
	bg_texture = image_background,
	bDimBackdrop = dim_backdrop,
	OnUiEvent = gUi_fnOnEvent,

	uiParts = function(this)
		return { this.formcontainergeneral, this.formcontainercustom, this.formcontainergeneral.title,
			this.formcontainercustom.title, this.autodetectbutton, this.donebutton, this.cancelbutton }
	end,

	HandleMouse = function(this, x, y)
		if(not this.bUi) then
			gIFShellScreenTemplate_fnHandleMouse(this, x, y)
			return
		end
		gUi_fnMouse(this, x, y, gIFShellScreenTemplate_fnHandleMouse, ifs_opt_pcvideo_fnUiMap, ifs_opt_pcvideo)
	end,

	ApplySettings = function(this, bCancelable)
		local generalForm = this.formcontainergeneral.form
		local customForm = this.formcontainercustom.form

		-- apply all the changes, then bail
		if(ScriptCB_GetShellActive()) then
			-- only change resolutions in the shell
			local values = customForm.elements["resolution"].values
			local index = customForm.elements["resolution"].selValue
			Settings.Set{ ["Core.ResolutionX"] = values[index].data["resX"], ["Core.ResolutionY"] = values[index].data["resY"] }
		end
		-- change other options all the time
		ScriptCB_SetHUDScale(generalForm.elements["hudscale"].selValue)

		local iVsyncMode = generalForm.elements["vsync"].selValue
		if(iVsyncMode == 2 and this.bVsyncHalf) then
			iVsyncMode = 3
		end
		local bShell = ScriptCB_GetShellActive()
		Settings.Set({
			["Core.OverallQuality"] = generalForm.elements["overallquality"].selValue,
			["Core.LightingQuality"] = customForm.elements["lightingquality"].selValue,
			["Core.TextureDetail"] = customForm.elements["texturedetail"].selValue,
			["Core.TextureQuality"] = customForm.elements["texturequality"].selValue,
			["Core.MultiSample"] = this.iMultiSample,
			["Core.MultiSampleQuality"] = this.iMultiSampleQuality,
			["Core.WaterQuality"] = customForm.elements["waterquality"].selValue,
			["Core.TerrainQuality"] = customForm.elements["terrainquality"].selValue,
			["Core.ParticleQuality"] = customForm.elements["particlequality"].selValue,
			["Core.ShadowQuality"] = customForm.elements["shadowquality"].selValue,
			["Core.SpecularQuality"] = customForm.elements["specularquality"].selValue,
			["Core.LightBloom"] = customForm.elements["lightbloom"].selValue,
			["Core.BumpMapping"] = customForm.elements["bumpmapping"].selValue,
			["Core.MotionBlur"] = customForm.elements["motionblur"].selValue,
			["Core.Distortion"] = customForm.elements["distortion"].selValue,
			["Core.Brightness"] = generalForm.elements["brightness"].selValue,
			["Core.Contrast"] = generalForm.elements["contrast"].selValue,
			["Core.ViewDistance"] = customForm.elements["viewdistance"].selValue,
			["Core.LodDistance"] = customForm.elements["loddistance"].selValue,
			["Core.DisplayMode"] = bShell and generalForm.elements["displaymode"].selValue or nil,
			["Core.Vsync"] = bShell and iVsyncMode or nil,
			["Core.FutureFrames"] = bShell and generalForm.elements["futureframes"].selValue or nil,
			["Core.FrameCap"] = ifs_opt_pcvideo_fnSelData(generalForm, "framecap", -1),
			["Core.Fov"] = this.iDisplayFov,
			["Core.HudScale"] = this.iDisplayHudScale,
			["Core.HudWidth"] = this.iDisplayHudWidth,
			["Core.Anisotropy"] = this.iDisplayAnisotropy,
		}, { defaults = this.bApplyDefaults })

		this.bChangedSettings = nil or bCancelable
		if(gPlatformStr == "PC") and this.bShellMode then
			--IFObj_fnSetVis(this.donebutton, this.bChangedSettings)
			ifs_opt_pcvideo_fnSetCancelVis(this, this.bChangedSettings)
		end
	end,


    -- When entering this screen, check if we need to save (triggered
    -- by a subscreen or something). If so, start that process.
	Enter = function(this, bFwd)
		ifs_opt_pcvideo_fnMark(this)
		this.bResetProfile = nil
		this.iKeepSave = nil

		if(gPlatformStr == "PC") then
			-- use shell mode?
			this.bShellMode = 
				ScriptCB_GetShellActive() and 
				ScriptCB_GetGameRules() ~= "metagame" and 
				ScriptCB_GetGameRules() ~= "campaign"
			if(gUi_fnEnter(this, "video_options.rml", "ifs_opt_pcvideo")) then
				this.uiForms = { this.formcontainergeneral.form, this.formcontainercustom.form }
				this.uiButtons = { cancel = this.cancelbutton, autodetect = this.autodetectbutton, apply = this.donebutton }
			end
			gUi_fnViews(this)

			-- if in the shell...
			if( this.bShellMode ) then
				-- hide done and cancel buttons
				--IFObj_fnSetVis(this.donebutton, false)
				ifs_opt_pcvideo_fnSetCancelVis(this, false)
				
				-- show options and video tabs
				ifelem_tabmanager_SetSelected(this, gPCMainTabsLayout, "_tab_options")
				ifelem_tabmanager_SetSelected(this, gPCOptionsTabsLayout, "_tab_video", 1)
				
				-- set PC profile & title version text
				UpdatePCTitleText(this)
			else
				-- show done and cancel buttons
				IFObj_fnSetVis(this.donebutton, true)
				IFObj_fnSetVis(this.cancelbutton, true)
				
				-- show video tab
				ifelem_tabmanager_SelectTabGroup(this, nil, 1, nil)
				ifelem_tabmanager_SetSelected(this, gPCOptionsTabsLayout, "_tab_video", 1)
				
                -- hide PC profile & title version text
				HidePCTitleText(this)
			end
			
			-- dim tabs for PC Demo
			ifs_DimTabsPCDemo(this)          
		end

		local generalForm = this.formcontainergeneral.form    
		local customForm = this.formcontainercustom.form    

		gIFShellScreenTemplate_fnEnter(this, bFwd) -- call default enter function      
		Form_Enter(generalForm, bFwd)
		Form_Enter(customForm, bFwd)

		-- hide or grey out some options that aren't available on this graphics card
		if(ScriptCB_IsPCVideoFixedFunction() ) then
			customForm.elements["bumpmapping"].hidden = 1
		end
		-- hide some options if we're in game
		if(not ScriptCB_GetShellActive()) then
			customForm.elements["resolution"].hidden = 1
			customForm.elements["texturedetail"].hidden = 1
			customForm.elements["texturequality"].hidden = 1
			customForm.elements["multisample"].hidden = 1
			generalForm.elements["displaymode"].hidden = 1
			generalForm.elements["adapter"].hidden = 1
			generalForm.elements["vsync"].hidden = 1
			generalForm.elements["futureframes"].hidden = 1
			customForm.elements["resolution"].hidden = 1
			generalForm.elements["overallquality"].hidden = 1
		end

		SetCurButton(this.CurButton)
		Form_ShowHideElements(generalForm)
		Form_ShowHideElements(customForm)

		-- fill the resolution content list here
		if(ScriptCB_GetShellActive()) then
			local index = ScriptCB_FillResolutionTable(nil, nil)
			customForm.elements["resolution"].selValue = index         
			customForm.elements["resolution"].values = ifs_opt_pcvideo_reslistbox_contents
			Form_UpdateElement(customForm, "resolution")
			this.resX = customForm.elements["resolution"].values[index].data.resX
			this.resY = customForm.elements["resolution"].values[index].data.resY
		end

		-- fill the antialiasing content list here
		ifs_opt_pcvideo_fnFillMultisample(this)

		-- go back and limit options by selected multisample table
		local fsaaType = customForm.elements["multisample"].values[customForm.elements["multisample"].selValue].data.multisampleType
		local fsaaQuality = customForm.elements["multisample"].values[customForm.elements["multisample"].selValue].data.multisampleQuality
        ScriptCB_FillResolutionTable(fsaaType, fsaaQuality)
		customForm.elements["resolution"].values = ifs_opt_pcvideo_reslistbox_contents
		ListManager_fnFillContents(customForm.dropdowns["resolution"].listbox,
			customForm.elements["resolution"].values,
			customForm.dropdowns["resolution"].listbox.Layout)


		--get all the other video options
		generalForm.elements["overallquality"].selValue = Settings.Get("Core.OverallQuality")
		customForm.elements["lightingquality"].selValue = Settings.Get("Core.LightingQuality")
		customForm.elements["texturedetail"].selValue = Settings.Get("Core.TextureDetail")
		customForm.elements["texturequality"].selValue = Settings.Get("Core.TextureQuality")
		generalForm.elements["brightness"].selValue = Settings.Get("Core.Brightness")
		generalForm.elements["contrast"].selValue = Settings.Get("Core.Contrast")
		customForm.elements["viewdistance"].selValue = Settings.Get("Core.ViewDistance")
		customForm.elements["loddistance"].selValue = Settings.Get("Core.LodDistance")
		customForm.elements["waterquality"].selValue = Settings.Get("Core.WaterQuality")
		customForm.elements["terrainquality"].selValue = Settings.Get("Core.TerrainQuality")
		customForm.elements["particlequality"].selValue = Settings.Get("Core.ParticleQuality")
		customForm.elements["shadowquality"].selValue = Settings.Get("Core.ShadowQuality")
		customForm.elements["specularquality"].selValue = Settings.Get("Core.SpecularQuality")
		customForm.elements["lightbloom"].selValue = Settings.Get("Core.LightBloom")
		customForm.elements["bumpmapping"].selValue = Settings.Get("Core.BumpMapping")
		customForm.elements["motionblur"].selValue = Settings.Get("Core.MotionBlur")
		customForm.elements["distortion"].selValue = Settings.Get("Core.Distortion")

		generalForm.elements["hudscale"].selValue = ScriptCB_GetHUDScale()

		ifs_opt_pcvideo_fnReadDisplay(this)
		
		-- store the original brightness and contrast values, in case we cancel.
		-- need to do this since these are changed in real time
		this.fOriginalBrightness = generalForm.elements["brightness"].selValue
		this.fOriginalContrast = generalForm.elements["contrast"].selValue

		SetCurButton(this.CurButton)

		Form_SetValues(generalForm)
		Form_SetValues(customForm)
		Form_SyncSettingsBlock(generalForm)
		ifs_opt_pcvideo_fnUiSync(this)
	end, -- function Enter()
  
	Exit = function(this)
		if( this.bResetProfile ) then
			Settings.Cancel("Video")

			-- update brightness/contrast since it may have changed in the reload
			local generalForm = this.formcontainergeneral.form
			if ( this.fOriginalBrightness ~= generalForm.elements["brightness"].selValue
					or this.fOriginalContrast ~= generalForm.elements["contrast"].selValue ) then
				--ScriptCB_SetPCBrightnessContrast(this.fOriginalBrightness, this.fOriginalContrast)
			end
		end      
		if(gCurHiliteButton) then
			IFButton_fnSelect(gCurHiliteButton,nil)
		end
		gUi_fnExit(this)
	end,

	Input_Accept = function(this)
		if(ScriptCB_PollDisplayConfirm() ~= 0) then
			return
		end

		-- If base class handled this work, then we're done
		if(gShellScreen_fnDefaultInputAccept(this,1)) then
			return
		end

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
				-- Close any open dropboxes. Fixes #13353 - NM 9/19/05
				if(this.formcontainergeneral.form) then
					Form_CloseDropboxes(this.formcontainergeneral.form)
				end
				if(this.formcontainercustom.form) then
					Form_CloseDropboxes(this.formcontainercustom.form)
				end

				this.bResetProfile = nil -- accept changes made here
				-- update brightness/contrast since it may have changed in the reload
				local generalForm = this.formcontainergeneral.form
				if ( this.fOriginalBrightness ~= generalForm.elements["brightness"].selValue
						or this.fOriginalContrast ~= generalForm.elements["contrast"].selValue ) then
					--ScriptCB_SetPCBrightnessContrast(this.fOriginalBrightness, this.fOriginalContrast)
				end
				
				-- exiting this screen triggers an auto-save.  update 'original' settings.
				this.fOriginalBrightness = generalForm.elements["brightness"].selValue
				this.fOriginalContrast = generalForm.elements["contrast"].selValue

				ifs_opt_pcvideo_fnSaveDisplay(ifs_opt_pcvideo_fnLeaveTab)
				return
			end -- this.Nextscreen is valid (i.e. clicked on a tab)
		end -- cur platform == PC


		if(not this.formcontainergeneral) then
--			print("Uhoh, this.formcontainergeneral is nil. Punting...")
		elseif (not this.formcontainergeneral.form) then
--			print("Uhoh, this.formcontainergeneral.form is nil. Punting...")
		elseif (not this.formcontainercustom) then
--			print("Uhoh, this.formcontainergeneral is nil. Punting...")
		elseif (not this.formcontainercustom.form) then
--			print("Uhoh, this.formcontainergeneral.form is nil. Punting...")
		else
			if(Form_InputAccept(this.formcontainergeneral.form, this) == true) then
				return
			end
			if(Form_InputAccept(this.formcontainercustom.form, this) == true) then
				return
			end
		end
				
		-- if we're on the 'cancel' button, then bail
		if (this.CurButton == "cancel") then
			this.bResetProfile = 1

			-- reset the brightness and contrast
			ScriptCB_SetPCBrightnessContrast(this.fOriginalBrightness, this.fOriginalContrast)
			ScriptCB_SndPlaySound("shell_menu_exit");
			if (gPlatformStr == "PC") and this.bShellMode then
				-- rethink interface state, but don't leave
				this:Exit(false)
				this:Enter(true)
			else
				-- bail       
				ScriptCB_PopScreen()
			end

			--if we selected the apply button
		elseif (this.CurButton == "apply") then
		
			ScriptCB_SndPlaySound("shell_menu_enter");
			ifs_opt_pcvideo_fnApply(this)
		elseif (this.CurButton == "autodetect") then
		
			ScriptCB_SndPlaySound("shell_menu_enter");

			local generalForm = this.formcontainergeneral.form
			local customForm = this.formcontainercustom.form

			-- get the autodetected options
			local autodetect = {}
			local iMultiSample, iMultiSampleQuality
			local iResolutionIndex
			local brightness, contrast, vsync, windowed
			autodetect.overallquality, autodetect.lightingquality,
			iResolutionIndex, iMultiSample, autodetect.texturedetail, autodetect.texturequality,
			autodetect.brightness, autodetect.contrast, autodetect.viewdistance, autodetect.loddistance,
			autodetect.waterquality, autodetect.terrainquality, autodetect.particlequality, autodetect.shadowquality, autodetect.specularquality,
			autodetect.lightbloom, autodetect.bumpmapping, autodetect.motionblur, autodetect.distortion,
			windowed, vsync = ScriptCB_GetAutodetectPCVideoOptions()

			for key, value in pairs(autodetect) do
				if( generalForm.elements[key] and (not generalForm.elements[key].hidden) ) then
					generalForm.elements[key].selValue = value
				elseif( customForm.elements[key] and (not customForm.elements[key].hidden) ) then
					customForm.elements[key].selValue = value
				end
			end

			local display = ifs_opt_pcvideo_fnGetDisplay(this)
			local defaults = display and display.defaults
			if(defaults) then
				if(ScriptCB_GetShellActive()) then
					generalForm.elements["futureframes"].selValue = defaults.futureframes
				end
				this.iFrameCap = defaults.fps
				generalForm.elements["framecap"].locked = nil
				ifs_opt_pcvideo_fnFillList(generalForm, "framecap", this.framecapList, defaults.fps)
				this.iDisplayFov = defaults.fov
				generalForm.elements["fov"].selValue = defaults.fov
				this.iDisplayHudScale = defaults.hudscale
				generalForm.elements["hudsize"].selValue = defaults.hudscale
				this.iDisplayHudWidth = defaults.hudwidth
				generalForm.elements["hudwidth"].selValue = defaults.hudwidth
				this.iDisplayAnisotropy = defaults.anisotropy
				ifs_opt_pcvideo_fnFillList(generalForm, "anisotropy", display.anisotropies, defaults.anisotropy)
			end

			Form_SetValues(generalForm)
			Form_SetValues(customForm)
			
			this.bApplyDefaults = 1
			this:ApplySettings(true)

			if( ScriptCB_GetShellActive() ) then
				local multisampleIndex = 1
				customForm.elements["multisample"].selValue = multisampleIndex
				this.iMultiSample = customForm.elements["multisample"].values[multisampleIndex].data.multisampleType
				this.iMultiSampleQuality = customForm.elements["multisample"].values[multisampleIndex].data.multisampleQuality
				ScriptCB_FillResolutionTable(this.iMultiSample, this.iMultiSampleQuality)
				customForm.elements["resolution"].values = ifs_opt_pcvideo_reslistbox_contents
				ListManager_fnFillContents(customForm.dropdowns["resolution"].listbox, customForm.elements["resolution"].values, customForm.dropdowns["resolution"].listbox.Layout)
				this.resX, this.resY = ScriptCB_GetIdealResolution()
				--go from res to index?
				for idx, resItem in customForm.elements["resolution"].values do
					if (resItem.data.resX == this.resX and resItem.data.resY == this.resY) then
						customForm.elements["resolution"].selValue = idx
	   						this.resX = customForm.elements["resolution"].values[idx].data.resX
							this.resY = customForm.elements["resolution"].values[idx].data.resY
						break
					end
				end
				
				if(defaults) then
					generalForm.elements["displaymode"].selValue = defaults.mode
					generalForm.elements["vsync"].selValue = (defaults.vsync == 1) and 1 or 2
					this.bVsyncHalf = (defaults.vsync == 3)
					ifs_opt_pcvideo_fnFillMultisample(this, true)
				end
				Form_SetValues(generalForm)
				Form_SetValues(customForm)
				this:ApplySettings(true)
			end
			this.bApplyDefaults = nil
			ifs_opt_pcvideo_fnShowRows(this)
			Form_ResetSettingsBlock(generalForm)

			this.bChangedSettings = true
			if(gPlatformStr == "PC") and this.bShellMode then
				--IFObj_fnSetVis(this.donebutton, this.bChangedSettings)
				ifs_opt_pcvideo_fnSetCancelVis(this, this.bChangedSettings)
			end
		end
	end,
  
    UpdateOverallQuality = function(this, value)
		local generalForm = this.formcontainergeneral.form
		local customForm = this.formcontainercustom.form
		generalForm.elements["overallquality"].selValue = value
		
		if( generalForm.elements["overallquality"].selValue < 4 ) then
			if( ScriptCB_GetShellActive() ) then
				local resIndex, multisampleIndex				
				this.resX, this.resY = ScriptCB_GetCustomResolution(generalForm.elements["overallquality"].selValue)
				--go from res to index?
				for idx, resItem in customForm.elements["resolution"].values do
					if (resItem.data.resX == this.resX and resItem.data.resY == this.resY) then
						customForm.elements["resolution"].selValue = idx
						break
					end
				end
				
				local multisampleIndex = 1
				customForm.elements["multisample"].selValue = multisampleIndex
				this.iMultiSample = customForm.elements["multisample"].values[multisampleIndex].data.multisampleType
				this.iMultiSampleQuality = customForm.elements["multisample"].values[multisampleIndex].data.multisampleQuality
			end

			customForm.elements["lightingquality"].selValue, resIndex, multisampleIndex,
			customForm.elements["texturedetail"].selValue, customForm.elements["texturequality"].selValue,
			customForm.elements["viewdistance"].selValue, customForm.elements["loddistance"].selValue,
			customForm.elements["waterquality"].selValue, customForm.elements["terrainquality"].selValue,
			customForm.elements["particlequality"].selValue, customForm.elements["shadowquality"].selValue,
			customForm.elements["specularquality"].selValue, customForm.elements["lightbloom"].selValue,
			customForm.elements["bumpmapping"].selValue, customForm.elements["motionblur"].selValue, 
			customForm.elements["distortion"].selValue = ScriptCB_GetCustomVideoOptions(generalForm.elements["overallquality"].selValue)    
			Form_SetValues(customForm)
			Form_SetValues(generalForm)
			
			this.bChangedSettings = true
			if(gPlatformStr == "PC") and this.bShellMode then
				--IFObj_fnSetVis(this.donebutton, this.bChangedSettings)
				ifs_opt_pcvideo_fnSetCancelVis(this, this.bChangedSettings)
			end
		end
    end,
  
	OnRadioChanged = function(buttongroup, btnNum)
		-- 'buttongroup' is the button group (radiobuttons[key])
		local this = ifs_opt_pcvideo
		local form = this.formcontainergeneral.form
		for key, element in pairs(form.elements) do
			if ( type(element) == "table" ) then
				if ( element.tag == buttongroup.tag ) then
					form.elements[element.tag].selValue = btnNum
					Form_SetValues(form)
				end
			end
		end
		form = this.formcontainercustom.form
		for key, element in pairs(form.elements) do
			if ( type(element) == "table" and element.tag == buttongroup.tag ) then
				form.elements[element.tag].selValue = btnNum
				Form_SetValues(form)
			end
		end
		if(buttongroup.tag == "vsync") then
			this.bVsyncHalf = nil
			ifs_opt_pcvideo_fnShowRows(this)
		end

		this.bChangedSettings = true
		this:ApplySettings(true)
		if(gPlatformStr == "PC") and this.bShellMode then
			--IFObj_fnSetVis(this.donebutton, this.bChangedSettings)
			ifs_opt_pcvideo_fnSetCancelVis(this, this.bChangedSettings)
		end
	end,
  
    OnElementChanged = function(form, element)
		local this = ifs_opt_pcvideo
		
		local generalForm = this.formcontainergeneral.form
		local customForm = this.formcontainercustom.form
    
  		if( form == customForm)  then
  			generalForm.elements["overallquality"].selValue = 4
			Form_SetValues(generalForm)
  		end

		if( element.tag == "adapter" ) then
			if( Settings.Set("Core.Monitor", ifs_opt_pcvideo_fnSelData(form, "adapter") + 1) ) then
				Popup_Ok.fnDone = nil
				Popup_Ok:fnActivate(1)
				gPopup_fnSetTitleStr(Popup_Ok, "Restart the game to use the new monitor.")
			end
			return
		end

		if( element.tag == "overallquality" )  then
			this:UpdateOverallQuality(form.elements["overallquality"].selValue)				
		elseif( element.tag == "multisample" ) then
		
			this.iMultiSample = customForm.elements["multisample"].values[customForm.elements["multisample"].selValue].data.multisampleType
			this.iMultiSampleQuality = customForm.elements["multisample"].values[customForm.elements["multisample"].selValue].data.multisampleQuality
			
			-- limit options in resolution by new multisample selection
			ScriptCB_FillResolutionTable(this.iMultiSample, this.iMultiSampleQuality)
			customForm.elements["resolution"].values = ifs_opt_pcvideo_reslistbox_contents
			ListManager_fnFillContents(customForm.dropdowns["resolution"].listbox,
				customForm.elements["resolution"].values,
				customForm.dropdowns["resolution"].listbox.Layout)
		
			for idx, resItem in form.elements["resolution"].values do
				if (IsVideoModeSupported(resItem.data.resX, resItem.data.resY, this.iMultiSample, this.iMultiSampleQuality)) then
					resItem.bUnselectable = nil
				else
					resItem.bUnselectable = 1
				end
			end
			
            if (not IsVideoModeSupported(this.resX, this.resY, this.iMultiSample, this.iMultiSampleQuality)) then
                this.resX, this.resY = GetMaxScreenSizeForMultisamplingMode(this.iMultiSample, this.iMultiSampleQuality);
                local selectIdx = 1
                if (this.resX ~= nil) then
                    for idx, resItem in form.elements["resolution"].values do
                        if (resItem.data.resX == this.resX and resItem.data.resY == this.resY) then
                            selectIdx = idx
                            break
                        end
                    end
                else
                    resItem = form.elements["resolution"].values[selectIdx]
                    this.resX = resItem.data.resX
                    this.resY = resItem.data.resY
                end
                
                form.elements["resolution"].selValue = selectIdx
            end

			Form_UpdateElement(form, "resolution")

		elseif( element.tag == "resolution" ) then
		-- update multisample table based on resolution selection
			ifs_opt_pcvideo_fnFillMultisample(this, true)

		elseif ( element.tag == "brightness" or element.tag == "contrast" ) then
			ScriptCB_SetPCBrightnessContrast(form.elements["brightness"].selValue, form.elements["contrast"].selValue)
			Form_UpdateElement(form, "brightness")
			Form_UpdateElement(form, "contrast")
		elseif ( element.tag == "displaymode" ) then
			ifs_opt_pcvideo_fnFillMultisample(this, true)
		elseif ( element.tag == "fov" ) then
			element.selValue = math.floor(element.selValue + 0.5)
			this.iDisplayFov = element.selValue
			Form_SetValues(form)
		elseif ( element.tag == "hudsize" ) then
			element.selValue = math.floor(element.selValue / 5 + 0.5) * 5
			this.iDisplayHudScale = element.selValue
			Form_SetValues(form)
		elseif ( element.tag == "hudwidth" ) then
			element.selValue = math.floor(element.selValue / 5 + 0.5) * 5
			this.iDisplayHudWidth = element.selValue
			Form_SetValues(form)
		elseif ( element.tag == "anisotropy" ) then
			this.iDisplayAnisotropy = ifs_opt_pcvideo_fnSelData(form, "anisotropy", 0)
		end

		this.bChangedSettings = true
		this:ApplySettings(true)
		if(element.tag == "resolution" or element.tag == "displaymode" or element.tag == "overallquality" or element.tag == "multisample") then
			ifs_opt_pcvideo_fnShowRows(this)
		end
		if(gPlatformStr == "PC") and this.bShellMode then
			--IFObj_fnSetVis(this.donebutton, this.bChangedSettings)
			ifs_opt_pcvideo_fnSetCancelVis(this, this.bChangedSettings)
		end
    end,
  

	Input_Back = function(this)
		if(ScriptCB_PollDisplayConfirm() ~= 0) then
			return
		end

		ScriptCB_SndPlaySound("shell_menu_exit")
		if(not this.bShellMode) then
			ifs_opt_pcvideo_fnApply(this)
		end
	end,

	Input_Start = function(this)
		if not this.bShellMode then
 			this.bResetProfile = 1
			ScriptCB_SetPCBrightnessContrast(this.fOriginalBrightness, this.fOriginalContrast)
			ScriptCB_PopScreen()
		end
	end,
	
    Input_GeneralRight = function(this)
        ScriptCB_SndPlaySound("shell_menu_ok");
        local generalForm = this.formcontainergeneral.form    
        local customForm = this.formcontainercustom.form           
   		Form_GeneralRight(generalForm)
   		Form_GeneralRight(customForm)
    end,

    Input_GeneralLeft = function(this)
		ScriptCB_SndPlaySound("shell_menu_ok");
        local generalForm = this.formcontainergeneral.form    
        local customForm = this.formcontainercustom.form           
   		Form_GeneralLeft(generalForm)
   		Form_GeneralLeft(customForm)
    end,

    Input_GeneralUp = function(this)
        -- If base class handled this work, then we're done
        if(gShellScreen_fnDefaultInputUp(this)) then
            return
        end
      
        local generalForm = this.formcontainergeneral.form    
        local customForm = this.formcontainercustom.form           
      
        if(Form_GeneralUp(generalForm)) then
			return
		end
        if(Form_GeneralUp(customForm)) then
			return
		end

        -- update the general buttons
        gDefault_Input_GeneralUp(this)
    end,

    Input_GeneralDown = function(this)
        -- If base class handled this work, then we're done
        if(gShellScreen_fnDefaultInputDown(this)) then
            return
        end
      
        local generalForm = this.formcontainergeneral.form    
        local customForm = this.formcontainercustom.form           

        if(Form_GeneralDown(generalForm)) then
			return
		end
        if(Form_GeneralDown(customForm)) then
			return
		end

         -- update general buttons
         gDefault_Input_GeneralDown(this)
    end,

    Update = function(this, fDt)
        gIFShellScreenTemplate_fnUpdate(this, fDt)  -- always call base class
        local generalForm = this.formcontainergeneral.form    
        local customForm = this.formcontainercustom.form           
		Form_Update(generalForm, fDt)
		Form_Update(customForm, fDt)
		if(ScriptCB_GetShellActive()) then
			ifs_opt_pcvideo_fnConfirmUpdate(this)
		end
		ifs_opt_pcvideo_fnUiSync(this)
    end,
}


ifs_opt_pcvideo_general_options_layout = {
    yTop = 25,
    yHeight = 25,
    ySpacing  = 0,
    UseYSpacing = 1,
    xSpacing = 20,
  
    width = 330,
    font = "gamefont_tiny",
    flashy = 0,
    
    elements = {
        -- Title is for the left column, string the option (filled in by code later)
		{ tag = "brightness", title = "ifs.videoopt.brightness", fnChanged = ifs_opt_pcvideo.OnElementChanged, selValue = 0.5, control = "slider", minValue = 0.2, maxValue = 0.8 },
        { tag = "contrast", title = "ifs.videoopt.contrast", fnChanged = ifs_opt_pcvideo.OnElementChanged, selValue = 0.5, control = "slider", minValue = 0.2, maxValue = 0.8 },
        --{ tag = "vsync", title = "ifs.VideoOpt.vsync", fnChanged = ifs_opt_pcvideo.OnElementChanged, selValue = 1, control = "button", values = {"common.off", "common.on"} },
		--{ tag = "windowed", hidden = 1, title = "ifs.VideoOpt.windowed", fnChanged = ifs_opt_pcvideo.OnElementChanged, selValue = 1, control = "button", values = {"common.off", "common.on"} },
        --{ tag = "hudscale",  hidden = 1, title = "ifs.videoopt.hudscale", fnChanged = ifs_opt_pcvideo.OnElementChanged, selValue = 1.0, control = "slider", minValue = 0.25, maxValue = 1.0 },
        --{ tag = "overallquality", title = "ifs.videoopt.overallquality", fnChanged = ifs_opt_pcvideo.OnElementChanged, selValue = 1, control = "dropdown", values = {"ifs.VideoOpt.low", "ifs.VideoOpt.med", "ifs.VideoOpt.high", "ifs.VideoOpt.custom"} },
        { tag = "displaymode", title = "Display mode", fnChanged = ifs_opt_pcvideo.OnElementChanged, selValue = 1, control = "dropdown", values = {"Fullscreen", "Windowed", "Borderless"} },
        { tag = "adapter", title = "Monitor", fnChanged = ifs_opt_pcvideo.OnElementChanged, selValue = 1, control = "dropdown", values = {} },
        { tag = "vsync", title = "ifs.VideoOpt.vsync", fnChanged = ifs_opt_pcvideo.OnRadioChanged, selValue = 1, control = "radio", values = {"common.off", "common.on"} },
        { tag = "framecap", title = "Frame cap", fnChanged = ifs_opt_pcvideo.OnElementChanged, selValue = 1, control = "dropdown", values = {} },
        { tag = "futureframes", title = "Future Frame Rendering", fnChanged = ifs_opt_pcvideo.OnRadioChanged, selValue = 2, control = "radio", values = {"common.off", "common.on"} },
        { tag = "fov", title = "Field of view", fnChanged = ifs_opt_pcvideo.OnElementChanged, selValue = 48, control = "slider", minValue = 40, maxValue = 100, sliderMultiplier = 1 },
        { tag = "hudsize", title = "HUD size", fnChanged = ifs_opt_pcvideo.OnElementChanged, selValue = 100, control = "slider", minValue = 50, maxValue = 200, sliderMultiplier = 1 },
        { tag = "hudwidth", title = "HUD width", fnChanged = ifs_opt_pcvideo.OnElementChanged, selValue = 0, control = "slider", minValue = 0, maxValue = 100, sliderMultiplier = 1 },
        { tag = "anisotropy", title = "Anisotropic filtering", fnChanged = ifs_opt_pcvideo.OnElementChanged, selValue = 1, control = "dropdown", values = {} },
        { tag = "hudscale",  hidden = 1, title = "ifs.videoopt.hudscale", fnChanged = ifs_opt_pcvideo.OnElementChanged, selValue = 1.0, control = "slider", minValue = 0.25, maxValue = 1.0 },
        { tag = "overallquality", title = "ifs.videoopt.overallquality", fnChanged = ifs_opt_pcvideo.OnElementChanged, selValue = 1, control = "dropdown", values = {"ifs.VideoOpt.low", "ifs.VideoOpt.med", "ifs.VideoOpt.high", "ifs.VideoOpt.custom"} },
    },
}

ifs_opt_pcvideo_custom_options_layout = {
    yTop = 25,
    yHeight = 25,
    ySpacing  = 0,
    UseYSpacing = 1,
    xSpacing = 20,
  
    width = 330,
    font = "gamefont_tiny",
    flashy = 0,
    
    elements = {
        -- Title is for the left column, string the option (filled in by code later)
        { tag = "viewdistance", title = "ifs.VideoOpt.viewdistance", fnChanged = ifs_opt_pcvideo.OnElementChanged, selValue = 0.5, control = "slider", minValue = 0.0, maxValue = 1.0 },
        { tag = "loddistance", title = "ifs.VideoOpt.loddistance", fnChanged = ifs_opt_pcvideo.OnElementChanged, selValue = 0.5, control = "slider", minValue = 0.0, maxValue = 1.0 },
        { tag = "resolution", title = "ifs.VideoOpt.resolution", fnChanged = ifs_opt_pcvideo.OnElementChanged, selValue = 1, control = "dropdown", values = {}},
        { tag = "multisample", title = "ifs.VideoOpt.multisample", fnChanged = ifs_opt_pcvideo.OnElementChanged, selValue = 1, control = "dropdown", values = {"1", "2", "3", "4",}},	-- fill in values just so showcount can get set better
        { tag = "texturequality", hidden = 1, title = "ifs.videoopt.texturequality", fnChanged = ifs_opt_pcvideo.OnRadioChanged, selValue = 1, control = "radio", values = {"ifs.VideoOpt.16bit", "ifs.VideoOpt.32bit", "ifs.VideoOpt.compressed"} },
        { tag = "texturedetail", title = "ifs.videoopt.texturedetail", fnChanged = ifs_opt_pcvideo.OnElementChanged, selValue = 1, control = "dropdown", values = {"ifs.VideoOpt.low", "ifs.VideoOpt.med", "ifs.VideoOpt.high"} },
        { tag = "terrainquality", hidden = 1, title = "ifs.videoopt.terrainquality", fnChanged = ifs_opt_pcvideo.OnElementChanged, selValue = 1, control = "dropdown", values = {"ifs.VideoOpt.low", "ifs.VideoOpt.med", "ifs.VideoOpt.high"} },
        { tag = "waterquality", title = "ifs.videoopt.waterquality", fnChanged = ifs_opt_pcvideo.OnElementChanged, selValue = 1, control = "dropdown", values = {"ifs.VideoOpt.low", "ifs.VideoOpt.med", "ifs.VideoOpt.high"} },
        { tag = "particlequality", hidden = 1, title = "ifs.VideoOpt.particlequality", fnChanged = ifs_opt_pcvideo.OnElementChanged, selValue = 1, control = "dropdown", values = {"ifs.VideoOpt.low", "ifs.VideoOpt.med", "ifs.VideoOpt.high"} },
        { tag = "shadowquality", title = "ifs.VideoOpt.shadows", fnChanged = ifs_opt_pcvideo.OnElementChanged, selValue = 1, control = "dropdown", values = {"common.off", "ifs.VideoOpt.low", "ifs.VideoOpt.high"} },
        { tag = "specularquality", hidden = 1, title = "ifs.VideoOpt.specularquality", fnChanged = ifs_opt_pcvideo.OnElementChanged, selValue = 1, control = "dropdown", values = {"common.off", "ifs.VideoOpt.low", "ifs.VideoOpt.high"} },
        { tag = "bumpmapping", hidden = 1, title = "ifs.VideoOpt.bumpmapping", fnChanged = ifs_opt_pcvideo.OnRadioChanged, selValue = 1, control = "radio", values = {"common.off", "common.on"} },
        { tag = "motionblur", hidden = 1, title = "ifs.videoopt.motionblur", fnChanged = ifs_opt_pcvideo.OnRadioChanged, selValue = 1, control = "radio", values = {"common.off", "common.on"} },
        { tag = "distortion", hidden = 1, title = "ifs.videoopt.distortion", fnChanged = ifs_opt_pcvideo.OnRadioChanged, selValue = 1, control = "radio", values = {"common.off", "common.on"} },
        { tag = "lightingquality", title = "ifs.videoopt.lightingquality", fnChanged = ifs_opt_pcvideo.OnElementChanged, selValue = 1, control = "dropdown", values = {"ifs.VideoOpt.low", "ifs.VideoOpt.med", "ifs.VideoOpt.high"} },
        { tag = "lightbloom", title = "ifs.videoopt.lightbloom", fnChanged = ifs_opt_pcvideo.OnRadioChanged, selValue = 1, control = "radio", values = {"common.off", "common.on"} },
    },
}


---------------------------------------------- GENERAL OPTIONS CODE ------------------------------------


function ifs_opt_pcvideo_fnBuildScreen(this,layout)
	-- Ask game for screen size, used to make sliders
	local w
	local h
	w,h = ScriptCB_GetSafeScreenInfo()
  
	-- add pc profile & title version text
	AddPCTitleText( this )

	local display = ScriptCB_GetDisplayOptions() or {}
	local function SeedList(seedLayout, tag, list, label, data)
		if(type(list) ~= "table" or table.getn(list) == 0) then
			list = { { label = ScriptCB_tounicode(label), data = data or 0 } }
		end
		for k, element in pairs(seedLayout.elements) do
			if(element.tag == tag) then
				element.values = list
			end
		end
	end
	SeedList(ifs_opt_pcvideo_general_options_layout, "adapter", display.adapters, "Monitor 1")
	SeedList(ifs_opt_pcvideo_general_options_layout, "framecap", display.fpscaps, "Auto", -1)
	SeedList(ifs_opt_pcvideo_general_options_layout, "anisotropy", display.anisotropies, "Off", 0)
	ScriptCB_FillMultisampleTable()
	SeedList(ifs_opt_pcvideo_custom_options_layout, "multisample", ifs_opt_pcvideo_fsaalistbox_contents, "Off")

	ifs_opt_pcvideo_general_options_layout.width = w * 0.50
	ifs_opt_pcvideo_custom_options_layout.width = w * 0.50

	this.formcontainergeneral = NewIFContainer {
		ScreenRelativeX = 0.24,
		ScreenRelativeY = 0,
		x = 0,
		y = 50,
	}
  
	this.formcontainercustom = NewIFContainer {
		ScreenRelativeX = 0.77,
		ScreenRelativeY = 0,
		x = 0,
		y = 50,
	}  
	
	this.formcontainergeneral.title = NewIFText {
		halign = "hcenter",
		valign = "vcenter",
		textw = ifs_opt_pcvideo_general_options_layout.width,
		string = "ifs.videoopt.titlegeneral",
		font = "gamefont_medium", 
		flashy=0,
	}

	this.formcontainercustom.title = NewIFText {
		halign = "hcenter",
		valign = "vcenter",
		textw = ifs_opt_pcvideo_custom_options_layout.width,
		string = "ifs.videoopt.titlecustom",
		font = "gamefont_medium", 
		flashy=0,
	}
	
	for k, element in pairs(ifs_opt_pcvideo_general_options_layout.elements) do
		element.width = ifs_opt_pcvideo_general_options_layout.width * 0.40
	end
	for k, element in pairs(ifs_opt_pcvideo_custom_options_layout.elements) do
		element.width = ifs_opt_pcvideo_custom_options_layout.width * 0.40
	end
  
	Form_AppendSettingsBlock(this.formcontainergeneral, ifs_opt_pcvideo_general_options_layout, "Video")
	Form_CreateVertical(this.formcontainergeneral, ifs_opt_pcvideo_general_options_layout);
	Form_CreateVertical(this.formcontainercustom, ifs_opt_pcvideo_custom_options_layout);
	this.formcontainercustom.form.dropdowns.x = this.formcontainercustom.form.dropdowns.x + 10
	this.formcontainergeneral.form.dropdowns.x = this.formcontainergeneral.form.dropdowns.x + 10
	this.formcontainercustom.form.dropdowns.y = this.formcontainercustom.form.dropdowns.y + 2
	this.formcontainergeneral.form.dropdowns.y = this.formcontainergeneral.form.dropdowns.y + 2
	this.formcontainercustom.form.radiobuttons.x = this.formcontainercustom.form.radiobuttons.x + 5
	this.formcontainergeneral.form.radiobuttons.x = this.formcontainergeneral.form.radiobuttons.x + 5
	this.formcontainercustom.form.buttons.x = this.formcontainercustom.form.buttons.x - 30
	this.formcontainergeneral.form.buttons.x = this.formcontainergeneral.form.buttons.x - 30
	this.formcontainercustom.form.buttons.y = this.formcontainercustom.form.buttons.y + 3
	this.formcontainergeneral.form.buttons.y = this.formcontainergeneral.form.buttons.y + 3
	this.formcontainercustom.form.sliders.y = this.formcontainercustom.form.sliders.y + 3
	this.formcontainergeneral.form.sliders.y = this.formcontainergeneral.form.sliders.y + 3
	
	local BackButtonW = 150
	local BackButtonH = 25
  
	this.cancelbutton = NewPCIFButton
	{
		ScreenRelativeX = 0.0, -- right
		ScreenRelativeY = 1.0, -- bottom
		y = -15, -- just above bottom
		x = BackButtonW * 0.5,
		btnw = BackButtonW,
		btnh = BackButtonH,
		font = "gamefont_medium",
		bg_width = BackButtonW,
		noTransitionFlash = 1,
		tag = "cancel",
		string = "common.cancel",
	}

	this.autodetectbutton = NewPCIFButton
	{
		ScreenRelativeX = 0.5,
		ScreenRelativeY = 1.0,
		y = -15,
		x = 0,
		btnw = BackButtonW*1.5,
		btnh = BackButtonH,
		font = "gamefont_medium",
		noTransitionFlash = 1,
		tag = "autodetect",
		string = "common.reset",
	}
	
	this.donebutton =   NewPCIFButton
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
		tag = "apply",
		string = "common.accept",
	}

--	this.Background = NewIFImage
--	{
--		ZPos = 255,
--		x = w/2,  --centered on the x
--		y = h/2, -- inertUVs = 1,
--		alpha = 10,
--		localpos_l = -w/1.5, localpos_t = -h/1.5,
--		localpos_r = w/1.5, localpos_b =  h/1.5,
--		texture = "opaque_black",
--		ColorR = 20, ColorG = 20, ColorB = 150, -- blue
--	}

	ifelem_tabmanager_Create(this, gPCMainTabsLayout, gPCOptionsTabsLayout)
end


ifs_opt_pcvideo_fnBuildScreen(ifs_opt_pcvideo,ifs_opt_pcvideo_general_options_layout)
ifs_opt_pcvideo_fnBuildScreen = nil

AddIFScreen(ifs_opt_pcvideo,"ifs_opt_pcvideo")





