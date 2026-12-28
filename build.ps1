param(
    [ValidateSet('Release', 'Debug')][string]$Configuration = 'Release',
    [string]$MSBuildPath = '',
    [string]$Version = ''
)
$ErrorActionPreference = 'Stop'
if (-not $Version) {
    $versionFile = Join-Path $PSScriptRoot 'VERSION'
    if (Test-Path -LiteralPath $versionFile) {
        $Version = (Get-Content -Raw -LiteralPath $versionFile).Trim()
    }
}
if ($Version -notmatch '^\d+\.\d+\.\d+$') {
    throw 'Version must have three numeric components (plugin version, e.g. 0.1.0).'
}

if (-not $MSBuildPath) {
    $vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
    if (Test-Path -LiteralPath $vswhere) {
        $install = & $vswhere -latest -products * -requires Microsoft.Component.MSBuild -property installationPath
        if ($install) {
            $candidate = Join-Path $install 'MSBuild\Current\Bin\MSBuild.exe'
            if (Test-Path -LiteralPath $candidate) { $MSBuildPath = $candidate }
        }
    }
}
if (-not $MSBuildPath) {
    $cmd = Get-Command MSBuild.exe -ErrorAction SilentlyContinue
    if ($cmd) { $MSBuildPath = $cmd.Source }
}
if (-not $MSBuildPath) {
    throw 'MSBuild not found. Install Visual Studio C++ Build Tools or pass -MSBuildPath.'
}

& $MSBuildPath (Join-Path $PSScriptRoot 'CitlaliIsland.sln') /m /nologo /v:minimal `
    "/p:Configuration=$Configuration" /p:Platform=x64 "/p:IslandVersion=$Version"
if ($LASTEXITCODE -ne 0) { throw "CitlaliIsland build failed ($LASTEXITCODE)." }

$built = Join-Path $PSScriptRoot "bin\x64\$Configuration\CitlaliIsland.dll"
if (-not (Test-Path -LiteralPath $built)) { throw "Built DLL not found: $built" }

$dist = Join-Path $PSScriptRoot 'dist'
New-Item -ItemType Directory -Force -Path $dist | Out-Null
$versioned = Join-Path $dist "CitlaliIsland_$Version.dll"
Copy-Item -LiteralPath $built -Destination $versioned -Force
Write-Host "Built: $built"
Write-Host "Dist:  $versioned"
