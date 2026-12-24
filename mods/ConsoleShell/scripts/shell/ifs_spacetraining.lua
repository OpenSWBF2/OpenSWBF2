--
-- Copyright (c) 2005 Pandemic Studios, LLC. All rights reserved.
--

ifs_spacetraining = NewIFShellScreen {
	nologo = 1,
	bNohelptext_accept = 1,
	bNohelptext_back = 1,
	music = "STOP",

	Enter = function(this, bFwd)
		gIFShellScreenTemplate_fnEnter(this, bFwd) -- call default enter function
		gMovieAlwaysPlay = 1

		ScriptCB_CloseMovie()

		local movie_files = {
			english    = "movies\\train.mvs",
			french     = "movies\\trainfr.mvs",
			german     = "movies\\traingr.mvs",
			italian    = "movies\\trainit.mvs",
			spanish    = "movies\\trainsp.mvs",
			uk_english = "movies\\trainuk.mvs",
		}
		local movie_file = movie_files[gLangStr] or movie_files.english
		ScriptCB_OpenMovie(movie_file, "")
		ifelem_shellscreen_fnStartMovie("train", 0, nil, 1)  
		if ScriptCB_IsMoviePlaying() then
			ScriptCB_SetShellMusic()
			ScriptCB_SndBusFade("shellfx", 0.0, 0.0)
			StopAudioStream(gVoiceOverStream, 0)
			StopAudioStream(gMusicStream, 0)
		end
	end,

	Exit = function(this, bFwd)
		ScriptCB_StopMovie()
		ScriptCB_CloseMovie()
		-- 	     ScriptCB_EnableScene(true)
		ScriptCB_SndBusFade("shellfx", 0.0, 1.0)
		ScriptCB_OpenMovie(gMovieStream, "")
		gMovieAlwaysPlay = nil
	end,

	Update = function(this, aDt)
		if ( not ScriptCB_IsMoviePlaying() ) then
		  ScriptCB_PopScreen()
		end
	end,

   Input_Accept = function(this)
		if(gShellScreen_fnDefaultInputAccept(this)) then
			return
		end

	end,

   Input_Back = function(this)
		   ifelem_shellscreen_fnStopMovie()
-- 		   ScriptCB_PopScreen()	
		end,
   
   -- we need to override all of these since we don't have a buttonlist on this screen
   Input_GeneralUp = function(this)
		     end,
   Input_GeneralRight = function(this)
			end,
   Input_GeneralDown = function(this)
		       end,
   Input_GeneralLeft = function(this)
		       end,
   Input_GeneralUp2 = function(this)
		      end,
   Input_GeneralRight2 = function(this)
			 end,
   Input_GeneralDown2 = function(this)
			end,
   Input_GeneralLeft2 = function(this)
			end,

}

AddIFScreen(ifs_spacetraining,"ifs_spacetraining")

