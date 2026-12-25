param(
    [string]$RmlUiVersion = '6.3',
    [string]$RmlUiCommit = 'ba95ffe8bfb6370efb2cdcca927eaad4710c5413',
    [string]$RmlUiSha256 = 'd977298bb6147610e5984d5db85ddf284020d655a8713913f6982074f1dbdede',
    [string]$FreeTypeVersion = '2.14.3',
    [string]$FreeTypeSha256 = '36bc4f1cc413335368ee656c42afca65c5a3987e8768cc28cf11ba775e785a5f',
    [string]$FreeTypeKeyFingerprint = 'E30674707856409FF1948010BE6C3AAC63AD8E3F',
    [string]$WorkDir,
    [switch]$Verify
)
$ErrorActionPreference = 'Stop'
$ProgressPreference = 'SilentlyContinue'
$root = Split-Path $PSScriptRoot -Parent
if (-not $WorkDir) { $WorkDir = Join-Path $env:TEMP 'openswbf2-update-rmlui' }
$WorkDir = [IO.Path]::GetFullPath($WorkDir)
$rmlOut = Join-Path $root 'src\RmlUiFL'
$ftOut = Join-Path $root 'src\FreeTypeFL'
$rmlRepo = 'https://github.com/mikke89/RmlUi'
$rmlUrl = "$rmlRepo/archive/refs/tags/$RmlUiVersion.tar.gz"
$ftUrl = "https://download.savannah.gnu.org/releases/freetype/freetype-$FreeTypeVersion.tar.xz"
$ftKeyUrl = "https://keyserver.ubuntu.com/pks/lookup?op=get&search=0x$FreeTypeKeyFingerprint"
$ftSources = @('src/base/ftsystem.c', 'src/base/ftinit.c', 'src/base/ftdebug.c', 'src/base/ftbase.c', 'src/base/ftbitmap.c', 'src/base/ftmm.c', 'src/truetype/truetype.c', 'src/cff/cff.c', 'src/psaux/psaux.c', 'src/psnames/psnames.c', 'src/pshinter/pshinter.c', 'src/sfnt/sfnt.c', 'src/smooth/smooth.c')
$ftModules = @(
    @('FT_Driver_ClassRec', 'tt_driver_class'),
    @('FT_Driver_ClassRec', 'cff_driver_class'),
    @('FT_Module_Class', 'psaux_module_class'),
    @('FT_Module_Class', 'psnames_module_class'),
    @('FT_Module_Class', 'pshinter_module_class'),
    @('FT_Module_Class', 'sfnt_module_class'),
    @('FT_Renderer_Class', 'ft_smooth_renderer_class')
)
$ftOptionsOff = @('FT_CONFIG_OPTION_ENVIRONMENT_PROPERTIES', 'FT_CONFIG_OPTION_USE_LZW', 'FT_CONFIG_OPTION_USE_ZLIB', 'FT_CONFIG_OPTION_MAC_FONTS', 'FT_CONFIG_OPTION_INCREMENTAL', 'FT_CONFIG_OPTION_SVG', 'TT_CONFIG_OPTION_BYTECODE_INTERPRETER')
$ftDefines = @('FT2_BUILD_LIBRARY', 'FT_CONFIG_MODULES_H=<openswbf2/ftmodule.h>', 'FT_CONFIG_OPTIONS_H=<openswbf2/ftoption.h>', 'FT_CONFIG_STANDARD_LIBRARY_H=<openswbf2/ftstdlib.h>', '_CRT_SECURE_NO_WARNINGS')
$rmlDropped = @('Include/RmlUi/Core/Containers/robin_hood.h', 'Include/RmlUi/Core/Containers/itlib/', 'Include/RmlUi/Core/Containers/LICENSE.txt')
$notOwned = @{
    RmlUiFL = @('^RmlUiFL\.vcxproj', '^(RENDERER|BLUR|DATAVIEW)-COPY\.md$')
    FreeTypeFL = @('^FreeTypeFL\.vcxproj')
}
$crlf = "`r`n"
$utf8 = New-Object Text.UTF8Encoding($false)

function Fail([string]$msg) {
    Write-Host "update-rmlui: $msg"
    exit 1
}

function Get-FileSha256([string]$path) {
    $sha = [Security.Cryptography.SHA256]::Create()
    $stream = [IO.File]::OpenRead($path)
    try { $bytes = $sha.ComputeHash($stream) } finally { $stream.Dispose() }
    return -join ($bytes | ForEach-Object { $_.ToString('x2') })
}

function Get-TextSha256([string]$text) {
    $sha = [Security.Cryptography.SHA256]::Create()
    $bytes = $sha.ComputeHash($utf8.GetBytes($text))
    return -join ($bytes | ForEach-Object { $_.ToString('x2') })
}

function ConvertTo-Posix([string]$path) {
    $p = $path -replace '\\', '/'
    if ($p -match '^([A-Za-z]):/(.*)$') { return '/' + $Matches[1].ToLowerInvariant() + '/' + $Matches[2] }
    return $p
}

function Reset-Dir([string]$path) {
    if (Test-Path -LiteralPath $path) { Remove-Item -LiteralPath $path -Recurse -Force }
    New-Item -ItemType Directory -Path $path -Force | Out-Null
}

function Write-Bytes([string]$path, [byte[]]$bytes) {
    $dir = Split-Path $path -Parent
    if (-not (Test-Path -LiteralPath $dir)) { New-Item -ItemType Directory -Path $dir -Force | Out-Null }
    [IO.File]::WriteAllBytes($path, $bytes)
}

function Write-CrlfText([string]$path, [string[]]$lines) {
    Write-Bytes $path $utf8.GetBytes((($lines -join $crlf) + $crlf))
}

function Get-GitRoot {
    $exec = (& git --exec-path).Trim()
    return [IO.Path]::GetFullPath((Join-Path $exec '..\..\..'))
}

function Invoke-Native([string]$exe, [string[]]$argv, [string]$log) {
    $ErrorActionPreference = 'Continue'
    $out = @(& $exe @argv 2>&1 | ForEach-Object { "$_" })
    $code = $LASTEXITCODE
    if ($log) { [IO.File]::WriteAllLines($log, [string[]]$out) }
    return @{ Code = $code; Out = $out }
}

function Invoke-Bash([string]$command, [string]$log) {
    return Invoke-Native $script:bash @('-c', $command) $log
}

function Get-VcEnv([string]$vcArch) {
    $vs = $null
    $vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
    if (Test-Path -LiteralPath $vswhere) {
        $vs = & $vswhere -latest -version '[17.0,18.0)' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath | Select-Object -First 1
    }
    if (-not $vs) { Write-Host 'Visual Studio 2022 with the C++ x86/x64 build tools not found.'; exit 2 }
    $vcvars = Join-Path $vs 'VC\Auxiliary\Build\vcvarsall.bat'
    if (-not (Test-Path -LiteralPath $vcvars)) { Fail "vcvarsall.bat not found at $vcvars" }
    $lines = & cmd.exe /c "call `"$vcvars`" $vcArch >nul 2>&1 && set"
    if ($LASTEXITCODE -ne 0) { Fail "vcvarsall $vcArch failed" }
    $envMap = @{}
    foreach ($l in $lines) {
        $i = $l.IndexOf('=')
        if ($i -gt 0) { $envMap[$l.Substring(0, $i)] = $l.Substring($i + 1) }
    }
    if ($envMap['VSCMD_ARG_TGT_ARCH'] -ne $vcArch) { Fail "vcvarsall $vcArch gave target '$($envMap['VSCMD_ARG_TGT_ARCH'])'" }
    $envMap['VSLANG'] = '1033'
    return $envMap
}

function Invoke-WithEnv([hashtable]$envMap, [scriptblock]$block) {
    $saved = @{}
    foreach ($k in $envMap.Keys) {
        $saved[$k] = [Environment]::GetEnvironmentVariable($k, 'Process')
        [Environment]::SetEnvironmentVariable($k, $envMap[$k], 'Process')
    }
    try { return & $block }
    finally {
        foreach ($k in $saved.Keys) { [Environment]::SetEnvironmentVariable($k, $saved[$k], 'Process') }
    }
}

function Get-Download([string]$url, [string]$path) {
    [Net.ServicePointManager]::SecurityProtocol = [Net.SecurityProtocolType]::Tls12
    Invoke-WebRequest -Uri $url -OutFile $path -UseBasicParsing
}

function Get-Pinned([string]$url, [string]$path, [string]$sha256) {
    if (-not (Test-Path -LiteralPath $path)) { Get-Download $url $path }
    $hash = Get-FileSha256 $path
    if ($hash -ne $sha256) { Remove-Item -LiteralPath $path -Force; Fail "$url SHA-256 $hash, expected $sha256" }
    return $hash
}

function Get-RemoteRef([string]$repo, [string]$ref) {
    $r = Invoke-Native 'git' @('ls-remote', $repo, $ref, "$ref^{}") $null
    if ($r.Code -ne 0) { $r.Out | ForEach-Object { Write-Host $_ }; Fail "git ls-remote $repo $ref failed" }
    $map = @{}
    foreach ($l in $r.Out) {
        if ($l -match '^([0-9a-f]{40})\s+(\S+)$') { $map[$Matches[2]] = $Matches[1] }
    }
    if ($map.ContainsKey("$ref^{}")) { return $map["$ref^{}"] }
    if ($map.ContainsKey($ref)) { return $map[$ref] }
    Fail "git ls-remote $repo has no $ref"
}

function Get-RelFiles([string]$dir) {
    $list = New-Object 'System.Collections.Generic.List[string]'
    foreach ($f in Get-ChildItem -LiteralPath $dir -Recurse -File) {
        $list.Add(($f.FullName.Substring($dir.Length + 1) -replace '\\', '/'))
    }
    $arr = [string[]]$list.ToArray()
    [Array]::Sort($arr, [StringComparer]::Ordinal)
    return $arr
}

function Copy-Rel([string]$from, [string]$to, [string]$rel) {
    $src = Join-Path $from ($rel -replace '/', '\')
    if (-not (Test-Path -LiteralPath $src)) { Fail "missing upstream file $rel" }
    Write-Bytes (Join-Path $to ($rel -replace '/', '\')) ([IO.File]::ReadAllBytes($src))
}

function Get-HeaderClosure([string]$srcRoot, [string]$cfgRoot, [string[]]$sources, [hashtable]$envMap) {
    $clArgs = @('/nologo', '/showIncludes', '/Zs', '/TC')
    foreach ($d in $ftDefines) { $clArgs += "/D$d" }
    $clArgs += @("/I$cfgRoot", ('/I' + (Join-Path $srcRoot 'include')))
    $clArgs += @($sources | ForEach-Object { $_ -replace '/', '\' })
    $r = Invoke-WithEnv $envMap {
        Push-Location -LiteralPath $srcRoot
        try { Invoke-Native 'cl.exe' $clArgs $null } finally { Pop-Location }
    }
    if ($r.Code -ne 0) { $r.Out | Select-Object -Last 40 | ForEach-Object { Write-Host $_ }; Fail 'cl /showIncludes failed' }
    $set = New-Object 'System.Collections.Generic.SortedSet[string]' -ArgumentList ([StringComparer]::Ordinal)
    foreach ($l in $r.Out) {
        if ($l -match '^Note: including file:\s*(.+)$') {
            $p = [IO.Path]::GetFullPath($Matches[1].Trim())
            if ($p.StartsWith($srcRoot + '\', [StringComparison]::OrdinalIgnoreCase)) {
                [void]$set.Add(($p.Substring($srcRoot.Length + 1) -replace '\\', '/'))
            }
        }
    }
    return @($set)
}

function Test-Skip([string]$rel, [string[]]$patterns) {
    foreach ($p in $patterns) { if ($rel -match $p) { return $true } }
    return $false
}

function Compare-Trees([string]$expected, [string]$actual, [string[]]$patterns) {
    $diffs = @()
    $list = {
        param($dir)
        $m = @{}
        if (Test-Path -LiteralPath $dir) {
            foreach ($f in Get-ChildItem -LiteralPath $dir -Recurse -File) {
                $rel = $f.FullName.Substring($dir.Length + 1)
                if (-not (Test-Skip $rel $patterns)) { $m[$rel] = $f.FullName }
            }
        }
        $m
    }
    $e = & $list $expected
    $a = & $list $actual
    foreach ($k in ($e.Keys | Sort-Object)) {
        if (-not $a.ContainsKey($k)) { $diffs += "missing in ${actual}: $k"; continue }
        if ($k -eq 'UPSTREAM.md') {
            $et = [IO.File]::ReadAllText($e[$k]) -replace '(?m)^Generated: .*$', ''
            $at = [IO.File]::ReadAllText($a[$k]) -replace '(?m)^Generated: .*$', ''
            if ($et -cne $at) { $diffs += "differs: $k" }
        } elseif ((Get-FileSha256 $e[$k]) -ne (Get-FileSha256 $a[$k])) { $diffs += "differs: $k" }
    }
    foreach ($k in ($a.Keys | Sort-Object)) {
        if (-not $e.ContainsKey($k)) { $diffs += "not generated: $k" }
    }
    return $diffs
}

function Write-Tree([string]$stage, [string]$outDir, [string[]]$patterns) {
    if (Test-Path -LiteralPath $outDir) {
        foreach ($f in Get-ChildItem -LiteralPath $outDir -Recurse -File) {
            $rel = $f.FullName.Substring($outDir.Length + 1)
            if (-not (Test-Skip $rel $patterns)) { Remove-Item -LiteralPath $f.FullName -Force }
        }
        Get-ChildItem -LiteralPath $outDir -Recurse -Directory | Sort-Object { $_.FullName.Length } -Descending | Where-Object { -not (Get-ChildItem -LiteralPath $_.FullName -Force) } | Remove-Item -Force
    }
    foreach ($f in Get-ChildItem -LiteralPath $stage -Recurse -File) {
        $rel = $f.FullName.Substring($stage.Length + 1)
        Write-Bytes (Join-Path $outDir $rel) ([IO.File]::ReadAllBytes($f.FullName))
    }
}

$gitRoot = Get-GitRoot
$script:bash = Join-Path $gitRoot 'bin\bash.exe'
$gpg = Join-Path $gitRoot 'usr\bin\gpg.exe'
$gpgv = Join-Path $gitRoot 'usr\bin\gpgv.exe'
foreach ($tool in $script:bash, $gpg, $gpgv) { if (-not (Test-Path -LiteralPath $tool)) { Fail "Git for Windows tool not found: $tool" } }

New-Item -ItemType Directory -Path $WorkDir -Force | Out-Null
$dl = Join-Path $WorkDir 'dl'
New-Item -ItemType Directory -Path $dl -Force | Out-Null
$extract = Join-Path $WorkDir 'src'
Reset-Dir $extract

$tagCommit = Get-RemoteRef $rmlRepo "refs/tags/$RmlUiVersion"
if ($tagCommit -ne $RmlUiCommit) { Fail "RmlUi tag $RmlUiVersion points at $tagCommit, expected $RmlUiCommit" }
$rmlTar = Join-Path $dl "RmlUi-$RmlUiVersion.tar.gz"
$rmlHash = Get-Pinned $rmlUrl $rmlTar $RmlUiSha256
$r = Invoke-Bash "tar -xzf '$(ConvertTo-Posix $rmlTar)' -C '$(ConvertTo-Posix $extract)'" $null
if ($r.Code -ne 0) { $r.Out | ForEach-Object { Write-Host $_ }; Fail 'RmlUi tar extraction failed' }
$rmlSrc = Join-Path $extract "RmlUi-$RmlUiVersion"
if (-not (Test-Path -LiteralPath (Join-Path $rmlSrc 'Include\RmlUi\Core.h'))) { Fail "no Include/RmlUi/Core.h in $rmlSrc" }
Write-Host "update-rmlui: RmlUi $RmlUiVersion tag $tagCommit, archive SHA-256 $rmlHash"

$ftTar = Join-Path $dl "freetype-$FreeTypeVersion.tar.xz"
$ftSig = "$ftTar.sig"
$ftKey = Join-Path $dl 'freetype-release-key.asc'
$ftHash = Get-Pinned $ftUrl $ftTar $FreeTypeSha256
Get-Download "$ftUrl.sig" $ftSig
Get-Download $ftKeyUrl $ftKey
$gpgDir = Join-Path $WorkDir 'gnupg'
Reset-Dir $gpgDir
$keyring = Join-Path $gpgDir 'freetype.gpg'
$r = Invoke-Native $gpg @('--batch', '--yes', '--dearmor', '--output', ($keyring -replace '\\', '/'), ($ftKey -replace '\\', '/')) $null
if ($r.Code -ne 0) { $r.Out | ForEach-Object { Write-Host $_ }; Fail 'gpg --dearmor of the FreeType release key failed' }
$r = Invoke-Native $gpgv @('--status-fd', '1', '--keyring', ($keyring -replace '\\', '/'), ($ftSig -replace '\\', '/'), ($ftTar -replace '\\', '/')) $null
if ($r.Code -ne 0) { $r.Out | ForEach-Object { Write-Host $_ }; Fail "signature check of freetype-$FreeTypeVersion.tar.xz failed" }
$valid = @($r.Out | Where-Object { $_ -match '^\[GNUPG:\] VALIDSIG ' })
if ($valid.Count -ne 1) { Fail "signature check of freetype-$FreeTypeVersion.tar.xz gave $($valid.Count) VALIDSIG lines" }
$sigPrimary = ($valid[0] -split '\s+')[-1]
if ($sigPrimary -ne $FreeTypeKeyFingerprint) { Fail "freetype-$FreeTypeVersion.tar.xz is signed by $sigPrimary, expected $FreeTypeKeyFingerprint" }
if (-not ($r.Out | Where-Object { $_ -match '^\[GNUPG:\] GOODSIG ' })) { Fail "no GOODSIG for freetype-$FreeTypeVersion.tar.xz" }
$r = Invoke-Bash "tar -xJf '$(ConvertTo-Posix $ftTar)' -C '$(ConvertTo-Posix $extract)'" $null
if ($r.Code -ne 0) { $r.Out | ForEach-Object { Write-Host $_ }; Fail 'FreeType tar extraction failed' }
$ftSrc = Join-Path $extract "freetype-$FreeTypeVersion"
$ftVer = [IO.File]::ReadAllText((Join-Path $ftSrc 'include\freetype\freetype.h'))
$verParts = $FreeTypeVersion.Split('.')
foreach ($pair in @(@('FREETYPE_MAJOR', $verParts[0]), @('FREETYPE_MINOR', $verParts[1]), @('FREETYPE_PATCH', $verParts[2]))) {
    if ($ftVer -notmatch ('(?m)^#define ' + $pair[0] + '\s+' + $pair[1] + '\s*$')) { Fail "freetype.h does not define $($pair[0]) $($pair[1])" }
}
Write-Host "update-rmlui: freetype-$FreeTypeVersion.tar.xz SHA-256 $ftHash, signed by $sigPrimary"

$rmlStage = Join-Path $WorkDir 'out\RmlUiFL'
$ftStage = Join-Path $WorkDir 'out\FreeTypeFL'
foreach ($d in $rmlStage, $ftStage) { Reset-Dir $d }

$rmlFiles = New-Object 'System.Collections.Generic.List[string]'
$rmlFiles.Add('Include/RmlUi/Core.h')
foreach ($sub in 'Include/RmlUi/Config', 'Include/RmlUi/Core', 'Source/Core') {
    $base = Join-Path $rmlSrc ($sub -replace '/', '\')
    foreach ($rel in (Get-RelFiles $base)) {
        $full = "$sub/$rel"
        $skip = $false
        foreach ($d in $rmlDropped) { if ($full -eq $d -or ($d.EndsWith('/') -and $full.StartsWith($d))) { $skip = $true } }
        if ($full -match '/CMakeLists\.txt$') { $skip = $true }
        if (-not $skip) { $rmlFiles.Add($full) }
    }
}
foreach ($d in $rmlDropped) {
    $p = Join-Path $rmlSrc ($d.TrimEnd('/') -replace '/', '\')
    if (-not (Test-Path -LiteralPath $p)) { Fail "expected dropped file $d is no longer upstream" }
}
$rmlFiles.Add('Backends/RmlUi_Renderer_DX11.h')
$rmlFiles.Add('Backends/RmlUi_Renderer_DX11.cpp')
$rmlFiles.Add('LICENSE.txt')
$rmlVendored = [string[]]$rmlFiles.ToArray()
[Array]::Sort($rmlVendored, [StringComparer]::Ordinal)
foreach ($f in $rmlVendored) { Copy-Rel $rmlSrc $rmlStage $f }
$thinRel = 'Source\Core\FontEngineDefault\FreeTypeInterface.cpp'
function Set-SourceEdits($relativePath, $edits) {
    $path = Join-Path $rmlStage $relativePath
    $source = [IO.File]::ReadAllText($path)
    foreach ($e in $edits) {
        $at = $source.IndexOf($e[0], [StringComparison]::Ordinal)
        if ($at -lt 0 -or $source.IndexOf($e[0], $at + 1, [StringComparison]::Ordinal) -ge 0) { Fail "$relativePath no longer has exactly one '$($e[0].Trim())'" }
        $source = $source.Remove($at, $e[0].Length).Insert($at, $e[1])
    }
    Write-Bytes $path $utf8.GetBytes($source)
}
$thinEdits = @(
    @('int named_style_index)', 'int named_style_index, float thinning)'),
    @("	// Initialise the character mapping on the face.", "	face->generic.data = reinterpret_cast<void*>(intptr_t(thinning * 65536.f + 0.5f));`n`n	// Initialise the character mapping on the face."),
    @("#include FT_MULTIPLE_MASTERS_H`n", "#include FT_MULTIPLE_MASTERS_H`n#include FT_OUTLINE_H`n"),
    @("`t}`n`n`terror = FT_Render_Glyph(", ("`t}`n`telse if (ft_face->generic.data && ft_face->glyph->format == FT_GLYPH_FORMAT_OUTLINE)`n`t{`n" +
        "`t`tconst FT_Long em = FT_MulFix(ft_face->units_per_EM, ft_face->size->metrics.y_scale);`n" +
        "`t`tFT_Outline_Embolden(&ft_face->glyph->outline, -FT_MulFix(em, FT_Long(reinterpret_cast<intptr_t>(ft_face->generic.data))));`n`t}`n`n`terror = FT_Render_Glyph("))
)
Set-SourceEdits $thinRel $thinEdits
Set-SourceEdits 'Source\Core\FontEngineDefault\FreeTypeInterface.h' (, @('int named_instance_index = 0);', 'int named_instance_index, float thinning);'))
$familyEdits = @(
    @("static FontProvider* g_font_provider = nullptr;`n", "static FontProvider* g_font_provider = nullptr;`nfloat (*font_thinning)(const String& family) = nullptr;`n"),
    @('FreeType::LoadFace(data, source, face_index, variation.named_instance_index);', 'FreeType::LoadFace(data, source, face_index, variation.named_instance_index, font_thinning ? font_thinning(font_family) : 0.f);')
)
Set-SourceEdits 'Source\Core\FontEngineDefault\FontProvider.cpp' $familyEdits
$suspendRel = 'Source\Core\Element.cpp'
Set-SourceEdits $suspendRel (, @("		children[i]->Update(dp_ratio, vp_dimensions);`n", "	{`n		if (children[i]->GetOwnerDocument() != children[i].get() || !children[i]->HasAttribute(`"suspended`"))`n			children[i]->Update(dp_ratio, vp_dimensions);`n	}`n"))
$forRel = 'Source\Core\DataViewDefault.cpp'
$forPath = Join-Path $rmlStage $forRel
$forText = [IO.File]::ReadAllText($forPath)
$forEdits = @(
    @("static constexpr int SortOffset_DataChecked = 110;`n", "static constexpr int SortOffset_DataChecked = 110;`nstatic constexpr int SortOffset_DataFor = -1;`n"),
    @("DataViewFor::DataViewFor(Element* element) : DataView(element, 0) {}", "DataViewFor::DataViewFor(Element* element) : DataView(element, SortOffset_DataFor) {}")
)
foreach ($e in $forEdits) {
    $at = $forText.IndexOf($e[0], [StringComparison]::Ordinal)
    if ($at -lt 0 -or $forText.IndexOf($e[0], $at + 1, [StringComparison]::Ordinal) -ge 0) { Fail "$forRel no longer has exactly one '$($e[0].Trim())'" }
    $forText = $forText.Remove($at, $e[0].Length).Insert($at, $e[1])
}
Write-Bytes $forPath $utf8.GetBytes($forText)
$sizeRel = 'Source\Core\ElementStyle.cpp'
$sizePath = Join-Path $rmlStage $sizeRel
$sizeText = [IO.File]::ReadAllText($sizePath)
$sizeEdits = @(
    , @("values.font_weight(), (int)values.font_size()));", "values.font_weight(), (int)(values.font_size() + 0.5f)));")
)
foreach ($e in $sizeEdits) {
    $at = $sizeText.IndexOf($e[0], [StringComparison]::Ordinal)
    if ($at -lt 0 -or $sizeText.IndexOf($e[0], $at + 1, [StringComparison]::Ordinal) -ge 0) { Fail "$sizeRel no longer has exactly one '$($e[0].Trim())'" }
    $sizeText = $sizeText.Remove($at, $e[0].Length).Insert($at, $e[1])
}
Write-Bytes $sizePath $utf8.GetBytes($sizeText)
$lineRel = 'Source\Core\ElementText.cpp'
$lineMeasure = 'font_engine_interface->GetStringWidth(font_face_handle, line + token, text_shaping_context)'
$lineEdits = @(
    @("`t`tCharacter previous_codepoint = Character::Null;`n`t`tif (!line.empty())`n`t`t`tprevious_codepoint =`n`t`t`t`tStringUtilities::ToCharacter(StringUtilities::SeekBackwardUTF8(&line.back(), line.data()), line.data() + line.size());`n", ''),
    @("`t`tint token_width = font_engine_interface->GetStringWidth(font_face_handle, token, text_shaping_context, previous_codepoint);`n", ''),
    @('(is_last_token ? line_width + right_spacing_width : line_width));', '(is_last_token ? right_spacing_width : 0.f));'),
    @('if (token_width > max_token_width)', "if ($lineMeasure > max_token_width)"),
    @('max_token_width = RoundDownToIntegerClamped(maximum_line_width - line_width);', 'max_token_width = RoundDownToIntegerClamped(maximum_line_width);'),
    @("`t`t`t`t`t`ttoken_width = font_engine_interface->GetStringWidth(font_face_handle, token, text_shaping_context, previous_codepoint);`n`n`t`t`t`t`t`tif (force_loop_break_at_end || token_width <= max_token_width)", "`t`t`t`t`t`tif (force_loop_break_at_end ||`n`t`t`t`t`t`t`t$lineMeasure <= max_token_width)"),
    @("`t`tline_width += token_width;`n", "`t`tline_width = (float)font_engine_interface->GetStringWidth(font_face_handle, line, text_shaping_context);`n")
)
Set-SourceEdits $lineRel $lineEdits
$rmlCpp = @($rmlVendored | Where-Object { $_.StartsWith('Source/Core/') -and $_.EndsWith('.cpp') })
$rmlHdr = @($rmlVendored | Where-Object { ($_.StartsWith('Include/') -or $_.StartsWith('Source/Core/')) -and ($_.EndsWith('.h') -or $_.EndsWith('.inl') -or $_.EndsWith('.hpp')) })
$rmlOther = @($rmlVendored | Where-Object { ($_.StartsWith('Include/') -or $_.StartsWith('Source/')) -and $rmlCpp -notcontains $_ -and $rmlHdr -notcontains $_ })
if ($rmlOther.Count -ne 0) { Fail "unexpected RmlUi files: $($rmlOther -join ', ')" }
$cmakeCount = @(Get-ChildItem -LiteralPath (Join-Path $rmlSrc 'Source\Core') -Recurse -File -Filter 'CMakeLists.txt').Count
$props = @('<?xml version="1.0" encoding="utf-8"?>', '<Project xmlns="http://schemas.microsoft.com/developer/msbuild/2003">', '  <ItemGroup>')
$props += @($rmlCpp | ForEach-Object { '    <ClCompile Include="$(MSBuildThisFileDirectory)' + ($_ -replace '/', '\') + '" />' })
$props += @('  </ItemGroup>', '  <ItemGroup>')
$props += @($rmlHdr | ForEach-Object { '    <ClInclude Include="$(MSBuildThisFileDirectory)' + ($_ -replace '/', '\') + '" />' })
$props += @('  </ItemGroup>', '</Project>')
Write-CrlfText (Join-Path $rmlStage 'RmlUiFL.files.props') $props

$cfgStage = Join-Path $ftStage 'openswbf2'
$optText = [IO.File]::ReadAllText((Join-Path $ftSrc 'include\freetype\config\ftoption.h'))
foreach ($name in $ftOptionsOff) {
    $found = [regex]::Matches($optText, "(?m)^#define $name[ \t]*$")
    if ($found.Count -ne 1) { Fail "ftoption.h has $($found.Count) active definitions of $name" }
    $optText = $optText.Remove($found[0].Index, $found[0].Length).Insert($found[0].Index, "/* #define $name */")
}
if ($optText -notmatch '(?m)^#define TT_CONFIG_OPTION_GX_VAR_SUPPORT[ \t]*$') { Fail 'ftoption.h no longer turns on TT_CONFIG_OPTION_GX_VAR_SUPPORT' }
Write-Bytes (Join-Path $cfgStage 'ftoption.h') $utf8.GetBytes($optText)
$stdText = [IO.File]::ReadAllText((Join-Path $ftSrc 'include\freetype\config\ftstdlib.h'))
$stdOld = "#define ft_scalloc   calloc`n#define ft_sfree     free`n#define ft_smalloc   malloc`n#define ft_srealloc  realloc`n"
$stdNew = (@('#ifdef __cplusplus', 'extern "C" {', '#endif', 'void*  OpenSWBF2FtCalloc( size_t  count, size_t  size );', 'void   OpenSWBF2FtFree( void*  block );', 'void*  OpenSWBF2FtMalloc( size_t  size );', 'void*  OpenSWBF2FtRealloc( void*  block, size_t  size );', '#ifdef __cplusplus', '}', '#endif', '', '#define ft_scalloc   OpenSWBF2FtCalloc', '#define ft_sfree     OpenSWBF2FtFree', '#define ft_smalloc   OpenSWBF2FtMalloc', '#define ft_srealloc  OpenSWBF2FtRealloc') -join "`n") + "`n"
$stdAt = $stdText.IndexOf($stdOld, [StringComparison]::Ordinal)
if ($stdAt -lt 0 -or $stdText.IndexOf($stdOld, $stdAt + 1, [StringComparison]::Ordinal) -ge 0) { Fail 'ftstdlib.h no longer has exactly one ft_scalloc/ft_sfree/ft_smalloc/ft_srealloc block' }
Write-Bytes (Join-Path $cfgStage 'ftstdlib.h') $utf8.GetBytes($stdText.Remove($stdAt, $stdOld.Length).Insert($stdAt, $stdNew))
Write-CrlfText (Join-Path $cfgStage 'ftmodule.h') @($ftModules | ForEach-Object { "FT_USE_MODULE( $($_[0]), $($_[1]) )" })

$headerSet = New-Object 'System.Collections.Generic.SortedSet[string]' -ArgumentList ([StringComparer]::Ordinal)
foreach ($arch in 'x86', 'x64') {
    $envMap = Get-VcEnv $arch
    foreach ($h in (Get-HeaderClosure $ftSrc $ftStage $ftSources $envMap)) { [void]$headerSet.Add($h) }
}
$ftInclude = @(Get-RelFiles (Join-Path $ftSrc 'include') | ForEach-Object { "include/$_" })
$closure = @($headerSet | Where-Object { $ftSources -notcontains $_ -and -not $_.StartsWith('include/') })
$closureOutside = @($closure | Where-Object { -not $_.StartsWith('src/') })
if ($closureOutside.Count -ne 0) { Fail "FreeType closure reaches outside include/ and src/: $($closureOutside -join ', ')" }
$closureH = @($closure | Where-Object { $_.EndsWith('.h') })
$closureC = @($closure | Where-Object { -not $_.EndsWith('.h') })
$ftFiles = New-Object 'System.Collections.Generic.List[string]'
foreach ($f in @($ftInclude) + @($ftSources) + @($closure) + @('LICENSE.TXT', 'docs/FTL.TXT')) { $ftFiles.Add($f) }
$ftVendored = [string[]]$ftFiles.ToArray()
[Array]::Sort($ftVendored, [StringComparer]::Ordinal)
foreach ($f in $ftVendored) { Copy-Rel $ftSrc $ftStage $f }
$props = @('<?xml version="1.0" encoding="utf-8"?>', '<Project xmlns="http://schemas.microsoft.com/developer/msbuild/2003">', '  <ItemGroup>')
$props += @($ftSources | ForEach-Object { '    <ClCompile Include="$(MSBuildThisFileDirectory)' + ($_ -replace '/', '\') + '" />' })
$props += @('  </ItemGroup>', '</Project>')
Write-CrlfText (Join-Path $ftStage 'FreeTypeFL.files.props') $props
Write-Host "update-rmlui: RmlUi $($rmlCpp.Count) sources, $($rmlHdr.Count) headers; FreeType $($ftSources.Count) sources, $($ftInclude.Count) public headers, $($closureH.Count) private headers, $($closureC.Count) included sources"

$rmlListHash = Get-TextSha256 (($rmlVendored -join "`n") + "`n")
$ftListHash = Get-TextSha256 (($ftVendored -join "`n") + "`n")
$ftCredit = 'Portions of this software are copyright ' + [char]0x00A9 + ' 2026 The FreeType Project (https://freetype.org). All rights reserved.'
$regen = 'Regenerate: powershell -NoProfile -ExecutionPolicy Bypass -File tools/update-rmlui.ps1; check: the same with -Verify (it regenerates src/RmlUiFL and src/FreeTypeFL in -WorkDir and compares)'

Write-CrlfText (Join-Path $rmlStage 'NOTICE.txt') @(
    "This software uses RmlUi $RmlUiVersion ($rmlRepo), licensed under the MIT License. The license text is in LICENSE.txt. Source: $rmlUrl (SHA-256 $RmlUiSha256, tag commit $RmlUiCommit)."
)
Write-CrlfText (Join-Path $ftStage 'NOTICE.txt') @(
    "This software uses FreeType $FreeTypeVersion (https://freetype.org), used under the FreeType License (docs/FTL.TXT; LICENSE.TXT explains the choice of license). Source: $ftUrl (SHA-256 $FreeTypeSha256).",
    '',
    $ftCredit
)

Write-CrlfText (Join-Path $rmlStage 'UPSTREAM.md') @(
    '# RmlUi subset',
    '',
    "Generated: $((Get-Date).ToString('yyyy-MM-dd'))",
    '',
    "- Version: $RmlUiVersion",
    "- Source: $rmlUrl",
    "- Source SHA-256: $RmlUiSha256",
    "- Tag commit: $RmlUiCommit (refs/tags/$RmlUiVersion, checked with git ls-remote $rmlRepo)",
    '- Licence: MIT, LICENSE.txt; NOTICE.txt is ours',
    '- Bytes: every vendored file except the ones under Changed is copied byte for byte from the archive; line endings are not changed',
    "- Changed: $($thinRel -replace '\\', '/') and .h: LoadFace takes the thinning of the face as a fraction of the em and keeps it in 16.16 in FT_Face's generic.data; after a successful FT_Load_Glyph of an outline glyph of a thinned face, BuildGlyph calls FT_Outline_Embolden with minus that fraction of the em in 26.6 pixels before FT_Render_Glyph. Reason: Arial Black drawn from its unhinted outlines has heavier stems than the retail gamefont, and thinning by a fraction of the em looks the same at every size. Glyph advances and metrics are not changed, so letter spacing and layout stay the same. FT_Outline_Embolden is in src/base/ftoutln.c, which src/base/ftbase.c already compiles",
    "- Changed: Source/Core/FontEngineDefault/FontProvider.cpp asks the engine for the thinning of each family through the function pointer Rml::font_thinning, 0 when it is not set. UiSystem sets it and registers Arial Black once per thinning, each family with its own glyph cache over the same source bytes",
    "- Changed: $($forRel -replace '\\', '/') gives DataViewFor the sort offset SortOffset_DataFor = -1 instead of 0, so a data-for view updates before the views on its iteration elements, which share its depth; see DATAVIEW-COPY.md",
    "- Changed: $($sizeRel -replace '\\', '/') asks the font engine for the face at the computed font-size rounded to the nearest px, (int)(values.font_size() + 0.5f), instead of truncated, (int)values.font_size(). Reason: screen and HUD text sizes are arbitrary products of the font cell, the text scale and the frame scale (12.6 dp is 12.6 px at 1920x1080), and truncation drew the text up to a whole px smaller, which put its ink up to 1.4 dp low against the engine text it replaces. The computed font-size itself is not changed, so line-height, em and ex lengths stay the same",
    "- Changed: $($suspendRel -replace '\\', '/') skips a document that has the attribute suspended, and everything under it, in Element::Update. Reason: UiSystem keeps the documents of left screens for reuse, and a kept document is hidden, so walking its elements every frame is wasted",
    "- Changed: $($lineRel -replace '\\', '/') measures the whole line with GetStringWidth after each token is added in GenerateLine, instead of adding up the token widths, and its fit tests (the token and the broken-word part) compare the width of the line with the token added against the line box, so the token width alone and previous_codepoint are no longer measured. Reason: GetStringWidth returns whole px, and the game's bitmap faces (gamefont_*) have advances that are not whole px at most frame scales, so a sum of rounded token widths put centred and right-aligned text up to half a px per word off. A fit test on the token alone could pass a token that took the measured line past the box, or refuse one that fit. The default engine's advances and kerning are whole px, so its line widths and breaks do not change",
    "- Sources: $($rmlCpp.Count) .cpp files, all of Source/Core/** (Core, Elements, Layout, FontEngineDefault); upstream's CMake build compiles every one of them",
    "- Headers: $($rmlHdr.Count) files from Include/RmlUi/Core.h, Include/RmlUi/Config/** and Include/RmlUi/Core/** and the private headers under Source/Core/**",
    "- Reference only, not compiled: Backends/RmlUi_Renderer_DX11.h and Backends/RmlUi_Renderer_DX11.cpp, kept unchanged so the engine's copy of the renderer can be compared with them",
    "- Dropped: Include/RmlUi/Core/Containers/robin_hood.h, Include/RmlUi/Core/Containers/itlib/** and their licence file Include/RmlUi/Core/Containers/LICENSE.txt (only Config/Config.h includes them, and only without RMLUI_NO_THIRDPARTY_CONTAINERS, which OpenSWBF2.RmlUi.props always defines)",
    "- Dropped: the $cmakeCount CMakeLists.txt files under Source/Core (the build is RmlUiFL.vcxproj)",
    '- Not taken: Include/RmlUi/{Debugger,Lua,Lottie,SVG}, Include/RmlUi/{Debugger,Lua}.h, Source/{Debugger,Lua,Lottie,SVG}, Samples, Tests, Dependencies, Utilities, CMake and the other backends (no Lua plugin: the game keeps Lua 5.0.2; no scripting or plugins in screen files)',
    '- Ours: RmlUiFL.vcxproj, RmlUiFL.vcxproj.filters, RmlUiFL.files.props (generated list of the sources and headers), NOTICE.txt, UPSTREAM.md, RENDERER-COPY.md (engine renderer), BLUR-COPY.md (engine blur font effect) and DATAVIEW-COPY.md (the DataViewDefault.cpp change)',
    "- File list SHA-256: $rmlListHash (the sorted relative paths of the vendored upstream files, one per line, LF)",
    "- $regen",
    '',
    '## Exemptions',
    '',
    'RmlUiFL.vcxproj builds a static library under OpenSWBF2.Game.props and OpenSWBF2.RmlUi.props. Its one exemption is that Debug compiles it with MaxSpeed and default inlining: unoptimized, opening a menu screen spends over 200 ms in data binding.'
)

Write-CrlfText (Join-Path $ftStage 'UPSTREAM.md') @(
    '# FreeType subset',
    '',
    "Generated: $((Get-Date).ToString('yyyy-MM-dd'))",
    '',
    "- Version: $FreeTypeVersion",
    "- Source: $ftUrl",
    "- Source SHA-256: $FreeTypeSha256",
    "- Signature: $ftUrl.sig, checked with gpgv against the key fetched from $ftKeyUrl, primary key fingerprint $FreeTypeKeyFingerprint (Werner Lemberg). The savannah project keyring for freetype is empty, so the key comes from the keyserver and the pinned fingerprint is the trust anchor; Debian's debian/upstream/signing-key.asc and Arch Linux's validpgpkeys for FreeType name the same fingerprint",
    '- Licence: FreeType License (docs/FTL.TXT), chosen as LICENSE.TXT allows; NOTICE.txt carries the credit sentence',
    '- Bytes: every vendored file is copied byte for byte from the archive; line endings are not changed',
    "- Sources: $($ftSources -join ', ') (docs/INSTALL.ANY section I: the required base files, ftbitmap.c and ftmm.c, the TrueType and CFF drivers with sfnt, psaux, psnames and pshinter, and the smooth rasteriser; the autofitter is not taken, so no glyph is auto-hinted)",
    "- Headers: all of include/** ($($ftInclude.Count) files; include/dlg/dlg.h and include/dlg/output.h are not in FreeType's git tree, autogen.sh copies them into the release tarball from the dlg submodule, commit 395ccad2c1e0daae535c4d20bb0a3f2424648e17 of https://github.com/nyorain/dlg, and only FT_DEBUG_LOGGING uses them) and $($closureH.Count) private headers from the cl /showIncludes closure of those sources on x86 and x64",
    "- Included sources: $($closureC.Count) .c files that the sources above include and that are not compiled on their own",
    '- Ours: openswbf2/ftmodule.h (generated module list: truetype, cff, psaux, psnames, pshinter, sfnt, smooth), FreeTypeFL.vcxproj, FreeTypeFL.vcxproj.filters, FreeTypeFL.files.props, NOTICE.txt, UPSTREAM.md',
    "- Changed: openswbf2/ftoption.h is include/freetype/config/ftoption.h with $($ftOptionsOff -join ', ') commented out in upstream's own /* #define ... */ form: no gzip or LZW module is compiled, an environment variable must not change rendering, and Mac resource forks, incremental loading and OT-SVG glyphs are not needed. TT_CONFIG_OPTION_BYTECODE_INTERPRETER is off and the autofitter is not built, so TrueType glyphs are drawn from their unhinted outlines: the retail gamefont is an antialiased bitmap scaled with filtering, and hinting snapped Arial Black's stems to whole pixels. TT_CONFIG_OPTION_GX_VAR_SUPPORT keeps its upstream default because RmlUi calls FT_Get_MM_Var",
    "- Changed: openswbf2/ftstdlib.h is include/freetype/config/ftstdlib.h with ft_scalloc, ft_sfree, ft_smalloc and ft_srealloc defined as OpenSWBF2FtCalloc, OpenSWBF2FtFree, OpenSWBF2FtMalloc and OpenSWBF2FtRealloc instead of calloc, free, malloc and realloc, and those four declared with C linkage above them: the game defines them (src/Battlefront2/Source/UiSystem.cpp) so FreeType's memory comes from the game's capped Ui heap with RmlUi's, not the CRT heap",
    '- Build: FT2_BUILD_LIBRARY, FT_CONFIG_MODULES_H=<openswbf2/ftmodule.h>, FT_CONFIG_OPTIONS_H=<openswbf2/ftoption.h> and FT_CONFIG_STANDARD_LIBRARY_H=<openswbf2/ftstdlib.h>; RmlUiFL uses the same three config macros so library and consumer see one configuration',
    "- File list SHA-256: $ftListHash (the sorted relative paths of the vendored upstream files, one per line, LF)",
    "- $regen",
    '',
    '## Exemptions',
    '',
    'FreeTypeFL.vcxproj builds a static C library under OpenSWBF2.Game.props with no exemption from its flags. Win32 builds with no warning. x64 shows five Level 3 narrowing warnings in upstream code, left visible and not suppressed: C4267 at src/psaux/t1decode.c:2009 and src/psaux/psintrp.c:1012 (values read back from an FT_Hash map whose values FreeType itself inserts from 32-bit codepoints and glyph or subroutine indices), C4267 at src/sfnt/sfdriver.c:884 (ft_strlen of a PostScript name) and src/smooth/ftgrays.c:1895 (band height computed in size_t from the 32-bit TCoord bounding box and only made smaller), and C4244 at src/sfnt/sfdriver.c:1036 (pointer difference within that PostScript name passed as its length).'
)

$sets = @(
    @{ Name = 'RmlUiFL'; Stage = $rmlStage; Out = $rmlOut; Skip = $notOwned.RmlUiFL },
    @{ Name = 'FreeTypeFL'; Stage = $ftStage; Out = $ftOut; Skip = $notOwned.FreeTypeFL }
)
if ($Verify) {
    $total = 0
    foreach ($s in $sets) {
        $diffs = @(Compare-Trees $s.Stage $s.Out $s.Skip)
        $diffs | ForEach-Object { Write-Host "update-rmlui: $($s.Name): $_" }
        $total += $diffs.Count
    }
    if ($total -gt 0) { Fail "$total difference(s) between the regenerated subsets and the tree" }
    Write-Host 'update-rmlui: src/RmlUiFL and src/FreeTypeFL match the regenerated subsets'
    exit 0
}
foreach ($s in $sets) { Write-Tree $s.Stage $s.Out $s.Skip }
Write-Host 'update-rmlui: wrote src/RmlUiFL and src/FreeTypeFL'
exit 0
