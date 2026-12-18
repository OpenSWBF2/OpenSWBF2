Settings.CreateRegistry{ name = "Multiplayer", label = "ifs.options.tabs.online", order = 50 }

Settings.AddSwitch{ registry = "Multiplayer", id = "AppearOffline", label = "ifs.onlineopt.appear", store = "profile", key = "AppearOffline", default = 0 }
Settings.AddSwitch{ registry = "Multiplayer", id = "VoiceMask", label = "ifs.onlineopt.voicemask", store = "profile", key = "VoiceMask", default = 0 }
Settings.AddSlider{ registry = "Multiplayer", id = "VoiceToTVVolume", label = "ifs.onlineopt.voicetotvvolume", store = "profile", key = "VoiceToTVVolume", default = 0, min = 0, max = 10, step = 1 }
Settings.AddChoice{ registry = "Multiplayer", id = "PlayersSupported", label = "ifs.onlineopt.hostbandwidth", store = "profile", key = "PlayersSupported", default = 0, options = { { label = "128K", value = 0 }, { label = "256K", value = 1 }, { label = "384K", value = 2 }, { label = "512K", value = 3 }, { label = "768K", value = 4 }, { label = "1M", value = 5 }, { label = "1.5M", value = 6 }, { label = "3M", value = 7 }, { label = "6M", value = 8 } } }
Settings.AddChoice{ registry = "Multiplayer", id = "TurnsPerSecond", label = "ifs.onlineopt.tps", store = "profile", key = "TurnsPerSecond", default = 20, options = { { label = "15", value = 15 }, { label = "20", value = 20 }, { label = "30", value = 30 } } }
Settings.AddSwitch{ registry = "Multiplayer", id = "AllRegions", label = "ifs.onlineopt.allregions", store = "profile", key = "AllRegions", default = 0 }
Settings.AddSwitch{ registry = "Multiplayer", id = "OnlineIcon", label = "ifs.onlineopt.icon", store = "profile", key = "OnlineIcon", default = 1 }
Settings.AddSlider{ registry = "Multiplayer", id = "VoiceRecordVolume", label = "ifs.onlineopt.voicerecordvol", store = "profile", key = "VoiceRecordVolume", default = 10, min = 0, max = 10, step = 1 }
Settings.AddSlider{ registry = "Multiplayer", id = "VoicePlayVolume", label = "ifs.onlineopt.voiceplaybackvol", store = "profile", key = "VoicePlayVolume", default = 10, min = 0, max = 100, step = 1 }
Settings.AddSwitch{ registry = "Multiplayer", id = "VoiceEnable", label = "ifs.onlineopt.voiceenable", store = "profile", key = "VoiceEnable", default = 0 }
