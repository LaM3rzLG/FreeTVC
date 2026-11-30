# SPDX-License-Identifier: GPL-3.0-or-later
# Usage: powershell -File tools/frame_pacing_check.ps1 -Log LOG [-Seconds 20]
param([string]$Log, [double]$Seconds = 20)
# PowerShell port of tools/frame_pacing_check.py, for Windows without Python
$FRAME_MS = 62800 / 3.125e6 * 1000
$STALL_MS = $FRAME_MS
$AFTER_STALL_NS = 1e9
function Median($a) { $s = $a | Sort-Object; $n = $s.Count; if ($n % 2) { $s[[int](($n-1)/2)] } else { ($s[$n/2-1] + $s[$n/2]) / 2 } }
$rows = New-Object System.Collections.Generic.List[object]
foreach ($line in [IO.File]::ReadLines($Log)) {
  $p = $line.Split(' ', [StringSplitOptions]::RemoveEmptyEntries)
  if ($p.Count -ge 4) { $rows.Add(@([int64]$p[0], [int64]$p[1], [int64]$p[2], [int64]$p[3])) }
}
if ($rows.Count -lt 100) { "too few lines ($($rows.Count))"; exit 2 }
$end = $rows[$rows.Count-1][0]
$rows = @($rows | Where-Object { $end - $_[0] -le $Seconds * 1e9 })
$present = for ($i=1; $i -lt $rows.Count; $i++) { ($rows[$i][0] - $rows[$i-1][0]) / 1e6 }
$med = Median $present
$changes = New-Object System.Collections.Generic.List[object]
foreach ($r in $rows) { if ($changes.Count -eq 0 -or $r[1] -ne $changes[$changes.Count-1][1]) { $changes.Add(@($r[0], $r[1])) } }
$stalls = @(for ($i=1; $i -lt $rows.Count; $i++) { if (($rows[$i][0] - $rows[$i-1][0]) / 1e6 -gt $STALL_MS) { $rows[$i][0] } })
$dropped = 0; $afterStall = 0; $jumps = 0; $held = @()
for ($i=1; $i -lt $changes.Count; $i++) {
  $step = $changes[$i][1] - $changes[$i-1][1]
  if ($step -gt 8 -or $step -lt 1) { $jumps++ }
  elseif ($step -gt 1) {
    $t = $changes[$i][0]
    $near = $false; foreach ($s in $stalls) { $d = $t - $s; if ($d -ge 0 -and $d -le $AFTER_STALL_NS) { $near = $true; break } }
    if ($near) { $afterStall += $step - 1 } else { $dropped += $step - 1 }
  }
  $held += ($changes[$i][0] - $changes[$i-1][0]) / 1e6
}
$late = $rows[$rows.Count-1][3] - $rows[0][3]
$behind = ($rows | ForEach-Object { $_[2] - $_[1] } | Measure-Object -Average).Average
$heldAvg = ($held | Measure-Object -Average).Average
"window:         {0:F1} s, {1} pictures presented" -f (($rows[$rows.Count-1][0] - $rows[0][0]) / 1e9), $rows.Count
"host refresh:   {0:F1} Hz (present interval median {1:F2} ms, min {2:F2}, max {3:F2})" -f (1000/$med), $med, ($present|Measure-Object -Minimum).Minimum, ($present|Measure-Object -Maximum).Maximum
"TVC frames:     {0} shown, {1:F2} per second (machine: {2:F2})" -f $changes.Count, (1000/$heldAvg), (1000/$FRAME_MS)
"on screen for:  " + (($held | ForEach-Object { [math]::Round($_, [MidpointRounding]::ToEven) } | Group-Object | Sort-Object { [int]$_.Name } | ForEach-Object { "$($_.Name) ms x$($_.Count)" }) -join ', ')
"display lag:    {0:F2} frames behind the machine on average" -f $behind
"dropped frames: $dropped"
if ($stalls.Count) { "host stalls:    {0} presents later than {1:F0} ms; {2} frames skipped to catch up (not counted)" -f $stalls.Count, $STALL_MS, $afterStall }
"late picks:     $late"
if ($jumps) { "discontinuities: $jumps (a load, reset, snapshot or pause: not counted)" }
"RESULT: " + $(if ($dropped -eq 0 -and $late -eq 0) { 'OK' } else { 'PROBLEM' })
