--
-- Copyright (c) 2005 Pandemic Studios, LLC. All rights reserved.
--

-- General handler for a "Tutorial" dialog

-- Does any work to activate this
function gPopup_Tutorial_fnActivate(this,vis)
	this:fnDefaultActivate(vis)
	if(vis) then
		ShowHideVerticalButtons(this.buttons,OkButton_layout)

		this.textPage = 1
		gPopup_fnSetTitleStr(this, this.textList[this.textPage])

		-- 1 button, it's selected, hilighted, etc
		this.CurButton = "ok"
		IFButton_fnSelect(this.buttons[this.CurButton],1)
		gCurHiliteButton = this.buttons[this.CurButton]
	end
end

-- Handle the user hitting accept (back uses defaults). Close this popup,
-- let things know who won
function gPopup_Tutorial_fnInput_Accept(this, iJoystick)

	print("Ok, input_accept. iJoystick = ", iJoystick, "iOnlyJoystick = ", this.iOnlyJoystick)
	if(this.iOnlyJoystick) then
		if(this.iOnlyJoystick ~= (iJoystick + 1)) then
			print("Wrong joystick! Ignoring!")
			return
		end
	end


	-- Default: hide this.
	gPopup_Tutorial_fnActivate(this,nil)

	-- Call callback if applicable, w/ result (nil = no, other = yes)
	ifelm_shellscreen_fnPlaySound("shell_menu_accept")
	if(this.fnDone) then
		this.fnDone()
	end
end

local w,h = ScriptCB_GetSafeScreenInfo()

Popup_Tutorial = NewPopup {
	ScreenRelativeX = 0.5, -- centered onscreen
	ScreenRelativeY = 0.35,
	height = h * .4,
	width = w,
	ZPos = 50,
	ButtonHeightHint = 50,
	Texture = "opaque_rect",

	title = NewIFText {
		font = gPopupTextFont,
--		textw = 220,
--		texth = 120,
		y2 = -80,
		flashy=0,
	},


	buttons = NewIFContainer {
		y = 40,
	},

	fnSetMode = gPopup_Tutorial_fnSetMode,
	fnActivate = gPopup_Tutorial_fnActivate,
	Input_Accept = gPopup_Tutorial_fnInput_Accept,

	Input_Back = gPopup_Tutorial_fnInput_Accept,
	
	Input_GeneralLeft = function(this, iJoystick)
		if this.textPage > 1 then
			this.textPage = this.textPage - 1
			gPopup_fnSetTitleStr(this, this.textList[this.textPage])
		end
	end,
	
	Input_GeneralRight = function(this, iJoystick)
		if this.textPage < table.getn(this.textList) then
			this.textPage = this.textPage + 1
			gPopup_fnSetTitleStr(this, this.textList[this.textPage])
		end
	end,
}

AddVerticalButtons(Popup_Tutorial.buttons,OkButton_layout)
Popup_Tutorial.buttons.x2 = Popup_Tutorial.buttons.x

gButtonWindow_fnSetTexture(Popup_Tutorial,"opaque_rect")
CreatePopupInC(Popup_Tutorial,"Popup_Tutorial")
Popup_Tutorial = DoPostDelete(Popup_Tutorial)
