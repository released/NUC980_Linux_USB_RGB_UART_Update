$ErrorActionPreference='Stop'
$root=Split-Path -Parent $PSScriptRoot
& python (Join-Path $PSScriptRoot 'verify_public_source.py')
if($LASTEXITCODE) { throw 'Public source verification failed.' }
$version=[IO.File]::ReadAllText((Join-Path $root 'VERSION')).Trim()
if((Get-Item -LiteralPath (Join-Path $root 'build/NUC980AppUpdater.exe')).VersionInfo.FileVersion -cne $version) {
    throw 'Formal GUI PE resource version differs from VERSION.'
}
$files=@(& git -C $root ls-files --cached --others --exclude-standard)
if($LASTEXITCODE) { throw 'Cannot inspect publication files.' }
foreach($name in $files | Where-Object {$_ -match '\.ps1$'}) {
    $tokens=$null; $errors=$null
    [void][Management.Automation.Language.Parser]::ParseFile((Join-Path $root $name),[ref]$tokens,[ref]$errors)
    if($errors) { throw ('PowerShell syntax error: '+$name) }
}
Write-Output 'PASS public source selection, privacy, Markdown links, Python and PowerShell syntax.'
