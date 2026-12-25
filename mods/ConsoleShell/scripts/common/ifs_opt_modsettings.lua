function ifs_opt_modsettings_fnText(key)
	return ScriptCB_getlocalizestr(key, 1) or ScriptCB_tounicode(key)
end

function ifs_opt_modsettings_fnCat(a, b)
	return string.sub(a, 1, -3) .. b
end

function ifs_opt_modsettings_fnLabelValue(label, ValueUStr)
	return ifs_opt_modsettings_fnCat(ifs_opt_modsettings_fnCat(ifs_opt_modsettings_fnText(label), ScriptCB_tounicode(": ")), ValueUStr)
end

function ifs_opt_modsettings_fnOptions(e)
	return e.options or e.poptions or {}
end

function ifs_opt_modsettings_fnOptionText(o)
	if(not o) then
		return ifs_opt_modsettings_fnText("")
	end
	return o.ulabel or ifs_opt_modsettings_fnText(o.label or "")
end

function ifs_opt_modsettings_fnSel(e, value)
	local opts = ifs_opt_modsettings_fnOptions(e)
	local k
	for k = 1, table.getn(opts) do
		if(opts[k].value == value) then
			return k
		end
	end
	return 1
end

function ifs_opt_modsettings_fnStep(e)
	local step = e.step or 0
	if(step <= 0) then
		step = (e.max - e.min) / 100
	end
	if(step <= 0) then
		step = 1
	end
	return step
end

function ifs_opt_modsettings_fnSnap(e, v)
	local step = ifs_opt_modsettings_fnStep(e)
	v = e.min + math.floor((v - e.min) / step + 0.5) * step
	return math.min(e.max, math.max(e.min, v))
end

function ifs_opt_modsettings_fnNumber(e, v)
	local step = ifs_opt_modsettings_fnStep(e)
	local d = 0
	if(math.abs(step - math.floor(step + 0.5)) > 0.0001) then
		d = 1
		if(math.abs(step * 10 - math.floor(step * 10 + 0.5)) > 0.0001) then
			d = 2
		end
	end
	return ScriptCB_tounicode(string.format("%." .. d .. "f", v) .. (e.suffix or ""))
end

function ifs_opt_modsettings_fnValueText(e)
	if(e.type == "slider") then
		return ifs_opt_modsettings_fnNumber(e, e.value or e.min)
	elseif(e.type == "switch") then
		if(e.value) then
			return ScriptCB_getlocalizestr("common.on")
		end
		return ScriptCB_getlocalizestr("common.off")
	end
	local opts = ifs_opt_modsettings_fnOptions(e)
	return ifs_opt_modsettings_fnOptionText(opts[ifs_opt_modsettings_fnSel(e, e.value)])
end

function ifs_opt_modsettings_fnEntryRow(e)
	local Row = {
		e = e,
		ustr = ifs_opt_modsettings_fnLabelValue(e.label, ifs_opt_modsettings_fnValueText(e)),
		bLocked = not e.enabled,
	}
	if(e.type == "slider") then
		local fRange = e.max - e.min
		Row.fSlider = 0
		if(fRange > 0) then
			Row.fSlider = ((e.value or e.min) - e.min) / fRange
		end
	end
	return Row
end

function ifs_opt_modsettings_fnSetValue(this, e, v)
	if((v ~= e.value) and Settings.Set(e.id, v)) then
		ifelm_shellscreen_fnPlaySound(this.acceptSound)
		return true
	end
	return false
end

function ifs_opt_modsettings_fnSetRow(this, Row, v)
	if(Row.fnSet) then
		return Row.fnSet(this, Row.e, v)
	end
	return ifs_opt_modsettings_fnSetValue(this, Row.e, v)
end

function ifs_opt_modsettings_fnStepEntry(this, Row, d)
	local e = Row.e
	if(not e.enabled) then
		return false
	end
	local v
	if(e.type == "slider") then
		v = ifs_opt_modsettings_fnSnap(e, ifs_opt_modsettings_fnSnap(e, e.value or e.min) + d * ifs_opt_modsettings_fnStep(e))
	elseif(e.type == "switch") then
		v = not e.value
	else
		local opts = ifs_opt_modsettings_fnOptions(e)
		local n = table.getn(opts)
		if(n == 0) then
			return false
		end
		v = opts[math.mod(ifs_opt_modsettings_fnSel(e, e.value) - 1 + d + n, n) + 1].value
	end
	return ifs_opt_modsettings_fnSetRow(this, Row, v)
end

function ifs_opt_modsettings_fnWrap(k, d, n)
	return math.mod(k - 1 + d + n, n) + 1
end

function ifs_opt_modsettings_CreateItem(layout)
	local Temp = NewIFContainer {
		x = layout.x - 0.5 * layout.width,
		y = layout.y,
	}

	Temp.textitem = NewIFText {
		x = 10,
		y = layout.height * -0.5 + 2,
		halign = "left", valign = "vcenter",
		font = gListboxItemFont,
		textw = layout.width - 20, texth = layout.height,
		startdelay=math.random()*0.5, nocreatebackground=1,
	}

	Temp.slider = NewHSlider {
		x = layout.width * 0.78,
		y = 0,
		width = layout.width * 0.3,
		height = math.min(24, layout.height - 4),
		thumbwidth = 10,
		texturebg = "slider_sound",
		texturefg = "slider_fg",
	}

	return Temp
end

function ifs_opt_modsettings_PopulateItem(Dest, Row, bSelected, iColorR, iColorG, iColorB, fAlpha)
	if(Row) then
		IFText_fnSetUString(Dest.textitem, Row.ustr)
		IFObj_fnSetColor(Dest.textitem, iColorR, iColorG, iColorB)
		if(Row.bLocked) then
			fAlpha = fAlpha * 0.5
		end
		IFObj_fnSetAlpha(Dest.textitem, fAlpha)
		if(Row.fSlider) then
			Dest.slider.thumbposn = Row.fSlider
			HSlider_MoveThumb(Dest.slider)
			if(bSelected) then
				HSlider_fnSetAlpha(Dest.slider, 1.0)
			else
				HSlider_fnSetAlpha(Dest.slider, 0.4)
			end
		end
	end
	IFObj_fnSetVis(Dest.textitem, Row)
	IFObj_fnSetVis(Dest.slider, Row and Row.fSlider)
end

function ifs_opt_modsettings_fnNewLayout()
	return {
		showcount = 10,
		yHeight = 20,
		ySpacing  = 0,
		x = 0,
		slider = 1,
		CreateFn = ifs_opt_modsettings_CreateItem,
		PopulateFn = ifs_opt_modsettings_PopulateItem,
	}
end

function ifs_opt_modsettings_fnRedraw(this)
	local Layout = _G[this.LayoutName]
	local iCount = table.getn(this.Rows)
	if((Layout.SelectedIdx or 1) > iCount) then
		Layout.SelectedIdx = math.max(1, iCount)
		Layout.CursorIdx = Layout.SelectedIdx
	end
	ListManager_fnFillContents(this.listbox, this.Rows, Layout)
end

function ifs_opt_modsettings_fnRefresh(this)
	this.Rows = this:fnRows()
	ifs_opt_modsettings_fnRedraw(this)
end

function ifs_opt_modsettings_fnInput(this, d, bAccept)
	local Layout = _G[this.LayoutName]
	local Row = this.Rows[Layout.SelectedIdx or 1]
	if(not Row) then
		return
	end
	if(Row.e) then
		if(not ifs_opt_modsettings_fnStepEntry(this, Row, d)) then
			return
		end
	elseif(not (this.fnRowInput and this:fnRowInput(Row, d, bAccept))) then
		return
	end
	ifs_opt_modsettings_fnRefresh(this)
end

function ifs_opt_modsettings_fnNewList(Template)
	local this = NewIFShellScreen {
		nologo = 1,
		movieIntro      = nil,
		movieBackground = nil,
		bNohelptext_backPC = 1,
		bNohelptext_accept = 1,
		bDimBackdrop = 1,
		LayoutName = Template.LayoutName,
		fnRows = Template.fnRows,
		fnRowInput = Template.fnRowInput,
		fnBegin = Template.fnBegin,
		fnBack = Template.fnBack,
		fnUpdate = Template.fnUpdate,

		Enter = function(this, bFwd)
			gIFShellScreenTemplate_fnEnter(this, bFwd)
			local Layout = _G[this.LayoutName]
			if(bFwd) then
				Layout.FirstShownIdx = 1
				Layout.SelectedIdx = 1
				Layout.CursorIdx = 1
				if(this.fnBegin) then
					this:fnBegin()
				end
			end
			ifs_opt_modsettings_fnRefresh(this)
			ListManager_fnSetFocus(this.listbox)
		end,

		Update = function(this, fDt)
			gIFShellScreenTemplate_fnUpdate(this, fDt)
			if(this.fnUpdate) then
				this:fnUpdate(fDt)
			end
		end,

		Input_Accept = function(this)
			if(gShellScreen_fnDefaultInputAccept(this)) then
				return
			end
			local Layout = _G[this.LayoutName]
			if(gMouseOverHorz and gMouseOverHorz.iRow) then
				local Row = this.Rows[(Layout.FirstShownIdx or 1) + gMouseOverHorz.iRow - 1]
				local e = Row and Row.e
				if(e and (e.type == "slider") and e.enabled) then
					if(ifs_opt_modsettings_fnSetRow(this, Row, ifs_opt_modsettings_fnSnap(e, e.min + gMouseOverHorz.fHitX * (e.max - e.min)))) then
						ifs_opt_modsettings_fnRefresh(this)
					end
				end
				return
			end
			ifs_opt_modsettings_fnInput(this, 1, true)
		end,

		Input_GeneralLeft = function(this)
			ifs_opt_modsettings_fnInput(this, -1)
		end,

		Input_GeneralRight = function(this)
			ifs_opt_modsettings_fnInput(this, 1)
		end,

		Input_Back = function(this)
			if(this.fnBack) then
				this:fnBack()
			else
				ScriptCB_PopScreen()
			end
		end,

		Input_GeneralUp = function(this)
			if(gShellScreen_fnDefaultInputUp(this)) then
				return
			end
			local CurListbox = ListManager_fnGetFocus()
			if(CurListbox) then
				ListManager_fnNavUp(CurListbox)
				ifs_opt_modsettings_fnRedraw(this)
			end
		end,

		Input_GeneralDown = function(this)
			if(gShellScreen_fnDefaultInputDown(this)) then
				return
			end
			local CurListbox = ListManager_fnGetFocus()
			if(CurListbox) then
				ListManager_fnNavDown(CurListbox)
				ifs_opt_modsettings_fnRedraw(this)
			end
		end,
	}

	local Layout = _G[this.LayoutName]
	local w
	local h
	w,h = ScriptCB_GetSafeScreenInfo()

	local BottomIconsHeight = 0
	local BotBoxHeight = 20
	local YPadding = 120

	h = h - BottomIconsHeight - BotBoxHeight - YPadding

	Layout.FontStr = gListboxItemFont
	Layout.iFontHeight = ScriptCB_GetFontHeight(Layout.FontStr)
	Layout.yHeight = 2 * (Layout.iFontHeight + 2)

	local RowHeight = Layout.yHeight + Layout.ySpacing
	Layout.showcount = math.min(Layout.showcount, math.floor(h / RowHeight))

	local listWidth = w * 0.85
	local ListboxHeight = Layout.showcount * RowHeight + 30

	local BoxRelativeX = 0.5
	local BoxX = 0
	if(ScriptCB_GetShellActive()) then
		BoxRelativeX = 0
		BoxX = listWidth * 0.5
	end

	this.listbox = NewButtonWindow {
		ZPos = 200,
		x = BoxX,
		ScreenRelativeX = BoxRelativeX,
		ScreenRelativeY = 0.5,
		width = listWidth,
		height = ListboxHeight,
		titleText = Template.titleText,
	}
	Layout.width = listWidth - 40
	Layout.x = 0

	ListManager_fnInitList(this.listbox, Layout)
	local i
	for i = 1, Layout.showcount do
		this.listbox[i].slider.iRow = i
	end
	return this
end

function ifs_opt_modsettings_fnUiList()
	return {
		rml = "ps2_list.rml",
		parts = function(this)
			return { this.listbox, this.Helptext_Back, this.Helptext_Accept }
		end,
		open = ConsoleUi_fnListOpen,
		mouse = ConsoleUi_fnListMouse,
		move = ConsoleUi_fnListMove,
		sync = ConsoleUi_fnListSync,
	}
end

function ifs_opt_modsettings_fnOwners()
	local Owners = {}
	local Seen = {}
	local regs = Settings.Registries()
	local i, j
	for i = 1, table.getn(regs) do
		local list = Settings.List(regs[i].name) or {}
		for j = 1, table.getn(list) do
			local Owner = list[j].owner
			if((Owner ~= "Core") and list[j].visible and (not Seen[Owner])) then
				Seen[Owner] = 1
				table.insert(Owners, Owner)
			end
		end
	end
	return Owners
end

function ifs_opt_modsettings_fnOwnerRegistries(Owner)
	local Names = {}
	local regs = Settings.Registries()
	local i, j
	for i = 1, table.getn(regs) do
		local list = Settings.List(regs[i].name) or {}
		for j = 1, table.getn(list) do
			if(list[j].owner == Owner) then
				table.insert(Names, regs[i].name)
				break
			end
		end
	end
	return Names
end

ifs_opt_modsettings_page_layout = ifs_opt_modsettings_fnNewLayout()

ifs_opt_modsettings_page = ifs_opt_modsettings_fnNewList {
	LayoutName = "ifs_opt_modsettings_page_layout",
	titleText = "MOD SETTINGS",

	fnBegin = function(this)
		this.Registries = ifs_opt_modsettings_fnOwnerRegistries(this.Owner)
		local i
		for i = 1, table.getn(this.Registries) do
			Settings.Begin(this.Registries[i], true)
		end
	end,

	fnRows = function(this)
		local Rows = {}
		local i, j
		for i = 1, table.getn(this.Registries or {}) do
			local list = Settings.List(this.Registries[i]) or {}
			for j = 1, table.getn(list) do
				if((list[j].owner == this.Owner) and list[j].visible) then
					table.insert(Rows, ifs_opt_modsettings_fnEntryRow(list[j]))
				end
			end
		end
		return Rows
	end,

	fnBack = function(this)
		local i
		for i = 1, table.getn(this.Registries or {}) do
			Settings.Apply(this.Registries[i], true)
		end
		ScriptCB_PopScreen()
	end,
}

ConsoleUi_Screens.ifs_opt_modsettings_page = ifs_opt_modsettings_fnUiList()
AddIFScreen(ifs_opt_modsettings_page, "ifs_opt_modsettings_page")
ifs_opt_modsettings_page = DoPostDelete(ifs_opt_modsettings_page)

ifs_opt_modsettings_vbutton_layout = {
	ySpacing  = 5,
	width = 360,
	font = gMenuButtonFont,
	buttonlist = {},
	title = "MOD SETTINGS",
}

ifs_opt_modsettings = NewIFShellScreen {
	nologo = 1,
	bAcceptIsSelect = 1,
	movieIntro      = nil,
	movieBackground = "shell_sub_left",
	bDimBackdrop = 1,

	buttons = NewIFContainer {
		ScreenRelativeX = 0.5,
		ScreenRelativeY = gDefaultButtonScreenRelativeY,
	},

	Enter = function(this, bFwd)
		gIFShellScreenTemplate_fnEnter(this, bFwd)
		if(bFwd and (table.getn(ifs_opt_modsettings_vbutton_layout.buttonlist) > 0)) then
			local Shown = {}
			local Owners = ifs_opt_modsettings_fnOwners()
			local i
			for i = 1, table.getn(Owners) do
				Shown[Owners[i]] = 1
			end
			local Rows = ifs_opt_modsettings_vbutton_layout.buttonlist
			for i = 1, table.getn(Rows) do
				this.buttons[Rows[i].tag].hidden = not Shown[Rows[i].owner]
			end
			this.CurButton = ShowHideVerticalButtons(this.buttons, ifs_opt_modsettings_vbutton_layout)
			SetCurButton(this.CurButton)
		end
	end,

	Input_Accept = function(this)
		if(gShellScreen_fnDefaultInputAccept(this)) then
			return
		end
		local Rows = ifs_opt_modsettings_vbutton_layout.buttonlist
		local i
		for i = 1, table.getn(Rows) do
			if(this.CurButton == Rows[i].tag) then
				ifelm_shellscreen_fnPlaySound(this.acceptSound)
				ifs_opt_modsettings_page.Owner = Rows[i].owner
				ifs_movietrans_PushScreen(ifs_opt_modsettings_page)
				return
			end
		end
	end,

	Input_Back = function(this)
		ScriptCB_PopScreen()
	end,
}

function ifs_opt_modsettings_fnBuildScreen(this)
	local Owners = ifs_opt_modsettings_fnOwners()
	local i
	for i = 1, table.getn(Owners) do
		table.insert(ifs_opt_modsettings_vbutton_layout.buttonlist, { tag = "owner" .. i, string = Owners[i], owner = Owners[i] })
	end
	if(ScriptCB_GetShellActive() and (gPlatformStr ~= "PC")) then
		ifs_opt_modsettings_vbutton_layout.bLeftJustifyButtons = 1
	end
	if(table.getn(Owners) > 0) then
		this.CurButton = AddVerticalButtons(this.buttons, ifs_opt_modsettings_vbutton_layout)
	end
end

ifs_opt_modsettings_fnBuildScreen(ifs_opt_modsettings)
ifs_opt_modsettings_fnBuildScreen = nil

ConsoleUi_Screens.ifs_opt_modsettings = {
	rml = "ps2_menu.rml",
	layout = function(this)
		return ifs_opt_modsettings_vbutton_layout
	end,
	parts = function(this)
		return { this.buttons, this.Helptext_Back, this.Helptext_Accept }
	end,
	calls = gUi_tMenuCalls,
	mouse = gUi_fnMenuMouse,
	ownsInput = 1,
	open = ConsoleUi_fnMenuOpen,
	sync = ConsoleUi_fnMenuSync,
}
AddIFScreen(ifs_opt_modsettings, "ifs_opt_modsettings")
ifs_opt_modsettings = DoPostDelete(ifs_opt_modsettings)
