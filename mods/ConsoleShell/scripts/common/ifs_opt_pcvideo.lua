function ifs_opt_pcvideo_fnMark(this)
	if(ScriptCB_PollDisplayConfirm() ~= 0) then
		this.bMarkPending = 1
		return
	end
	this.bMarkPending = nil
	Settings.Begin("Video")
end

function ifs_opt_pcvideo_fnSaveFailed(fnNext)
	Popup_Ok.fnDone = function()
		Popup_Ok.fnDone = nil
		if(fnNext) then
			fnNext()
		end
	end
	Popup_Ok:fnActivate(1)
	gPopup_fnSetTitleUStr(Popup_Ok, ScriptCB_tounicode("Display settings could not be saved."))
end

function ifs_opt_pcvideo_fnConfirmEnded(this)
	ifs_opt_modsettings_fnRefresh(this)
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

function ifs_opt_pcvideo_fnResolutionRow(e)
	local resX = Settings.Get("Core.ResolutionX")
	local resY = Settings.Get("Core.ResolutionY")
	local index = ScriptCB_FillResolutionTable(Settings.Get("Core.MultiSample"), Settings.Get("Core.MultiSampleQuality"))
	local values = ifs_opt_pcvideo_reslistbox_contents or {}
	local i
	for i = 1, table.getn(values) do
		if((values[i].data.resX == resX) and (values[i].data.resY == resY)) then
			index = i
		end
	end
	local item = values[index]
	local ValueUStr = ScriptCB_tounicode(resX .. " x " .. resY)
	if(item) then
		ValueUStr = item.label
	end
	return { kind = "resolution", values = values, index = index, ustr = ifs_opt_modsettings_fnLabelValue(e.label, ValueUStr) }
end

function ifs_opt_pcvideo_fnMultisampleRow(e)
	local iType = Settings.Get("Core.MultiSample")
	local iQuality = Settings.Get("Core.MultiSampleQuality")
	local index = ScriptCB_FillMultisampleTable(Settings.Get("Core.ResolutionX"), Settings.Get("Core.ResolutionY"))
	local values = ifs_opt_pcvideo_fsaalistbox_contents or {}
	local i
	for i = 1, table.getn(values) do
		if((values[i].data.multisampleType == iType) and (values[i].data.multisampleQuality == iQuality)) then
			index = i
		end
	end
	local item = values[index]
	local ValueUStr = ScriptCB_tounicode("")
	if(item) then
		ValueUStr = item.label
	end
	return { kind = "multisample", values = values, index = index, ustr = ifs_opt_modsettings_fnLabelValue(e.label, ValueUStr) }
end

ifs_opt_pcvideo_layout = ifs_opt_modsettings_fnNewLayout()

ifs_opt_pcvideo = ifs_opt_modsettings_fnNewList {
	LayoutName = "ifs_opt_pcvideo_layout",
	titleText = "ifs.VideoOpt.title",

	fnBegin = function(this)
		ifs_opt_pcvideo_fnMark(this)
	end,

	fnRows = function(this)
		local Rows = {}
		local display = ScriptCB_GetDisplayOptions()
		local bVsync = Settings.Get("Core.Vsync") ~= 1
		local list = Settings.List("Video") or {}
		local i
		for i = 1, table.getn(list) do
			local e = list[i]
			if((e.owner == "Core") and e.visible) then
				if(e.id == "Core.ResolutionX") then
					if(ScriptCB_GetShellActive()) then
						table.insert(Rows, ifs_opt_pcvideo_fnResolutionRow(e))
					end
				elseif(e.id == "Core.MultiSample") then
					table.insert(Rows, ifs_opt_pcvideo_fnMultisampleRow(e))
				elseif((e.id == "Core.ResolutionY") or (e.id == "Core.MultiSampleQuality")) then
				elseif(e.id == "Core.HudWidth") then
					if(display and display.ultrawide) then
						table.insert(Rows, ifs_opt_modsettings_fnEntryRow(e))
					end
				elseif((e.id == "Core.FrameCap") and bVsync) then
					table.insert(Rows, { ustr = ifs_opt_modsettings_fnLabelValue(e.label, ScriptCB_tounicode("Vsync on")), bLocked = 1 })
				else
					table.insert(Rows, ifs_opt_modsettings_fnEntryRow(e))
				end
			end
		end
		return Rows
	end,

	fnRowInput = function(this, Row, d, bAccept)
		local n = table.getn(Row.values or {})
		if(n == 0) then
			return false
		end
		local data = Row.values[ifs_opt_modsettings_fnWrap(Row.index, d, n)].data
		local bSet
		if(Row.kind == "resolution") then
			bSet = Settings.Set{ ["Core.ResolutionX"] = data.resX, ["Core.ResolutionY"] = data.resY }
		else
			bSet = Settings.Set{ ["Core.MultiSample"] = data.multisampleType, ["Core.MultiSampleQuality"] = data.multisampleQuality }
		end
		if(bSet) then
			ifelm_shellscreen_fnPlaySound(this.acceptSound)
		end
		return bSet
	end,

	fnUpdate = function(this, fDt)
		ifs_opt_pcvideo_fnConfirmUpdate(this)
	end,

	fnBack = function(this)
		if(Settings.Apply("Video") == 2) then
			ifs_opt_pcvideo_fnSaveFailed(ScriptCB_PopScreen)
		else
			ScriptCB_PopScreen()
		end
	end,
}

ConsoleUi_Screens.ifs_opt_pcvideo = ifs_opt_modsettings_fnUiList()
AddIFScreen(ifs_opt_pcvideo, "ifs_opt_pcvideo")
ifs_opt_pcvideo = DoPostDelete(ifs_opt_pcvideo)
