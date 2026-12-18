Settings.CreateRegistry{ name = "General", label = "ifs.options.tabs.game", order = 10 }

Settings.AddChoice{ registry = "General", id = "Difficulty", label = "ifs.gameopt.difficulty", store = "profile", key = "Difficulty", default = 2, options = { { label = "ifs.difficulty.easy", value = 1 }, { label = "ifs.difficulty.medium", value = 2 }, { label = "ifs.difficulty.hard", value = 3 } } }
Settings.AddSwitch{ registry = "General", id = "FirstPerson", label = "ifs.gameopt.camera", store = "profile", key = "FirstPerson", default = 1 }
Settings.AddSwitch{ registry = "General", id = "FirstPersonFlyer", label = "ifs.gameopt.camera", store = "profile", key = "FirstPersonFlyer", default = 0 }
Settings.AddSwitch{ registry = "General", id = "Rumble", label = "ifs.gameopt.rumble", store = "profile", key = "Rumble", default = 1 }
Settings.AddChoice{ registry = "General", id = "FriendlyFire", label = "ifs.gameopt.friendlyfire", store = "profile", key = "FriendlyFire", default = 100, options = { { label = "common.off", value = 0 }, { label = "common.on", value = 100 } } }
Settings.AddSwitch{ registry = "General", id = "AutoAim", label = "ifs.gameopt.autoaim", store = "profile", key = "AutoAim", default = 0 }
Settings.AddSwitch{ registry = "General", id = "AimAssist", label = "ifs.gameopt.aimassist", store = "profile", key = "AimAssist", default = 0 }
Settings.AddSwitch{ registry = "General", id = "StickyReticule", label = "ifs.gameopt.stickyreticule", store = "profile", key = "StickyReticule", default = 0 }
Settings.AddSwitch{ registry = "General", id = "SoldierHints", label = "ifs.gameopt.soldierhint", store = "profile", key = "SoldierHints", default = 0 }
Settings.AddChoice{ registry = "General", id = "ToolTips", label = "ifs.gameopt.ttstate", store = "profile", key = "ToolTips", default = 2, options = { { label = "ifs.GameOpt.tt_off", value = 1 }, { label = "ifs.GameOpt.tt_auto", value = 2 }, { label = "ifs.GameOpt.tt_on", value = 3 } } }
Settings.AddSwitch{ registry = "General", id = "MovieSubtitles", label = "ifs.gameopt.moviesubtitles", store = "profile", key = "MovieSubtitles", default = 0 }
Settings.AddSlider{ registry = "General", id = "ReticuleAlpha", label = "ifs.gameopt.reticulealpha", store = "profile", key = "ReticuleAlpha", default = 0.5, min = 0, max = 1 }
Settings.AddSwitch{ registry = "General", id = "Heroes", label = "ifs.gameopt.hero", store = "profile", key = "Heroes", default = 1 }
Settings.AddSwitch{ registry = "General", id = "FlyerRolling", label = "FlyerRolling", store = "profile", key = "FlyerRolling", default = 1 }
Settings.AddSwitch{ registry = "General", id = "ObjectiveDetails", label = "ObjectiveDetails", store = "profile", key = "ObjectiveDetails", default = 1 }
