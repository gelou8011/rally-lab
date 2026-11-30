#requires -Version 5.1
[CmdletBinding()]
param(
    [ValidateSet('Build', 'Play', 'Editor', 'Package', 'Test')]
    [string] $Action = 'Play',
    [string] $EngineRoot
)

$ErrorActionPreference = 'Stop'
$projectDir = (Resolve-Path -LiteralPath (Join-Path $PSScriptRoot '..')).Path
$project = Join-Path $projectDir 'RallyLab.uproject'
$ddc = '-ddc=InstalledNoZenLocalFallback'

function Find-Engine {
    if ($EngineRoot) {
        $candidates = @($EngineRoot)
    } else {
        $version = (Get-Content -LiteralPath $project -Raw -Encoding UTF8 | ConvertFrom-Json).EngineAssociation
        $candidates = @()
        $manifest = Join-Path $env:ProgramData 'Epic/UnrealEngineLauncher/LauncherInstalled.dat'
        if (Test-Path -LiteralPath $manifest -PathType Leaf) {
            $entries = (Get-Content -LiteralPath $manifest -Raw -Encoding UTF8 | ConvertFrom-Json).InstallationList
            $candidates += @($entries | Where-Object { $_.AppName -eq "UE_$version" } |
                ForEach-Object { $_.InstallLocation })
        }
        $candidates += Join-Path $env:ProgramFiles "Epic Games/UE_$version"
    }
    foreach ($candidate in $candidates) {
        if ($candidate -and (Test-Path -LiteralPath (Join-Path $candidate 'Engine/Build/BatchFiles/Build.bat') -PathType Leaf)) {
            return (Resolve-Path -LiteralPath $candidate).Path
        }
    }
    throw 'UE 5.8 installation not found. Pass -EngineRoot with the directory containing Engine.'
}

function Initialize-TestCompiler {
    if (Get-Command cl.exe -ErrorAction SilentlyContinue) { return }
    $vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio/Installer/vswhere.exe'
    if (!(Test-Path -LiteralPath $vswhere -PathType Leaf)) {
        throw 'Install the Visual Studio C++ build tools or run Test in an x64 Native Tools prompt.'
    }
    $visualStudio = & $vswhere -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
    if (!$visualStudio) { throw 'The Visual Studio x64 C++ toolchain was not found.' }
    Import-Module (Join-Path $visualStudio 'Common7/Tools/Microsoft.VisualStudio.DevShell.dll')
    Enter-VsDevShell -VsInstallPath $visualStudio -SkipAutomaticLocation -DevCmdArguments '-arch=x64 -host_arch=x64' |
        Out-Null
}

function Test-Domain {
    Initialize-TestCompiler
    $testDir = Join-Path $projectDir 'Tests'
    $domainDir = Join-Path $projectDir 'Source/RallyLab/Domain'
    $suites = @(
        @{ Name = 'SimTests'; Sources = @((Join-Path $domainDir 'RallySim.cpp')) }
        @{ Name = 'ProgressTests'; Sources = @() }
    )
    foreach ($suite in $suites) {
        $name = $suite.Name
        $outputDir = Join-Path $projectDir "Saved/Tests/$name"
        [void] [IO.Directory]::CreateDirectory($outputDir)
        Push-Location -LiteralPath $outputDir
        try {
            $sources = @((Join-Path $testDir "$name.cpp")) + $suite.Sources
            & cl.exe /nologo /std:c++17 /EHsc /W4 /utf-8 "/Fe:$name.exe" @sources
            if ($LASTEXITCODE -ne 0) { throw "MSVC failed to build $name (exit $LASTEXITCODE)." }
            & (Join-Path $outputDir "$name.exe")
            if ($LASTEXITCODE -ne 0) { throw "$name failed (exit $LASTEXITCODE)." }
        } finally {
            Pop-Location
        }
    }
}

if ($Action -eq 'Test') {
    Test-Domain
    return
}

$engine = Find-Engine
$batchDir = Join-Path $engine 'Engine/Build/BatchFiles'
if ($Action -eq 'Package') {
    $archive = Join-Path $projectDir 'Builds'
    $uatArgs = @('BuildCookRun', "-project=$project", '-platform=Win64', '-clientconfig=Shipping',
        '-build', '-cook', '-stage', '-pak', '-iostore', '-package', '-archive', "-archivedirectory=$archive",
        '-unattended', '-nop4', '-utf8output', '-nodebuginfo', '-UbtArgs=-MaxParallelActions=3', $ddc)
    & (Join-Path $batchDir 'RunUAT.bat') @uatArgs
    if ($LASTEXITCODE -ne 0) { throw "Shipping package failed (exit $LASTEXITCODE)." }
    Write-Host "Shipping archive: $archive"
    return
}

& (Join-Path $batchDir 'Build.bat') RallyLabEditor Win64 Development "-Project=$project" -WaitMutex -NoHotReloadFromIDE -MaxParallelActions=3
if ($LASTEXITCODE -ne 0) { throw "Development Editor build failed (exit $LASTEXITCODE)." }
if ($Action -eq 'Build') { return }

$editor = Join-Path $engine 'Engine/Binaries/Win64/UnrealEditor.exe'
$launchArgs = @(('"' + $project + '"'), $ddc)
if ($Action -eq 'Play') { $launchArgs += '-game' }
Start-Process -FilePath $editor -ArgumentList $launchArgs -WorkingDirectory $projectDir
