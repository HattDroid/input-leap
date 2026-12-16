# Removes what InputLeap and Barrier left on this PC. Quantum vKVM is not touched.
# Run in an elevated PowerShell:
#   powershell -ExecutionPolicy Bypass -File scripts\remove-old-inputleap-barrier.ps1          (only lists)
#   powershell -ExecutionPolicy Bypass -File scripts\remove-old-inputleap-barrier.ps1 -Apply   (deletes)
param([switch]$Apply)

$ErrorActionPreference = 'Continue'
$principal = New-Object Security.Principal.WindowsPrincipal([Security.Principal.WindowsIdentity]::GetCurrent())
if (-not $principal.IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)) {
    Write-Host "Run this from an elevated (administrator) PowerShell." -ForegroundColor Red
    exit 1
}
# Quantum vKVM shares this installer ID with InputLeap: its uninstall entry must stay
$QvkvmAppId = '{41036EA6-3F7A-4803-8AE0-46912391EFCC}_is1'
$mode = if ($Apply) { 'DELETING' } else { 'FOUND (run with -Apply to delete)' }
function Report($what) { Write-Host "$mode : $what" }

# 1. services
foreach ($name in 'InputLeap', 'Barrier') {
    if (Get-Service -Name $name -ErrorAction SilentlyContinue) {
        Report "service $name"
        if ($Apply) { Stop-Service -Name $name -Force -ErrorAction SilentlyContinue; sc.exe delete $name | Out-Null }
    }
}

# 2. running programs
foreach ($p in Get-Process -ErrorAction SilentlyContinue | Where-Object { $_.ProcessName -match '^(input-leap[scd]?|barrier[scd]?)$' }) {
    Report "process $($p.ProcessName) ($($p.Id))"
    if ($Apply) { Stop-Process -Id $p.Id -Force -ErrorAction SilentlyContinue }
}

# 3. firewall rules
foreach ($r in Get-NetFirewallRule -ErrorAction SilentlyContinue | Where-Object { $_.DisplayName -match 'InputLeap|Barrier' }) {
    Report "firewall rule '$($r.DisplayName)'"
    if ($Apply) { $r | Remove-NetFirewallRule }
}

# 4. uninstall entries (Barrier's own uninstaller is run; never Quantum vKVM's)
$uninstallRoots = 'HKLM:\SOFTWARE\Microsoft\Windows\CurrentVersion\Uninstall',
                  'HKLM:\SOFTWARE\WOW6432Node\Microsoft\Windows\CurrentVersion\Uninstall',
                  'HKCU:\SOFTWARE\Microsoft\Windows\CurrentVersion\Uninstall'
foreach ($root in $uninstallRoots) {
    foreach ($k in Get-ChildItem $root -ErrorAction SilentlyContinue) {
        if ($k.PSChildName -eq $QvkvmAppId) { continue }
        $name = (Get-ItemProperty $k.PSPath -ErrorAction SilentlyContinue).DisplayName
        if ($name -notmatch '^(InputLeap|Barrier)') { continue }
        Report "installed program '$name' ($($k.PSChildName))"
        if ($Apply) {
            $cmd = (Get-ItemProperty $k.PSPath).UninstallString
            if ($cmd -match '(?i)msiexec(\.exe)?\s.*(\{[0-9A-F-]+\})') {
                # an MSI install: removed by Windows Installer, which would
                # otherwise keep it registered after its entry is deleted
                Start-Process -FilePath msiexec.exe -ArgumentList "/x $($Matches[2]) /qn /norestart" -Wait
            } elseif ($cmd) {
                $exe = ($cmd -replace '^"([^"]+)".*$', '$1')
                if (Test-Path $exe) { Start-Process -FilePath $exe -ArgumentList '/VERYSILENT /SUPPRESSMSGBOXES /NORESTART' -Wait }
            }
            if (Test-Path $k.PSPath) { Remove-Item $k.PSPath -Recurse -Force }
        }
    }
}

# 5. registry settings
foreach ($key in 'HKCU:\Software\InputLeap', 'HKCU:\Software\Debauchee', 'HKCU:\Software\Barrier',
                 'HKLM:\SOFTWARE\InputLeap', 'HKLM:\SOFTWARE\Barrier', 'HKLM:\SOFTWARE\Debauchee',
                 'HKLM:\SOFTWARE\WOW6432Node\InputLeap', 'HKLM:\SOFTWARE\WOW6432Node\Barrier') {
    if (Test-Path $key) {
        Report "registry $key"
        if ($Apply) { Remove-Item $key -Recurse -Force }
    }
}
foreach ($run in 'HKCU:\Software\Microsoft\Windows\CurrentVersion\Run', 'HKLM:\SOFTWARE\Microsoft\Windows\CurrentVersion\Run') {
    $props = Get-ItemProperty $run -ErrorAction SilentlyContinue
    if (-not $props) { continue }
    foreach ($p in $props.PSObject.Properties) {
        if ($p.Name -like 'PS*') { continue }
        if ("$($p.Name) $($p.Value)" -match 'input-leap|InputLeap|barrier') {
            Report "autostart '$($p.Name)' in $run"
            if ($Apply) { Remove-ItemProperty -Path $run -Name $p.Name }
        }
    }
}

# 6. folders (a Program Files folder that holds Quantum vKVM is left alone)
$folders = @(
    "$env:ProgramFiles\InputLeap", "$env:ProgramFiles\Barrier",
    "${env:ProgramFiles(x86)}\InputLeap", "${env:ProgramFiles(x86)}\Barrier",
    "$env:LOCALAPPDATA\InputLeap", "$env:LOCALAPPDATA\Barrier",
    "$env:APPDATA\InputLeap", "$env:APPDATA\Barrier",
    "$env:ProgramData\InputLeap", "$env:ProgramData\Barrier")
foreach ($f in $folders) {
    if (-not (Test-Path $f)) { continue }
    if (Test-Path (Join-Path $f 'qvkvm.exe')) {
        Write-Host "SKIPPED : $f holds Quantum vKVM; reinstall Quantum vKVM to move it, then run this again" -ForegroundColor Yellow
        continue
    }
    Report "folder $f"
    if ($Apply) { Remove-Item $f -Recurse -Force }
}

# 7. shortcuts
$shortcutDirs = "$env:ProgramData\Microsoft\Windows\Start Menu\Programs",
                "$env:APPDATA\Microsoft\Windows\Start Menu\Programs",
                "$env:ProgramData\Microsoft\Windows\Start Menu\Programs\Startup",
                "$env:APPDATA\Microsoft\Windows\Start Menu\Programs\Startup",
                "$env:PUBLIC\Desktop", [Environment]::GetFolderPath('Desktop')
foreach ($d in $shortcutDirs) {
    foreach ($s in Get-ChildItem $d -Filter '*.lnk' -ErrorAction SilentlyContinue | Where-Object { $_.BaseName -match '^(InputLeap|Barrier)' }) {
        Report "shortcut $($s.FullName)"
        if ($Apply) { Remove-Item $s.FullName -Force }
    }
}

Write-Host "Done."
