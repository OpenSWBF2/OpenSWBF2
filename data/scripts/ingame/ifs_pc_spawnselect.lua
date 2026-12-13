--
-- Copyright (c) 2005 Pandemic Studios, LLC. All rights reserved.
--


--This is the PC version of the charselect, which includes elements of the spawndisplay
-- all the if mode stuff has been removed, as there is no splitscreen for PC

-- Helper function. Builds the chunks for this screen programatically
-- (i.e. based on screensize). It makes and shoves things into the
-- 'this.Info' block, which is a container aligned to the right-middle
-- of the screen. Thus, within its space, x=0 is the right edge,
-- x=-100 is to its left. y=0 is the middle of the screen, y=-100 is
-- above that, y=100 is below.

function ifs_pc_SpawnSelect_fnBuildScreen(this, mode)

	-- Make a container that's aligned to the left-top of the screen
	-- to shove our stuff into
	this.Info = NewIFContainer {
		ScreenRelativeX = 0.0,
		ScreenRelativeY = 0.0,
		inert = 1, -- delete from Lua memory once pushed to C
	}

	this.BotInfo = NewIFContainer {
		ScreenRelativeX = 1.0,
		ScreenRelativeY = 1.0,
		inert = 1, -- delete from Lua memory once pushed to C
	}

	local w,h = ScriptCB_GetSafeScreenInfo() -- of the usable screen
	local MAX_CLASS_SLOTS = 10 -- must match MAX_CLASS_SLOTS in pcSpawnDisplay.h
	
	--make sure there's at least 7 slots, but not more than MAX_CLASS_SLOTS, depending on how many classes are available in the map
	local numSlots = math.min( math.max(7, GetTeamClassCount(1), GetTeamClassCount(2)), MAX_CLASS_SLOTS )
	
	local numClassesTeam1 = GetTeamClassCount(1)
	local numClassesTeam2 = Get
	
	local boxw, boxh, texth
	-- Scale a box based on screensize
	boxw = w * 0.35
	boxh = h * 0.03--could be too small
	local sideh =	h * 0.15
	local sidew =   w * 0.1    
	
	local okcancelw = w * 0.2
	local okcancelh = h * 0.03
	
	local unitcountw = w * 0.3
	local unitcounth = h * 0.2	
	
	local fontsize = "gamefont_tiny"
	local smallfontsize = "gamefont_tiny"
	local screenWidth, screenHeight = ScriptCB_GetScreenInfo()
	if screenHeight > 600 and screenHeight < 960 then
		fontsize = "gamefont_medium"
		smallfontsize = "gamefont_tiny"
	elseif screenHeight >= 960 then
		fontsize = "gamefont_large"
		smallfontsize = "gamefont_medium"
	end
	
	local SideXOffset = w * .1
	local SideYOffest = h * .17

	local buttonlabelheight = ScriptCB_GetFontHeight(fontsize) + 3				--magic number for a little padding
	local SlotYOffset = 15 + buttonlabelheight  --compensate for label height
	local SlotUnitNameOffsetX = w * .05 --will need the icon offset eventually
	local SlotTextOffsetX = SlotUnitNameOffsetX + 20

	local textheight = h/numSlots - boxh - buttonlabelheight

	this.uiFont = fontsize
	this.uiSmallFont = smallfontsize

	local popupWidth  = w * .3
	local popupHeight = h * .15
	local leftsideRot = 35
--Make two buttons for the two sides, (a frame and an bitmap for each)
	--These are the frames
	
	Icon0PosX = w/2 -- - sidew/2
	Icon1PosX = w/2 -- + sidew/2
	
	this.Info.SideIcon0 = NewBorderRect 
	{
			ZPos = 190, -- behind most
			x = w/2, 
			y = SideYOffest,
			width = sidew*2,
			height = sideh,
			alpha = 0,	-- invisible hotspot, here we come.
	}
	this.Info.SideIcon1 = NewBorderRect 
	{
			ZPos = 190, -- behind most
			x = w/2, 
			y = SideYOffest,
			width = sidew * 2,
			height = sideh,
			alpha = 0,
	}
	
--The two models
	this.Info.SideModel0 = NewIFModel {
		x = 0.0, y = 0.0,
--		x = Icon0PosX, y = SideYOffest,
		scale = 1.0,
		OmegaY = -0.3,
		lighting = 1,
		ColorR = 76, ColorG = 180, ColorB = 255,
	}
	this.Info.SideModel1 = NewIFModel {
		x = 0.0, y = 0.0,
--		x = Icon1PosX, y = SideYOffest,
		scale = 1.0,
		OmegaY = -0.3,
		lighting = 1,
		ColorR = 76, ColorG = 180, ColorB = 255,
	}
	
	
--Make two buttons for the Accept & Cancel button
--And the text that goes in them
	local okYPos = h - 0.1*h
	this.Info.Ok = NewPCIFButton
	{
		x = w/2,
		y = okYPos,

		btnw = okcancelw, 
		btnh = okcancelh,
		font = "gamefont_large", 
		bg_width = okcancelw,
		string = "ifs.SpawnDisplay.Spawn",
	}

	--displays the unit count, and optionally some extra info as to why
	--a character cannot select a character class
	this.Info.UnitCount = NewIFText
	{
		x = w/2 - unitcountw/2,
		y = okYPos - unitcounth,
		font = fontsize,
		halign = "hcenter",
		valign = "bottom",
	
		textw = unitcountw, -- usable area for text
		texth = unitcounth,
		font = fontsize,
		style = "shadow",
		ColorR = 255, ColorG = 255, ColorB = 255, -- white
		flashy = 0,
	}
	

	local i
	for i = 0,MAX_CLASS_SLOTS do
	
		local tag = string.format("SlotWindow%d",i)

		this.Info[tag] = NewButtonWindow 
		{ 
			ZPos = 200, 
			x = SlotUnitNameOffsetX +  SlotUnitNameOffsetX * 2.5,
			y = SlotYOffset + i * ( boxh + textheight + buttonlabelheight + 2 ),
			--ScreenRelativeX = 0.0, -- center
			--ScreenRelativeY = 0.0, 
			width = boxw,
			height = textheight + boxh,
			titleText = "ifs.profile.list",
			font = fontsize,
			buttonHeightPad = 1,
			buttonGutter = 1,
			titleOffsetX = 5,
		}
		
		this.Info[tag].bHotspot = 1
		this.Info[tag].fHotspotX = -0.5 * (boxw)
		this.Info[tag].fHotspotY = -0.5 * (textheight + boxh) - buttonlabelheight
		this.Info[tag].fHotspotW = boxw
		this.Info[tag].fHotspotH = textheight + boxh + buttonlabelheight

		this.Info[tag].InfoText = NewIFText  --the equipment/weapon text
		{  
			width = boxw,
			
			halign = "hcenter",
			valign = "vcenter",
			textw = boxw - boxh, -- usable area for text
			texth = textheight,
			font = smallfontsize,
			string = "InfoText",
			ColorR = 255, ColorG = 255, ColorB = 255, -- white
			flashy = 0,
		}
	
		--how many lines of text to squeeze into the info box
		local numLines = 4
		if numSlots > 7 and screenHeight < 960 then
			numLines = 3
		end
		
		local textscale = textheight / (numLines * ScriptCB_GetFontHeight(smallfontsize))
		--if textscale < 1 then
			this.Info[tag].InfoText.HScale = textscale
			this.Info[tag].InfoText.VScale = textscale
		--end
		this.Info[tag].uiScale = textscale
	end
end

function ifs_pc_SpawnSelect_fnUiLines(str)
	local lines = 1
	local p = gUi_fnWideFind(str, "\n\0", 1)
	while(p) do
		lines = lines + 1
		p = gUi_fnWideFind(str, "\n\0", p + 2)
	end
	return lines
end

function ifs_pc_SpawnSelect_fnUiBar(a)
	local k = math.floor(a * 255 + 0.5)
	gUi_tBarInk = gUi_tBarInk or {}
	local bar = gUi_tBarInk[k]
	if(not bar) then
		bar = gUi_fnUStr(string.format("#969696%02X", k))
		gUi_tBarInk[k] = bar
	end
	return bar
end

function ifs_pc_SpawnSelect_fnUiGeo(this)
	this.uiFrame = gUi_iFrame
	local info = this.Info
	local ox = gUi_fnScreenX(info.ScreenRelativeX or 0, 0)
	local oy = gUi_fnScreenY(info.ScreenRelativeY or 0, 0)
	local tf = this.uiFont or "gamefont_large"
	local sf = this.uiSmallFont or "gamefont_medium"
	local sh = ScriptCB_GetFontHeight(sf)
	this.uiWins = this.uiWins or {}
	this.uiTitles = this.uiTitles or {}
	this.uiInfos = this.uiInfos or {}
	local i
	for i = 0, 10 do
		local win = info["SlotWindow" .. i]
		local g = gUi_fnWin(win, ox, oy, tf, 1)
		local cx = g.l + g.w * 0.5
		local cy = g.t + g.h * 0.5
		local w = this.uiWins[i + 1] or {}
		w.show = false
		w.l = g.l
		w.t = g.t
		w.w = g.w
		w.h = g.h
		this.uiWins[i + 1] = w
		local t = this.uiTitles[i + 1] or {}
		t.show = false
		t.f = (gUi_tCellFont[tf] or 3)
		t.al = g.al
		t.at = g.at
		t.aw = g.aw
		t.ah = g.ah
		t.ap = 0
		t.cl = g.cl
		t.ct = g.ct
		t.cw = math.floor(win.uiTitleW or win.width)
		t.text = gUi_fnText("")
		t.ink = gUi_fnInk(win.titleBarElement)
		t.a = 1
		t.bar = ifs_pc_SpawnSelect_fnUiBar(1)
		this.uiTitles[i + 1] = t
		local it = win.InfoText
		local s = win.uiScale or 1
		local lh = math.floor(sh * s + 0.5)
		local n = this.uiInfos[i + 1] or {}
		n.show = false
		n.f = (gUi_tCellFont[sf] or 3)
		n.l = gUi_fnSnapX(cx + (it.x or 0))
		n.bt = gUi_fnSnapY(cy + (it.y or 0))
		n.bh = math.floor(it.uiTextH or 0)
		n.t = n.bt
		n.w = math.floor(it.uiTextW or 0) / s
		n.s = s
		n.lh = lh / s
		n.sh = lh
		n.dy = (gUi_fnTextShift(sf) + (sh - lh / s) * 0.5) * s
		n.text = gUi_fnText("")
		n.ink = gUi_fnInk(it)
		n.a = 1
		this.uiInfos[i + 1] = n
	end
	local uc = info.UnitCount
	local u = this.uiCount or {}
	u.f = (gUi_tCellFont[tf] or 3)
	u.l = gUi_fnSnapX(ox + (uc.x or 0))
	u.y = oy + (uc.y or 0)
	u.bh = math.floor(uc.uiTextH or 0)
	u.t = u.y
	u.w = math.floor(uc.uiTextW or 0)
	u.sx = 2 / math.sqrt(3) / gUi_fScale
	u.sy = 2 / math.sqrt(3) * gUi_fHu / gUi_fWu / gUi_fScale
	u.sl = u.l + u.sx
	u.st = u.t + u.sy
	u.text = gUi_fnText("")
	u.ink = gUi_fnInk(uc)
	u.a = 1
	this.uiCount = u
	this.uiCounts = this.uiCounts or {}
	this.uiOk = gUi_fnButtonRecord("ok", info.Ok, ox, oy, true, "gamefont_large")
	this.uiOks = this.uiOks or {}
	local back = this.Helptext_Back
	this.uiBack = nil
	if(back) then
		this.uiBack = gUi_fnButtonRecord(back.tag or "back", back, gUi_fnScreenX(back.ScreenRelativeX or 0, 0),
			gUi_fnScreenY(back.ScreenRelativeY or 0, 0), true, back.font)
	end
	this.uiBtns = this.uiBtns or {}
end

function ifs_pc_SpawnSelect_fnUiSync(this)
	if(not this.bUi) then
		return
	end
	if(this.uiFrame ~= gUi_iFrame) then
		ifs_pc_SpawnSelect_fnUiGeo(this)
	end
	local h = this.uiHandle
	local info = this.Info
	local i
	for i = 0, 10 do
		local win = info["SlotWindow" .. i]
		local bWin = IFObj_fnGetVis(win) and true or false
		this.uiWins[i + 1].show = bWin
		local tb = win.titleBarElement
		local t = this.uiTitles[i + 1]
		t.show = (bWin and IFObj_fnGetVis(tb)) and true or false
		t.text = gUi_fnWrapText(tb, gUi_fnText(""))
		t.ink = gUi_fnInk(tb)
		t.a = gUi_fnAlpha(tb)
		t.bar = ifs_pc_SpawnSelect_fnUiBar(t.a)
		local it = win.InfoText
		local n = this.uiInfos[i + 1]
		local str = gUi_fnWrapText(it, gUi_fnText(""))
		n.show = (bWin and IFObj_fnGetVis(it)) and true or false
		n.text = str
		n.t = n.bt + gUi_fnTrunc((n.bh - ifs_pc_SpawnSelect_fnUiLines(str) * n.sh) / 2) + n.dy
		n.ink = gUi_fnInk(it)
		n.a = gUi_fnAlpha(it)
	end
	local uc = info.UnitCount
	local u = this.uiCount
	local str = gUi_fnWrapText(uc, gUi_fnText(""))
	u.text = str
	u.t = gUi_fnTextTop(this.uiFont or "gamefont_large", u.y, u.bh, "bottom", ifs_pc_SpawnSelect_fnUiLines(str))
	u.st = u.t + u.sy
	u.ink = gUi_fnInk(uc)
	u.a = gUi_fnAlpha(uc)
	this.uiCounts[1] = IFObj_fnGetVis(uc) and u or nil
	local ok = this.uiOk
	local okb = info.Ok
	ok.show = true
	gUi_fnHot(ok, okb)
	this.uiOks[1] = (gUi_fnWant(okb) and IFObj_fnGetVis(okb.label)) and ok or nil
	local back = this.uiBack
	if(back) then
		back.show = true
		gUi_fnHot(back, this.Helptext_Back)
	end
	this.uiBtns[1] = (back and IFObj_fnGetVis(this.Helptext_Back.label)) and back or nil
	ScriptCB_UiSet(h, "fw", gUi_fWu)
	ScriptCB_UiSet(h, "fh", gUi_fHu)
	if(not (ScriptCB_UiSetList(h, "wins", this.uiWins) and ScriptCB_UiSetList(h, "titles", this.uiTitles) and
			ScriptCB_UiSetList(h, "infos", this.uiInfos) and ScriptCB_UiSetList(h, "counts", this.uiCounts) and
			ScriptCB_UiSetList(h, "oks", this.uiOks) and ScriptCB_UiSetList(h, "btns", this.uiBtns))) then
		gUi_fnRefused(this)
	end
end

function ifs_pc_spawnselect_animateicons(activeSide)
	local this = ifs_pc_SpawnSelect
	
	this.activeSide = activeSide

	local w,h = ScriptCB_GetSafeScreenInfo()
	local SideYOffest = h * .17
	local Icon0PosX = w/2 -- - w*0.05
	local Icon1PosX = w/2 -- + w*0.05
	
	local resScale = w / 800
	
	if(activeSide < 0.5) then
		AnimationMgr_AddAnimation(this.Info.SideModel0,{ fTotalTime = 0.75,fStartAlpha = 0.0, fEndAlpha = 1,
									fStartX = Icon0PosX,fEndX = Icon0PosX,
									fStartY = SideYOffest,fEndY = SideYOffest,
									fStartW = 0.25*resScale,fStartH = 0.25*resScale,fEndW   = 0.5*resScale,fEndH   = 0.5*resScale,})
		AnimationMgr_AddAnimation(this.Info.SideModel1,{ fTotalTime = 0.75,fStartAlpha = 1, fEndAlpha = 0.0,
									fStartX = Icon1PosX,fEndX = Icon1PosX,
									fStartY = SideYOffest,fEndY = SideYOffest,
									fStartW = 0.5*resScale,fStartH = 0.5*resScale,fEndW   = 0.25*resScale,fEndH   = 0.25*resScale,})
	else
		AnimationMgr_AddAnimation(this.Info.SideModel0,{ fTotalTime = 0.75,fStartAlpha = 1, fEndAlpha = 0.0,
									fStartX = Icon0PosX,fEndX = Icon0PosX,
									fStartY = SideYOffest,fEndY = SideYOffest,
									fStartW = 0.5*resScale,fStartH = 0.5*resScale,fEndW   = 0.25*resScale,fEndH   = 0.25*resScale,})
		AnimationMgr_AddAnimation(this.Info.SideModel1,{ fTotalTime = 0.75,fStartAlpha = 0.0, fEndAlpha = 1,
									fStartX = Icon1PosX,fEndX = Icon1PosX,
									fStartY = SideYOffest,fEndY = SideYOffest,
									fStartW = 0.25*resScale,fStartH = 0.25*resScale,fEndW   = 0.5*resScale,fEndH   = 0.5*resScale,})
	end
	
	-- make them spin fast for a bit
	IFModel_fnSetOmegaY(this.Info.SideModel0,-10)
	IFModel_fnSetOmegaY(this.Info.SideModel1,-10)
	this.IconModelFastMode = 1
end

ifs_pc_SpawnSelect = NewIFShellScreen 
{
	nologo = 1,
	bNohelptext_accept = 1, -- we have our own
	bNohelptext_backPC = nil,
	bDimBackdrop = nil,
	uiParts = function(this)
		return {}
	end,
	uiLive = function(this)
		local live = { this.Info.Ok, this.Info.UnitCount }
		local i
		for i = 0, 10 do
			table.insert(live, this.Info["SlotWindow" .. i])
		end
		if(this.Helptext_Back) then
			table.insert(live, this.Helptext_Back)
		end
		return live
	end,
	OnUiEvent = gUi_fnOnEvent,


	-- Actual contents are created in ifs_charselect_fnBuildScreen
	-- Note: for now, the exe is handling all the inputs/events, so this
	-- screen has no Enter/Exit/Update/Input handlers. It does have an
	-- Input_Back handler to override the base class's default functionality
	-- (go to previous screen)
	
	Enter = function(this, bFwd)
		gIFShellScreenTemplate_fnEnter(this, bFwd) -- call default enter function
		
		AnimationMgr_ClearAnimations(this.Info.SideModel0)
		AnimationMgr_ClearAnimations(this.Info.SideModel1)
		ifs_pc_spawnselect_animateicons(this.activeSide or 0)
		if(gUi_fnEnter(this, "spawnselect.rml", "ifs_pc_SpawnSelect")) then
			ifs_pc_SpawnSelect_fnUiGeo(this)
		end
		gUi_fnViews(this)
		ifs_pc_SpawnSelect_fnUiSync(this)
	end,

	Exit = function(this, bFwd)
		gUi_fnExit(this)
	end,
	
	Input_Back = function(this)
							 end,
	Input_GeneralLeft = function(this,bFromAI)
	end,
	Input_GeneralRight = function(this,bFromAI)
	end,
	Input_GeneralUp = function(this,bFromAI)
	end,
	Input_GeneralDown = function(this,bFromAI)
	end,
	
	Update = function(this,fDt)
 		-- Call default base class's update function (make button bounce)
 		gIFShellScreenTemplate_fnUpdate(this,fDt)
 		-- if the models are done animating, slow down the rotations
 		if(this.IconModelFastMode and not this.Info.SideModel0.bAnimActive) then		
			IFModel_fnSetOmegaY(this.Info.SideModel0,-0.3)
			IFModel_fnSetOmegaY(this.Info.SideModel1,-0.3)
			this.IconModelFastMode = nil
		end
		ifs_pc_SpawnSelect_fnUiSync(this)
	end,
	
}

--Call me from C++ to create the screen and cleanup afterwards
function ifs_pc_SpawnSelect_fnInit()
	ifs_pc_SpawnSelect_fnBuildScreen(ifs_pc_SpawnSelect, 0)
	AddIFScreen(ifs_pc_SpawnSelect,"ifs_pc_SpawnSelect")
	
	ifs_pc_SpawnSelect_fnBuildScreen = nil
	ifs_pc_SpawnSelect_fnInit = nil
end
	
