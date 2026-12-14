#requires -Version 7.3
param(
    [Parameter(Mandatory)]
    [string]$Executable,
    [string]$ReportPath,
    [string[]]$Revit2026Models = @(),
    [ValidateSet('zh-CN', 'en-US')]
    [string]$Language = 'zh-CN'
)

$ErrorActionPreference = 'Stop'
$workspace = Split-Path -Parent $PSScriptRoot
$exePath = (Resolve-Path -LiteralPath $Executable).Path
$expectedText = if ($Language -eq 'en-US') {
    @{
        Columns = 'Path', 'Saved version', 'Build', 'Status'
        Recognized = 'Recognized'
        InvalidFile = 'Invalid RVT file'
        DamagedFile = 'Damaged/incomplete'
        FileInUse = 'File in use'
        WrongExtension = 'RVT files only'
        FileNotFound = 'File not found'
    }
} else {
    @{
        Columns = '路径', '保存版本', 'Build', '状态'
        Recognized = '已识别'
        InvalidFile = '无效 RVT 文件'
        DamagedFile = '文件损坏或不完整'
        FileInUse = '文件被占用'
        WrongExtension = '仅支持 RVT'
        FileNotFound = '文件不存在'
    }
}

$samples = Import-Csv -Delimiter ([char]9) -LiteralPath (Join-Path $PSScriptRoot 'autodesk-samples.tsv')
$sampleYears = @($samples | ForEach-Object { [int]$_.year } | Sort-Object -Unique)
if (Compare-Object (2014..2027) $sampleYears) {
    throw 'Sample manifest must cover every Revit release year from 2014 through 2027.'
}
$sampleRoot = Join-Path $workspace 'test-data/autodesk'
$paths = @(
    foreach ($sample in $samples) {
        $path = Join-Path $sampleRoot "$($sample.year)/$($sample.name)"
        $file = Get-Item -LiteralPath $path
        if ($file.Length -ne [long]$sample.bytes -or
            (Get-FileHash -LiteralPath $path -Algorithm SHA256).Hash -ne $sample.sha256) {
            throw "Before inspection, the Autodesk sample does not match its reference: $path"
        }
        $path
    }
)

function Invoke-ViewerInspection([string[]]$TestPaths) {
    $start = [System.Diagnostics.ProcessStartInfo]::new($exePath)
    $start.UseShellExecute = $false
    $start.CreateNoWindow = $true
    $start.RedirectStandardOutput = $true
    $start.StandardOutputEncoding = [System.Text.Encoding]::UTF8
    $start.WorkingDirectory = Split-Path -Parent $exePath
    $start.Environment['PATH'] = "$($env:SystemRoot)\System32;$($env:SystemRoot)"
    $start.ArgumentList.Add('--inspect')
    foreach ($testPath in $TestPaths) {
        $start.ArgumentList.Add($testPath)
    }
    $process = [System.Diagnostics.Process]::Start($start)
    try {
        $read = $process.StandardOutput.ReadToEndAsync()
        if (-not $process.WaitForExit(20000)) {
            $process.Kill()
            throw 'The viewer did not finish within 20 seconds.'
        }
        if ($process.ExitCode -ne 0) {
            throw "Viewer exited with code $($process.ExitCode)."
        }
        $lines = @($read.GetAwaiter().GetResult() -split '\r?\n' | Where-Object { $_ })
        if ($lines.Count -eq 0 -or $lines[0] -cne ($expectedText.Columns -join [char]9)) {
            throw "Unexpected inspection headings for $Language."
        }
        $lines | Select-Object -Skip 1 | ConvertFrom-Csv -Header Path, Version, Build, State -Delimiter ([char]9)
    } finally {
        $process.Dispose()
    }
}

$batchTimer = [System.Diagnostics.Stopwatch]::StartNew()
$actual = @(Invoke-ViewerInspection $paths)
$batchTimer.Stop()
if ($actual.Count -ne $paths.Count) {
    throw "Expected $($paths.Count) results and received $($actual.Count)."
}
$identified = @(
    for ($index = 0; $index -lt $samples.Count; $index++) {
        $sample = $samples[$index]
        $result = $actual[$index]
        $path = $paths[$index]
        if ($result.Path -cne $path -or $result.Version -cne "Revit $($sample.year)" -or
            $result.State -cne $expectedText.Recognized) {
            throw "Unexpected result for Revit $($sample.year) sample $($sample.name): $result"
        }
        if ((Get-FileHash -LiteralPath $path -Algorithm SHA256).Hash -ne $sample.sha256) {
            throw "The checked Autodesk sample changed: $path"
        }
        [ordered]@{
            Year = [int]$sample.year
            Sample = $sample.name
            Build = $result.Build
            Bytes = [long]$sample.bytes
            Sha256 = $sample.sha256
            Source = $sample.source
        }
    }
)

$edgeDirectory = Join-Path $workspace "test-data/edge/$([guid]::NewGuid().ToString('N'))"
New-Item -ItemType Directory -Path $edgeDirectory | Out-Null
$renamed = Join-Path $edgeDirectory '中文 模型号2027.RVT'
$fake = Join-Path $edgeDirectory '伪模型.rvt'
$truncated = Join-Path $edgeDirectory '截断模型.rvt'
$locked = Join-Path $edgeDirectory '被占用的模型.rvt'
$missing = Join-Path $edgeDirectory '不存在.rvt'
$wrongExtension = Join-Path $edgeDirectory '普通文件.txt'
$realSample = $paths[0]
Copy-Item -LiteralPath $realSample -Destination $renamed
Copy-Item -LiteralPath $realSample -Destination $locked
[System.IO.File]::WriteAllText($fake, "Format: 2027", [System.Text.Encoding]::Unicode)
[System.IO.File]::WriteAllText($wrongExtension, 'not an RVT')
$original = [System.IO.File]::OpenRead($realSample)
try {
    $bytes = [byte[]]::new(128)
    $original.ReadExactly($bytes)
    [System.IO.File]::WriteAllBytes($truncated, $bytes)
} finally {
    $original.Dispose()
}

$cases = @(
    @{ Path = $fake; Version = '—'; Status = $expectedText.InvalidFile }
    @{ Path = $truncated; Version = '—'; Status = $expectedText.DamagedFile }
    @{ Path = $locked; Version = '—'; Status = $expectedText.FileInUse }
    @{ Path = $wrongExtension; Version = '—'; Status = $expectedText.WrongExtension }
    @{ Path = $missing; Version = '—'; Status = $expectedText.FileNotFound }
    @{ Path = $renamed; Version = "Revit $($samples[0].year)"; Status = $expectedText.Recognized }
)

$exclusiveHandle = [System.IO.File]::Open($locked, 'Open', 'Read', 'None')
try {
    $edgeActual = @(Invoke-ViewerInspection $cases.Path)
} finally {
    $exclusiveHandle.Dispose()
}
if ($edgeActual.Count -ne $cases.Count) {
    throw "Expected $($cases.Count) mixed-batch results and received $($edgeActual.Count)."
}
$edgeResults = @(
    for ($index = 0; $index -lt $cases.Count; $index++) {
        $test = $cases[$index]
        $result = $edgeActual[$index]
        if ($result.Path -cne $test.Path -or $result.Version -cne $test.Version -or $result.State -cne $test.Status) {
            throw "Unexpected mixed-batch result for $($test.Path): $result"
        }
        [ordered]@{ Sample = Split-Path -Leaf $test.Path; Version = $result.Version; State = $result.State }
    }
)

$supplemental = @(
    foreach ($name in $Revit2026Models) {
        $file = Get-Item -LiteralPath $name
        $before = (Get-FileHash -LiteralPath $file.FullName).Hash
        $result = Invoke-ViewerInspection @($file.FullName)
        $after = (Get-FileHash -LiteralPath $file.FullName).Hash
        if ($result.Version -cne 'Revit 2026' -or $result.State -cne $expectedText.Recognized -or $before -ne $after) {
            throw "Unexpected result or changed content for supplemental model $name."
        }
        [ordered]@{ Sample = $file.Name; Bytes = $file.Length; Build = $result.Build; Sha256 = $before }
    }
)

$report = [ordered]@{
    Language = $Language
    ExecutableSha256 = (Get-FileHash -LiteralPath $exePath).Hash
    ExecutableBytes = (Get-Item -LiteralPath $exePath).Length
    BatchElapsedMilliseconds = $batchTimer.ElapsedMilliseconds
    Models = $identified
    MixedBatch = $edgeResults
    AdditionalRevit2026Models = $supplemental
}

if ($ReportPath) {
    $report | ConvertTo-Json -Depth 6 | Set-Content -LiteralPath $ReportPath -Encoding utf8
}

[pscustomobject]@{
    Language = $Language
    AnnualSamplesPassed = $identified.Count
    Years = ($identified.Year | Sort-Object -Unique) -join ', '
    MixedBatchCasesPassed = $edgeResults.Count
    AdditionalModelsPassed = $supplemental.Count
    BatchElapsedMilliseconds = $batchTimer.ElapsedMilliseconds
    ExecutableSha256 = $report.ExecutableSha256
}
