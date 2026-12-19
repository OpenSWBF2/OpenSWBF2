Settings.CreateRegistry{ name = "Controls", label = "ifs.options.tabs.controls", order = 40 }

Settings.AddSlider{ registry = "Controls", id = "MouseSensitivity", label = "ifs.GameOpt.pc_mousesens", store = "profile", key = "MouseSensitivity", default = 50, min = 0, max = 100, step = 1 }
Settings.AddSlider{ registry = "Controls", id = "JoySensitivityX", label = "ifs.GameOpt.pc_joysens", store = "profile", key = "JoySensitivityX", default = 4, min = 0, max = 10, step = 1 }
Settings.AddSlider{ registry = "Controls", id = "JoySensitivityY", label = "ifs.GameOpt.pc_joysens", store = "profile", key = "JoySensitivityY", default = 4, min = 0, max = 10, step = 1 }
Settings.AddSlider{ registry = "Controls", id = "DeadZone", label = "ifs.gameopt.pc_deadzone", store = "profile", key = "DeadZone", default = 5, min = 0, max = 10, step = 1 }
Settings.AddSwitch{ registry = "Controls", id = "InvertY", label = "ifs.gameopt.pc_invert", store = "profile", key = "InvertY", default = 0 }
Settings.AddSwitch{ registry = "Controls", id = "MouseTurnAssist", label = "ifs.gameopt.pc_turnassist", store = "profile", key = "MouseTurnAssist", default = 1 }
Settings.AddSlider{ registry = "Controls", id = "ControlScaleX", label = "ifs.controls.looksensitivityX", store = "profile", key = "ControlScaleX", default = 4, min = 1, max = 10, step = 1 }
Settings.AddSlider{ registry = "Controls", id = "ControlScaleY", label = "ifs.controls.looksensitivityY", store = "profile", key = "ControlScaleY", default = 4, min = 1, max = 10, step = 1 }
