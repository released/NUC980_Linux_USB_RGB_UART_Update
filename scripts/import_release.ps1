param([Parameter(Mandatory=$true)][string]$SourceDirectory)
$ErrorActionPreference='Stop'
$project=[IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..'))
$source=(Resolve-Path -LiteralPath $SourceDirectory).Path.TrimEnd('\')
$name=Split-Path -Leaf $source
if($name -notmatch '^nuwriter-[0-9]{8}-[0-9]{6}$') { throw 'Select one complete nuwriter-TIMESTAMP release directory.' }
$required=@('u-boot.bin','env.txt','uImage','nuc980-chili.dtb','rootfs.jffs2','m032_rgb_usb','nu_uart_updated','release.json','NuWriter-plan.md')
$sumPath=Join-Path $source 'SHA256SUMS'
$sumIdentity=(Get-FileHash -LiteralPath $sumPath -Algorithm SHA256).Hash
$hashes=@{}
foreach($line in Get-Content -LiteralPath $sumPath -Encoding ASCII) {
    if($line -notmatch '^([a-f0-9]{64})  ([A-Za-z0-9_.-]+)$') { throw 'Invalid checksum entry.' }
    $file=$Matches[2]
    if($hashes.ContainsKey($file) -or $file -notin $required) { throw 'Unexpected/duplicate release member.' }
    $hashes[$file]=$Matches[1]
}
if($hashes.Count -ne $required.Count) { throw 'Complete release checksum set required.' }
foreach($file in $required) {
    $path=Join-Path $source $file
    $item=Get-Item -LiteralPath $path
    if($item.PSIsContainer -or ($item.Attributes -band [IO.FileAttributes]::ReparsePoint) -or
       (Get-FileHash -LiteralPath $path -Algorithm SHA256).Hash.ToLowerInvariant() -cne $hashes[$file]) { throw ('Source checksum/type mismatch: '+$file) }
}
if((Get-FileHash -LiteralPath $sumPath -Algorithm SHA256).Hash -cne $sumIdentity) { throw 'Shared release changed during verification.' }
$base=Join-Path $project 'build\releases'
for($cursor=$base;$cursor;$cursor=[IO.Path]::GetDirectoryName($cursor)) {
    if((Test-Path -LiteralPath $cursor) -and ((Get-Item -LiteralPath $cursor -Force).Attributes -band [IO.FileAttributes]::ReparsePoint)) { throw 'Release destination traverses a reparse point.' }
}
$target=Join-Path $base $name
if(Test-Path -LiteralPath $target) { throw 'Dedicated release already exists; it was not overwritten.' }
[void][IO.Directory]::CreateDirectory($base)
$staging=Join-Path $base ('.import-'+[guid]::NewGuid().ToString('N'))
[void][IO.Directory]::CreateDirectory($staging)
try {
    foreach($file in $required) {
        Copy-Item -LiteralPath (Join-Path $source $file) -Destination (Join-Path $staging $file)
        if((Get-FileHash -LiteralPath (Join-Path $staging $file) -Algorithm SHA256).Hash.ToLowerInvariant() -cne $hashes[$file]) { throw ('Copied release mismatch: '+$file) }
    }
    Copy-Item -LiteralPath $sumPath -Destination (Join-Path $staging 'SHA256SUMS')
    if((Get-FileHash -LiteralPath (Join-Path $staging 'SHA256SUMS')).Hash -cne $sumIdentity) { throw 'Shared checksums changed during copy.' }
    [IO.Directory]::Move($staging,$target)
    Write-Output ('Verified dedicated release: '+$target)
    Write-Output ('NuWriter: '+(Join-Path $target 'NuWriter-plan.md'))
    Write-Output ('UART GUI ELF: '+(Join-Path $target 'm032_rgb_usb'))
} catch {
    Write-Warning ('Incomplete copy retained for inspection: '+$staging)
    throw
}
