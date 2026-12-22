# Runs parts of the in-game test side by side and prints the results. No windows appear unless -Show is given; use it for
# the speed part, which needs a real window to be accurate.
#   -Exe      UnrealEditor.exe or a packaged Slipstrike.exe
#   -Project  .uproject file (editor only)
#   -Saved    folder the game writes to
param([string]$Exe, [string]$Project = "", [string]$Saved, [string]$Parts = "menus,driving,match", [int]$Width = 960, [int]$Height = 540, [int]$Limit = 170, [switch]$Sound, [switch]$Show, [string]$More = "")
$running = @()
$x = 0
foreach ($part in $Parts.Split(",")) {
    Remove-Item -ErrorAction SilentlyContinue "$Saved\SlipTest\results_$part.txt"
    $a = @()
    if ($Project) { $a += "`"$Project`"", "-game" }
    $a += "-windowed", "-ResX=$Width", "-ResY=$Height", "-WinX=$(40 + 60 * $x)", "-WinY=$(60 + 60 * $x)", "-nosplash", "-SlipTest", "-SlipPart=$part", "-log=Test_$part.log"
    # The sound part renders its audio offline, 30 blocks a second in step with the game, so nothing comes out of the loudspeakers.
    if ($part -eq "sound") { $a += "-DeterministicAudio", "-UseFixedTimeStep", "-FPS=30" } elseif (-not $Sound) { $a += "-nosound" }
    if (-not $Show) { $a += "-RenderOffscreen" }
    if ($More) { $a += $More }
    $running += [pscustomobject]@{ Part = $part; Process = Start-Process -PassThru -FilePath $Exe -ArgumentList $a }
    $x++
}
$until = (Get-Date).AddSeconds($Limit)
$bad = 0
foreach ($r in $running) {
    $left = [Math]::Max(1000, ($until - (Get-Date)).TotalMilliseconds)
    $note = ""
    $file = "$Saved\SlipTest\results_$($r.Part).txt"
    # Slipstrike.exe only starts the real program, so on a time-out everything below it has to go as well.
    if (-not $r.Process.WaitForExit([int]$left)) { taskkill /PID $r.Process.Id /T /F | Out-Null; $note = "TIMED OUT after $Limit s" }
    elseif ($r.Process.ExitCode -ne 0) { $note = "exit code $($r.Process.ExitCode)" }
    elseif (Test-Path $file) { $note = "(closed {0:N1} s after its last check)" -f ($r.Process.ExitTime - (Get-Item $file).LastWriteTime).TotalSeconds }
    "=== $($r.Part) $note"
    if (Test-Path $file) { $text = Get-Content $file; $text; if (($text -match "^FAIL").Count -or -not ($text -match "^DONE")) { $bad++ } } else { "no results written"; $bad++ }
}
exit $bad
