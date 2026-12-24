<#
.SYNOPSIS
    Installiert den Nexus-OS-Look für Windows oder macht ihn rückgängig.
.DESCRIPTION
    Ändert nur Einstellungen des angemeldeten Benutzers (HKEY_CURRENT_USER) und
    Dateien in seinem Profil. Braucht keine Administratorrechte, lädt nichts
    herunter und fasst weder Systemdateien noch die Anmeldung an.

    Vor der ersten Änderung eines Werts wird das Original in
    %LOCALAPPDATA%\NexusReskin\backup\state.json gesichert.
.PARAMETER Action
    Install oder Uninstall.
.PARAMETER Mode
    Dark oder Light.
.PARAMETER Skip
    Bereiche, die unverändert bleiben sollen, durch Komma getrennt: Colors, Wallpaper,
    LockScreen, Cursors, Icons, Fonts, Taskbar, Terminal.
#>
[CmdletBinding()]
param(
    [ValidateSet('Install', 'Uninstall')][string]$Action = 'Install',
    [ValidateSet('Dark', 'Light')][string]$Mode = 'Dark',
    [string]$Skip = ''
)

$ErrorActionPreference = 'Stop'
Set-StrictMode -Version 2.0

$Kit = Split-Path -Parent $PSScriptRoot
$Root = Join-Path $env:LOCALAPPDATA 'NexusReskin'
$BackupDir = Join-Path $Root 'backup'
$StateFile = Join-Path $BackupDir 'state.json'
$TerminalDir = Join-Path $env:LOCALAPPDATA 'Microsoft\Windows Terminal\Fragments\NexusReskin'
$FontDir = Join-Path $env:LOCALAPPDATA 'Microsoft\Windows\Fonts'
$FontKey = 'Software\Microsoft\Windows NT\CurrentVersion\Fonts'
$Themes = 'Software\Microsoft\Windows\CurrentVersion\Themes'
$Explorer = 'Software\Microsoft\Windows\CurrentVersion\Explorer'
$Delivery = 'Software\Microsoft\Windows\CurrentVersion\ContentDeliveryManager'
$script:Problems = 0

# Farben aus desktop/nexus-ui. Windows nimmt im dunklen Modus die Stufe "Light2"
# und im hellen Modus "Dark1" als sichtbare Akzentfarbe. Genau dort stehen die
# beiden Akzente von Nexus OS, #56cfc4 und #0b6e69.
$AccentRamp = '#a9e8e1', '#56cfc4', '#35a59c', '#1f8a83', '#0b6e69', '#0c454e', '#06201e', '#56cfc4'
$TitleBars = @{
    Dark  = @{ Active = '#0f1416'; Inactive = '#182023' }
    Light = @{ Active = '#f3f5f6'; Inactive = '#ffffff' }
}
# Glas nach docs/DESIGN_SYSTEM.md: über fremden Fenstern mindestens 78 % Tönung (C7).
$GlassColors = @{
    Dark  = @{ GLASS = '#C7202E3A'; SOLID = '#182023'; RIM_LIGHT = '#99E6FFFB'; RIM_SOFT = '#26E6FFFB'; FIELD = '#990F1416'; ACCENT = '#56CFC4'; MUTED = '#A5B3B9' }
    Light = @{ GLASS = '#C7FFFFFF'; SOLID = '#FFFFFF'; RIM_LIGHT = '#E6FFFFFF'; RIM_SOFT = '#66D5DCDF'; FIELD = '#99F3F5F6'; ACCENT = '#0B6E69'; MUTED = '#4D5B61' }
}

function Write-Step([string]$Text) { Write-Host "  - $Text" }
function Write-Problem([string]$Text) { $script:Problems++; Write-Warning $Text }

# --- Sicherung ---------------------------------------------------------------

function New-State {
    [pscustomobject]@{ version = 1; created = (Get-Date).ToString('s'); values = @(); keys = @(); files = @(); wallpaper = $null; lockscreen = $null }
}

function Read-State {
    if (Test-Path -LiteralPath $StateFile) {
        return [IO.File]::ReadAllText($StateFile) | ConvertFrom-Json
    }
    return $null
}

function Save-State {
    # Erst vollständig daneben schreiben, dann tauschen: Ein Abbruch lässt die alte Sicherung heil.
    $temporary = "$StateFile.new"
    [IO.File]::WriteAllText($temporary, ($script:State | ConvertTo-Json -Depth 6))
    Move-Item -LiteralPath $temporary -Destination $StateFile -Force
}

function Get-UserValue([string]$Key, [string]$Name) {
    $handle = [Microsoft.Win32.Registry]::CurrentUser.OpenSubKey($Key)
    if ($null -eq $handle) { return $null }
    try { return $handle.GetValue($Name, $null, 'DoNotExpandEnvironmentNames') } finally { $handle.Close() }
}

function Backup-UserValue([string]$Key, [string]$Name) {
    foreach ($entry in $script:State.values) {
        if ($entry.key -eq $Key -and $entry.name -eq $Name) { return }
    }
    $record = [pscustomobject]@{ key = $Key; name = $Name; exists = $false; kind = $null; data = $null }
    $handle = [Microsoft.Win32.Registry]::CurrentUser.OpenSubKey($Key)
    if ($null -ne $handle) {
        try {
            $data = $handle.GetValue($Name, $null, 'DoNotExpandEnvironmentNames')
            if ($null -ne $data) {
                $record.exists = $true
                $record.kind = $handle.GetValueKind($Name).ToString()
                $record.data = if ($record.kind -eq 'Binary') { [Convert]::ToBase64String($data) } else { $data }
            }
        } finally { $handle.Close() }
    }
    # Schlüssel, die es noch nicht gab, werden beim Entfernen wieder gelöscht.
    $part = $Key
    while ($part) {
        $handle = [Microsoft.Win32.Registry]::CurrentUser.OpenSubKey($part)
        if ($null -ne $handle) { $handle.Close(); break }
        if ($script:State.keys -notcontains $part) { $script:State.keys = @($script:State.keys) + $part }
        $part = Split-Path -Parent $part
    }
    $script:State.values = @($script:State.values) + $record
    Save-State
}

function Write-UserValue([string]$Key, [string]$Name, $Data, [string]$Kind) {
    $handle = [Microsoft.Win32.Registry]::CurrentUser.CreateSubKey($Key)
    try { $handle.SetValue($Name, $Data, [Microsoft.Win32.RegistryValueKind]$Kind) } finally { $handle.Close() }
}

function Set-UserValue([string]$Key, [string]$Name, $Data, [string]$Kind = 'DWord') {
    Backup-UserValue $Key $Name
    Write-UserValue $Key $Name $Data $Kind
}

function Restore-UserValue($Record) {
    if ($Record.exists) {
        $data = switch ($Record.kind) {
            'Binary' { , [Convert]::FromBase64String($Record.data) }
            'DWord' { [int]$Record.data }
            'QWord' { [long]$Record.data }
            'MultiString' { , [string[]]$Record.data }
            default { [string]$Record.data }
        }
        Write-UserValue $Record.key $Record.name $data $Record.kind
        return
    }
    $handle = [Microsoft.Win32.Registry]::CurrentUser.OpenSubKey($Record.key, $true)
    if ($null -ne $handle) {
        try { $handle.DeleteValue($Record.name, $false) } finally { $handle.Close() }
    }
}

# --- Windows-Schnittstellen ----------------------------------------------------

function Import-Native {
    if ('NexusReskin.Native' -as [type]) { return }
    Add-Type -TypeDefinition @'
using System;
using System.Collections.Generic;
using System.Runtime.InteropServices;
namespace NexusReskin {
    [ComImport, Guid("B92B56A9-8B55-4E14-9A89-0199BBB6F93B"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
    interface IDesktopWallpaper {
        void SetWallpaper([MarshalAs(UnmanagedType.LPWStr)] string monitor, [MarshalAs(UnmanagedType.LPWStr)] string file);
        [return: MarshalAs(UnmanagedType.LPWStr)] string GetWallpaper([MarshalAs(UnmanagedType.LPWStr)] string monitor);
        [return: MarshalAs(UnmanagedType.LPWStr)] string GetMonitorDevicePathAt(uint index);
        uint GetMonitorDevicePathCount();
        void GetMonitorRECT([MarshalAs(UnmanagedType.LPWStr)] string monitor, IntPtr rect);
        void SetBackgroundColor(uint color);
        uint GetBackgroundColor();
        void SetPosition(int position);
        int GetPosition();
    }
    [ComImport, Guid("C2CF3110-460E-4FC1-B9D0-8A1C0C9CC4BD")] class DesktopWallpaper { }

    public static class Native {
        [DllImport("user32.dll", CharSet = CharSet.Unicode, SetLastError = true)]
        static extern bool SystemParametersInfo(uint action, uint param, string text, uint flags);
        [DllImport("user32.dll", CharSet = CharSet.Unicode)]
        static extern IntPtr SendMessageTimeout(IntPtr window, uint message, IntPtr w, string l, uint flags, uint timeout, out IntPtr result);
        [DllImport("user32.dll")]
        static extern bool SetSysColors(int count, int[] elements, int[] colors);
        [DllImport("shell32.dll")]
        static extern void SHChangeNotify(int id, uint flags, IntPtr a, IntPtr b);
        [DllImport("gdi32.dll", CharSet = CharSet.Unicode)]
        public static extern int AddFontResource(string file);
        [DllImport("gdi32.dll", CharSet = CharSet.Unicode)]
        public static extern bool RemoveFontResource(string file);

        static IDesktopWallpaper Desktop() { return (IDesktopWallpaper)new DesktopWallpaper(); }
        public static int GetPosition() { return Desktop().GetPosition(); }
        public static string[][] GetWallpapers() {
            var desktop = Desktop();
            var found = new List<string[]>();
            for (uint i = 0; i < desktop.GetMonitorDevicePathCount(); i++) {
                string monitor = desktop.GetMonitorDevicePathAt(i);
                if (String.IsNullOrEmpty(monitor)) continue;
                try { found.Add(new[] { monitor, desktop.GetWallpaper(monitor) }); } catch (COMException) { }
            }
            return found.ToArray();
        }
        public static void SetWallpaper(string monitor, string file) { Desktop().SetWallpaper(monitor, file); }
        public static void SetPosition(int position) { Desktop().SetPosition(position); }
        public static void SetWallpaperSimple(string file) { SystemParametersInfo(0x14, 0, file, 3); }
        public static void ReloadCursors() { SystemParametersInfo(0x57, 0, null, 2); }
        public static void SetColors(int[] elements, int[] colors) { SetSysColors(elements.Length, elements, colors); }
        public static void Announce() {
            IntPtr result;
            foreach (var area in new[] { "ImmersiveColorSet", "WindowMetrics", "TraySettings" })
                SendMessageTimeout((IntPtr)0xffff, 0x1a, IntPtr.Zero, area, 2, 1000, out result);
            SHChangeNotify(0x08000000, 0, IntPtr.Zero, IntPtr.Zero);
        }
        public static void AnnounceFonts() {
            IntPtr result;
            SendMessageTimeout((IntPtr)0xffff, 0x1d, IntPtr.Zero, null, 2, 1000, out result);
        }
    }
}
'@
}

function Wait-Async($Operation, [type]$ResultType) {
    # Windows PowerShell kann auf WinRT-Aufrufe nur über diesen Umweg warten.
    $isAction = $null -eq $ResultType
    $interface = if ($isAction) { 'IAsyncAction' } else { 'IAsyncOperation`1' }
    $method = [System.WindowsRuntimeSystemExtensions].GetMethods() | Where-Object {
        $_.Name -eq 'AsTask' -and $_.GetParameters().Count -eq 1 -and $_.GetParameters()[0].ParameterType.Name -eq $interface
    } | Select-Object -First 1
    if (-not $isAction) { $method = $method.MakeGenericMethod($ResultType) }
    $task = $method.Invoke($null, @($Operation))
    if (-not $task.Wait(20000)) { throw 'Zeitüberschreitung beim Sperrbildschirm.' }
    if (-not $isAction) { return $task.Result }
}

function Set-LockScreenImage([string]$File) {
    Add-Type -AssemblyName System.Runtime.WindowsRuntime
    $null = [Windows.System.UserProfile.LockScreen, Windows.System.UserProfile, ContentType = WindowsRuntime]
    $null = [Windows.Storage.StorageFile, Windows.Storage, ContentType = WindowsRuntime]
    $image = Wait-Async ([Windows.Storage.StorageFile]::GetFileFromPathAsync($File)) ([Windows.Storage.StorageFile])
    Wait-Async ([Windows.System.UserProfile.LockScreen]::SetImageFileAsync($image)) $null
}

function Backup-LockScreen {
    if ($null -ne $script:State.lockscreen) { return }
    foreach ($name in 'RotatingLockScreenEnabled', 'RotatingLockScreenOverlayEnabled', 'SubscribedContent-338387Enabled') {
        Backup-UserValue $Delivery $name
    }
    Add-Type -AssemblyName System.Runtime.WindowsRuntime
    $null = [Windows.System.UserProfile.LockScreen, Windows.System.UserProfile, ContentType = WindowsRuntime]
    $copy = $null
    $stream = [Windows.System.UserProfile.LockScreen]::GetImageStream()
    if ($null -ne $stream) {
        $copy = Join-Path $BackupDir 'lockscreen-original.jpg'
        $reader = [System.IO.WindowsRuntimeStreamExtensions]::AsStreamForRead($stream.GetInputStreamAt(0))
        $target = [IO.File]::Create($copy)
        try { $reader.CopyTo($target) } finally { $target.Close(); $reader.Dispose() }
        if ((Get-Item -LiteralPath $copy).Length -eq 0) { $copy = $null }
    }
    if ($null -eq $copy) { throw 'Das bisherige Sperrbild ließ sich nicht sichern.' }
    $script:State.lockscreen = [pscustomobject]@{ file = $copy }
    Save-State
}

# --- Farben umrechnen ----------------------------------------------------------

function ConvertTo-Bytes([string]$Hex) {
    , [byte[]](1, 3, 5 | ForEach-Object { [Convert]::ToByte($Hex.Substring($_, 2), 16) })
}

# Windows speichert Akzentfarben teils als AABBGGRR, teils als AARRGGBB.
function ConvertTo-Abgr([string]$Hex) {
    $rgb = ConvertTo-Bytes $Hex
    [BitConverter]::ToInt32([byte[]]($rgb[0], $rgb[1], $rgb[2], 255), 0)
}

function ConvertTo-Argb([string]$Hex, [byte]$Alpha) {
    $rgb = ConvertTo-Bytes $Hex
    [BitConverter]::ToInt32([byte[]]($rgb[2], $rgb[1], $rgb[0], $Alpha), 0)
}

function Update-SystemColors {
    # Überträgt die klassischen Farben aus der Registry sofort in die laufende Sitzung.
    $elements = @{ Hilight = 13; HilightText = 14; HotTrackingColor = 26; MenuHilight = 29 }
    $ids = @(); $colors = @()
    foreach ($name in $elements.Keys) {
        $text = Get-UserValue 'Control Panel\Colors' $name
        if ("$text" -match '^(\d+) (\d+) (\d+)$') {
            $ids += $elements[$name]
            $colors += [int]$Matches[1] + 256 * [int]$Matches[2] + 65536 * [int]$Matches[3]
        }
    }
    if ($ids.Count) { [NexusReskin.Native]::SetColors([int[]]$ids, [int[]]$colors) }
}

# --- Bereiche ------------------------------------------------------------------

function Install-Colors {
    $light = [int]($Mode -eq 'Light')
    Set-UserValue "$Themes\Personalize" 'AppsUseLightTheme' $light
    Set-UserValue "$Themes\Personalize" 'SystemUsesLightTheme' $light
    Set-UserValue "$Themes\Personalize" 'EnableTransparency' 1
    Set-UserValue "$Themes\Personalize" 'ColorPrevalence' 0
    Set-UserValue 'Control Panel\Desktop' 'AutoColorization' 0

    $palette = [byte[]]($AccentRamp | ForEach-Object { (ConvertTo-Bytes $_) + [byte]255 })
    $palette[31] = 0
    Set-UserValue "$Explorer\Accent" 'AccentPalette' $palette 'Binary'
    Set-UserValue "$Explorer\Accent" 'AccentColorMenu' (ConvertTo-Abgr $AccentRamp[3])
    Set-UserValue "$Explorer\Accent" 'StartColorMenu' (ConvertTo-Abgr $AccentRamp[4])

    # Titelzeilen tragen die Hintergrundfarbe, nicht den Akzent, wie in den Farbschemata von Nexus OS.
    $dwm = 'Software\Microsoft\Windows\DWM'
    Set-UserValue $dwm 'ColorPrevalence' 1
    Set-UserValue $dwm 'AccentColor' (ConvertTo-Abgr $TitleBars[$Mode].Active)
    Set-UserValue $dwm 'AccentColorInactive' (ConvertTo-Abgr $TitleBars[$Mode].Inactive)
    Set-UserValue $dwm 'ColorizationColor' (ConvertTo-Argb $AccentRamp[3] 0xc4)
    Set-UserValue $dwm 'ColorizationAfterglow' (ConvertTo-Argb $AccentRamp[3] 0xc4)

    foreach ($name in 'Hilight', 'MenuHilight', 'HotTrackingColor') {
        Set-UserValue 'Control Panel\Colors' $name '11 110 105' 'String'
    }
    Set-UserValue 'Control Panel\Colors' 'HilightText' '255 255 255' 'String'
    Update-SystemColors
}

function Install-Wallpaper {
    $desktop = 'Control Panel\Desktop'
    foreach ($name in 'WallPaper', 'WallpaperStyle', 'TileWallpaper') { Backup-UserValue $desktop $name }
    Backup-UserValue "$Explorer\Wallpapers" 'BackgroundType'
    if ($null -eq $script:State.wallpaper) {
        $copy = $null
        $transcoded = Join-Path $env:APPDATA 'Microsoft\Windows\Themes\TranscodedWallpaper'
        if (Test-Path -LiteralPath $transcoded) {
            $copy = Join-Path $BackupDir 'wallpaper-original.jpg'
            Copy-Item -LiteralPath $transcoded -Destination $copy -Force
        }
        $monitors = @(); $position = 4
        try {
            $position = [NexusReskin.Native]::GetPosition()
            $monitors = @([NexusReskin.Native]::GetWallpapers() | ForEach-Object { [pscustomobject]@{ id = $_[0]; file = $_[1] } })
        } catch { Write-Verbose "Hintergrund je Monitor nicht lesbar: $_" }
        $script:State.wallpaper = [pscustomobject]@{ copy = $copy; position = $position; monitors = $monitors }
        Save-State
    }
    $file = Join-Path $Root "assets\wallpapers\nexus-$($Mode.ToLower()).png"
    Write-UserValue $desktop 'WallpaperStyle' '10' 'String'
    Write-UserValue $desktop 'TileWallpaper' '0' 'String'
    [NexusReskin.Native]::SetWallpaperSimple($file)
}

function Restore-Wallpaper {
    $saved = $script:State.wallpaper
    if ($null -eq $saved) { return }
    $original = Get-UserValue 'Control Panel\Desktop' 'WallPaper'
    if ($original -and -not (Test-Path -LiteralPath $original)) {
        $original = $null
        if ($saved.copy -and (Test-Path -LiteralPath $saved.copy)) {
            # Das Original ist verschoben oder gelöscht. Die Kopie muss das Aufräumen überleben.
            $original = Join-Path ([Environment]::GetFolderPath('MyPictures')) 'Hintergrund vor Nexus.jpg'
            Copy-Item -LiteralPath $saved.copy -Destination $original -Force
        }
    }
    [NexusReskin.Native]::SetWallpaperSimple("$original")
    try {
        $files = @($saved.monitors | ForEach-Object { $_.file } | Select-Object -Unique)
        if ($files.Count -gt 1) {
            foreach ($monitor in $saved.monitors) {
                if ($monitor.file -and (Test-Path -LiteralPath $monitor.file)) { [NexusReskin.Native]::SetWallpaper($monitor.id, $monitor.file) }
            }
        }
        [NexusReskin.Native]::SetPosition([int]$saved.position)
    } catch { Write-Verbose "Hintergrund je Monitor nicht setzbar: $_" }
}

function Install-LockScreen {
    Backup-LockScreen
    Set-LockScreenImage (Join-Path $Root "assets\wallpapers\nexus-lockscreen-$($Mode.ToLower()).png")
}

function Install-Cursors {
    $files = [ordered]@{
        Arrow = 'arrow.cur'; Help = 'help.cur'; AppStarting = 'working.ani'; Wait = 'busy.ani'; Crosshair = 'crosshair.cur'
        IBeam = 'ibeam.cur'; NWPen = 'pen.cur'; No = 'no.cur'; SizeNS = 'size-ns.cur'; SizeWE = 'size-we.cur'
        SizeNWSE = 'size-nwse.cur'; SizeNESW = 'size-nesw.cur'; SizeAll = 'size-all.cur'; UpArrow = 'up.cur'
        Hand = 'hand.cur'; Pin = 'pin.cur'; Person = 'person.cur'
    }
    $key = 'Control Panel\Cursors'
    $paths = @()
    foreach ($role in $files.Keys) {
        $path = Join-Path $Root "assets\cursors\nexus-$($files[$role])"
        $paths += $path
        Set-UserValue $key $role $path 'ExpandString'
    }
    Set-UserValue $key '' 'NEXUS' 'String'
    Set-UserValue $key 'Scheme Source' 1
    Set-UserValue "$key\Schemes" 'NEXUS' ($paths -join ',') 'ExpandString'
    [NexusReskin.Native]::ReloadCursors()
}

function Install-Icons {
    $icons = Join-Path $Root 'assets\icons'
    $clsid = "$Explorer\CLSID"
    Set-UserValue "$clsid\{20D04FE0-3AEA-1069-A2D8-08002B30309D}\DefaultIcon" '' "$icons\this-pc.ico,0" 'ExpandString'
    Set-UserValue "$clsid\{59031A47-3F72-44A7-89C5-5595FE6B30EE}\DefaultIcon" '' "$icons\user-folder.ico,0" 'ExpandString'
    Set-UserValue "$clsid\{F02C1A0D-BE21-4350-88B0-7367FC96EF3C}\DefaultIcon" '' "$icons\network.ico,0" 'ExpandString'
    $bin = "$clsid\{645FF040-5081-101B-9F08-00AA002F954E}\DefaultIcon"
    # Windows schreibt hier selbst den aktuellen Zustand hinein. "Leer" ist ein sicherer Anfang.
    Set-UserValue $bin '' "$icons\recycle-empty.ico,0" 'ExpandString'
    Set-UserValue $bin 'empty' "$icons\recycle-empty.ico,0" 'ExpandString'
    Set-UserValue $bin 'full' "$icons\recycle-full.ico,0" 'ExpandString'
    Set-UserValue 'Software\Classes\Directory\DefaultIcon' '' "$icons\folder.ico,0" 'ExpandString'
}

function Test-InterInstalled {
    # Nicht mitgezählt wird, was dieser Reskin selbst eingetragen hat.
    foreach ($hive in [Microsoft.Win32.Registry]::LocalMachine, [Microsoft.Win32.Registry]::CurrentUser) {
        $handle = $hive.OpenSubKey($FontKey)
        if ($null -eq $handle) { continue }
        try {
            foreach ($name in $handle.GetValueNames()) {
                if ($name -match '^Inter( Regular)? \(' -and "$($handle.GetValue($name))" -notlike '*NexusReskin-Inter*') { return $true }
            }
        } finally { $handle.Close() }
    }
    return $false
}

function Install-Fonts {
    if (-not (Test-InterInstalled)) {
        $null = New-Item -ItemType Directory -Path $FontDir -Force
        $styles = [ordered]@{ 'Inter (OpenType)' = 'Regular'; 'Inter Italic (OpenType)' = 'Italic'; 'Inter Bold (OpenType)' = 'Bold'; 'Inter Bold Italic (OpenType)' = 'BoldItalic' }
        foreach ($name in $styles.Keys) {
            $target = Join-Path $FontDir "NexusReskin-Inter-$($styles[$name]).otf"
            if (-not (Test-Path -LiteralPath $target)) {
                $script:State.files = @($script:State.files) + $target
                Save-State
                Copy-Item -LiteralPath (Join-Path $Root "assets\fonts\Inter-$($styles[$name]).otf") -Destination $target
            }
            Set-UserValue $FontKey $name $target 'String'
            $null = [NexusReskin.Native]::AddFontResource($target)
        }
        [NexusReskin.Native]::AnnounceFonts()
    }
    # LOGFONTW: 28 Byte Größe und Stil, danach 64 Byte Name. Nur der Name wird ersetzt.
    $face = New-Object byte[] 64
    $text = [Text.Encoding]::Unicode.GetBytes('Inter')
    [Array]::Copy($text, $face, $text.Length)
    $metrics = 'Control Panel\Desktop\WindowMetrics'
    foreach ($name in 'CaptionFont', 'SmCaptionFont', 'MenuFont', 'StatusFont', 'MessageFont', 'IconFont') {
        $data = Get-UserValue $metrics $name
        if ($data -isnot [byte[]] -or $data.Length -ne 92) { continue }
        $changed = [byte[]]$data.Clone()
        [Array]::Copy($face, 0, $changed, 28, 64)
        Set-UserValue $metrics $name $changed 'Binary'
    }
}

function Install-Taskbar {
    # Zentriert, wie das Dock von Nexus OS.
    Set-UserValue "$Explorer\Advanced" 'TaskbarAl' 1
}

function Install-Terminal {
    $null = New-Item -ItemType Directory -Path $TerminalDir -Force
    Copy-Item -LiteralPath (Join-Path $Kit 'terminal\nexus.json') -Destination $TerminalDir -Force
}

# --- Ablauf --------------------------------------------------------------------

function Copy-Kit {
    # Die Kopie im Profil macht den Reskin unabhängig vom heruntergeladenen Ordner.
    $null = New-Item -ItemType Directory -Path $BackupDir -Force
    if ($Kit -ne $Root) {
        foreach ($folder in 'assets', 'scripts', 'terminal', 'windhawk') {
            Copy-Item -LiteralPath (Join-Path $Kit $folder) -Destination $Root -Recurse -Force
        }
        Copy-Item -LiteralPath (Join-Path $Kit 'Rueckgaengig.cmd') -Destination $Root -Force
    }
    # Aus den Vorlagen entstehen Windhawk-Einstellungen mit den Farben des gewählten Modus.
    $values = $GlassColors[$Mode] + @{ NEXUS = $Root }
    foreach ($file in Get-ChildItem -LiteralPath (Join-Path $Root 'windhawk\vorlagen') -Filter '*.yaml') {
        $text = [IO.File]::ReadAllText($file.FullName)
        foreach ($name in $values.Keys) { $text = $text.Replace("%$name%", $values[$name]) }
        [IO.File]::WriteAllText((Join-Path $Root "windhawk\$($file.Name)"), $text)
    }
}

function Install-Reskin {
    $contrast = [int]"0$(Get-UserValue 'Control Panel\Accessibility\HighContrast' 'Flags')"
    if ($contrast -band 1) {
        throw 'Ein Kontrastdesign ist aktiv. Der Reskin würde es stören. Schalte es zuerst unter Einstellungen > Barrierefreiheit aus.'
    }
    Copy-Kit
    $script:State = Read-State
    if ($null -eq $script:State) { $script:State = New-State; Save-State }

    $areas = [ordered]@{
        Colors = 'Farben, Akzent und Titelzeilen'; Wallpaper = 'Desktop-Hintergrund'; LockScreen = 'Sperrbildschirm'; Cursors = 'Mauszeiger'
        Icons = 'Desktop- und Ordnersymbole'; Fonts = 'Schrift Inter'; Taskbar = 'Taskleiste zentriert'; Terminal = 'Farbschemata für Windows Terminal'
    }
    $skipped = @($Skip -split '[,; ]+' | Where-Object { $_ })
    foreach ($name in $skipped) { if (-not $areas.Contains($name)) { throw "Unbekannter Bereich: $name. Möglich sind: $($areas.Keys -join ', ')" } }
    foreach ($area in $areas.Keys) {
        if ($skipped -contains $area) { Write-Step "$($areas[$area]): übersprungen"; continue }
        try {
            & "Install-$area"
            Write-Step "$($areas[$area]): fertig"
        } catch {
            Write-Problem "$($areas[$area]): nicht geändert. $($_.Exception.Message)"
        }
    }
    [NexusReskin.Native]::Announce()
    Write-Host ''
    Write-Host 'Fertig. Melde dich einmal ab und wieder an, damit Schrift, Symbole und Titelzeilen überall stimmen.'
    Write-Host "Rückgängig machen: $Root\Rueckgaengig.cmd"
}

function Uninstall-Reskin {
    $script:State = Read-State
    if ($null -eq $script:State) { Write-Host 'Der Reskin ist nicht installiert. Es gibt nichts zurückzusetzen.'; return }

    foreach ($record in $script:State.values) {
        try { Restore-UserValue $record } catch { Write-Problem "$($record.key)\$($record.name): $($_.Exception.Message)" }
    }
    Write-Step 'Einstellungen: zurückgesetzt'

    try {
        Restore-Wallpaper
        # Der Wechsel des Bilds stellt die Art auf "Bild". Diashow und Blickpunkt brauchen den alten Wert.
        foreach ($record in $script:State.values) { if ($record.key -eq "$Explorer\Wallpapers") { Restore-UserValue $record } }
        Write-Step 'Desktop-Hintergrund: zurückgesetzt'
    } catch { Write-Problem "Desktop-Hintergrund: $($_.Exception.Message)" }

    if ($null -ne $script:State.lockscreen) {
        try {
            Set-LockScreenImage $script:State.lockscreen.file
            foreach ($record in $script:State.values) { if ($record.key -eq $Delivery) { Restore-UserValue $record } }
            Write-Step 'Sperrbildschirm: zurückgesetzt'
        } catch { Write-Problem "Sperrbildschirm: $($_.Exception.Message)" }
    }

    foreach ($file in $script:State.files) {
        $null = [NexusReskin.Native]::RemoveFontResource($file)
        try { if (Test-Path -LiteralPath $file) { Remove-Item -LiteralPath $file -Force } }
        catch { Write-Host "  - $file ist noch in Benutzung und kann nach dem nächsten Anmelden gelöscht werden." }
    }
    # Nur Schlüssel löschen, die der Reskin angelegt hat und die leer sind. Tiefe zuerst.
    foreach ($key in ($script:State.keys | Sort-Object Length -Descending)) {
        $handle = [Microsoft.Win32.Registry]::CurrentUser.OpenSubKey($key)
        if ($null -eq $handle) { continue }
        $empty = $handle.ValueCount -eq 0 -and $handle.SubKeyCount -eq 0
        $handle.Close()
        if ($empty) { [Microsoft.Win32.Registry]::CurrentUser.DeleteSubKey($key, $false) }
    }
    if (Test-Path -LiteralPath $TerminalDir) { Remove-Item -LiteralPath $TerminalDir -Recurse -Force }

    Update-SystemColors
    [NexusReskin.Native]::ReloadCursors()
    [NexusReskin.Native]::AnnounceFonts()
    [NexusReskin.Native]::Announce()

    Write-Host ''
    if ($script:Problems) {
        Write-Host "Einiges ließ sich nicht zurücksetzen. Die Sicherung bleibt deshalb in $BackupDir liegen."
        return
    }
    Set-Location $env:TEMP
    Remove-Item -LiteralPath $Root -Recurse -Force
    Write-Host 'Der Reskin ist entfernt. Melde dich einmal ab und wieder an.'
}

if ($PSVersionTable.PSEdition -ne 'Desktop') {
    throw 'Bitte mit Windows PowerShell 5.1 (powershell.exe) starten, am einfachsten über Installieren.cmd oder Rueckgaengig.cmd.'
}
Import-Native
if ($Action -eq 'Install') {
    Write-Host "Nexus-Reskin wird installiert ($Mode) ..."
    Install-Reskin
} else {
    Write-Host 'Nexus-Reskin wird entfernt ...'
    Uninstall-Reskin
}
exit [int]($script:Problems -gt 0)
