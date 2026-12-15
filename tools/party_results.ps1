# The results of the party mode (Play Party.bat): for every mode and track, each driver's best valid lap (with penalties), how
# many laps they finished and left unfinished, and their cones. Also writes every lap to FSLapUE\Saved\RunsParty\results.csv.
#   Party results.bat
#   powershell -File tools\party_results.ps1 -Since 2026-12-18     only the runs from that day on
param([datetime]$Since = [datetime]::MinValue)

$ErrorActionPreference = 'Stop'
$Runs = Join-Path (Split-Path -Parent $PSScriptRoot) 'FSLapUE\Saved\RunsParty'
if (-not (Test-Path $Runs)) { Write-Host 'No party runs yet: start Play Party.bat and drive.'; exit 0 }

$laps = @(foreach ($file in Get-ChildItem $Runs -Recurse -Filter '*.run.json' | Where-Object { $_.LastWriteTime -ge $Since } | Sort-Object LastWriteTime)
{
	# only the head of "fslap": the laps' arrays are long
	$text = [IO.File]::ReadAllText($file.FullName)
	if ($text -notmatch '"fslap": \{"mode": "([^"]*)", "driver": "([^"]*)", "status": "([^"]*)", "result": (\{[^}]*\})') { Write-Host "Skipped (still being written?): $($file.FullName)"; continue }
	$mode = $Matches[1]; $driver = $Matches[2]; $status = $Matches[3]; $r = $Matches[4] | ConvertFrom-Json
	[pscustomobject]@{ Driver = $driver; Mode = $mode; Status = $status; Lap = $r.lap; Time_s = $r.time_s; Raw_s = $r.rawTime_s; Penalty_s = $r.penalty_s
		Cones = $r.cones; OffCourse = $r.offCourse; Valid = $r.valid; Written = $file.LastWriteTime.ToString('yyyy-MM-dd HH:mm:ss'); File = $file.FullName.Substring($Runs.Length + 1) }
})

foreach ($mode in $laps | Where-Object { $_.Status -in 'finished', 'unfinished' } | Group-Object Mode | Sort-Object Name)
{
	Write-Host "`n$($mode.Name)"
	$mode.Group | Group-Object Driver | ForEach-Object {
		$done = @($_.Group | Where-Object { $_.Status -eq 'finished' })
		$best = ($done | Where-Object { $_.Valid } | Measure-Object Time_s -Minimum).Minimum
		[pscustomobject]@{ Driver = $_.Name; Best_s = $best; Laps = $done.Count; Unfinished = $_.Count - $done.Count; Cones = ($_.Group | Measure-Object Cones -Sum).Sum }
	} | Sort-Object { $null -eq $_.Best_s }, Best_s | Format-Table -AutoSize | Out-String | Write-Host
}
try { $laps | Export-Csv (Join-Path $Runs 'results.csv') -NoTypeInformation -Encoding UTF8 -UseCulture; Write-Host "Every lap: $Runs\results.csv" }
catch { Write-Host "results.csv is open in another program, so it was not updated: $($_.Exception.Message)" }
