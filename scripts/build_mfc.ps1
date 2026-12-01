param([ValidateSet('Release','Debug','Both')][string]$Configuration='Release')
$ErrorActionPreference='Stop'
$project=[IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..'))
. (Join-Path $PSScriptRoot 'close_exact_tool_for_build.ps1')
$vswhere=Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
$vs=& $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if(!$vs) { throw 'Visual Studio C++/MFC toolchain not found.' }
$msbuild=Join-Path $vs 'MSBuild\Current\Bin\MSBuild.exe'
$configurations=if($Configuration -eq 'Both') { @('Release','Debug') } else { @($Configuration) }
foreach($mode in $configurations) {
    $exe=if($mode -eq 'Release') { Join-Path $project 'build\NUC980AppUpdater.exe' } else { Join-Path $project 'build\debug\NUC980AppUpdater.exe' }
    Close-ExactToolForBuild -ExecutablePath $exe
}
$versionPath=Join-Path $project 'VERSION'
$parts=([IO.File]::ReadAllText($versionPath).Trim().Split('.') | ForEach-Object { [int]$_ })
if($parts.Count -ne 4) { throw 'Invalid build version.' }
$parts[3]++
if($parts[3] -gt 999) { $parts[3]=1; $parts[2]++ }
if($parts[2] -gt 9) { $parts[2]=0; $parts[1]++ }
if($parts[1] -gt 9) { $parts[1]=0; $parts[0]++ }
if($parts[0] -gt 9) { throw 'Build version overflow.' }
$version='{0}.{1}.{2}.{3:D3}' -f $parts[0],$parts[1],$parts[2],$parts[3]
[IO.File]::WriteAllText($versionPath,$version+"`n",[Text.Encoding]::ASCII)
& (Join-Path $PSScriptRoot 'prepare_tool_build_identity.ps1') -VersionFile $versionPath -OutputHeader (Join-Path $project 'build\generated\tool_build_identity.h')
foreach($mode in $configurations) {
    & $msbuild (Join-Path $project 'NUC980AppUpdater.vcxproj') '/m' '/nologo' '/v:minimal' ('/p:Configuration='+$mode) '/p:Platform=x64'
    if($LASTEXITCODE -ne 0) { throw ('MFC build failed: '+$LASTEXITCODE) }
    $exe=if($mode -eq 'Release') { Join-Path $project 'build\NUC980AppUpdater.exe' } else { Join-Path $project 'build\debug\NUC980AppUpdater.exe' }
    if(!(Test-Path -LiteralPath $exe)) { throw 'Formal output missing.' }
    Write-Host ('Built '+$exe+' '+$version)
}
if($configurations -contains 'Release') {
    & (Join-Path $PSScriptRoot 'update_gui_delivery.ps1')
}
