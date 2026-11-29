# v143-Win64 causes

Every pinned x64 table and every x64 change to it, one line each: `` `<table> <row>` | <cause> | <the cause> ``. A row key is the row's key columns joined by `/`, and `*` means every row of the table. A subject that is not a table row names what the cause pins. The detail of each cause is in the git history of this file.

## Rows

- `mem-peaks *` | C-X64-TABLES | Re-captured after the x64 Lua bin re-tune and the Lua heap cap; every row other than the Lua heap and `LuaN` pool rows equals the previous x64 pin (C-MEMPEAKS-X64-PARITY in the v143 folder).
- `mem-peaks *` | C-HEAPCAP-X64-Lua-RETUNE | The x64 Lua heap row moves in cap, peak, used and allocs because the re-tuned bins serve the x64 Lua sizes from pools.
- `mem-peaks *` | C-X64-RUNTIME-ALLOCS | x64 Runtime `allocs` exceed x86 by the extra x64 pool growths, because pool pages hold fewer pointer-width nodes.
- `pool-sizes *` | C-X64-TABLES | Equal to the x86 `pool-sizes.txt`, because script pool sizes are counts that do not depend on pointer width; kept as its own file.
- `cloth-headroom *` | C-X64-TABLES | Every row differs from x86 in `free` only, because the Runtime cap and the bytes used after load both depend on pointer width.
- `lua-bins *` | C-X64-LUA-BINS | The x64 Lua bin table, 48 bins per mission with spill 0 and grown 0, tuned for the x64 Lua object sizes.
- `lua-hist *` | C-X64-LUA-HIST | The x64 Lua demand per 4-byte bin, larger than x86 because Lua objects hold pointers; the bin re-tune works from it.
- `offthread *` | C-X64-TABLES | The headless section has the x86 rows with `crash-delayload-x64` for `crash-delayload`, all 0, because no off-thread source is new on x64.
- `offthread sound-on` | C-X64-TABLES-SOUNDON | The x64 sound-on section has the x86 shape and values once x64 sound-on runs stopped crashing.
- `commit *` | C-X64-COMMIT-TABLE | x64 `commit-flat` compares the settled game-owned commit with a pinned row per Steam state, hog mode and game state.
- `initializers *` | C-X64-MAP-TABLES | The three initializer tables of the x64 Release map; apart from C-X64-MAP-DECOR and C-X64-MAP-CONSTINIT they hold the x86 rows in the x86 order.
- `initializers *` | C-X64-MAP-DECOR | x64 decoration: C names have no leading `_` (`__xc_a` for `___xc_a`), pointers carry the `E` (`__ptr64`) modifier (`?pre_cpp_initializer@@3P6AXXZEA` for `?pre_cpp_initializer@@3P6AXXZA`), and the undecorated text names `__ptr64`.
- `initializers-di *` | C-X64-MAP-DECOR | Template arguments decorate pointers as `PEA` (`ListPool@PEAVAIVisRegion@@H` for `ListPool@PAVAIVisRegion@@H`); the undecorated text is the x86 text.
- `initializers-discarded *` | C-X64-MAP-DECOR | The x86 rows with the `E` pointer modifier (`2P6AXXZEA@@3P6AXXZEA` for `2P6AXXZA@@3P6AXXZA`).
- `initializers *` | C-X64-MAP-CONSTINIT | The x64 compiler folds the constructors of `bandwidthQueue` (NetDrag.obj, an all-zero `NetPktGroup[3]` placed in `.bss`) and `RedAutoSettings::sCustomRenderPresets` (pcRedAutoSettings.obj, a `RenderOptionsT[3]` whose 2, 1, 0.5f, 800 and 600 values sit in `.data` at 0x1405EA180) into static data, so neither has an `$initializer$` row; x86 runs both as 3-pass constructor loops at startup (`??__EbandwidthQueue@@YAXXZ` at 0x403190 from `.CRT$XCU`, `??__EsCustomRenderPresets@RedAutoSettings@@YAXXZ` at 0x406980 from `.CRT$XCL`), so the x64 XCU and XCL each hold one entry fewer.
- `initializers-di *` | C-X64-MAP-CONSTINIT | The same two objects have no `??__E` dynamic initializer on x64.
- `initializers Allocator.obj` | C-PATHMAP-ANON-HASH | The compiler derives the `?A0x<hash>` token of an anonymous namespace from the source path, so building without checkout paths (`/experimental:deterministic /pathmap:<root>\=.\`, plan 53-11) renamed the two `Allocator.obj` rows from `?A0xffc11138` to `?A0x5c82e19c`, the same token as on Win32; row numbers and order are unchanged. Proof, `src\RedEngineFL\Util\ext\Allocator.cpp` compiled with its Win32 Release command and one change each: no new option in `C:\Dev\OpenSWBF2` gives `ffc11138`; no new option on a copy in a second folder gives `1e611610`, so the old value matched in one checkout only; `/experimental:deterministic` alone gives `d030be15`; with `/pathmap:<root>\=.\` gives `5c82e19c`, also in the Win32 and Win64 gate-built objects; mapped to `Q\` instead gives `dba92a3d`; the second folder with its own `/pathmap:<folder>\=.\` gives `5c82e19c`, so the new value does not depend on the checkout folder. Approved by the user (53-CONTEXT D-44).
- `initializers-di Allocator.obj` | C-PATHMAP-ANON-HASH | The same token in the two `??__E` rows of `Allocator.obj`.

## Subjects with no table row

- `folder v143-Win64` | C-X64-BASELINE-FOLDER | Pool block sizes, blocks per page and Runtime free bytes depend on pointer width, so the x64 build's layout-dependent tables live in their own folder.
- `commit rest` | C-X64-COMMIT-STEAM | The commit rest counted private regions the game does not own, such as the Steam overlay's, so the Test build keeps a ledger of its own reservations.
- `limit pool entries` | C-X64-POOL-ENTRIES | The 16 MiB pool byte ceiling was written for 4-byte pointers, so the entry byte limit scales with `sizeof(void*)` to keep x86 counts on x64.
- `heapcap x64-Lua` | C-HEAPCAP-X64-Lua-RETUNE | x64 `kLuaHeapSize` is 0x1570000 from the peak ratio 1.337 after the bin re-tune, and `kArenaSize` keeps the x64 Runtime cap.
- `limit cloth ceiling` | C-X64-CLOTH-CEILING | The cloth allocator charges a pointer-width node per page against its byte ceiling, so x64 widens the ceiling to hold at least the x86 allocations.
