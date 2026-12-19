--
-- Copyright (c) 2005 Pandemic Studios, LLC. All rights reserved.
--

-- Template for a popup: a window which is overlayed over part of the
-- screen, but isn't attached to that screen (and could be shared
-- between multiple screens if desired).
--
-- This will set handlers for the buttons (if not specified in the
-- passed-in template) to handle up/down/left/right by navigating
-- local buttons.

-- Requires: ifelem_buttonwindow to be present.

-- Handles the turning on/off of a popup.
function gPopup_fnActivate(this,v)
	if(v) then
		gCurPopup = this
		if(not this.Open) then
			if(this.Enter) then
				this.Enter(this)
			end
			this.Open = 1

			if(gCurHiliteButton) then
				if(gCurHiliteButton.tag) then
					this.LastButtonTag = gCurHiliteButton.tag
				else
					this.LastButton = gCurHiliteButton -- makes mouse REALLY unhappy
					print("!! Old button had no tag. Mouse code will be VERY unhappy!")
				end
			end
			gCurHiliteButton = nil

			IFObj_fnSetVis(this,1)
			ScriptCB_OpenPopup(this.name)
		end
		gPopup_fnUiAttach(this)
	else
		gCurPopup = nil
		gPopup_fnUiMirror(this, nil)
		if(this.Open) then
			this.Open = nil
			IFObj_fnSetVis(this,nil)
			-- Restore hot button from entry
			if (this.LastButtonTag) then
--				print("SetCurButton(",this.LastButtonTag)
				SetCurButton(this.LastButtonTag)
			elseif (this.LastButton) then
				SetCurButtonTable(this.LastButton)
			end
			this.LastButton = nil
			this.LastButtonTag = nil
			ScriptCB_ClosePopup()
		end
		gPopup_fnUiSync()
	end
end

function gPopup_fnUiShown()
	if(ScriptCB_IsErrorBoxOpen()) then
		return Popup_Error
	end
	return gCurPopup
end

function gPopup_fnUiPick(tag)
	local popup = gPopup_fnUiShown()
	local btn = type(tag) == "string" and gUiPopup.byTag[tag]
	if(not (popup and popup.bUiMirror and btn and popup.buttons and popup.buttons[tag] == btn)) then
		return nil
	end
	gUi_fnButton(btn)
	return popup.CurButton == tag and popup
end

function gPopup_fnUiPress(this, id, tag)
	local popup = gPopup_fnUiPick(tag)
	if(popup) then
		popup:Input_Accept()
	end
end

function gPopup_fnUiHover(this, id)
	local popup = gPopup_fnUiShown()
	local before = popup and popup.CurButton
	local _, _, tag = string.find(id or "", "^pp_(.+)$")
	if(gPopup_fnUiPick(tag) and before ~= tag) then
		ScriptCB_SndPlaySound("shell_select_change")
	end
end

gUiPopup = {
	OnUiEvent = gUi_fnOnEvent,
	uiCalls = { pb = gPopup_fnUiPress },
	uiFocusIds = {},
	byTag = {},
	tags = {},
}

function gPopup_fnUiParts(popup, bHide)
	local parts = { popup.skin, popup.title, popup.buttons, popup.BusyTimeStr, popup.txt_for }
	local i
	for i = 1, 5 do
		gUi_fnHold(parts[i], bHide)
	end
end

function gPopup_fnUiMirror(popup, bOn)
	if(bOn) then
		if(not popup.bUiMirror) then
			popup.bUiMirror = 1
			popup.uiHandleMouse = popup.HandleMouse
			popup.HandleMouse = gPopup_fnUiMouse
		end
	elseif(popup.bUiMirror) then
		popup.bUiMirror = nil
		popup.HandleMouse = popup.uiHandleMouse
		popup.uiHandleMouse = nil
	end
	gPopup_fnUiParts(popup, bOn)
end

function gPopup_fnUiAttach(popup)
	local bUi = gUi_bCapable and gCurScreenTable and gCurScreenTable.bUi and not gUiPopup.bFailed
	if(bUi and not gUiPopup.handle) then
		gUiPopup.handle = ScriptCB_UiOpen("popup.rml", "gUiPopup")
		gUiPopup.bFailed = not gUiPopup.handle
		if(gUiPopup.handle) then
			ScriptCB_UiOwnInput(gUiPopup.handle, true)
		end
	end
	bUi = bUi and gUiPopup.handle
	gUiPopup.uiHover = nil
	gPopup_fnUiMirror(popup, bUi)
	gPopup_fnUiSync()
end

function gPopup_fnUiMouse(popup, x, y)
end

function gPopup_fnUiTag(tag)
	local text = gUiPopup.tags[tag]
	if(not text) then
		text = ScriptCB_tounicode(tag)
		gUiPopup.tags[tag] = text
	end
	return text
end

function gPopup_fnUiByX(a, c)
	return (a.x or 0) < (c.x or 0)
end

function gPopup_fnUiByY(a, c)
	return (a.y or 0) < (c.y or 0)
end

function gPopup_fnUiButtons(popup)
	gUiPopup.list = gUiPopup.list or {}
	gUiPopup.shown = gUiPopup.shown or {}
	local list = gUiPopup.list
	local buttons = popup.buttons
	local shown = gUiPopup.shown
	local byTag = gUiPopup.byTag
	local bRow = popup.bUiRow
	local k, b
	local ns = 0
	for k in pairs(byTag) do
		byTag[k] = nil
	end
	if(buttons and buttons.bUiWant) then
		for k, b in pairs(buttons) do
			if(type(b) == "table" and b.type == "button" and b.tag and
					(bRow or (not b.hidden and gUi_fnWant(b)))) then
				ns = ns + 1
				shown[ns] = b
				byTag[b.tag] = b
			end
		end
	end
	k = ns + 1
	while(shown[k]) do
		shown[k] = nil
		k = k + 1
	end
	table.setn(shown, ns)
	if(bRow) then
		table.sort(shown, gPopup_fnUiByX)
	else
		table.sort(shown, gPopup_fnUiByY)
	end
	local n = table.getn(shown)
	local i
	for i = 1, n do
		local s = shown[i]
		local gap = 0
		if(not bRow and i > 1) then
			local p = shown[i - 1]
			local m = (s.y or 0) - (p.y or 0) - (p.btnh or 0)
			if(m > gButtonGutter) then
				gap = m
			end
		end
		local art = 2
		if(not bRow and n > 1 and i == 1) then
			art = 1
		elseif(not bRow and n > 1 and i == n) then
			art = 3
		end
		local rec = list[i] or {}
		rec.on = true
		rec.show = (not bRow or gUi_fnWant(s)) and true or false
		rec.tag = gPopup_fnUiTag(s.tag)
		rec.text = gUi_fnWrapText(s.label)
		rec.art = art
		rec.gap = gap
		rec.ink = bRow and gUi_fnInk(s.label) or gUi_fnUStr("#FFFFFF")
		list[i] = rec
		if(not gUiPopup.uiFocusIds["pp_" .. s.tag]) then
			gUiPopup.uiFocusIds["pp_" .. s.tag] = gPopup_fnUiHover
		end
	end
	gUiPopup.nButtons = math.max(gUiPopup.nButtons or 0, n)
	for i = n + 1, gUiPopup.nButtons do
		local rec = list[i] or {}
		rec.on = false
		rec.show = false
		rec.tag = gPopup_fnUiTag("")
		rec.text = gUi_fnText("")
		rec.art = 2
		rec.gap = 0
		rec.ink = gUi_fnUStr("#FFFFFF")
		list[i] = rec
	end
	return list, shown[1], shown[2]
end

function gPopup_fnUiSegs(popup)
	local src = gUi_fnWrapText(popup.title)
	if(gUiPopup.richSrc ~= src or gUiPopup.richTitle ~= popup.title) then
		gUiPopup.richSrc = src
		gUiPopup.richTitle = popup.title
		gUiPopup.richSegs = gUi_fnRich(popup.title, src)
	end
	local segs = gUiPopup.richSegs
	local n = table.getn(segs)
	gUiPopup.nSegs = math.max(gUiPopup.nSegs or 0, n)
	gUiPopup.segList = gUiPopup.segList or {}
	local list = gUiPopup.segList
	local i
	gUiPopup.emptySeg = gUiPopup.emptySeg or gUi_fnRichSeg("")
	for i = 1, gUiPopup.nSegs do
		list[i] = segs[i] or gUiPopup.emptySeg
	end
	return list
end

function gPopup_fnUiTemplate(h, popup, first, second)
	local title = popup.title or {}
	ScriptCB_UiSet(h, "mission", not ScriptCB_GetShellActive())
	ScriptCB_UiSet(h, "ry", popup.ScreenRelativeY or 0.5)
	ScriptCB_UiSet(h, "sz", popup.UseSafezone == 0 and 1 or gUi_fTu / gUi_fHu)
	ScriptCB_UiSet(h, "wrap", popup.uiWrapW and true or false)
	ScriptCB_UiSet(h, "w", popup.width or 0)
	ScriptCB_UiSet(h, "h", popup.height or 0)
	ScriptCB_UiSet(h, "ty", title.y or popup.uiTitleY or 0)
	ScriptCB_UiSet(h, "y2", title.y2 or 0)
	ScriptCB_UiSet(h, "bhh", popup.ButtonHeightHint or 50)
	ScriptCB_UiSet(h, "thh", popup.TitleHeightHint or 14)
	ScriptCB_UiSet(h, "by", popup.uiButtonsY or 0)
	ScriptCB_UiSet(h, "b1", first and first.y or 0)
	ScriptCB_UiSet(h, "bh1", first and first.btnh or 0)
	ScriptCB_UiSet(h, "rw", first and first.btnw or 0)
	ScriptCB_UiSet(h, "rp", (first and second) and (second.x or 0) - (first.x or 0) or 0)
	ScriptCB_UiSet(h, "ly", popup.uiLineY or 0)
	ScriptCB_UiSet(h, "row", popup.bUiRow and true or false)
	ScriptCB_UiSet(h, "error", popup.bUiOpaque and true or false)
	ScriptCB_UiSet(h, "medium", popup.uiFont == "gamefont_medium")
end

function gPopup_fnUiSync()
	local h = gUiPopup.handle
	if(not h) then
		return
	end
	if(not (gCurScreenTable and gCurScreenTable.bUi)) then
		if(gCurPopup and gCurPopup.bUiMirror) then
			gPopup_fnUiMirror(gCurPopup, nil)
		end
		if(Popup_Error and Popup_Error.bUiMirror) then
			gPopup_fnUiMirror(Popup_Error, nil)
		end
	end
	local popup = gPopup_fnUiShown()
	local bShow = popup and popup.bUiMirror and popup.cp and ScriptCB_IFObj_GetVis(popup.cp) and
		(ScriptCB_IFObj_GetAlpha(popup.cp) or 1) > 0
	if(bShow) then
		local list, first, second = gPopup_fnUiButtons(popup)
		local line = popup.BusyTimeStr
		gUiPopup.xtext = gUiPopup.xtext or {}
		local xtext = gUiPopup.xtext
		xtext[1] = nil
		local xt = popup.txt_for
		if(type(xt) == "table" and xt.cp and gUi_fnWant(xt)) then
			local _, xy = ScriptCB_IFObj_GetPos(xt.cp)
			gUiPopup.xrec = gUiPopup.xrec or {}
			local x = gUiPopup.xrec
			x.text = gUi_fnWrapText(xt)
			x.y = xy or 0
			xtext[1] = x
		end
		if(not (ScriptCB_UiSetList(h, "buttons", list) and ScriptCB_UiSetList(h, "segs", gPopup_fnUiSegs(popup)) and
				ScriptCB_UiSetList(h, "xtext", xtext))) then
			ScriptCB_UiClose(h)
			gUiPopup.bFailed = 1
			gUiPopup.handle = nil
			gUiPopup.bShown = nil
			gPopup_fnUiMirror(popup, nil)
			return
		end
		if(gUiPopup.tplPopup ~= popup or gUiPopup.tplWrap ~= popup.uiWrapW or gUiPopup.tplFirst ~= first or
				not gUiPopup.bShown) then
			gUiPopup.tplPopup = popup
			gUiPopup.tplWrap = popup.uiWrapW
			gUiPopup.tplFirst = first
			gPopup_fnUiTemplate(h, popup, first, second)
		end
		ScriptCB_UiSet(h, "line_show", (line and line.bUiWant) and true or false)
		ScriptCB_UiSet(h, "line", gUi_fnObjText(line))
		local focus = popup.CurButton and gUiPopup.byTag[popup.CurButton] and ("pp_" .. popup.CurButton) or ""
		if(gUiPopup.focused ~= focus or not gUiPopup.bShown) then
			gUiPopup.focused = focus
			ScriptCB_UiFocus(h, focus)
		end
	end
	bShow = bShow and true or false
	if(gUiPopup.bShown ~= bShow) then
		gUiPopup.bShown = bShow
		ScriptCB_UiShow(h, bShow)
		if(bShow) then
			ScriptCB_UiFocus(h, gUiPopup.focused or "")
		end
	end
end

function gPopup_fnUiUpdate(this, fDt)
	this.uiUpdate(this, fDt)
	if(this.bUiMirror) then
		gPopup_fnUiSync()
	end
end

-- Default for Reactivate function
function gPopup_fnReactivate(this)
	if(this.buttons and this.CurButton) then
		gCurHiliteButton = this.buttons[this.CurButton]
		if(gCurHiliteButton) then
			IFButton_fnSelect(gCurHiliteButton,1) -- make sure texture changesb
			IFButton_fnHilight(gCurHiliteButton,1,0)  -- hilight it, dt = 0
		end
	end
end

-- Returns whether a popup is active or not
function gPopup_fnIsActive(this)
	return this.Open
end

-- Default 'back' handler: just close it. 
function gPopup_fnInput_Back(this)
	assert(this.Open)
	this:fnActivate(nil) -- don't go away mad, just go away
end

function PopupHandleMouse(this, fMouseX, fMouseY)
	gHandleMouse(this,fMouseX,fMouseY)
end

function NewPopup(Template)
	-- Do this ahead of NewButtonWindow
	Template.fnActivate = Template.fnActivate or gPopup_fnActivate
	Template.Reactivate = Template.Reactivate or gPopup_fnReactivate
	Template.bg_texture = "border_popup"
	Template.uiFont = Template.title and Template.title.font
	Template.uiTitleY = Template.title and Template.title.y
	Template.uiButtonsY = Template.buttons and Template.buttons.y
	Template.uiLineY = Template.BusyTimeStr and Template.BusyTimeStr.y
	local temp = NewButtonWindow(Template)

	-- Set functions, if not set already
	temp.fnIsActive = gPopup_fnIsActive
	-- Provide another access point for the default (flat namespaces here in Lua)
	temp.fnDefaultActivate = gPopup_fnActivate
	if(gIFShellScreenTemplate_fnUpdate) then
		temp.Update = Template.Update or gIFShellScreenTemplate_fnUpdate
	end
	if(temp.Update) then
		temp.uiUpdate = temp.Update
		temp.Update = gPopup_fnUiUpdate
	end
	temp.Input_GeneralUp    = Template.Input_GeneralUp or gDefault_Input_GeneralUp
	temp.Input_GeneralRight = Template.Input_GeneralRight or gDefault_Input_GeneralRight
	temp.Input_GeneralDown  = Template.Input_GeneralDown or gDefault_Input_GeneralDown
	temp.Input_GeneralLeft  = Template.Input_GeneralLeft or gDefault_Input_GeneralLeft
	temp.Input_Back = temp.Input_Back or gPopup_fnInput_Back
	temp.HandleMouse = Template.HandleMouse or PopupHandleMouse
	
	return temp
end