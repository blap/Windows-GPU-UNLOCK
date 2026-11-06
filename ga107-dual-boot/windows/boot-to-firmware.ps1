#requires -Version 5.1
<#
Reboot straight into the UEFI/BIOS setup. Requires admin and UEFI.
Without -Force it only prints instructions.
#>
[CmdletBinding()]
param(
    [switch]$Force
)

$principal = New-Object Security.Principal.WindowsPrincipal([Security.Principal.WindowsIdentity]::GetCurrent())
$isAdmin = $principal.IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)

if (-not $isAdmin) {
    Write-Host "[FAIL] Precisa de PowerShell como administrador." -ForegroundColor Red
    exit 1
}

if (-not $Force) {
    Write-Host "Isto reinicia a maquina e entra na BIOS/UEFI."
    Write-Host "Para executar de verdade:"
    Write-Host "  powershell -NoProfile -ExecutionPolicy Bypass -File .\boot-to-firmware.ps1 -Force"
    Write-Host ""
    Write-Host "Alternativa sem reiniciar pelo Windows: F2 na inicializacao (Lenovo)."
    exit 0
}

Write-Host "Reiniciando para a firmware UI..."
shutdown.exe /r /fw /t 0
