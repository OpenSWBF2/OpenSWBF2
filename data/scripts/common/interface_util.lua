--
-- Copyright (c) 2005 Pandemic Studios, LLC. All rights reserved.
--

-- Utility functions for the StarWars: Frontline interface. These
-- functions are used for the shell and ingame interfaces. Shell-only
-- stuff should go in shell\scripts\shell_util.lua ]

-- Some constants for rapudly changing the look/feel of things. 
-- Note: we are a CONSOLE game. Subtle is a BAD thing. 

if(gPlatformStr == "PS2") then
  gTitleTextColor = { 246, 235, 20 } -- of listbox titles, buttonlist titles yellow
  gTitleTextAlpha = 0.8
  gSelectedTextColor = { 138, 160, 244} -- Photoshop-safe color : lightblue
  gSelectedTextAlpha = 0.6 -- 1.0 == opaque, 0.0 = transparent
  gUnselectedTextColor = { 240, 240, 240} -- Photoshop-safe color : white
  gUnselectedTextAlpha = 0.6
  gHelptextTextColor = { 240, 240, 240} -- Photoshop-safe color : white
  gHelptextTextAlpha = 0.8

  gButtonWidthPad = 100 -- pixels to pad buttons by on left/right side.
  gButtonHeightPad = 6 -- pixels to stretch button height by, added to font height
  gButtonGutter = 4 -- # of pixels to add between buttons
  gDefaultButtonScreenRelativeY = 0.6 -- % of screen buttons are centered around.

  gMenuButtonFont = "gamefont_large" -- font used on all menu screens that are vertical buttons
	gPopupTextFont = "gamefont_small"
	gPopupButtonFont = "gamefont_small"
	gListboxItemFont = "gamefont_large" -- font used in options listboxes.

	gPopupWidthPad = 32 -- space around text in popups
	gPopupHeightPad = 32 -- space around text in popups

  gHelptextIconWidth = 11
  gHelptextIconHeight = 12

	gButton_CurDir = 2 -- Speed at which buttons animate. Higher = more stroby.
	gButton_MinHilightAlpha = 0.3 -- 0 = completely transparent, 1.0 = opaque
	gButton_MaxHilightAlpha = 1.0 -- 0 = completely transparent, 1.0 = opaque

elseif (gPlatformStr == "XBox") then

  gTitleTextColor = { 246, 235, 20} -- of listbox titles, buttonlist titles yellow
  gTitleTextAlpha = 0.8
  gSelectedTextColor = { 138, 160, 244} -- Photoshop-safe color : lightblue
  gSelectedTextAlpha = 0.6 -- 1.0 == opaque, 0.0 = transparent
  gUnselectedTextColor = { 240, 240, 240 } -- Photoshop-safe color : white
  gUnselectedTextAlpha = 0.6
  gHelptextTextColor = { 240, 240, 240} -- Photoshop-safe color : white
  gHelptextTextAlpha = 0.8

  gButtonWidthPad = 136 -- pixels to pad buttons by on left/right side.
  gButtonHeightPad = 6 -- pixels to stretch button height by, added to font height
  gButtonGutter = 4 -- # of pixels to add between buttons
  gDefaultButtonScreenRelativeY = 0.6 -- % of screen buttons are centered around.

  gMenuButtonFont = "gamefont_large" -- font used on all menu screens that are vertical buttons
	gPopupTextFont = "gamefont_small"
	gPopupButtonFont = "gamefont_small"
	gListboxItemFont = "gamefont_large" -- font used in options listboxes.

	gPopupWidthPad = 32
	gPopupHeightPad = 32

  gHelptextIconWidth = 15
  gHelptextIconHeight = 16

	gButton_CurDir = 2 -- Speed at which buttons animate. Higher = more stroby.
	gButton_MinHilightAlpha = 0.3 -- 0 = completely transparent, 1.0 = opaque
	gButton_MaxHilightAlpha = 1.0 -- 0 = completely transparent, 1.0 = opaque

elseif (gPlatformStr == "PC") then

  gTitleTextColor = { 0, 0, 0} -- of listbox titles, buttonlist titles yellow
  gTitleTextAlpha = 1.0 --0.8
  gSelectedTextColor = { 255, 209, 25} -- Photoshop-safe color : yellow
  gSelectedTextAlpha = 1.0 --0.6 -- 1.0 == opaque, 0.0 = transparent
  gUnselectedTextColor = { 240, 240, 240 } -- Photoshop-safe color : white
  gUnselectedTextAlpha = 1.0 --0.6
  gHelptextTextColor = { 240, 240, 240} -- Photoshop-safe color : white
  gHelptextTextAlpha = 1.0 --0.8

  gButtonWidthPad = 100 -- pixels to pad buttons by on left/right side.
  gButtonHeightPad = 6 -- pixels to stretch button height by, added to font height
  gButtonGutter = 4 -- # of pixels to add between buttons
  gDefaultButtonScreenRelativeY = 0.6 -- % of screen buttons are centered around.

  gMenuButtonFont = "gamefont_large" -- font used on all menu screens that are vertical buttons
	gPopupTextFont = "gamefont_small"
	gPopupButtonFont = "gamefont_small"
	gListboxItemFont = "gamefont_large" -- font used in options listboxes.

	gPopupWidthPad = 32
	gPopupHeightPad = 32

  gHelptextIconWidth = 11
  gHelptextIconHeight = 12

	gListboxSliderWidth = 16 -- in pixels.

	gButton_CurDir = 2 -- Speed at which buttons animate. Higher = more stroby.
	gButton_MinHilightAlpha = 0.3 -- 0 = completely transparent, 1.0 = opaque
	gButton_MaxHilightAlpha = 1.0 -- 0 = completely transparent, 1.0 = opaque
end

-- From luabook1.pdf -- from a template of new values (init), and a
-- generic template (old), creates a proper merge of the values, with
-- preference given to new values, if they conflict. Returns the
-- merge.
function createObj (old, init)
	local new = init or {}
	local k,v
	for k,v in old do
		if not new[k] then new[k] = v end
	end
	return new
end

-- -------------------------------------------------------------------
-- Templates for the various classes. These contain default values for
-- all of the values and accessor function(s). Individual
-- implementations of each one can specify any to all of the
-- parameters; values are copied over from the template only if not
-- present in the new implementation.

-- Helper functions

-- Sets the position. Pass nil for either arg to use current value instead
function IFObj_fnSetZPos(this, aVal)
	if(this.cp) then
		ScriptCB_IFObj_SetZOrder(this.cp,aVal)
	end
	this.ZPos = aVal
end

-- Sets the position. Pass nil for either arg to use current value instead
function IFObj_fnSetPos(this,x,y,z)
	this.x = x or this.x or 0.0
	this.y = y or this.y or 0.0
	this.z = z or this.z
	if(this.cp) then
		ScriptCB_IFObj_SetPos(this.cp,this.x,this.y,this.z)
	end
end

function IFObj_fnSetVis(this,v)
--	this.vis = v
	if(this.bUiHide) then
		this.bUiWant = v
		ScriptCB_UiHold(this.cp, v and true or false)
		return
	end
	if(this.cp) then
		ScriptCB_IFObj_SetVis(this.cp,v)
	else
		this.bCreateHidden = not vis
	end
end

function IFObj_fnGetVis(this)
	if(this.cp) then
		return ScriptCB_IFObj_GetVis(this.cp)
	end
	return 1 -- always on if not yet created
end

-- Sets the color, pushes thru to C++ as needed. Pass nil for any/all
-- values to use current.
function IFObj_fnSetColor(this,R,G,B)
	if(this.cp) then
		ScriptCB_IFObj_SetColor(this.cp,R,G,B)
	else
		this.ColorR = R or this.ColorR
		this.ColorG = G or this.ColorG
		this.ColorB = B or this.ColorB
	end
end

-- Sets the color, pushes thru to C++ as needed
function IFObj_fnSetAlpha(this,a)
	this.uiAlpha = a
	if(this.cp) then
		ScriptCB_IFObj_SetAlpha(this.cp,a)
		this.alpha = nil
	else
		this.alpha = a
	end
end

function IFObj_fnCreateHotspot(this)
	if(this.cp) then
			ScriptCB_IFObj_CreateHotSpot(this.cp)
	end
end

-- Returns a bool as to whether the hotspot on the current item was
-- hit or not. If the object hasn't been created, this will return
-- nil. Non-PC builds will probably return nil all the time
function IFObj_fnTestHotSpot(this)
	if(this.cp) then
		return ScriptCB_IFObj_TestHotSpot(this.cp)
	else
		return nil
	end
end

-- Like the above, but takes params as to where the mouse is. Also
-- returns 3 values: a bool for hit, and then 2 floats, which are the
-- % into the image hit
function IFObj_fnIsMouseOver(this, x, y)
	if(this.cp) then
		return ScriptCB_IFObj_MouseOver(this.cp, x, y)
	end
end


-- Presented as a commented-out reference only. Use NewIFObj to actually make one.

-- gIFObjTemplate = {
--	x = 0,
--	y = 0,
--	width = 0,
--	height = 0,
--	alpha = 1,

	-- Disabled by default (so as to not propagate down), but presented
	-- here for completion. These values allow items, if their parent
	-- is an IFScreen, to set their screen positioning. [Must set both
	-- X & Y if you want to set either. Default is topleft]

	-- ScreenRelativeX = 0, -- 0 = left, 0.5 = center, 1 = right
	-- ScreenRelativeY = 0, -- 0 = top, 0.5 = center, 1 = bottom
	-- UseSafezone = 1, -- 0 or 1, NOT nil/1. [Otherwise, can't test for presence]

	-- Other items
	-- ZPos = 128, -- 0 = on top of all, 255 = behind all.
	--	vis = 1, -- 1 = enabled, 0 = hidden

	-- If set to 1, this object will be deleted from lua after creating the
	-- C++ version of it. That should save a small amount of memory, but
	-- prevent any further changing of it from the lua side.
	-- inert = nil,

	-- Colors. 
--	ColorR = 255,
--	ColorG = 255,
--	ColorB = 255,
-- }

function IFText_fnSetString(this,str,case)
	if(not this) then
		return
	end

	if(gUi_bCapable) then
		this.uiString = str
		this.uiUString = nil
	end
	if(this.cp) then
		ScriptCB_IFText_SetString(this.cp,str,case)
		this.string = nil
		this.ustring = nil
		this.font = nil
		this.case = nil
	else
		this.string = str
		this.case = case
	end
end

function IFText_fnSetUString(this,str)
	if(gUi_bCapable) then
		this.uiString = nil
		this.uiUString = str
	end
	if(this.cp) then
		ScriptCB_IFText_SetUString(this.cp,str)
		this.string = nil
		this.ustring = nil
		this.font = nil
		this.case = nil
	else
		this.ustring = str
	end
end

function IFText_fnSetFont(this,fontname)
	if(gUi_bCapable) then
		this.uiFont = fontname
	end
	if(this.cp) then
		ScriptCB_IFText_SetFont(this.cp,fontname)
		this.string = nil
		this.ustring = nil
		this.font = nil
		this.case = nil
	else
		this.font = str
	end
end

function IFText_fnSetStyle(this,style)
	this.uiStyle = style
	if(this.cp) then
		ScriptCB_IFText_SetTextStyle(this.cp,style)
		this.style = nil
	else
		this.style = style
	end
end

-- Sets the horizontal & vertical scale of the text, as a
-- multiplier. Default values for Horiz & Vertical are 1.0
function IFText_fnSetScale(this,HScale,VScale)
	HScale = HScale or 1
	VScale = VScale or 1
	if(gUi_bCapable) then
		this.uiHScale = HScale
	end
	if(this.cp) then
		ScriptCB_IFText_SetTextScale(this.cp,HScale, VScale)
		this.HScale = nil
		this.VScale = nil
	else
		this.HScale = HScale
		this.VScale = VScale
	end
end

-- Sets the leading of the text. This is a value added to the natural
-- height of the font, increasing or decreasing the whitespace between
-- multiple lines of text. If the string is on only one line of text,
-- this does nothing.  If the leading is > 0, it expands multiline
-- text; if < 0, it compresses multiline text. A value of 0 goes back
-- to the default interline spacing.
function IFText_fnSetLeading(this,fLeading)
	if(this.cp) then
		ScriptCB_IFText_SetLeading(this.cp, fLeading)
	else
		this.leading = fLeading -- store for later
	end
end

-- Returns the width of the string, in pixels. If things aren't pushed
-- to C yet, then this can't be calculated, and will return a negative
-- value.
function IFText_fnGetExtent(this)
	if(this.cp) then
		return ScriptCB_IFText_GetTextExtent(this.cp)
	else
		return -1 -- Can't tell, yet.
	end
end

-- Returns the display area of the string, in pixels. If things aren't pushed
-- to C yet, then this can't be calculated, and will return a negative
-- value.
function IFText_fnGetDisplayRect(this)
	if(this.cp) then
		local fLeft, fTop, fRight, fBot
		fLeft, fTop, fRight, fBot = ScriptCB_IFText_GetDisplayRect(this.cp)
		return fLeft, fTop, fRight, fBot
	else
		return -1,-1,-1,-1 -- Can't tell, yet.
	end
end

function IFText_fnSetTextBox(this, fWidth, fHeight)
	if(this.cp) then
		ScriptCB_IFText_SetTextBox(this.cp,fWidth, fHeight)
	end
end

-- Set text breaking style
function IFText_fnSetTextBreak(this, TypeStr)
	if(this.cp) then
		ScriptCB_IFText_SetTextBreak(this.cp,TypeStr)
	end
end

function IFFlashyText_fnSetup(this,delay,flipped,width,xflipped,tail)
	if(this.cp) then
		ScriptCB_IFFlashyText_Setup(this.cp,delay,flipped,width,xflipped,tail)
	end
end

function IFFlashyText_fnSetTextColor(this,r,g,b)
	if(this.cp) then
		ScriptCB_IFFlashyText_SetTextColor(this.cp, r, g, b)
		if(gUi_bCapable and this.flashy and this.flashy ~= 0) then
			this.uiInk = { r, g, b }
		end
	end
end

-- Presented as a commented-out reference only. Use NewIFText to actually make one.

-- gIFTextTemplate = {
-- --	type = "text",
-- 	string = "",
-- 	font = "gamefont_small",
-- 	halign = "hcenter", -- horizontal alignment : "left" "hcenter" "right"
-- 	valign = "top", -- one of "top" "vcenter" "bottom"
-- 	textw = 100, -- width onscreen
-- 	texth = 30, -- height onscreen
-- 	style = "glow",
-- 	flashy = 1,     -- intbool: whether its flashy text on creation.  0=no, other-non-nil=yes
-- 	startdelay = 0, -- float: start delay for the flashy animation
-- 	bg_flipped = nil, -- bool: is the bg triangle upside down
-- 	bg_xflipped = nil, -- bool: is the bg triangle upside down
-- 	bg_width = 0,  -- the width of the background image (-1 means use text width)
-- 	bg_tail = 0,  -- widen the background by this much on the right side (works even if the above is -1)
-- 	bgleft = "buttonleft",
-- 	bgmid = "buttonmid",
-- 	bgright = "buttonright",
-- }

-- this is the global flashy speed for vertical buttons and text, the
-- delay per element as you go down.
flashySpeed = 0.02

-- Sets the localpos_*, pushes it thru to C++ once the name is set
-- (i.e. created in C++). Pass nil for any or all params to use current
function IFImage_fnSetTexturePos(this,l,t,r,b)
	this.localpos_l = l or this.localpos_l
	this.localpos_t = t or this.localpos_t
	this.localpos_r = r or this.localpos_r
	this.localpos_b = b or this.localpos_b
	if(this.cp) then
		ScriptCB_IFImage_SetRect(this.cp,this.localpos_l,this.localpos_t,this.localpos_r,this.localpos_b)
	end
end -- fnSetTexturePos

-- Sets the UV coords, pushes it thru to C++ once the name is set
-- (i.e. created in C++). Pass nil for any or all params to use current
function IFImage_fnSetUVs(this,l,t,r,b,diag)
	this.uvs_l = l or this.uvs_l
	this.uvs_t = t or this.uvs_t
	this.uvs_r = r or this.uvs_r
	this.uvs_b = b or this.uvs_b
	this.uvs_diag = diag
	if(this.cp) then
		ScriptCB_IFImage_SetTexCoords(this.cp,this.uvs_l,this.uvs_t,this.uvs_r,this.uvs_b,this.uvs_diag)
	end
end -- fnSetUVs

-- Sets the texture, pushes it thru to C++ once the name is set
-- (i.e. created in C++) [Can also set alpha, if specified, as buttons
-- want to do both operations]
function IFImage_fnSetTexture(this, tex, a)
	this.texture = tex
	this.uiTexture = tex
	if(alpha) then
		this.alpha = a
	end
	if(this.cp) then
		ScriptCB_IFImage_SetTexture(this.cp,this.texture)
		this.texture = nil
		if(a) then
			ScriptCB_IFObj_SetAlpha(this.cp,a)
		end
	end
end -- fnSetTexture

-- Sets the localpos_*, pushes it thru to C++ once the name is set
-- (i.e. created in C++). Pass nil for any or all params to use current
function IFBorder_fnSetTexturePos(this,l,t,r,b,w,h)
	this.localpos_l = l or this.localpos_l
	this.localpos_t = t or this.localpos_t
	this.localpos_r = r or this.localpos_r
	this.localpos_b = b or this.localpos_b
	this.localpos_w = w or this.localpos_w
	this.localpos_h = h or this.localpos_h
	if(this.cp) then
		ScriptCB_IFBorder_SetRect(this.cp,this.localpos_l,this.localpos_t,this.localpos_r,this.localpos_b,this.localpos_w,this.localpos_h)
	end
end -- fnSetTexturePos

-- Sets the UV coords, pushes it thru to C++ once the name is set
-- (i.e. created in C++). Pass nil for any or all params to use current
function IFBorder_fnSetUVs(this,l,t,r,b,w,h,diag)
	this.uvs_l = l or this.uvs_l
	this.uvs_t = t or this.uvs_t
	this.uvs_r = r or this.uvs_r
	this.uvs_b = b or this.uvs_b
	this.uvs_w = w or this.uvs_w
	this.uvs_h = h or this.uvs_h
	this.uvs_diag = diag
	if(this.cp) then
		ScriptCB_IFBorder_SetTexCoords(this.cp,this.uvs_l,this.uvs_t,this.uvs_r,this.uvs_b,this.uvs_w,this.uvs_h,this.uvs_diag)
	end
end -- fnSetUVs

-- Sets the texture, pushes it thru to C++ once the name is set
-- (i.e. created in C++) [Can also set alpha, if specified, as buttons
-- want to do both operations]
function IFBorder_fnSetTexture(this, tex, a)
	this.texture = tex
	if(alpha) then
		this.alpha = a
	end
	if(this.cp) then
		ScriptCB_IFBorder_SetTexture(this.cp,this.texture)
		this.texture = nil
		if(a) then
			ScriptCB_IFObj_SetAlpha(this.cp,a)
		end
	end
end -- fnSetTexture

-- Sets the model msh for the specified model, pushes to C as appropriate
function IFModel_fnSetMsh(this, ModelStr)
	if(this.cp) then
		this.model = nil
		ScriptCB_IFModel_SetModel(this.cp,ModelStr)
	else
		this.model = ModelStr
	end
end

-- Sets the OmegaY for the specified model, pushes to C as appropriate
function IFModel_fnSetOmegaY(this, fOY)
	if(this.cp) then
		this.OmegaY = nil
		ScriptCB_IFModel_SetOmegaY(this.cp,fOY)
	else
		this.OmegaY = fOy
	end
end

-- Sets the Scale for the specified model, pushes to C as appropriate
function IFModel_fnSetScale(this, fScale)
	if(this.cp) then
		this.scale = nil
		ScriptCB_IFModel_SetScale(this.cp,fScale)
	else
		this.scale = fScale
	end
end

-- Sets the Scale for the specified model, pushes to C as appropriate
function IFModel_fnSetDepth(this, fDepth)
	if(this.cp) then
		this.depth = nil
		ScriptCB_IFModel_SetDepth(this.cp, fDepth)
	else
		this.depth = fDepth
	end
     end

function IFModel_fnAttachModel(this, attachment, hardPoint)
   ScriptCB_IFModel_AttachModel(this.cp, attachment.cp, hardPoint)
end

function IFModel_fnSetTranslation(this, x, y, z)
   if(this.cp) then
      this.x = nil
      this.y = nil
      this.z = nil
      ScriptCB_IFModel_SetTranslation(this.cp, x, y, z)
   else
      this.x = x
      this.y = y
      this.z = z
   end
end

function IFModel_fnSetRotation(this, qs, qx, qy, qz)
   if(this.cp) then
      this.qs = nil
      this.qx = nil
      this.qy = nil
      this.qz = nil
      ScriptCB_IFModel_SetRotation(this.cp, qs, qx, qy, qz)
   else
      this.qs = qs
      this.qx = qx
      this.qy = qy
      this.qz = qz
   end
end

-- Presented as a commented-out reference only. Use NewIFImage to actually make one.
-- gIFImageTemplate = {
-- --	texture = "blank", -- Ought to be specified, will show nothing if invalid
-- 	temp.localpos_l = temp.localpos_l or 0
-- 	temp.localpos_t = temp.localpos_t or 0
-- 	temp.localpos_r = temp.localpos_r or 100
-- 	temp.localpos_b = temp.localpos_b or 100
-- 	temp.uvs_l = temp.uvs_l or 0
-- 	temp.uvs_t = temp.uvs_t or 0
-- 	temp.uvs_r = temp.uvs_r or 1
-- 	temp.uvs_b = temp.uvs_b or 1
-- 	temp.uvs_diag = temp.uvs_diag or nil -- swap the uvs along the diagonal
-- }

-- Presented as a commented-out reference only. Use NewIFModel to actually make one.
-- gIFModelTemplate = {
-- 	-- Defaults. Probably need overriding anyhow.
-- 	scale = 0.5,
-- 	depth = 2.6,
-- 	lighting = nil,
-- }


-- -------------------------------------------------------------------
-- Constructors for various classes. All of these take a table, 'arg'
-- and fills in any missing (but required) components.

function NewIFObj(Template)
	local temp = Template
	temp.x = temp.x or 0
	temp.y = temp.y or 0
	return temp
end

-- More complex base types are built by calling the constructors of
-- each string.sub-type, MOST complex to LEAST. (Remember, the createObj
-- fills in values not specified (yet), so things like the type string
-- need to be inherited from the most complex one)
function NewIFText(Template)
	local temp = Template
	temp.type = "text"

	temp.string = temp.string or ""
	temp.font = temp.font or "gamefont_small"
	temp.halign = temp.halign or "hcenter" -- horizontal alignment : "left" "hcenter" "right"
	temp.valign = temp.valign or "top" -- one of "top" "vcenter" "bottom"
	temp.textw = temp.textw or 100 -- width onscreen
	temp.texth = temp.texth or 30 -- height onscreen
--	temp.style = temp.style or "glow"
	temp.flashy = temp.flashy or 1 -- intbool: whether its flashy text on creation.  0=no, other-non-nil=yes
	temp.startdelay = temp.startdelay or 0 -- float: start delay for the flashy animation
	temp.bg_flipped = temp.bg_flipped or nil -- bool: is the bg triangle upside down
	temp.bg_xflipped = temp.bg_xflipped or nil -- bool: is the bg triangle upside down
	temp.bg_width = temp.bg_width or 0  -- the width of the background image (-1 means use text width)
	temp.bg_tail = temp.bg_tail or 0  -- widen the background by this much on the right side (works even if the above is -1)
	temp.bgleft = temp.bgleft or "buttonleft"
	temp.bgmid = temp.bgmid or "buttonmid"
	temp.bgright = temp.bgright or "buttonright"

	-- Hack? If this is flagged as centered, and didn't specify an x/y position,
	-- then auto-calculate that for it.
	if((temp.halign == "hcenter") and not temp.x) then
		temp.x = temp.textw * -0.5
	end
	if((temp.valign == "vcenter") and not temp.y) then
		temp.y = temp.texth * -0.5
	end

	return NewIFObj(temp)
end

function NewIFImage(Template)
	local temp = Template
	temp.type = "image" -- temp.type or "image"
	temp.localpos_l = temp.localpos_l or 0
	temp.localpos_t = temp.localpos_t or 0
	temp.localpos_r = temp.localpos_r or 100
	temp.localpos_b = temp.localpos_b or 100
	temp.uvs_l = temp.uvs_l or 0
	temp.uvs_t = temp.uvs_t or 0
	temp.uvs_r = temp.uvs_r or 1
	temp.uvs_b = temp.uvs_b or 1
	temp.uvs_diag = temp.uvs_diag or nil -- swap the uvs along the diagonal

	if(temp.AutoHotspot) then
 		temp.tag = temp.tag or temp.AutoHotspot
 		temp.AutoHotspot = nil
 		temp.bHotspot = 1
		temp.fHotspotW = math.abs(temp.localpos_r - temp.localpos_l) + ( temp.hotspot_width or 0 )
		temp.fHotspotH = math.abs(temp.localpos_b - temp.localpos_t)
		temp.fHotspotX = math.min(temp.localpos_r,temp.localpos_l)
		temp.fHotspotY = math.min(temp.localpos_t,temp.localpos_b)
	end
	return NewIFObj(temp) 
end

function NewIFBorder(Template)
	local temp = Template
	temp.type = "border" -- temp.type or "border"
	temp.localpos_l = temp.localpos_l or 0
	temp.localpos_t = temp.localpos_t or 0
	temp.localpos_r = temp.localpos_r or 100
	temp.localpos_b = temp.localpos_b or 100
	temp.localpos_w = temp.localpos_w or 0
	temp.localpos_h = temp.localpos_h or 0
	temp.uvs_l = temp.uvs_l or 0
	temp.uvs_t = temp.uvs_t or 0
	temp.uvs_r = temp.uvs_r or 1
	temp.uvs_b = temp.uvs_b or 1
	temp.uvs_w = temp.uvs_w or 0.25
	temp.uvs_h = temp.uvs_h or 0.25
	
	temp.uvs_diag = temp.uvs_diag or nil -- swap the uvs along the diagonal

	if(temp.AutoHotspot) then
 		temp.tag = temp.tag or temp.AutoHotspot
 		temp.AutoHotspot = nil
 		temp.bHotspot = 1
		temp.fHotspotW = math.abs(temp.localpos_r - temp.localpos_l)
		temp.fHotspotH = math.abs(temp.localpos_b - temp.localpos_t)
		temp.fHotspotX = math.min(temp.localpos_r,temp.localpos_l)
		temp.fHotspotY = math.min(temp.localpos_t,temp.localpos_b)
	end
	return NewIFObj(temp) 
end

function NewIFModel(Template)
	local temp = Template
	temp.scale = temp.scale or 0.5
	temp.depth = temp.depth or 2.6
	temp.lighting = temp.lighting or nil
	temp.type = temp.type or "model"
	temp.fnSetSize = IFModel_fnSetScale
	return NewIFObj(temp)
end

function NewIFContainer(Template)
	local temp = NewIFObj(Template)
	temp.type = temp.type or "container"
	return temp
end

-- -------------------------------------------------------------------
-- Replicators for various classes. All of these take a table, 'obj'
-- and creates a C++ class hierarchy from them.

-- For a currently open object, push the IFObject components
function AddIFObjectBase(obj)
	-- Gets the pointer to the object, stores it for later
	obj.cp = ScriptCB_IFObj_GetCPointer()

	ScriptCB_IFObj_SetPos(obj.x or 0.0, obj.y or 0.0, obj.z or 0.0)
	if(obj.bInertPos) then
		if(gUi_bCapable) then
			obj.uiX = obj.x
			obj.uiY = obj.y
		end
		obj.x = nil
		obj.y = nil
		obj.bInertPos = nil
	end

	-- Create hidden if requested
	if(obj.bCreateHidden) then
		ScriptCB_IFObj_SetVis(obj.cp, not obj.bCreateHidden)
		obj.bCreateHidden = nil
	end

	-- rotate?
	if(obj.rotX or obj.rotY or obj.rotZ) then
		ScriptCB_IFObj_SetRotation(obj.rotX or 0, obj.rotY or 0, obj.rotZ or 0)
		obj.rotX = nil
		obj.rotY = nil
		obj.rotZ = nil
	end

	if(obj.alpha) then
		ScriptCB_IFObj_SetAlpha(obj.alpha)
		obj.alpha = nil
	end

	if(obj.ScreenRelativeX) then
		ScriptCB_IFObj_SetScreenPosition(obj.ScreenRelativeX,obj.ScreenRelativeY)
		-- PC needs these for mouse. Rest can zap it
		if(gPlatformStr ~= "PC") then
			obj.ScreenRelativeX = nil
			obj.ScreenRelativeY = nil
		end
	end
	if(obj.UseSafezone) then
		ScriptCB_IFObj_SetUseSafezone(obj.UseSafezone)
	end
	if(obj.ZPos) then
		ScriptCB_IFObj_SetZOrder(obj.ZPos)
		if(gPlatformStr ~= "PC") then
			obj.ZPos = nil
		end
	end
	if(obj.ColorR) then
		ScriptCB_IFObj_SetColor(obj.ColorR,obj.ColorG,obj.ColorB)
	end

	if (obj.bHotspot) then
		if (obj.fHotspotW and obj.fHotspotH) then
			if (obj.fHotspotX and obj.fHotspotY) then
				ScriptCB_IFObj_CreateHotSpot(obj.cp, obj.fHotspotX, obj.fHotspotY, obj.fHotspotX + obj.fHotspotW, obj.fHotspotY + obj.fHotspotH)
			else
				ScriptCB_IFObj_CreateHotSpot(obj.cp, obj.fHotspotW, obj.fHotspotH)
			end
		elseif (obj.fHotspotBorder) then
			ScriptCB_IFObj_CreateHotSpot(obj.cp, obj.fHotspotBorder)
		else
			ScriptCB_IFObj_CreateHotSpot(obj.cp)
		end
		obj.bHotspot = nil
		obj.fHotspotW = nil
		obj.fHotspotH = nil
		obj.fHotspotX = nil
		obj.fHotspotY = nil
		obj.fHotspotBorder = nil
	end
end

function AddIFText(obj, name)
	if(obj.flashy and (not (obj.flashy == 0))) then
		ScriptCB_AddIFFlashyText(name)
		ScriptCB_IFFlashyText_Setup(obj.startdelay,obj.bg_flipped,obj.bg_width,obj.bg_xflipped,obj.bg_tail)
		--obj.bg_width = nil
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

	-- Must push font to game before setting the base. Otherwise, hotspots
	-- are unhappy as font height isn't knowable.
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

	if(obj.textbreak) then
		ScriptCB_IFText_SetTextBreak(obj.textbreak)
		obj.textbreak = nil
	end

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

	-- Must set text last (only position, alpha, color ok to set after this)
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
-- 		-- Defaults for any w/o explicit color setting
-- 		ColorR = 194, --136,
-- 		ColorG = 42, --25,
-- 		ColorB = 38, --14,
--		ScriptCB_IFObj_SetColor(76,180,255)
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
	--don't inert this since we need to know it later (to start the flashiness)
	--	obj.flashy = nil 
	--		obj.startdelay = nil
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

	-- PC needs these for mouse
	if(gPlatformStr ~= "PC") then
		obj.x = nil
		obj.y = nil
	end

	ScriptCB_EndIFObj(name)
end

function AddIFImage(obj, name)
	if(obj.type == "image") then
		ScriptCB_AddIFImage(name)
	else
		ScriptCB_AddIFMaskImage(name)
	end
	AddIFObjectBase(obj)
	if(obj.texture) then
		ScriptCB_IFImage_SetTexture(obj.texture)
--		obj.texture = nil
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


function AddIFBorder(obj, name)
	ScriptCB_AddIFBorder(name)
	AddIFObjectBase(obj)
	if(obj.texture) then
		ScriptCB_IFBorder_SetTexture(obj.texture)
--		obj.texture = nil
	end
	ScriptCB_IFBorder_SetRect(obj.localpos_l,obj.localpos_t,obj.localpos_r,obj.localpos_b, obj.localpos_w, obj.localpos_h)
	ScriptCB_IFBorder_SetTexCoords(obj.uvs_l,obj.uvs_t,obj.uvs_r,obj.uvs_b,obj.uvs_w,obj.uvs_h, obj.uvs_diag)

	obj.uvs_l = nil
	obj.uvs_t = nil
	obj.uvs_r = nil
	obj.uvs_b = nil
	obj.uvs_w = nil
	obj.uvs_h = nil
	obj.inertUVs = nil
	obj.texture = nil
	obj.inert_all = nil
	obj.x = nil
	obj.y = nil
	obj.localpos_l = nil
	obj.localpos_t = nil
	obj.localpos_r = nil
	obj.localpos_b = nil
	obj.localpos_w = nil
	obj.localpos_h = nil

	ScriptCB_EndIFObj(name)
end


function AddIFModel(obj, name)
   ScriptCB_AddIFModel(name)
   AddIFObjectBase(obj)
   if(obj.model) then
      ScriptCB_IFModel_SetModel(obj.model)
   end

   -- Unfortunately Red3dModelElements have a special translation that overrides their matrix--cbb 03/30/05
   ScriptCB_IFModel_SetTranslation(obj.x or 0.0, obj.y or 0.0, obj.z or 0.0)
   ScriptCB_IFModel_SetRotation(obj.qs or 1.0, obj.qx or 0.0, obj.qy or 0.0, obj.qz or 0.0)
   if(obj.scale) then
      ScriptCB_IFModel_SetScale(obj.scale)
   end
   if(obj.depth) then
      ScriptCB_IFModel_SetDepth(obj.depth)
   end
   if(obj.OmegaY) then
      ScriptCB_IFModel_SetOmegaY(obj.OmegaY)
   end
   if(obj.lighting) then
      ScriptCB_IFModel_SetLighting(obj.lighting)
   end
   if(obj.animBanks) then
      --Hmm.  I wish Lua had `apply'....
      ScriptCB_IFModel_SetAnimationBanks(obj.animBanks[1], obj.animBanks[2], obj.animBanks[3], obj.animBanks[4], obj.animBanks[5])
   end
   if(obj.animation) then
      ScriptCB_IFModel_SetAnimation(obj.animation, 0)
   end

   ScriptCB_EndIFObj(name)
end

-- Trims unneded items from the specified container
function DoPostDelete(c)

	local NewC = {}

	-- Release lua objects once created in C++, if requested.
	local k,v
	for k,v in c do
		local type_v = type(v)

		-- Must always keep the pointers
		if (type_v == "pointer") then
			NewC[k] = v
		elseif (type_v ~= "table") then
			if((gPlatformStr == "PC") or (k ~= "type")) then
				NewC[k] = v
			end
		else -- v is a table
			-- Skip everything that's flagged as inert
			if(not v.inert) then
				if(v.type ~= "image") then
					v.x = nil
					v.y = nil
				end

				if(gPlatformStr ~= "PC") then 
					v.type = nil --not needed. PC does need this for mouse code, though.
				end

				NewC[k] = DoPostDelete(v) -- recurse down
			end -- not inert
		end -- v is a table
	end -- loop over c
	return NewC
end

function AddIFObjContainer(c, name)
	-- Sanity-check!
	if(not c) then
--		print("Uhoh... attempting to add nil container " .. name)
		return
	end

	-- Set a name on this item so that it can be looked up later
	-- by button navigation items, etc. Don't override existing name
	-- if already present.
--	c.name = c.name or name

	-- Do specific leaf-node subtypes here.
	if(c.type == "text") then
		AddIFText(c, name)
		return
	elseif ((c.type == "image") or (c.type == "maskimage")) then
		AddIFImage(c, name)
		return
	elseif (c.type == "border") then
		AddIFBorder(c, name)
		return
	elseif (c.type == "model") then
		AddIFModel(c, name)
		return
	end

	-- All IFObject params must be pushed, FIRST, then all child objects
	-- in order to set everything up. [IFScreens don't need the root obj
	-- [re]created]
	if(c.type ~= "screen") then
		ScriptCB_AddIFContainer(name)
		AddIFObjectBase(c) -- common stuff
		ScriptCB_EndIFObj(name) -- close it off
	end
	
-- 	if((c.type == "container") or (c.type == "button") or (c.type == "galaxy") or
-- 					(c.type == "listbox") or (c.type == "screen") or (c.type == "hslider") or
-- 						(c.type == "editbox")) then
-- 	else
-- 		print("Uhoh, type = ", c.type)
-- 	end

-- 	assert(((c.type == "container") or (c.type == "button") or (c.type == "galaxy") or
-- 					(c.type == "listbox") or (c.type == "screen") or (c.type == "hslider") or
-- 						(c.type == "editbox")), 
-- 				 "This is a container")

	local k,v
	for k,v in c do
		if(type(v) == "table") then
			local newname = name .. "." .. k;
			AddIFObjContainer(v, newname)
		end -- v is a table
	end

	-- Release this container once created in C++, if requested.
	c.inert_all = nil
	if(c.inert) then
		c = nil
	end
end



function AddIFScreen(table, name)
--	assert((table.type == "screen"), "This is a screen")

	ScriptCB_AddIFScreen(name)
	AddIFObjContainer(table, name)
	if(table.Viewport) then
		ScriptCB_SetIFScreenViewport(name,table.Viewport)
	end
	ScriptCB_EndIFScreen(name)
	table.ScreenName = name
end

-- Creates a popup in C, given a table and a string name
function CreatePopupInC(table, name)
--	assert((table.type ~= "screen"), "This isn't a screen")
	table.name = name -- so it can be found later

	AddIFObjContainer(table,name)
	-- Need to release glyphs we hold. Got to do it twice to ensure state
	-- changes.
	ScriptCB_IFObj_SetEnabled(table.cp, 1)
	ScriptCB_IFObj_SetEnabled(table.cp, nil)

end



-- start the flashiness for all flashy text elements in this table.  works
-- recursively, so you can just pass in an entire screen here.
function IFFlashyText_StartFlashiness(this)

	-- Do specific leaf-node subtypes here.	
	if( this.flashy and (not (this.flashy == 0)) and (not this.noTransitionFlash) and this.cp ) then
		ScriptCB_IFFlashyText_StartFlashiness( this.cp )
		return
	end

	-- Leaf case not handled above. Recurse down all subtables.
	local k,v
	for k,v in this do
		if(type(v) == "table" and (not this.noTransitionFlash)) then
			-- Recurse into this table
			IFFlashyText_StartFlashiness(v)
		end -- v is a table
	end
end

-- start the flashiness for just one of the elements in the table
-- call this with a math.random number to flash one randomly
function IFFlashyText_FlashElementNum(this,cnt)

	-- Do specific leaf-node subtypes here.	
	if( this.flashy and (not (this.flashy == 0)) and this.cp ) then
		if(cnt == 0) then
			ScriptCB_IFFlashyText_StartFlashiness( this.cp )
		end
		return cnt - 1
	end

	-- Leaf case not handled above. Recurse down all subtables.
	local k,v
	for k,v in this do
		if(type(v) == "table") then
			-- Recurse into this table
			cnt = IFFlashyText_FlashElementNum(v,cnt)
		end -- v is a table
	end
	return cnt
end

-- OFFICIALLY DECLARED ANNOYING - DEPRECATED!  9/22/05 -------------

-- start the flashiness for just one of the elements in the table
-- call this with a math.random number to flash one randomly
function IFFlashyText_DoRandomFlashiness(this)
--	-- pick a math.random element number to flash
--	local num = math.random(1,50)
--	-- loop until we flash that one
--	while (num > 0) do
--		local numbefore = num
--		num = IFFlashyText_FlashElementNum(this,num)
--		if(num == numbefore) then
--			return
--		end
--	end
end

--------------------------------------------------------------------

-- call this constantly from update, with the bool isOn set to true when
-- its active
function IFObj_UpdateBlinkyAnim(obj,isOn,minAlpha,maxAlpha,timeUp,timeDn)
	if(not obj.bAnimActive) then
		if(isOn or obj.BlinkyAnimUp) then
			local st,en,tm
			if(obj.BlinkyAnimUp) then
				st = minAlpha
				en = maxAlpha
				tm = timeUp
			else
				st = maxAlpha
				en = minAlpha
				tm = timeDn
			end
			obj.BlinkyAnimUp = not obj.BlinkyAnimUp
			AnimationMgr_AddAnimation(obj,	{ fTotalTime = tm, fStartAlpha = st, fEndAlpha = en,})
		else
			obj.BlinkyAnimUp = nil
			IFObj_fnSetAlpha(obj,1)
		end
	end
end

gUi_bCapable = ScriptCB_UiAvailable()

function gUi_fnReadFrame()
	local w, h, s, t, k = ScriptCB_UiFrame()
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

function gUi_fnValueText(value)
	if(type(value) == "table") then
		return value.label or gUi_fnText("")
	end
	return gUi_fnText(value or "")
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

function gUi_fnLiveWalk(obj, bOn, seen)
	if(type(obj) ~= "table" or not obj.cp or seen[obj]) then
		return
	end
	seen[obj] = 1
	if(bOn) then
		if(not obj.bUiLive and ScriptCB_UiLive(obj.cp, true)) then
			obj.bUiLive = 1
		end
	elseif(obj.bUiLive) then
		ScriptCB_UiLive(obj.cp, false)
		obj.bUiLive = nil
	end
	local k, v
	for k, v in pairs(obj) do
		gUi_fnLiveWalk(v, bOn, seen)
	end
end

function gUi_fnLive(obj, bOn)
	gUi_fnLiveWalk(obj, bOn, {})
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

function gUi_fnSelectOpen(this)
	if(this.uiSelectOpen and not ScriptCB_UiSelectIsOpen(this.uiHandle, this.uiSelectOpen)) then
		this.uiSelectOpen = nil
	end
	return this.uiSelectOpen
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
	if(this.uiLive) then
		local live = this.uiLive(this)
		for i = 1, table.getn(live) do
			gUi_fnLive(live[i], bHide)
		end
	end
	ifelem_tabmanager_fnUiHide(this, bHide)
	PCTitle_fnUiHide(this, bHide)
	if(this.uiHandle) then
		ScriptCB_UiShow(this.uiHandle, bHide and true or false)
	end
end

function gUi_fnRefused(this)
	this.bUi = nil
	gUi_fnViews(this)
	gPopup_fnUiSync()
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

function gUi_fnMenuData(this)
	if(not this.bUi) then
		return
	end
	local h = this.uiHandle
	local layout = this.uiLayout
	local buttonlist = layout.buttonlist
	this.uiMenuList = this.uiMenuList or {}
	this.uiMenuTags = this.uiMenuTags or {}
	local list = this.uiMenuList
	local tags = this.uiMenuTags
	local title = layout.title and this.buttons._titlebar_
	local icon = this.buttons.FriendIcon
	local friends = this.buttons.friends
	local uv = icon and friends and not friends.hidden and gUi_fnWant(icon) and
		gXLFriendsEnum2UVs[(ScriptCB_GetFriendListIcon() or 0) + 1]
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
			rec.text = this.uiEngineLabels and gUi_fnWrapText(button.label) or gUi_fnText(entry.string)
			rec.gap = entry.yAdd or 0
			rec.dim = button.bDimmed and true or false
			rec.fi = (uv and button == friends) and true or false
			rec.fu = rec.fi and uv.u * -100 or 0
			rec.fv = rec.fi and uv.v * -100 or 0
			list[n] = rec
		end
	end
	for i = 1, n do
		local art = 2
		if(n > 1 and i == 1 and not title) then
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
	ScriptCB_UiSet(h, "lay", gUi_fnUStr(this.uiName))
	ScriptCB_UiSet(h, "vb_show", gUi_fnWant(this.buttons) and true or false)
	ScriptCB_UiSet(h, "t_show", title and true or false)
	ScriptCB_UiSet(h, "t_text", title and gUi_fnText(layout.title) or gUi_fnText(""))
	if(this.uiMenuCur ~= this.CurButton or not this.uiFocused) then
		local cur = this.CurButton
		local id = cur and tags[cur] and ("vb_" .. cur)
		local g
		for g = 0, 3 do
			local Tabs = cur and not id and ifelem_tabmanager_fnGroup(this, g)
			if(Tabs and Tabs[cur]) then
				id = "tb_" .. (g + 1) .. "_" .. cur
			end
		end
		this.uiMenuCur = cur
		this.uiMenuFocus = id
	end
	gUi_fnFocus(this, this.uiMenuFocus)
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

function gUi_fnMenuTabHover(this, id)
	if(gCurPopup) then
		return
	end
	local before = this.CurButton
	ifelem_tabmanager_fnUiMap(this, "tb", string.sub(id, 4))
	if(this.CurButton ~= before) then
		ScriptCB_SndPlaySound("shell_select_change")
	end
end

function gUi_fnMenuTabIds(this, layouts)
	local g, i
	for g = 1, table.getn(layouts) do
		for i = 1, table.getn(layouts[g]) do
			this.uiFocusIds["tb_" .. g .. "_" .. layouts[g][i].tag] = gUi_fnMenuTabHover
		end
	end
end

gUi_tMenuCalls = { vb = gUi_fnMenuPress }
gUi_tMenuTabCalls = { vb = gUi_fnMenuPress, tab = function(this, id) Form_UiTab(this, id) end }

function gUi_fnMouseWith(this, x, y, fnMap)
	if(not this.bUi) then
		gIFShellScreenTemplate_fnHandleMouse(this, x, y)
		return
	end
	gUi_fnMouse(this, x, y, gIFShellScreenTemplate_fnHandleMouse, fnMap, this)
end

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

gUi_tSaveListBad = { [47] = 1, [92] = 1, [58] = 1, [42] = 1, [63] = 1, [34] = 1, [60] = 1, [62] = 1, [124] = 1 }

function gUi_fnSaveListParts(this)
	return { this.listbox, this.nogames, this.nametitle, this.nameedit, this.Helptext_Delete, this.Helptext_Accept,
		this.Helptext_Back }
end

function gUi_fnSaveListEditing(this)
	local box = this.nameedit
	return box and gCurEditbox == box and gUi_fnWant(box)
end

function gUi_fnSaveListFocus(this, h)
	if(gCurPopup) then
		return
	end
	local id = ""
	local key, value
	for key, value in pairs(this.uiButtons) do
		if(type(value) == "table" and this.CurButton and value.tag == this.CurButton) then
			id = "bt_" .. key
		end
	end
	if(gUi_fnSaveListEditing(this)) then
		ScriptCB_UiSet(h, "hot", gUi_fnUStr(id))
		id = "eb_name"
	else
		ScriptCB_UiSet(h, "hot", gUi_fnUStr(""))
	end
	gUi_fnFocus(this, id)
end

function gUi_fnSaveListBtn(h, key, obj)
	ScriptCB_UiSet(h, key .. "_show", gUi_fnWant(obj) and true or false)
	ScriptCB_UiSet(h, key .. "_text", gUi_fnObjText(obj and obj.label))
end

function gUi_fnSaveListData(this, layout)
	if(not this.bUi) then
		return
	end
	local h = this.uiHandle
	local lb = this.listbox
	local contents = lb.Contents or {}
	this.uiSaveRows = this.uiSaveRows or {}
	local rows = this.uiSaveRows
	local n = table.getn(contents)
	local i
	for i = 1, n do
		local d = contents[i]
		local len = string.len(d.namestr or "")
		local r = rows[i] or {}
		r.n = i
		r.name = d.namestr or gUi_fnText("")
		r.date = d.datestr or gUi_fnText("")
		r.sel = (i == layout.SelectedIdx)
		r.ic = (d.bIsCampaign and 1) or (d.bIsROTE and 2) or 0
		r.f = (len > 100 and 3) or (len > 80 and 2) or 1
		rows[i] = r
		this.uiFocusIds["li_" .. i] = gUi_fnSaveListHover
	end
	i = n + 1
	while(rows[i]) do
		rows[i] = nil
		i = i + 1
	end
	if(not ScriptCB_UiSetList(h, "rows", rows)) then
		gUi_fnRefused(this)
		return
	end
	local ne = this.nameedit
	ScriptCB_UiSet(h, "lb_show", gUi_fnWant(lb) and true or false)
	ScriptCB_UiSet(h, "title", gUi_fnText(lb.uiTitle or ""))
	ScriptCB_UiSet(h, "ng_show", gUi_fnWant(this.nogames) and true or false)
	ScriptCB_UiSet(h, "ng_text", gUi_fnObjText(this.nogames))
	ScriptCB_UiSet(h, "nt_show", (this.nametitle and gUi_fnWant(this.nametitle)) and true or false)
	ScriptCB_UiSet(h, "nt_text", gUi_fnObjText(this.nametitle))
	ScriptCB_UiSet(h, "eb_show", (ne and gUi_fnWant(ne)) and true or false)
	ScriptCB_UiSet(h, "name", gUi_fnUStr(ne and ne.CurStr or ""))
	gUi_fnSaveListBtn(h, "del", this.Helptext_Delete)
	gUi_fnSaveListBtn(h, "acc", this.Helptext_Accept)
	gUi_fnSaveListBtn(h, "back", this.Helptext_Back)
	if(layout.SelectedIdx ~= this.uiSaveSel) then
		this.uiSaveSel = layout.SelectedIdx
		if(layout.SelectedIdx) then
			ScriptCB_UiScroll(h, "ld_list", "li_" .. layout.SelectedIdx)
		end
	end
	gUi_fnSaveListFocus(this, h)
end

function gUi_fnSaveListHover(this, id)
	if(gCurPopup) then
		return
	end
	local before = this.CurButton
	local _, _, kind, rest = string.find(id, "^(%a%a)_(.+)$")
	if(kind == "bt") then
		gUi_fnButton(this.uiButtons[rest])
	elseif(kind == "li" and this.CurButton) then
		SetCurButton(nil)
	end
	if(this.CurButton and this.CurButton ~= before) then
		ScriptCB_SndPlaySound("shell_select_change")
	end
end

function gUi_fnSaveListPress(this, id)
	local _, _, rest = string.find(id or "", "^bt_(.+)$")
	local btn = rest and this.uiButtons[rest]
	if(gCurPopup or not btn) then
		return
	end
	gMouseListBox = nil
	gUi_fnButton(btn)
	if(this.CurButton == btn.tag) then
		this:Input_Accept()
	end
end

function gUi_fnSaveListRow(this, id)
	local _, _, n = string.find(id or "", "^li_(%d+)$")
	n = tonumber(n)
	local lb = this.listbox
	if(gCurPopup or not n or not lb.Contents or not lb.Contents[n] or not gUi_fnWant(lb)) then
		return
	end
	SetCurButton(nil)
	gUi_fnListHit(lb, n)
	this:Input_Accept()
	gMouseListBox = nil
end

function gUi_fnSaveListName(this, v)
	local box = this.nameedit
	if(not gUi_fnSaveListEditing(this)) then
		ScriptCB_UiSet(this.uiHandle, "name", gUi_fnUStr(box and box.CurStr or ""))
		return
	end
	local s = IFEditbox_fnUiValidate(box, v, nil, gUi_tSaveListBad)
	if(s) then
		IFEditbox_fnSetString(box, s)
		box.bKeepsFocus = (string.len(s) > 0) and 1 or nil
	else
		ScriptCB_UiSet(this.uiHandle, "name", gUi_fnUStr(box.CurStr or ""))
	end
end

function gUi_fnSaveListEbFocus(this)
	this.uiFocused = "eb_name"
	local box = this.nameedit
	if(box and gCurEditbox ~= box and gUi_fnWant(box)) then
		if(gCurEditbox) then
			IFEditbox_fnHilight(gCurEditbox, nil)
		end
		gCurEditbox = box
		IFEditbox_fnHilight(box, 1)
	end
end

function gUi_fnSaveListEbBlur(this)
	if(this.uiFocused == "eb_name") then
		this.uiFocused = nil
	end
end

function gUi_fnSaveListEbClick(this)
	if(gUi_fnSaveListEditing(this)) then
		this.nameedit.bKeepsFocus = 1
	end
end

function gUi_fnSaveListHandlers(this)
	ScriptCB_UiWritable(this.uiHandle, "name")
	ScriptCB_UiSet(this.uiHandle, "hot", gUi_fnUStr(""))
	this.uiButtons ={ back = this.Helptext_Back, delete = this.Helptext_Delete, accept = this.Helptext_Accept }
	this.uiFocusIds = {}
	local key
	for key, _ in pairs(this.uiButtons) do
		this.uiFocusIds["bt_" .. key] = gUi_fnSaveListHover
	end
	this.uiCalls = {
		press = gUi_fnSaveListPress,
		row = gUi_fnSaveListRow,
		ebfocus = gUi_fnSaveListEbFocus,
		ebblur = gUi_fnSaveListEbBlur,
		ebclick = gUi_fnSaveListEbClick,
	}
	this.uiChange = { name = gUi_fnSaveListName }
	this.uiSaveSel = nil
end

function gUi_fnSaveListEnter(this, layout)
	this.uiOwnsInput = 1
	if(gUi_fnEnter(this, "freeform_load.rml", this.ScreenName)) then
		gUi_fnSaveListHandlers(this)
	end
	gUi_fnViews(this)
	gUi_fnSaveListData(this, layout)
end

gUi_tFontSize = {
	gamefont_large = 15.37,
	gamefont_medium = 12.6,
	gamefont_small = 11.1,
	gamefont_tiny = 8.7,
	gamefont_super_tiny = 8.7,
}

gUi_fFontAscent = 2254 / 2048
gUi_fFontDescent = 634 / 2048
gUi_fCapDrop = 0.86

function gUi_fnSnapX(x)
	local s = gUi_fScale
	return math.floor(x * s + 0.5) / s
end

function gUi_fnSnapY(y)
	local s = gUi_fScale
	return math.ceil(y * s - 0.5) / s
end

function gUi_fnScreenX(rx, x, bFull)
	local w = gUi_fWu
	local z = gUi_fSu / w
	local t = (z * rx + (1 - z) * 0.5 - 0.5) * w
	if(bFull) then
		t = (rx - 0.5) * w
	end
	local s = gUi_fScale
	return w * 0.5 + math.floor((x + t) * s + 0.5) / s
end

function gUi_fnScreenY(ry, y, bFull)
	local h = gUi_fHu
	local z = gUi_fTu / h
	local t = (z * ry + (1 - z) * 0.5 - 0.5) * -h
	if(bFull) then
		t = (ry - 0.5) * -h
	end
	local s = gUi_fScale
	return h * 0.5 - math.floor((t - y) * s + 0.5) / s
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

function gUi_fnAlpha(obj)
	if(type(obj) ~= "table") then
		return 1
	end
	if(obj.cp) then
		return gUi_fnByte(ScriptCB_IFObj_GetAlpha(obj.cp)) / 255
	end
	return obj.uiAlpha or 1
end

function gUi_fnTrunc(v)
	if(v < 0) then
		return -math.floor(-v)
	end
	return math.floor(v)
end

function gUi_fnTextLine(font, h, valign, lines)
	local d = math.floor(h or 0) - (lines or 1) * ScriptCB_GetFontHeight(font)
	if(valign == "vcenter") then
		return gUi_fnTrunc(d / 2)
	elseif(valign == "bottom") then
		return d
	end
	return 0
end

function gUi_fnTextShift(font)
	local fh = ScriptCB_GetFontHeight(font)
	local size = gUi_tFontSize[font]
	local span = ScriptCB_UiFontSpan(size) or (gUi_fFontAscent - gUi_fFontDescent) * size
	local ink = ScriptCB_UiFaceInk(size)
	if(not ink) then
		return ScriptCB_UiFontBaseline(font) - (fh + span) * 0.5
	end
	return gUi_fCapDrop + ink - span * 0.5
end

function gUi_fnTextOffset(font, h, valign, lines)
	if(valign == "vcenter") then
		return ((h or 0) - (lines or 1) * ScriptCB_GetFontHeight(font)) * 0.5 + gUi_fnTextShift(font)
	end
	return gUi_fnTextLine(font, h, valign, lines) + gUi_fnTextShift(font)
end

function gUi_fnTextTop(font, y, h, valign, lines)
	return gUi_fnSnapY(y) + gUi_fnTextOffset(font, h, valign, lines)
end

gUi_tAlign = { left = 0, hcenter = 1, right = 2 }
gUi_tCellFont = { gamefont_large = 1, gamefont_medium = 2, gamefont_small = 3, gamefont_tiny = 4,
	gamefont_super_tiny = 4 }

function gUi_fnPos(obj, px, py)
	local x, y = ScriptCB_IFObj_GetPos(obj.cp)
	return gUi_fnSnapX(px + (x or 0)), gUi_fnSnapY(py + (y or 0))
end

function gUi_fnRoot(obj)
	local x, y = ScriptCB_IFObj_GetPos(obj.cp)
	local bFull = (obj.UseSafezone == 0)
	return gUi_fnScreenX(obj.ScreenRelativeX or 0, x or 0, bFull), gUi_fnScreenY(obj.ScreenRelativeY or 0, y or 0, bFull)
end

function gUi_fnCell(rec, text, x, y)
	local font = text.uiFont or "gamefont_small"
	local sx = text.uiHScale or 1
	rec.f = gUi_tCellFont[font] or 3
	rec.al = gUi_tAlign[text.uiHAlign or "hcenter"] or 1
	rec.sx = sx
	rec.l = x
	rec.t = gUi_fnTextTop(font, y, text.uiTextH, text.uiVAlign or "top")
	rec.w = math.floor(text.uiTextW or 0) / sx
	return rec
end

function gUi_fnTitle(rec, text, x, y)
	local font = text.uiFont or "gamefont_medium"
	local fh = ScriptCB_GetFontHeight(font)
	local bg = text.uiBg or {}
	local bw = math.floor(text.uiTextW or 0)
	local bh = math.floor(text.uiTextH or 0)
	local ex = gUi_fnTrunc(bg.ex or 0)
	local ey = gUi_fnTrunc(bg.ey or 0)
	local rl = 0
	if(text.uiHAlign ~= "left") then
		rl = bw * 0.5 - math.floor(bg.w or 0) * 0.5
	end
	local rt = 0
	if(text.uiVAlign == "vcenter") then
		rt = bh * 0.5 - fh * 0.5
	elseif(text.uiVAlign == "bottom") then
		rt = bh - fh
	end
	rec.f = gUi_tCellFont[font] or 2
	rec.al = x + gUi_fnTrunc(bg.ox or 0) - 12 + rl - ex
	rec.at = y + rt - ey
	rec.aw = ex * 2 + math.floor(bg.w or 0) + fh + ey * 2
	rec.ah = fh
	rec.ap = ey
	rec.cl = x - rec.al
	rec.ct = gUi_fnTextTop(font, y, bh, text.uiVAlign or "top") - rec.at
	rec.cw = bw
	rec.text = gUi_fnObjText(text)
	return rec
end

function gUi_fnStatIcon(this, img, bx, by, rot, fx)
	local x, y = gUi_fnPos(img, bx, by)
	local _, _, l, t, r, b = gUi_fnImg(img)
	local tex = gUi_fnIcon(img)
	table.insert(this.uiIconObjs, tex and img or false)
	table.insert(this.uiIcons, {
		show = false,
		l = x + math.min(l, r),
		t = y + math.min(t, b),
		w = math.abs(r - l),
		h = math.abs(b - t),
		tex = gUi_fnUStr(tex or "none"),
		a = 1,
		rot = rot,
		fx = fx,
	})
end

function gUi_fnStatPair(this, row, px, py)
	local rx, ry = gUi_fnPos(row, px, py)
	local lab = row.labelustr or row.labelstr
	local con = row.contentsustr or row.contentsstr
	local lx, ly = gUi_fnPos(lab, rx, ry)
	local cx = gUi_fnPos(con, rx, ry)
	local font = lab.uiFont or "gamefont_small"
	table.insert(this.uiPairObjs, row)
	table.insert(this.uiPairs, {
		show = false,
		f = gUi_tCellFont[font] or 3,
		t = gUi_fnTextTop(font, ly, lab.uiTextH, lab.uiVAlign or "top"),
		ll = lx,
		lw = 0,
		lsx = 1,
		lab = gUi_fnText(""),
		li = gUi_fnInk(lab),
		cl = cx,
		cw = 0,
		csx = 1,
		con = gUi_fnText(""),
		ci = gUi_fnInk(con),
	})
end

function gUi_fnStatPairSync(this)
	local i
	for i = 1, table.getn(this.uiPairs) do
		local row = this.uiPairObjs[i]
		local p = this.uiPairs[i]
		local lab = row.labelustr or row.labelstr
		local con = row.contentsustr or row.contentsstr
		p.show = IFObj_fnGetVis(row) and true or false
		p.lsx = lab.uiHScale or 1
		p.lw = math.floor(lab.uiTextW or 0) / p.lsx
		p.lab = gUi_fnObjText(lab)
		p.li = gUi_fnInk(lab)
		p.csx = con.uiHScale or 1
		p.cw = math.floor(con.uiTextW or 0) / p.csx
		p.con = gUi_fnObjText(con)
		p.ci = gUi_fnInk(con)
	end
end

function gUi_fnStatMarks(this, lists)
	local i
	for i = 1, table.getn(lists) do
		local lb = lists[i]
		local lx, ly = gUi_fnRoot(lb)
		local k
		for k = 1, 2 do
			local part = lb.cursor
			if(k == 2) then
				part = lb.hilight
			end
			local m = this.uiMarks[(i - 1) * 2 + k] or {}
			local x, y = gUi_fnPos(part, lx, ly)
			m.show = (IFObj_fnGetVis(lb) and IFObj_fnGetVis(part)) and true or false
			m.hl = (k == 2)
			m.l = x - part.width * 0.5
			m.t = y - part.height * 0.5
			m.w = part.width
			m.h = part.height
			this.uiMarks[(i - 1) * 2 + k] = m
		end
	end
end

function gUi_fnStatButton(b, id, font)
	local x, y = gUi_fnRoot(b)
	local rec = gUi_fnButtonRecord(id, b, x, y, true, font)
	rec.x, rec.y, rec.w, rec.h = nil, nil, nil, nil
	rec.f = gUi_tCellFont[font] or 2
	return rec
end

function gUi_fnStatSync(this)
	local h = this.uiHandle
	local i
	for i = 1, table.getn(this.uiWins) do
		this.uiWins[i].show = IFObj_fnGetVis(this.uiWinObjs[i]) and true or false
	end
	for i = 1, table.getn(this.uiTitles) do
		this.uiTitles[i].show = IFObj_fnGetVis(this.uiTitleObjs[i]) and true or false
	end
	for i = 1, table.getn(this.uiTexts) do
		local text = this.uiTextObjs[i]
		local c = this.uiTexts[i]
		c.show = IFObj_fnGetVis(text) and true or false
		c.text = gUi_fnWrapText(text)
		c.ink = gUi_fnInk(text)
	end
	gUi_fnStatMarks(this, this.uiMarkLists)
	gUi_fnStatPairSync(this)
	for i = 1, table.getn(this.uiIcons) do
		local img = this.uiIconObjs[i]
		local c = this.uiIcons[i]
		c.show = (img and IFObj_fnGetVis(img)) and true or false
		c.a = img and gUi_fnAlpha(img) or 1
	end
	for i = 1, table.getn(this.uiBtns) do
		local b = this.uiBtnObjs[i]
		this.uiBtns[i].show = (gUi_fnWant(b) and IFObj_fnGetVis(b.label)) and true or false
		gUi_fnHot(this.uiBtns[i], b)
	end
	ScriptCB_UiSet(h, "fw", gUi_fWu)
	ScriptCB_UiSet(h, "fh", gUi_fHu)
	ScriptCB_UiSet(h, "nw", this.uiNW)
	ScriptCB_UiSet(h, "vw", this.uiVW)
	ScriptCB_UiSet(h, "rsx", this.uiRSX)
	if(not (ScriptCB_UiSetList(h, "wins", this.uiWins) and ScriptCB_UiSetList(h, "titles", this.uiTitles) and
			ScriptCB_UiSetList(h, "rows", this.uiRows) and ScriptCB_UiSetList(h, "marks", this.uiMarks) and
			ScriptCB_UiSetList(h, "texts", this.uiTexts) and ScriptCB_UiSetList(h, "prs", this.uiPairs) and
			ScriptCB_UiSetList(h, "icons", this.uiIcons) and ScriptCB_UiSetList(h, "btns", this.uiBtns))) then
		gUi_fnRefused(this)
	end
end

function gUi_fnNet(text)
	if(text.uiUString) then
		return text.uiUString
	end
	local str = text.uiString
	if(type(str) ~= "string") then
		str = str and tostring(str) or ""
	end
	return ScriptCB_getlocalizestr(str, 1) or ScriptCB_tounicode(str)
end

function gUi_fnDrawnEdge(v)
	if(type(v) == "number") then
		return math.floor(v + 0.5)
	end
	return v
end

function gUi_fnImg(img)
	return img.x or img.uiX or 0, img.y or img.uiY or 0, gUi_fnDrawnEdge(img.localpos_l or img.uiL),
		gUi_fnDrawnEdge(img.localpos_t or img.uiT), gUi_fnDrawnEdge(img.localpos_r or img.uiR),
		gUi_fnDrawnEdge(img.localpos_b or img.uiB)
end

function gUi_fnIcon(img)
	local tex = img.uiTexture or img.texture
	if(type(tex) ~= "string" or not string.find(tex, "^[%w_]+$")) then
		return nil
	end
	return tex
end

function gUi_fnWin(win, ox, oy, font, pad, out)
	local bFull = (win.UseSafezone == 0)
	local cx = win.ScreenRelativeX and gUi_fnScreenX(win.ScreenRelativeX, win.x or 0, bFull) or gUi_fnSnapX(ox + (win.x or 0))
	local cy = win.ScreenRelativeY and gUi_fnScreenY(win.ScreenRelativeY, win.y or 0, bFull) or gUi_fnSnapY(oy + (win.y or 0))
	font = font or "gamefont_small"
	out = out or {}
	out.show = gUi_fnWant(win) and true or false
	out.l = cx - win.width * 0.5
	out.t = cy - win.height * 0.5
	out.w = win.width
	out.h = win.height
	out.ttl = win.uiTitle and true or false
	out.title = gUi_fnText(win.uiTitle or "")
	out.al, out.at, out.aw, out.ah, out.cl, out.ct = 0, 0, 0, 0, 0, 0
	if(win.uiTitle) then
		local bl = gUi_fnSnapX(cx + (win.uiTitleX or 0))
		local bt = gUi_fnSnapY(cy + (win.uiTitleY or 0))
		local th = win.uiTitleH or 0
		local fh = ScriptCB_GetFontHeight(font)
		local bw = math.floor(win.width - 26)
		local e = math.floor((pad or 6) * 0.5)
		out.aw = bw + fh + e * 2
		out.al = bl + math.floor(win.uiTitleW or 0) * 0.5 - bw * 0.5 - 12
		out.at = bt + math.floor(th) * 0.5 - fh * 0.5 - e
		out.ah = fh
		out.cl = bl - out.al
		out.ct = gUi_fnTextTop(font, bt, th, "vcenter") - out.at
	end
	return out
end

function gUi_fnButtonArt(rec, btn, font)
	local fh = ScriptCB_GetFontHeight(font)
	local lx = gUi_fnSnapX(gUi_fnSnapX(rec.x) - btn.btnw * 0.5)
	local ly = gUi_fnSnapY(gUi_fnSnapY(rec.y) - btn.btnh * 0.5)
	rec.al = lx + (btn.bgoffsetx or 0) - 12
	rec.at = ly + math.floor(btn.btnh) * 0.5 - fh * 0.5
	rec.aw = math.floor(btn.btnw) + fh
	rec.ah = fh
	rec.cl = lx - rec.al
	rec.ct = gUi_fnTextTop(font, ly, btn.btnh, "vcenter") - rec.at
	rec.cw = math.floor(btn.btnw)
	return rec
end

function gUi_fnHot(rec, btn)
	rec.hot = (btn.label.uiStyle == "selected")
	rec.still = (rec.hot and btn ~= gCurHiliteButton) and gUi_fnAlpha(btn.label) or 0
	return rec
end

function gUi_fnButtonRecord(id, btn, ox, oy, bShow, font, rec)
	rec = rec or {}
	rec.id = gUi_fnUStr(id)
	rec.show = (bShow and gUi_fnWant(btn)) and true or false
	rec.text = gUi_fnObjText(btn.label)
	rec.x = ox + (btn.x or 0)
	rec.y = oy + (btn.y or 0)
	rec.w = btn.btnw
	rec.h = btn.btnh
	gUi_fnHot(rec, btn)
	if(btn.bDimmed) then
		rec.hot = false
		rec.still = -1
	end
	return gUi_fnButtonArt(rec, btn, font or btn.font or "gamefont_medium")
end

function gUi_fnEngineButton(id, btn, bShow, font, rec)
	local x, y = ScriptCB_IFObj_GetPos(btn.cp)
	local bFull = (btn.UseSafezone == 0)
	rec = rec or {}
	rec.id = gUi_fnUStr(id)
	rec.show = (bShow and gUi_fnWant(btn) and gUi_fnWant(btn.label)) and true or false
	rec.text = gUi_fnObjText(btn.label)
	rec.x = gUi_fnScreenX(btn.ScreenRelativeX or 0, x or 0, bFull)
	rec.y = gUi_fnScreenY(btn.ScreenRelativeY or 0, y or 0, bFull)
	rec.w = btn.btnw
	rec.h = btn.btnh
	return gUi_fnButtonArt(gUi_fnHot(rec, btn), btn, font or btn.font or "gamefont_medium")
end

function gUi_fnOneButton(this, btn)
	if(not this.bUi) then
		return
	end
	local h = this.uiHandle
	this.uiOneList = this.uiOneList or {}
	this.uiOneList[1] = nil
	if(type(btn) == "table" and btn.cp and btn.label and btn.btnw) then
		this.uiOneRec = gUi_fnEngineButton(btn.tag or "button", btn, true, btn.font, this.uiOneRec)
		if(this.uiOneRec.show) then
			this.uiOneList[1] = this.uiOneRec
		end
	end
	ScriptCB_UiSet(h, "fw", gUi_fWu)
	ScriptCB_UiSet(h, "fh", gUi_fHu)
	if(not ScriptCB_UiSetList(h, "btns", this.uiOneList)) then
		gUi_fnRefused(this)
	end
end

gUi_tOptBottom = { "cancelbutton", "resetbutton", "donebutton" }
gUi_tVideoBottom = { "cancelbutton", "autodetectbutton", "donebutton" }

function gUi_fnBottomRow(this, tags)
	this.uiBottom = this.uiBottom or {}
	local list = this.uiBottom
	local i
	for i = 1, table.getn(tags) do
		local btn = this[tags[i]]
		local rec = list[i] or {}
		rec.id = gUi_fnUStr(tags[i])
		rec.show = gUi_fnWant(btn) and true or false
		rec.text = gUi_fnObjText(btn.label)
		gUi_fnHot(rec, btn)
		if(btn.bDimmed) then
			rec.hot = false
			rec.still = -1
		end
		list[i] = rec
	end
	return list
end

gUi_tLoginAsKeys = { { "LoginAsText1", "la_show", "la_text" },
	{ "LoginAsText2", "lb_show", "lb_text" } }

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

function gUi_fnWrapInput(screen, name, fnSync)
	local fn = screen[name]
	screen[name] = function(this, a)
		local r = fn(this, a)
		fnSync(this)
		return r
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
		end
	elseif(event == "mousemove") then
		this.uiHover = nil
	end
end

