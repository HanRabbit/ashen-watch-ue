#requires -Version 5.1
[CmdletBinding()]
param([string]$EngineRoot = $env:UE_ROOT, [string]$Iscc = $env:INNO_ISCC)
Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
if ([Environment]::OSVersion.Platform -ne [PlatformID]::Win32NT -or ![Environment]::Is64BitOperatingSystem) {
    throw 'A Windows x64 UE 5.8 build host is required.'
}
function Require-File([string]$Path) {
    if (!(Test-Path -LiteralPath $Path -PathType Leaf) -or (Get-Item -LiteralPath $Path).Length -eq 0) {
        throw "Missing or empty file: $Path"
    }
}
function Assert-X64([string]$Path) {
    Require-File $Path
    $reader = [IO.BinaryReader]::new([IO.File]::OpenRead($Path))
    try {
        if ($reader.ReadUInt16() -ne 0x5A4D) { throw "Not a Windows executable: $Path" }
        $reader.BaseStream.Position = 0x3C
        $reader.BaseStream.Position = $reader.ReadUInt32()
        if ($reader.ReadUInt32() -ne 0x4550 -or $reader.ReadUInt16() -ne 0x8664) { throw "Not a Win64 x86-64 PE: $Path" }
    } finally { $reader.Dispose() }
}
$root = (Resolve-Path "$PSScriptRoot/../..").Path
if (!$EngineRoot) { $EngineRoot = Join-Path $env:ProgramFiles 'Epic Games\UE_5.8' }
$engine = Join-Path $EngineRoot 'Engine'
$uat = Join-Path $engine 'Build\BatchFiles\RunUAT.bat'
$build = Join-Path $engine 'Build\BatchFiles\Build.bat'
$project = Join-Path $root 'AshenWatch.uproject'
foreach ($file in @($uat, $build, $project, "$engine\Binaries\Win64\UnrealEditor-Cmd.exe")) { Require-File $file }
$version = Get-Content -Raw -LiteralPath "$engine\Build\Build.version" | ConvertFrom-Json
$association = (Get-Content -Raw -LiteralPath $project | ConvertFrom-Json).EngineAssociation
if ("$($version.MajorVersion).$($version.MinorVersion)" -ne $association) { throw "Project requires UE $association; wrong UE_ROOT: $EngineRoot" }
if (!$Iscc) {
    $compiler = Get-Command ISCC.exe -ErrorAction SilentlyContinue
    if ($compiler) {
        $Iscc = $compiler.Source
    } elseif (Test-Path -LiteralPath "${env:ProgramFiles(x86)}\Inno Setup 6\ISCC.exe") {
        $Iscc = "${env:ProgramFiles(x86)}\Inno Setup 6\ISCC.exe"
    } else {
        $Iscc = "$env:LOCALAPPDATA\Programs\Inno Setup 6\ISCC.exe"
    }
}
Require-File $Iscc
$revision = git -C $root rev-parse --short=12 HEAD
if ($LASTEXITCODE -ne 0) { throw 'Cannot identify the project revision.' }
$changes = git -C $root status --porcelain --untracked-files=normal
if ($LASTEXITCODE -ne 0 -or $changes) { throw 'Use a clean checkout so the installer matches its revision.' }
$lfs = @(git -C $root lfs ls-files)
if ($LASTEXITCODE -ne 0 -or !$lfs.Count -or ($lfs -match '^[a-f0-9]+ - ')) { throw 'Game assets are missing. Run git lfs pull in this checkout.' }
$out = Join-Path $root ('Saved\Deliveries\Windows\' + $revision + '-' + [Guid]::NewGuid().ToString('N').Substring(0,8))
$archive = Join-Path $out 'Archive'
$installer = Join-Path $out 'Installer'
New-Item -ItemType Directory -Path $installer -Force | Out-Null
Write-Host "Build directory: $out"
& $uat Turnkey -command=VerifySdk -platform=Win64 "-project=$project" -unattended -utf8output
if ($LASTEXITCODE -ne 0) { throw "Win64 SDK check failed ($LASTEXITCODE)." }
# A clean clone has no editor DLLs; the cooker must load the project's editor target.
& $build AshenWatchEditor Win64 Development "-Project=$project" -WaitMutex -NoHotReloadFromIDE
if ($LASTEXITCODE -ne 0) { throw "Editor target failed ($LASTEXITCODE)." }
$cookLog = Join-Path $out 'BuildCookRun.log'
& $uat BuildCookRun "-project=$project" -noP4 -unattended -utf8output -targetplatform=Win64 -clientconfig=Shipping -build -nocompileeditor -cook -map=/Game/Maps/ThreePlayable -stage -pak -iostore -compressed -nodebuginfo -package -prereqs -archive "-stagingdirectory=$out\Stage" "-archivedirectory=$archive" | Tee-Object -FilePath $cookLog
if ($LASTEXITCODE -ne 0) { throw "BuildCookRun failed ($LASTEXITCODE): $cookLog" }
if (Select-String -Quiet -Path $cookLog -Pattern 'Failed to compile Material.*(/Game/|ThreePlayable)|Default Material will be used in game') { throw "Cooked material failure: $cookLog" }
$game = if (Test-Path -LiteralPath (Join-Path $archive 'Windows\AshenWatch.exe')) { Join-Path $archive 'Windows' } else { $archive }
Assert-X64 "$game\AshenWatch.exe"
Assert-X64 "$game\AshenWatch\Binaries\Win64\AshenWatch-Win64-Shipping.exe"
$paks = "$game\AshenWatch\Content\Paks"
foreach ($ext in @('pak','ucas','utoc')) {
    if (!(Get-ChildItem -LiteralPath $paks -File -Filter "*.$ext" | Where-Object Length -gt 0)) { throw "Missing cooked .$ext content in $paks" }
}
# 5.8 stages the VC redistributables; do not look for the older UE4Prereq installer.
Require-File "$game\Engine\Extras\Redist\en-us\vc_redist.x64.exe"
foreach ($notice in @('Field-Recordings.txt','WatchRegister-OFL.txt','OldBronzeBell.txt')) { Require-File "$game\AshenWatch\Content\ThirdPartyNotices\$notice" }
$bytes = (Get-ChildItem -LiteralPath $game -File -Recurse | Measure-Object Length -Sum).Sum
$defines = @("/DGameDir=$game", "/DInstallerDir=$installer", "/DRevision=$revision")
if ($bytes -gt 1800000000) { $defines += '/DSplitPayload=1' }
& $Iscc @defines "$PSScriptRoot\AshenWatch.iss"
if ($LASTEXITCODE -ne 0) { throw "Inno Setup failed ($LASTEXITCODE)." }
Require-File "$installer\AshenWatch-Win64-$revision-Setup.exe"
if ($bytes -gt 1800000000 -and !(Get-ChildItem -LiteralPath $installer -File -Filter '*.bin')) { throw 'Missing installer data slices.' }
Get-ChildItem -LiteralPath $installer -File | Sort-Object Name | ForEach-Object {
    '{0}  {1}' -f (Get-FileHash -LiteralPath $_.FullName -Algorithm SHA256).Hash.ToLowerInvariant(), $_.Name
} | Set-Content -LiteralPath "$installer\SHA256SUMS.txt" -Encoding ASCII
Write-Host "Windows installer: $installer"
if ($env:GITHUB_OUTPUT) { "installer=$installer" | Out-File $env:GITHUB_OUTPUT -Append -Encoding utf8 }
