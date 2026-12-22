# Open an app, save a picture of the screen, close the app, and fail if it wrote errors.
# With -Details, the picture also shows the Details tab of the program's properties.
param([string]$Program, [string]$Title, [string]$Picture, [switch]$Details)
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
if ($Details) {
  try {
    Add-Type -AssemblyName UIAutomationClient, UIAutomationTypes
    $folder = (New-Object -ComObject Shell.Application).Namespace((Split-Path $Program))
    $folder.ParseName((Split-Path $Program -Leaf)).InvokeVerb('properties')
    $any = [System.Windows.Automation.Condition]::TrueCondition
    # Windows itself may show a message called "System Properties".
    $name = (Split-Path $Program -LeafBase) + '* Properties'
    $end = (Get-Date).AddSeconds(20)
    do {
      Start-Sleep -Milliseconds 500
      $window = [System.Windows.Automation.AutomationElement]::RootElement.FindAll('Children', $any) |
        Where-Object { $_.Current.Name -like $name } | Select-Object -First 1
    } while (!$window -and (Get-Date) -lt $end)
    $window.GetCurrentPattern([System.Windows.Automation.TransformPattern]::Pattern).Move(560, 60)
    # Go through the tabs until the page called "Details" is the visible one.
    $user = Add-Type -PassThru -Namespace Native -Name User -MemberDefinition @'
[DllImport("user32.dll")]
public static extern IntPtr SendMessage(IntPtr window, int message, IntPtr w, IntPtr l);
[DllImport("user32.dll", CharSet = CharSet.Unicode)]
public static extern IntPtr FindWindowEx(IntPtr parent, IntPtr after, string kind, string title);
[DllImport("user32.dll")]
public static extern bool IsWindowVisible(IntPtr window);
'@
    $sheet = [IntPtr]$window.Current.NativeWindowHandle
    $selectPage = 0x465 # PSM_SETCURSEL
    foreach ($index in 0..9) {
      [void]$user::SendMessage($sheet, $selectPage, $index, 0)
      Start-Sleep -Milliseconds 300
      $page = $user::FindWindowEx($sheet, 0, '#32770', 'Details')
      $shown = $page -ne [IntPtr]::Zero -and $user::IsWindowVisible($page)
      if ($shown) { break }
    }
    if (!$shown) { throw 'none of the pages is called "Details"' }
  } catch {
    # The picture is for people. The details themselves are checked elsewhere.
    Write-Warning "No Details tab in the picture: $_"
  }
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
