<#
    Prüft auf einem echten Windows: installieren, Modus wechseln, entfernen.
    Danach müssen alle Einstellungen so sein wie vorher.
    Verändert das angemeldete Profil und ist nur für Wegwerfsysteme gedacht.
#>
param([string]$Screenshots = '')
$ErrorActionPreference = 'Stop'
$script = Join-Path (Split-Path -Parent $PSScriptRoot) 'scripts\nexus-reskin.ps1'
$root = Join-Path $env:LOCALAPPDATA 'NexusReskin'
$keys = 'Control Panel\Cursors', 'Control Panel\Colors', 'Control Panel\Desktop\WindowMetrics',
    'Software\Microsoft\Windows\DWM', 'Software\Microsoft\Windows\CurrentVersion\Themes\Personalize',
    'Software\Microsoft\Windows\CurrentVersion\Explorer\Accent', 'Software\Microsoft\Windows\CurrentVersion\Explorer\CLSID',
    'Software\Classes\Directory', 'Software\Microsoft\Windows NT\CurrentVersion\Fonts'
$single = @(
    @('Control Panel\Desktop', 'WallPaper'), @('Control Panel\Desktop', 'WallpaperStyle'), @('Control Panel\Desktop', 'TileWallpaper'),
    @('Control Panel\Desktop', 'AutoColorization'), @('Software\Microsoft\Windows\CurrentVersion\Explorer\Advanced', 'TaskbarAl')
)
$failures = 0

function Assert($Condition, [string]$Text) {
    if ($Condition) { Write-Host "PASS  $Text" } else { Write-Host "FAIL  $Text"; $script:failures++ }
}

function Read-Key([string]$Path, [Collections.Specialized.OrderedDictionary]$Into) {
    $handle = [Microsoft.Win32.Registry]::CurrentUser.OpenSubKey($Path)
    if ($null -eq $handle) { return }
    $Into["$Path\"] = 'key'
    foreach ($name in ($handle.GetValueNames() | Sort-Object)) {
        $value = $handle.GetValue($name, $null, 'DoNotExpandEnvironmentNames')
        $Into["$Path\:$name"] = "$($handle.GetValueKind($name)) $(@($value) -join ' ')"
    }
    foreach ($child in ($handle.GetSubKeyNames() | Sort-Object)) { Read-Key "$Path\$child" $Into }
    $handle.Close()
}

function Get-Snapshot {
    $all = New-Object Collections.Specialized.OrderedDictionary
    foreach ($key in $keys) { Read-Key $key $all }
    foreach ($pair in $single) {
        $handle = [Microsoft.Win32.Registry]::CurrentUser.OpenSubKey($pair[0])
        $all["$($pair[0])\:$($pair[1])"] = "$($handle.GetValue($pair[1], '<fehlt>', 'DoNotExpandEnvironmentNames'))"
        $handle.Close()
    }
    return $all
}

function Invoke-Reskin([string[]]$Arguments) {
    & "$env:SystemRoot\System32\WindowsPowerShell\v1.0\powershell.exe" -NoProfile -ExecutionPolicy Bypass -File $script @Arguments | Out-Host
    return $LASTEXITCODE
}

function Save-Screen([string]$Name) {
    if (-not $Screenshots) { return }
    Add-Type -AssemblyName System.Windows.Forms, System.Drawing
    $null = New-Item -ItemType Directory -Path $Screenshots -Force
    $area = [Windows.Forms.SystemInformation]::VirtualScreen
    $picture = New-Object Drawing.Bitmap $area.Width, $area.Height
    $graphics = [Drawing.Graphics]::FromImage($picture)
    $graphics.CopyFromScreen($area.Location, [Drawing.Point]::Empty, $area.Size)
    $picture.Save((Join-Path $Screenshots "$Name.png"))
}

# Eigene Einstellungen eines Benutzers, die zurückkommen müssen.
$picture = Join-Path $env:PUBLIC 'eigenes Bild.png'
Copy-Item (Join-Path (Split-Path -Parent $PSScriptRoot) 'assets\start\nexus-start.png') $picture -Force
Set-ItemProperty 'HKCU:\Control Panel\Desktop' WallPaper $picture
Set-ItemProperty 'HKCU:\Control Panel\Desktop' WallpaperStyle '6'
Set-ItemProperty 'HKCU:\Control Panel\Cursors' Arrow '%SystemRoot%\cursors\aero_arrow_l.cur' -Type ExpandString
$null = New-Item 'HKCU:\Software\Classes\Directory\shell\eigenes' -Force
New-ItemProperty 'HKCU:\Software\Microsoft\Windows\DWM' AccentColor -Value ([BitConverter]::ToInt32([byte[]](0, 0x78, 0xd7, 0xff), 0)) -PropertyType DWord -Force | Out-Null

$before = Get-Snapshot
Save-Screen '0-vorher'

$code = Invoke-Reskin '-Action', 'Install', '-Mode', 'Dark'
Assert ($code -eq 0) "Installation dunkel meldet Erfolg (Code $code)"
$state = [IO.File]::ReadAllText("$root\backup\state.json")
Assert ((Get-ItemProperty 'HKCU:\Software\Microsoft\Windows\CurrentVersion\Themes\Personalize').AppsUseLightTheme -eq 0) 'Dunkler Modus ist an'
Assert ((Get-ItemProperty 'HKCU:\Control Panel\Desktop').WallPaper -like '*nexus-dark.png') 'Hintergrund ist gesetzt'
Assert ((Get-ItemProperty 'HKCU:\Control Panel\Cursors').Arrow -like '*nexus-arrow.cur') 'Mauszeiger ist gesetzt'
$palette = (Get-ItemProperty 'HKCU:\Software\Microsoft\Windows\CurrentVersion\Explorer\Accent').AccentPalette
Assert ((($palette[4..6] | ForEach-Object { $_.ToString('x2') }) -join '') -eq '56cfc4') 'Akzent im dunklen Modus ist #56cfc4'
Add-Type -AssemblyName System.Drawing, System.Windows.Forms
Assert ((New-Object Drawing.Font 'Inter', 9).Name -eq 'Inter') 'Schrift Inter ist verfügbar'
Assert (-not (Select-String -Path "$root\windhawk\*.yaml" -Pattern '%[A-Z_]+%' -Quiet)) 'Windhawk-Dateien haben keine offenen Platzhalter'

Add-Type -Namespace Test -Name Cursor -MemberDefinition @'
[DllImport("user32.dll", CharSet = CharSet.Unicode, SetLastError = true)]
public static extern IntPtr LoadImage(IntPtr instance, string file, uint type, int width, int height, uint flags);
'@
foreach ($file in Get-ChildItem "$root\assets\cursors") {
    Assert ([Test.Cursor]::LoadImage([IntPtr]::Zero, $file.FullName, 2, 0, 0, 0x10) -ne [IntPtr]::Zero) "Windows lädt $($file.Name)"
}
foreach ($file in Get-ChildItem "$root\assets\icons") {
    foreach ($size in 16, 48, 256) {
        Assert ([Test.Cursor]::LoadImage([IntPtr]::Zero, $file.FullName, 1, $size, $size, 0x10) -ne [IntPtr]::Zero) "Windows lädt $($file.Name) in $size px"
    }
}

if ($Screenshots) {
    Stop-Process -Name explorer -Force -ErrorAction SilentlyContinue
    Start-Sleep 8
    if (-not (Get-Process explorer -ErrorAction SilentlyContinue)) { Start-Process explorer; Start-Sleep 8 }
    Save-Screen '1-dunkel'
    Start-Process explorer 'C:\'
    Start-Sleep 10
    Save-Screen '2-dunkel-explorer'
}

$code = Invoke-Reskin '-Action', 'Install', '-Mode', 'Light', '-Skip', 'LockScreen,Fonts'
Assert ($code -eq 0) "Wechsel zu hell meldet Erfolg (Code $code)"
Assert ((Get-ItemProperty 'HKCU:\Software\Microsoft\Windows\CurrentVersion\Themes\Personalize').AppsUseLightTheme -eq 1) 'Heller Modus ist an'
Assert ([IO.File]::ReadAllText("$root\backup\state.json") -eq $state) 'Die erste Sicherung bleibt beim Wechsel unverändert'
if ($Screenshots) { Start-Sleep 5; Save-Screen '3-hell' }

$code = Invoke-Reskin '-Action', 'Uninstall'
Assert ($code -eq 0) "Entfernen meldet Erfolg (Code $code)"
$after = Get-Snapshot
foreach ($name in (@($before.Keys) + @($after.Keys) | Select-Object -Unique)) {
    if ($before[$name] -ne $after[$name]) { Assert $false "Zurückgesetzt: $name | vorher: $($before[$name]) | nachher: $($after[$name])" }
}
Assert ($before.Count -eq $after.Count) "Alle $($before.Count) geprüften Einträge sind wieder wie vorher"
Assert (-not (Test-Path $root)) 'Der Ordner NexusReskin ist gelöscht'
if ($Screenshots) { Start-Sleep 5; Save-Screen '4-nachher' }

$code = Invoke-Reskin '-Action', 'Uninstall'
Assert ($code -eq 0) 'Zweites Entfernen ist harmlos'

Write-Host "$failures Fehler"
exit [int]($failures -gt 0)
