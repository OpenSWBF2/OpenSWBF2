# RmlUi subset

Generated: 2026-12-13

- Version: 6.3
- Source: https://github.com/mikke89/RmlUi/archive/refs/tags/6.3.tar.gz
- Source SHA-256: d977298bb6147610e5984d5db85ddf284020d655a8713913f6982074f1dbdede
- Tag commit: ba95ffe8bfb6370efb2cdcca927eaad4710c5413 (refs/tags/6.3, checked with git ls-remote https://github.com/mikke89/RmlUi)
- Licence: MIT, LICENSE.txt; NOTICE.txt is ours
- Bytes: every vendored file except the ones under Changed is copied byte for byte from the archive; line endings are not changed
- Changed: Source/Core/FontEngineDefault/FreeTypeInterface.cpp and .h: LoadFace takes the thinning of the face as a fraction of the em and keeps it in 16.16 in FT_Face's generic.data; after a successful FT_Load_Glyph of an outline glyph of a thinned face, BuildGlyph calls FT_Outline_Embolden with minus that fraction of the em in 26.6 pixels before FT_Render_Glyph. Reason: Arial Black drawn from its unhinted outlines has heavier stems than the retail gamefont, and thinning by a fraction of the em looks the same at every size. Glyph advances and metrics are not changed, so letter spacing and layout stay the same. FT_Outline_Embolden is in src/base/ftoutln.c, which src/base/ftbase.c already compiles
- Changed: Source/Core/FontEngineDefault/FontProvider.cpp asks the engine for the thinning of each family through the function pointer Rml::font_thinning, 0 when it is not set. UiSystem sets it and registers Arial Black once per thinning, each family with its own glyph cache over the same source bytes
- Changed: Source/Core/DataViewDefault.cpp gives DataViewFor the sort offset SortOffset_DataFor = -1 instead of 0, so a data-for view updates before the views on its iteration elements, which share its depth; see DATAVIEW-COPY.md
- Changed: Source/Core/ElementStyle.cpp asks the font engine for the face at the computed font-size rounded to the nearest px, (int)(values.font_size() + 0.5f), instead of truncated, (int)values.font_size(). Reason: screen and HUD text sizes are arbitrary products of the font cell, the text scale and the frame scale (12.6 dp is 12.6 px at 1920x1080), and truncation drew the text up to a whole px smaller, which put its ink up to 1.4 dp low against the engine text it replaces. The computed font-size itself is not changed, so line-height, em and ex lengths stay the same
- Changed: Source/Core/Element.cpp skips a document that has the attribute suspended, and everything under it, in Element::Update. Reason: UiSystem keeps the documents of left screens for reuse, and a kept document is hidden, so walking its elements every frame is wasted
- Changed: Source/Core/ElementText.cpp measures the whole line with GetStringWidth after each token is added in GenerateLine, instead of adding up the token widths, and its fit tests (the token and the broken-word part) compare the width of the line with the token added against the line box, so the token width alone and previous_codepoint are no longer measured. Reason: GetStringWidth returns whole px, and the game's bitmap faces (gamefont_*) have advances that are not whole px at most frame scales, so a sum of rounded token widths put centred and right-aligned text up to half a px per word off. A fit test on the token alone could pass a token that took the measured line past the box, or refuse one that fit. The default engine's advances and kerning are whole px, so its line widths and breaks do not change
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

RmlUiFL.vcxproj builds a static library under OpenSWBF2.Game.props and OpenSWBF2.RmlUi.props. Its one exemption is that Debug compiles it with MaxSpeed and default inlining: unoptimized, opening a menu screen spends over 200 ms in data binding.
