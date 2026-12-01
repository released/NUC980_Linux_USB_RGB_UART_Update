param([Parameter(Mandatory=$true)][string]$Work)
$ErrorActionPreference='Stop'
$project=Split-Path -Parent $PSScriptRoot
$fixture=Join-Path $Work 'import-project'
New-Item -ItemType Directory -Path (Join-Path $fixture 'scripts') | Out-Null
Copy-Item -LiteralPath (Join-Path $project 'scripts\import_release.ps1') -Destination (Join-Path $fixture 'scripts\import_release.ps1')
$source=Join-Path $Work 'nuwriter-20261201-000001'
New-Item -ItemType Directory -Path $source | Out-Null
$names=@('u-boot.bin','env.txt','uImage','nuc980-chili.dtb','rootfs.jffs2','m032_rgb_usb','nu_uart_updated','release.json','NuWriter-plan.md')
$lines=@()
foreach($name in $names) {
    $file=Join-Path $source $name
    [IO.File]::WriteAllText($file,('Synthetic import fixture: '+$name),[Text.Encoding]::ASCII)
    $lines+=((Get-FileHash -LiteralPath $file).Hash.ToLowerInvariant()+'  '+$name)
}
[IO.File]::WriteAllLines((Join-Path $source 'SHA256SUMS'),$lines,[Text.Encoding]::ASCII)
& (Join-Path $fixture 'scripts\import_release.ps1') -SourceDirectory $source
$destination=Join-Path $fixture 'build\releases\nuwriter-20261201-000001'
foreach($name in $names) {
    if((Get-FileHash -LiteralPath (Join-Path $source $name)).Hash -cne (Get-FileHash -LiteralPath (Join-Path $destination $name)).Hash) { throw 'Valid import bytes differ.' }
}
$rejected=$false
try { & (Join-Path $fixture 'scripts\import_release.ps1') -SourceDirectory $source } catch { $rejected=$_.Exception.Message -like '*already exists*' }
if(!$rejected){throw 'Existing release was not protected.'}
$bad=Join-Path $Work 'nuwriter-20261201-000002'
New-Item -ItemType Directory -Path $bad | Out-Null
foreach($name in $names+@('SHA256SUMS')) { Copy-Item -LiteralPath (Join-Path $source $name) -Destination (Join-Path $bad $name) }
[IO.File]::WriteAllText((Join-Path $bad 'uImage'),'Corrupted synthetic input',[Text.Encoding]::ASCII)
$rejected=$false
try { & (Join-Path $fixture 'scripts\import_release.ps1') -SourceDirectory $bad } catch { $rejected=$_.Exception.Message -like '*checksum/type mismatch*' }
if(!$rejected -or (Test-Path -LiteralPath (Join-Path $fixture 'build\releases\nuwriter-20261201-000002'))) { throw 'Corrupt import did not fail before publication.' }
Write-Output 'PASS valid dedicated import, unchanged source, duplicate destination protection and checksum rejection before publish.'
