param([Parameter(Mandatory=$true)][string]$Version)
$ErrorActionPreference = 'Stop'
$root = $PSScriptRoot
$counter = Join-Path $root 'build-number.txt'
$f = [IO.File]::Open($counter,[IO.FileMode]::Open,[IO.FileAccess]::ReadWrite,[IO.FileShare]::None)
try {
 $r = New-Object IO.StreamReader($f)
 $n = [long]::Parse($r.ReadToEnd().Trim()) + 1
 $f.Position = 0; $f.SetLength(0)
 $bytes = [Text.Encoding]::ASCII.GetBytes("$n`n")
 $f.Write($bytes,0,$bytes.Length); $f.Flush($true)
 $header = '#define APP_VERSION "' + $Version + ' (build ' + $n + ')"'
 [IO.File]::WriteAllText((Join-Path $root 'build/build_version.h'),$header+"`n",[Text.Encoding]::ASCII)
 Write-Output "VM Manager $Version (build $n)"
} finally { $f.Dispose() }
