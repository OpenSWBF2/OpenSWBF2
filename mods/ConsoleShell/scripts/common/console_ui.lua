gUi_bCapable = ScriptCB_UiAvailable()

function gUi_fnReadFrame()
	local w, h, s, t, k, r = ScriptCB_UiFrame()
	gUi_iMaxRecords = r
	if(w ~= gUi_fWu or h ~= gUi_fHu or s ~= gUi_fSu or t ~= gUi_fTu or k ~= gUi_fScale) then
		gUi_fWu, gUi_fHu, gUi_fSu, gUi_fTu, gUi_fScale = w, h, s, t, k
		gUi_iFrame = (gUi_iFrame or 0) + 1
	end
end

if(gUi_bCapable) then
	gUi_fnReadFrame()
end

function gUi_fnText(key)
	gUi_TextCache = gUi_TextCache or {}
	local text = gUi_TextCache[key]
	if(not text) then
		text = ScriptCB_getlocalizestr(key, 1) or ScriptCB_tounicode(key)
		gUi_TextCache[key] = text
	end
	return text
end

function gUi_fnObjText(text)
	if(not text) then
		return gUi_fnText("")
	end
	if(text.uiUString or text.ustring) then
		return text.uiUString or text.ustring
	end
	return gUi_fnText(text.uiString or text.string or "")
end

function gUi_fnWrapText(text, fallback)
	return (text and text.cp and ScriptCB_UiWrapText(text.cp)) or fallback or gUi_fnObjText(text)
end

function gUi_fnWideFind(s, pat, i)
	local p = string.find(s, pat, i, true)
	while(p and math.mod(p, 2) == 0) do
		p = string.find(s, pat, p + 1, true)
	end
	return p
end

function gUi_fnMagicName(s)
	if(string.len(s) > 510) then
		return nil
	end
	local n = ""
	local i
	for i = 1, string.len(s) - 1, 2 do
		local c = string.byte(s, i)
		if(string.byte(s, i + 1) == 0 and c < 128) then
			n = n .. string.char(c)
		end
	end
	return n
end

function gUi_fnRichSeg(x)
	return { x = x .. "\0\0", ic = false, nm = gUi_fnText(""), il = 0, it = 0, iw = 0, ih = 0, aw = 0 }
end

function gUi_fnRichCut(run, e)
	local k
	for k = e - 1, 1, -2 do
		local c = string.byte(run, k)
		if(string.byte(run, k + 1) == 0 and (c == 10 or c == 32)) then
			return k + 1
		end
	end
	local hi = string.byte(run, e)
	if(hi >= 216 and hi <= 219) then
		return e - 2
	end
	return e
end

function gUi_fnRichRun(segs, run)
	while(string.len(run) > 192) do
		local e = gUi_fnRichCut(run, 192)
		table.insert(segs, gUi_fnRichSeg(string.sub(run, 1, e)))
		run = string.sub(run, e + 1)
	end
	table.insert(segs, gUi_fnRichSeg(run))
end

function gUi_fnRich(text, src)
	local segs = {}
	local run = ""
	local n = string.len(src) - 2
	local i = 1
	while(i <= n) do
		local a = gUi_fnWideFind(src, "{\0", i)
		if(not a or a > n) then
			run = run .. string.sub(src, i, n)
			break
		end
		run = run .. string.sub(src, i, a - 1)
		local b = gUi_fnWideFind(src, "}\0", a + 2)
		if(not b or b > n) then
			break
		end
		local a2 = gUi_fnWideFind(src, "{\0", a + 2)
		while(a2 and a2 < b) do
			a = a2
			a2 = gUi_fnWideFind(src, "{\0", a + 2)
		end
		local name = gUi_fnMagicName(string.sub(src, a + 2, b - 1))
		local l, t, r, bt, aw, tex
		if(name and text and text.cp) then
			l, t, r, bt, aw, tex = ScriptCB_UiMagic(text.cp, name)
		end
		if(type(l) == "number") then
			gUi_fnRichRun(segs, run)
			run = ""
			table.insert(segs, { x = gUi_fnText(""), ic = true, nm = gUi_fnUStr(tex), il = l, it = t,
				iw = r - l, ih = bt - t, aw = aw })
		elseif(type(l) == "string") then
			run = run .. string.sub(l, 1, 2)
		elseif(l == nil) then
			run = run .. " \0"
		end
		i = b + 2
	end
	gUi_fnRichRun(segs, run)
	return segs
end

function gUi_fnUStr(str)
	return ScriptCB_tounicode(str)
end

function gUi_fnHold(obj, bHide)
	if(type(obj) ~= "table" or not obj.cp) then
		return
	end
	if(bHide) then
		if(not obj.bUiHide) then
			obj.bUiWant = IFObj_fnGetVis(obj)
			obj.bUiHide = 1
			ScriptCB_UiHold(obj.cp, obj.bUiWant and true or false)
			ScriptCB_IFObj_SetVis(obj.cp, nil)
		end
	elseif(obj.bUiHide) then
		obj.bUiHide = nil
		ScriptCB_UiHold(obj.cp, false)
		IFObj_fnSetVis(obj, obj.bUiWant)
		obj.bUiWant = nil
	end
end

function gUi_fnWant(obj)
	if(type(obj) ~= "table") then
		return nil
	end
	if(obj.bUiHide) then
		return obj.bUiWant
	end
	return IFObj_fnGetVis(obj)
end

function gUi_fnEnter(this, rml, name, bOff)
	this.bUi = nil
	if(gUi_bCapable and not bOff) then
		this.uiHandle = this.uiHandle or ScriptCB_UiOpen(rml, name)
		this.bUi = this.uiHandle and 1
	end
	if(this.bUi) then
		gUi_fnReadFrame()
		if(this.uiOwnsInput) then
			ScriptCB_UiOwnInput(this.uiHandle, true)
		end
	end
	return this.bUi
end

function gUi_fnFocus(this, id)
	if(this.uiHandle and id ~= this.uiFocused) then
		this.uiFocused = id
		ScriptCB_UiFocus(this.uiHandle, id)
	end
end

function gUi_fnViews(this)
	local bHide = this.bUi and true or nil
	if(not bHide and not this.bUiHeld) then
		return
	end
	this.bUiHeld = bHide
	local parts = this.uiParts(this)
	local i
	for i = 1, table.getn(parts) do
		gUi_fnHold(parts[i], bHide)
	end
	if(this.uiHandle) then
		ScriptCB_UiShow(this.uiHandle, bHide and true or false)
	end
end

function gUi_fnRefused(this)
	this.bUi = nil
	gUi_fnViews(this)
	ConsoleUi_fnPopupSync()
end

function gUi_fnExit(this)
	this.bUi = nil
	this.uiHover = nil
	this.uiFocused = nil
	gUi_fnViews(this)
	if(this.uiHandle) then
		ScriptCB_UiClose(this.uiHandle)
		this.uiHandle = nil
	end
end

function gUi_fnByte(v)
	v = tonumber(v) or 255
	if(v ~= v) then
		return 0
	end
	return math.max(0, math.min(255, math.floor(v)))
end

function gUi_fnInk(obj)
	local r, g, b
	if(type(obj) == "table" and obj.cp) then
		r, g, b = ScriptCB_IFObj_GetColor(obj.cp)
	elseif(type(obj) == "table") then
		r, g, b = obj.ColorR, obj.ColorG, obj.ColorB
	end
	r, g, b = gUi_fnByte(r), gUi_fnByte(g), gUi_fnByte(b)
	local t = type(obj) == "table" and obj.uiInk
	if(t) then
		r = math.floor(gUi_fnByte(t[1]) / 255 * r + 0.5)
		g = math.floor(gUi_fnByte(t[2]) / 255 * g + 0.5)
		b = math.floor(gUi_fnByte(t[3]) / 255 * b + 0.5)
	end
	r, g, b = gUi_fnByte(r), gUi_fnByte(g), gUi_fnByte(b)
	local k = r * 65536 + g * 256 + b
	local ink = gUi_tInk[k]
	if(not ink) then
		if(gUi_nInk >= 256) then
			gUi_tInk = {}
			gUi_nInk = 0
		end
		ink = gUi_fnUStr(string.format("#%02X%02X%02X", r, g, b))
		gUi_tInk[k] = ink
		gUi_nInk = gUi_nInk + 1
	end
	return ink
end

gUi_tInk = {}
gUi_nInk = 0

function ConsoleUi_fnLine(s)
	s = ConsoleUi_fnNoCr(s)
	local n = string.len(s)
	local z = 0
	if(n >= 2 and string.byte(s, n - 1) == 0 and string.byte(s, n) == 0) then
		z = 2
	end
	local e = n - z
	while(e >= 2 and string.byte(s, e - 1) == 10 and string.byte(s, e) == 0) do
		e = e - 2
	end
	return string.sub(s, 1, e) .. string.sub(s, n - z + 1)
end

function ConsoleUi_fnSmall(text)
	return (type(text) == "table" and text.uiFont == "gamefont_small") and true or false
end

function ConsoleUi_fnLay(this)
	return gUi_fnUStr(this.uiName)
end

function ConsoleUi_fnArt(text, oy)
	if(type(text) ~= "table" or not text.cp) then
		return nil
	end
	local _, ty = ScriptCB_IFObj_GetPos(text.cp)
	local _, y0, _, y1, tt = ScriptCB_UiFlashyBg(text.cp)
	if(not y0) then
		return nil
	end
	local _, sy = ConsoleUi_fnSnap(0, oy + (tonumber(ty) or 0))
	return sy + y0, y1 - y0, tt - y0
end

function ConsoleUi_fnVButtons(this, altFocus, bNoFocus)
	if(not this.bUi) then
		return
	end
	local h = this.uiHandle
	local layout = this.uiLayout
	local buttonlist = layout.buttonlist
	if(type(buttonlist) ~= "table" or type(this.buttons) ~= "table") then
		gUi_fnRefused(this)
		return
	end
	this.uiMenuList = this.uiMenuList or {}
	this.uiMenuTags = this.uiMenuTags or {}
	local list = this.uiMenuList
	local tags = this.uiMenuTags
	local title = layout.title and this.buttons._titlebar_
	local _, gy = ConsoleUi_fnSnapGroup(this.buttons)
	local top
	local n = 0
	local i
	if(not this.uiMenuFocusSet) then
		this.uiMenuFocusSet = 1
		for i = 1, table.getn(buttonlist) do
			this.uiFocusIds["vb_" .. buttonlist[i].tag] = gUi_fnMenuHover
		end
	end
	for i = 1, table.getn(buttonlist) do
		local entry = buttonlist[i]
		local button = this.buttons[entry.tag]
		tags[entry.tag] = nil
		if(button and not button.hidden) then
			n = n + 1
			tags[entry.tag] = 1
			local rec = list[n] or {}
			rec.id = gUi_fnUStr(entry.tag)
			if(this.uiBtnFonts) then
				rec.text = ConsoleUi_fnMagic(button.label, ConsoleUi_fnLine(gUi_fnWrapText(button.label)))
			else
				rec.text = ConsoleUi_fnLine(gUi_fnObjText(button.label))
			end
			rec.ink = gUi_fnInk(button.label)
			rec.small = ConsoleUi_fnSmall(button.label)
			rec.f = this.uiBtnFonts and ConsoleUi_tFonts[button.label.uiFont] or 0
			rec.gap = entry.yAdd or 0
			rec.dim = button.bDimmed and true or false
			local by = 0
			if(button.cp) then
				_, by = ScriptCB_IFObj_GetPos(button.cp)
			end
			_, by = ConsoleUi_fnSnap(0, gy + (tonumber(by) or 0))
			local at, ah, ap = ConsoleUi_fnArt(button.label, by)
			rec.h = ConsoleUi_fnDp(ah or tonumber(button.btnh) or 0)
			rec.pt = ConsoleUi_fnDp(ap or 0)
			if(n == 1 and at) then
				top = at - rec.gap
			end
			list[n] = rec
		end
	end
	for i = 1, n do
		local art = 2
		if(layout.nocreatebackground) then
			art = 0
		elseif(this.uiAddOnly) then
			art = (i == n) and 3 or 2
		elseif(layout.bAllSquareButtons) then
			art = 2
		elseif(n > 1 and i == 1 and not title) then
			art = 1
		elseif((n > 1 or title) and i == n) then
			art = 3
		end
		list[i].art = art
	end
	i = n + 1
	while(list[i]) do
		list[i] = nil
		i = i + 1
	end
	if(not ScriptCB_UiSetList(h, "vbuttons", list)) then
		gUi_fnRefused(this)
		return
	end
	local x = this.buttons.x
	if(type(x) ~= "number") then
		x = layout.bLeftJustifyButtons and 0 or (layout.width or 100) * -0.5
	end
	ScriptCB_UiSet(h, "lay", ConsoleUi_fnLay(this))
	ScriptCB_UiSet(h, "snap", math.floor(x + 0.5) ~= x)
	ScriptCB_UiSet(h, "vb_show", gUi_fnWant(this.buttons) and true or false)
	ScriptCB_UiSet(h, "vb_w", gUi_fnUStr(this.uiBtnFonts and (math.floor(tonumber(layout.width) or 0) .. "dp") or "auto"))
	ScriptCB_UiSet(h, "t_show", title and true or false)
	ScriptCB_UiSet(h, "t_text", title and ConsoleUi_fnLine(gUi_fnObjText(title)) or gUi_fnText(""))
	ScriptCB_UiSet(h, "t_small", ConsoleUi_fnSmall(title))
	local tt, th, tp = ConsoleUi_fnArt(title, gy)
	ScriptCB_UiSet(h, "t_h", ConsoleUi_fnDp(th or (title and title.uiTextH) or 0))
	ScriptCB_UiSet(h, "t_pt", ConsoleUi_fnDp(tp or 0))
	ScriptCB_UiSet(h, "t_gap", ConsoleUi_fnDp((tt and top) and (top - tt - th) or 0))
	ScriptCB_UiSet(h, "vb_t", ConsoleUi_fnDp(tt or top or 0))
	if(this.uiMenuCur ~= this.CurButton or not this.uiFocused) then
		local cur = this.CurButton
		local id = cur and tags[cur] and ("vb_" .. cur)
		this.uiMenuCur = cur
		this.uiMenuFocus = id
	end
	if(not bNoFocus) then
		gUi_fnFocus(this, this.uiMenuFocus or altFocus)
	end
end

function ConsoleUi_fnPrompt(this, key, c)
	local h = this.uiHandle
	local show = (type(c) == "table" and c.helpstr and gUi_fnWant(c)) and true or false
	local bIcon = show and c.icon and IFObj_fnGetVis(c.icon) and true or false
	ScriptCB_UiSet(h, key .. "_show", show)
	ScriptCB_UiSet(h, key .. "_ic", bIcon)
	ScriptCB_UiSet(h, key .. "_tex", gUi_fnUStr(bIcon and (c.promptTexture or c.promptIcon) or ""))
	ScriptCB_UiSet(h, key .. "_text", show and gUi_fnObjText(c.helpstr) or gUi_fnText(""))
	local x, y = 0, 0
	if(show) then
		x, y = ConsoleUi_fnSnapGroup(c)
	end
	local _, ty = ConsoleUi_fnObjRect(show and c.helpstr, x, y)
	local _, iy = ConsoleUi_fnObjRect(bIcon and c.icon, x, y)
	ScriptCB_UiSet(h, key .. "_ty", ConsoleUi_fnDp(ty))
	ScriptCB_UiSet(h, key .. "_iy", ConsoleUi_fnDp(iy))
	ConsoleUi_fnFontOf(h, key, show and c.helpstr)
end

function ConsoleUi_fnFontOf(h, key, obj)
	local font = type(obj) == "table" and obj.uiFont or "gamefont_small"
	ScriptCB_UiSet(h, key .. "_f", ConsoleUi_fnScaleX(type(obj) == "table" and obj or nil))
	ScriptCB_UiSet(h, key .. "_z", gUi_fnUStr("var(--" .. font .. ")"))
end

function ConsoleUi_fnPrompts(this)
	if(not this.bUi) then
		return
	end
	ConsoleUi_fnPrompt(this, "pb", this.Helptext_Back)
	ConsoleUi_fnPrompt(this, "pa", this.Helptext_Accept)
end

function gUi_fnMenuPick(this, tag)
	if(gCurPopup or type(tag) ~= "string" or not (this.uiMenuTags and this.uiMenuTags[tag])) then
		return nil
	end
	gUi_fnButton(this.buttons[tag])
	return this.CurButton == tag
end

function gUi_fnMenuPress(this, id, tag)
	if(gUi_fnMenuPick(this, tag)) then
		this:Input_Accept()
	end
end

function gUi_fnMenuHover(this, id)
	local before = this.CurButton
	local _, _, tag = string.find(id or "", "^vb_(.+)$")
	if(gUi_fnMenuPick(this, tag) and before ~= tag) then
		ScriptCB_SndPlaySound("shell_select_change")
	end
end

gUi_tMenuCalls = { vb = gUi_fnMenuPress }

function gUi_fnMenuMouse(this, x, y)
	if(not this.bUi) then
		gIFShellScreenTemplate_fnHandleMouse(this, x, y)
		return
	end
	this.uiMouseX = x
	this.uiMouseY = y
	if(not this.uiHover and not gCurPopup) then
		SetCurButton(nil, this)
	end
end

function gUi_fnOnEvent(this, event, id, fx, fy, arg5, arg6)
	if(not gUi_bCapable) then
		return
	end
	if(event == "call") then
		local fn = this.uiCalls and this.uiCalls[arg5]
		if(type(fn) == "function") then
			fn(this, id, arg6)
		end
		return
	elseif(event == "change") then
		local fn = this.uiChange and this.uiChange[id]
		if(type(fn) == "function") then
			fn(this, arg6, fx, arg5)
		end
		return
	elseif(event == "animationend" or event == "transitionend") then
		local fn = this.uiAnimEnd and this.uiAnimEnd[id]
		if(type(fn) == "function") then
			fn(this, id)
		end
		return
	end
	if(event == "mouseout") then
		if(this.uiHover == id) then
			this.uiHover = nil
			if(this.uiMouseX and this.HandleMouse and this == gCurScreenTable and not gCurPopup) then
				this:HandleMouse(this.uiMouseX, this.uiMouseY)
			end
		end
	elseif(event ~= "mouseover" and event ~= "mousemove") then
		return
	elseif(id ~= "") then
		this.uiHover = id
		this.uiHoverX = fx
		this.uiHoverY = fy
		local fn = event == "mouseover" and this.uiFocusIds and this.uiFocusIds[id]
		if(type(fn) == "function") then
			fn(this, id)
		elseif(event == "mousemove" and type(this.uiMove) == "function") then
			this.uiMove(this, id)
		end
	elseif(event == "mousemove") then
		this.uiHover = nil
	end
end

ConsoleUi_Screens = {}

function ConsoleUi_fnAttach(t, name, d)
	local layout = d.layout and d.layout(t)
	if(d.layout and type(layout) ~= "table") then
		print("ConsoleUi " .. name .. " has no layout, using the engine screen")
		return
	end
	t.uiName = name
	t.uiLayout = layout
	t.uiParts = d.parts
	t.uiCalls = d.calls
	t.uiChange = d.change
	t.uiFocusIds = d.focusIds or {}
	t.uiMove = d.move
	t.uiAddOnly = d.addOnly
	if(d.ownsInput) then
		t.uiOwnsInput = 1
	end
	if(d.mouse) then
		t.HandleMouse = d.mouse
	end
	local fnEnter = t.Enter
	t.Enter = function(this, bFwd)
		if(fnEnter) then
			fnEnter(this, bFwd)
		end
		gUi_fnEnter(this, d.rml, name)
		if(this.bUi and d.open) then
			d.open(this)
		end
		gUi_fnViews(this)
		if(this.bUi and d.sync) then
			d.sync(this)
		end
		local popup = this.bUi and ConsoleUi_fnPopupShown()
		if(popup and not popup.bUiMirror) then
			ConsoleUi_fnPopupAttach(popup)
		end
	end
	local fnExit = t.Exit
	t.Exit = function(this, bFwd)
		if(fnExit) then
			fnExit(this, bFwd)
		end
		gUi_fnExit(this)
	end
	local fnUpdate = t.Update
	t.Update = function(this, fDt)
		if(fnUpdate) then
			fnUpdate(this, fDt)
		end
		if(this.bUi and d.sync) then
			d.sync(this)
		end
		if(this.bUi) then
			ConsoleUi_fnPopupSync()
		end
	end
end

function ConsoleUi_fnMenuSync(this)
	ConsoleUi_fnPrompts(this)
	ConsoleUi_fnVButtons(this)
end

function ConsoleUi_fnMenuParts(this)
	local parts = {}
	local all = { "buttons", "Helptext_Back", "Helptext_Accept" }
	local i
	for i = 1, 3 do
		if(type(this[all[i]]) == "table") then
			table.insert(parts, this[all[i]])
		end
	end
	return parts
end

function ConsoleUi_fnMenuOpen(this)
	local h = this.uiHandle
	local u = gUi_fnText("")
	ScriptCB_UiSet(h, "vb_w", gUi_fnUStr("auto"))
	ScriptCB_UiSet(h, "vb_ml", gUi_fnUStr("0dp"))
	ScriptCB_UiSet(h, "lg_w", gUi_fnUStr("0dp"))
	ScriptCB_UiSet(h, "lg_show", false)
	ScriptCB_UiSet(h, "gh_show", false)
	ScriptCB_UiSet(h, "gh_text", u)
	ScriptCB_UiSet(h, "gh_ink", gUi_fnUStr("#FFFFFF"))
	ScriptCB_UiSet(h, "gh_f", 0)
	ScriptCB_UiSet(h, "gsl_show", false)
	ScriptCB_UiSet(h, "gsr_show", false)
	if(not ScriptCB_UiSetList(h, "lglabels", {})) then
		gUi_fnRefused(this)
	end
end

function ConsoleUi_fnMenuScreen(layoutName)
	return {
		rml = "ps2_menu.rml",
		layout = function(this)
			return _G[layoutName]
		end,
		parts = ConsoleUi_fnMenuParts,
		calls = gUi_tMenuCalls,
		mouse = gUi_fnMenuMouse,
		ownsInput = 1,
		open = ConsoleUi_fnMenuOpen,
		sync = ConsoleUi_fnMenuSync,
	}
end

function ConsoleUi_fnMpgsLoginOpen(this)
	this.uiBtnFonts = 1
	ConsoleUi_fnMenuOpen(this)
end

function ConsoleUi_fnMpgsLoginSync(this)
	if(not this.bUi) then
		return
	end
	local h = this.uiHandle
	local lbl = this.buttonlabels
	local buttonlist = this.uiLayout.buttonlist
	if(type(lbl) ~= "table" or type(buttonlist) ~= "table" or type(this.buttons) ~= "table") then
		gUi_fnRefused(this)
		return
	end
	this.uiLabels = this.uiLabels or {}
	local list = this.uiLabels
	local n = 0
	local lw = 0
	local i
	for i = 1, table.getn(buttonlist) do
		local button = this.buttons[buttonlist[i].tag]
		if(button and not button.hidden) then
			local t = lbl[buttonlist[i].tag]
			if(t and t.cp) then
				lw = math.max(lw, -(ScriptCB_IFObj_GetPos(t.cp) or 0))
			end
			local bVis = t and IFObj_fnGetVis(t)
			n = n + 1
			local rec = list[n] or {}
			rec.text = bVis and ConsoleUi_fnLine(gUi_fnWrapText(t)) or gUi_fnText("")
			rec.f = t and ConsoleUi_tFonts[t.uiFont] or 3
			rec.ink = gUi_fnInk(t)
			list[n] = rec
		end
	end
	i = n + 1
	while(list[i]) do
		list[i] = nil
		i = i + 1
	end
	ScriptCB_UiSet(h, "lg_show", gUi_fnWant(lbl) and true or false)
	local w = ScriptCB_GetSafeScreenInfo()
	ScriptCB_UiSet(h, "lg_w", gUi_fnUStr(math.floor(lw + 0.5) .. "dp"))
	ScriptCB_UiSet(h, "vb_ml", gUi_fnUStr(math.floor(w - (tonumber(this.uiLayout.width) or w) + 0.5) .. "dp"))
	if(not ScriptCB_UiSetList(h, "lglabels", list)) then
		gUi_fnRefused(this)
		return
	end
	local gh = this.Helptext_Gamespy
	local bGh = gUi_fnWant(gh) and true or false
	ScriptCB_UiSet(h, "gh_show", bGh)
	ScriptCB_UiSet(h, "gh_text", bGh and ConsoleUi_fnLine(gUi_fnWrapText(gh)) or gUi_fnText(""))
	ScriptCB_UiSet(h, "gh_ink", gUi_fnInk(gh))
	ScriptCB_UiSet(h, "gh_f", ConsoleUi_tFonts[type(gh) == "table" and gh.uiFont] or 3)
	ScriptCB_UiSet(h, "gsl_show", gUi_fnWant(this.Gamespy_IconL) and true or false)
	ScriptCB_UiSet(h, "gsr_show", gUi_fnWant(this.Gamespy_IconR) and true or false)
	ConsoleUi_fnMenuSync(this)
end

ConsoleUi_Screens.ifs_main = ConsoleUi_fnMenuScreen("ifsmain_vbutton_layout")
ConsoleUi_Screens.ifs_opt_top = ConsoleUi_fnMenuScreen("ifs_opt_top_vbutton_layout")
ConsoleUi_Screens.ifs_sp = ConsoleUi_fnMenuScreen("ifs_sp_vbutton_layout")
ConsoleUi_Screens.ifs_sp_era = ConsoleUi_fnMenuScreen("ifs_campaigns_vbutton_layout")
ConsoleUi_Screens.ifs_sp_campaign = ConsoleUi_fnMenuScreen("ifs_sp_campaign_vbutton_layout")
ConsoleUi_Screens.ifs_difficulty = ConsoleUi_fnMenuScreen("ifs_difficulty_vbutton_layout")
ConsoleUi_Screens.ifs_instant_options_overview = ConsoleUi_fnMenuScreen("ifs_ioo_OptionButton_layout")
ConsoleUi_Screens.ifs_campaign_menu = ConsoleUi_fnMenuScreen("ifscampaignmenu_vbutton_layout")
ConsoleUi_Screens.ifs_freeform_menu = ConsoleUi_fnMenuScreen("ifsfreeformmenu_vbutton_layout")
ConsoleUi_Screens.ifs_freeform_battle_mode = ConsoleUi_fnMenuScreen("ifs_freeform_battle_vbutton_layout")
ConsoleUi_Screens.ifs_freeform_cheat = ConsoleUi_fnMenuScreen("ifsfreeformcheat_vbutton_layout")
ConsoleUi_Screens.ifs_freeform_pickscenario = ConsoleUi_fnMenuScreen("ifs_freeform_pickscenario_vbutton_layout")
ConsoleUi_Screens.ifs_freeform_rise_newload = ConsoleUi_fnMenuScreen("ifs_freeform_rise_newload_vbutton_layout")
ConsoleUi_Screens.ifs_mp = ConsoleUi_fnMenuScreen("ifs_mp_vbutton_layout")
ConsoleUi_Screens.ifs_mp_main = ConsoleUi_fnMenuScreen("ifs_mp_main_vbutton_layout")
ConsoleUi_Screens.ifs_opt_contmode = ConsoleUi_fnMenuScreen("ifs_opt_controlmode_vbutton_layout")
ConsoleUi_Screens.ifs_tutorials = ConsoleUi_fnMenuScreen("ifs_tutorials_vbutton_layout")
ConsoleUi_Screens.ifs_unlockables = ConsoleUi_fnMenuScreen("ifs_unlockables_vbutton_layout")

function ConsoleUi_fnPath(obj, path)
	local k
	for k in string.gfind(path, "[^%.]+") do
		obj = type(obj) == "table" and obj[k] or nil
	end
	return obj
end

function ConsoleUi_fnPartsOf(all)
	return function(this)
		local parts = {}
		local i
		for i = 1, table.getn(all) do
			local obj = ConsoleUi_fnPath(this, all[i])
			if(type(obj) == "table") then
				table.insert(parts, obj)
			end
		end
		return parts
	end
end

ConsoleUi_Screens.ifs_mpgs_login = {
	rml = "ps2_menu.rml",
	layout = function(this)
		return ifs_mpgs_login_vbutton_layout
	end,
	parts = ConsoleUi_fnPartsOf({ "buttonlabels", "buttons", "Helptext_Gamespy", "Gamespy_IconL", "Gamespy_IconR",
		"Helptext_Back", "Helptext_Accept" }),
	calls = gUi_tMenuCalls,
	mouse = gUi_fnMenuMouse,
	ownsInput = 1,
	open = ConsoleUi_fnMpgsLoginOpen,
	sync = ConsoleUi_fnMpgsLoginSync,
}

function ConsoleUi_fnTextSlot(h, key, obj)
	local show = gUi_fnWant(obj) and true or false
	ScriptCB_UiSet(h, key .. "_show", show)
	ScriptCB_UiSet(h, key .. "_text", show and ConsoleUi_fnLine(gUi_fnWrapText(obj)) or gUi_fnText(""))
	ScriptCB_UiSet(h, key .. "_ink", gUi_fnInk(obj))
	ConsoleUi_fnFontOf(h, key, show and obj)
end

function ConsoleUi_fnUnlockSync(this)
	if(not this.bUi) then
		return
	end
	local h = this.uiHandle
	local box = this.box
	ScriptCB_UiSet(h, "di_show", gUi_fnWant(this.dnasImg) and true or false)
	ConsoleUi_fnTextSlot(h, "tm", this.dnasTM)
	ConsoleUi_fnTextSlot(h, "er", this.errorText)
	ScriptCB_UiSet(h, "bx_show", gUi_fnWant(box) and true or false)
	if(box) then
		local _, _, rl, rt = ConsoleUi_fnWinGeo(h, "ub", box)
		ScriptCB_UiSet(h, "ub_rl", ConsoleUi_fnDp(rl))
		ScriptCB_UiSet(h, "ub_rt", ConsoleUi_fnDp(rt))
	end
	ScriptCB_UiSet(h, "ub_on", box and true or false)
	ConsoleUi_fnTextSlot(h, "bt", box and box.titleBarElement)
	ConsoleUi_fnTextSlot(h, "st", box and box.subtitle)
	ConsoleUi_fnTextSlot(h, "bd", box and box.body)
	ConsoleUi_fnPrompts(this)
	if(this.uiLayout) then
		ConsoleUi_fnVButtons(this)
		return
	end
	ScriptCB_UiSet(h, "lay", gUi_fnUStr(this.uiName))
	ScriptCB_UiSet(h, "snap", false)
	ScriptCB_UiSet(h, "vb_show", false)
	ScriptCB_UiSet(h, "t_show", false)
	ScriptCB_UiSet(h, "t_text", gUi_fnText(""))
	ScriptCB_UiSet(h, "t_small", false)
	if(not ScriptCB_UiSetList(h, "vbuttons", {})) then
		gUi_fnRefused(this)
	end
end

function ConsoleUi_fnUnlockScreen(all, layoutName)
	local d = {
		rml = "ps2_unlock.rml",
		parts = ConsoleUi_fnPartsOf(all),
		sync = ConsoleUi_fnUnlockSync,
	}
	if(layoutName) then
		d.layout = function(this)
			return _G[layoutName]
		end
		d.calls = gUi_tMenuCalls
		d.mouse = gUi_fnMenuMouse
		d.ownsInput = 1
	end
	return d
end

ConsoleUi_Screens.ifs_mpps2_dnas = ConsoleUi_fnUnlockScreen({ "dnasImg", "dnasTM", "errorText", "buttons" }, "ifs_mpps2_dnas_button_layout")
ConsoleUi_Screens.ifs_mpps2_patch = ConsoleUi_fnUnlockScreen({ "errorText" })
ConsoleUi_Screens.ifs_viewtutorial = ConsoleUi_fnUnlockScreen({ "Helptext_Back", "Helptext_Accept" })
ConsoleUi_Screens.ifs_viewunlockable = ConsoleUi_Screens.ifs_viewtutorial
ConsoleUi_Screens.ifs_dounlock = ConsoleUi_fnUnlockScreen({ "box", "Helptext_Back", "Helptext_Accept" })

ConsoleUi_tFonts = { gamefont_large = 1, gamefont_medium = 2, gamefont_small = 3, gamefont_tiny = 4 }

function ConsoleUi_fnBootOpen(this)
	local h = this.uiHandle
	local black = gUi_fnUStr("opaque_black")
	ScriptCB_UiSet(h, "lay", gUi_fnUStr(this.uiName))
	ScriptCB_UiSet(h, "a_tex", black)
	ScriptCB_UiSet(h, "a_in", false)
	ScriptCB_UiSet(h, "b_tex", black)
	ScriptCB_UiSet(h, "b_in", false)
	this.uiLegalPage = nil
	this.uiLegalKey = nil
end

function ConsoleUi_fnLegalPage(this)
	local image = this.ShowTexture2
	local page = this.iOnPage
	local entry = page and gLegalScreenList[page]
	local tex = entry and gUi_fnWant(image) and (image.fEndAlpha or 1) > 0 and entry.texture
	local key = tostring(page) .. (this.SkippedMovie and "s" or "")
	if(key == this.uiLegalPage) then
		return
	end
	this.uiLegalPage = key
	local h = this.uiHandle
	if(this.uiLegalKey) then
		ScriptCB_UiSet(h, this.uiLegalKey .. "_in", false)
	end
	if(not tex) then
		this.uiLegalKey = nil
		return
	end
	this.uiLegalKey = (this.uiLegalLast == "a") and "b" or "a"
	this.uiLegalLast = this.uiLegalKey
	ScriptCB_UiSet(h, this.uiLegalKey .. "_tex", gUi_fnUStr(tex))
	ScriptCB_UiSet(h, this.uiLegalKey .. "_in", true)
end

function ConsoleUi_fnBootSync(this)
	if(not this.bUi) then
		return
	end
	local h = this.uiHandle
	ScriptCB_UiSet(h, "lo_show", gUi_fnWant(this.logo_temp) and true or false)
	ConsoleUi_fnTextSlot(h, "t", this.title)
	ScriptCB_UiSet(h, "t_a", ConsoleUi_fnAlpha(this.title))
	if(this.ShowTexture2) then
		ConsoleUi_fnLegalPage(this)
	end
end

function ConsoleUi_fnBootScreen(all)
	return {
		rml = "ps2_boot.rml",
		parts = ConsoleUi_fnPartsOf(all),
		open = ConsoleUi_fnBootOpen,
		sync = ConsoleUi_fnBootSync,
	}
end

ConsoleUi_Screens.ifs_boot = ConsoleUi_fnBootScreen({ "title" })
ConsoleUi_Screens.ifs_legal = ConsoleUi_fnBootScreen({ "ShowTexture2" })
ConsoleUi_Screens.ifs_start = ConsoleUi_fnBootScreen({ "logo_temp", "title" })
ConsoleUi_Screens.ifs_attract = ConsoleUi_fnBootScreen({ "title" })

function ConsoleUi_fnTextOpen(this)
	local h = this.uiHandle
	local u = gUi_fnText("")
	local white = gUi_fnUStr("#FFFFFF")
	local i, k
	ScriptCB_UiSet(h, "lay", gUi_fnUStr(this.uiName))
	ScriptCB_UiSetList(h, "e1_lines", {})
	ScriptCB_UiSetList(h, "e2_lines", {})
	for _, k in ipairs({ "e1", "e2", "fc", "fh" }) do
		ScriptCB_UiSet(h, k .. "_show", false)
		ScriptCB_UiSet(h, k .. "_text", u)
		ScriptCB_UiSet(h, k .. "_ink", white)
	end
	for _, k in ipairs({ "pb", "pa", "pm", "pn" }) do
		ScriptCB_UiSet(h, k .. "_show", false)
		ScriptCB_UiSet(h, k .. "_ic", false)
		ScriptCB_UiSet(h, k .. "_tex", u)
		ScriptCB_UiSet(h, k .. "_text", u)
	end
	ScriptCB_UiSet(h, "cr_show", false)
	ScriptCB_UiSet(h, "anim", u)
	for i = 1, 4 do
		ScriptCB_UiSetList(h, "cl" .. i, {})
	end
	ScriptCB_UiSetList(h, "ft", {})
end

function ConsoleUi_fnTextPrompts(this)
	ConsoleUi_fnPrompts(this)
	ConsoleUi_fnPrompt(this, "pm", this.Helptext_Misc)
	ConsoleUi_fnPrompt(this, "pn", this.Helptext_Misc2)
end

function ConsoleUi_fnSplitLines(s)
	local n = string.len(s)
	local z = 0
	if(n >= 2 and string.byte(s, n - 1) == 0 and string.byte(s, n) == 0) then
		z = 2
	end
	local tail = string.sub(s, n - z + 1)
	local body = string.sub(s, 1, n - z)
	local out = {}
	local i = 1
	while(true) do
		local p = gUi_fnWideFind(body, "\n\0", i)
		local piece = string.sub(body, i, (p or string.len(body) + 1) - 1)
		if(piece == "") then
			piece = " \0"
		end
		table.insert(out, { t = piece .. tail })
		if(not p) then
			break
		end
		i = p + 2
	end
	return out
end

function ConsoleUi_fnLinesSlot(h, key, obj)
	local show = gUi_fnWant(obj) and true or false
	ScriptCB_UiSet(h, key .. "_show", show)
	ScriptCB_UiSetList(h, key .. "_lines", show and ConsoleUi_fnSplitLines(ConsoleUi_fnLine(gUi_fnWrapText(obj))) or {})
	ScriptCB_UiSet(h, key .. "_ink", gUi_fnInk(obj))
end

function ConsoleUi_fnEulaSync(this)
	if(not this.bUi) then
		return
	end
	local h = this.uiHandle
	ConsoleUi_fnLinesSlot(h, "e1", ConsoleUi_fnPath(this, "eulaBox.eulaText"))
	ConsoleUi_fnLinesSlot(h, "e2", ConsoleUi_fnPath(this, "eulaBox.eulaText2"))
	local box = this.eulaBox
	local bx, by = 0, 0
	if(type(box) == "table" and box.cp) then
		bx, by = ConsoleUi_fnSnapGroup(box)
	end
	local _, t1 = ConsoleUi_fnObjRect(box and box.eulaText, bx, by)
	local _, t2 = ConsoleUi_fnObjRect(box and box.eulaText2, bx, by)
	ScriptCB_UiSet(h, "e1_y", ConsoleUi_fnDp(t1))
	ScriptCB_UiSet(h, "e2_y", ConsoleUi_fnDp(t2))
	ConsoleUi_fnTextPrompts(this)
end

ConsoleUi_tFontRows = { "TestString", "TestCaps", "TestLower", "TestNumbers", "TestPunctuation", "TestOther" }

function ConsoleUi_fnFontSync(this)
	if(not this.bUi) then
		return
	end
	local h = this.uiHandle
	this.uiFt = this.uiFt or {}
	local i
	for i = 1, table.getn(ConsoleUi_tFontRows) do
		local obj = this[ConsoleUi_tFontRows[i]]
		local r = this.uiFt[i] or {}
		r.id = gUi_fnUStr(ConsoleUi_tFontRows[i])
		r.show = gUi_fnWant(obj) and true or false
		r.t = ConsoleUi_fnLine(gUi_fnWrapText(obj))
		r.f = ConsoleUi_tFonts[type(obj) == "table" and obj.uiFont] or 3
		r.ink = gUi_fnInk(obj)
		this.uiFt[i] = r
	end
	ConsoleUi_fnTextSlot(h, "fc", this.CurFont)
	ConsoleUi_fnTextSlot(h, "fh", this.Help)
	ConsoleUi_fnTextPrompts(this)
	if(not ScriptCB_UiSetList(h, "ft", this.uiFt)) then
		gUi_fnRefused(this)
	end
end

ConsoleUi_iCreditLists = 4

function ConsoleUi_fnCreditLines(this)
	local h = this.uiHandle
	local line = this.Lines.l1
	local bIsPS2 = (gPlatformStr == "PS2")
	local bIsXBox = (gPlatformStr == "XBox")
	local bIsPC = (gPlatformStr == "PC")
	local lists = { {} }
	local i
	for i = 1, table.getn(CreditLines) do
		local entry = CreditLines[i]
		if(not ((bIsPS2 and entry.bNoPS2) or (bIsXBox and entry.bNoXBox) or (bIsPC and entry.bNoPC))) then
			local list = lists[table.getn(lists)]
			if(table.getn(list) >= gUi_iMaxRecords) then
				if(table.getn(lists) >= ConsoleUi_iCreditLists) then
					print("ConsoleUi " .. this.uiName .. " credits over " .. ConsoleUi_iCreditLists * gUi_iMaxRecords ..
						" lines, using the engine screen")
					return nil
				end
				list = {}
				table.insert(lists, list)
			end
			local font = entry.font or CreditsDefaults.font
			local str = entry.str or CreditsDefaults.str
			local text = gUi_fnText("")
			if(str ~= "") then
				IFText_fnSetFont(line, font)
				IFText_fnSetString(line, str)
				text = gUi_fnWrapText(line, gUi_fnText(str))
			end
			table.insert(list, {
				t = text,
				f = ConsoleUi_tFonts[font] or 3,
				y = ((entry.ColorB or CreditsDefaults.ColorB) == 0),
				g = entry.ySpacing or CreditsDefaults.ySpacing,
			})
		end
	end
	for i = 1, ConsoleUi_iCreditLists do
		if(not ScriptCB_UiSetList(h, "cl" .. i, lists[i] or {})) then
			return nil
		end
	end
	return ScriptCB_UiHeight(h, "cr_lines")
end

function ConsoleUi_fnCreditOpen(this)
	ConsoleUi_fnTextOpen(this)
	local h = this.uiHandle
	ScriptCB_UiSet(h, "cr_show", true)
	local fHeight = ConsoleUi_fnCreditLines(this)
	ifs_credits_fnSetAllLines(this)
	if(not fHeight or fHeight <= 0) then
		gUi_fnRefused(this)
		return
	end
	ScriptCB_UiSet(h, "anim", gUi_fnUStr(string.format("%.4fs 1 credits-roll", fHeight / CreditsDefaults.ySpeed)))
end

function ConsoleUi_fnCreditSync(this)
	if(not this.bUi) then
		return
	end
	ConsoleUi_fnTextPrompts(this)
end

ConsoleUi_Screens.ifs_mpps2_eula = {
	rml = "ps2_text.rml",
	parts = ConsoleUi_fnPartsOf({ "eulaBox.eulaText", "eulaBox.eulaText2", "Helptext_Back", "Helptext_Accept" }),
	open = ConsoleUi_fnTextOpen,
	sync = ConsoleUi_fnEulaSync,
}

ConsoleUi_Screens.ifs_credits = {
	rml = "ps2_text.rml",
	parts = ConsoleUi_fnPartsOf({ "Lines", "Helptext_Back" }),
	open = ConsoleUi_fnCreditOpen,
	sync = ConsoleUi_fnCreditSync,
}

ConsoleUi_Screens.ifs_fonttest = {
	rml = "ps2_text.rml",
	parts = ConsoleUi_fnPartsOf({ "TestString", "TestCaps", "TestLower", "TestNumbers", "TestPunctuation", "TestOther",
		"CurFont", "Help", "Helptext_Misc", "Helptext_Misc2", "Helptext_Back" }),
	open = ConsoleUi_fnTextOpen,
	sync = ConsoleUi_fnFontSync,
}

function ConsoleUi_fnMagic(text, src)
	local run = ""
	local n = string.len(src) - 2
	local i = 1
	while(i <= n) do
		local a = gUi_fnWideFind(src, "{\0", i)
		if(not a or a > n) then
			run = run .. string.sub(src, i, n)
			break
		end
		run = run .. string.sub(src, i, a - 1)
		local b = gUi_fnWideFind(src, "}\0", a + 2)
		if(not b or b > n) then
			break
		end
		local a2 = gUi_fnWideFind(src, "{\0", a + 2)
		while(a2 and a2 < b) do
			a = a2
			a2 = gUi_fnWideFind(src, "{\0", a + 2)
		end
		local name = gUi_fnMagicName(string.sub(src, a + 2, b - 1))
		local l, t, r, bt, aw, tex, ch
		if(name and text and text.cp) then
			l, t, r, bt, aw, tex, ch = ScriptCB_UiMagic(text.cp, name)
		end
		if(type(l) == "number") then
			run = run .. string.sub(ch or " \0", 1, 2)
		elseif(type(l) == "string") then
			run = run .. string.sub(l, 1, 2)
		elseif(l == nil) then
			run = run .. " \0"
		end
		i = b + 2
	end
	return ConsoleUi_fnNoCr(run) .. "\0\0"
end

function ConsoleUi_fnNoCr(s)
	local out = {}
	local i
	for i = 1, string.len(s) - 1, 2 do
		if(string.byte(s, i) ~= 13 or string.byte(s, i + 1) ~= 0) then
			table.insert(out, string.sub(s, i, i + 1))
		end
	end
	return table.concat(out)
end

function gUi_fnListHit(lb, idx)
	if(not lb or not lb.Contents or not idx) then
		return
	end
	local layout = lb.Layout
	if(idx < 1 or idx > table.getn(lb.Contents)) then
		return
	end
	local first = layout.FirstShownIdx or 1
	if(idx < first) then
		layout.FirstShownIdx = idx
	elseif(idx >= first + layout.showcount) then
		layout.FirstShownIdx = idx - layout.showcount + 1
	end
	HandleMouse_Listbox_Apply(lb, idx)
end

function ConsoleUi_fnListMouse(this, x, y)
	if(not this.bUi) then
		gIFShellScreenTemplate_fnHandleMouse(this, x, y)
		return
	end
	this.uiMouseX = x
	this.uiMouseY = y
	if(not this.uiHover) then
		this.uiMouseOff = 1
	end
end

function ConsoleUi_fnListMouseOff(this)
	if(not this.uiMouseOff) then
		return
	end
	this.uiMouseOff = nil
	if(this.uiHover or gCurPopup) then
		return
	end
	local entryList = gMouseListBox
	gMouseListBox = nil
	gMouseOverHorz = nil
	gbWantMousedownEvents = nil
	SetCurButton(nil, this)
	if(entryList and entryList.Layout.CursorIdx) then
		entryList.Layout.CursorIdx = nil
		ListManager_fnFillContents(entryList, entryList.Contents, entryList.Layout)
	end
end

function ConsoleUi_fnRowSlider(slot)
	local slider = type(slot) == "table" and slot.slider
	return (type(slider) == "table" and slider.type == "hslider") and slider or nil
end

function ConsoleUi_fnListHover(this, id, bMoved)
	local _, _, kind, n = string.find(id or "", "^l([ih])_(%d+)$")
	return ConsoleUi_fnListHoverOf(this, this.listbox, this, kind, tonumber(n), bMoved)
end

function ConsoleUi_fnListHoverOf(this, lb, st, kind, n, bMoved)
	if(gCurPopup or not n or not lb or not lb.Contents or not lb.Contents[n] or not gUi_fnWant(lb)) then
		return
	end
	if(not bMoved and st.uiListHitFirst and lb.Layout.FirstShownIdx ~= st.uiListHitFirst) then
		return
	end
	local beforeHorz = gMouseOverHorz
	gMouseOverHorz = nil
	gbWantMousedownEvents = nil
	gUi_fnListHit(lb, n)
	st.uiListHitFirst = lb.Layout.FirstShownIdx
	if(kind == "h") then
		local slider = ConsoleUi_fnRowSlider(lb[n - (lb.Layout.FirstShownIdx or 1) + 1])
		if(slider and gUi_fnWant(slider)) then
			HandleMouse_HSlider_Apply(slider, this.uiHoverX, this.uiHoverY)
			if(not beforeHorz) then
				ScriptCB_SndPlaySound("shell_select_change")
			end
		end
	end
	return 1
end

function ConsoleUi_fnListMove(this, id)
	ConsoleUi_fnListHover(this, id, 1)
end

ConsoleUi_tSndTags = { "master", "music", "sfx", "voice", "battlevoice", "output" }

function ConsoleUi_fnListOpen(this)
	local h = this.uiHandle
	local u = gUi_fnText("")
	local i
	this.uiListFirst = nil
	this.uiListHitFirst = nil
	ScriptCB_UiSet(h, "lay", ConsoleUi_fnLay(this))
	ScriptCB_UiSet(h, "lw_show", false)
	ScriptCB_UiSet(h, "lg_on", false)
	ScriptCB_UiSet(h, "iw_on", false)
	ScriptCB_UiSet(h, "lg_p", gUi_fnUStr("0dp"))
	ScriptCB_UiSet(h, "lg_ch", gUi_fnUStr("0dp"))
	ScriptCB_UiSet(h, "lt_show", false)
	ScriptCB_UiSet(h, "lt_text", u)
	ScriptCB_UiSet(h, "lt_ink", gUi_fnUStr("#FFFFFF"))
	ScriptCB_UiSet(h, "m_top", false)
	ScriptCB_UiSet(h, "m_bot", false)
	ScriptCB_UiSet(h, "snd_show", false)
	ScriptCB_UiSet(h, "st_show", false)
	ScriptCB_UiSet(h, "st_text", u)
	ScriptCB_UiSet(h, "st_ink", gUi_fnUStr("#FFFFFF"))
	ScriptCB_UiSet(h, "vmax", 10)
	for i = 1, table.getn(ConsoleUi_tSndTags) do
		local tag = ConsoleUi_tSndTags[i]
		ScriptCB_UiSet(h, "r_" .. tag, false)
		ScriptCB_UiSet(h, "l_" .. tag, u)
		ScriptCB_UiSet(h, "v_" .. tag, u)
		ScriptCB_UiSet(h, "i_" .. tag, gUi_fnUStr("#FFFFFF"))
		ScriptCB_UiSet(h, "c_" .. tag, false)
		ScriptCB_UiSet(h, "a_" .. tag, 1)
		if(i <= 5) then
			ScriptCB_UiSet(h, "vol_" .. tag, 0)
			ScriptCB_UiSet(h, "o_" .. tag, 1)
		end
	end
	ScriptCB_UiSetList(h, "rows", {})
	ScriptCB_UiSetList(h, "slots", {})
	ScriptCB_UiSet(h, "ctl_show", false)
	ScriptCB_UiSet(h, "ctl_a", 1)
	ScriptCB_UiSet(h, "cc_on", false)
	ScriptCB_UiSetList(h, "ctl", {})
	local p
	for _, p in ipairs({ "pb", "pa", "pr" }) do
		ScriptCB_UiSet(h, p .. "_show", false)
		ScriptCB_UiSet(h, p .. "_ic", false)
		ScriptCB_UiSet(h, p .. "_tex", u)
		ScriptCB_UiSet(h, p .. "_text", u)
	end
	ScriptCB_UiSet(h, "lw_a", 1)
	ScriptCB_UiSet(h, "iw_a", 1)
	ScriptCB_UiSet(h, "gt_x", gUi_fnUStr("0dp"))
	ScriptCB_UiSet(h, "gn_x", gUi_fnUStr("0dp"))
	if(not ConsoleUi_fnBlankKeys(h, ConsoleUi_tColShows, ConsoleUi_tColTexts,
		{ "crows", "cicons", "vbuttons", "cs1", "cs2", "cm1", "cm2" })) then
		gUi_fnRefused(this)
	end
end

ConsoleUi_tColShows = { "col_show", "iw_show", "gsl_show", "gsr_show", "vb_show", "snap", "t_small", "cs_show", "cb_show",
	"w1_show", "w2_show", "w3_show" }
ConsoleUi_tColTexts = { "it", "hd1", "hd2", "hd3", "hd4", "hd5", "if1", "if2", "if3", "if4", "if5", "if6", "if7", "if8",
	"if9", "if10", "if11", "if12", "tt", "sn", "ip", "lq", "p2", "pf", "pm", "ps", "t", "ib", "gt", "gn", "pg", "pd", "nc",
	"cml", "ci" }

function ConsoleUi_fnFake(src)
	local fake = {}
	if(type(src) ~= "table") then
		return fake
	end
	local k, v
	for k, v in pairs(src) do
		if(type(v) == "table") then
			if(v.cp) then
				fake[k] = ConsoleUi_fnFake(v)
			end
		elseif(k ~= "cp" and (type(v) == "number" or type(v) == "boolean")) then
			fake[k] = v
		end
	end
	return fake
end

ConsoleUi_tListMain = { show = "lw_show", title = "lt", mt = "m_top", mb = "m_bot", rows = "rows", slots = "slots",
	list = "lw_list", row = "li_", slider = "lh_", geo = "lg" }

function ConsoleUi_fnListRows(this, lb, layout, key, st, names)
	st = st or this
	names = names or ConsoleUi_tListMain
	st.uiRows = st.uiRows or {}
	st.uiFake = st.uiFake or {}
	local rows = st.uiRows
	local contents = lb.Contents or {}
	local n = table.getn(contents)
	if(n > gUi_iMaxRecords) then
		if(not this.uiRowsCapped) then
			this.uiRowsCapped = 1
			print("ConsoleUi " .. this.uiName .. " list capped at " .. gUi_iMaxRecords .. " of " .. n .. " rows")
		end
		n = gUi_iMaxRecords
	end
	local first = layout.FirstShownIdx or 1
	local font = lb[1] and lb[1][key]
	local i
	for i = 1, n do
		local fake = st.uiFake[i]
		if(not fake) then
			fake = ConsoleUi_fnFake(lb[1])
			fake[key] = fake[key] or {}
			st.uiFake[i] = fake
		end
		if(i == layout.SelectedIdx) then
			layout.PopulateFn(fake, contents[i], true, gSelectedTextColor[1], gSelectedTextColor[2],
				gSelectedTextColor[3], gSelectedTextAlpha)
		else
			layout.PopulateFn(fake, contents[i], false, gUnselectedTextColor[1], gUnselectedTextColor[2],
				gUnselectedTextColor[3], gUnselectedTextAlpha)
		end
		local t = fake[key]
		local k = i - first + 1
		local slot = k >= 1 and k <= layout.showcount and lb[k]
		local shown = slot and slot[key]
		local src = shown and gUi_fnWrapText(shown) or gUi_fnObjText(t)
		local slider = ConsoleUi_fnRowSlider(slot)
		local r = rows[i] or {}
		r.n = i
		r.text = ConsoleUi_fnMagic(font, src)
		r.ink = gUi_fnInk(t)
		r.a = tonumber(t.alpha) or 1
		r.sl = (slider and gUi_fnWant(slider)) and true or false
		r.sv = r.sl and (tonumber(slider.thumbposn) or 0) or 0
		r.so = r.sl and ConsoleUi_fnAlpha(slider.sliderbg) or 1
		if(names.icons) then
			local j
			for j = 1, table.getn(names.icons) do
				local ic = fake[names.icons[j]]
				local made = lb[1] and lb[1][names.icons[j]]
				local tex = type(ic) == "table" and (ic.texture or ic.uiTexture or (type(made) == "table" and made.uiTexture))
				local on = (type(ic) == "table" and ic.uiVis ~= false and tex) and true or false
				r["s" .. j] = on
				r["t" .. j] = gUi_fnUStr(on and tex or "")
				r["k" .. j] = on and gUi_fnInk(ic) or gUi_fnUStr("#FFFFFF")
				r["o" .. j] = on and (tonumber(ic.alpha) or 1) or 1
			end
		end
		if(names.texts) then
			local j
			for j = 1, table.getn(names.texts) do
				local xk = names.texts[j]
				local xt = type(fake[xk]) == "table" and fake[xk] or nil
				local xs = slot and slot[xk]
				r["xs" .. j] = xt and true or false
				r["x" .. j] = ConsoleUi_fnMagic(lb[1] and lb[1][xk], xs and gUi_fnWrapText(xs) or gUi_fnObjText(xt))
				r["xi" .. j] = gUi_fnInk(xt)
				r["xa" .. j] = xt and (tonumber(xt.alpha) or 1) or 1
			end
		end
		if(names.cols) then
			ConsoleUi_fnColCells(st, lb, fake, slot, names, r, i)
		end
		rows[i] = r
		this.uiFocusIds[names.row .. i] = names.hover or ConsoleUi_fnListHover
		if(names.slider) then
			this.uiFocusIds[names.slider .. i] = names.hover or ConsoleUi_fnListHover
		end
	end
	i = n + 1
	while(rows[i]) do
		rows[i] = nil
		i = i + 1
	end
	if(names.cols) then
		st.uiIconRows = st.uiIconRows or {}
		local irows = st.uiIconRows
		i = n + 1
		while(irows[i]) do
			irows[i] = nil
			i = i + 1
		end
	end
	return rows, n
end

function ConsoleUi_fnColCells(st, lb, fake, slot, names, r, i)
	local j
	for j = 1, table.getn(names.cols) do
		local xk = names.cols[j]
		local xt = type(fake[xk]) == "table" and fake[xk] or nil
		local xs = slot and slot[xk]
		r["x" .. j] = xt and ConsoleUi_fnMagic(lb[1] and lb[1][xk], xs and gUi_fnWrapText(xs) or gUi_fnObjText(xt)) or
			gUi_fnText("")
		r["i" .. j] = gUi_fnInk(xt)
	end
	st.uiIconRows = st.uiIconRows or {}
	local ir = st.uiIconRows[i] or {}
	ir.n = i
	for j = 1, 2 do
		local ic = names.cicons[j] and fake[names.cicons[j]]
		local made = names.cicons[j] and lb[1] and lb[1][names.cicons[j]]
		local tex = type(ic) == "table" and (ic.texture or (type(made) == "table" and made.uiTexture))
		local on = (type(ic) == "table" and ic.uiVis ~= false and tex) and true or false
		ir["s" .. j] = on
		ir["t" .. j] = gUi_fnUStr(on and tex or "")
		ir["o" .. j] = on and (tonumber(ic.alpha) or 1) or 1
		ConsoleUi_fnRowUvs(ir, j, on and ic)
	end
	st.uiIconRows[i] = ir
end

function ConsoleUi_fnPct(v)
	return gUi_fnUStr(string.format("%.4f%%", v))
end

function ConsoleUi_fnRowUvs(r, j, ic)
	local l, t, rt, b = 0, 0, 1, 1
	if(ic) then
		l, t = tonumber(ic.uvs_l) or 0, tonumber(ic.uvs_t) or 0
		rt, b = tonumber(ic.uvs_r) or 1, tonumber(ic.uvs_b) or 1
	end
	local su, sv = rt - l, b - t
	if(su <= 0 or sv <= 0) then
		l, t, su, sv = 0, 0, 1, 1
	end
	r["ul" .. j] = ConsoleUi_fnPct(-100 * l / su)
	r["ut" .. j] = ConsoleUi_fnPct(-100 * t / sv)
	r["uw" .. j] = ConsoleUi_fnPct(100 / su)
	r["uh" .. j] = ConsoleUi_fnPct(100 / sv)
end

function ConsoleUi_fnListData(this, key, bNoFocus)
	return ConsoleUi_fnListDataOf(this, this.listbox, key, this, ConsoleUi_tListMain, bNoFocus)
end

function ConsoleUi_fnGroupPos(obj)
	local lx, ly = ScriptCB_IFObj_GetPos(obj.cp)
	local sw, sh = ScriptCB_GetSafeScreenInfo()
	local W, H = ScriptCB_GetScreenInfo()
	local rx = tonumber(obj.uiSRX) or 0
	local ry = tonumber(obj.uiSRY) or 0
	lx = tonumber(lx) or 0
	ly = tonumber(ly) or 0
	if(obj.uiSafe == 0) then
		return lx + rx * W, ly + ry * H
	end
	return lx + (W - sw) * 0.5 + rx * sw, ly + (H - sh) * 0.5 + ry * sh
end

function ConsoleUi_fnListGeo(h, lb, layout, pre, key)
	local yh = tonumber(layout.yHeight) or 0
	local pitch = yh + (tonumber(layout.ySpacing) or 0)
	local _, y = ConsoleUi_fnGroupPos(lb)
	local top = y + (tonumber(layout.yTop) or 0) - yh * 0.5
	local gx, gy = ConsoleUi_fnWinGeo(h, pre, lb)
	local cl, cw = 0, 0
	local cur = lb.cursor
	if(type(cur) == "table" and cur.cp) then
		local cx = ScriptCB_IFObj_GetPos(cur.cp)
		cx = ConsoleUi_fnSnap(gx + (tonumber(cx) or 0), 0)
		local sx = 0
		if(cur.skin and cur.skin.cp) then
			sx = ScriptCB_IFObj_GetPos(cur.skin.cp)
		end
		cw = tonumber(cur.width) or 0
		cl = ConsoleUi_fnSnap(cx + (tonumber(sx) or 0), 0) - cw * 0.5
	end
	ScriptCB_UiSet(h, pre .. "_cl", ConsoleUi_fnDp(cl))
	ScriptCB_UiSet(h, pre .. "_cw", ConsoleUi_fnDp(cw))
	local j
	for j = 1, table.getn(ConsoleUi_tMoreIcons) do
		ConsoleUi_fnSetRect(h, pre .. "_m" .. j, ConsoleUi_fnObjRect(lb[ConsoleUi_tMoreIcons[j]], gx, gy))
	end
	ScriptCB_UiSet(h, pre .. "_lt", ConsoleUi_fnDp(top))
	ScriptCB_UiSet(h, pre .. "_h", ConsoleUi_fnDp(layout.showcount * pitch))
	ScriptCB_UiSet(h, pre .. "_ct", ConsoleUi_fnDp(top - 1))
	ScriptCB_UiSet(h, pre .. "_p", ConsoleUi_fnDp(pitch))
	ScriptCB_UiSet(h, pre .. "_ch", ConsoleUi_fnDp(yh + 10))
	ScriptCB_UiSet(h, pre .. "_cc", ConsoleUi_fnDp(math.min(16, (yh + 10) * 0.5)))
	local ro = 0
	local r1 = lb[1]
	local xl, xw = 0, 0
	if(type(r1) == "table" and r1.cp) then
		local rx, cy = ScriptCB_IFObj_GetPos(r1.cp)
		local rl, rt, rw = ConsoleUi_fnObjRect(r1[key], ConsoleUi_fnSnap(gx + (tonumber(rx) or 0), 0), 0)
		xl, xw = rl - cl, rw
		local iy = ConsoleUi_fnRowTop(r1)
		ConsoleUi_fnCellGeo(h, pre .. "_x", r1[key], iy)
		ro = (tonumber(cy) or 0) + iy - (tonumber(layout.yTop) or 0) + yh * 0.5
	else
		ConsoleUi_fnCellGeo(h, pre .. "_x", nil, 0)
	end
	ScriptCB_UiSet(h, pre .. "_ro", ConsoleUi_fnDp(ro))
	ScriptCB_UiSet(h, pre .. "_xl", ConsoleUi_fnDp(xl))
	ScriptCB_UiSet(h, pre .. "_xw", ConsoleUi_fnDp(xw))
	ScriptCB_UiSet(h, pre .. "_on", true)
end

function ConsoleUi_fnRowTop(row)
	local iy
	local k, v
	for k, v in pairs(row) do
		if(type(v) == "table" and v.cp) then
			local _, vy = ScriptCB_IFObj_GetPos(v.cp)
			vy = tonumber(vy)
			if(vy and (not iy or vy < iy)) then
				iy = vy
			end
		end
	end
	return iy or 0
end

function ConsoleUi_fnCellGeo(h, key, obj, iy)
	local _, t, _, ht = ConsoleUi_fnObjRect(obj, 0, 0)
	local _, s = ConsoleUi_fnSnap(0, iy)
	ScriptCB_UiSet(h, key .. "t", ConsoleUi_fnDp(type(obj) == "table" and obj.cp and (t - s) or 0))
	ScriptCB_UiSet(h, key .. "h", ConsoleUi_fnDp(ht))
	ScriptCB_UiSet(h, key .. "a", gUi_fnUStr(ConsoleUi_tValign[type(obj) == "table" and (obj.valign or obj.uiVAlign) or "top"] or "flex-start"))
end

function ConsoleUi_fnWinGeo(h, pre, win)
	local gx, gy, bl, bt = ConsoleUi_fnBoxGeo(h, pre .. "_b", win)
	local l, t = ConsoleUi_fnArtGeo(h, pre .. "_t", win.titleBarElement, gx, gy)
	return gx, gy, l - bl, t - bt
end

function ConsoleUi_fnArtGeo(h, key, text, gx, gy)
	local l, t, r, b, c, p = 0, 0, 0, 0, 0, 0
	if(type(text) == "table" and text.cp) then
		local tx, ty = ScriptCB_IFObj_GetPos(text.cp)
		tx, ty = ConsoleUi_fnSnap(gx + (tonumber(tx) or 0), gy + (tonumber(ty) or 0))
		local x0, y0, x1, y1, tt = ScriptCB_UiFlashyBg(text.cp)
		if(x0) then
			l, t, r, b = tx + x0, ty + y0, tx + x1, ty + y1
			p = tt - y0
		end
		c = tx + (tonumber((ScriptCB_IFText_GetTextBox(text.cp))) or 0) * 0.5
	end
	ConsoleUi_fnSetRect(h, key, l, t, r - l, b - t)
	local d = 2 * c - l - r
	ScriptCB_UiSet(h, key .. "c", ConsoleUi_fnDp(r - l - math.abs(d)))
	ScriptCB_UiSet(h, key .. "pl", ConsoleUi_fnDp(math.max(d, 0)))
	ScriptCB_UiSet(h, key .. "pr", ConsoleUi_fnDp(math.max(-d, 0)))
	ScriptCB_UiSet(h, key .. "p", ConsoleUi_fnDp(p))
	return l, t
end

function ConsoleUi_fnSnap(x, y)
	return math.floor(x + 0.5), -math.floor(0.5 - y)
end

function ConsoleUi_fnSnapGroup(obj)
	return ConsoleUi_fnSnap(ConsoleUi_fnGroupPos(obj))
end

function ConsoleUi_fnObjRect(obj, ox, oy)
	if(type(obj) ~= "table" or not obj.cp) then
		return 0, 0, 0, 0
	end
	local x, y = ScriptCB_IFObj_GetPos(obj.cp)
	x, y = ConsoleUi_fnSnap(ox + (tonumber(x) or 0), oy + (tonumber(y) or 0))
	if(obj.type == "text") then
		return x, y, tonumber(obj.textw or obj.uiTextW) or 0, tonumber(obj.texth or obj.uiTextH) or 0
	end
	local l, r = tonumber(obj.localpos_l or obj.uiL) or 0, tonumber(obj.localpos_r or obj.uiR) or 0
	local t, b = tonumber(obj.localpos_t or obj.uiT) or 0, tonumber(obj.localpos_b or obj.uiB) or 0
	return x + math.min(l, r), y + math.min(t, b), math.abs(r - l), math.abs(b - t)
end

function ConsoleUi_fnSetRect(h, key, l, t, w, ht)
	ScriptCB_UiSet(h, key .. "l", ConsoleUi_fnDp(l))
	ScriptCB_UiSet(h, key .. "t", ConsoleUi_fnDp(t))
	ScriptCB_UiSet(h, key .. "w", ConsoleUi_fnDp(w))
	ScriptCB_UiSet(h, key .. "h", ConsoleUi_fnDp(ht))
end

ConsoleUi_tValign = { top = "flex-start", vcenter = "center", bottom = "flex-end" }

function ConsoleUi_fnRelRect(h, key, rx, ry, l, t, w, ht)
	ConsoleUi_fnSetRect(h, key, l - rx, t - ry, w, ht)
end

function ConsoleUi_fnTextGeo(h, key, obj, ox, oy, rx, ry)
	ConsoleUi_fnRelRect(h, key, rx or 0, ry or 0, ConsoleUi_fnObjRect(obj, ox, oy))
	local font = type(obj) == "table" and obj.uiFont or "gamefont_small"
	ScriptCB_UiSet(h, key .. "a", gUi_fnUStr(ConsoleUi_tValign[type(obj) == "table" and (obj.valign or obj.uiVAlign) or "top"] or "flex-start"))
	ScriptCB_UiSet(h, key .. "f", ConsoleUi_fnScaleX(obj))
	ScriptCB_UiSet(h, key .. "z", gUi_fnUStr("var(--" .. font .. ")"))
end

ConsoleUi_tMoreIcons = { "TopMoreIconL", "TopMoreIconR", "BotMoreIconL", "BotMoreIconR" }

function ConsoleUi_fnRowGeo(h, lb, layout, pre, key, names)
	local _, y = ConsoleUi_fnGroupPos(lb)
	local gx, gy = ConsoleUi_fnSnapGroup(lb)
	local yh = tonumber(layout.yHeight) or 0
	local r1 = type(lb[1]) == "table" and lb[1] or {}
	local cx, cy = 0, 0
	if(r1.cp) then
		cx, cy = ScriptCB_IFObj_GetPos(r1.cp)
		cx, cy = tonumber(cx) or 0, tonumber(cy) or 0
	end
	cx, cy = ConsoleUi_fnSnap(gx + cx, gy + cy)
	local top = y + (tonumber(layout.yTop) or 0) - yh * 0.5
	ScriptCB_UiSet(h, pre .. "_ll", ConsoleUi_fnDp(cx))
	ConsoleUi_fnTextGeo(h, pre .. "_x", r1[key], cx, cy, cx, top)
	local j
	for j = 1, table.getn(names.icons or {}) do
		ConsoleUi_fnRelRect(h, pre .. "_i" .. j, cx, top, ConsoleUi_fnObjRect(r1[names.icons[j]], cx, cy))
	end
	for j = 1, table.getn(names.texts or {}) do
		ConsoleUi_fnTextGeo(h, pre .. "_t" .. j, r1[names.texts[j]], cx, cy, cx, top)
	end
end

function ConsoleUi_fnBoxGeo(h, key, obj)
	local x, y = ConsoleUi_fnSnapGroup(obj)
	local sx, sy = 0, 0
	if(obj.skin and obj.skin.cp) then
		sx, sy = ScriptCB_IFObj_GetPos(obj.skin.cp)
	end
	sx, sy = ConsoleUi_fnSnap(x + (tonumber(sx) or 0), y + (tonumber(sy) or 0))
	local w, ht = tonumber(obj.width) or 0, tonumber(obj.height) or 0
	ConsoleUi_fnSetRect(h, key, sx - w * 0.5, sy - ht * 0.5, w, ht)
	return x, y, sx - w * 0.5, sy - ht * 0.5
end

function ConsoleUi_fnListDataOf(this, lb, key, st, names, bNoFocus)
	local h = this.uiHandle
	local layout = lb and lb.Layout
	local show = (layout and gUi_fnWant(lb)) and true or false
	ScriptCB_UiSet(h, names.show, show)
	if(not show) then
		if(bNoFocus) then
			return ""
		end
		gUi_fnFocus(this, "")
		return true
	end
	local title = names.title and lb.titleBarElement
	if(names.title) then
		ScriptCB_UiSet(h, names.title .. "_show", (title and gUi_fnWant(title)) and true or false)
		ScriptCB_UiSet(h, names.title .. "_text", gUi_fnObjText(title))
		ScriptCB_UiSet(h, names.title .. "_ink", gUi_fnInk(title))
		ConsoleUi_fnFontOf(h, names.title, title)
	end
	if(names.geo) then
		ConsoleUi_fnListGeo(h, lb, layout, names.geo, key)
		if(names.cells) then
			ConsoleUi_fnRowGeo(h, lb, layout, names.geo, key, names)
		end
	end
	ScriptCB_UiSet(h, names.mt, gUi_fnWant(lb.TopMoreIconL) and true or false)
	ScriptCB_UiSet(h, names.mb, gUi_fnWant(lb.BotMoreIconL) and true or false)
	local rows, n = ConsoleUi_fnListRows(this, lb, layout, key, st, names)
	local first = layout.FirstShownIdx or 1
	local cur = layout.CursorIdx
	local slot = cur and gUi_fnWant(lb.cursor) and (cur - first + 1)
	st.uiSlots = st.uiSlots or {}
	local slots = st.uiSlots
	local k
	for k = 1, layout.showcount do
		local s = slots[k] or {}
		s.on = (k == slot)
		slots[k] = s
	end
	k = layout.showcount + 1
	while(slots[k]) do
		slots[k] = nil
		k = k + 1
	end
	if(not (ScriptCB_UiSetList(h, names.rows, rows) and ScriptCB_UiSetList(h, names.slots, slots) and
		(not names.cols or ScriptCB_UiSetList(h, names.irows, st.uiIconRows or {})))) then
		gUi_fnRefused(this)
		return nil
	end
	local last = math.min(n, first + layout.showcount - 1)
	if(n > 0 and (st.uiListFirst ~= first or st.uiListLast ~= last)) then
		st.uiListFirst = first
		st.uiListLast = last
		ScriptCB_UiScroll(h, names.list, names.row .. last)
		ScriptCB_UiScroll(h, names.list, names.row .. first)
		if(names.cols) then
			ScriptCB_UiScroll(h, names.ilist, names.irow .. last)
			ScriptCB_UiScroll(h, names.ilist, names.irow .. first)
		end
	end
	local id = (cur and cur >= 1 and cur <= n) and (names.row .. cur) or ""
	if(bNoFocus) then
		return id
	end
	gUi_fnFocus(this, id)
	return true
end

function ConsoleUi_fnListPrompts(this)
	ConsoleUi_fnPrompt(this, "pb", this.Helptext_Back)
	ConsoleUi_fnPrompt(this, "pa", this.Helptext_Accept)
	ConsoleUi_fnPrompt(this, "pr", this.Helptext_Reset)
end

function ConsoleUi_fnListSync(this)
	if(not this.bUi) then
		return
	end
	ConsoleUi_fnListMouseOff(this)
	ConsoleUi_fnListPrompts(this)
	ConsoleUi_fnListData(this, "textitem")
end

function ConsoleUi_fnAlpha(obj)
	local a = type(obj) == "table" and obj.cp and ScriptCB_IFObj_GetAlpha(obj.cp)
	return (tonumber(a) or 255) / 255
end

function ConsoleUi_fnSoundSync(this)
	if(not this.bUi) then
		return
	end
	if(type(this.buttonlabels) ~= "table" or type(this.buttons) ~= "table" or type(this.sliders) ~= "table") then
		gUi_fnRefused(this)
		return
	end
	ConsoleUi_fnListMouseOff(this)
	local h = this.uiHandle
	ConsoleUi_fnListPrompts(this)
	local VolMusic, VolSfx, VolVoice, VolBattleVoice, MaxVol, VolMaster = ScriptCB_GetVolumes()
	local vols = { master = VolMaster, music = VolMusic, sfx = VolSfx, voice = VolVoice, battlevoice = VolBattleVoice }
	ScriptCB_UiSet(h, "snd_show", true)
	ScriptCB_UiSet(h, "st_show", (this.title and gUi_fnWant(this.title)) and true or false)
	ScriptCB_UiSet(h, "st_text", gUi_fnObjText(this.title))
	ScriptCB_UiSet(h, "st_ink", gUi_fnInk(this.title))
	ScriptCB_UiSet(h, "vmax", MaxVol)
	local aLabels = ConsoleUi_fnAlpha(this.buttonlabels)
	local aSliders = ConsoleUi_fnAlpha(this.sliders)
	local focus = ""
	local i
	for i = 1, table.getn(ConsoleUi_tSndTags) do
		local tag = ConsoleUi_tSndTags[i]
		local lbl = this.buttonlabels[tag]
		local btn = this.buttons[tag]
		local label = btn and btn.label
		local bShow = (lbl and gUi_fnWant(lbl)) and true or false
		ScriptCB_UiSet(h, "r_" .. tag, bShow)
		ScriptCB_UiSet(h, "l_" .. tag, gUi_fnObjText(lbl))
		ScriptCB_UiSet(h, "a_" .. tag, aLabels)
		ScriptCB_UiSet(h, "v_" .. tag, ConsoleUi_fnMagic(label, gUi_fnWrapText(label)))
		ScriptCB_UiSet(h, "i_" .. tag, gUi_fnInk(label))
		ScriptCB_UiSet(h, "c_" .. tag, (bShow and this.CurButton == tag) and true or false)
		local slider = this.sliders[tag]
		if(vols[tag]) then
			ScriptCB_UiSet(h, "vol_" .. tag, vols[tag])
			ScriptCB_UiSet(h, "o_" .. tag, ConsoleUi_fnAlpha(slider and slider.sliderbg) * aSliders)
		end
		if(bShow and this.CurButton == tag) then
			focus = vols[tag] and ("sl_" .. tag) or ("vb_" .. tag)
		end
	end
	gUi_fnFocus(this, focus)
end

function ConsoleUi_fnSoundOpen(this)
	ConsoleUi_fnListOpen(this)
	local i
	for i = 1, 5 do
		ScriptCB_UiWritable(this.uiHandle, "vol_" .. ConsoleUi_tSndTags[i])
		this.uiFocusIds["sl_" .. ConsoleUi_tSndTags[i]] = ConsoleUi_fnSoundHover
	end
	for i = 1, table.getn(ConsoleUi_tSndTags) do
		this.uiFocusIds["vb_" .. ConsoleUi_tSndTags[i]] = ConsoleUi_fnSoundHover
	end
end

function ConsoleUi_fnSoundHover(this, id)
	if(gCurPopup) then
		return
	end
	local _, _, kind, tag = string.find(id or "", "^(%a%a)_(.+)$")
	local before = this.CurButton
	local beforeHorz = gMouseOverHorz
	gMouseOverHorz = nil
	if(kind == "sl" and this.sliders[tag]) then
		HandleMouse_HSlider_Apply(this.sliders[tag], this.uiHoverX, this.uiHoverY)
	elseif(kind == "vb") then
		gUi_fnButton(this.buttons[tag])
	end
	if((((not beforeHorz) and gMouseOverHorz) or this.CurButton ~= before) and (this.CurButton or gMouseOverHorz)) then
		ScriptCB_SndPlaySound("shell_select_change")
	end
end

function ConsoleUi_fnSoundVolume(this, tag, v)
	local VolMusic, VolSfx, VolVoice, VolBattleVoice, MaxVol, VolMaster = ScriptCB_GetVolumes()
	local vols = { master = VolMaster, music = VolMusic, sfx = VolSfx, voice = VolVoice, battlevoice = VolBattleVoice }
	if(not vols[tag] or type(this.buttons) ~= "table") then
		return
	end
	gUi_fnButton(this.buttons[tag])
	if(this.CurButton ~= tag) then
		return
	end
	local delta = (tonumber(v) or 0) - vols[tag]
	if(delta > 0) then
		ifs_opt_sound_fnRight(this, delta)
	elseif(delta < 0) then
		ifs_opt_sound_fnLeft(this, -delta)
	end
end

ConsoleUi_Screens.ifs_opt_general = {
	rml = "ps2_list.rml",
	parts = function(this)
		return { this.listbox, this.Helptext_Back, this.Helptext_Reset }
	end,
	open = ConsoleUi_fnListOpen,
	mouse = ConsoleUi_fnListMouse,
	move = ConsoleUi_fnListMove,
	sync = ConsoleUi_fnListSync,
}

ConsoleUi_Screens.ifs_opt_mp = {
	rml = "ps2_list.rml",
	parts = function(this)
		return { this.listbox, this.Helptext_Back, this.Helptext_Accept }
	end,
	open = ConsoleUi_fnListOpen,
	mouse = ConsoleUi_fnListMouse,
	move = ConsoleUi_fnListMove,
	sync = ConsoleUi_fnListSync,
}

ConsoleUi_Screens.ifs_opt_sound = {
	rml = "ps2_list.rml",
	parts = function(this)
		return { this.title, this.buttonlabels, this.buttons, this.sliders, this.Helptext_Back, this.Helptext_Reset }
	end,
	open = ConsoleUi_fnSoundOpen,
	mouse = ConsoleUi_fnListMouse,
	sync = ConsoleUi_fnSoundSync,
	change = {
		vol_master = function(this, v) ConsoleUi_fnSoundVolume(this, "master", v) end,
		vol_music = function(this, v) ConsoleUi_fnSoundVolume(this, "music", v) end,
		vol_sfx = function(this, v) ConsoleUi_fnSoundVolume(this, "sfx", v) end,
		vol_voice = function(this, v) ConsoleUi_fnSoundVolume(this, "voice", v) end,
		vol_battlevoice = function(this, v) ConsoleUi_fnSoundVolume(this, "battlevoice", v) end,
	},
}

function ConsoleUi_fnCtlItems(this)
	local items = {
		{ "ct_title", this.title },
		{ "ct_reset", this.ResetText },
		{ "ct_preset", this.CurPresetText, "reset" },
		{ "ct_flip", this.flipStatus, "yflip" },
		{ "ct_sensx", this.SensitivityTextX, "lookslidex" },
		{ "ct_sensy", this.SensitivityTextY, "lookslidey" },
	}
	local k
	for k = 1, table.getn(Platform_btn_map) do
		if(this.lines[k]) then
			table.insert(items, { "ln_" .. k, this.lines[k].label, nil, k })
		end
	end
	return items
end

function ConsoleUi_fnCtlCursor(h, cur, bOn)
	local skin = cur and cur.skin
	local tl = skin and skin.ChunkTL
	local br = skin and skin.ChunkBR
	local l = tl and tonumber(tl.localpos_l)
	local t = tl and tonumber(tl.localpos_t)
	local r = br and tonumber(br.localpos_r)
	local b = br and tonumber(br.localpos_b)
	if(not (bOn and l and t and r and b and cur.cp)) then
		ScriptCB_UiSet(h, "cc_on", false)
		return
	end
	local x, y = ConsoleUi_fnGroupPos(cur)
	x = math.floor(x + 0.5)
	y = math.floor(y + 0.5)
	l = math.floor(x + l + 0.5)
	t = math.floor(y + t + 0.5)
	r = math.floor(x + r + 0.5)
	b = math.floor(y + b + 0.5)
	ScriptCB_UiSet(h, "cc_l", ConsoleUi_fnDp(l))
	ScriptCB_UiSet(h, "cc_t", ConsoleUi_fnDp(t))
	ScriptCB_UiSet(h, "cc_w", ConsoleUi_fnDp(r - l))
	ScriptCB_UiSet(h, "cc_h", ConsoleUi_fnDp(b - t))
	ScriptCB_UiSet(h, "cc_on", true)
end

function ConsoleUi_fnCtlSync(this)
	if(not this.bUi) then
		return
	end
	local h = this.uiHandle
	ConsoleUi_fnListPrompts(this)
	this.uiCtlItems = this.uiCtlItems or ConsoleUi_fnCtlItems(this)
	this.uiCtl = this.uiCtl or {}
	local idx = this.cont_element_idx
	local name = idx and Platform_btn_map[idx] and Platform_btn_map[idx].name
	local bCursor = gUi_fnWant(this.cursor) and true or false
	local bOn = false
	local i
	for i = 1, table.getn(this.uiCtlItems) do
		local item = this.uiCtlItems[i]
		local obj = item[2]
		local r = this.uiCtl[i] or {}
		r.id = gUi_fnUStr(item[1])
		r.show = gUi_fnWant(obj) and true or false
		r.text = ConsoleUi_fnMagic(obj, gUi_fnWrapText(obj))
		r.ink = gUi_fnInk(obj)
		bOn = bOn or (bCursor and r.show and ((item[4] and item[4] == idx) or (item[3] and item[3] == name)))
		this.uiCtl[i] = r
	end
	ScriptCB_UiSet(h, "ctl_show", true)
	ScriptCB_UiSet(h, "ctl_a", ConsoleUi_fnAlpha(this.controller))
	ConsoleUi_fnCtlCursor(h, this.cursor, bOn)
	if(not ScriptCB_UiSetList(h, "ctl", this.uiCtl)) then
		gUi_fnRefused(this)
	end
end

ConsoleUi_Screens.ifs_opt_controller = {
	rml = "ps2_list.rml",
	parts = function(this)
		return { this.title, this.ResetText, this.CurPresetText, this.flipStatus, this.SensitivityTextX,
			this.SensitivityTextY, this.lines, this.controller, this.cursor, this.Helptext_Back, this.Helptext_Accept }
	end,
	open = ConsoleUi_fnListOpen,
	sync = ConsoleUi_fnCtlSync,
}

function ConsoleUi_fnBlankKeys(h, shows, texts, lists)
	local u = gUi_fnText("")
	local i
	for i = 1, table.getn(shows) do
		ScriptCB_UiSet(h, shows[i], false)
	end
	for i = 1, table.getn(texts) do
		ScriptCB_UiSet(h, texts[i] .. "_show", false)
		ScriptCB_UiSet(h, texts[i] .. "_text", u)
		ScriptCB_UiSet(h, texts[i] .. "_ink", gUi_fnUStr("#FFFFFF"))
		ScriptCB_UiSet(h, texts[i] .. "_ic", false)
		ScriptCB_UiSet(h, texts[i] .. "_tex", gUi_fnUStr(""))
	end
	for i = 1, table.getn(lists) do
		if(not ScriptCB_UiSetList(h, lists[i], {})) then
			return nil
		end
	end
	return 1
end

function ConsoleUi_fnLoginOpen(this)
	local h = this.uiHandle
	this.uiListFirst = nil
	this.uiListHitFirst = nil
	this.uiPane = {}
	ScriptCB_UiSet(h, "lay", gUi_fnUStr(this.uiName))
	ScriptCB_UiSet(h, "lg_on", false)
	ScriptCB_UiSet(h, "lg_p", gUi_fnUStr("0dp"))
	ScriptCB_UiSet(h, "lg_ch", gUi_fnUStr("0dp"))
	if(not ConsoleUi_fnBlankKeys(h,
		{ "hl_show", "p1_show", "p2_show", "p1_mt", "p1_mb", "p2_mt", "p2_mb", "lw_show", "m_top", "m_bot", "vb_show", "snap", "t_small" },
		{ "st", "n1", "m1", "s1", "n2", "m2", "s2", "lt", "t", "b1", "a1", "b2", "a2", "pd", "pb", "pa" },
		{ "p1_rows", "p1_slots", "p2_rows", "p2_slots", "rows", "slots", "vbuttons" })) then
		gUi_fnRefused(this)
	end
end

function ConsoleUi_fnLoginRowHover(this, id, bMoved)
	local _, _, n = string.find(id or "", "^li_(%d+)$")
	if(ConsoleUi_fnListHoverOf(this, this.listbox, this, "i", tonumber(n), bMoved) and this.CurButton) then
		SetCurButton(nil, this)
	end
end

function ConsoleUi_fnLoginMove(this, id)
	ConsoleUi_fnLoginRowHover(this, id, 1)
end

ConsoleUi_tListLogin = { show = "lw_show", title = "lt", mt = "m_top", mb = "m_bot", rows = "rows", slots = "slots",
	list = "lw_list", row = "li_", hover = ConsoleUi_fnLoginRowHover, geo = "lg" }

function ConsoleUi_fnLoginSync(this)
	if(not this.bUi) then
		return
	end
	ConsoleUi_fnListMouseOff(this)
	ConsoleUi_fnPrompts(this)
	ConsoleUi_fnPrompt(this, "pd", this.Helptext_Delete)
	local id = ConsoleUi_fnListDataOf(this, this.listbox, "NameStr", this, ConsoleUi_tListLogin, 1)
	if(id) then
		ConsoleUi_fnVButtons(this, id)
	end
end

ConsoleUi_Screens.ifs_login = {
	rml = "ps2_login.rml",
	layout = function(this)
		return ifslogin_vbutton_layout
	end,
	addOnly = 1,
	parts = ConsoleUi_fnPartsOf({ "listbox", "buttons", "Helptext_Back", "Helptext_Accept", "Helptext_Delete" }),
	open = ConsoleUi_fnLoginOpen,
	mouse = ConsoleUi_fnListMouse,
	move = ConsoleUi_fnLoginMove,
	sync = ConsoleUi_fnLoginSync,
}

ConsoleUi_Screens.ifs_saveop = {
	rml = "ps2_login.rml",
	parts = function(this)
		return {}
	end,
	open = ConsoleUi_fnLoginOpen,
}

ConsoleUi_Screens.ifs_split_map = {
	rml = "ps2_login.rml",
	parts = ConsoleUi_fnPartsOf({ "Helptext_Back", "Helptext_Accept" }),
	open = ConsoleUi_fnLoginOpen,
	sync = ConsoleUi_fnPrompts,
}

function ConsoleUi_fnSplitHover(this, id, bMoved)
	local _, _, p, n = string.find(id or "", "^p(%d)_(%d+)$")
	p = tonumber(p)
	local pane = p and this.Profile and this.Profile[p]
	if(not pane or this.Mode[p] ~= 1 or not gUi_fnWant(pane)) then
		return
	end
	this.uiPane[p] = this.uiPane[p] or {}
	ConsoleUi_fnListHoverOf(this, pane.listbox, this.uiPane[p], "i", tonumber(n), bMoved)
end

function ConsoleUi_fnSplitMove(this, id)
	ConsoleUi_fnSplitHover(this, id, 1)
end

ConsoleUi_tListPane = {
	{ show = "p1_show", mt = "p1_mt", mb = "p1_mb", rows = "p1_rows", slots = "p1_slots", list = "pl_1", row = "p1_",
		hover = ConsoleUi_fnSplitHover },
	{ show = "p2_show", mt = "p2_mt", mb = "p2_mb", rows = "p2_rows", slots = "p2_slots", list = "pl_2", row = "p2_",
		hover = ConsoleUi_fnSplitHover },
}

function ConsoleUi_fnSplitSync(this)
	if(not this.bUi) then
		return
	end
	ConsoleUi_fnListMouseOff(this)
	local h = this.uiHandle
	ConsoleUi_fnTextSlot(h, "st", this.title)
	ScriptCB_UiSet(h, "hl_show", gUi_fnWant(this.horizline) and true or false)
	local focus = ""
	local i
	for i = 1, table.getn(ConsoleUi_tListPane) do
		ConsoleUi_fnTextSlot(h, "n" .. i, this.ProfileName[i])
		ConsoleUi_fnTextSlot(h, "m" .. i, this.Message[i])
		ConsoleUi_fnTextSlot(h, "s" .. i, this.pressstart[i])
		ConsoleUi_fnPrompt(this, "b" .. i, this.BackGroup[i])
		ConsoleUi_fnPrompt(this, "a" .. i, this.AcceptGroup[i])
		local pane = this.Profile[i]
		local names = ConsoleUi_tListPane[i]
		this.uiPane[i] = this.uiPane[i] or {}
		local bShow = pane and gUi_fnWant(pane)
		local id = ""
		if(bShow) then
			id = ConsoleUi_fnListDataOf(this, pane.listbox, "NameStr", this.uiPane[i], names, 1)
			if(not id) then
				return
			end
		else
			ScriptCB_UiSet(h, names.show, false)
		end
		if(id ~= "") then
			focus = id
		end
	end
	gUi_fnFocus(this, focus)
end

ConsoleUi_Screens.ifs_split_profile = {
	rml = "ps2_login.rml",
	parts = ConsoleUi_fnPartsOf({ "title", "horizline", "ProfileName", "Message", "pressstart", "BackGroup", "AcceptGroup", "Profile" }),
	open = ConsoleUi_fnLoginOpen,
	mouse = ConsoleUi_fnListMouse,
	move = ConsoleUi_fnSplitMove,
	sync = ConsoleUi_fnSplitSync,
}

function ConsoleUi_fnDp(v)
	return gUi_fnUStr(string.format("%.3fdp", tonumber(v) or 0))
end

function ConsoleUi_fnSnapPos(obj)
	local x, y = ScriptCB_IFObj_GetPos(obj.cp)
	return math.floor((x or 0) + 0.5), math.floor((y or 0) + 0.5)
end

function ConsoleUi_fnHButtons(this)
	local dest = this.buttons
	this.uiHList = this.uiHList or {}
	local list = this.uiHList
	local seen = {}
	local tags = {}
	local tag = dest and dest.TagOfFirst
	local n = 0
	while(tag and dest[tag] and not seen[tag]) do
		local button = dest[tag]
		seen[tag] = 1
		n = n + 1
		local rec = list[n] or {}
		local w = tonumber(button.btnw) or 0
		local hgt = tonumber(button.btnh) or 0
		local x, y = ConsoleUi_fnSnapPos(button)
		rec.id = gUi_fnUStr(tag)
		rec.show = (not button.hidden and gUi_fnWant(button)) and true or false
		rec.text = ConsoleUi_fnLine(gUi_fnWrapText(button.label))
		rec.ink = gUi_fnInk(button.label)
		rec.a = ConsoleUi_fnAlpha(button.label)
		rec.x = ConsoleUi_fnDp(x - 0.5 * w)
		rec.y = ConsoleUi_fnDp(y - 0.5 * hgt)
		rec.w = ConsoleUi_fnDp(w)
		rec.h = ConsoleUi_fnDp(hgt)
		list[n] = rec
		tags[n] = tag
		tag = button.link_right
	end
	local i = n + 1
	while(list[i]) do
		list[i] = nil
		i = i + 1
	end
	return list, tags
end

function ConsoleUi_fnKbOpen(this)
	local h = this.uiHandle
	ScriptCB_UiSet(h, "lay", gUi_fnUStr(this.uiName))
	if(not ConsoleUi_fnBlankKeys(h, { "kb_show", "dbg_show", "ds_show", "kc_show" },
		{ "st", "pd", "pm", "pb", "pa" }, { "keys", "hbuttons" })) then
		gUi_fnRefused(this)
	end
end

function ConsoleUi_fnKbBusy(this)
	return gCurPopup or ScriptCB_IsPopupOpen() or not gUi_fnWant(this.buttons)
end

function ConsoleUi_fnKbKeyHover(this, id)
	local _, _, n = string.find(id or "", "^k_(%d+)$")
	n = tonumber(n)
	local cols = vkeyboard_specs.NumColumns
	if(not n or ConsoleUi_fnKbBusy(this)) then
		return
	end
	local x = math.mod(n, cols)
	local y = math.floor(n / cols)
	if(y >= vkeyboard_specs.NumRows or (this.fCharOffset > 0 and y == 3 and x > 2)) then
		return
	end
	if(this.CursorX == x and this.CursorY == y) then
		return
	end
	this.CursorX = x
	this.CursorY = y
	IFS_VKeyboard_MoveCursor(this)
end

function ConsoleUi_fnKbButtonHover(this, id)
	local _, _, tag = string.find(id or "", "^vb_(.+)$")
	local button = tag and this.buttons[tag]
	if(not button or ConsoleUi_fnKbBusy(this)) then
		return
	end
	if(this.CursorY == vkeyboard_specs.NumRows and this.CurButton == tag) then
		return
	end
	gUi_fnButton(button)
	if(this.CurButton == tag) then
		IFS_VKeyboard_MoveCursor(this)
	end
end

function ConsoleUi_fnKbMouse(this, x, y)
	if(not this.bUi) then
		gIFShellScreenTemplate_fnHandleMouse(this, x, y)
		return
	end
	this.uiMouseX = x
	this.uiMouseY = y
end

function ConsoleUi_fnKbKeys(this)
	local b = this.buttons
	local s = vkeyboard_specs
	this.uiKeys = this.uiKeys or {}
	local keys = this.uiKeys
	local n = s.NumRows * s.NumColumns
	local i
	for i = 0, n - 1 do
		local obj = b[i]
		local col = math.mod(i, s.NumColumns)
		local row = math.floor(i / s.NumColumns)
		local x, y = ConsoleUi_fnSnapPos(obj)
		local r = keys[i + 1] or {}
		r.id = i
		r.text = ConsoleUi_fnLine(gUi_fnWrapText(obj))
		r.ink = gUi_fnInk(obj)
		r.a = ConsoleUi_fnAlpha(obj)
		r.x = ConsoleUi_fnDp(x)
		r.y = ConsoleUi_fnDp(y)
		r.w = ConsoleUi_fnDp(s.XDiff * 1.1)
		r.hx = ConsoleUi_fnDp(s.StartX + col * s.XDiff + 1)
		r.hy = ConsoleUi_fnDp(s.StartY + (row - 0.2) * s.YDiff)
		r.hw = ConsoleUi_fnDp(s.XDiff)
		r.hh = ConsoleUi_fnDp(s.YDiff)
		keys[i + 1] = r
		this.uiFocusIds["k_" .. i] = ConsoleUi_fnKbKeyHover
	end
	return keys
end

function ConsoleUi_fnKbBox(h, key, obj)
	local show = gUi_fnWant(obj) and true or false
	local x, y = 0, 0
	if(show) then
		x, y = ConsoleUi_fnSnapPos(obj)
	end
	local w = tonumber(obj and obj.width) or 0
	local hgt = tonumber(obj and obj.height) or 0
	ScriptCB_UiSet(h, key .. "_show", show)
	ScriptCB_UiSet(h, key .. "_x", ConsoleUi_fnDp(x - 0.5 * w))
	ScriptCB_UiSet(h, key .. "_y", ConsoleUi_fnDp(y - 0.5 * hgt))
	ScriptCB_UiSet(h, key .. "_w", ConsoleUi_fnDp(w))
	ScriptCB_UiSet(h, key .. "_h", ConsoleUi_fnDp(hgt))
end

function ConsoleUi_fnKbSync(this)
	if(not this.bUi) then
		return
	end
	local h = this.uiHandle
	local b = this.buttons
	if(type(b) ~= "table" or type(b.DisplayString) ~= "table") then
		gUi_fnRefused(this)
		return
	end
	ConsoleUi_fnTextSlot(h, "st", this.title)
	ConsoleUi_fnPrompts(this)
	ConsoleUi_fnPrompt(this, "pd", this.deletegroup)
	ConsoleUi_fnPrompt(this, "pm", this.modegroup)
	local bShow = gUi_fnWant(b) and true or false
	ScriptCB_UiSet(h, "kb_show", bShow)
	ScriptCB_UiSet(h, "kb_a", ConsoleUi_fnAlpha(b))
	ScriptCB_UiSet(h, "kb_w", ConsoleUi_fnDp(b.width))
	ScriptCB_UiSet(h, "kb_h", ConsoleUi_fnDp(b.height))
	ScriptCB_UiSet(h, "kb_x", ConsoleUi_fnDp(-0.5 * (tonumber(b.width) or 0)))
	ScriptCB_UiSet(h, "kb_y", ConsoleUi_fnDp(-0.5 * (tonumber(b.height) or 0)))
	ConsoleUi_fnKbBox(h, "dbg", b.DisplayStringBG)
	ConsoleUi_fnKbBox(h, "kc", b.Cursor)
	ScriptCB_UiSet(h, "kc_ink", gUi_fnInk(b.Cursor))
	local ds = b.DisplayString
	local dsShow = gUi_fnWant(ds) and true or false
	local dx, dy = ConsoleUi_fnSnapPos(ds)
	ScriptCB_UiSet(h, "ds_show", dsShow)
	ScriptCB_UiSet(h, "ds_x", ConsoleUi_fnDp(dx))
	ScriptCB_UiSet(h, "ds_y", ConsoleUi_fnDp(dy))
	ScriptCB_UiSet(h, "ds_w", ConsoleUi_fnDp(vkeyboard_specs.XDiff * vkeyboard_specs.NumColumns))
	ScriptCB_UiSet(h, "ds_h", ConsoleUi_fnDp(this.DisplayBoxHeight))
	ScriptCB_UiSet(h, "ds_text", dsShow and ConsoleUi_fnLine(gUi_fnWrapText(ds)) or gUi_fnText(""))
	ScriptCB_UiSet(h, "ds_ink", gUi_fnInk(ds))
	ScriptCB_UiSet(h, "ds_f", ConsoleUi_tFonts[ds.uiFont] or 2)
	ScriptCB_UiSet(h, "ds_sx", gUi_fnUStr(string.format("scale(%.3f, 1)", tonumber(ScriptCB_IFText_GetTextScaleX(ds.cp)) or 1)))
	local hb, tags = ConsoleUi_fnHButtons(this)
	local i
	for i = 1, table.getn(tags) do
		this.uiFocusIds["vb_" .. tags[i]] = ConsoleUi_fnKbButtonHover
	end
	if(not (ScriptCB_UiSetList(h, "keys", ConsoleUi_fnKbKeys(this)) and ScriptCB_UiSetList(h, "hbuttons", hb))) then
		gUi_fnRefused(this)
		return
	end
	local focus = ""
	if(this.CursorY == vkeyboard_specs.NumRows) then
		focus = this.CurButton and ("vb_" .. this.CurButton) or ""
	else
		focus = "k_" .. (this.CursorY * vkeyboard_specs.NumColumns + this.CursorX)
	end
	gUi_fnFocus(this, focus)
end

ConsoleUi_Screens.ifs_vkeyboard = {
	rml = "ps2_vkeyboard.rml",
	parts = ConsoleUi_fnPartsOf({ "title", "buttons", "deletegroup", "modegroup", "Helptext_Back", "Helptext_Accept" }),
	open = ConsoleUi_fnKbOpen,
	mouse = ConsoleUi_fnKbMouse,
	sync = ConsoleUi_fnKbSync,
}

ConsoleUi_tPanes = {
	{ w = "m", part = "MapListbox", p = "pm", key = "map" },
	{ w = "o", part = "ModeListbox", p = "po", key = "mode", icons = { "icon" } },
	{ w = "e", part = "EraListbox", p = "pe", key = "era", icons = { "icon1" } },
	{ w = "p", part = "PlayListbox", p = "pp", key = "map", icons = { "icon1", "icon" } },
}

function ConsoleUi_fnPaneHover(this, id, bMoved)
	local _, _, w, n = string.find(id or "", "^li_(%a)_(%d+)$")
	local pane = bMoved and w and ConsoleUi_tPaneBy[w]
	if(pane and ConsoleUi_fnListHoverOf(this, this[pane.part], this.uiPane[w], "i", tonumber(n), bMoved) and this.CurButton) then
		SetCurButton(nil, this)
	end
end

ConsoleUi_tPaneBy = {}
ConsoleUi_tPaneNames = {}

function ConsoleUi_fnPaneTables()
	local i
	for i = 1, table.getn(ConsoleUi_tPanes) do
		local pane = ConsoleUi_tPanes[i]
		ConsoleUi_tPaneBy[pane.w] = pane
		ConsoleUi_tPaneNames[pane.w] = { show = pane.p .. "_show", title = pane.p .. "_t", mt = pane.p .. "_mt",
			mb = pane.p .. "_mb", rows = pane.p .. "_rows", slots = pane.p .. "_slots", list = "pl_" .. pane.w,
			row = "li_" .. pane.w .. "_", icons = pane.icons, hover = ConsoleUi_fnPaneHover, geo = pane.p, cells = 1 }
	end
end

ConsoleUi_fnPaneTables()

ConsoleUi_tListMission = { show = "lw_show", title = "lt", mt = "m_top", mb = "m_bot", rows = "rows", slots = "slots",
	list = "lw_list", row = "li_", hover = ConsoleUi_fnLoginRowHover, geo = "lg", cells = 1 }

ConsoleUi_tGeoKeys = { "_tl", "_tt", "_tw", "_th", "_tc", "_tpl", "_tpr", "_bl", "_bt", "_bw", "_bh", "_cl", "_cw", "_ct", "_p", "_ch", "_cc", "_lt", "_h", "_ll" }
ConsoleUi_tGeoRects = { "_x", "_t1", "_i1", "_i2", "_m1", "_m2", "_m3", "_m4" }

function ConsoleUi_fnBlankGeo(h, pre, rects)
	local z = gUi_fnUStr("0dp")
	local i
	for i = 1, table.getn(ConsoleUi_tGeoKeys) do
		ScriptCB_UiSet(h, pre .. ConsoleUi_tGeoKeys[i], z)
	end
	local s
	for i = 1, table.getn(rects) do
		for s in string.gfind("ltwh", ".") do
			ScriptCB_UiSet(h, pre .. rects[i] .. s, z)
		end
	end
	for i = 1, table.getn(rects) do
		if(rects[i] == "_x" or rects[i] == "_t1") then
			ScriptCB_UiSet(h, pre .. rects[i] .. "a", gUi_fnUStr("flex-start"))
			ScriptCB_UiSet(h, pre .. rects[i] .. "f", gUi_fnUStr("gamefont_small"))
			ScriptCB_UiSet(h, pre .. rects[i] .. "z", gUi_fnUStr("var(--gamefont_small)"))
		end
	end
	ScriptCB_UiSet(h, pre .. "_on", false)
end

function ConsoleUi_fnMissionOpen(this)
	local h = this.uiHandle
	this.uiListFirst = nil
	this.uiListLast = nil
	this.uiListHitFirst = nil
	this.uiPane = {}
	ScriptCB_UiSet(h, "lay", gUi_fnUStr(this.uiName))
	ConsoleUi_fnBlankGeo(h, "lg", ConsoleUi_tGeoRects)
	ConsoleUi_fnBlankGeo(h, "ib", { "_b", "_g", "_x" })
	local shows = { "lw_show", "m_top", "m_bot", "vb_show", "snap", "t_small", "ib_show", "ib_sk", "ib_bg" }
	local texts = { "st", "lt", "t", "it", "pw", "pb", "pa" }
	local lists = { "rows", "slots", "vbuttons", "it_lines" }
	local i
	for i = 1, table.getn(ConsoleUi_tPanes) do
		local pane = ConsoleUi_tPanes[i]
		this.uiPane[pane.w] = {}
		ConsoleUi_fnBlankGeo(h, pane.p, ConsoleUi_tGeoRects)
		table.insert(shows, pane.p .. "_show")
		table.insert(shows, pane.p .. "_mt")
		table.insert(shows, pane.p .. "_mb")
		table.insert(texts, pane.p .. "_t")
		table.insert(lists, pane.p .. "_rows")
		table.insert(lists, pane.p .. "_slots")
	end
	ScriptCB_UiSet(h, "ib_bg_ink", gUi_fnUStr("#FFFFFF"))
	ScriptCB_UiSet(h, "ib_bg_a", 1)
	if(not ConsoleUi_fnBlankKeys(h, shows, texts, lists)) then
		gUi_fnRefused(this)
	end
end

function ConsoleUi_fnMissionMove(this, id)
	if(string.find(id or "", "^li_%d+$")) then
		ConsoleUi_fnLoginRowHover(this, id, 1)
	else
		ConsoleUi_fnPaneHover(this, id, 1)
	end
end

function ConsoleUi_fnInfobox(this)
	local h = this.uiHandle
	local ib = this.InfoboxBot
	local show = gUi_fnWant(ib) and true or false
	local bg = show and ib.bg
	local bBg = (bg and gUi_fnWant(bg)) and true or false
	ScriptCB_UiSet(h, "ib_show", show)
	ScriptCB_UiSet(h, "ib_sk", (show and ib.skin) and true or false)
	ScriptCB_UiSet(h, "ib_bg", bBg)
	ScriptCB_UiSet(h, "ib_bg_ink", gUi_fnInk(bBg and bg))
	ScriptCB_UiSet(h, "ib_bg_a", bBg and ConsoleUi_fnAlpha(bg) or 1)
	local text = show and (ib.Text1 or ib.Text)
	ConsoleUi_fnLinesSlot(h, "it", text)
	if(show) then
		local x, y = ConsoleUi_fnBoxGeo(h, "ib_b", ib)
		ConsoleUi_fnSetRect(h, "ib_g", ConsoleUi_fnObjRect(bg, x, y))
		ConsoleUi_fnTextGeo(h, "ib_x", text, x, y)
		ScriptCB_UiSet(h, "ib_on", true)
	end
end

function ConsoleUi_fnMissionSync(this)
	if(not this.bUi) then
		return
	end
	local h = this.uiHandle
	ConsoleUi_fnListMouseOff(this)
	ConsoleUi_fnPrompts(this)
	ConsoleUi_fnPrompt(this, "pw", this.Helptext_Password)
	ConsoleUi_fnTextSlot(h, "st", this.title)
	local id = ""
	if(this.listbox) then
		id = ConsoleUi_fnListDataOf(this, this.listbox, this.uiListKey, this, ConsoleUi_tListMission, 1)
		if(not id) then
			return
		end
	end
	local i
	for i = 1, table.getn(ConsoleUi_tPanes) do
		local pane = ConsoleUi_tPanes[i]
		local lb = this[pane.part]
		if(lb) then
			local r = ConsoleUi_fnListDataOf(this, lb, pane.key, this.uiPane[pane.w], ConsoleUi_tPaneNames[pane.w], 1)
			if(not r) then
				return
			end
			if(r ~= "") then
				id = r
			end
		end
	end
	ConsoleUi_fnInfobox(this)
	if(this.uiLayout) then
		ConsoleUi_fnVButtons(this, id)
	else
		gUi_fnFocus(this, id)
	end
end

function ConsoleUi_fnMissionScreen(all, key, layoutName)
	local d = {
		rml = "ps2_mission.rml",
		parts = ConsoleUi_fnPartsOf(all),
		open = function(this)
			this.uiListKey = key
			ConsoleUi_fnMissionOpen(this)
		end,
		mouse = ConsoleUi_fnListMouse,
		move = ConsoleUi_fnMissionMove,
		sync = ConsoleUi_fnMissionSync,
	}
	if(layoutName) then
		d.layout = function(this)
			return _G[layoutName]
		end
	end
	return d
end

ConsoleUi_Screens.ifs_missionselect = ConsoleUi_fnMissionScreen({ "MapListbox", "ModeListbox", "EraListbox", "PlayListbox",
	"InfoboxBot", "buttons", "Helptext_Back", "Helptext_Accept" }, nil, "ifs_ms_CommandButton_layout")
ConsoleUi_Screens.ifs_instant_options = ConsoleUi_fnMissionScreen({ "listbox", "InfoboxBot", "Helptext_Password",
	"Helptext_Back", "Helptext_Accept" }, "textitem")
ConsoleUi_Screens.ifs_sp_briefing = ConsoleUi_fnMissionScreen({ "title", "listbox", "Helptext_Back", "Helptext_Accept" },
	"showstr")

function ConsoleUi_fnGcText(h, key, obj, bWant)
	local show = (bWant and type(obj) == "table" and gUi_fnWant(obj)) and true or false
	ScriptCB_UiSet(h, key .. "_show", show)
	ScriptCB_UiSet(h, key .. "_text", show and ConsoleUi_fnLine(gUi_fnWrapText(obj)) or gUi_fnText(""))
	ScriptCB_UiSet(h, key .. "_ink", gUi_fnInk(show and obj))
	ScriptCB_UiSet(h, key .. "_a", show and ConsoleUi_fnAlpha(obj) or 1)
end

function ConsoleUi_fnGcLines(h, key, obj, bWant)
	local show = (bWant and type(obj) == "table" and gUi_fnWant(obj)) and true or false
	ScriptCB_UiSet(h, key .. "_show", show)
	ScriptCB_UiSet(h, key .. "_ink", gUi_fnInk(show and obj))
	ScriptCB_UiSet(h, key .. "_a", show and ConsoleUi_fnAlpha(obj) or 1)
	return ScriptCB_UiSetList(h, key .. "_lines", show and ConsoleUi_fnSplitLines(ConsoleUi_fnLine(gUi_fnWrapText(obj))) or {})
end

function ConsoleUi_fnGcTex(img)
	local tex = type(img) == "table" and (img.uiTexture or img.texture)
	if(type(tex) ~= "string" or not string.find(tex, "^[%w_]+$")) then
		return nil
	end
	return tex
end

function ConsoleUi_fnGcIcon(h, key, img, bWant)
	local tex = bWant and ConsoleUi_fnGcTex(img)
	local show = (tex and gUi_fnWant(img)) and true or false
	ScriptCB_UiSet(h, key .. "_show", show)
	ScriptCB_UiSet(h, key .. "_tex", gUi_fnUStr(show and tex or ""))
	ScriptCB_UiSet(h, key .. "_ink", gUi_fnInk(show and img))
	ScriptCB_UiSet(h, key .. "_a", show and ConsoleUi_fnAlpha(img) or 1)
end

function ConsoleUi_fnGcTab(h, k, tab)
	local b = gUi_fnWant(tab)
	ConsoleUi_fnGcIcon(h, k .. "b", tab and tab.button, b)
	ConsoleUi_fnGcText(h, k .. "t", tab and tab.text, b)
end

ConsoleUi_tGcRows = { { "b", "battle" }, { "p", "planet" }, { "t", "total" } }

function ConsoleUi_fnGcResult(h, k, win)
	local b = gUi_fnWant(win) and true or false
	ScriptCB_UiSet(h, k .. "_show", b)
	ConsoleUi_fnGcText(h, k .. "n", win and win.name, b)
	local i
	for i = 1, table.getn(ConsoleUi_tGcRows) do
		local row = win and win[ConsoleUi_tGcRows[i][2]]
		local br = b and gUi_fnWant(row)
		local c = k .. ConsoleUi_tGcRows[i][1]
		ConsoleUi_fnGcText(h, c .. "d", row and row.description, br)
		ConsoleUi_fnGcText(h, c .. "r", row and row.resources, br)
	end
end

function ConsoleUi_fnGcSide(h, k, team)
	local b = gUi_fnWant(team)
	ConsoleUi_fnGcIcon(h, k .. "i", team and team.icon, b)
	ConsoleUi_fnGcText(h, k, team and team.text, b)
end

function ConsoleUi_fnGcPlayers(this)
	local list = {}
	local pl = this.players
	if(not (gUi_fnWant(pl) and this.controllerTeam)) then
		return list
	end
	local i
	for i = 0, 3 do
		local p = pl[i]
		local side = this.controllerTeam[i]
		if(p and gUi_fnWant(p) and (side == 1 or side == 2)) then
			table.insert(list, { i = i, side = side, text = ConsoleUi_fnLine(gUi_fnWrapText(p)), ink = gUi_fnInk(p),
				a = ConsoleUi_fnAlpha(p) })
		end
	end
	return list
end

function ConsoleUi_fnGcEnd(this, h)
	local m = this.message
	local b = gUi_fnWant(m) and true or false
	local img = m and m.image
	ScriptCB_UiSet(h, "em_show", b)
	ConsoleUi_fnGcIcon(h, "ei", img, b)
	ScriptCB_UiSet(h, "ei_def", (img and (tonumber(img.uvs_t) or 0) > 0) and true or false)
	return ConsoleUi_fnGcLines(h, "et", m and m.text, b)
end

function ConsoleUi_fnGcPrompt(this, key, act, tag)
	ConsoleUi_fnPrompt(this, key, gUi_fnWant(act) and act[tag] or nil)
end

ConsoleUi_tGcTexts = { "t", "st", "lb", "lt", "rb", "rt", "pi", "pn", "pr", "dc", "ds", "it", "s1", "s1i", "s2", "s2i",
	"ei", "et", "pm", "pa", "pb", "ph", "r1n", "r1bd", "r1br", "r1pd", "r1pr", "r1td", "r1tr", "r2n", "r2bd", "r2br",
	"r2pd", "r2pr", "r2td", "r2tr" }

function ConsoleUi_fnGcOpen(this)
	local h = this.uiHandle
	ScriptCB_UiSet(h, "lay", gUi_fnUStr(this.uiName))
	local i
	for i = 1, table.getn(ConsoleUi_tGcTexts) do
		ScriptCB_UiSet(h, ConsoleUi_tGcTexts[i] .. "_a", 1)
	end
	if(not ConsoleUi_fnBlankKeys(h, { "w_show", "r1_show", "r2_show", "em_show", "ei_def" }, ConsoleUi_tGcTexts,
		{ "it_lines", "et_lines", "splayers" })) then
		gUi_fnRefused(this)
	end
end

function ConsoleUi_fnGcSync(this)
	if(not this.bUi) then
		return
	end
	local h = this.uiHandle
	local act = this.action
	ConsoleUi_fnGcPrompt(this, "pm", act, "misc")
	ConsoleUi_fnGcPrompt(this, "pa", act, "accept")
	ConsoleUi_fnGcPrompt(this, "pb", act, "back")
	ConsoleUi_fnGcPrompt(this, "ph", act, "help")
	local t = this.title
	local bArt = this.tableft and true or false
	ConsoleUi_fnGcText(h, "t", t and t.text, bArt and gUi_fnWant(t))
	ConsoleUi_fnGcText(h, "st", t and t.text, (not bArt) and gUi_fnWant(t))
	ConsoleUi_fnGcTab(h, "l", this.tableft)
	ConsoleUi_fnGcTab(h, "r", this.tabright)
	ConsoleUi_fnGcArt(h, "ga", t)
	ConsoleUi_fnGcArt(h, "gl", this.tableft)
	ConsoleUi_fnGcArt(h, "gr", this.tabright)
	local p = this.player
	local bP = gUi_fnWant(p)
	ConsoleUi_fnGcIcon(h, "pi", p and p.icon, bP)
	ConsoleUi_fnGcText(h, "pn", p and p.name, bP)
	ConsoleUi_fnGcText(h, "pr", p and p.resources, bP)
	ScriptCB_UiSet(h, "w_show", gUi_fnWant(this.window) and true or false)
	local dsc = this.description
	ConsoleUi_fnGcText(h, "dc", dsc and dsc.caption, gUi_fnWant(dsc))
	ConsoleUi_fnGcText(h, "ds", dsc and dsc.subcaption, gUi_fnWant(dsc))
	ConsoleUi_fnGcResult(h, "r1", this.player_result)
	ConsoleUi_fnGcResult(h, "r2", this.enemy_result)
	ConsoleUi_fnGcSide(h, "s1", this.team1)
	ConsoleUi_fnGcSide(h, "s2", this.team2)
	local info = this.info
	local bLists = ConsoleUi_fnGcLines(h, "it", info and info.text, gUi_fnWant(info))
	bLists = ScriptCB_UiSetList(h, "splayers", ConsoleUi_fnGcPlayers(this)) and bLists
	bLists = ConsoleUi_fnGcEnd(this, h) and bLists
	if(not bLists) then
		gUi_fnRefused(this)
	end
end

function ConsoleUi_fnGcArt(h, key, c)
	local gx, gy = 0, 0
	if(type(c) == "table" and c.cp) then
		gx, gy = ConsoleUi_fnSnapGroup(c)
	end
	ConsoleUi_fnArtGeo(h, key, type(c) == "table" and c.text, gx, gy)
end

function ConsoleUi_fnGcScreen(all)
	return {
		rml = "ps2_gc.rml",
		parts = ConsoleUi_fnPartsOf(all),
		open = ConsoleUi_fnGcOpen,
		sync = ConsoleUi_fnGcSync,
	}
end

ConsoleUi_Screens.ifs_freeform_fleet = ConsoleUi_fnGcScreen({ "title", "player", "info", "window", "description", "tableft",
	"tabright", "action" })
ConsoleUi_Screens.ifs_freeform_focus = ConsoleUi_Screens.ifs_freeform_fleet
ConsoleUi_Screens.ifs_freeform_summary = ConsoleUi_Screens.ifs_freeform_fleet
ConsoleUi_Screens.ifs_freeform_purchase_tech = ConsoleUi_Screens.ifs_freeform_fleet
ConsoleUi_Screens.ifs_freeform_purchase_unit = ConsoleUi_Screens.ifs_freeform_fleet
ConsoleUi_Screens.ifs_freeform_battle = ConsoleUi_Screens.ifs_freeform_fleet
ConsoleUi_Screens.ifs_freeform_battle_card = ConsoleUi_Screens.ifs_freeform_fleet
ConsoleUi_Screens.ifs_freeform_result = ConsoleUi_fnGcScreen({ "title", "player", "info", "window", "description",
	"tableft", "tabright", "action", "player_result", "enemy_result" })
ConsoleUi_Screens.ifs_freeform_sides = ConsoleUi_fnGcScreen({ "title", "team1", "team2", "players", "action" })
ConsoleUi_Screens.ifs_freeform_end = ConsoleUi_fnGcScreen({ "message" })
ConsoleUi_Screens.ifs_campaign_battle = ConsoleUi_Screens.ifs_freeform_fleet
ConsoleUi_Screens.ifs_campaign_battle_card = ConsoleUi_Screens.ifs_freeform_fleet
ConsoleUi_Screens.ifs_campaign_summary = ConsoleUi_Screens.ifs_freeform_fleet

function ConsoleUi_fnGcLoadOpen(this)
	local h = this.uiHandle
	this.uiListFirst = nil
	this.uiListHitFirst = nil
	ScriptCB_UiSet(h, "lay", gUi_fnUStr(this.uiName))
	ConsoleUi_fnBlankGeo(h, "lg", ConsoleUi_tGeoRects)
	if(not ConsoleUi_fnBlankKeys(h, { "lw_show", "m_top", "m_bot" }, { "lt", "ng", "pd", "pb", "pa" },
		{ "rows", "slots" })) then
		gUi_fnRefused(this)
	end
end

ConsoleUi_tListGcLoad = { show = "lw_show", title = "lt", mt = "m_top", mb = "m_bot", rows = "rows", slots = "slots",
	list = "lw_list", row = "li_", icons = { "TypeIcon" }, texts = { "DateStr" }, geo = "lg", cells = 1 }

ConsoleUi_tListCustom = { show = "lw_show", title = "lt", mt = "m_top", mb = "m_bot", rows = "rows", slots = "slots",
	list = "lw_list", row = "li_", geo = "lg", cells = 1 }

function ConsoleUi_fnGcLoadSync(this)
	if(not this.bUi) then
		return
	end
	ConsoleUi_fnListMouseOff(this)
	ConsoleUi_fnPrompts(this)
	ConsoleUi_fnPrompt(this, "pd", this.Helptext_Delete)
	ConsoleUi_fnTextSlot(this.uiHandle, "ng", this.nogames)
	ConsoleUi_fnListDataOf(this, this.listbox, this.uiListKey, this, this.uiListNames)
end

function ConsoleUi_fnGcLoadScreen(all, key, names)
	return {
		rml = "ps2_gc_load.rml",
		parts = ConsoleUi_fnPartsOf(all),
		open = function(this)
			this.uiListKey = key
			this.uiListNames = names
			ConsoleUi_fnGcLoadOpen(this)
		end,
		mouse = ConsoleUi_fnListMouse,
		move = ConsoleUi_fnListMove,
		sync = ConsoleUi_fnGcLoadSync,
	}
end

ConsoleUi_Screens.ifs_freeform_customsetup = ConsoleUi_fnGcLoadScreen({ "listbox", "Helptext_Back", "Helptext_Accept" },
	"textitem", ConsoleUi_tListCustom)
ConsoleUi_Screens.ifs_freeform_load = ConsoleUi_fnGcLoadScreen({ "listbox", "nogames", "Helptext_Back", "Helptext_Accept",
	"Helptext_Delete" }, "NameStr", ConsoleUi_tListGcLoad)
ConsoleUi_Screens.ifs_campaign_load = ConsoleUi_Screens.ifs_freeform_load

function ConsoleUi_fnTextIn(h, key, obj, parent)
	if(parent and not gUi_fnWant(parent)) then
		obj = nil
	end
	ConsoleUi_fnTextSlot(h, key, obj)
end

function ConsoleUi_fnPromptRich(this, key, c)
	ConsoleUi_fnPrompt(this, key, c)
	if(type(c) == "table" and c.helpstr and gUi_fnWant(c)) then
		ScriptCB_UiSet(this.uiHandle, key .. "_text", ConsoleUi_fnMagic(c.helpstr, gUi_fnWrapText(c.helpstr)))
	end
end

ConsoleUi_tColNames = { show = "lw_show", title = "lt", mt = "m_top", mb = "m_bot", rows = "crows", slots = "slots",
	list = "lw_clist", row = "li_", irows = "cicons", ilist = "lw_cicons", irow = "ic_", geo = "lg" }

function ConsoleUi_fnColNames(texts, icons)
	local names = {}
	local k, v
	for k, v in pairs(ConsoleUi_tColNames) do
		names[k] = v
	end
	names.cols = texts
	names.cicons = icons
	return names
end

function ConsoleUi_fnColSync(this)
	if(not this.bUi) then
		return
	end
	local h = this.uiHandle
	local d = this.uiCol
	ConsoleUi_fnListMouseOff(this)
	ConsoleUi_fnListPrompts(this)
	local i
	for i = 1, table.getn(d.prompts) do
		local p = d.prompts[i]
		if(p[3]) then
			ConsoleUi_fnPromptRich(this, p[1], this[p[2]])
		else
			ConsoleUi_fnPrompt(this, p[1], this[p[2]])
		end
	end
	for i = 1, table.getn(d.texts) do
		local obj, parent = ConsoleUi_fnPath(this, d.texts[i][2])
		ConsoleUi_fnTextIn(h, d.texts[i][1], obj, parent)
	end
	if(d.xs) then
		for i = 1, table.getn(d.xs) do
			local obj = this[d.xs[i][2]]
			local x = obj and obj.cp and ConsoleUi_fnSnapPos(obj) or 0
			ScriptCB_UiSet(h, d.xs[i][1] .. "_x", gUi_fnUStr(x .. "dp"))
		end
	end
	local hc = d.heads and this[d.heads[1]]
	for i = 1, 5 do
		local name = d.heads and d.heads[i + 1]
		ConsoleUi_fnTextIn(h, "hd" .. i, hc and name and hc[name], hc)
	end
	local ht = 0
	if(type(hc) == "table" and hc.cp) then
		local hx, hy = ConsoleUi_fnSnapGroup(hc)
		local _, t = ConsoleUi_fnObjRect(hc[d.heads[2]], hx, hy)
		ht = t
	end
	ScriptCB_UiSet(h, "hd_t", ConsoleUi_fnDp(ht))
	local info = d.info and this[d.info]
	ScriptCB_UiSet(h, "iw_show", (info and gUi_fnWant(info)) and true or false)
	ScriptCB_UiSet(h, "iw_a", ConsoleUi_fnAlpha(info))
	ConsoleUi_fnTextIn(h, "it", info and info.titleBarElement, info)
	local ix, iy = 0, 0
	if(info) then
		ix, iy = ConsoleUi_fnWinGeo(h, "iw", info)
	end
	ScriptCB_UiSet(h, "iw_on", info and true or false)
	for i = 1, 12 do
		ConsoleUi_fnTextIn(h, "if" .. i, info and info[i], info)
		ConsoleUi_fnSetRect(h, "if" .. i .. "_g", ConsoleUi_fnObjRect(info and info[i], ix, iy))
	end
	ScriptCB_UiSet(h, "gsl_show", gUi_fnWant(this.Gamespy_IconL) and true or false)
	ScriptCB_UiSet(h, "gsr_show", gUi_fnWant(this.Gamespy_IconR) and true or false)
	ScriptCB_UiSet(h, "lw_a", ConsoleUi_fnAlpha(this.listbox))
	ScriptCB_UiSet(h, "col_show", (this.listbox and d.names.cols) and true or false)
	local r1 = this.listbox and type(this.listbox[1]) == "table" and this.listbox[1]
	local iy = r1 and ConsoleUi_fnRowTop(r1) or 0
	for i = 1, table.getn(d.names.cols or {}) do
		ConsoleUi_fnFontOf(h, "cc" .. i, r1 and r1[d.names.cols[i]])
		ConsoleUi_fnCellGeo(h, "cc" .. i .. "_", r1 and r1[d.names.cols[i]], iy)
	end
	if(not this.uiLayout) then
		ConsoleUi_fnListDataOf(this, this.listbox, d.key, this, d.names)
		return
	end
	local id = ConsoleUi_fnListDataOf(this, this.listbox, d.key, this, d.names, 1)
	if(not id) then
		return
	end
	local bMenu = gUi_fnWant(this.buttons) and true or false
	ConsoleUi_fnVButtons(this, id, not bMenu)
	if(not bMenu) then
		gUi_fnFocus(this, id)
	end
end

function ConsoleUi_fnPath(this, path)
	local obj, parent = this, nil
	local k
	for k in string.gfind(path, "[^%.]+") do
		parent = obj
		obj = type(obj) == "table" and obj[k] or nil
	end
	if(parent == this) then
		parent = nil
	end
	return obj, parent
end

function ConsoleUi_fnColScreen(all, col)
	return {
		rml = "ps2_list.rml",
		layout = col.layout,
		parts = ConsoleUi_fnPartsOf(all),
		open = function(this)
			this.uiCol = col
			ConsoleUi_fnListOpen(this)
		end,
		mouse = ConsoleUi_fnListMouse,
		move = ConsoleUi_fnListMove,
		sync = ConsoleUi_fnColSync,
	}
end

ConsoleUi_Screens.ifs_mp_sessionlist = ConsoleUi_fnColScreen({ "listbox", "info", "ResortButtons", "title", "Gamespy_IconL",
	"Gamespy_IconR", "Helptext_R2", "Helptext_Refresh", "Helptext_SortMode", "Helptext_Back", "Helptext_Accept" }, {
	key = "namefield",
	names = ConsoleUi_fnColNames({ "numplayers", "map", "pingtext" }, { "isfavorite", "lockedgame" }),
	heads = { "ResortButtons", "favoriteLabel", "gamenameLabel", "numplayersLabel", "mapnameLabel", "pingLabel" },
	info = "info",
	texts = { { "tt", "title" } },
	prompts = { { "p2", "Helptext_R2" }, { "pf", "Helptext_Refresh" }, { "ps", "Helptext_SortMode", 1 } },
})
ConsoleUi_Screens.ifs_mp_lobby = ConsoleUi_fnColScreen({ "listbox", "columnheaders", "title", "IPAddr", "ServerName",
	"Helptext_Misc", "Helptext_Back", "Helptext_Accept" }, {
	key = "namefield",
	names = ConsoleUi_fnColNames({ "teamfield", "pingfield", "killsfield" }, { "voiceSendField", "voiceReceiveField" }),
	heads = { "columnheaders", "namefield", "teamfield", "pingfield", "voiceSendField", "voiceReceiveField" },
	texts = { { "tt", "title" }, { "sn", "ServerName" }, { "ip", "IPAddr" } },
	prompts = { { "pm", "Helptext_Misc" } },
})
ConsoleUi_Screens.ifs_mp_lobby_quick = ConsoleUi_fnColScreen({ "launching" }, {
	names = ConsoleUi_tColNames,
	texts = { { "lq", "launching" } },
	prompts = {},
})
ConsoleUi_Screens.ifs_mp_autonet = ConsoleUi_fnColScreen({ "Helptext_Back", "Helptext_Accept" }, {
	names = ConsoleUi_tColNames,
	texts = {},
	prompts = {},
})
ConsoleUi_Screens.ifs_mpgs_friends = ConsoleUi_fnColScreen({ "title", "listbox", "infobox", "buttons", "Helptext_Back",
	"Helptext_Accept" }, {
	key = "namefield",
	names = ConsoleUi_tListMain,
	layout = function(this)
		return gsfriends_vbutton_layout
	end,
	info = "infobox",
	texts = { { "tt", "title" }, { "ib", "infobox.text" } },
	prompts = {},
})
ConsoleUi_Screens.ifs_mpps2_netconfig = ConsoleUi_fnColScreen({ "listbox", "noconfigs", "Helptext_AddEdit",
	"Helptext_Back", "Helptext_Accept" }, {
	key = "NumberStr",
	names = ConsoleUi_fnColNames({ "manufacturerentry", "deviceentry", "commententry" }, {}),
	texts = { { "nc", "noconfigs" } },
	prompts = { { "pd", "Helptext_AddEdit" } },
})
ConsoleUi_Screens.ifs_mpps2_optimatch = ConsoleUi_fnColScreen({ "listbox", "GameSearchTitle", "GameSearchName",
	"Helptext_Reset", "Helptext_Gamename", "Helptext_Back", "Helptext_Accept" }, {
	key = "textitem",
	names = ConsoleUi_tListMain,
	texts = { { "gt", "GameSearchTitle" }, { "gn", "GameSearchName" } },
	xs = { { "gt", "GameSearchTitle" }, { "gn", "GameSearchName" } },
	prompts = { { "pg", "Helptext_Gamename" } },
})

function ConsoleUi_fnScaleX(obj)
	local font = type(obj) == "table" and obj.uiFont or "gamefont_small"
	local sx = type(obj) == "table" and tonumber(obj.uiHScale) or 1
	if(sx == 1) then
		return gUi_fnUStr(font)
	end
	return gUi_fnUStr(string.format("%s-x%.4f", font, sx))
end

function ConsoleUi_fnRowText(obj)
	return ConsoleUi_fnLine(gUi_fnWrapText(obj))
end

function ConsoleUi_fnCareerStats(column, layout, list)
	local n = gUi_fnWant(column) and layout.showcount or 0
	local i
	for i = 1, n do
		local row = column[i]
		local r = list[i] or {}
		r.show = IFObj_fnGetVis(row) and true or false
		r.label = ConsoleUi_fnRowText(row.labelstr)
		r.li = gUi_fnInk(row.labelstr)
		r.ls = ConsoleUi_fnScaleX(row.labelstr)
		r.value = ConsoleUi_fnRowText(row.contentsstr)
		r.vi = gUi_fnInk(row.contentsstr)
		r.vs = ConsoleUi_fnScaleX(row.contentsstr)
		list[i] = r
	end
	i = n + 1
	while(list[i]) do
		list[i] = nil
		i = i + 1
	end
	return list
end

function ConsoleUi_fnCareerMedals(this, p, column, layout, list)
	local n = gUi_fnWant(column) and layout.showcount or 0
	local first = layout.FirstShownIdx or 1
	local cur = n > 0 and layout.CursorIdx and gUi_fnWant(column.cursor) and (layout.CursorIdx - first + 1)
	local id = ""
	local i
	for i = 1, n do
		local row = column[i]
		local r = list[i] or {}
		r.n = i
		r.show = IFObj_fnGetVis(row) and true or false
		r.cur = (i == cur)
		r.label = ConsoleUi_fnRowText(row.labelustr)
		r.li = gUi_fnInk(row.labelustr)
		r.ls = ConsoleUi_fnScaleX(row.labelustr)
		r.v1 = ConsoleUi_fnRowText(row.val1str)
		r.i1 = gUi_fnInk(row.val1str)
		r.v2 = ConsoleUi_fnRowText(row.val2str)
		r.i2 = gUi_fnInk(row.val2str)
		r.vs = ConsoleUi_fnScaleX(row.val2str)
		list[i] = r
		this.uiFocusIds["cm" .. p .. "_" .. i] = ConsoleUi_fnCareerHover
		if(r.cur) then
			id = "cm" .. p .. "_" .. i
		end
	end
	i = n + 1
	while(list[i]) do
		list[i] = nil
		i = i + 1
	end
	return list, id
end

function ConsoleUi_fnCareerHover(this, id, bMoved)
	local _, _, p, n = string.find(id or "", "^cm(%d)_(%d+)$")
	p = tonumber(p)
	local mb = this.medalBox
	local column = p and ((p == 1 and mb.leftColumn) or (p == 2 and mb.rightColumn))
	if(column and gUi_fnWant(mb)) then
		ConsoleUi_fnListHoverOf(this, column, this.uiPane[p], "i", tonumber(n), bMoved)
	end
end

function ConsoleUi_fnCareerMove(this, id)
	ConsoleUi_fnCareerHover(this, id, 1)
end

function ConsoleUi_fnCareerOpen(this)
	this.uiPane = { {}, {} }
	this.uiCareer = { {}, {}, {}, {} }
	ConsoleUi_fnListOpen(this)
end

function ConsoleUi_fnCareerSync(this)
	if(not this.bUi) then
		return
	end
	local h = this.uiHandle
	local sb, mb, ib = this.statBox, this.medalBox, this.infoBox
	if(type(sb) ~= "table" or type(mb) ~= "table" or type(ib) ~= "table") then
		gUi_fnRefused(this)
		return
	end
	local t = this.uiCareer
	ConsoleUi_fnListMouseOff(this)
	ConsoleUi_fnListPrompts(this)
	ConsoleUi_fnTextSlot(h, "tt", this.title)
	ScriptCB_UiSet(h, "cs_show", true)
	ScriptCB_UiSet(h, "cb_show", (this.title and this.title.uiBg and gUi_fnWant(this.title)) and true or false)
	ScriptCB_UiSet(h, "w1_show", (gUi_fnWant(sb) and gUi_fnWant(sb.window)) and true or false)
	ScriptCB_UiSet(h, "w2_show", (gUi_fnWant(mb) and gUi_fnWant(mb.window)) and true or false)
	ScriptCB_UiSet(h, "w3_show", (gUi_fnWant(ib) and gUi_fnWant(ib.window)) and true or false)
	ConsoleUi_fnTextIn(h, "cml", mb.label, mb)
	ConsoleUi_fnTextIn(h, "ci", ib.text, ib)
	local bMb = gUi_fnWant(mb)
	local ml, id1 = ConsoleUi_fnCareerMedals(this, 1, bMb and mb.leftColumn, CareerStats_medalbox_leftcolumn_layout,
		t[3])
	local mr, id2 = ConsoleUi_fnCareerMedals(this, 2, bMb and mb.rightColumn, CareerStats_medalbox_rightcolumn_layout,
		t[4])
	local bSb = gUi_fnWant(sb)
	local sl = ConsoleUi_fnCareerStats(bSb and sb.leftColumn, CareerStats_statbox_leftcolumn_layout, t[1])
	local sr = ConsoleUi_fnCareerStats(bSb and sb.rightColumn, CareerStats_statbox_rightcolumn_layout, t[2])
	if(not (ScriptCB_UiSetList(h, "cs1", sl) and ScriptCB_UiSetList(h, "cs2", sr) and
		ScriptCB_UiSetList(h, "cm1", ml) and ScriptCB_UiSetList(h, "cm2", mr))) then
		gUi_fnRefused(this)
		return
	end
	gUi_fnFocus(this, (id1 ~= "" and id1) or id2)
end

ConsoleUi_Screens.ifs_careerstats = {
	rml = "ps2_list.rml",
	parts = ConsoleUi_fnPartsOf({ "title", "statBox", "medalBox", "infoBox", "Helptext_Back", "Helptext_Accept" }),
	open = ConsoleUi_fnCareerOpen,
	mouse = ConsoleUi_fnListMouse,
	move = ConsoleUi_fnCareerMove,
	sync = ConsoleUi_fnCareerSync,
}

function ConsoleUi_fnPopupShown()
	if(ScriptCB_IsErrorBoxOpen()) then
		return Popup_Error
	end
	return gCurPopup
end

function ConsoleUi_fnPopupPick(tag)
	local popup = ConsoleUi_fnPopupShown()
	local btn = type(tag) == "string" and gConsoleUiPopup.byTag[tag]
	if(not (popup and popup.bUiMirror and btn and popup.buttons and popup.buttons[tag] == btn)) then
		return nil
	end
	gUi_fnButton(btn)
	return popup.CurButton == tag and popup
end

function ConsoleUi_fnPopupPress(this, id, tag)
	local popup = ConsoleUi_fnPopupPick(tag)
	if(popup) then
		popup:Input_Accept()
	end
end

function ConsoleUi_fnPopupHover(this, id)
	local popup = ConsoleUi_fnPopupShown()
	local before = popup and popup.CurButton
	local _, _, tag = string.find(id or "", "^vb_(.+)$")
	if(ConsoleUi_fnPopupPick(tag) and before ~= tag) then
		ScriptCB_SndPlaySound("shell_select_change")
	end
end

gConsoleUiPopup = {
	OnUiEvent = gUi_fnOnEvent,
	uiCalls = { pb = ConsoleUi_fnPopupPress },
	uiFocusIds = {},
	byTag = {},
	tags = {},
}

ConsoleUi_tPopups = {
	Popup_Ok = 1,
	Popup_Ok_Large = 1,
	Popup_YesNo = 1,
	Popup_YesNo_Large = 1,
	Popup_YesNo_Gamespy = 1,
	Popup_Ask_Historical = 1,
	Popup_Busy = 1,
	Popup_LoadSave = 1,
	Popup_LoadSave2 = 1,
	Popup_Tutorial = 1,
	Popup_Error = 1,
}

function ConsoleUi_fnPopupParts(popup, bHide)
	local parts = { popup.skin, popup.title, popup.buttons, popup.BusyTimeStr }
	local i
	for i = 1, 4 do
		gUi_fnHold(parts[i], bHide)
	end
end

function ConsoleUi_fnPopupMirror(popup, bOn)
	if(bOn) then
		if(not popup.bUiMirror) then
			popup.bUiMirror = 1
			popup.uiHandleMouse = popup.HandleMouse
			popup.HandleMouse = function() end
		end
	elseif(popup.bUiMirror) then
		popup.bUiMirror = nil
		popup.HandleMouse = popup.uiHandleMouse
		popup.uiHandleMouse = nil
	end
	ConsoleUi_fnPopupParts(popup, bOn)
end

function ConsoleUi_fnPopupAttach(popup)
	local bUi = gUi_bCapable and ConsoleUi_tPopups[popup.name] and gCurScreenTable and gCurScreenTable.bUi and
		not gConsoleUiPopup.bFailed
	if(bUi and not gConsoleUiPopup.handle) then
		gConsoleUiPopup.handle = ScriptCB_UiOpen("ps2_popup.rml", "gConsoleUiPopup")
		gConsoleUiPopup.bFailed = not gConsoleUiPopup.handle
		if(gConsoleUiPopup.handle) then
			ScriptCB_UiOwnInput(gConsoleUiPopup.handle, true)
		end
	end
	bUi = bUi and gConsoleUiPopup.handle
	gConsoleUiPopup.uiHover = nil
	ConsoleUi_fnPopupMirror(popup, bUi)
	ConsoleUi_fnPopupSync()
end

function ConsoleUi_fnPopupTag(tag)
	local text = gConsoleUiPopup.tags[tag]
	if(not text) then
		text = ScriptCB_tounicode(tag)
		gConsoleUiPopup.tags[tag] = text
	end
	return text
end

function ConsoleUi_fnPopupByY(a, c)
	return a.uiPopupY < c.uiPopupY
end

function ConsoleUi_fnPopupButtons(popup)
	gConsoleUiPopup.list = gConsoleUiPopup.list or {}
	gConsoleUiPopup.shown = gConsoleUiPopup.shown or {}
	local list = gConsoleUiPopup.list
	local buttons = popup.buttons
	local shown = gConsoleUiPopup.shown
	local byTag = gConsoleUiPopup.byTag
	local k, b
	local ns = 0
	for k in pairs(byTag) do
		byTag[k] = nil
	end
	if(buttons and buttons.bUiWant) then
		for k, b in pairs(buttons) do
			if(type(b) == "table" and b.type == "button" and b.tag and b.cp and not b.hidden and gUi_fnWant(b)) then
				local _, y = ScriptCB_IFObj_GetPos(b.cp)
				b.uiPopupY = y or 0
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
	table.sort(shown, ConsoleUi_fnPopupByY)
	local n = table.getn(shown)
	local i
	for i = 1, n do
		local s = shown[i]
		local art = 2
		if(n > 1 and i == 1) then
			art = 1
		elseif(n > 1 and i == n) then
			art = 3
		end
		local rec = list[i] or {}
		rec.on = true
		rec.tag = ConsoleUi_fnPopupTag(s.tag)
		rec.text = gUi_fnWrapText(s.label)
		rec.art = art
		rec.ink = gUi_fnInk(s.label)
		local _, ah, ap = ConsoleUi_fnArt(s.label, 0)
		rec.h = ConsoleUi_fnDp(ah or tonumber(s.btnh) or 0)
		rec.pt = ConsoleUi_fnDp(ap or 0)
		list[i] = rec
		if(not gConsoleUiPopup.uiFocusIds["vb_" .. s.tag]) then
			gConsoleUiPopup.uiFocusIds["vb_" .. s.tag] = ConsoleUi_fnPopupHover
		end
	end
	gConsoleUiPopup.nButtons = math.max(gConsoleUiPopup.nButtons or 0, n)
	for i = n + 1, gConsoleUiPopup.nButtons do
		local rec = list[i] or {}
		rec.on = false
		rec.tag = ConsoleUi_fnPopupTag("")
		rec.text = gUi_fnText("")
		rec.art = 2
		rec.ink = gUi_fnUStr("#FFFFFF")
		rec.h = ConsoleUi_fnDp(0)
		rec.pt = ConsoleUi_fnDp(0)
		list[i] = rec
	end
	return list
end

function ConsoleUi_fnPopupSegs(popup)
	local src = gUi_fnWrapText(popup.title)
	if(gConsoleUiPopup.richSrc ~= src or gConsoleUiPopup.richTitle ~= popup.title) then
		gConsoleUiPopup.richSrc = src
		gConsoleUiPopup.richTitle = popup.title
		gConsoleUiPopup.richSegs = gUi_fnRich(popup.title, src)
	end
	local segs = gConsoleUiPopup.richSegs
	local n = table.getn(segs)
	gConsoleUiPopup.nSegs = math.max(gConsoleUiPopup.nSegs or 0, n)
	gConsoleUiPopup.segList = gConsoleUiPopup.segList or {}
	local list = gConsoleUiPopup.segList
	local i
	gConsoleUiPopup.emptySeg = gConsoleUiPopup.emptySeg or gUi_fnRichSeg("")
	for i = 1, gConsoleUiPopup.nSegs do
		list[i] = segs[i] or gConsoleUiPopup.emptySeg
	end
	return list
end

function ConsoleUi_fnPopupSkin(h, popup)
	local skin = popup.skin
	local tl = skin and skin.ChunkTL
	local tr = skin and skin.ChunkTR
	local l = tl and tonumber(tl.localpos_l)
	local r = tr and tonumber(tr.localpos_r)
	if(not (l and r)) then
		local w = tonumber(popup.width)
		l = w and w * -0.5
		r = w and w * 0.5
	end
	if(not (l and r and r > l and skin and skin.cp and popup.cp)) then
		ScriptCB_UiSet(h, "sk_on", false)
		return
	end
	local px = ScriptCB_IFObj_GetPos(popup.cp) or 0
	local sx = ScriptCB_IFObj_GetPos(skin.cp) or 0
	l = l + px + sx
	r = r + px + sx
	ScriptCB_UiSet(h, "sk_w", ConsoleUi_fnDp(r - l))
	ScriptCB_UiSet(h, "sk_l", ConsoleUi_fnDp(math.floor(l + 0.5) - l))
	ScriptCB_UiSet(h, "sk_r", ConsoleUi_fnDp(r - math.floor(r + 0.5)))
	ScriptCB_UiSet(h, "sk_on", true)
end

function ConsoleUi_fnPopupSync()
	local h = gConsoleUiPopup.handle
	if(not h) then
		return
	end
	if(not (gCurScreenTable and gCurScreenTable.bUi)) then
		if(gCurPopup and gCurPopup.bUiMirror) then
			ConsoleUi_fnPopupMirror(gCurPopup, nil)
		end
		if(Popup_Error and Popup_Error.bUiMirror) then
			ConsoleUi_fnPopupMirror(Popup_Error, nil)
		end
	end
	local popup = ConsoleUi_fnPopupShown()
	local bShow = popup and popup.bUiMirror and popup.cp and ScriptCB_IFObj_GetVis(popup.cp) and
		(ScriptCB_IFObj_GetAlpha(popup.cp) or 1) > 0
	if(bShow) then
		local list = ConsoleUi_fnPopupButtons(popup)
		local line = popup.BusyTimeStr
		gConsoleUiPopup.buttons = popup.buttons
		if(not (ScriptCB_UiSetList(h, "buttons", list) and ScriptCB_UiSetList(h, "segs", ConsoleUi_fnPopupSegs(popup)))) then
			ScriptCB_UiClose(h)
			gConsoleUiPopup.bFailed = 1
			gConsoleUiPopup.handle = nil
			gConsoleUiPopup.bShown = nil
			ConsoleUi_fnPopupMirror(popup, nil)
			return
		end
		if(gConsoleUiPopup.namePopup ~= popup or not gConsoleUiPopup.bShown) then
			gConsoleUiPopup.namePopup = popup
			ScriptCB_UiSet(h, "name", gUi_fnUStr(popup.name or ""))
		end
		ConsoleUi_fnPopupSkin(h, popup)
		ScriptCB_UiSet(h, "minw", popup.fMinWidth and true or false)
		ScriptCB_UiSet(h, "line_show", (line and line.bUiWant) and true or false)
		ScriptCB_UiSet(h, "line", gUi_fnObjText(line))
		local focus = popup.CurButton and gConsoleUiPopup.byTag[popup.CurButton] and ("vb_" .. popup.CurButton) or ""
		if(gConsoleUiPopup.focused ~= focus or not gConsoleUiPopup.bShown) then
			gConsoleUiPopup.focused = focus
			ScriptCB_UiFocus(h, focus)
		end
	end
	bShow = bShow and true or false
	if(gConsoleUiPopup.bShown ~= bShow) then
		gConsoleUiPopup.bShown = bShow
		ScriptCB_UiShow(h, bShow)
		if(bShow) then
			ScriptCB_UiFocus(h, gConsoleUiPopup.focused or "")
		end
	end
end

function ConsoleUi_fnPopupUpdate(this, fDt)
	this.uiUpdate(this, fDt)
	if(this.bUiMirror) then
		ConsoleUi_fnPopupSync()
	end
end
