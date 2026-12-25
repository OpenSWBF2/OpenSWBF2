function ifs_opt_mods_fnRow(Row)
	local ValueStr = "common.off"
	if(Row.bOn) then
		ValueStr = "common.on"
	end
	Row.ustr = ifs_opt_modsettings_fnCat(ScriptCB_tounicode(Row.name .. " "), ScriptCB_getlocalizestr(ValueStr))
	return Row
end

function ifs_opt_mods_fnDone()
	Popup_Ok.fnDone = nil
	ScriptCB_PopScreen()
end

ifs_opt_mods_layout = ifs_opt_modsettings_fnNewLayout()

ifs_opt_mods = ifs_opt_modsettings_fnNewList {
	LayoutName = "ifs_opt_mods_layout",
	titleText = "MODS",

	fnBegin = function(this)
		this.ModRows = {}
		local Mods = ScriptCB_GetModList()
		local i
		for i = 1, table.getn(Mods) do
			table.insert(this.ModRows, { name = Mods[i].name, bOn = Mods[i].enabled, bStart = Mods[i].enabled })
		end
	end,

	fnRows = function(this)
		local i
		for i = 1, table.getn(this.ModRows) do
			ifs_opt_mods_fnRow(this.ModRows[i])
		end
		return this.ModRows
	end,

	fnRowInput = function(this, Row, d, bAccept)
		Row.bOn = not Row.bOn
		ifelm_shellscreen_fnPlaySound(this.acceptSound)
		return true
	end,

	fnBack = function(this)
		local Changed = {}
		local i
		for i = 1, table.getn(this.ModRows) do
			local Row = this.ModRows[i]
			if(Row.bOn ~= Row.bStart) then
				table.insert(Changed, { name = Row.name, enabled = Row.bOn })
			end
		end
		if(table.getn(Changed) == 0) then
			ScriptCB_PopScreen()
			return
		end
		Popup_Ok.fnDone = ifs_opt_mods_fnDone
		Popup_Ok:fnActivate(1)
		if(ScriptCB_SetModsEnabled(Changed)) then
			gPopup_fnSetTitleUStr(Popup_Ok, ScriptCB_tounicode("Mod changes take effect the next time the menus load."))
		else
			gPopup_fnSetTitleStr(Popup_Ok, ifs_saveop.PlatformBaseStr .. ".save16")
		end
	end,
}

ConsoleUi_Screens.ifs_opt_mods = ifs_opt_modsettings_fnUiList()
AddIFScreen(ifs_opt_mods, "ifs_opt_mods")
ifs_opt_mods = DoPostDelete(ifs_opt_mods)
