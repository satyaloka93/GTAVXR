param([Parameter(Mandatory)][string]$Package,[string]$Output)
$ErrorActionPreference='Stop'
if (!$Output) { $Output=Join-Path $Package 'Switch-GTAVXR.ps1' }
$manifest=Get-Content -Raw -LiteralPath (Join-Path $Package 'release.json') | ConvertFrom-Json
foreach($name in 'upstream','port','delta'){
    if($manifest.$name -notmatch '^[0-9a-fA-F]{64}$'){throw "Invalid $name identity."}
}
$delta=Join-Path $Package 'GTAVXR-PSVR2.delta'
if((Get-FileHash -LiteralPath $delta).Hash -ne $manifest.delta){throw 'Package delta mismatch.'}
$template=[IO.File]::ReadAllText((Join-Path $PSScriptRoot 'Switch-GTAVXR.ps1'))
foreach($marker in '$embeddedPatch = $null','$embeddedManifest = $null'){
    if(!$template.Contains($marker)){throw "Missing template field: $marker"}
}
$patch=[Convert]::ToBase64String([IO.File]::ReadAllBytes($delta),[Base64FormattingOptions]::InsertLineBreaks)
$json=($manifest | ConvertTo-Json -Compress).Replace("'","''")
$template=$template.Replace('$embeddedPatch = $null',('$embeddedPatch = @' + "'" + "`r`n" + $patch + "`r`n" + "'@"))
$template=$template.Replace('$embeddedManifest = $null',('$embeddedManifest = ' + "'" + $json + "'"))
[IO.File]::WriteAllText([IO.Path]::GetFullPath($Output),$template,(New-Object Text.UTF8Encoding($true)))
