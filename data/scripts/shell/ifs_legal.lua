--
-- Copyright (c) 2005 Pandemic Studios, LLC. All rights reserved.
--


-- Screens to show, with time per screen
gLegalScreenList = {
-- 	{ texture = "bootESRB", time = 4, bNoPAL = 1, },
	{ texture = "bootlegal", time = 5, aspect = 1, },
	{ texture = "lucasarts_logo", time = 3, bSkippable = 1, },
	{ texture = "pandemic_logo", time = 3, bSkippable = 1, },
--	{ texture = "nvidia_logo", time = 3, bSkippable = 1, bNoPS2 = 1, bNoXBox = 1, },

	-- play the movie unless you hit x to skip, the show the texture.  else skip the texture.
--	{ movie = "pandemic_logo", texture = "pandemic_logo", time = 3, bSkippable = 1, },

--	{ texture = "logodolby", time = 3, bSkippable = 1, },
	{ texture = "dolby_logo", time = 3, bSkippable = 1, },
}

function ifs_legal_fnShowPage(this, image, page)
	local halfW = this.fullW * 0.5
	if(page.aspect) then
		halfW = this.fullH * page.aspect * 0.5
	end
	IFImage_fnSetTexturePos(image, -halfW, this.fullH * -0.5, halfW, this.fullH * 0.5)
	IFImage_fnSetTexture(image, page.texture)
	image.uiHalfW = halfW
end

function ifs_legal_fnUiPage(this, key, page, bIn)
	local h = this.uiHandle
	ScriptCB_UiSet(h, key .. "_tex", gUi_fnUStr(page and page.texture or "opaque_black"))
	ScriptCB_UiSet(h, key .. "_asp", page and page.aspect or this.fullW / this.fullH)
	ScriptCB_UiSet(h, key .. "_in", bIn and true or false)
end

function ifs_legal_fnUiNext(this, page)
	if(not this.bUi) then
		return
	end
	if(this.uiKey) then
		ScriptCB_UiSet(this.uiHandle, this.uiKey .. "_in", false)
	end
	this.uiKey = (this.uiKey == "a") and "b" or "a"
	if(page) then
		ifs_legal_fnUiPage(this, this.uiKey, page, true)
	end
end

function ifs_legal_GotoNext(this,bWasSkip)
	
	-- reset this
	this.SkippedMovie = nil	
	local iLastPage = this.iLastPage

	local bGotNext = nil
	local iNumScreens = table.getn(gLegalScreenList)
	
	-- Advance to next screen
	repeat
		this.iOnPage = this.iOnPage + 1
		if(this.iOnPage > iNumScreens) then
			ScriptCB_SetIFScreen("ifs_start")
			return
		end
		
		bGotNext = 1 -- assume so until proven otherwise
		-- Skip 
		if ((gPlatformStr == "PS2") and (gLegalScreenList[this.iOnPage].bNoPS2)) then
			bGotNext = nil
		elseif ((gPlatformStr == "XBox") and (gLegalScreenList[this.iOnPage].bNoXBox)) then
			bGotNext = nil
		elseif ((gPlatformStr == "PC") and (gLegalScreenList[this.iOnPage].bNoPC)) then
			bGotNext = nil
		end

		-- Also check some demo-only screens
		if ((gE3Demo) and (gLegalScreenList[this.iOnPage].bNoE3Demo)) then
			bGotNext = nil
		end

		if ((gPALBuild) and (gLegalScreenList[this.iOnPage].bNoPAL)) then
			bGotNext = nil
		end
	until bGotNext

	-- what was the previous screen?
	local prev = "none"
	if((this.iOnPage > 1) and (iLastPage) and (iLastPage > 0)) then
		if(gLegalScreenList[iLastPage].movie) then
			prev = "movie"
		else
			prev = "texture"
		end
	end
	
	-- what is the next screen
	local next = "none"
	if(gLegalScreenList[this.iOnPage].movie) then
		next = "movie"	
	else
		next = "texture"
	end
	
	-- set the texture that will fade out (this.ShowTexture)
	print("prev = ", prev, " iLastPage = ", iLastPage)
	if(prev == "texture") then
		ifs_legal_fnShowPage(this, this.ShowTexture, gLegalScreenList[iLastPage])

		AnimationMgr_AddAnimation(this.ShowTexture , { fTotalTime = 0.25, fStartAlpha = 1, fEndAlpha = 0,})
		IFObj_fnSetVis(this.ShowTexture, 1)
	elseif (prev == "movie") then
		ifelem_shellscreen_fnStopMovie()
	elseif (prev == "none") then
		IFObj_fnSetVis(this.ShowTexture, nil)
	end
	
	-- set the texture that will fade in (this.ShowTexture2)
	if(next == "texture") then
		ifs_legal_fnShowPage(this, this.ShowTexture2, gLegalScreenList[this.iOnPage])
		AnimationMgr_AddAnimation(this.ShowTexture2, { fTotalTime = 0.4, fStartAlpha = 0, fEndAlpha = 1,})
		if(this.bEverSkipped) then
			this.Timer = 0.4 -- fast-forward thru rest of screens
		else
			this.Timer = gLegalScreenList[this.iOnPage].time
		end
		IFObj_fnSetVis(this.ShowTexture2, 1)
	elseif (next == "movie") then
		AnimationMgr_AddAnimation(this.ShowTexture2 , { fTotalTime = 0.1, fStartAlpha = 0, fEndAlpha = 0,})
		ifelem_shellscreen_fnStartMovie(gLegalScreenList[this.iOnPage].movie, 0, nil, 1)
	end
	ifs_legal_fnUiNext(this, (next == "texture") and gLegalScreenList[this.iOnPage] or nil)

	-- Store page # we're on
	this.iLastPage = this.iOnPage
end

--	Input_Start = function(this)
--		if((this.iOnPage > 0) and (this.iOnPage < table.getn(gLegalScreenList))) then
--			if(gLegalScreenList[this.iOnPage].bSkippable) then
--				this.Timer = 0
--				this.iOnPage = table.getn(gLegalScreenList)
--			end -- current page is skippable
--		end -- page is sane
--	end,

function ifs_legal_fnTryToSkip(this)
	if(this.iOnPage>0 and gLegalScreenList[this.iOnPage].bSkippable) then
		this.bEverSkipped = 1

		if(gLegalScreenList[this.iOnPage].movie) then
			if(not this.SkippedMovie) then
				this.SkippedMovie = 1

				-- switch to the backup texture for this screen
				ifelem_shellscreen_fnStopMovie()
				ifs_legal_fnShowPage(this, this.ShowTexture2, gLegalScreenList[this.iOnPage])
				AnimationMgr_AddAnimation(this.ShowTexture2, { fTotalTime = 0.4, fStartAlpha = 0, fEndAlpha = 1,})
				if(this.bUi and this.uiKey) then
					ifs_legal_fnUiPage(this, this.uiKey, gLegalScreenList[this.iOnPage], true)
				end
				this.Timer = 0.6
			end
		else -- current screen is a texture
			this.Timer = 0 -- skip out of current screen, fast-forward thru next.
		end
	end -- could skip
end

ifs_legal = NewIFShellScreen {
	-- # of seconds before we go into demomode. XBox TCR C1-6 says
	-- this must be no larger than 120 seconds
	Timer = 0, -- how long the current page has before it's advanced
	iLastPage = nil,
	iOnPage = 0, -- start before first page
	nologo = 1,
	bNohelptext = 1,
	bNohelptext_backPC = 1,
	movieIntro      = nil,
	movieBackground = nil,
	enterSound      = "",
	exitSound       = "",
	uiParts = function(this)
		return { this.ShowTexture, this.ShowTexture2 }
	end,

	ShowTexture = NewIFImage { 
		ScreenRelativeX = 0.5,
		ScreenRelativeY = 0.5,
		UseSafezone = 0,

		texture = "opaque_black", 
		-- Size, UVs aren't fully specified here, but in NewIFShellScreen()
	},

	ShowTexture2 = NewIFImage { 
		ScreenRelativeX = 0.5,
		ScreenRelativeY = 0.5,
		UseSafezone = 0,

		ZPos = 120, -- a bit in front of the other texture

		texture = "opaque_black", 
		-- Size, UVs aren't fully specified here, but in NewIFShellScreen()
	},

	ClearTextures = function(this)
		-- done with textures
		for _, item in ipairs(gLegalScreenList) do
			if item.texture then
				ScriptCB_RemoveTexture(item.texture)
			end
		end
	end,

	Enter = function(this, bFwd)
		gIFShellScreenTemplate_fnEnter(this, bFwd)
--		print("ifs_legal.Enter")

		--
		--	Start thread that looks for patch
		if(ScriptCB_CheckForPatch) then
			ScriptCB_CheckForPatch(1)
		end

		-- If player has already logged in, and the shell is just legaling
		-- up, jump forward to main menu
		if(bFwd and ((not ScriptCB_ShouldShowLegal()) or ScriptCB_SkipToNTGUI()) ) then
			this.bNoUnbind = 1
			ScriptCB_SetIFScreen("ifs_start")
			return
		else
			-- Ignore controllers that go missing during this screen
			ScriptCB_SetIgnoreControllerRemoval(1)
		end

		if((gPlatformStr ~= "PS2") and (ScriptCB_GetLanguage() ~= "english") and (this.iOnPage == 0)) then
			this.iOnPage = 1 -- skip ESRB/PEGI logo.
		end

		-- allow all controllers
		ScriptCB_SetAutoAcquireControllers(1)
		ScriptCB_ReadAllControllers(1)

		if(not ScriptCB_IsErrorBoxOpen()) then
--			print(" legal.Enter has no Errorbox open")
			ScriptCB_EnableCursor(0)
		end

		gUi_fnEnter(this, "legal.rml", "ifs_legal")
		gUi_fnViews(this)

		IFObj_fnSetVis(this.ShowTexture, nil)
		IFObj_fnSetVis(this.ShowTexture2, nil)
		this.uiKey = nil
		if(this.bUi) then
			ifs_legal_fnUiPage(this, "a")
			ifs_legal_fnUiPage(this, "b")
		end
	end,
	
	Exit = function(this, bFwd)
		print("ifs_legal.Exit")

		ScriptCB_EnableCursor(1)
		
		-- make sure we got this
		ifelem_shellscreen_fnStopMovie()
		
		-- detatch all controllers
		ScriptCB_SetAutoAcquireControllers(nil)
		ScriptCB_ReadAllControllers(nil)
		if(not this.bNoUnbind) then
			ScriptCB_UnbindController(-1) -- all controllers
		end

		-- done with textures
		this:ClearTextures()
		gUi_fnExit(this)
	end,

	Update = function(this, fDt)
		-- Call base class functionality
		gIFShellScreenTemplate_fnUpdate(this, fDt)

		-- XBox Demo stuff nonsense (timer doesn't accumulate during legal screens)
		if(ScriptCB_PauseDemoTimer) then
			ScriptCB_PauseDemoTimer()
		end
		
		if(this.iOnPage and this.iOnPage<=table.getn(gLegalScreenList)) then
			-- are we showing a texture or a movie?
			if(this.iOnPage~=0 and gLegalScreenList[this.iOnPage].movie and not this.SkippedMovie) then
				-- movie
				if(not ScriptCB_IsMoviePlaying()) then
					ifs_legal_GotoNext(this)
				end
			else
				-- texture
				this.Timer = this.Timer - fDt
				if(this.Timer < 0) then			
					ifs_legal_GotoNext(this)
				end
			end
		end
	end,

	-- Start actually works on this screen
	Input_Start = function(this)
		ifs_legal_fnTryToSkip(this)
	end,

	Input_Accept = function(this)
		ifs_legal_fnTryToSkip(this)
	end,

	-- Overrides for most input handlers, as we want to do nothing
	-- when this happens on this screen.
	Input_Back = function(this)
	end,
	Input_GeneralLeft = function(this)
	end,
	Input_GeneralRight = function(this)
	end,
	Input_GeneralUp = function(this)
	end,
	Input_GeneralDown = function(this)
	end,
}

function ifs_legal_fnBuildScreen(this)
	-- Ask game for screen size, fill in values
	local w, h, v, widescreen
	w,h,v,widescreen=ScriptCB_GetScreenInfo()
	this.fullW = w
	this.fullH = h
	this.ShowTexture.localpos_l =-w*0.5
	this.ShowTexture.localpos_t =-h*0.5
	this.ShowTexture.localpos_r = w*0.5 
	this.ShowTexture.localpos_b = h*0.5
	this.ShowTexture.uvs_b = v
	this.ShowTexture2.localpos_l =-w*0.5
	this.ShowTexture2.localpos_t =-h*0.5
	this.ShowTexture2.localpos_r = w*0.5 
	this.ShowTexture2.localpos_b = h*0.5
	this.ShowTexture2.uvs_b = v
end

ifs_legal_fnBuildScreen(ifs_legal) -- programatic chunks
ifs_legal_fnBuildScreen = nil
AddIFScreen(ifs_legal,"ifs_legal")
