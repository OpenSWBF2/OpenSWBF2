# uidump

`-uidump` runs the game in a window that is never shown, opens UI screens and writes each one as JSON: the engine element tree and the boxes of the RmlUi documents. Old and new screens then compare as numbers. `uidiff.py` does the compare. Both are run by hand.

## Switches

| Switch | Meaning |
|---|---|
| `-uidump <outdir> <list>` | `<list>` is `all-shell`, `all-mission` or comma-separated items. An item is `screen`, `screen.Popup` or `play`, with an optional `*N` (1 to 99) to visit it N times in a row. Quote a list with commas. `<outdir>` must be new or empty. |
| `-resolution W H` | Required. The size every dump is checked against. |
| `-displayini <file>` | Required. Use a display.ini in the run directory, never the one next to the exe. `Borderless` in it is ignored. |
| `-uistate <file.lua>` | State script, absolute path, at most 1 MiB, one hard link, not under `data`, Lua source (not a precompiled chunk). It is read once when the command line is parsed. It can also hold hover, click and screenshot steps (see Steps). |
| `-uidumpshow` | Same run with the window shown. |
| `-uidumpframe` | Also write `<item>.bmp` beside each screen file: the engine back buffer as the last frame left it, 24-bit, before the RmlUi overlay that is drawn at present. With a fixed rate and seed the same item gives the same pixels, so old and new runs compare pixel by pixel. |
| `-hudscale`, `-hudwidth` | As in a normal run. |

`play` (mission only) waits until the local player has spawned, settles and dumps the HUD as it is. Spawning needs an `-inputscript`, see below.

A repeated item writes `<screen>.json` for the first visit and `<screen>@2.json`, `<screen>@3.json` and so on for the later ones. Naming the same screen twice without `*N` is refused.

A run with a mission on the command line dumps mission screens; without one it dumps shell screens. Screens from the other state are listed as `not_in_state`. The frame rate is fixed at 30 and the seed is 1 unless `-fixedrate` or `-seed` is given.

Shell:

```
BattlefrontII.exe -win -resolution 1920 1080 -nosound -nointro -displayini C:\run\display.ini
    -uidump C:\dumps\shell "ifs_main,ifs_opt_general"
```

Mission, with a spawned player (`play`) and the pause menu over it:

```
BattlefrontII.exe cor1c_con -win -resolution 3840 2160 -nosound -nointro -displayini C:\run\display.ini
    -inputscript C:\run\idle.csv -hudscale 150 -hudwidth 80 -uidump C:\dumps\play "play,ifs_pausemenu"
```

`idle.csv` lets the input script spawn the player and then idles:

```
seconds,in_strafe,in_move,in_turn,in_pitch,in_buttons
600,0,0,0,0,0
```

Mission screens other than `play`, `ifs_pausemenu`, `ifs_sideselect1`, `ifs_pc_SpawnSelect` and `ifs_pc_Spectator` are pushed over the pause menu. Those five are dumped where they are.

Old UI: run from a directory whose `data` folder has `_lvl_pc` but no `ui` folder. The game then uses the old screens and every `rml_frame.available` is false.

State scripts for the lobby, Friends, Galactic Conquest and Rise of the Empire are in `states/`.

## Exit codes and refusals

| Code | When |
|---|---|
| 0 | `index.json` written and every item reached a status. |
| 2 | Refused before the game starts. One line goes to the `-log` file. |
| 3 | The output directory or its `SaveGames` folder cannot be created or read, or a save file cannot be copied. |
| 4 | `index.json` written, but the run failed: the game state changed (`state_changed`), the state script failed (`uistate_error`), a step failed (`step_error`), or a pop did not return to the base screen (`pop_failed`). |

Refused with code 2:
- `-uidump` without `<outdir> <list>`, an outdir path longer than 164 characters, or a list item that is not `screen[.Popup][*N]`. Each part is 1 to 63 characters of `[A-Za-z0-9_]`, and N is 1 to 99 without a leading zero.
- The same screen (case-insensitive) twice in a list.
- No `-resolution W H`.
- No `-displayini`.
- `-norender` or `-renderer d3d9`: dumps need the D3D11 renderer.
- `-uistate`, `-uidumpshow` or `-uidumpframe` without `-uidump`.
- `-uistate`: not an absolute path, cannot be opened or read, size unreadable, over 1 MiB, more than one hard link, path cannot be resolved, or under `<cwd>\data` by its own path or its resolved path.
- An output directory that is not empty.

## What a dump run turns off

- Real mouse and keyboard input, the cursor, focus pause, minimise, fullscreen and borderless (the window is always windowed), and `ScriptCB_QuitToWindows`/`ScriptCB_MinimizeWindow`.
- Sockets: the LAN broadcast sockets, the direct socket and the interface-list socket refuse, Galaxy sign-in refuses, and the RiderLink listener refuses (Debug builds start it without `-riderlink`). Each refusal logs a `UiDump: refused` line.
- Still running: the Steam API is initialised before the command line is parsed (`gf::_sap()->Init`, `pcMain.cpp`; local IPC to the Steam client, no socket of the game's own). `getlocalhost()` still calls `gethostname` and `gethostbyname` (`GameSpyFL/nonport.c`, called from `NetMatch.cpp`), which can make a DNS query.
- Saves: the game's save folder is `<outdir>\SaveGames`. It starts as a copy of the files in `<cwd>\SaveGames`, so the profile loads as usual, and every profile, GC or ROTE save and `LastProfile.txt` write lands in the outdir. Nothing in `<cwd>\SaveGames` is written.
- Mods: the `[Enabled]` overrides file is `<outdir>\mods.ini`. It starts as a copy of `<cwd>\mods\mods.ini`, and every MODS screen switch writes there. Nothing in `<cwd>\mods` is written.
- The window (hidden runs): it is created without `WS_VISIBLE` and never shown, but the frame and the RmlUi overlay are drawn and presented to it every update as in a normal run, so nothing appears on screen and the run uses the same memory as a shown one.

## Driver recipes

These replace a click or skip a screen; they are not fixes for game bugs.

| Recipe | Code | Why |
|---|---|---|
| `ifs_pc_SpawnSelect`: if side select is up, `SpawnDisplay::AcceptSide(1)` and `mMode = eSPAWNDISPLAY` | `UiDump.cpp`, `StartMain` | With input off nothing accepts a side, and `-team` only sets the default team. This is the side half of what `SoldierTrace::UpdateSpawn` does for a scripted spawn, without the spawn. |
| `ifs_pc_Spectator`: if side select is up, `SpawnDisplay::AcceptSide(4)` | `UiDump.cpp`, `StartMain` | The spectate button's click path (`NetGame.cpp`, the "spec" branch); `UpdateSpectate` then pushes the screen. |
| Skip list: `ifs_attract`, `ifs_boot`, `ifs_legal`, `ifs_movietrans`, `ifs_mp_autonet`, `ifs_mp_lobby_quick`, `ifs_mpgs_galaxylogin`, `ifs_mpgs_pclogin` | `UiDump.cpp`, `kaSkip` | Boot, attract, movie and login flows, and `ifs_mp_lobby_quick`, whose Enter hosts a lobby and whose Update launches a mission. Pushing them leaves the run's state. A state script that stubs those calls can list a screen in the global table `gUiDumpUnskip` (`gUiDumpUnskip = { ifs_mp_lobby_quick = 1 }`), and the screen is then pushed like any other. A run started without `-nointro` settles its base on the startup screen, which is a skip-list screen (`ifs_legal`). An unskipped item that names that base is dumped in place on the real startup pass, steps and shots included. Before any other item, the driver waits until a screen outside the skip list is current and has been stable for the base wait, and that screen becomes the base (`UiDump base ...`, up to 9000 updates, then the rest is `skipped:base_lost`). |

Both side accepts change the player's team for the rest of the run, so list them after the screens that need side select. They stay in the driver because `SpawnDisplay::AcceptSide` has no Lua entry point.

## all-shell

`all-shell` pushes every shell screen in name order, in one Lua session and with no state script. Some screens change state that the game keeps on purpose, and later screens then forward to another screen (`not_current:<screen>`):

| Screen | Forwards to | Why |
|---|---|---|
| `ifs_main`, `ifs_sp`, `ifs_sp_gc_main` | `ifs_campaign_main` | `ifs_campaign_battle_intro`'s Update calls `Input_Accept`, which saves the campaign (`ifs_campaign_main:SaveState`, `ScriptCB_SaveCampaignState`) before `ScriptCB_EnterMission`. With a saved campaign these screens resume it. |
| `ifs_sp_era` | `ifs_sp_briefing` | the same saved campaign |
| `ifs_spacetraining`, `ifs_trailer` | `ifs_sp_campaign` | after `ifs_freeform_main`'s one-time init (stops and closes the shell movie, loads `gal\gal1.lvl`) their movie does not start, and their Update pops them when no movie plays |
| `ifs_campaign_end` | `ifs_credits` | its Update pushes the credits, always |
| `ifs_instant_top`, `ifs_split_map` | `ifs_missionselect` | their Enter forwards, always |
| `ifs_start` | `ifs_login` | its Enter forwards to the profile login, always; with a saved campaign the login's done handler (`ifs_start_OnLoginDone`) goes on to `ifs_campaign_main` |
| `ifs_freeform_purchase` | (none) | its Enter pushes `ifs_freeform_purchase_tech`, which only the Galactic Conquest start registers |

The first six dump `ok` when named on their own. The always-forwarding screens need a state script that holds them (see `states/gc.lua` and `states/rote.lua`).

## Frame rules

All compares use `rect_dp`, which is frame-relative dp on both sides.

- Engine: `rect_dp = rect_px * engine_frame.dp_per_px`. In the shell `rect_px` is in 800x600 back-buffer pixels. In a mission it is in client pixels.
- RmlUi: `rect_dp = (rect_px - rml_frame rect origin) / rml_frame.dp_ratio`. `rect_px` is in client pixels. In the shell the frame has a letterbox, so the origin is not 0,0.
- RmlUi HUD (`rml_hud`): `rect_dp = (rect_px - rml_hud rect origin) * rml_hud.dp_per_px`, with `dp_per_px` the engine's `1 / FrameScale`, not the HUD context's dp ratio of 1. The HUD context covers the back buffer, so the origin is 0,0.
- `rect_px` and `rect_dp` are RmlUi layout boxes. An element under a CSS transform (its own or an ancestor's) also has `rect_px_xf`/`rect_dp_xf`, the box of its four corners after the transform, and `transform`, the 4x4 matrix in rows, applied to RmlUi context pixels.
- Rects are `[x0, y0, x1, y1]`. Non-finite values are written as `null`.

## State-script hooks

The script runs once, after the first stable base screen. It replaces `ScriptCB_*` functions and globals. It must not open files or sockets, or sign in. All hooks are optional globals:

| Hook | Called |
|---|---|
| `gUiDump_fnReady()` | Every update until it returns true (cap 9000 updates). Then the base screen is taken again. |
| `gUiDump_fnBefore(screen, popup)` | Before each item is pushed. |
| `gUiDump_fnAfter(screen, popup)` | After each item is popped or dumped. |
| `gUiDump_fnOpenPopup(screen, popup)` | For `screen.Popup` items, after the screen has settled. It must open the popup. |

A hook error gives status `hook_error:<hook>`. A script load or run error is written to `index.json` `uistate_error`.

## Steps

A state script can drive a screen like a mouse would, with no real input. `gUiDumpSteps` maps a screen name to a list of steps. After the screen has settled (and its popup is open), one step runs per update, then the screen is dumped as usual.

| Step | Does |
|---|---|
| `{"hover", id}` | Moves the pointer to the centre of the visible RmlUi element with that `id` (`li_m_1`, `bt_add`, `ck_1`, ...). RmlUi gets the move as the real cursor's, so `:hover` and the Lua hover both follow, and the engine gets the same mouse position event a real move makes. |
| `{"click", id}` | Hover, then press with the accept input a real click makes, then release: three updates. |
| `{"press", id}` | Moves the pointer to the element and presses the accept input without releasing it. Later `hover` steps move with the button held, as a drag does. |
| `{"release"}` | Releases a `press` where the pointer is. |
| `{"wheel", n}` | Turns the mouse wheel `n` notches at the pointer (-100 to 100, positive scrolls down). |
| `{"key", name}` | Presses a key: `left`, `right`, `up`, `down`, `home`, `end`, `backspace`, `delete`, `enter`, a letter `a`-`z` or a digit `0`-`9`. It reaches RmlUi only while a text input or an open select of a document that owns input has focus; otherwise it does nothing. `enter` reaches RmlUi only while an open select has focus, and closes it. |
| `{"text", s}` | Types `s` (1 to 63 bytes, each 32 to 126 or 128 to 254). Each byte is one Latin-1 character, so `"\233"` types é, except 128 to 159, which go through the Windows ANSI code page as a real key press does (`"\128"` types € on code page 1252). Same focus rule as `key`. |
| `{"leave"}` | Moves the pointer outside the window, off every element. |
| `{"wait", n}` | Waits `n` updates (1 to 9000). |
| `{"shot", name}` | Writes `<screen>.<name>.bmp`, the presented frame with the RmlUi overlay (client size, 24-bit), and `<screen>.<name>.json`, the dump at that moment. Takes two updates. |

Classic (non-RmlUi) screens: when no RmlUi element has the id, `hover`, `click` and `press` take a Lua path to an engine element with a hotspot (`ifs_main.buttons.opts.label`, `ifs_mp_sessionlist.listbox.2`) and point at the centre of its hotspot; `path@0.25` points at that fraction of its width. A held `press` then repeats the accept input on each move while `gbWantMousedownEvents` is set, as a held button does. `wheel` also sends one GeneralUp or GeneralDown per notch when RmlUi does not own the mouse, and `key` and `text` also send the engine key event (`Input_KeyDown`) when no RmlUi text field wants keys.

A step that fails (unknown verb, no visible element with that id, bad name) stops the steps and gives status `step_error:<n> <verb>: <why>` and exit code 4.

```lua
gUiDumpSteps = {
    ifs_missionselect = {
        {"click", "li_m_2"}, {"wait", 10}, {"shot", "picked"},
        {"click", "bt_add"}, {"leave"}, {"wait", 10}, {"shot", "added"},
    },
}
```

## index.json

| Field | Meaning |
|---|---|
| `format` | 1 |
| `build` | `Release`, `Debug`, `Test` or `Asan` |
| `platform` | `Win32` or `Win64` |
| `resolution` | `[w, h]` from `-resolution` |
| `state` | `shell` or `mission` |
| `mission` | mission name or null |
| `uistate` | state script file name or null |
| `window` | `hidden` or `shown` |
| `base` | screen current before the list ran |
| `settle` | updates waited before each dump |
| `uistate_error` | state script error or null |
| `truncated` | true when the list had more than 512 items or screens; the rest were dropped |
| `screens[]` | `order`, `screen`, `file` (null when not written), `status`, `reason` (skip reason or null), `base_ok` (true when the pop came back to the base screen, false on `pop_failed`, null for items that are not pushed and popped) |

The log has one `UiDump mem <item> ws= private= runtime_free= lua_free= ui_free=` line per item, after its pop: process working set and private bytes, and the free bytes of the Runtime, Lua and Ui heaps. With `*N` they show whether repeat visits grow.

## Screen files

One `<screen>.json`, `<screen>.<Popup>.json` or `<screen>@N.json` per item. Header: the index fields `format` to `uistate`, then:

| Field | Meaning |
|---|---|
| `screen`, `status`, `current`, `popup` | item, status, current screen, open popup |
| `settle`, `turn`, `spawn_turn` | settle updates, mission turn (null in the shell), turn the player spawned (`play` only) |
| `error` | only when the size check failed |
| `engine_frame` | `backbuffer`, `client`, `present_rect`, `px_unit` (`backbuffer` or `client`), `dp_per_px`, `layout {size, safe, scale}`, `interface` (px space of engine `rect_px`) |
| `screen_info` | the five `ScriptCB_GetScreenInfo` values |
| `hudscale`, `hudwidth` | HUD size settings |
| `anim` | `rml_time`, `updates`, `active_flashy`, `gButton_CurSizeAdd`, `gButton_CurDir`, `gListbox_CurSizeAdd`, `gListbox_CurDir`, `gFlashObj_CurSizeAdd`, `gFlashObj_CurDir` |
| `lua_walk_truncated` | true when the Lua alias walk hit its caps |
| `engine[]` | engine elements in walk order |
| `hud[]` | mission only: `factory`, `name`, `path` (walk path or null) |
| `rml_frame` | `available`, `rect [left, top, w, h]` in client px, `dp_ratio` |
| `rml[]` | open RmlUi documents |
| `rml_error` | only when the RmlUi walk ran out of Ui heap: `heap`. The RmlUi part is then written as unavailable, and RmlUi stays on for later items. |
| `rml_hud` | mission only: the RmlUi HUD records, see below |
| `truncated` | true when any engine-side cap was hit: more than 16384 engine elements, a path longer than 159 characters, more than 2048 HUD elements, more than 16384 held paths, more than 16384 `rml_hud` records, or the texture name table was full |

### engine[]

Every element: `path` (`view0|full/<group>/<i.j.k>`, group root `.../root`), `parent`, `index`, `crc`, `type` (`screen_group`, `group`, `flashy_text`, `text`, `masked_bitmap`, `bitmap`, `border`, `model`, `other`), `on`, `vis`, `alpha` (effective, 0-255), `color` (the element's own bytes), `rgba` (effective colour bytes as the engine draws them: own colour times the parents', alpha only through groups that pass it on), `mirrored`, `lua` (sorted alias paths), `ui_hide`, `ui_want`, `xform {m, sx, sy}`, `hotspot {local, px, world_px} | null` (`world_px` is null when the element was never placed).

By type:
- bitmap: `rect_px`, `rect_dp`, `rect_layout`, `texture` (hash, or `movie:<player>:<slot>`), `texture_name`, `uv`, `rect_drawn_px`/`rect_drawn_dp` (the drawn vertices, rounded to whole local units by the engine, projected) and, for a shadow-style bitmap that is not additive, `rect_shadow_px`/`rect_shadow_dp` (the same vertices at the shadow offset)
- border: the rects, `border {local, size, uv, border_uv, texture, texture_name}`, and when it can draw, `rect_drawn_*` and `rect_shadow_*` from its 16 drawn vertices
- text: the rects, `text`, `lines`, `num_lines`, `extent`, `max_line_extent`, `font`, `font_h`, `align [h, v]` (h: 0 left, 1 right, 2 centre), `box`, `scale`, `leading`, `spacing`, `break`, `clip`, `anchor_dp` and `baseline_dp` (one value per engine line: x of the alignment anchor, the left edge, right edge or centre of the text box, and y of the line's baseline, the bottom of `H` in the engine font, both projected) and, for shadow-style text, `shadow_anchor_dp` and `shadow_baseline_dp`
- model: `rect_drawn_px`/`rect_drawn_dp` (the 8 corners of the model's bounding box projected, the box the HUD mirror tests for overlap), `mesh_px`/`mesh_dp` (every vertex of every mesh segment projected through the same matrices; null when a segment could not be read), `mesh_points`, `mesh_boned` (skinned segments, not walked; `mesh_px` is then null) and `mesh_unread` (segments whose vertices could not be read). Models use the view-projection the interface screen drew with in the last frame. A model's `hotspot` is its drawn screen box, set each frame from its posed segments: a rigid segment's box through its bone, and every vertex of a skinned segment through its bone as the renderer skins it.
- flashy text: the text fields and `flashy {left, mid, right, left_name, mid_name, right_name, offset, expand, width, tail, state, time, flipped, xflipped, right_justify, draw_bg, bg}`, where `bg` is three `{texture, local, px}` quads or null

Texture names come from the texture chunks as they load (dump runs only), then from strings in the screen's Lua tables. They are null only for hash `#00000000` or a texture that never loaded.

### rml[]

Each document: `model`, `table`, `popup`, `visible`, `values` (the data model, sorted; a list is an array with one object per record, `{}` for a record without fields), `held` (the engine paths of every element the document's Lua table holds; a `.../root` path holds its whole group), `elements[]`.

Each element: `index`, `parent`, `tag`, `id`, `class` (sorted), `rect_px`, `rect_dp`, `rect_px_xf`/`rect_dp_xf`/`transform` (transformed elements only), `visible`, `opacity`, `background` (computed `background-color` as `[r, g, b, a]`), `pointer_events` (`auto` or `none`). Text nodes add `text`, `face` (the `gamefont_*` RedFont family the text is drawn with, `null` for any other face) and `lines [{text, pos, width}]`; `pos` and `width` are in RmlUi px and the node's rect is its first baseline point. Images add `image {decorator, sources [{token, lvl, hash, uv}]}`. A mirrored element adds `mirror {via, engine, lua}`.

### rml_hud

`available` (false when the HUD is not drawn by RmlUi, for example the old UI), `rect` (`[0, 0, w, h]` of the HUD contexts, null when not available), `dp_per_px` (the engine frame's), `elements[]`.

One element per drawn RmlUi HUD piece, in engine draw order per context: `engine` (path of the engine leaf), `context` (`hud` and `hudfull` for the layout-file HUD, `huddisplay` for C++ display groups), `kind` (the engine leaf's `type`), `part` (`quad`, `text` or `icon`), `shadow` (the black copy drawn before the leaf), `rgba`.

- quad and icon: `rgba` (the colour bytes the mirror sent: the engine colour, or `0, 0, 0, a >> 1` for a shadow), `vertex_rgba` (the colour the mesh is drawn with: white vertices times the per-draw colour, premultiplied; alpha 0 for additive), `rect_px`/`rect_dp` (the drawn mesh bounds: projected vertices plus the render translation, without the half pixel the renderer adds for game textures), `additive`, `texture` (hash), `uv` (the first and last vertex's UVs). `vertex_rgba`, the rects and `uv` are null when the quad is hidden (texture not loaded).
- text (one per line element): `rgba` (the line's colour, which the renderer applies per draw), `line` (engine line index), `font` (`hf-*` class), `font_px` (computed `font-size`), `text`, `rect_px`/`rect_dp` (ink extent in x, the text node's line box in y), `x_dp` (`[left, right]` of the laid-out line), `anchor_dp` (the left, right or centre of `x_dp` by the engine leaf's alignment), `baseline_dp` (the text node's offset plus `GetLines()[0].position`, RmlUi's laid-out baseline) and `baseline_drawn_dp` (the same with the offset rounded to whole pixels, as `Geometry::Render` places the glyph mesh).

## Statuses

`ok`, `not_current:<screen>`, `not_in_state`, `skipped` (with `reason`: a skip-list reason, `bad name` or `duplicate name` from `all-shell`/`all-mission`), `skipped:state_changed`, `skipped:base_lost` (after a `pop_failed`), `state_changed:<hash>`, `no_popup_recipe`, `popup_not_open:<popup>`, `hook_error:<hook>`, `step_error:<step>`, `pause_failed:<screen>`, `unpause_failed:<screen>`, `no_player`, `pop_failed:<screen>`, `size_mismatch`, `write_failed`.

The first problem found sets the status. A size check failure on an item that already has a status is added after it, for example `hook_error:gUiDump_fnBefore;size_mismatch`, and the sizes are in `error`.

## uidiff.py

Python 3, standard library only. The report goes to stdout as UTF-8 and the exit code is 0. `--selftest` exits 1 if a check fails.

```
python tools/uidump/uidiff.py OLD_DIR NEW_DIR [--tol 0.5] [--otol 0.0001] [--screen NAME] > report.txt
python tools/uidump/uidiff.py --held NEW_DIR > report.txt
python tools/uidump/uidiff.py --selftest
```

- Old UI against new UI: engine elements match by first Lua alias, then path. Each visible RmlUi element matches an old engine element by `mirror.engine`. Otherwise, first inside the document's `held` set and then among the visible engine elements, it is matched by equal text or equal texture hash, then the nearest box with every edge within 8 dp.
- Text and texture matches are one to one. Every candidate pair is scored (text: the alignment anchor distance used for the compare, plus the baseline distance outside the engine box; texture: centre distance) and pairs are taken from the smallest score, each engine element once. Pairs over 32 dp are not taken. An element left without a match that had candidates is listed as `ambiguous`; one without candidates as `unmatched`.
- Transformed RmlUi elements are compared by `rect_dp_xf`; transformed text by its line ends mapped through `transform`.
- Two dumps that both have RmlUi (for example Win32 and Win64): RmlUi elements are compared with each other, including `rect_dp_xf`.
- `--held`: RmlUi against the engine elements it holds, inside one dump.
- An RmlUi image is compared with its engine element's `rect_drawn_dp` (the drawn vertices, which RmlUi images sit on) when the element has one, otherwise with `rect_dp`. Other boxes use `rect_dp`; the report adds `drawn` after the engine label when the drawn rect was used.
- Boxes are flagged over `--tol` dp. Text is flagged when its alignment anchor is off by more than `--tol` or its baseline is outside the engine text box. The width difference is listed as `text width (font)`. Pulsed alpha is listed and not flagged.
- `--otol` is the RmlUi opacity tolerance between two dumps. Win32 runs x87 at 24-bit precision, which rounds RmlUi animation start times to float, so animated opacity can differ from Win64 by up to about 1e-4 in runs shorter than 1024 s.

HUD rules, reported per screen in a `hud:` block that ends with counts of quads, texts, shadows, icons, engine-kept leaves and checked models:

- `rml_hud` records match their engine leaf by `engine` path: in `--held` within the dump, old UI against new UI in the old dump. Old against new uses the old leaf's `rect_drawn_dp` (the new dump's own when the old has none, which is listed); the old and new engine `rect_dp` are compared as for every engine element, so a layout move shows.
- Quads: every edge of `rect_dp` within `--tol` of the engine's `rect_drawn_dp` (`rect_shadow_dp` for a shadow copy), never of `rect_dp`. The texture hash equals the engine's, and the UVs equal the engine's `uv` (`border.uv` for a border) within 1e-5. `vertex_rgba` must be `rgba` premultiplied (alpha 0 when additive).
- Texts: `anchor_dp` and `baseline_dp` within `--tol` of the engine's `anchor_dp` and `baseline_dp` for the record's `line` (the `shadow_` ones for a shadow copy), the baseline inside the engine box, and the text equal to the engine line unless that line has a `{Name}` group. The width difference against the engine box is listed as `text width (font)`, and the drawn baseline difference is listed. Cap height is not compared.
- Colour: in `--held`, `rgba` equals the engine leaf's `rgba` (shadow copies `0, 0, 0, a >> 1`). Old against new, the rgb bytes must be equal and a different alpha is listed as a pulse.
- Models: each visible model's `mesh_dp` must lie inside its `rect_drawn_dp`; a model without a mesh box is listed. Engine-kept leaves in the mirrored groups keep their old `alpha`, `rgba`, `rect_dp` and `rect_drawn_dp`.
- Two dumps that both have `rml_hud` (for example Win32 and Win64): records match by engine path, part, shadow, line and order; boxes, anchors and baselines within `--tol`; `rgba`, `vertex_rgba`, texture, text and `font_px` equal.
- Each `rml_hud` `rect_dp` is checked against `(rect_px - origin) * dp_per_px`.
