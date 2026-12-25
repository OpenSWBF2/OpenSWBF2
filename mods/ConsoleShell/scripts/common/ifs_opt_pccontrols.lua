ifs_opt_pccontrols_iBind = 1

ifs_opt_pccontrols_ModeStrings = {
	"ifs.Controls.SoldierTab",
	"ifs.Controls.VehicleTab",
	"ifs.Controls.FlyerTab",
	"ifs.Controls.JediTab",
	"ifs.Controls.TurretTab",
}

ifs_opt_pccontrols_Shown = {
	["Core.MouseSensitivity"] = 1,
	["Core.JoySensitivityX"] = 1,
	["Core.DeadZone"] = 1,
	["Core.InvertY"] = 1,
	["Core.MouseTurnAssist"] = 1,
}

ifs_opt_pccontrols_Popup_KeyPress = NewPopup {
	ScreenRelativeX = 0.5,
	ScreenRelativeY = 0.5,
	height = 170,
	width = 275,
	ZPos = 50,

	title = NewIFText {
		string = "ifs.GameOpt.pc_keybindpopup",
		font = "gamefont_medium",
		textw = 250,
		texth = 150,
		y = -60,
		inert = 1,
		nocreatebackground = 1,
	},

	buttons = NewIFContainer {
	},

	Input_GeneralUp = function(this)
	end,
	Input_GeneralDown = function(this)
	end,
	Input_GeneralLeft = function(this)
	end,
	Input_GeneralRight = function(this)
	end,

	Enter = function(this)
		this.gDelay = 0.35

		ScriptCB_EnableCursor(false)

		local action = ScriptCB_GetActionFromIdx(ifs_opt_pccontrols_iBind)
		local mode = ScriptCB_GetControlMode()

		if ( action == 30 and mode == 2 ) then
			IFText_fnSetUString(this.title, ScriptCB_getlocalizestr("ifs.GameOpt.pc_keybindpopup_ccw"))
		elseif ( action == 30 ) then
			IFText_fnSetUString(this.title, ScriptCB_getlocalizestr("ifs.GameOpt.pc_keybindpopup_right"))
		elseif ( action == 31 and mode == 2 ) then
			IFText_fnSetUString(this.title, ScriptCB_getlocalizestr("ifs.GameOpt.pc_keybindpopup_throttle"))
		elseif ( action == 31 and mode == 4 ) then
			IFText_fnSetUString(this.title, ScriptCB_getlocalizestr("ifs.GameOpt.pc_keybindpopup_zoom"))
		elseif ( action == 31 ) then
			IFText_fnSetUString(this.title, ScriptCB_getlocalizestr("ifs.GameOpt.pc_keybindpopup_forward"))
		elseif ( action == 32 ) then
			IFText_fnSetUString(this.title, ScriptCB_getlocalizestr("ifs.GameOpt.pc_keybindpopup_right"))
		elseif ( action == 33 ) then
			IFText_fnSetUString(this.title, ScriptCB_getlocalizestr("ifs.GameOpt.pc_keybindpopup_up"))
		else
			IFText_fnSetUString(this.title, ScriptCB_getlocalizestr("ifs.GameOpt.pc_keybindpopup"))
		end
	end,

	Input_Back = function(this)
	end,

	Update = function(this, fDt)
		gIFShellScreenTemplate_fnUpdate(this, fDt)
		this.gDelay = this.gDelay - fDt

		if (this.gDelay > 0.0) then
			return
		end

		local rtype = ScriptCB_SetBinding(ifs_opt_pccontrols_iBind, fDt)
		if(rtype == 1) then
			ifs_opt_modsettings_fnRefresh(ifs_opt_pccontrols)
			ScriptCB_EnableCursor(true)
			gPopup_fnInput_Back(this)
		end
	end
}
CreatePopupInC(ifs_opt_pccontrols_Popup_KeyPress,"ifs_opt_pccontrols_Popup_KeyPress")
ConsoleUi_tPopups.ifs_opt_pccontrols_Popup_KeyPress = 1

function ifs_opt_pccontrols_fnSetJoySens(this, e, v)
	if((v ~= e.value) and Settings.Set({ ["Core.JoySensitivityX"] = v, ["Core.JoySensitivityY"] = v })) then
		ifelm_shellscreen_fnPlaySound(this.acceptSound)
		return true
	end
	return false
end

ifs_opt_pccontrols_layout = ifs_opt_modsettings_fnNewLayout()

ifs_opt_pccontrols = ifs_opt_modsettings_fnNewList {
	LayoutName = "ifs_opt_pccontrols_layout",
	titleText = "ifs.GameOpt.pc_optionstitle",

	fnBegin = function(this)
		Settings.Begin("Controls")
	end,

	fnRows = function(this)
		local Rows = {}
		local iMode = ScriptCB_GetControlMode()
		table.insert(Rows, { kind = "mode", ustr = ifs_opt_modsettings_fnText(ifs_opt_pccontrols_ModeStrings[iMode + 1] or "") })
		local list = Settings.List("Controls") or {}
		local i
		for i = 1, table.getn(list) do
			local e = list[i]
			local bShow = (e.owner == "Core") and e.visible and ifs_opt_pccontrols_Shown[e.id]
			if((e.id == "Core.MouseTurnAssist") and ((iMode == 0) or (iMode == 3))) then
				bShow = nil
			end
			if(bShow) then
				local Row = ifs_opt_modsettings_fnEntryRow(e)
				if(e.id == "Core.JoySensitivityX") then
					Row.fnSet = ifs_opt_pccontrols_fnSetJoySens
				end
				table.insert(Rows, Row)
			end
		end
		ScriptCB_GetKeyBoardCmds()
		local Cmds = ifs_opt_pckeyboard_listbox_contents or {}
		for i = 1, table.getn(Cmds) do
			table.insert(Rows, { kind = "bind", iBind = i, ustr = ifs_opt_modsettings_fnCat(Cmds[i].actionStr, Cmds[i].keyStr) })
		end
		return Rows
	end,

	fnRowInput = function(this, Row, d, bAccept)
		if(Row.kind == "mode") then
			ScriptCB_SetControlMode(ifs_opt_modsettings_fnWrap(ScriptCB_GetControlMode() + 1, d, table.getn(ifs_opt_pccontrols_ModeStrings)) - 1)
			ifelm_shellscreen_fnPlaySound(this.selectSound)
			return true
		elseif((Row.kind == "bind") and bAccept) then
			ifelm_shellscreen_fnPlaySound(this.acceptSound)
			ifs_opt_pccontrols_iBind = Row.iBind
			ifs_opt_pccontrols_Popup_KeyPress:fnActivate(1)
		end
		return false
	end,

	fnBack = function(this)
		Settings.Apply("Controls")
		ScriptCB_PopScreen()
	end,
}

ConsoleUi_Screens.ifs_opt_pccontrols = ifs_opt_modsettings_fnUiList()
AddIFScreen(ifs_opt_pccontrols, "ifs_opt_pccontrols")
ifs_opt_pccontrols = DoPostDelete(ifs_opt_pccontrols)
