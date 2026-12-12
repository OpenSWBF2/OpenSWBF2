--
-- Copyright (c) 2005 Pandemic Studios, LLC. All rights reserved.
--

ifs_freeform_end = NewIFShellScreen {
	nologo = 1,
	movieIntro      = nil,
	movieBackground = nil,
	bNohelptext_accept = 1,
	bNohelptext_back = 1,
	bNohelptext_backPC = 1,
	
	message = NewIFContainer{
		ScreenRelativeX = 0.5,
		ScreenRelativeY = 0.5,
		
		image = NewIFImage { 
			texture = "ig_victory_defeat", 
			localpos_l = -128,
			localpos_t = -64,
			localpos_r = 128,
			localpos_b = 0,
			inert = 1,
		},
		
		text = NewIFText {
			font = "gamefont_large",
			y = 0,
			ColorR = 255, ColorG = 255, ColorB = 255,
			textw = 300,
			texth = 100,
			halign = "hcenter",
			valign = "top",
			nocreatebackground = 1,
			flashy = 0,
			inert = 1,
		},
	},

	uiParts = function(this)
		return { this.message }
	end,

	UiSync = function(this)
		if(not this.bUi) then
			return
		end
		local h = this.uiHandle
		local m = this.message
		local img = m.image
		local txt = m.text
		local cx = gUi_fnScreenX(m.ScreenRelativeX, m.x or 0, m.UseSafezone == 0)
		local cy = gUi_fnScreenY(m.ScreenRelativeY, m.y or 0, m.UseSafezone == 0)
		local bLists = ScriptCB_UiSetList(h, "sec_common", {})
		bLists = ScriptCB_UiSetList(h, "sec_end", { { show = gUi_fnWant(m) and true or false } }) and bLists
		if(not bLists) then
			gUi_fnRefused(this)
			return
		end
		local ix, iy, il, it, ir, ib = gUi_fnImg(img)
		local u0, v0 = img.uvs_l or 0, img.uvs_t or 0
		local cw = ir - il
		local ch = ib - it
		local iw = cw / ((img.uvs_r or 1) - u0)
		local ih = ch / ((img.uvs_b or 1) - v0)
		ScriptCB_UiSet(h, "e_cl", cx + ix + il)
		ScriptCB_UiSet(h, "e_ct", cy + iy + it)
		ScriptCB_UiSet(h, "e_cw", cw)
		ScriptCB_UiSet(h, "e_ch", ch)
		ScriptCB_UiSet(h, "e_il", -u0 * iw)
		ScriptCB_UiSet(h, "e_it", -v0 * ih)
		ScriptCB_UiSet(h, "e_iw", iw)
		ScriptCB_UiSet(h, "e_ih", ih)
		local tex = gUi_fnIcon(img)
		ScriptCB_UiSet(h, "e_dec", gUi_fnUStr(tex and ("image(lvl:" .. tex .. " fill)") or "none"))
		ScriptCB_UiSet(h, "e_ink", gUi_fnInk(img))
		ScriptCB_UiSet(h, "e_ia", IFObj_fnGetVis(img) and gUi_fnAlpha(img) or 0)
		ScriptCB_UiSet(h, "e_tl", cx + (txt.x or 0))
		ScriptCB_UiSet(h, "e_tt", gUi_fnTextTop("gamefont_large", cy + (txt.y or 0), txt.uiTextH, "top"))
		ScriptCB_UiSet(h, "e_tw", txt.uiTextW)
		ScriptCB_UiSet(h, "e_text", gUi_fnWrapText(txt))
		ScriptCB_UiSet(h, "e_tink", gUi_fnInk(txt))
		ScriptCB_UiSet(h, "e_ta", IFObj_fnGetVis(txt) and gUi_fnAlpha(txt) or 0)
	end,
			
	Enter = function(this)
		gIFShellScreenTemplate_fnEnter(this, bFwd)
		
		-- switch teams if on the AI's turn
		if not ifs_freeform_main.joystick and ifs_freeform_main.joystick_other then
			ifs_freeform_main:SetActiveTeam(3 - ifs_freeform_main.playerTeam)
		end
		
		-- if the active player won...
		if ifs_freeform_main.teamVictory == ifs_freeform_main.playerTeam then
			-- show the victory display
			IFImage_fnSetUVs(this.message.image, 0, 0, 1, 0.5)
		else
			-- show the defeat display
			IFImage_fnSetUVs(this.message.image, 0, 0.5, 1, 1)
		end
		
		-- set the appropriate color
		IFObj_fnSetColor(this.message.image, ifs_freeform_main:GetTeamColor(ifs_freeform_main.teamVictory))
		
		-- set the message text
		local sideVictory = ifs_freeform_main.teamCode[ifs_freeform_main.teamVictory]
		IFText_fnSetString(this.message.text, "ifs.freeform.victory." .. sideVictory)
		
		-- set alpha to zero
		IFObj_fnSetVis(this.message, true)
		IFObj_fnSetAlpha(this.message.image, 0)
		IFObj_fnSetAlpha(this.message.text, 0)

		gUi_fnEnter(this, "freeform.rml", "ifs_freeform_end")
		gUi_fnViews(this)
		this:UiSync()
		
		-- play a movie
		gMovieAlwaysPlay = 1
		ScriptCB_CloseMovie()
		ScriptCB_OpenMovie(gMovieStream, "")
		ifelem_shellscreen_fnStartMovie("gcwin" .. sideVictory .. "1", 0, nil, 1)
		if ScriptCB_IsMoviePlaying() then
			this.moviePlaying = true
			ScriptCB_EnableScene(false)
			ScriptCB_SetShellMusic()
			ScriptCB_SndBusFade("shellfx", 0.0, 0.0)
			StopAudioStream(gVoiceOverStream, 0)
			StopAudioStream(gMusicStream, 0)
		else
			this.moviePlaying = false
		end
		
		-- display timer
		this.displayTimer = 0
	end,
	
	Exit = function(this)
--		gIFShellScreenTemplate_fnExit(this)
		gMovieAlwaysPlay = nil
		gUi_fnExit(this)
	end,
	
	Update = function(this, fDt)
		if this.moviePlaying and not ScriptCB_IsMoviePlaying() then
			this:Input_Accept()
		else
			ScriptCB_EnableCursor(nil) -- PC needs to kill the cursor - BF2 bug 6363 NM 9/27/05            
		end
		
		-- update fade
		this.displayTimer = this.displayTimer + fDt
		local alpha
		if this.displayTimer < 2 then
			alpha = this.displayTimer * 0.5
		elseif this.displayTimer < 6 then
			alpha = 1
		elseif this.displayTimer < 8 then
			alpha = (8 - this.displayTimer) * 0.5
		else
			alpha = 0
		end
		if alpha > 0 then
			IFObj_fnSetAlpha(this.message.image, alpha)
			IFObj_fnSetAlpha(this.message.text, alpha)
		else
			IFObj_fnSetVis(this.message, false)
		end

		this:UiSync()
	end,
	
	Done = function(this)
		-- reset everything (like quit)
		if this.moviePlaying then
			ScriptCB_StopMovie()
			ScriptCB_SndBusFade("shellfx", 0.0, 1.0)
		end
		gMovieAlwaysPlay = nil
		ScriptCB_ClearMetagameState()
		ScriptCB_ClearCampaignState()
		ScriptCB_ClearMissionSetup();
		SetState("shell")
	end,
	
	Input_Accept = function(this)
		this:Done()
	end,
	
	Input_Back = function(this)
	end,
	
	Input_Misc = function(this)
		this:Done()
	end,
}

AddIFScreen(ifs_freeform_end,"ifs_freeform_end")
