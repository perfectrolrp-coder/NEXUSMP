[CmdletBinding()]
param(
    [string]$BuildDir = 'out-windows',
    [string]$VisualStudioPath,
    [string]$LuaDll,
    [string]$SQLiteDll
)
$ErrorActionPreference = 'Stop'
Set-Location (Split-Path $PSScriptRoot)
function Invoke-Checked([string]$Exe, [string[]]$Arguments) {
    & $Exe @Arguments
    if ($LASTEXITCODE -ne 0) { throw "$Exe failed with exit code $LASTEXITCODE" }
}
$vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
if (-not $VisualStudioPath) {
    if (-not (Test-Path $vswhere)) { throw 'Visual Studio Installer / vswhere.exe not found.' }
    $VisualStudioPath = & $vswhere -latest -products '*' -version '[17.0,18.0)' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath | Select-Object -First 1
    if (-not $VisualStudioPath) { throw 'Install Visual Studio 2022 Desktop development with C++ (MSVC v143 and Windows SDK).' }
}
if (-not (Test-Path $VisualStudioPath)) { throw 'Visual Studio installation path does not exist.' }
Get-Command cmake, ctest, python -ErrorAction Stop | Out-Null
if ($LuaDll) { $LuaDll = (Resolve-Path $LuaDll).Path }
if ($SQLiteDll) { $SQLiteDll = (Resolve-Path $SQLiteDll).Path }
$pawnOnly = 'ON'
if ($LuaDll) { $pawnOnly = 'OFF' }
Invoke-Checked 'cmake' @('-S','.','-B',$BuildDir,'-G','Visual Studio 17 2022','-A','x64',"-DCMAKE_GENERATOR_INSTANCE=$VisualStudioPath","-DNEXUS_PAWN_ONLY_TESTS=$pawnOnly",'-DNEXUS_STATIC_MSVC_RUNTIME=ON')
Invoke-Checked 'cmake' @('--build',$BuildDir,'--config','Release')
$bin = (Resolve-Path (Join-Path $BuildDir 'Release')).Path
$testNames = 'windows_package_unit|render3d_unit|nlmp_integration|physics_integration|legacy_chat_integration|entity_unit|scene_cache_unit|spatial_index_unit|snapshot_integration|spatial_integration|browser_integration|legacy_handshake_integration|legacy_auth_integration|legacy_join_integration|legacy_init_integration|legacy_spawn_integration|^integration$|pawn_integration|bridge_integration|bridge_ui_integration|amx_shift_integration|^entity_integration$|compat_integration|nexus_integration|reliable_integration|scene_integration|mobility_integration'
$prevLua = $env:ENGINE_TEST_LUA_LIBRARY
try {
    if ($LuaDll) {
        $env:ENGINE_TEST_LUA_LIBRARY = $LuaDll
        $testNames += '|lua_integration'
    } else { Remove-Item Env:ENGINE_TEST_LUA_LIBRARY -ErrorAction SilentlyContinue }
    if ($SQLiteDll) {
        Copy-Item -LiteralPath $SQLiteDll -Destination (Join-Path $bin 'sqlite3.dll') -Force
        $testNames += '|gameplay_integration'
    }
    Invoke-Checked 'ctest' @('--test-dir',$BuildDir,'-C','Release','--no-tests=error','-R',$testNames,'--output-on-failure')
    $package = @('tools/package_windows.py','--build',$BuildDir,'--bin',$bin,'--output','release/NEXUS-MP-windows-x64.zip')
    if ($LuaDll) { $package += @('--lua',$LuaDll) }
    if ($SQLiteDll) { $package += @('--sqlite',$SQLiteDll) }
    Invoke-Checked 'python' $package
} finally {
    if ($null -eq $prevLua) { Remove-Item Env:ENGINE_TEST_LUA_LIBRARY -ErrorAction SilentlyContinue }
    else { $env:ENGINE_TEST_LUA_LIBRARY = $prevLua }
}
$dest = 'release/windows-x64'
New-Item -ItemType Directory -Force $dest | Out-Null
Copy-Item (Join-Path $bin 'Nexus.exe'), (Join-Path $bin 'pawncc.exe'), (Join-Path $bin 'sample-plugin.dll') $dest -Force
if ($LuaDll) { Copy-Item -LiteralPath $LuaDll -Destination (Join-Path $dest 'lua54.dll') -Force }
if ($SQLiteDll) { Copy-Item -LiteralPath $SQLiteDll -Destination (Join-Path $dest 'sqlite3.dll') -Force }
Write-Host "Build and smoke tests complete: release/NEXUS-MP-windows-x64.zip"
