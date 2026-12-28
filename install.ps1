# BLD installer for Windows (World Is Bond)
# Run in PowerShell:  irm https://raw.githubusercontent.com/armyzennbeats-sys/bld/main/install.ps1 | iex
# Downloads the latest BLD-Windows-Setup.exe and runs it (BLD and BLD FX, VST3).
$ErrorActionPreference = 'Stop'
[Net.ServicePointManager]::SecurityProtocol = [Net.SecurityProtocolType]::Tls12
$setup = Join-Path $env:TEMP 'BLD-Windows-Setup.exe'
Write-Host "Downloading BLD..."
Invoke-WebRequest -UseBasicParsing 'https://github.com/armyzennbeats-sys/bld/releases/latest/download/BLD-Windows-Setup.exe' -OutFile $setup
Unblock-File $setup
Write-Host "Installing (Windows will ask to allow it)..."
Start-Process -FilePath $setup -ArgumentList '/SILENT', '/NORESTART' -Verb RunAs -Wait
Remove-Item $setup -ErrorAction SilentlyContinue
Write-Host ""
Write-Host "BLD and BLD FX installed in C:\Program Files\Common Files\VST3." -ForegroundColor Yellow
Write-Host "In Cubase: Studio > VST Plug-in Manager > Rescan (or just restart Cubase)."
