#requires -Version 7.0

$ErrorActionPreference = 'Stop'
$workspace = Split-Path -Parent $PSScriptRoot
$sampleRoot = Join-Path $workspace 'test-data/autodesk'
$samples = Import-Csv -Delimiter ([char]9) -LiteralPath (Join-Path $PSScriptRoot 'autodesk-samples.tsv')

$samples | ForEach-Object -ThrottleLimit 6 -Parallel {
    $ErrorActionPreference = 'Stop'
    $sample = $_
    $yearPath = Join-Path $using:sampleRoot $sample.year
    New-Item -ItemType Directory -Path $yearPath -Force | Out-Null
    $destination = Join-Path $yearPath $sample.name

    if ((Test-Path -LiteralPath $destination -PathType Leaf) -and
        (Get-Item -LiteralPath $destination).Length -eq [long]$sample.bytes -and
        (Get-FileHash -LiteralPath $destination -Algorithm SHA256).Hash -eq $sample.sha256) {
        return
    }

    $url = $sample.source
    $temporary = "$destination.part"
    $curl = Join-Path $env:SystemRoot 'System32/curl.exe'
    & $curl --fail --location --silent --show-error --retry 1 --max-time 90 --output $temporary $url
    if ($LASTEXITCODE -ne 0) {
        throw "Could not download $url (curl exit $LASTEXITCODE)."
    }
    if ((Get-Item -LiteralPath $temporary).Length -ne [long]$sample.bytes -or
        (Get-FileHash -LiteralPath $temporary -Algorithm SHA256).Hash -ne $sample.sha256) {
        throw "Size or SHA-256 mismatch for $url."
    }
    Move-Item -LiteralPath $temporary -Destination $destination -Force
}

Write-Output "Verified $($samples.Count) Autodesk RVT samples in $sampleRoot."
