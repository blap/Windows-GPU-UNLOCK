#requires -Version 5.1
<#
Read-only preflight for the GA107 (10de:25ec) dual-boot plan on Windows.
It changes nothing: no resize, no bcdedit, no powercfg writes, no network.
Run: powershell -NoProfile -ExecutionPolicy Bypass -File .\preflight-windows.ps1
#>
[CmdletBinding()]
param(
    [char]$DataDrive = 'D',
    [int]$WantedGB = 150
)

$ErrorActionPreference = 'Continue'
try { [Console]::OutputEncoding = New-Object System.Text.UTF8Encoding($false) } catch {}

$script:Ok = 0
$script:Warn = 0
$script:Bad = 0

function Section([string]$t) { Write-Host ""; Write-Host "== $t ==" }
function Info([string]$t) { Write-Host "       $t" }
function Good([string]$t) { Write-Host "[ OK ] $t"; $script:Ok++ }
function Warn([string]$t) { Write-Host "[WARN] $t"; $script:Warn++ }
function Bad([string]$t) { Write-Host "[FAIL] $t"; $script:Bad++ }

$principal = New-Object Security.Principal.WindowsPrincipal([Security.Principal.WindowsIdentity]::GetCurrent())
$isAdmin = $principal.IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)

Write-Host "gpu-unlock GA107 - preflight Windows"
Write-Host ("admin: {0}" -f $(if ($isAdmin) { 'sim' } else { 'nao (algumas checagens serao puladas)' }))

Section "GPU"
$gpus = Get-CimInstance Win32_VideoController
foreach ($g in $gpus) {
    Info ("{0} | driver {1} | {2}" -f $g.Name, $g.DriverVersion, $g.PNPDeviceID)
}
$target = $gpus | Where-Object { $_.PNPDeviceID -match 'VEN_10DE&DEV_25EC' }
if ($target) { Good "GPU alvo encontrada: 10de:25ec (GA107)" } else { Bad "10de:25ec nao encontrado" }

$display = Get-PnpDevice -Class Display -ErrorAction SilentlyContinue
foreach ($d in $display) {
    Info ("{0} | erro {1} | {2}" -f $d.Status, $d.ConfigManagerErrorCode, $d.FriendlyName)
}
$phantom = $display | Where-Object { $_.ConfigManagerErrorCode -eq 24 }
if ($phantom) {
    Warn "ha adaptador fantasma (CM_PROB_PHANTOM): o display provavelmente esta na dGPU; falha no boot = tela preta sem fallback"
}

Section "Firmware"
$secureBoot = $null
try { $secureBoot = Confirm-SecureBootUEFI } catch { $secureBoot = $null }
if ($null -eq $secureBoot) {
    $secureBoot = (Get-ItemProperty 'HKLM:\SYSTEM\CurrentControlSet\Control\SecureBoot\State' -ErrorAction SilentlyContinue).UEFISecureBootEnabled
}
if ($secureBoot -eq 1) {
    Warn "Secure Boot ligado: sera preciso MOK ou desligar; suspenda o BitLocker antes de desligar"
} elseif ($secureBoot -eq 0) {
    Good "Secure Boot desligado"
} else {
    Warn "estado do Secure Boot indeterminado"
}
if ($env:firmware_type) { Info ("firmware: {0}" -f $env:firmware_type) }

Section "BitLocker"
try {
    $volumes = Get-BitLockerVolume -ErrorAction Stop
    foreach ($v in $volumes) {
        Info ("{0} | {1} | {2}%" -f $v.MountPoint, $v.ProtectionStatus, $v.EncryptionPercentage)
    }
    $system = $volumes | Where-Object { $_.MountPoint -eq 'C:' }
    if ($system -and $system.ProtectionStatus -eq 'On') {
        Warn "BitLocker ligado em C:: guarde a recovery key e suspenda antes de mexer no boot"
    }
} catch {
    Info "status do BitLocker requer PowerShell como administrador"
}

Section "Fast Startup"
$hiberboot = (Get-ItemProperty 'HKLM:\SYSTEM\CurrentControlSet\Control\Session Manager\Power' -Name HiberbootEnabled -ErrorAction SilentlyContinue).HiberbootEnabled
if ($hiberboot -eq 1) {
    Warn "Fast Startup ligado: rode 'powercfg /h off' como admin antes de instalar o Linux"
} else {
    Good "Fast Startup desligado"
}

Section "Discos"
Get-CimInstance Win32_DiskDrive | Sort-Object Index | ForEach-Object {
    Info ("Disco {0}: {1} | {2} GB" -f $_.Index, $_.Model, [math]::Round($_.Size / 1GB, 1))
}
Get-CimInstance Win32_DiskPartition | Sort-Object DiskIndex, Index | ForEach-Object {
    Info ("  Disco {0} Part {1}: {2} | {3} GB" -f $_.DiskIndex, $_.Index, $_.Type, [math]::Round($_.Size / 1GB, 2))
}
Get-CimInstance Win32_LogicalDiskToPartition | ForEach-Object {
    Info ("  {0} -> {1}" -f $_.Dependent.DeviceID, $_.Antecedent.DeviceID)
}
Get-CimInstance Win32_LogicalDisk -Filter "DriveType=3" | ForEach-Object {
    Info ("  {0} [{1}] {2}: {3} GB livres de {4} GB" -f $_.DeviceID, $_.VolumeName, $_.FileSystem, [math]::Round($_.FreeSpace / 1GB, 1), [math]::Round($_.Size / 1GB, 1))
}

Section "Espaco para o Linux"
try {
    $part = Get-Partition -DriveLetter $DataDrive -ErrorAction Stop
    $limits = Get-PartitionSupportedSize -DriveLetter $DataDrive -ErrorAction Stop
    $maxShrink = [math]::Round(($part.Size - $limits.SizeMin) / 1GB, 1)
    Info ("{0}: {1} GB no total, shrink maximo ~{2} GB" -f $DataDrive, [math]::Round($part.Size / 1GB, 1), $maxShrink)
    if ($maxShrink -ge $WantedGB) {
        Good "da para liberar $WantedGB GB em $DataDrive"
    } else {
        Warn "maximo (~$maxShrink GB) menor que o desejado ($WantedGB GB)"
    }
} catch {
    Info ("checagem de shrink de {0}: requer admin" -f $DataDrive)
}

Section "Virtualizacao"
$cs = Get-CimInstance Win32_ComputerSystem
if ($cs.HypervisorPresent) {
    Info "hypervisor/VBS presente: WSL2 ou VM nao servem; o unlock precisa de bare metal"
}
Info ("RAM: {0} GB" -f [math]::Round($cs.TotalPhysicalMemory / 1GB, 1))

Section "RAM e CPU"
Info ((Get-CimInstance Win32_Processor | Select-Object -First 1).Name)

Write-Host ""
Write-Host ("== resumo: {0} ok, {1} aviso(s), {2} falha(s) ==" -f $script:Ok, $script:Warn, $script:Bad)
Write-Host ""
Write-Host "Proximos passos (nada foi alterado por este script):"
Write-Host "  1. salvar a recovery key do BitLocker (se ProtectionStatus = On)"
Write-Host "  2. powercfg /h off   (admin)"
Write-Host ("  3. encolher o volume {0}: em {1} GB pelo Gerenciamento de Disco" -f $DataDrive, $WantedGB)
Write-Host "  4. criar o pendrive do Ubuntu 26.04.1 e seguir o GUIA-DUALBOOT-GA107.md"

if ($script:Bad -gt 0) { exit 1 }
exit 0
