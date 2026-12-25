# Installs bloodyframes on Windows 10 and 11, or brings it up to date. In PowerShell:
#
#   irm https://raw.githubusercontent.com/tuancookiez-hub/bloodyframes/main/tools/install.ps1 | iex
#
# It looks for what bloodyframes needs, shows what is missing, and asks once before it changes anything.
param(
    [string]$To = "$HOME\bloodyframes",
    [string]$From = 'https://github.com/tuancookiez-hub/bloodyframes.git',
    # Does not ask.
    [switch]$Yes,
    # Leaves the search path alone. bf.exe is then started by its whole name.
    [switch]$NoPath
)
$ErrorActionPreference = 'Stop'
# The versions that bloodyframes is made and tested with.
$bloodVersion = '0.0.23'
$clangVersion = '21.1.8'
$bloodSetup = "https://raw.githubusercontent.com/anomalyco/blood/v$bloodVersion/tools/install/install.ps1"

function Find-Program([string]$name, [string[]]$places) {
    $found = Get-Command $name -CommandType Application -ErrorAction SilentlyContinue | Select-Object -First 1
    if ($found) { return $found.Source }
    $places | Where-Object { $_ -and (Test-Path $_) } | Select-Object -First 1
}
function Get-Blood {
    foreach ($at in @("$env:LOCALAPPDATA\Programs\Blood\bin\blood.exe", (Find-Program 'blood.exe'))) {
        if ($at -and (Test-Path $at) -and "$(& $at --version)" -match "^blood $([regex]::Escape($bloodVersion)) ") { return $at }
    }
}
function Test-CppTools {
    $look = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
    if (!(Test-Path $look)) { return $false }
    $tools = & $look -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
    $tools -and (Test-Path "${env:ProgramFiles(x86)}\Windows Kits\10\Lib\*\um\x64\kernel32.lib")
}
# Programs that were just installed are not on the search path of this window yet.
function Update-Path {
    $new = foreach ($whose in 'Machine', 'User') { [Environment]::GetEnvironmentVariable('Path', $whose) }
    $env:Path = (@($env:Path) + $new | Where-Object { $_ }) -join ';'
}
function Invoke-Step([string]$name, [scriptblock]$step) {
    Write-Host "`n$name" -ForegroundColor Red
    $global:LASTEXITCODE = 0
    & $step
    if ($LASTEXITCODE) { throw "$name did not work (code $LASTEXITCODE). What is above says why. Start this again when it is solved." }
}
function Install-Package([string]$id, [string[]]$more) {
    winget install --id $id --exact --source winget --accept-package-agreements --accept-source-agreements @more
    # It is there already.
    if ($LASTEXITCODE -eq -1978335189) { $global:LASTEXITCODE = 0 }
    Update-Path
}
# A server that is busy for a moment is asked again.
function Get-File([string]$from, [string]$to) {
    for ($try = 1; ; $try++) {
        try { return Invoke-WebRequest $from -OutFile $to -UseBasicParsing } catch {
            if ($try -eq 5) { throw "$from cannot be fetched: $($_.Exception.Message)" }
            Start-Sleep ($try * 5)
        }
    }
}
# Adds a folder to the user's search path and keeps the rest of it as it was written.
function Add-ToPath([string]$folder) {
    $key = [Microsoft.Win32.Registry]::CurrentUser.OpenSubKey('Environment', $true)
    $old = [string]$key.GetValue('Path', '', 'DoNotExpandEnvironmentNames')
    if (($old -split ';') -notcontains $folder) {
        $key.SetValue('Path', "$($old.TrimEnd(';'));$folder".TrimStart(';'), 'ExpandString')
        # Windows tells this to other programs only when a variable is set in the usual way.
        [Environment]::SetEnvironmentVariable('BLOODYFRAMES_INSTALLED', $null, 'User')
    }
    $key.Close()
}

function Install-Bloodyframes {
    if ($env:PROCESSOR_ARCHITECTURE -ne 'AMD64') { throw 'bloodyframes needs 64-bit Windows on an Intel or AMD processor so far.' }
    $steps = [ordered]@{}
    if (!(Find-Program 'git.exe')) { $steps['Git, to fetch bloodyframes'] = { Install-Package 'Git.Git' } }
    if (!(Test-CppTools)) {
        $steps["Microsoft's C++ Build Tools with a Windows SDK, several GB, asks for administrator rights"] = {
            Install-Package 'Microsoft.VisualStudio.2022.BuildTools' '--override', '--wait --passive --add Microsoft.VisualStudio.Workload.VCTools --includeRecommended'
        }
    }
    if (!(Find-Program 'lld-link.exe' "$env:ProgramFiles\LLVM\bin\lld-link.exe")) { $steps["Clang $clangVersion"] = { Install-Package 'LLVM.LLVM' '--version', $clangVersion } }
    if (!(Find-Program 'ffmpeg.exe')) { $steps['FFmpeg, for sound and other kinds of films'] = { Install-Package 'Gyan.FFmpeg' } }
    if (!(Get-Blood)) {
        $steps["Blood $bloodVersion, in place of another version if there is one"] = {
            $file = Join-Path ([IO.Path]::GetTempPath()) "blood-setup-$([guid]::NewGuid()).ps1"
            Get-File $bloodSetup $file
            powershell -NoProfile -ExecutionPolicy Bypass -File $file -Version $bloodVersion
            Remove-Item $file
            Update-Path
        }
    }

    Write-Host "`nbloodyframes goes to $To$(if (!$NoPath) { ', and that folder on your search path' })."
    if ($steps.Count) {
        Write-Host 'These are missing and would be installed first:'
        $steps.Keys | ForEach-Object { Write-Host "  - $_" }
        if (!(Find-Program 'winget.exe')) { throw 'winget is missing, so they have to be installed by hand. The README tells how.' }
    }
    if (!$Yes -and (Read-Host 'Go on? [y/N]') -notmatch '^\s*y') { return Write-Host 'Nothing was changed.' }

    foreach ($name in $steps.Keys) { Invoke-Step $name $steps[$name] }
    $blood = Get-Blood
    if (!$blood) { throw "Blood $bloodVersion is not where it should be. Open a new window and start this again." }
    # Films are compiled by the `blood` that is found first.
    $env:Path = "$(Split-Path $blood);$env:Path"
    if (Test-Path "$To\.git") { Invoke-Step 'Getting the newest version' { git -C $To pull --ff-only } } else { Invoke-Step 'Getting bloodyframes' { git clone --depth 1 $From $To } }
    Push-Location $To
    try {
        Invoke-Step 'Getting the packages it uses' { & $blood pkg fetch }
        Invoke-Step 'Building it, which takes a minute or two' { & $blood build -o bf.exe }
        # The first picture also proves that films can be compiled.
        Invoke-Step 'Making a first picture' { & "$To\bf.exe" still examples/hello 1s "$To\out\hello.png" }
    } finally { Pop-Location }
    if (!$NoPath) { Add-ToPath $To }

    $bf = if ($NoPath) { "$To\bf.exe" } else { 'bf' }
    Write-Host "`nbloodyframes is ready. In a new window:" -ForegroundColor Red
    Write-Host "  $bf new my-film`n  $bf preview my-film`n  $bf render my-film film.mp4"
}
try { Install-Bloodyframes } catch {
    Write-Host "`n$($_.Exception.Message)" -ForegroundColor Yellow
    # Pasted into a window, it must not close it.
    if ($PSCommandPath) { exit 1 }
}
