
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

function Form_UiData(this, form, bAll)
	form.uiData = form.uiData or {}
	form.uiOpts = form.uiOpts or {}
	form.uiTags = {}
	form.uiOptBase = {}
	local rows = form.uiData
	local opts = form.uiOpts
	local n = 0
	local m = 0
	local i, k
	for i = 1, table.getn(form.layout.elements) do
		local tag = form.layout.elements[i].tag
		local element = form.elements[tag]
		if(bAll or not element.hidden) then
			n = n + 1
			local row = rows[n] or {}
			rows[n] = row
			form.uiTags[n] = tag
			row.n = n
			row.hide = element.hidden and true or false
			row.id = gUi_fnUStr(tag)
			row.kind = 0
			row.label = gUi_fnText(element.title)
			row.value = gUi_fnText("")
			row.lock = element.locked and true or false
			row.sv = 0
			row.dv = 0
			row.rv = 0
			row.r1 = gUi_fnText("")
			row.r2 = gUi_fnText("")
			row.r3 = gUi_fnText("")
			row.three = false
			if(element.hidden) then
				row.kind = 0
			elseif(element.control == "slider") then
				row.kind = 1
				if(element.maxValue > element.minValue) then
					row.sv = math.floor((element.selValue - element.minValue) / (element.maxValue - element.minValue) * 1000 + 0.5)
				end
				row.value = gUi_fnObjText(form.buttons[tag].label)
			elseif(element.control == "dropdown") then
				row.kind = 2
				form.uiOptBase[n] = m
				row.dv = m + element.selValue
				row.value = gUi_fnValueText(element.values[element.selValue])
				for k = 1, table.getn(element.values) do
					m = m + 1
					local o = opts[m] or {}
					opts[m] = o
					o.r = n
					o.k = m
					o.text = gUi_fnValueText(element.values[k])
				end
			elseif(element.control == "radio") then
				row.kind = 3
				row.rv = element.selValue
				row.r1 = gUi_fnValueText(element.values[1])
				row.r2 = gUi_fnValueText(element.values[2])
				row.r3 = gUi_fnValueText(element.values[3])
				row.three = element.values[3] ~= nil
			end
		end
	end
	for i = table.getn(rows), n + 1, -1 do
		rows[i] = nil
	end
	for i = table.getn(opts), m + 1, -1 do
		opts[i] = nil
	end
	return rows, opts
end

function Form_UiElement(this, tag)
	local i
	for i = 1, table.getn(this.uiForms or {}) do
		local element = this.uiForms[i].elements[tag]
		if(type(element) == "table") then
			return this.uiForms[i], element
		end
	end
	return nil
end

function Form_UiSet(this, tag, field, v)
	local form, element = Form_UiElement(this, tag)
	v = tonumber(v)
	if(not element or element.locked or element.hidden or not v) then
		return
	end
	if(field == "sv" and element.control == "slider") then
		element.selValue = Form_ClampValue(element.minValue + v / 1000 * (element.maxValue - element.minValue),
			element.minValue, element.maxValue)
	elseif(field == "dv" and element.control == "dropdown" and element.values[v]) then
		element.selValue = v
	elseif(field == "rv" and element.control == "radio") then
		local group = form.radiobuttons[tag]
		if(not group or not group[v]) then
			return
		end
		ifelem_SelectRadioButton(group, v)
		return true
	else
		return
	end
	if(element.fnChanged) then
		element.fnChanged(form, element)
	end
	Form_SetValues(form)
	return true
end

function Form_UiCurId(this)
	local cur = this.CurButton
	if(not cur) then
		return this.uiCurRow and this:uiCurRow() or ""
	end
	local key, value, i, g, n
	for key, value in pairs(this.uiButtons or {}) do
		if(type(value) == "table" and value.tag == cur) then
			return "bt_" .. key
		end
	end
	for i = 1, table.getn(this.uiForms or {}) do
		local form = this.uiForms[i]
		if(type(form.sliders[cur]) == "table") then
			return "sl_" .. cur
		end
		local _, _, drop = string.find(cur, "^button_(.+)$")
		if(drop and type(form.dropdowns[drop]) == "table") then
			return "dd_" .. drop
		end
		for key, value in pairs(form.radiobuttons) do
			if(type(key) == "string" and type(value) == "table") then
				for n = 1, table.getn(value) do
					if(type(value[n]) == "table" and type(value[n].radiobutton) == "table" and value[n].radiobutton.tag == cur) then
						return "rb_" .. key .. "_" .. n
					end
				end
			end
		end
	end
	for g = 0, 3 do
		local Tabs = ifelem_tabmanager_fnGroup(this, g)
		if(Tabs and Tabs[cur]) then
			return "tb_" .. (g + 1) .. "_" .. cur
		end
	end
	return ""
end

function Form_UiFocus(this)
	if(not gCurPopup) then
		gUi_fnFocus(this, Form_UiCurId(this))
	end
end

function Form_UiHover(this, id)
	if(gCurPopup) then
		return
	end
	local before = this.CurButton
	local _, _, kind, rest = string.find(id, "^(%a%a)_(.+)$")
	if(kind == "bt") then
		gUi_fnButton(this.uiButtons and this.uiButtons[rest])
	elseif(kind == "tb") then
		ifelem_tabmanager_fnUiMap(this, kind, rest)
	elseif(kind == "sl" and Form_UiFind(this, "sliders", rest)) then
		this.CurButton = rest
	elseif(kind == "dd" and Form_UiFind(this, "dropdowns", rest)) then
		this.CurButton = "button_" .. rest
	elseif(kind == "rb") then
		local _, _, tag, n = string.find(rest, "^(.+)_(%d)$")
		local group = tag and Form_UiFind(this, "radiobuttons", tag)
		local item = group and group[tonumber(n)]
		if(type(item) == "table" and type(item.radiobutton) == "table") then
			this.CurButton = item.radiobutton.tag
		end
	end
	if(this.CurButton ~= before) then
		ScriptCB_SndPlaySound("shell_select_change")
	end
	Form_UiFocus(this)
end

function Form_UiPress(this, name)
	local btn = this.uiButtons and this.uiButtons[name]
	gUi_fnButton(btn)
	if(btn and this.CurButton == btn.tag) then
		this:Input_Accept()
	end
end

function Form_UiTab(this, id)
	local _, _, g, tag = string.find(id or "", "^tb_(%d)_(.+)$")
	local Tabs = g and ifelem_tabmanager_fnGroup(this, tonumber(g) - 1)
	local tab = Tabs and Tabs[tag]
	gUi_fnButton(tab)
	if(tab and this.CurButton == tag) then
		this:Input_Accept()
	end
end

function Form_UiAccept(this)
	local h = this.uiHandle
	if(gUi_fnSelectOpen(this)) then
		ScriptCB_UiSelectOpen(h, this.uiSelectOpen, false)
		this.uiSelectOpen = nil
		return 1
	end
	local id = Form_UiCurId(this)
	local _, _, kind, rest = string.find(id, "^(%a%a)_(.+)$")
	if(kind == "dd") then
		local _, element = Form_UiElement(this, rest)
		if(element and not element.locked) then
			ScriptCB_SndPlaySound("shell_menu_ok")
			if(ScriptCB_UiSelectOpen(h, id, true)) then
				this.uiSelectOpen = id
			end
		end
		return 1
	elseif(kind == "rb") then
		local _, _, tag, n = string.find(rest, "^(.+)_(%d)$")
		Form_UiSet(this, tag, "rv", n)
		return 1
	elseif(kind == "sl") then
		return 1
	end
	return nil
end

function Form_UiChange(form)
	return function(this, v, n, field)
		local tag = form.uiTags and form.uiTags[n]
		if(tag and field == "dv") then
			v = tonumber(v) and form.uiOptBase[n] and v - form.uiOptBase[n]
		end
		return tag and Form_UiSet(this, tag, field, v)
	end
end

function Form_UiHandlers(this, form, fnChange, fnHover)
	local key = "rows"
	ScriptCB_UiWritable(this.uiHandle, key)
	this.uiSelectOpen = nil
	this.uiChange = { [key] = fnChange or Form_UiChange(form) }
	this.uiCalls = {
		back = function(this) Form_UiPress(this, "back") end,
		reset = function(this) Form_UiPress(this, "reset") end,
		accept = function(this) Form_UiPress(this, "ok") end,
		tab = function(this, id) Form_UiTab(this, id) end,
	}
	fnHover = fnHover or Form_UiHover
	this.uiFocusIds = setmetatable({}, { __index = function() return fnHover end })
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
