require("PGStoryMode")

function Definitions()
	StoryModeEvents = { OPENING = State_Opening }
	updates = 0
	due = 5
end

function State_Opening(message)
	if message == OnEnter then
		print("story lua test: opening")
		Get_Story_Plot("Story_Lua_Test_Rebel.xml").Get_Event("Gift").Set_Reward_Parameter(0, 776.6)
		Story_Event("OPENING_SEEN")
	elseif message == OnUpdate then
		updates = updates + 1
		if updates == due then
			due = due + 5
			print("story lua test: update " .. updates .. " at " .. GetCurrentTime())
		end
	end
end
