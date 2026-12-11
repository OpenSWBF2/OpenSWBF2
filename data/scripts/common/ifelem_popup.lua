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

gUiPopup = {
	OnUiEvent = function(this, event, id, fx, fy)
		gUi_fnOnEvent(this, event, id, fx, fy)
	end,
	tags = {},
}

function gPopup_fnUiParts(popup, bHide)
	local parts = { popup.skin, popup.title, popup.buttons, popup.BusyTimeStr }
	local i
	for i = 1, 4 do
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
	end
	bUi = bUi and gUiPopup.handle
	gUiPopup.uiHover = nil
	gPopup_fnUiMirror(popup, bUi)
	gPopup_fnUiSync()
end

function gPopup_fnUiMap(ui, popup)
	local _, _, tag = string.find(ui.uiHover or "", "^pp_(.+)$")
	if(tag and popup.buttons) then
		gUi_fnButton(popup.buttons[tag])
		return
	end
	local screen = popup.this_screen
	if(screen and screen == gCurScreenTable and screen.bUi and screen.uiMap and
			not string.find(screen.uiHover or "", "^tb_")) then
		screen.uiMap(screen, screen)
	end
end

function gPopup_fnUiMouse(popup, x, y)
	gUi_fnMouse(popup, x, y, popup.uiHandleMouse or PopupHandleMouse, gPopup_fnUiMap, gUiPopup)
end

function gPopup_fnUiTag(tag)
	local text = gUiPopup.tags[tag]
	if(not text) then
		text = ScriptCB_tounicode(tag)
		gUiPopup.tags[tag] = text
	end
	return text
end

function gPopup_fnUiButtons(popup)
	local list = {}
	local buttons = popup.buttons
	local shown = {}
	local k, b
	if(buttons and buttons.bUiWant) then
		for k, b in pairs(buttons) do
			if(type(b) == "table" and b.type == "button" and b.tag and not b.hidden) then
				table.insert(shown, b)
			end
		end
	end
	table.sort(shown, function(a, c) return (a.y or 0) < (c.y or 0) end)
	local n = table.getn(shown)
	local i
	for i = 1, n do
		local art = 2
		if(n > 1 and i == 1) then
			art = 1
		elseif(n > 1 and i == n) then
			art = 3
		end
		list[i] = {
			show = true,
			tag = gPopup_fnUiTag(shown[i].tag),
			text = gUi_fnObjText(shown[i].label),
			art = art,
			focus = popup.CurButton == shown[i].tag,
		}
	end
	gUiPopup.nButtons = math.max(gUiPopup.nButtons or 0, n)
	for i = n + 1, gUiPopup.nButtons do
		list[i] = { show = false, tag = gPopup_fnUiTag(""), text = gUi_fnText(""), art = 2, focus = false }
	end
	return list, shown[1]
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
	local popup = gCurPopup
	if(ScriptCB_IsErrorBoxOpen()) then
		popup = Popup_Error
	end
	local bShow = popup and popup.bUiMirror and popup.cp and ScriptCB_IFObj_GetVis(popup.cp) and
		(ScriptCB_IFObj_GetAlpha(popup.cp) or 1) > 0
	if(bShow) then
		local title = popup.title or {}
		local list, first = gPopup_fnUiButtons(popup)
		local y1 = first and first.y or 0
		local line = popup.BusyTimeStr
		local w = popup.width or 0
		local hh = (popup.height or 0) * 0.5
		if(not ScriptCB_UiSetList(h, "buttons", list)) then
			ScriptCB_UiClose(h)
			gUiPopup.bFailed = 1
			gUiPopup.handle = nil
			gUiPopup.bShown = nil
			gPopup_fnUiMirror(popup, nil)
			return
		end
		if(popup.uiWrapW) then
			ScriptCB_UiSet(h, "top", 300 + (title.y2 or 0) - 16)
			ScriptCB_UiSet(h, "pt", 16)
			ScriptCB_UiSet(h, "minw", 0)
			ScriptCB_UiSet(h, "minh", 0)
			ScriptCB_UiSet(h, "foot", 16 + (popup.ButtonHeightHint or 50))
			ScriptCB_UiSet(h, "ftop", 0)
			ScriptCB_UiSet(h, "bgap", (popup.TitleHeightHint or 14) + gUi_fnSnapY(y1 - (first and first.btnh or 0) * 0.5))
		else
			ScriptCB_UiSet(h, "top", 300 - hh)
			ScriptCB_UiSet(h, "pt", (popup.uiTitleY or 0) + hh)
			ScriptCB_UiSet(h, "minw", w)
			ScriptCB_UiSet(h, "minh", hh * 2)
			ScriptCB_UiSet(h, "foot", 0)
			local by = gUi_fnSnapY(gUi_fnSnapY(300 + (popup.uiButtonsY or 0)) + y1)
			ScriptCB_UiSet(h, "ftop", gUi_fnSnapY(by - (first and first.btnh or 0) * 0.5) - 300 + hh)
			ScriptCB_UiSet(h, "bgap", 0)
		end
		ScriptCB_UiSet(h, "fixed", not popup.uiWrapW)
		ScriptCB_UiSet(h, "error", popup.bUiOpaque and true or false)
		ScriptCB_UiSet(h, "medium", popup.uiFont == "gamefont_medium")
		ScriptCB_UiSet(h, "text", gUi_fnWrapText(popup.title))
		ScriptCB_UiSet(h, "line_show", (line and line.bUiWant) and true or false)
		ScriptCB_UiSet(h, "line", gUi_fnObjText(line))
		ScriptCB_UiSet(h, "ly", (popup.uiLineY or 0) + hh)
	end
	bShow = bShow and true or false
	if(gUiPopup.bShown ~= bShow) then
		gUiPopup.bShown = bShow
		ScriptCB_UiShow(h, bShow)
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