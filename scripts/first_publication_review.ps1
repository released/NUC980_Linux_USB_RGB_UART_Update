# Read-only first-publication review binding. No Git, model, network or file writes.
function Get-FirstPublicationHash([byte[]]$Bytes) {
    $sha=[Security.Cryptography.SHA256]::Create()
    try { return ([BitConverter]::ToString($sha.ComputeHash($Bytes))).Replace('-','').ToLowerInvariant() }
    finally { $sha.Dispose() }
}

function Get-FirstPublicationTextHash([string]$Text) {
    return Get-FirstPublicationHash ([Text.Encoding]::UTF8.GetBytes($Text))
}

function Resolve-FirstPublicationFile([string]$Root,[string]$File) {
    if ($Root -match '^(\\\\|//)' -or $File -match '^(\\\\|//)') { throw 'First-review network/device paths are refused.' }
    $boundary=[IO.Path]::GetFullPath($Root).TrimEnd('\')
    $drive=New-Object IO.DriveInfo([IO.Path]::GetPathRoot($boundary))
    if ($drive.DriveType -in @('Network','Unknown','NoRootDirectory')) { throw 'First-review requires a local filesystem.' }
    $path=if([IO.Path]::IsPathRooted($File)){[IO.Path]::GetFullPath($File)}else{[IO.Path]::GetFullPath((Join-Path $boundary $File))}
    if (!$path.StartsWith($boundary+'\',[StringComparison]::OrdinalIgnoreCase)) { throw 'First-review file escaped project.' }
    $relative=$path.Substring($boundary.Length+1).Replace('\','/')
    if ($relative -notmatch '^docs/internal/[A-Za-z0-9_. -]+\.psd1$') { throw 'First-review file must be a project-local docs/internal PSD1.' }
    $cursor=$path
    while($cursor){
        if(Test-Path -LiteralPath $cursor){
            if((Get-Item -LiteralPath $cursor -Force).Attributes -band [IO.FileAttributes]::ReparsePoint){throw 'First-review reparse path refused.'}
        }
        $cursor=[IO.Path]::GetDirectoryName($cursor)
    }
    return $path
}

function Read-FirstPublicationData([string]$Root,[string]$File) {
    $path=Resolve-FirstPublicationFile $Root $File
    if(!(Test-Path -LiteralPath $path -PathType Leaf)){throw 'First-publication review is missing.'}
    $stream=[IO.File]::Open($path,[IO.FileMode]::Open,[IO.FileAccess]::Read,[IO.FileShare]::Read)
    try {
        if($stream.Length -gt 64KB){throw 'First-review byte limit exceeded.'}
        $raw=New-Object byte[] ([int]$stream.Length)
        $offset=0
        while($offset -lt $raw.Length){
            $count=$stream.Read($raw,$offset,$raw.Length-$offset)
            if(!$count){throw 'First-review read incomplete.'}
            $offset+=$count
        }
        $text=(New-Object Text.UTF8Encoding($false,$true)).GetString($raw).TrimStart([char]0xfeff)
    } finally { $stream.Dispose() }
    if($text -notmatch '^\s*(?:#[^\r\n]*(?:\r?\n|$)\s*)*@\{'){throw 'First-review must begin with literal data.'}
    $tokens=$null;$errors=$null
    $ast=[Management.Automation.Language.Parser]::ParseInput($text,[ref]$tokens,[ref]$errors)
    if($errors -or $tokens.Count -gt 8192 -or $ast.ParamBlock -or $ast.BeginBlock -or $ast.ProcessBlock -or $ast.DynamicParamBlock -or $ast.UsingStatements -or
        !$ast.EndBlock -or $ast.EndBlock.Statements.Count -ne 1 -or $ast.EndBlock.Traps){throw 'Invalid first-review data syntax.'}
    $statement=$ast.EndBlock.Statements[0]
    if($statement -isnot [Management.Automation.Language.PipelineAst] -or $statement.PipelineElements.Count -ne 1 -or
        $statement.PipelineElements[0] -isnot [Management.Automation.Language.CommandExpressionAst] -or
        $statement.PipelineElements[0].Expression -isnot [Management.Automation.Language.HashtableAst]){throw 'First-review must be one literal hashtable.'}
    $nodes=@($ast.FindAll({param($node) $true},$true))
    if($nodes.Count -gt 8192){throw 'First-review node limit exceeded.'}
    foreach($node in $nodes){
        if($node -is [Management.Automation.Language.CommandAst] -or $node -is [Management.Automation.Language.MemberExpressionAst] -or
            $node -is [Management.Automation.Language.TypeExpressionAst] -or $node -is [Management.Automation.Language.ScriptBlockExpressionAst] -or
            ($node -is [Management.Automation.Language.VariableExpressionAst] -and $node.VariablePath.UserPath -notin @('true','false','null'))){throw 'Executable first-review data refused.'}
    }
    # SafeGetValue evaluates constant data only; never invoke the parsed script.
    try {$data=$statement.PipelineElements[0].Expression.SafeGetValue()}
    catch {throw 'Nonliteral first-review data refused.'}
    return @{Data=$data;File=$path;Hash=(Get-FirstPublicationHash $raw);Root=[IO.Path]::GetFullPath($Root).TrimEnd('\')}
}

function Assert-FirstPublicationKeys($Data,[string[]]$Required,[string[]]$Optional=@()) {
    if($Data -isnot [hashtable]){throw 'Invalid first-review record shape.'}
    foreach($key in $Required){if(!$Data.ContainsKey($key)){throw 'Incomplete first-review record.'}}
    foreach($key in $Data.Keys){if($key -cnotin ($Required+$Optional)){throw 'Unknown first-review field.'}}
}

function Assert-FirstPublicationReview {
    param([Parameter(Mandatory=$true)][string]$Root,
          [string]$File='docs/internal/FIRST_PUBLISH_REVIEW.psd1',
          [Parameter(Mandatory=$true)][ValidateSet('pc-tool','mcu','web-slide','rules-center')][string]$Domain,
          [Parameter(Mandatory=$true)][string]$Repository,
          [Parameter(Mandatory=$true)][ValidateSet('public','private')][string]$Visibility,
          [Parameter(Mandatory=$true)][string]$Branch,
          [Parameter(Mandatory=$true)][ValidatePattern('^[a-f0-9]{64}$')][string]$SnapshotSha256,
          [Parameter(Mandatory=$true)][ValidatePattern('^[a-f0-9]{64}$')][string]$RulesSha256,
          [Parameter(Mandatory=$true)][bool]$FirmwareRelated)
    $review=Read-FirstPublicationData $Root $File
    $data=$review.Data
    Assert-FirstPublicationKeys $data @('schema','project_root','domain','repository','visibility','branch','snapshot_sha256','rules_sha256','firmware_related','checks') @('notes')
    if($data.schema -isnot [int] -or $data.schema -ne 1 -or $data.firmware_related -isnot [bool]){throw 'Invalid first-review schema/types.'}
    foreach($key in @('project_root','domain','repository','visibility','branch','snapshot_sha256','rules_sha256')){
        if($data[$key] -isnot [string] -or [string]::IsNullOrWhiteSpace($data[$key]) -or $data[$key].Length -gt 4096){throw 'Invalid first-review binding.'}
    }
    if([IO.Path]::GetFullPath($data.project_root).TrimEnd('\') -ine $review.Root -or $data.domain -cne $Domain -or
        $data.repository -ine $Repository -or $data.visibility -cne $Visibility -or $data.branch -cne $Branch -or
        $data.snapshot_sha256 -cne $SnapshotSha256 -or $data.rules_sha256 -cne $RulesSha256 -or
        $data.firmware_related -ne $FirmwareRelated -or ($Domain -ceq 'mcu' -and !$FirmwareRelated)){throw 'First-review project/snapshot/rules binding mismatch.'}
    if($data.ContainsKey('notes') -and ($data.notes -isnot [string] -or $data.notes.Length -gt 4096)){throw 'Invalid first-review notes.'}
    $ids=@('project_rules','structure_behavior','public_docs','privacy','artifacts_cleanup','verification','history_scope','publisher_scope','firmware_public_gate')
    Assert-FirstPublicationKeys $data.checks $ids
    foreach($id in $ids){
        $item=$data.checks[$id]
        Assert-FirstPublicationKeys $item @('status','evidence')
        if($item.evidence -isnot [string] -or [string]::IsNullOrWhiteSpace($item.evidence) -or $item.evidence.Length -gt 4096){throw "Missing first-review evidence: $id"}
        $expected=if($id -ceq 'firmware_public_gate' -and !($Visibility -ceq 'public' -and $FirmwareRelated)){'N/A'}else{'PASS'}
        if($item.status -isnot [string] -or $item.status -cne $expected){throw "First-publication review is not ready: $id"}
    }
    # This binds supplied evidence; it does not authenticate review, board tests or permission.
    return @{File=$review.File;Hash=$review.Hash;Root=$review.Root;EvidenceLevel='supplied-review-only';AuthorizationGranted=$false}
}

function Assert-FirstPublicationSeal($Review) {
    $current=Read-FirstPublicationData $Review.Root $Review.File
    if($current.Hash -cne $Review.Hash){throw 'First-publication review changed after approval.'}
}

function Assert-FirstPublicationHead($Review,[string]$Actual,[string]$Expected) {
    if($Review -and $Actual -cne $Expected){throw 'First-publication commit changed; local work preserved.'}
}
