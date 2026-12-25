local Patches = {}
local PrePatches = {}
local fnDoFile = ScriptCB_DoFile

ScriptCB_DoFile = function(name)
	local fnPre = PrePatches[name]
	if(fnPre) then
		PrePatches[name] = nil
		fnPre()
	end
	fnDoFile(name)
	local fnPatch = Patches[name]
	if(fnPatch) then
		Patches[name] = nil
		fnPatch()
	end
end

local PromptTags = {
	btna = "accept",
	btnb = "back",
	btnmisc = "misc1",
	btnmisc2 = "misc2",
	btn_select = "select",
	btn_start = "start",
	btnl1 = "l1",
	btnr1 = "r1",
}

local PromptTextW = 460
local PromptDevice = nil
local fnSetString = nil
local fnSetUString = nil

local function ConsolePC_KeyName(helpstr)
	if((PromptDevice ~= "keyboard") or (not helpstr.promptTag)) then
		return nil
	end
	return ScriptCB_GetGuiKeyName(helpstr.promptTag)
end

local function ConsolePC_ShowText(helpstr)
	local KeyName = ConsolePC_KeyName(helpstr)
	if(KeyName) then
		local ActionUStr = helpstr.promptUStr
		if(not ActionUStr) then
			ActionUStr = ScriptCB_getlocalizestr(helpstr.promptStr or "")
		end
		fnSetUString(helpstr, string.sub(ScriptCB_tounicode(KeyName .. " "), 1, -3) .. ActionUStr)
	elseif(helpstr.promptUStr) then
		fnSetUString(helpstr, helpstr.promptUStr)
	elseif(helpstr.promptStr) then
		fnSetString(helpstr, helpstr.promptStr, helpstr.promptCase)
	end
	return KeyName
end

local function ConsolePC_ApplyPrompt(Container)
	local helpstr = Container.helpstr
	if((not Container.icon) or (not helpstr) or (not Container.icon.cp) or (not helpstr.cp)) then
		return
	end
	local KeyName = ConsolePC_ShowText(helpstr)
	if(KeyName) then
		IFObj_fnSetVis(Container.icon, nil)
		IFObj_fnSetPos(helpstr, Container.bPromptRight and -PromptTextW or 0, -8)
	else
		local Texture = Container.promptIcon
		if(PromptDevice == "xbox") then
			Texture = "xbox_" .. Texture
		end
		Container.promptTexture = Texture
		IFImage_fnSetTexture(Container.icon, Texture)
		IFObj_fnSetVis(Container.icon, 1)
		IFObj_fnSetPos(helpstr, Container.bPromptRight and (-PromptTextW - 20) or 20, -8)
	end
end

local function ConsolePC_WalkPrompts(t, Seen, iDepth)
	if(Seen[t] or (iDepth > 8)) then
		return
	end
	Seen[t] = 1
	if(t.promptIcon) then
		ConsolePC_ApplyPrompt(t)
		return
	end
	local k, v
	for k, v in t do
		if(type(v) == "table") then
			ConsolePC_WalkPrompts(v, Seen, iDepth + 1)
		end
	end
end

function ConsolePC_UpdatePrompts()
	local Device = ScriptCB_GetInputDevice()
	if(Device == PromptDevice) then
		return
	end
	PromptDevice = Device
	local Seen = {}
	local k, v
	for k, v in _G do
		if((type(v) == "table") and (string.find(k, "^ifs_") or string.find(k, "^Popup_"))) then
			ConsolePC_WalkPrompts(v, Seen, 0)
		end
	end
end

Patches.interface_util = function()
	local fnSetVis = IFObj_fnSetVis
	IFObj_fnSetVis = function(this, v)
		if(this.bUiHide) then
			this.bUiWant = v
			ScriptCB_UiHold(this.cp, v and true or false)
			return
		end
		if(not this.cp) then
			this.uiVis = v and true or false
		end
		fnSetVis(this, v)
	end
	local fnSetTexture = IFImage_fnSetTexture
	IFImage_fnSetTexture = function(this, tex, a)
		if(gUi_bCapable) then
			this.uiTexture = tex
		end
		fnSetTexture(this, tex, a)
	end
	local fnSetFont = IFText_fnSetFont
	IFText_fnSetFont = function(this, fontname)
		if(gUi_bCapable) then
			this.uiFont = fontname
		end
		fnSetFont(this, fontname)
	end
	local fnSetScale = IFText_fnSetScale
	IFText_fnSetScale = function(this, HScale, VScale)
		if(gUi_bCapable) then
			this.uiHScale = HScale or 1
		end
		fnSetScale(this, HScale, VScale)
	end
	local fnSetTextColor = IFFlashyText_fnSetTextColor
	IFFlashyText_fnSetTextColor = function(this, r, g, b)
		fnSetTextColor(this, r, g, b)
		if(this.cp) then
			if(gUi_bCapable and this.flashy and this.flashy ~= 0) then
				this.uiInk = { r, g, b }
			end
		end
	end
	local fnAddIFObjectBase = AddIFObjectBase
	AddIFObjectBase = function(obj)
		local ZPos = obj.ZPos
		if(gUi_bCapable) then
			obj.uiSRX = obj.ScreenRelativeX
			obj.uiSRY = obj.ScreenRelativeY
			obj.uiSafe = obj.UseSafezone
		end
		if(obj.bInertPos) then
			if(gUi_bCapable) then
				obj.uiX = obj.x
				obj.uiY = obj.y
			end
		end
		fnAddIFObjectBase(obj)
		obj.ZPos = ZPos
	end
	AddIFText = function(obj, name)
		if(obj.flashy and (not (obj.flashy == 0))) then
			ScriptCB_AddIFFlashyText(name)
			ScriptCB_IFFlashyText_Setup(obj.startdelay,obj.bg_flipped,obj.bg_width,obj.bg_xflipped,obj.bg_tail)
			if(not obj.nocreatebackground) then
				ScriptCB_IFFlashyText_SetBackground(obj.bgleft,obj.bgmid,obj.bgright)
				if(gUi_bCapable) then
					obj.uiBg = { w = obj.bg_width, ox = obj.bgoffsetx, ex = obj.bgexpandx, ey = obj.bgexpandy }
				end
			end
			obj.nocreatebackground = nil
			obj.bgleft = nil
			obj.bgmid = nil
			obj.bgright = nil
			ScriptCB_IFFlashyText_SetBackgroundSize(obj.bgoffsetx,obj.bgoffsety,obj.bgexpandx,obj.bgexpandy)
			obj.bgoffsetx = nil
			obj.bgoffsety = nil
			obj.bgexpandx = nil
			obj.bgexpandy = nil
			ScriptCB_IFFlashyText_SetBackgroundRightJustify(obj.rightjustifybackground)
			obj.rightjustifybackground = nil
			if(obj.textcolorr) then
				ScriptCB_IFFlashyText_SetTextColor(obj.textcolorr,obj.textcolorg,obj.textcolorb)
				if(gUi_bCapable) then
					obj.uiInk = { obj.textcolorr or 255, obj.textcolorg or 255, obj.textcolorb or 255 }
				end
			end
			obj.textcolorr = nil
			obj.textcolorg = nil
			obj.textcolorb = nil
		else
			ScriptCB_AddIFText(name)
		end

		ScriptCB_IFText_SetFont(obj.font)
		if(gUi_bCapable) then
			obj.uiFont = obj.font
			obj.uiHScale = obj.HScale
			obj.uiHAlign = obj.halign
			obj.uiVAlign = obj.valign
		end
		AddIFObjectBase(obj)
		ScriptCB_IFText_SetJustify(obj.halign,obj.valign)
		ScriptCB_IFText_SetTextBox(obj.textw,obj.texth)

		if(obj.leading) then
			ScriptCB_IFText_SetLeading(obj.leading)
			obj.leading = nil
		end

		if(obj.HScale) then
			ScriptCB_IFText_SetTextScale(obj.HScale,obj.VScale)
			obj.HScale = nil
			obj.VScale = nil
		end

		if(gUi_bCapable and not obj.uiString and not obj.uiUString) then
			obj.uiString = obj.string
			obj.uiUString = obj.ustring
		end

		if(obj.ustring) then
			ScriptCB_IFText_SetUString(obj.ustring)
			obj.ustring = nil
			obj.case = nil
		elseif (obj.string) then
			ScriptCB_IFText_SetString(obj.string, obj.case)
			obj.string = nil
			obj.case = nil
		end

		if(obj.style) then
			ScriptCB_IFText_SetTextStyle(obj.style)
		end

		if(not obj.ColorR) then
			ScriptCB_IFObj_SetColor(255,255,255)
		end

		if(gUi_bCapable) then
			obj.uiTextW = obj.textw
			obj.uiTextH = obj.texth
		end
		obj.string = nil
		obj.ustring = nil
		obj.font = nil
		obj.textw = nil
		obj.texth = nil
		obj.inert_all = nil
		obj.bg_flipped = nil
		obj.bg_xflipped = nil
		obj.bg_width = nil
		obj.bg_tail = nil
		obj.ColorR = nil
		obj.ColorG = nil
		obj.ColorB = nil
		obj.textw = nil
		obj.texth = nil
		obj.valign = nil
		obj.halign = nil
		obj.ZPos = nil
		obj.height = nil

		if(gPlatformStr ~= "PC") then
			obj.x = nil
			obj.y = nil
		end

		ScriptCB_EndIFObj(name)
	end
	AddIFImage = function(obj, name)
		if(obj.type == "image") then
			ScriptCB_AddIFImage(name)
		else
			ScriptCB_AddIFMaskImage(name)
		end
		AddIFObjectBase(obj)
		if(obj.texture) then
			ScriptCB_IFImage_SetTexture(obj.texture)
		end
		ScriptCB_IFImage_SetRect(obj.localpos_l,obj.localpos_t,obj.localpos_r,obj.localpos_b)
		ScriptCB_IFImage_SetTexCoords(obj.uvs_l,obj.uvs_t,obj.uvs_r,obj.uvs_b,obj.uvs_diag)

		if(gUi_bCapable) then
			obj.uiX = obj.x
			obj.uiY = obj.y
			obj.uiL = obj.localpos_l
			obj.uiT = obj.localpos_t
			obj.uiR = obj.localpos_r
			obj.uiB = obj.localpos_b
			obj.uiTexture = obj.uiTexture or obj.texture
		end
		obj.uvs_l = nil
		obj.uvs_t = nil
		obj.uvs_r = nil
		obj.uvs_b = nil
		obj.inertUVs = nil
		obj.texture = nil
		obj.inert_all = nil
		obj.x = nil
		obj.y = nil
		obj.localpos_l = nil
		obj.localpos_t = nil
		obj.localpos_r = nil
		obj.localpos_b = nil

		if(obj.type == "maskimage") then
			if(obj.masktexture) then
				ScriptCB_IFMaskImage_SetMaskTexture(obj.masktexture)
			end
		end

		ScriptCB_EndIFObj(name)
	end
	DoPostDelete = function(c)
		local NewC = {}
		local k, v
		for k, v in c do
			if(type(v) ~= "table") then
				NewC[k] = v
			elseif(not v.inert) then
				if(v.type ~= "image") then
					v.x = nil
					v.y = nil
				end
				NewC[k] = DoPostDelete(v)
			end
		end
		return NewC
	end
	local fnPs2SetString = IFText_fnSetString
	local fnPs2SetUString = IFText_fnSetUString
	fnSetString = function(this, str, case)
		if(gUi_bCapable) then
			this.uiString = str
			this.uiUString = nil
		end
		fnPs2SetString(this, str, case)
	end
	fnSetUString = function(this, str)
		if(gUi_bCapable) then
			this.uiString = nil
			this.uiUString = str
		end
		fnPs2SetUString(this, str)
	end
	IFText_fnSetString = function(this, str, case)
		if(this.bPrompt) then
			this.promptStr = str
			this.promptCase = case
			this.promptUStr = nil
			if(ConsolePC_ShowText(this)) then
				return
			end
		end
		fnSetString(this, str, case)
	end
	IFText_fnSetUString = function(this, str)
		if(this.bPrompt) then
			this.promptUStr = str
			if(ConsolePC_ShowText(this)) then
				return
			end
		end
		fnSetUString(this, str)
	end
	fnDoFile("console_ui")
	local fnAddIFScreen = AddIFScreen
	AddIFScreen = function(t, name, ...)
		fnAddIFScreen(t, name, unpack(arg))
		local d = ConsoleUi_Screens[name]
		if(d) then
			t.OnUiEvent = gUi_fnOnEvent
			ConsoleUi_fnAttach(t, name, d)
		end
	end
end

Patches.ifelem_helptext = function()
	local fnNewHelptext = NewHelptext
	NewHelptext = function(Template)
		local ret = fnNewHelptext(Template)
		ret.promptIcon = Template.buttonicon
		ret.bPromptRight = Template.bRightJustify
		ret.helpstr.bPrompt = 1
		ret.helpstr.promptTag = PromptTags[Template.buttonicon]
		ret.helpstr.promptStr = Template.string
		return ret
	end
end

Patches.ifelem_popup = function()
	local fnActivate = gPopup_fnActivate
	gPopup_fnActivate = function(this, v)
		if(not v) then
			ConsoleUi_fnPopupMirror(this, nil)
		end
		fnActivate(this, v)
		if(v) then
			ConsoleUi_fnPopupAttach(this)
		else
			ConsoleUi_fnPopupSync()
		end
	end
	local fnNewPopup = NewPopup
	NewPopup = function(Template)
		local temp = fnNewPopup(Template)
		if(temp.Update) then
			temp.uiUpdate = temp.Update
			temp.Update = ConsoleUi_fnPopupUpdate
		end
		return temp
	end
end

Patches.popups_common = function()
	local fnSetTitle = gPopup_fnSetTitle_Internal
	gPopup_fnSetTitle_Internal = function(this, MsgStr, MsgUStr)
		fnSetTitle(this, MsgStr, MsgUStr)
		if(this.bUiMirror) then
			ConsoleUi_fnPopupSync()
		end
	end
end

Patches.popup_loadsave2 = function()
	local fnActivate = gPopup_LoadSave2_fnActivate
	gPopup_LoadSave2_fnActivate = function(this, vis)
		fnActivate(this, vis)
		ConsoleUi_fnPopupSync()
	end
	Popup_LoadSave2.fnActivate = gPopup_LoadSave2_fnActivate
end

Patches.error_popup = function()
	local fnActivate = gPopup_Error_fnActivate
	gPopup_Error_fnActivate = function(this, vis)
		fnActivate(this, vis)
		if(vis) then
			ConsoleUi_fnPopupAttach(this)
		end
	end
end

local function ConsolePC_WrapUpdate(Screen)
	local fnUpdate = Screen.Update
	Screen.Update = function(this, fDt)
		fnUpdate(this, fDt)
		ConsolePC_UpdatePrompts()
	end
	Screen.HandleMouse = Screen.HandleMouse or gIFShellScreenTemplate_fnHandleMouse
	return Screen
end

Patches.ifelem_shellscreen = function()
	local fnNew = NewIFShellScreen
	local fnNew2 = NewIFShellScreen2
	NewIFShellScreen = function(Template)
		return ConsolePC_WrapUpdate(fnNew(Template))
	end
	NewIFShellScreen2 = function(Template)
		return ConsolePC_WrapUpdate(fnNew2(Template))
	end
	local fnDefaultInputAccept = gShellScreen_fnDefaultInputAccept
	gShellScreen_fnDefaultInputAccept = function(this, bSkipListBox)
		if(gMouseListBox and (gMouseListBox.Layout.SelectedIdx == gMouseListBox.Layout.CursorIdx)) then
			bSkipListBox = 1
		end
		return fnDefaultInputAccept(this, bSkipListBox)
	end
	fnDoFile("ifutil_mouse")
end

Patches.ifelem_listmanager = function()
	local fnInitList = ListManager_fnInitList
	ListManager_fnInitList = function(Dest, Layout)
		fnInitList(Dest, Layout)
		local i
		for i = 1, Layout.showcount do
			Dest[i].bHotspot = 1
			Dest[i].fHotspotX = 0
			Dest[i].fHotspotW = Layout.width or 100
			Dest[i].fHotspotY = -0.5 * Layout.yHeight
			Dest[i].fHotspotH = Layout.yHeight
		end
	end
end

Patches.ifelem_hslider = function()
	local fnNewHSlider = NewHSlider
	NewHSlider = function(Template)
		local temp = fnNewHSlider(Template)
		temp.sliderbg.bHotspot = 1
		temp.sliderbg.fHotspotX = temp.width * -0.5
		temp.sliderbg.fHotspotW = temp.width + (temp.width * temp.thumbwidth)
		temp.sliderbg.fHotspotY = temp.height * -0.5
		temp.sliderbg.fHotspotH = temp.height
		return temp
	end
end

local VKeyboardNav = {
	[-200] = "Input_GeneralUp",
	[-208] = "Input_GeneralDown",
	[-203] = "Input_GeneralLeft",
	[-205] = "Input_GeneralRight",
}

Patches.ifs_vkeyboard = function()
	local fnKeyDown = ifs_vkeyboard.Input_KeyDown
	ifs_vkeyboard.Input_KeyDown = function(this, iKey)
		local NavFn = VKeyboardNav[iKey]
		if(NavFn) then
			this[NavFn](this)
			return
		end
		if(iKey == 13) then
			iKey = 10
		end
		fnKeyDown(this, iKey)
	end
	local fnUpdate = ifs_vkeyboard.Update
	ifs_vkeyboard.Update = function(this, fDt)
		fnUpdate(this, fDt)
		if(ScriptCB_IsPopupOpen()) then
			gbWantKeyText = nil
		else
			gbWantKeyText = 1
		end
	end
	local fnExit = ifs_vkeyboard.Exit
	ifs_vkeyboard.Exit = function(this, bFwd)
		gbWantKeyText = nil
		fnExit(this, bFwd)
	end
end

Patches.ifs_mpgs_login = function()
	local function ConsolePC_LeaveLogin()
		ifs_mpgs_login.bFromOptions = nil
		ScriptCB_PopScreen()
	end
	local fnPushScreen = ifs_movietrans_PushScreen
	ifs_movietrans_PushScreen = function(nextScreen)
		if(ifs_mpgs_login.bFromOptions and (nextScreen == ifs_mp_main)) then
			ConsolePC_LeaveLogin()
			return
		end
		fnPushScreen(nextScreen)
	end
	local fnSetIFScreen = ScriptCB_SetIFScreen
	ScriptCB_SetIFScreen = function(name)
		if(ifs_mpgs_login.bFromOptions and (name == "ifs_mp_main")) then
			ConsolePC_LeaveLogin()
			return
		end
		fnSetIFScreen(name)
	end
	local fnExit = ifs_mpgs_login.Exit
	ifs_mpgs_login.Exit = function(this, bFwd)
		fnExit(this, bFwd)
		if(not bFwd) then
			this.bFromOptions = nil
		end
	end
end

local function ConsolePC_AddModelHotspots(Models)
	local i, Model
	for i, Model in ipairs(Models) do
		ScriptCB_IFObj_CreateHotSpot(Model.cp)
	end
end

local function ConsolePC_ModelAt(Container, Models, iCount, x, y)
	if(Container and (not IFObj_fnGetVis(Container))) then
		return nil
	end
	local Best = nil
	local BestZ = nil
	local i
	for i = 1, iCount do
		local Model = Models[i]
		if(Model and Model.cp and IFObj_fnGetVis(Model) and IFObj_fnIsMouseOver(Model, x, y)) then
			local _, _, z = ScriptCB_IFModel_GetTranslation(Model.cp)
			if((not BestZ) or (z > BestZ)) then
				Best = i
				BestZ = z
			end
		end
	end
	return Best
end

local function ConsolePC_CardMouse(Screen, fnAt, fnCur, fnPick)
	Screen.HandleMouse = function(this, x, y)
		gIFShellScreenTemplate_fnHandleMouse(this, x, y)
		this.iMouse_x = x
		this.iMouse_y = y
		local Index = fnAt(this, x, y)
		if(Index and (Index ~= fnCur(this))) then
			fnPick(this, Index)
		end
	end
	local fnAccept = Screen.Input_Accept
	Screen.Input_Accept = function(this, joystick)
		if(this.iMouse_x) then
			local Index = fnAt(this, this.iMouse_x, this.iMouse_y)
			if(Index and (Index ~= fnCur(this))) then
				fnPick(this, Index)
				return
			end
		end
		return fnAccept(this, joystick)
	end
end

Patches.ifs_freeform_purchase_tech = function()
	local fnBuild = ifs_purchase_tech_build_screen
	ifs_purchase_tech_build_screen = function()
		local this = ifs_freeform_purchase_tech
		local bBuilt = this.purchaseItems
		fnBuild()
		if(bBuilt) then
			return
		end
		local Models = {}
		local i
		for i = 1, table.getn(this.purchaseItems) do
			table.insert(Models, this.purchaseItems[i].card)
		end
		for i = 1, table.getn(this.useItems) do
			table.insert(Models, this.useItems[i].card)
		end
		ConsolePC_AddModelHotspots(Models)
	end
	ConsolePC_CardMouse(ifs_freeform_purchase_tech,
		function(this, x, y)
			local Models = {}
			local i
			if(this.focus == ifs_purchase_tech_focus_cards) then
				local iCount = table.getn(ifs_purchase_tech_table)
				for i = 1, iCount do
					Models[i] = this.purchaseItems[i] and this.purchaseItems[i].card
				end
				return ConsolePC_ModelAt(this.purchaseItems, Models, iCount, x, y)
			end
			local iCount = table.getn(this.useItems)
			for i = 1, iCount do
				Models[i] = this.useItems[i].card
			end
			return ConsolePC_ModelAt(this.useItems, Models, iCount, x, y)
		end,
		function(this)
			if(this.focus == ifs_purchase_tech_focus_cards) then
				return this.selected
			end
			return this.useItems.cursor.position
		end,
		function(this, Index)
			ifelm_shellscreen_fnPlaySound(this.selectSound)
			if(this.focus == ifs_purchase_tech_focus_cards) then
				this:SetSelected(Index)
			else
				this:SetCursor(Index)
			end
		end)
end

Patches.ifs_freeform_purchase_unit = function()
	local fnBuild = ifs_purchase_unit_build_screen
	ifs_purchase_unit_build_screen = function()
		local this = ifs_freeform_purchase_unit
		local bBuilt = this.purchaseItems
		fnBuild()
		if(bBuilt) then
			return
		end
		local Models = {}
		local i
		for i = 1, table.getn(this.purchaseItems) do
			table.insert(Models, this.purchaseItems[i].body)
		end
		ConsolePC_AddModelHotspots(Models)
	end
	ConsolePC_CardMouse(ifs_freeform_purchase_unit,
		function(this, x, y)
			local Models = {}
			local iCount = table.getn(this.purchaseItems)
			local i
			for i = 1, iCount do
				local Item = this.purchaseItems[i]
				if(ifs_purchase_unit_table[Item.itemtype] and IFObj_fnGetVis(Item)) then
					Models[i] = Item.body
				end
			end
			return ConsolePC_ModelAt(this.purchaseItems, Models, iCount, x, y)
		end,
		function(this)
			return this.selected
		end,
		function(this, Index)
			ifelm_shellscreen_fnPlaySound(this.selectSound)
			this:SetSelected(Index)
		end)
end

local function ConsolePC_BattleCardMouse(Screen, bWeighted)
	ConsolePC_AddModelHotspots(Screen.useItems)
	ConsolePC_CardMouse(Screen,
		function(this, x, y)
			if(this.displayTimer or (not this.selected) or (not this.useActive)) then
				return nil
			end
			local Models = {}
			local iCount = table.getn(this.useActive)
			local i
			for i = 1, iCount do
				if((not bWeighted) or (this.useActive[i].weight > 0)) then
					Models[i] = this.useActive[i]
				end
			end
			return ConsolePC_ModelAt(nil, Models, iCount, x, y)
		end,
		function(this)
			return this.selected
		end,
		function(this, Index)
			ifelm_shellscreen_fnPlaySound(this.selectSound)
			IFObj_fnSetAlpha(this.useActive[this.selected], 0.5)
			this.selected = Index
			IFObj_fnSetAlpha(this.useActive[this.selected], 1.0)
			this:UpdateAction()
		end)
end

Patches.ifs_freeform_battle_card = function()
	ConsolePC_BattleCardMouse(ifs_freeform_battle_card, true)
end

Patches.ifs_campaign_battle_card = function()
	ConsolePC_BattleCardMouse(ifs_campaign_battle_card, false)
end

local OptRows = {
	{ tag = "mods", string = "MODS", screen = "ifs_opt_mods", },
	{ tag = "modsettings", string = "MOD SETTINGS", screen = "ifs_opt_modsettings", },
	{ tag = "galaxylogin", string = "ifs.mp.connection.gamespy", screen = "ifs_mpgs_login", },
}

local function ConsolePC_OptRow(Tag)
	local i
	for i = 1, table.getn(OptRows) do
		if(OptRows[i].tag == Tag) then
			return OptRows[i]
		end
	end
	return nil
end

local function ConsolePC_HasModSettings()
	local regs = Settings.Registries()
	local i, j
	for i = 1, table.getn(regs) do
		local list = Settings.List(regs[i].name) or {}
		for j = 1, table.getn(list) do
			if(list[j].owner ~= "Core" and list[j].visible) then
				return true
			end
		end
	end
	return false
end

PrePatches.ifs_opt_top = function()
	local fnAdd = AddVerticalButtons
	AddVerticalButtons = function(dest, layout)
		if(layout == ifs_opt_top_vbutton_layout) then
			AddVerticalButtons = fnAdd
			local List = layout.buttonlist
			local iAt = table.getn(List) + 1
			local i
			for i = 1, table.getn(List) do
				if(List[i].tag == "pccontrols") then
					iAt = i + 1
				end
			end
			for i = 1, table.getn(OptRows) do
				table.insert(List, iAt + i - 1, { tag = OptRows[i].tag, string = OptRows[i].string, })
			end
		end
		return fnAdd(dest, layout)
	end
end

Patches.ifs_opt_top = function()
	local fnEnter = ifs_opt_top.Enter
	ifs_opt_top.Enter = function(this, bFwd)
		fnEnter(this, bFwd)
		if(bFwd) then
			this.buttons.pcvideo.hidden = nil
			this.buttons.pccontrols.hidden = nil
			this.buttons.modsettings.hidden = not ConsolePC_HasModSettings()
			this.CurButton = ShowHideVerticalButtons(this.buttons, ifs_opt_top_vbutton_layout)
			SetCurButton(this.CurButton)
		end
	end
	local fnAccept = ifs_opt_top.Input_Accept
	ifs_opt_top.Input_Accept = function(this)
		local Row = ConsolePC_OptRow(this.CurButton)
		if(not Row) then
			return fnAccept(this)
		end
		if(gShellScreen_fnDefaultInputAccept(this)) then
			return
		end
		ifelm_shellscreen_fnPlaySound(this.acceptSound)
		if(Row.tag == "galaxylogin") then
			ifs_mpgs_login.bFromOptions = 1
		end
		ifs_movietrans_PushScreen(_G[Row.screen])
	end
end

Patches.ifs_opt_controller_vehunit = function()
	ScriptCB_DoFile("ifs_opt_modsettings")
	ScriptCB_DoFile("ifs_opt_mods")
	ScriptCB_DoFile("ifs_opt_pcvideo")
	ScriptCB_DoFile("ifs_opt_pccontrols")
end
