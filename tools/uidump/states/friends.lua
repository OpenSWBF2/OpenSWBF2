ScriptCB_IsLoggedIn = function() return 1 end
ScriptCB_GetLoginName = function() return "UiDumpPlayer" end
ScriptCB_BeginFriends = function()
    friends_listbox_contents = {
        { name = "Friend Alpha", VoiceIcon = 0, StateIcon = 0 },
        { name = "Friend Bravo", VoiceIcon = 0, StateIcon = 0 },
        { name = "Friend Charlie", VoiceIcon = 0, StateIcon = 0 } }
end
ScriptCB_UpdateFriends = function() return nil end
ScriptCB_CancelFriends = function() end
ScriptCB_GetFriendActions = function()
    if(friends_listbox_contents and table.getn(friends_listbox_contents) > 0) then
        return { JOIN = 1, REMOVE = 1, ACCEPT = 1, DECLINE = 1 }
    end
    return {}
end
ScriptCB_DoFriendAction = function(a, b) print("UiDump state FriendAction", a, b) end

if(ifs_main) then
    ifs_main.option_mp = 1
end
