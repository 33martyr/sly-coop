# Native Windows build for SafeHouse 0.5.469 (local-only)

This reproduces the pinned Sly2-only experimental build: original C++ room/waypoint presence, Windows x64, OpenGL, static GLFW/FAudio, no editor or Vulkan. It is not full playable co-op. The same native build can be reused for independently staged actor/world/mission integrations without overwriting the verified baseline. Use the user's installed official release and converted data; no game ISO, artwork, recording, proprietary mod binary, upstream executable or DLL is to be distributed with the project.

## Pinned toolchain and dependencies

| Input | Proven version and SHA-256/commit |
| --- | --- |
| SafeHouse | [v0.5.469](https://github.com/FridiNaTor1/SafeHouse/releases/tag/v0.5.469), commit `41f2b459de3a3154715b363acc5fa35119e57ddb` |
| LLVM/MinGW x64 UCRT | [20260616](https://github.com/mstorsjo/llvm-mingw/releases/tag/20260616), `llvm-mingw-20260616-ucrt-x86_64.zip`, SHA256 `b9b68a4d276e16fa25802aaba458e4638f64b3884c290aaccdc2d87083b6ca35`, Clang 22.1.8 (same upstream CI toolchain release) |
| CMake | [4.5.2](https://github.com/Kitware/CMake/releases/tag/v4.5.2), `cmake-4.5.2-windows-x86_64.zip`, SHA256 `146cb18047db605762c0ac1297fc52236d6d03ac0b866a40bbd680534d96d01d` |
| w64devkit | [2.12.1](https://github.com/skeeto/w64devkit/releases/tag/v2.12.1), `w64devkit-x64-2.12.1.7z.exe`, SHA256 `4b83a2d99084cd47a63d7845cfcf6cb21423a2b941ef59f7b17d152d82e3333a`; provides Ninja 1.13.2, gendef and dlltool (not game compiler) |
| GLFW | [3.4](https://github.com/glfw/glfw/tree/3.4), source `.tar.gz` SHA256 `c038d34200234d071fae9345bc455e4a8f2f544ab60150765d7704e08f3dac01` |
| FAudio | [25.02](https://github.com/FNA-XNA/FAudio/tree/25.02), source `.tar.gz` SHA256 `eab667d231e5036b0e5c3c6f89fb4ea792284493d46161bc056a88a6dadc2683` |
| FFmpeg | [n7.1.1](https://github.com/FFmpeg/FFmpeg/tree/n7.1.1), commit `db69d06eeeab4f46da15030a80d539efb4503ca8` |
| SDL2 | 2.30.11 headers vendored in exact SafeHouse tree and matching installed DLL |

Download these only from official sources, verify archive SHA-256, then extract outside the project. Supply tool paths below. The installed SafeHouse executable must report ProductVersion 0.5.469; `avcodec-61.dll` must report FFmpeg 7.1.1 and SDL2 2.30.11. The installed `libc++.dll`, `libunwind.dll` and `libwinpthread-1.dll` should hash identically to the LLVM release files. The checkout's latest vendored FFmpeg libraries have different major DLL versions: don't link or rename them.

## 1. Obtain needed sources in fresh local workspace

Run in PowerShell from project root, with paths to tools already verified above. Use no spaces in compiler and build workspace paths (project path may have spaces). Do not use a previous build directory or the installed game directory.

```powershell
$project=(Get-Location).Path
$work='C:\build\sly-coop-05469-local'
$llvm='C:\tools\llvm-mingw-20260616-ucrt-x86_64'
$cm='C:\tools\cmake-4.5.2-windows-x86_64\bin\cmake.exe'
$qa='C:\tools\w64devkit\bin'
$bin=Join-Path $env:LOCALAPPDATA 'Programs\SafeHouse\bin'
if((Get-Item -LiteralPath (Join-Path $bin 'Sly2-Release.exe')).VersionInfo.ProductVersion -ne '0.5.469'){throw 'Wrong installed release'}
if(Test-Path -LiteralPath $work){throw 'Use a fresh build directory'}
New-Item -ItemType Directory -Path $work | Out-Null
$s=Join-Path $work 'source'
git -c core.autocrlf=false clone --depth 1 --filter=blob:none --no-checkout --branch v0.5.469 https://github.com/FridiNaTor1/SafeHouse.git $s
if($LASTEXITCODE -ne 0){throw 'Source clone failed'}
$oid=git -C $s rev-parse HEAD
if($oid -ne '41f2b459de3a3154715b363acc5fa35119e57ddb'){throw 'Wrong commit'}
@(
 '/CMakeLists.txt','/Sly2-Release/','/Libraries/ffmpeg/ffmpeg-master-latest-win64-lgpl-shared/include/',
 '/Libraries/fidelityfx-fsr1/','/Libraries/glad/','/Libraries/include/','/Libraries/miniz/','/Libraries/lz4/',
 '/Libraries/libchdr/','/cmake/chd.cmake','/cmake/embed-shaders.cmake','/cmake/embed-image.cmake',
 '/cmake/sly2-version.cmake','/platform/*.h','/platform/win32/','/platform/render/','/platform/disc_image.cpp',
 '/assets/prompts/','/Libraries/gamecontrollerdb/','/editor/game/','/editor/core/*.h',
 '/platform/switch/xf_links.h','/platform/switch/root_groups.h','/platform/switch/runtime.h'
) | git -C $s sparse-checkout set --no-cone --stdin
if($LASTEXITCODE -ne 0){throw 'Sparse source setup failed'}
git -C $s checkout --detach $oid
if($LASTEXITCODE -ne 0){throw 'Checkout failed'}
node (Join-Path $project 'tools\apply_safehouse_bridge_v05469.mjs') --apply $s
if($LASTEXITCODE -ne 0){throw 'Pinned adapter rejected checkout'}
# Intentionally invalid optional logo override, not the copyrighted art.
$logoDir=Join-Path $s 'launcher\assets\games'
New-Item -ItemType Directory -Path $logoDir -Force | Out-Null
[IO.File]::WriteAllBytes((Join-Path $logoDir 'sly2-logo.png'),[byte[]]@(0))
```

## 2. Match released native dependency ABI

```powershell
$ff=Join-Path $work 'ffmpeg-7.1.1'
git -c core.autocrlf=false clone --depth 1 --filter=blob:none --no-checkout --branch n7.1.1 https://github.com/FFmpeg/FFmpeg.git $ff
if($LASTEXITCODE -ne 0){throw 'FFmpeg header checkout failed'}
$oid=git -C $ff rev-parse HEAD
if($oid -ne 'db69d06eeeab4f46da15030a80d539efb4503ca8'){throw 'Wrong FFmpeg commit'}
@('/libavcodec/*.h','/libavutil/*.h','/libswscale/*.h') | git -C $ff sparse-checkout set --no-cone --stdin
if($LASTEXITCODE -ne 0){throw 'FFmpeg sparse headers failed'}
git -C $ff checkout --detach $oid
if($LASTEXITCODE -ne 0){throw 'FFmpeg checkout failed'}
@('#ifndef AVUTIL_AVCONFIG_H','#define AVUTIL_AVCONFIG_H','#define AV_HAVE_BIGENDIAN 0',
  '#define AV_HAVE_FAST_UNALIGNED 1','#endif') | Set-Content -LiteralPath (Join-Path $ff 'libavutil\avconfig.h') -Encoding ascii

$dep=Join-Path $work 'deps'
New-Item -ItemType Directory -Path $dep | Out-Null
$deps=@(
 @('glfw-3.4','https://codeload.github.com/glfw/glfw/tar.gz/refs/tags/3.4','c038d34200234d071fae9345bc455e4a8f2f544ab60150765d7704e08f3dac01'),
 @('FAudio-25.02','https://codeload.github.com/FNA-XNA/FAudio/tar.gz/refs/tags/25.02','eab667d231e5036b0e5c3c6f89fb4ea792284493d46161bc056a88a6dadc2683')
)
foreach($d in $deps){
 $archive=Join-Path $dep ($d[0]+'.tar.gz')
 curl.exe --fail --location --silent --show-error --output $archive $d[1]
 if($LASTEXITCODE -ne 0 -or (Get-FileHash -LiteralPath $archive).Hash.ToLowerInvariant() -ne $d[2]){throw 'Dependency integrity failure'}
 tar.exe -xf $archive -C $dep
 if($LASTEXITCODE -ne 0){throw 'Dependency extraction failed'}
}

# Generate only local import libraries from matching DLL export names.
$imports=Join-Path $work 'imports'
New-Item -ItemType Directory -Path $imports | Out-Null
Push-Location $imports
try {
 foreach($p in @(@('SDL2','SDL2'),@('avcodec','avcodec-61'),@('avutil','avutil-59'),@('swscale','swscale-8'))){
  & (Join-Path $qa 'gendef.exe') (Join-Path $bin ($p[1]+'.dll'))
  if($LASTEXITCODE -ne 0){throw 'Import export-name generation failed'}
  & (Join-Path $qa 'dlltool.exe') -m i386:x86-64 -d ($p[1]+'.def') -D ($p[1]+'.dll') -l ('lib'+$p[0]+'.dll.a')
  if($LASTEXITCODE -ne 0){throw 'Import library generation failed'}
 }
} finally {Pop-Location}
```

## 3. Use original local CMake driver

Copy the supplied original driver, not upstream binaries/assets. Forward-slash compiler paths avoid escape failures in CMake-generated RC metadata on Windows.

```powershell
Copy-Item -LiteralPath (Join-Path $project 'tools\build-v05469\driver') -Destination $work -Recurse
$oldPath=$env:PATH
$env:PATH="$llvm\bin;$env:PATH"
$b=Join-Path $work 'b'
try {
 & $cm -S (Join-Path $work 'driver') -B $b -G Ninja `
   '-DCMAKE_BUILD_TYPE=Release' '-DCMAKE_CXX_FLAGS_RELEASE=-O1 -DNDEBUG' '-DCMAKE_C_FLAGS_RELEASE=-O2 -DNDEBUG' `
   "-DCMAKE_C_COMPILER=$($llvm.Replace('\','/'))/bin/x86_64-w64-mingw32-clang.exe" `
   "-DCMAKE_CXX_COMPILER=$($llvm.Replace('\','/'))/bin/x86_64-w64-mingw32-clang++.exe" `
   "-DCMAKE_RC_COMPILER=$($llvm.Replace('\','/'))/bin/x86_64-w64-mingw32-windres.exe" `
   "-DCMAKE_MAKE_PROGRAM=$($qa.Replace('\','/'))/ninja.exe" "-DSAFEHOUSE_BIN=$($bin.Replace('\','/'))"
 if($LASTEXITCODE -ne 0){throw 'Configure failed'}
 & $cm --build $b --target Sly2-Release --parallel 8 | Tee-Object -FilePath (Join-Path $work 'build.log')
 if($LASTEXITCODE -ne 0){throw 'Native build failed'}
} finally {$env:PATH=$oldPath}
$candidate=Join-Path $b 'runtime\Sly2-Release.exe'
Get-Item -LiteralPath $candidate
Get-FileHash -LiteralPath $candidate -Algorithm SHA256
& (Join-Path $llvm 'bin\llvm-readobj.exe') --coff-imports $candidate
```

The baseline linked successfully, COFF x86-64 ProductVersion 0.5.469, 14,561,792 bytes, SHA256 `C60130975A889F75675961F3481B5FD34E54B543638465B11C3FB3960A73B06F`. Every imported symbol from FFmpeg, SDL2, libc++ and winpthread matched exports of the installed DLLs; other imports were Windows system DLLs. A different path or code revision can change its hash; this is a build record, not a universal hash. Use `llvm-readobj --coff-exports` on matching installed DLLs for symbol comparison.

The verified baseline lives in `dist/safehouse-v05469/Sly2-Release.exe` (ignored by Git). Do not overwrite it with an untested branch. Runtime DLLs can be resolved from installed bin through a process-local PATH; converted game data stays in the user's own SafeHouse installation, and test profiles remain separate.

## 4. Immutable incremental linking

`tools/build-v05469/link-candidate.mjs` reads the existing Ninja edge, preserves link order, validates the linker rule and compiler and replaces named root `.cpp` objects and/or appends extra objects. It refuses to modify the baseline workspace or overwrite a candidate. Consult `ninja -C <baseline-build> -t commands Sly2-Release`; use the relevant original Clang compile command. Replace the exact `-MD -MT ... -MF ... -o ... -c ...` tail with distinct `-o <candidate-object> -c <staged-source>`. For copied source files add `-iquote <candidate-source>` and `-iquote <baseline-source>/Sly2-Release`, preserve all other flags. Then:

```powershell
node .\tools\build-v05469\link-candidate.mjs --build C:\build\sly-coop-05469-local\b --output C:\build\candidate\Sly2-Release.exe --replace game.cpp=C:\build\candidate\objects\game.cpp.obj --replace render.cpp=C:\build\candidate\objects\render.cpp.obj --dry-run
# Repeat without --dry-run to link; --extra C:\build\candidate\objects\new-module.obj adds a unit.
```

The two-unit visual actor candidate was actually compiled and linked using this helper (249 objects/resources, 2 replacements, 14,585,856 bytes) without touching baseline exe. Link success does not establish remote actor behavior.

## 5. Bounded smoke verification

Only run after closing all Sly2 game instances, with explicit coordination before launching graphics tests. From project root:

```powershell
.\tools\build-v05469\smoke-pair.ps1 -Mode Both -DryRun # purely read-only checks
.\tools\build-v05469\smoke-pair.ps1 -Mode Headless  # 2 real games, 10,000 frames each
.\tools\build-v05469\smoke-pair.ps1 -Mode OpenGL    # 2 real game windows, 480 frames each
# -Candidate points to a different verified local build; -InstallRoot / -DataDir override defaults.
```

The script chooses a fresh loopback port and room, independent newly created profiles beneath `local/`, verifies exits, exact frame counts, world 2, expected host/guest endpoint and both Ready logs, and requires real OpenGL initialization for the graphical run. Stdout, stderr and `result.json` are separate for each run. Failure/timeouts are nonzero and preserve logs; cleanup is scoped to the two processes created by the script. It does not record game media or use normal profiles. A pass establishes bounded connection/startup/render viability only, not replication fidelity, progression or campaign completion.

Actual earlier baseline tests: headless pair both 10,000 frames and Ready; graphical pair both 480 frames, real OpenGL, both Ready and exit 0. Installed disc reported Europe v2.01 (SCES-52529). The original presence candidate remained independent of the installed executable. This new harness passed a read-only Both dry-run against that candidate and the actual installed ABI; it was deliberately not relaunched during ongoing gameplay/other agents' tests. Report baseline and candidate tests separately.

Do not expose unauthenticated room transport on the public Internet. Do not publish the upstream modified executable or bundled third-party/game content.

### Compiling private replacement units automatically

`tools/build-v05469/compile-stage.mjs` verifies the exact generated CMake/Ninja compile edge and native compiler/compatibility flags, writes response/log/object files to a **new** candidate directory, and never modifies baseline files. Example:

```powershell
node .\tools\build-v05469\compile-stage.mjs --build C:\build\sly-coop-05469-local\b --stage C:\build\candidate\Sly2-Release --out C:\build\candidate\objects --unit game.cpp --unit render.cpp --dry-run
# Repeat without --dry-run to compile; then use link-candidate.mjs.
```

A real isolated recompile of the R6 native game unit produced a byte-identical object to the prior verified manual compile (526,229 B, SHA256 `7002A0FE3A306016F8D189B383C5E8AFD474D0716DB8DD19E634BFE419D8C740`). The base executable and previous objects were not changed.