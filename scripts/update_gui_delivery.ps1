$ErrorActionPreference='Stop'
$root=Split-Path -Parent $PSScriptRoot
$exe=Join-Path $root 'build/NUC980AppUpdater.exe'
$version=[IO.File]::ReadAllText((Join-Path $root 'VERSION')).Trim()
$file=Get-Item -LiteralPath $exe
if($file.VersionInfo.FileVersion -cne $version) { throw 'Formal GUI file version differs from VERSION.' }
$record=[ordered]@{path='build/NUC980AppUpdater.exe';version=$version;bytes=$file.Length;
    sha256=(Get-FileHash -LiteralPath $exe -Algorithm SHA256).Hash.ToLowerInvariant();platform='Windows x64'}
[IO.File]::WriteAllText((Join-Path $PSScriptRoot 'gui_delivery.json'),($record|ConvertTo-Json)+"`n",(New-Object Text.UTF8Encoding($false)))
Write-Output ('GUI delivery manifest: '+$version+' '+$record.sha256)
