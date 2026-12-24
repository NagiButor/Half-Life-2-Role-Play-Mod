# Compile local regression maps with the official x64 SDK tools.
[CmdletBinding()]
param(
    [Parameter(Mandatory)][string]$Sdk,
    [Parameter(Mandatory)][string]$Game,
    [Parameter(Mandatory)][string]$Vmf,
    [int]$Threads = 3,
    [switch]$Stage
)
$ErrorActionPreference = "Stop"
$map = Get-Item -LiteralPath $Vmf
if ($map.Extension -ne ".vmf" -or $map.BaseName -notmatch '^rpm_[a-z_0-9]+$') {
    throw "Expected an rpm_*.vmf fixture"
}
$source = $map.FullName
$root = Join-Path $map.DirectoryName $map.BaseName
$gameRoot = (Resolve-Path -LiteralPath $Game).Path
$bin = (Resolve-Path -LiteralPath (Join-Path $Sdk 'bin/x64')).Path
if (!(Test-Path -LiteralPath "$gameRoot/gameinfo.txt")) { throw "Missing gameinfo.txt" }
$oldProject = $env:VPROJECT
Push-Location -LiteralPath $bin
try {
    $env:VPROJECT = $gameRoot
    foreach ($step in @('vbsp','vvis','vrad')) {
        $argList = @('-game', $gameRoot)
        if ($step -ne 'vbsp') { $argList += @('-threads', $Threads) }
        if ($step -eq 'vrad') { $argList += @('-both','-bounce','8') }
        $argList += $source
        $log = "$root.$step.txt"
        $when = Get-Date
        & "$bin/$step.exe" @argList *> $log
        $status = $LASTEXITCODE
        $bad = Select-String -LiteralPath $log -Pattern 'leaked!|Error! prop_static|Error loading studio model|LoadPortals:|Material not found!|Error opening|Could not load library|cannot find map' -Quiet
        if ($status -ne 0 -or $bad -or !(Test-Path -LiteralPath "$root.bsp") -or
            ($step -eq 'vbsp' -and (Get-Item -LiteralPath "$root.bsp").LastWriteTime -lt $when)) {
            Get-Content -LiteralPath $log -Tail 12
            throw "$step failed with exit code $status (see $log)"
        }
        Write-Output "$($map.BaseName) $step $([math]::Round(((Get-Date)-$when).TotalSeconds,2))s"
    }
    if ($Stage) {
        $dest = Join-Path $gameRoot 'maps'
        New-Item -ItemType Directory -Path $dest -Force | Out-Null
        Copy-Item -LiteralPath "$root.bsp" -Destination $dest -Force
    }
}
finally {
    Pop-Location
    $env:VPROJECT = $oldProject
}
