# OpenSWBF2 tests

The tests are a small core that CI runs once per pull request and push to `main`, on Win32 and Win64:

- the Release and Test builds of the game and the tests exe;
- unit and net regression tests for fixed memory-safety and security bugs (hostile Lua, chunks, movie headers, network input, stale pointers, x64 pointer width);
- one headless `geo1c_con` mission that must reach its pinned sim digest (`tests\smoke\digest-expected.txt`);
- crash cases that must leave a FATAL log line, the right exit code and a dump;
- `shader-waiting-freed`, a rendered run that guards a use-after-free in shader chunk loading.

## Requirements

- VS2022 with the v143 x86/x64 C++ tools, Windows SDK 10.0.26100.0.
- The retail GameData (`SWBF2_GAMEDATA` or the Steam install). Game runs skip without it.
- For Win64 game runs, the x64 vendor DLLs in the folder named by `SWBF2_VENDOR_X64`.
- Once, as administrator: import `tools\wer-localdumps.reg` and run `tests\gate.cmd firewall`.

## Running

    tests\gate.cmd -Platform Win32,Win64

`tests\gate.cmd` builds the gate tool and runs the steps in `tests\gate\steps.ini`. `-Step <names>` runs only the named steps. A step whose inputs have not changed since it last passed is carried, not run again. Output goes to `artifacts\gate\<stamp>\`.

    tests\gate.cmd clean -Platform Win32,Win64 -Config Release,Test

removes the staged output. `bin\<Platform>\<Config>\data` holds junctions into the retail GameData, so never delete it by hand.

The tests exe also holds one tool: `OpenSWBF2Tests.exe --shader-census --core=<core.lvl> --table-write=<props>` writes `src\RedEngineFL\Graphics\PC\Shaders\hlsl\ShaderPrograms.props` from the retail shaders.

## Writing a test

Unit tests use `TEST_CASE_NAMED` from `harness\tags.h` and run each in their own process. Game-run tests in `tests\game\` declare a `GameRun`, add arguments and expectations, then `Start()` and `Wait()`. `tests\excluded.tsv` lists tests that must not run on a platform or configuration.

The galactic cases (`unit\galactic_*.cpp`) call `EawFL` directly on the data of a Forces of Corruption install and skip when none is found.

Add a test only for a real bug it would catch.
