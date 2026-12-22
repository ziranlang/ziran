# Open an app, save a picture of the screen, close the app, and fail if it wrote errors.
param([string]$Program, [string]$Title, [string]$Picture)
$ErrorActionPreference = 'Stop'
$log = $Program -replace '\.exe$', '-errors.log'
$app = Start-Process $Program -PassThru
$end = (Get-Date).AddSeconds(60)
while (!$app.HasExited -and $app.MainWindowTitle -ne $Title -and (Get-Date) -lt $end) {
  Start-Sleep -Milliseconds 200
  $app.Refresh()
}
if ($app.HasExited -or $app.MainWindowTitle -ne $Title) {
  Get-Content $log -ErrorAction SilentlyContinue
  throw "The window of $Program did not open"
}
Start-Sleep -Seconds 3
Add-Type -AssemblyName System.Drawing, System.Windows.Forms
$screen = [System.Windows.Forms.Screen]::PrimaryScreen.Bounds
$bitmap = [System.Drawing.Bitmap]::new($screen.Width, $screen.Height)
[System.Drawing.Graphics]::FromImage($bitmap).CopyFromScreen(0, 0, 0, 0, $bitmap.Size)
$bitmap.Save($Picture)
[void]$app.CloseMainWindow()
if (!$app.WaitForExit(20000)) { throw "$Program did not close" }
if ($app.ExitCode) { throw "$Program ended with $($app.ExitCode)" }
if (Test-Path $log) {
  Get-Content $log
  throw "$Program wrote errors"
}
