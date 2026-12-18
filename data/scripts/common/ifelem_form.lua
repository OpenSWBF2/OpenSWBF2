
function Form_ClampValue(value, min, max)
--	print("value = ", value, " min = ", min, " max = ", max)
	return math.max(min, math.min(max, value))
end

-- Helper function. Given a layout (x,y,width, height), returns a fully-built item
function Form_ListBox_CreateItem(layout)
    -- Make a coordinate system pegged to the top-left of where the cursor would go.
	local Temp = NewIFContainer { x = layout.x - 0.5 * layout.width, y=layout.y - ScriptCB_GetFontHeight(layout.listboxlayout.font) * 0.5}
	Temp.label = NewIFText{ x = 10, y = 0, halign = layout.listboxlayout.halign, font = layout.listboxlayout.font, textw = layout.width - 10, textbreak = "none", flashy=0}
	return Temp
end

-- Helper function. For a destination item (previously created w/
-- CreateItem), fills it in with data, which may be nil (==blank it)
function Form_ListBox_PopulateItem(Dest, Data, bSelected, iColorR, iColorG, iColorB, fAlpha)

	if(Data) then
		if(type(Data) == "table") then		
			IFText_fnSetUString(Dest.label,Data.label)
		elseif (Data) then
			IFText_fnSetString(Dest.label,Data)
		else
			IFText_fnSetString(Dest.label,"")
		end

		if(type(Data) == "string") then		

		elseif(Data.bUnselectable) then
			IFObj_fnSetColor(Dest.label, 255, 0, 0)
		else
			IFObj_fnSetColor(Dest.label, iColorR, iColorG, iColorB)
		end
		IFObj_fnSetAlpha(Dest.label, fAlpha)
	else
		-- Blank the data
		IFText_fnSetString(Dest.label,"")
	end
	IFObj_fnSetVis(Dest.label,Data)
end

function Form_UpdateElement(form, elementTag)

	if(form.elements[elementTag].control == "dropdown") then
		if(form.dropdowns[elementTag].expanded) then
			IFObj_fnSetVis(form.dropdowns[elementTag].listbox,1)	-- show the listbox
			ListManager_fnFillContents(form.dropdowns[elementTag].listbox,form.elements[elementTag].values,form.dropdowns[elementTag].listbox.Layout)
		else
			IFObj_fnSetVis(form.dropdowns[elementTag].listbox,nil)	-- hide the listbox
		end
	elseif (form.elements[elementTag].control == "radio") then
		form.radiobuttons[elementTag].hidden = form.elements[elementTag].hidden
	elseif (form.elements[elementTag].control == "slider") then
		form.sliders[elementTag].hidden = form.elements[elementTag].hidden
	end

	form.buttons[elementTag].hidden = form.elements[elementTag].hidden
	form.text[elementTag].hidden = form.elements[elementTag].hidden

	form.buttons[elementTag].bDimmed = form.elements[elementTag].locked
	if(form.elements[elementTag].control == "dropdown") then
		form.dropdowns[elementTag].button.bDimmed = form.elements[elementTag].locked
	end
	if(form.text[elementTag].bLockDimmed ~= form.elements[elementTag].locked) then
		form.text[elementTag].bLockDimmed = form.elements[elementTag].locked
		if(form.elements[elementTag].locked) then
			IFObj_fnSetColor(form.text[elementTag], 110, 110, 110)
		else
			IFObj_fnSetColor(form.text[elementTag], 255, 255, 255)
		end
	end
end

function Form_UpdateAllElements(form)
	local key, value
	for key,value in pairs(form.elements) do
		if(type(value) == "table") then
			Form_UpdateElement(form, key)
		end
	end
end

function Form_ShowHideElements(form)
	local block = form.layout.settingsBlock
	if(block) then
		Form_SettingsShown(form, block)
	end
	Form_ShowHideLayout(form)
	if(block and Form_SettingsOverflow(form, block)) then
		Form_ShowHideLayout(form)
	end
end

function Form_ShowHideLayout(form)
	local key, value
	for key,value in pairs(form.elements) do
		if(type(value) ~= "table") then

		else
			form.buttons[key].hidden = form.elements[key].hidden 
			form.text[key].hidden = form.elements[key].hidden
		end
	end

	ShowHideVerticalText(form.text, form.layout)
	ShowHideVerticalButtons(form.buttons, form.layout)

	-- Hide the fake-buttons for things like sliders.
	-- This is done in a separate pass as ShowHideVerticalButtons needs to
	-- have the visible flag set to true to keep the spacing of the buttons
	-- and their labels correct.
	for key,value in pairs(form.elements) do
		if(type(value) ~= "table") then
		elseif( form.buttons[key].hidden ) then
			if(form.elements[key].control == "slider") then
				IFObj_fnSetVis(form.sliders[key], nil)
				IFObj_fnSetVis(form.buttons[key], nil)
			elseif( form.elements[key].control == "dropdown" ) then
				IFObj_fnSetVis(form.dropdowns[key].button, nil)
				IFObj_fnSetVis(form.dropdowns[key].listbox, nil)
				IFObj_fnSetVis(form.buttons[key], nil)
			elseif( form.elements[key].control == "radio" ) then
				IFObj_fnSetVis(form.radiobuttons[key], nil)
			end
		else
			if(form.elements[key].control == "slider") then
				IFObj_fnSetVis(form.sliders[key], 1)
				IFObj_fnSetVis(form.buttons[key], 1)
				IFObj_fnSetPos(form.sliders[key], nil, form.buttons[key].y, nil)
			elseif( form.elements[key].control == "dropdown") then
				IFObj_fnSetVis(form.dropdowns[key].button, 1)
				IFObj_fnSetPos(form.dropdowns[key].button, nil, form.buttons[key].y, nil)
				IFObj_fnSetPos(form.dropdowns[key].listbox, nil, form.buttons[key].y + form.dropdowns[key].listbox.height/2 + 5, nil)
			elseif( form.elements[key].control == "radio" ) then
				IFObj_fnSetVis(form.radiobuttons[key], 1)
				IFObj_fnSetPos(form.radiobuttons[key], nil, form.buttons[key].y, nil)
			end
		end
		
	end

end

function Form_SetValues(form)
	local key, value

	for key,value in pairs(form.elements) do
		if(type(value) ~= "table") then

		elseif (form.elements[key].control == "slider") then
			form.elements[key].selValue = Form_ClampValue(form.elements[key].selValue, form.elements[key].minValue, form.elements[key].maxValue)
			form.sliders[key].thumbposn = ((form.elements[key].selValue - form.elements[key].minValue) / (form.elements[key].maxValue-form.elements[key].minValue))
			HSlider_MoveThumb(form.sliders[key])
			local mult = form.elements[key].sliderMultiplier or 100
			if(form.elements[key].sliderString) then
				RoundIFButtonLabel_fnSetUString(form.buttons[key], string.format(form.elements[key].sliderString, form.elements[key].selValue * mult))
			else
				RoundIFButtonLabel_fnSetUString(form.buttons[key], ScriptCB_tounicode(string.format(form.elements[key].sliderFormat or "%d", form.elements[key].selValue * mult)))
			end
		elseif( form.elements[key].control == "dropdown" ) then
			form.elements[key].selValue = Form_ClampValue(form.elements[key].selValue, 1, table.getn(form.elements[key].values)	)
			local value = form.elements[key].values[form.elements[key].selValue]
			if( type(value) == "table" ) then
				value = value.label or ""
				RoundIFButtonLabel_fnSetUString(form.dropdowns[key].button, value)
			else
				RoundIFButtonLabel_fnSetString(form.dropdowns[key].button, value or "")
			end
		elseif( form.elements[key].control == "radio" ) then
			form.elements[key].selValue = Form_ClampValue(form.elements[key].selValue, 1, table.getn(form.elements[key].values) )
			ifelem_SelectRadioButton(form.radiobuttons[key], form.elements[key].selValue, true)
		else
			if(form.elements[key].selValue) then
				form.elements[key].selValue = Form_ClampValue(form.elements[key].selValue, 1, table.getn(form.elements[key].values)	)
				RoundIFButtonLabel_fnSetString(form.buttons[key], form.elements[key].values[form.elements[key].selValue])
			else
				print("Uhoh. form.elements[", key, "] is nil. Punting.")
			end
		end
	end
end

function Form_UiPin(form)
	form.text.bInertPos = 1
	form.buttons.bInertPos = 1
	form.radiobuttons.bInertPos = 1
	form.sliders.bInertPos = 1
	form.dropdowns.bInertPos = 1
end

function Form_UiPos(c)
	return c.x or c.uiX or 0, c.y or c.uiY or 0
end

function Form_UiY(obj)
	local y = obj.y or obj.uiY
	if(not y and obj.cp) then
		local _
		_, y = ScriptCB_IFObj_GetPos(obj.cp)
	end
	return y or 0
end

function Form_UiFirst(form, control)
	local i
	for i = 1, table.getn(form.layout.elements) do
		local tag = form.layout.elements[i].tag
		local element = form.elements[tag]
		if(not element.hidden and (not control or element.control == control)) then
			return tag
		end
	end
	return nil
end

function Form_UiGeo(this, form, ox, oy, pre)
	local h = this.uiHandle
	pre = pre or "f_"
	local tx = Form_UiPos(form.text)
	local bx = Form_UiPos(form.buttons)
	local rx = Form_UiPos(form.radiobuttons)
	local sx = Form_UiPos(form.sliders)
	local dx = Form_UiPos(form.dropdowns)
	local tag = Form_UiFirst(form)
	local ll, lw = 0, 0
	if(tag) then
		ll = gUi_fnSnapX(gUi_fnSnapX(ox + tx) + (form.text[tag].x or 0)) - ox
		lw = math.floor(form.text[tag].uiTextW or 0)
	end
	local tl, tw, kw, sw, vl = 0, 0, 0, 0, 0
	tag = Form_UiFirst(form, "slider")
	if(tag) then
		local s = form.sliders[tag]
		tl = gUi_fnSnapX(gUi_fnSnapX(ox + sx) + (s.x or 0)) - ox - s.width * 0.5
		tw = s.width * (1 + s.thumbwidth)
		kw = s.width * s.thumbwidth
		sw = s.width
		vl = bx + (form.buttons[tag].x or 0)
	end
	local dl, dw, dt, al, aw, ah, cs = 0, 0, 0, 0, 0, 0, 0
	tag = Form_UiFirst(form, "dropdown")
	if(tag) then
		local b = form.dropdowns[tag].button
		local font = form.layout.font or "gamefont_small"
		local l, _, w, fh, lx = gUi_fnDropArt(b, gUi_fnSnapX(gUi_fnSnapX(ox + dx) + (b.x or 0)), 0, font)
		dl = lx - ox
		dw = b.btnw
		dt = b.label.uiTextW or dw
		al = l - ox
		aw = w
		ah = fh
		cs = gUi_fnTextShift(font)
	end
	local rl = 0
	tag = Form_UiFirst(form, "radio")
	if(tag and form.radiobuttons[tag]) then
		rl = gUi_fnSnapX(gUi_fnSnapX(ox + rx) + Form_UiPos(form.radiobuttons[tag])) - ox
	end
	ScriptCB_UiSet(h, pre .. "l", ox)
	ScriptCB_UiSet(h, pre .. "ll", ll)
	ScriptCB_UiSet(h, pre .. "lw", lw)
	ScriptCB_UiSet(h, pre .. "rl", rl)
	ScriptCB_UiSet(h, pre .. "tl", tl)
	ScriptCB_UiSet(h, pre .. "tw", tw)
	ScriptCB_UiSet(h, pre .. "kw", kw)
	ScriptCB_UiSet(h, pre .. "sw", sw)
	ScriptCB_UiSet(h, pre .. "vl", vl)
	ScriptCB_UiSet(h, pre .. "dl", dl)
	ScriptCB_UiSet(h, pre .. "dw", dw)
	ScriptCB_UiSet(h, pre .. "dt", dt)
	ScriptCB_UiSet(h, pre .. "al", al)
	ScriptCB_UiSet(h, pre .. "aw", aw)
	ScriptCB_UiSet(h, pre .. "ah", ah)
	ScriptCB_UiSet(h, pre .. "cs", cs)
end

function Form_UiRows(this, form, oy)
	form.uiRowList = form.uiRowList or {}
	form.uiRowRec = form.uiRowRec or {}
	local rows = form.uiRowList
	local open = nil
	local n = 0
	if(not gUi_bCapable) then
		return rows, open
	end
	local font = form.layout.font or "gamefont_small"
	local mid = gUi_fnTextOffset(font, 0, "vcenter")
	local _, by = Form_UiPos(form.buttons)
	local i
	for i = 1, table.getn(form.layout.elements) do
		local tag = form.layout.elements[i].tag
		local element = form.elements[tag]
		if(not element.hidden) then
			local row = form.uiRowRec[tag] or {}
			form.uiRowRec[tag] = row
			row.id = ScriptCB_tounicode(tag)
			row.kind = 0
			row.label = gUi_fnText(element.title)
			row.lock = element.locked and true or false
			row.hot = 0
			local cy = 0
			if(oy) then
				cy = gUi_fnSnapY(gUi_fnSnapY(oy + by) + (form.buttons[tag].y or 0))
				row.cy = cy
				row.ct = mid
			end
			if(element.control == "slider") then
				row.kind = 1
				row.t = form.sliders[tag].thumbposn or 0
				row.value = gUi_fnObjText(form.buttons[tag].label)
				if(gMouseOverHorz and gMouseOverHorz == form.sliders[tag]) then
					row.hot = 1
				end
				if(oy) then
					row.vt = mid
					row.kt = form.sliders[tag].height * -0.5
				end
			elseif(element.control == "dropdown") then
				row.kind = 2
				row.value = gUi_fnValueText(element.values[element.selValue])
				if(this.CurButton == "button_" .. tag) then
					row.hot = 1
				end
				if(form.dropdowns[tag].expanded) then
					form.uiOpen = form.uiOpen or {}
					open = form.uiOpen
					open.tag = tag
					open.index = n
				end
				if(oy) then
					row.dd = 0
					row.da = ScriptCB_GetFontHeight(font) * -0.5
				end
			elseif(element.control == "radio") then
				local group = form.radiobuttons[tag]
				row.kind = 3
				row.t = element.selValue
				row.value = gUi_fnValueText(element.values[1])
				row.r2 = gUi_fnValueText(element.values[2])
				row.r3 = gUi_fnValueText(element.values[3])
				if(oy and group) then
					row.rs = group[2] and (gUi_fnImg(group[2].radiobutton)) or 0
					row.rw = group[1].radiotext.uiTextW or 0
					row.rt = mid
					row.rr = -7
				end
				if(gMouseOverImage and group) then
					local n
					for n = 1, 3 do
						if(group[n] and gMouseOverImage == group[n].radiobutton) then
							row.hot = n
							break
						end
					end
				end
			end
			n = n + 1
			rows[n] = row
		end
	end
	for i = table.getn(rows), n + 1, -1 do
		rows[i] = nil
	end
	return rows, open
end

function Form_UiList(this, form, open, column)
	if(not gUi_bCapable) then
		return nil
	end
	local listbox = form.dropdowns[open.tag].listbox
	local layout = listbox.Layout
	local contents = listbox.Contents or {}
	local items, top, height = ListManager_fnUiRows(layout, table.getn(contents), function(idx, bSel, bHover)
		local data = contents[idx]
		if(not data) then
			return nil
		end
		return {
			n = idx,
			text = gUi_fnValueText(data),
			sel = bSel,
			hover = bHover,
			plain = (type(data) ~= "table"),
			bad = (type(data) == "table" and data.bUnselectable ~= nil),
		}
	end)
	local h = this.uiHandle
	local bList = ScriptCB_UiSetList(h, "list", items)
	ScriptCB_UiSet(h, "list_col", column)
	ScriptCB_UiSet(h, "list_row", open.index)
	ScriptCB_UiSet(h, "list_show", layout.showcount)
	ScriptCB_UiSet(h, "list_bar", layout.slider ~= nil)
	ScriptCB_UiSet(h, "list_tab_y", top)
	ScriptCB_UiSet(h, "list_tab_h", height)
	return bList
end

function Form_UiListGeo(this, form, open, ox, oy)
	local h = this.uiHandle
	if(not open) then
		gUi_fnNoListRule(h)
		return
	end
	local lb = form.dropdowns[open.tag].listbox
	local dx, dy = Form_UiPos(form.dropdowns)
	local cx = gUi_fnSnapX(gUi_fnSnapX(ox + dx) + (lb.x or 0))
	local cy = gUi_fnSnapY(gUi_fnSnapY(oy + dy) + (lb.y or 0))
	local layout = lb.Layout or {}
	local font = layout.font or "gamefont_small"
	gUi_fnListRule(h, lb, cx, cy, gUi_fnTextOffset(font, layout.yHeight, "vcenter"))
end

function Form_UiNoList(this)
	if(not gUi_bCapable) then
		return nil
	end
	local h = this.uiHandle
	local bList = ScriptCB_UiSetList(h, "list", {})
	ScriptCB_UiSet(h, "list_col", 0)
	ScriptCB_UiSet(h, "list_row", 0)
	ScriptCB_UiSet(h, "list_show", 0)
	ScriptCB_UiSet(h, "list_bar", false)
	ScriptCB_UiSet(h, "list_tab_y", 0)
	ScriptCB_UiSet(h, "list_tab_h", 0)
	return bList
end

function Form_UiFind(this, part, tag)
	if(not gUi_bCapable or not this.uiForms) then
		return nil
	end
	local i
	for i = 1, table.getn(this.uiForms) do
		local item = this.uiForms[i][part][tag]
		if(type(item) == "table") then
			return item
		end
	end
	return nil
end

function Form_UiOpenList(this)
	if(not gUi_bCapable or not this.uiForms) then
		return nil
	end
	local i
	for i = 1, table.getn(this.uiForms) do
		local key, dropdown
		for key, dropdown in pairs(this.uiForms[i].dropdowns) do
			if(type(dropdown) == "table" and dropdown.expanded and dropdown.listbox) then
				return dropdown.listbox
			end
		end
	end
	return nil
end

function Form_Update(form, fDt)
	local key, value
	for key,value in pairs(form.elements) do
		if((type(value) == "table") and (form.elements[key].control == "slider")) then
			HSlider_fnSetAlpha(form.sliders[key],0.5) -- dim unselected one
		end
	end

	if(gMouseOverHorz) then
		HSlider_fnSetAlpha(gMouseOverHorz,1.0) -- brite selected one
	end

	--    if(form.elements[gCurScreenTable.CurButton].control and form.elements[gCurScreenTable.CurButton].control == "slider") then
	--        HSlider_fnSetAlpha(this.sliders[this.CurButton],1.0) -- brite selected one
	--    end
end

function Form_Enter(this, bFwd)
	Form_UpdateAllElements(this)
end

function Form_Exit(this)

end

function Form_InputBack(this)

end

function Form_GeneralRight(this)

end

function Form_GeneralLeft(this)

end

function Form_GeneralUp(this)

end

function Form_GeneralDown(this)

end

-- Helper function - closes any open dropboxes. Called from outside
-- when switching away from this screen, etc. Doing so fixes #13353 -
-- NM 9/19/05
function Form_CloseDropboxes(this)
--	print("In Form_CloseDropboxes. gMouseListBox = ", gMouseListBox)
	local key, element
	for key,element in pairs(this.elements) do
		if(type(element) == "userdata") then

		elseif (element.control == "dropdown") then
			if(this.dropdowns[key].expanded) then
				IFObj_fnSetVis(this.dropdowns[key].listbox,nil)  -- hide the listbox
				this.dropdowns[key].expanded = false
				return true
			end
		end
	end
end

function Form_InputAccept(this)

	if(gMouseListBox) then

		-- find the dropdown box that corresponds to the list box
		local element = nil
		local key, value
		for key,value in pairs(this.dropdowns) do
			if(type(value) == "table") then
				if(value.listbox.tag == gMouseListBox.tag) then
					element = this.elements[value.tag]
				end
			end
		end

		if(not element) then
			return false
		end

		gMouseListBox.Layout.SelectedIdx = gMouseListBox.Layout.CursorIdx
		ListManager_fnFillContents(gMouseListBox,gMouseListBox.Contents,gMouseListBox.Layout)
		
		IFObj_fnSetVis(gMouseListBox,nil)	-- hide the listbox
		this.dropdowns[element.tag].expanded = false
		element.selValue = gMouseListBox.Layout.SelectedIdx
		Form_SetValues(this)
		
		if(element.fnChanged) then
			element.fnChanged(this, element)
		end
		
		return true
	end

	if((gMouseOverHorz) and (gMouseOverHorz.fHitX)) then
		local element = this.elements[gMouseOverHorz.tag]
		if(not element) then
			return false
		end

		-- Convert slider percentage into 0..10 scale used on this screen
		local NewVal = gMouseOverHorz.fHitX
		element.selValue = element.minValue + NewVal * (element.maxValue - element.minValue)
		element.selValue = Form_ClampValue(element.selValue, element.minValue, element.maxValue)
		if(element.fnChanged) then
			element.fnChanged(this, element)
		end

		Form_SetValues(this)
		return true
	end
	
	-- loop through all the elements and update
	local key, element
	for key,element in pairs(this.elements) do
		if(type(element) == "userdata") then

		elseif (element.control == "dropdown") then
			if(this.dropdowns[key].expanded) then
				IFObj_fnSetVis(this.dropdowns[key].listbox,nil)  -- hide the listbox
				this.dropdowns[key].expanded = false
				return true
			end
		end
	end

	if ( ifelem_HandleRadioButtonInputAccept(this) ) then
		return true
	end

	-- operate on the current button
	local CurButton = gCurScreenTable.CurButton
	if(CurButton) then
		-- See if button name has the "button_" prefix (for dropboxes),
		-- and slice that off if so.
		local CurButtonPrefix = string.sub(CurButton, 1, 7)
		if(CurButtonPrefix == "button_") then
			local ButtonNameLen = string.len(CurButton)
			CurButton = string.sub(CurButton, -(ButtonNameLen - 7))
--			print("Sliced buttonname to ", CurButton)
		end
	end
	
	local curElement = this.elements[CurButton]

	if(not curElement) then
		return false
	end
	if(curElement.locked) then
		return true
	end

	if(curElement.control == "dropdown") then
		ScriptCB_SndPlaySound("shell_menu_ok")
--		print("dropdown expanded: ", this.dropdowns[curElement.tag].expanded)
		if(not this.dropdowns[curElement.tag].expanded) then
			this.dropdowns[curElement.tag].expanded = true    -- go into listbox mode
			IFObj_fnSetVis(this.dropdowns[curElement.tag].listbox,1)   -- show the listbox
			this.dropdowns[curElement.tag].listbox.Layout.SelectedIdx = this.elements[curElement.tag].selValue
			this.dropdowns[curElement.tag].listbox.Layout.CursorIdx = this.elements[curElement.tag].selValue
			this.dropdowns[curElement.tag].listbox.Layout.FirstShownIdx = this.elements[curElement.tag].selValue
			ListManager_fnFillContents(this.dropdowns[curElement.tag].listbox,this.elements[curElement.tag].values,this.dropdowns[curElement.tag].listbox.Layout)
		else
			this.dropdowns[curElement.tag].expanded = nil    -- go into listbox mode
			IFObj_fnSetVis(this.dropdowns[curElement.tag].listbox,nil)   -- hide the listbox
		end
	elseif (curElement.control == "button") then
		-- cycle through the button values
		if(curElement.selValue) then
			curElement.selValue = curElement.selValue + 1
			if(curElement.selValue > table.getn(curElement.values)) then
				curElement.selValue = 1
			end
		else
			print("Uhoh. curElement.selValue is nil. punting")
		end
				
		if(curElement.fnChanged) then
			curElement.fnChanged(this, curElement)
		end		
	else
		return false
	end

	Form_SetValues(this)
	return true
end

-- attempt to figure out which element we're mouseover
function Form_GetMouseOverTag(this)

	if(gMouseListBox) then

		-- find the dropdown box that corresponds to the list box
		local element = nil
		local key, value
		for key,value in pairs(this.dropdowns) do
			if(type(value) == "table") then
				if(value.listbox.tag == gMouseListBox.tag) then
					element = this.elements[value.tag]
				end
			end
		end

		if(not element) then
			return nil
		end
		return element.tag
	end

	if((gMouseOverHorz) and (gMouseOverHorz.fHitX)) then
		local element = this.elements[gMouseOverHorz.tag]
		if(not element) then
			return nil
		end

		return element.tag
	end
	
	-- radio buttons need one too
	local radioTag, radioGroup = ifelem_GetRadioButtonMouseOverTag(this)
	if ( radioTag ) then
		return radioGroup.tag
	end

	-- operate on the current button
	local CurButton = gCurScreenTable.CurButton
	if(CurButton) then
		-- See if button name has the "button_" prefix (for dropboxes),
		-- and slice that off if so.
		local CurButtonPrefix = string.sub(CurButton, 1, 7)
		if(CurButtonPrefix == "button_") then
			local ButtonNameLen = string.len(CurButton)
			CurButton = string.sub(CurButton, -(ButtonNameLen - 7))
--			print("Sliced buttonname to ", CurButton)
		end
	end
	
	local curElement = this.elements[CurButton]

	if(not curElement) then
		return nil
	end
	
	return curElement.tag
end
-- end mouseover bit

function Form_SettingsEntries(registryName)
	local out = {}
	local regs = Settings.Registries()
	local depth = nil
	local i, j
	for i = 1, table.getn(regs) do
		local reg = regs[i]
		if(depth and reg.depth <= depth) then
			break
		end
		if(depth or reg.name == registryName) then
			depth = depth or reg.depth
			local list = Settings.List(reg.name) or {}
			for j = 1, table.getn(list) do
				if(list[j].owner ~= "Core") then
					table.insert(out, list[j])
				end
			end
		end
	end
	return out
end

function Form_SettingsOptions(e)
	return e.options or e.poptions or {}
end

function Form_SettingsOptionText(o)
	if(not o) then
		return gUi_fnText("")
	end
	return o.ulabel or gUi_fnText(o.label or "")
end

function Form_SettingsSel(s, value)
	if(s.switch) then
		return value and 2 or 1
	elseif(s.options or s.poptions) then
		local opts = Form_SettingsOptions(s)
		local k
		for k = 1, table.getn(opts) do
			if(opts[k].value == value) then
				return k
			end
		end
		return 1
	end
	return value or s.min
end

function Form_SettingsStep(e)
	local step = e.step or 0
	if(step <= 0) then
		step = (e.max - e.min) / 100
	end
	if(step <= 0) then
		step = 1
	end
	return step
end

function Form_SettingsSnap(s, v)
	local step = Form_SettingsStep(s)
	v = s.min + math.floor((v - s.min) / step + 0.5) * step
	return math.min(s.max, math.max(s.min, v))
end

function Form_AppendSettingsBlock(container, layout, registryName, fBottom)
	local _, h = ScriptCB_GetSafeScreenInfo()
	local font = layout.font or "gamefont_small"
	local rowH = ScriptCB_GetFontHeight(font) + gButtonHeightPad
	local pitch = rowH + gButtonGutter
	if(layout.bNoDefaultSizing) then
		rowH = layout.yHeight or ScriptCB_GetFontHeight(font)
		pitch = rowH + ((layout.UseYSpacing and layout.ySpacing) or 0)
	end
	local block = {
		name = registryName,
		tags = {},
		count = 0,
		half = math.max(rowH, 24) * 0.5,
		bottom = (fBottom or (h - 15 - 25 * 0.5)) - (container.ScreenRelativeY or 0) * h - (container.y or 0) - 8,
	}
	local top = layout.yTop or 0
	local n = table.getn(layout.elements)
	local width = nil
	if(n > 0) then
		width = layout.elements[n].width
	end
	local entries = Form_SettingsEntries(registryName)
	local i, k
	for i = 1, table.getn(entries) do
		if(top + block.count * pitch + block.half > block.bottom) then
			break
		end
		local e = entries[i]
		local tag = "set_" .. (block.count + 1)
		local s = { id = e.id, min = e.min, max = e.max, step = Form_SettingsStep(e), default = e.default, shown = e.visible }
		local el = { tag = tag, title = e.label, width = width, fnChanged = Form_SettingsChanged }
		if(e.type == "slider") then
			el.control = "slider"
			el.minValue = e.min
			el.maxValue = e.max
			el.sliderMultiplier = 1
			el.sliderFormat = "%g" .. (string.gsub(e.suffix or "", "%%", "%%%%"))
		elseif(e.type == "switch") then
			s.switch = 1
			el.control = "radio"
			el.values = { "common.off", "common.on" }
			el.fnChanged = Form_SettingsRadio
		elseif(table.getn(Form_SettingsOptions(e)) > 0) then
			s.options = Form_SettingsOptions(e)
			el.control = "dropdown"
			el.values = {}
			for k = 1, table.getn(s.options) do
				el.values[k] = s.options[k].ulabel and { label = s.options[k].ulabel } or s.options[k].label
			end
		else
			el = nil
		end
		if(el) then
			el.selValue = Form_SettingsSel(s, e.value)
			block.count = block.count + 1
			block.tags[tag] = s
			table.insert(layout.elements, el)
		end
	end
	if(block.count > 0) then
		layout.settingsBlock = block
	end
end

function Form_SettingsShown(form, block)
	local i
	for i = 1, block.count do
		local tag = "set_" .. i
		form.elements[tag].hidden = (not block.tags[tag].shown) and 1 or nil
		Form_UpdateElement(form, tag)
	end
end

function Form_SettingsOverflow(form, block)
	local _, by = Form_UiPos(form.buttons)
	local over = nil
	local i
	for i = 1, block.count do
		local tag = "set_" .. i
		local element = form.elements[tag]
		if(not element.hidden and (over or by + (form.buttons[tag].y or 0) + block.half > block.bottom)) then
			over = 1
			element.hidden = 1
			Form_UpdateElement(form, tag)
		end
	end
	return over
end

function Form_SyncSettingsBlock(form)
	local block = form.layout.settingsBlock
	if(not block) then
		return
	end
	local state = {}
	local entries = Form_SettingsEntries(block.name)
	local i
	for i = 1, table.getn(entries) do
		state[entries[i].id] = entries[i]
	end
	for i = 1, block.count do
		local tag = "set_" .. i
		local s = block.tags[tag]
		local e = state[s.id]
		local element = form.elements[tag]
		s.shown = e and e.visible
		element.locked = (e and not e.enabled) and 1 or nil
		if(e) then
			element.selValue = Form_SettingsSel(s, e.value)
		end
	end
	Form_ShowHideElements(form)
	Form_SetValues(form)
end

function Form_ResetSettingsBlock(form)
	local block = form.layout.settingsBlock
	if(not block) then
		return
	end
	local state = {}
	local entries = Form_SettingsEntries(block.name)
	local i
	for i = 1, table.getn(entries) do
		state[entries[i].id] = entries[i]
	end
	for i = 1, block.count do
		local e = state[block.tags["set_" .. i].id]
		if(e and e.visible and e.enabled and e.value ~= e.default) then
			Settings.Set(e.id, e.default)
		end
	end
	Form_SyncSettingsBlock(form)
end

function Form_SettingsChanged(form, element)
	local s = form.layout.settingsBlock.tags[element.tag]
	if(not element.locked) then
		local v
		if(s.options) then
			v = s.options[element.selValue] and s.options[element.selValue].value
		else
			v = Form_SettingsSnap(s, element.selValue)
		end
		if(v) then
			Settings.Set(s.id, v)
		end
	end
	Form_SyncSettingsBlock(form)
end

function Form_SettingsGroupForm(group)
	local screen = gCurScreenTable
	if(type(screen) ~= "table") then
		return nil
	end
	local key, value
	for key, value in pairs(screen) do
		if(type(value) == "table" and type(value.form) == "table" and type(value.form.radiobuttons) == "table" and value.form.radiobuttons[group.tag] == group) then
			return value.form
		end
	end
	return nil
end

function Form_SettingsRadio(group, btn)
	local form = Form_SettingsGroupForm(group)
	if(not form or not form.layout.settingsBlock) then
		return nil
	end
	local element = form.elements[group.tag]
	if(element.locked) then
		return element.selValue
	end
	element.selValue = btn
	Settings.Set(form.layout.settingsBlock.tags[group.tag].id, btn == 2)
	Form_SyncSettingsBlock(form)
end

function Form_CreateVertical(container, layout)
	layout.buttonlist = {}
	layout.width = layout.width / 2
	layout.LeftJustify = 1    --buttons
	layout.RightJustifyT = 1  --text

	local form = NewIFContainer {
		x = 0,
		y = 0,
	}

	form.text = NewIFContainer {
		x = -layout.width * 1.3 - layout.xSpacing * 0.5,
		y = 0,
	}

	form.buttons = NewIFContainer {
		x = layout.width - 20,
		y = 0,
	}
	
	form.radiobuttons = NewIFContainer {
		x = -layout.width * 0.3 - layout.xSpacing * 0.5,
		y = 0,
	}

	form.sliders = NewIFContainer {
		x = -layout.width * 0.3 + layout.xSpacing * 0.5,
		y = 0,
	}
	
	form.dropdowns = NewIFContainer {
		x = -layout.width * 0.3 + layout.xSpacing * 0.5,
		y = 0,
		ZPos = 90, -- in front of regular buttons, sliders
	}

	form.elements = {}
	form.layout = layout

	local numElements = table.getn(layout.elements)
	local i
	for i = 1,numElements do
		local tag = layout.elements[i].tag
		layout.buttonlist[i] = {
			tag = tag,
			title = layout.elements[i].title,
			string = "",
			noCreateHotspot = true,
		}
				
		-- create the element
		form.elements[tag] = {}
		form.elements[tag].tag = tag
		form.elements[tag].hidden = layout.elements[i].hidden
		form.elements[tag].title = layout.elements[i].title
		form.elements[tag].control = layout.elements[i].control or "button"
		form.elements[tag].minValue = layout.elements[i].minValue
		form.elements[tag].maxValue = layout.elements[i].maxValue
		form.elements[tag].selValue = layout.elements[i].selValue or 1
		form.elements[tag].fnChanged = layout.elements[i].fnChanged
		form.elements[tag].sliderMultiplier = layout.elements[i].sliderMultiplier -- for sliders
		form.elements[tag].sliderString = layout.elements[i].sliderString -- for sliders
		form.elements[tag].sliderFormat = layout.elements[i].sliderFormat
		
		if(layout.elements[i].values) then
			-- copy all values
			form.elements[tag].values = {}
			local j
			for j = 1,table.getn(layout.elements[i].values) do
				form.elements[tag].values[j] = layout.elements[i].values[j]
			end
		else
			form.elements[tag].values = nil
		end
	end

	AddVerticalText(form.text,layout)
	layout.width = layout.width * 0.25	-- ghetto cheating to make button hotspots not stretch across the screen
	form.curButton = AddVerticalButtons(form.buttons, layout);
	layout.width = layout.width * 4

	local i
	for i = 1,numElements do
		local elementWidth = layout.width or 300
		elementWidth = layout.elements[i].width or elementWidth

		if(layout.elements[i].control == "slider") then
			local Tag = layout.elements[i].tag
--			IFObj_fnSetVis(form.buttons[Tag], nil) -- hide empty button, so that slider hotspot works

			form.sliders[layout.elements[i].tag] = NewHSlider {
				x = elementWidth/2, y = form.buttons[layout.elements[i].tag].y,
				width = elementWidth, height = 24, thumbwidth = 10,
				texturebg = "slider_sound", texturefg = "slider_fg"
			}
			local Item = form.sliders[layout.elements[i].tag]
			Item.tag = Tag
		elseif (layout.elements[i].control == "radio") then
			local Tag = layout.elements[i].tag

			local Form_Radio_Layout = {
				spacing = elementWidth / table.getn(layout.elements[i].values),
				font = layout.font,
				strings = layout.elements[i].values,
				callback = layout.elements[i].fnChanged,
				x = elementWidth * 0.1,
				y = form.buttons[layout.elements[i].tag].y,
				--y = -2 * layout.yHeight,
			}
			ifelem_AddRadioButtonGroup(form, Form_Radio_Layout.x, Form_Radio_Layout.y, Form_Radio_Layout, layout.elements[i].tag)
			local Item = form.radiobuttons[layout.elements[i].tag]
			Item.tag = Tag

		elseif (layout.elements[i].control == "dropdown") then
			local Tag = layout.elements[i].tag
			local Form_ListBox_Layout = {
				showcount = 10,
				yHeight = ScriptCB_GetFontHeight(layout.font) + 8,
				ySpacing  = 0,
				width = elementWidth * 1.05,
				flashy = 0,
				CreateFn = Form_ListBox_CreateItem,
				PopulateFn = Form_ListBox_PopulateItem,
				font = layout.font,
				halign = "left",
				slider = 1,
				ZPos = 90,
			}
			
			local count = table.getn(layout.elements[i].values)
			if( count > 0 and count < Form_ListBox_Layout.showcount ) then
				Form_ListBox_Layout.showcount = count
				Form_ListBox_Layout.slider = nil
			end
			
			local dropdown = {}
			local listboxheight = Form_ListBox_Layout.showcount * (Form_ListBox_Layout.yHeight + Form_ListBox_Layout.ySpacing) + 30

			dropdown.listbox = NewButtonWindow {
				x=elementWidth * 0.5, y = form.buttons[layout.elements[i].tag].y + listboxheight/2 + 5,
				width = Form_ListBox_Layout.width,
				height = listboxheight,
				font = Form_ListBox_Layout.font,
				halign = Form_ListBox_Layout.halign,
				tag = "list_" .. layout.elements[i].tag,
				bg_texture = "border_dropdown",
			}
			-- button windows have a default z of 135
			-- put the button a little bit behind it.
			dropdown.button = NewPCDropDownButton {
				x = Form_ListBox_Layout.width/2, y = form.buttons[layout.elements[i].tag].y,
				btnw = Form_ListBox_Layout.width,
				textw = Form_ListBox_Layout.width - 20,
				textbreak = "none",
				btnh = 15,
				font = Form_ListBox_Layout.font,
				halign = Form_ListBox_Layout.halign,
				tag = "button_" .. layout.elements[i].tag,
				string = "",
			}
			Form_ListBox_Layout.width = elementWidth * 0.9
			ListManager_fnInitList(dropdown.listbox, Form_ListBox_Layout)
			dropdown.expanded = false
			dropdown.tag = layout.elements[i].tag
			local index = form.elements[layout.elements[i].tag].selValue;
			Form_ListBox_Layout.SelectedIdx = index
			Form_ListBox_Layout.CursorIdx = index
			Form_ListBox_Layout.FirstShownIdx = index
			ListManager_fnFillContents(dropdown.listbox,layout.elements[i].values or {},Form_ListBox_Layout)
			IFObj_fnSetVis(dropdown.listbox,nil)
			form.dropdowns[layout.elements[i].tag] = dropdown
		end
	end
	
	-- fix zordering on all the dropdowns.
	for key, dropdown in pairs(form.elements) do
		if(type(dropdown) == "table" and form.elements[key].control == "dropdown" ) then
			local i = form.buttons[key].y / 600 * 255
			IFObj_fnSetZPos(form.dropdowns[key], i)
		end
	end

	container.form = form
	Form_SetValues(container.form)

end
