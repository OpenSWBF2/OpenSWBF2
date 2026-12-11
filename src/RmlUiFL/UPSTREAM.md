# RmlUi subset

Generated: 2026-12-09

- Version: 6.3
- Source: https://github.com/mikke89/RmlUi/archive/refs/tags/6.3.tar.gz
- Source SHA-256: d977298bb6147610e5984d5db85ddf284020d655a8713913f6982074f1dbdede
- Tag commit: ba95ffe8bfb6370efb2cdcca927eaad4710c5413 (refs/tags/6.3, checked with git ls-remote https://github.com/mikke89/RmlUi)
- Licence: MIT, LICENSE.txt; NOTICE.txt is ours
- Bytes: every vendored file except the ones under Changed is copied byte for byte from the archive; line endings are not changed
- Changed: Source/Core/FontEngineDefault/FreeTypeInterface.cpp includes FT_OUTLINE_H and, after a successful FT_Load_Glyph of an outline glyph, calls FT_Outline_Embolden with -OPENSWBF2_FONT_THINNING x the em in 26.6 pixels before FT_Render_Glyph. OPENSWBF2_FONT_THINNING is defined in RmlUiFL.vcxproj as a fraction of the em; 0 makes FT_Outline_Embolden return without touching the outline. Reason: Arial Black drawn from its unhinted outlines has heavier stems than the retail gamefont, and thinning by a fraction of the em looks the same at every size. Glyph advances and metrics are not changed, so letter spacing and layout stay the same. FT_Outline_Embolden is in src/base/ftoutln.c, which src/base/ftbase.c already compiles
- Changed: Source/Core/DataViewDefault.cpp gives DataViewFor the sort offset SortOffset_DataFor = -1 instead of 0, so a data-for view updates before the views on its iteration elements, which share its depth; see DATAVIEW-COPY.md
- Sources: 191 .cpp files, all of Source/Core/** (Core, Elements, Layout, FontEngineDefault); upstream's CMake build compiles every one of them
- Headers: 248 files from Include/RmlUi/Core.h, Include/RmlUi/Config/** and Include/RmlUi/Core/** and the private headers under Source/Core/**
- Reference only, not compiled: Backends/RmlUi_Renderer_DX11.h and Backends/RmlUi_Renderer_DX11.cpp, kept unchanged so the engine's copy of the renderer can be compared with them
- Dropped: Include/RmlUi/Core/Containers/robin_hood.h, Include/RmlUi/Core/Containers/itlib/** and their licence file Include/RmlUi/Core/Containers/LICENSE.txt (only Config/Config.h includes them, and only without RMLUI_NO_THIRDPARTY_CONTAINERS, which OpenSWBF2.RmlUi.props always defines)
- Dropped: the 4 CMakeLists.txt files under Source/Core (the build is RmlUiFL.vcxproj)
- Not taken: Include/RmlUi/{Debugger,Lua,Lottie,SVG}, Include/RmlUi/{Debugger,Lua}.h, Source/{Debugger,Lua,Lottie,SVG}, Samples, Tests, Dependencies, Utilities, CMake and the other backends (no Lua plugin: the game keeps Lua 5.0.2; no scripting or plugins in screen files)
- Ours: RmlUiFL.vcxproj, RmlUiFL.vcxproj.filters, RmlUiFL.files.props (generated list of the sources and headers), NOTICE.txt, UPSTREAM.md, RENDERER-COPY.md (engine renderer), BLUR-COPY.md (engine blur font effect) and DATAVIEW-COPY.md (the DataViewDefault.cpp change)
- File list SHA-256: 8ed79853e7834ca2b06ad0d6b91378e6ddabfa732105905e06ed37279539070a (the sorted relative paths of the vendored upstream files, one per line, LF)
- Regenerate: powershell -NoProfile -ExecutionPolicy Bypass -File tools/update-rmlui.ps1; check: the same with -Verify (it regenerates src/RmlUiFL and src/FreeTypeFL in -WorkDir and compares)

## Exemptions

RmlUiFL.vcxproj builds a static library under OpenSWBF2.Game.props and OpenSWBF2.RmlUi.props with no exemption from their flags.
