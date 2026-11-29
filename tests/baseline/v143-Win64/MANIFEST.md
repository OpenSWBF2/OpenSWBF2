# v143-Win64 baseline manifest

## Build

| Key | Value |
|-----|-------|
| toolset | v143 |
| platform | Win64 |
| configuration | Release |

Why this folder exists, and the cause of every file in it, are in [CAUSES.md](CAUSES.md).

## Text artifacts

| File | SHA-256 | Produced by |
|------|---------|-------------|
| `CAUSES.md` | F4AD4DF3DE761CBE0153035B6CB7D2C7959FD582659335AC8952B16555351EA7 | written by hand |
| `cloth-headroom.txt` | 41AEB30AEEEAD219D7902AFA2466EAEA49E92BA7272DD573B69FDD7594F47E16 | `capture-vs2013.ps1 -Platform x64 -Tables` from `run.ps1 -Platform x64 -Configuration Release -Smoke All -HogAddrSpace` |
| `commit.txt` | CBC526594DCBF8439B42D654C160CC8972A1F065E8764DFFF1D7C3BD157A88D1 | `capture-commit.ps1 -Platform x64 -HogAddrSpace` with `-SteamState Running` and `Closed`, two byte-identical captures per Steam state |
| `initializers.txt` | 4D14CA485B95132A2B2FA59834AE5A63F89364188B914FE5067CFB89C04DA098 | `tests\gate.cmd -Tier milestone -Platform Win64 -Step capture-map` |
| `initializers-di.txt` | 1A7DE09EDB2E2DA225505C470A62329357B9698AD333E61A20349DE099DBE24A | `tests\gate.cmd -Tier milestone -Platform Win64 -Step capture-map` |
| `initializers-discarded.txt` | 749DC14D01122B0DE9FA45C6DB727FE8340845E1FFC7EC914B994639A31FAF6F | `tests\gate.cmd -Tier milestone -Platform Win64 -Step capture-map` |
| `lua-bins.txt` | 0EFAB44960946F206921DAA9E71B9307F0B01EB54B4E154A21A63D9B6BE249B0 | `capture-vs2013.ps1 -Platform x64 -Configuration Test -Tables -LuaBinsDir` from `run.ps1 -Platform x64 -Configuration Test -Smoke All -HogAddrSpace` |
| `lua-hist.txt` | 9AFF9F6B2C07256C9D154DF4B3386B3BA98EC88E2713F1581F72611F9034116C | `capture-vs2013.ps1 -Platform x64 -Configuration Test -Tables -LuaBinsDir` from `run.ps1 -Platform x64 -Configuration Test -Smoke All -HogAddrSpace` |
| `mem-peaks.txt` | A5091DFC387F4BA961EA87F955F7B0CCA2671E5D3B010EC7430C9086207C65E2 | `capture-vs2013.ps1 -Platform x64 -Tables` from `run.ps1 -Platform x64 -Configuration Release -Smoke All -HogAddrSpace` |
| `offthread.txt` | E3F46CF5D5CEF8311712AC8DC4E5C94F45FCD4ECCB623A5A16414B0FFE641A22 | `capture-vs2013.ps1 -Platform x64 -Configuration Test -Tables -OffThreadDir` from `run.ps1 -Platform x64 -Configuration Test -Smoke All -HogAddrSpace` and `-OffThreadSoundDir` from `soundon.ps1 -Platform x64` |
| `pool-sizes.txt` | 8F41DB67DA10ECBD1F1E12ADF06DECFA9153C7BB288C84B8F211CB697295E087 | `capture-vs2013.ps1 -Platform x64 -Tables` from `run.ps1 -Platform x64 -Configuration Release -Smoke All -HogAddrSpace` |

## Notes

- Each table names its commit on its first line, except the three `initializers*.txt` tables, which have no commit line, like their x86 copies.
- `initializers.txt`, `initializers-di.txt` and `initializers-discarded.txt` come from the Win64 Release map of the 132a3314 tree (game exe SHA-256 `E95171F229C327CA5D33AA7C4B422BD65739A053B60D9BA5CAE41D5667DE1C24`), captured before they were pinned; every difference from the x86 tables has its cause in `CAUSES.md` (C-X64-MAP-DECOR, C-X64-MAP-CONSTINIT).
- `commit.txt` was captured on 79299a77 (C-X64-COMMIT-TABLE in `CAUSES.md`, plan 49-05); the x64 `commit-flat` test in `tests\game\standard.cpp` reads it with the run's recorded `steam=` and hog mode.
- `mem-peaks.txt`, `pool-sizes.txt`, `cloth-headroom.txt` and `lua-bins.txt` were captured from the 49-13 exe (first line 9d3e9374, its parent; C-X64-TABLES in `CAUSES.md`), each from two byte-identical x64 `-HogAddrSpace` captures. `mem-peaks.txt` replaces the 2e0803ec table (C-MEMPEAKS-X64-PARITY in `tests/baseline/v143/CAUSES.md`) moved here from `tests/baseline/v143/mem-peaks-x64.txt` in 49-01 (C-X64-BASELINE-FOLDER).
- `offthread.txt` was pinned in 49-13 with the tables above (C-X64-TABLES) and captured again on 8b9e9406 in 50-13 with its `## sound-on` section (C-X64-TABLES-SOUNDON in `CAUSES.md`). That capture used one x64 Test `-Smoke All -HogAddrSpace` run and two `soundon.ps1 -Platform x64` runs, and its two captures are byte-identical. The rows above `## sound-on` equal the 49-13 pin, and the section itself is recorded, not compared.
- `lua-hist.txt` was captured on 502047e0 (C-X64-LUA-HIST in `CAUSES.md`, plan 49-07) from two byte-identical x64 Test `-Smoke All -HogAddrSpace` captures; a bin re-tune must leave it unchanged.
- The `Tables::*` compares on Win64 read a table from this folder when it exists here and from `tests/baseline/v143` otherwise.
- `Baseline::Verify::v143-Win64` checks this manifest.
- `tests/tables/tables_readers.cpp` holds the reader of every file here, and the unit check `BaselineReadersCheck` fails on a file with no reader.
- Plan 53-02 moved this folder, byte for byte, from `tests/baseline/v143-x64`, set the title and the `platform` row to `Win64` and named the folder `v143-Win64` in the `CAUSES.md` subject; no table changed. The commands above name the folder and platform as they were when each file was captured.
- Plan 53-09 changed, with the user's approval, the `?A0x` token of the two `Allocator.obj` rows in `initializers.txt` and in `initializers-di.txt` from `ffc11138` to `5c82e19c` (C-PATHMAP-ANON-HASH in `CAUSES.md`); no other byte changed.
