#requires -Version 5.1
<#
Read-only shrink planner for the dual-boot partition.
It does NOT resize anything. It only reports whether the requested shrink is
within the range Windows accepts for that volume.

Run as admin for exact values:
  powershell -NoProfile -ExecutionPolicy Bypass -File .\shrink-plan.ps1 -DriveLetter D -TargetGB 150
#>
[CmdletBinding()]
param(
    [char]$DriveLetter = 'D',
    [int]$TargetGB = 150
)

$ErrorActionPreference = 'Continue'

Write-Host ("Plano de shrink: volume {0}:, alvo {1} GB" -f $DriveLetter, $TargetGB)
Write-Host "Este script nao altera nada."

$principal = New-Object Security.Principal.WindowsPrincipal([Security.Principal.WindowsIdentity]::GetCurrent())
$isAdmin = $principal.IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)

if (-not $isAdmin) {
    Write-Host ""
    Write-Host "[WARN] Sem admin nao da para consultar o limite real do NTFS."
    Write-Host "       Abra o PowerShell como administrador e rode de novo."
    Write-Host ""
    Write-Host "Passos manuais (Gerenciamento de Disco):"
    Write-Host "  1. Win+X -> Gerenciamento de Disco"
    Write-Host ("  2. botao direito no volume {0}: -> Diminuir volume" -f $DriveLetter)
    Write-Host ("  3. informar {0} MB ({1} GB) e concluir; NAO criar volume no espaco livre" -f ($TargetGB * 1024), $TargetGB)
    exit 0
}

try {
    $part = Get-Partition -DriveLetter $DriveLetter -ErrorAction Stop
    $limits = Get-PartitionSupportedSize -DriveLetter $DriveLetter -ErrorAction Stop
    $volume = Get-Volume -DriveLetter $DriveLetter -ErrorAction Stop

    $sizeGB = [math]::Round($part.Size / 1GB, 1)
    $freeGB = [math]::Round($volume.SizeRemaining / 1GB, 1)
    $minGB = [math]::Round($limits.SizeMin / 1GB, 1)
    $maxShrinkGB = [math]::Round(($part.Size - $limits.SizeMin) / 1GB, 1)

    Write-Host ""
    Write-Host ("  volume:        {0} [{1}] {2}" -f $volume.DriveLetter, $volume.FileSystemLabel, $volume.FileSystem)
    Write-Host ("  tamanho:       {0} GB" -f $sizeGB)
    Write-Host ("  livre no FS:   {0} GB" -f $freeGB)
    Write-Host ("  shrink maximo: {0} GB (deixa {1} GB no volume)" -f $maxShrinkGB, $minGB)
    Write-Host ""

    if ($maxShrinkGB -lt $TargetGB) {
        Write-Host "[FAIL] O Windows nao aceita liberar $TargetGB GB neste volume."
        Write-Host ("       Rode 'defrag {0}: /X' como admin e tente de novo;" -f $DriveLetter)
        Write-Host "       ou reduza o alvo para $maxShrinkGB GB ou menos."
        exit 1
    }

    if ($freeGB -lt ($TargetGB + 20)) {
        Write-Host "[WARN] Sobrariam menos de 20 GB livres depois do shrink."
    }

    Write-Host ("[ OK ] {0} GB cabe no limite. Espaço final no volume: ~{1} GB" -f $TargetGB, [math]::Round($sizeGB - $TargetGB, 1))
    Write-Host ""
    Write-Host "Para aplicar (manual, de proposito):"
    Write-Host "  Win+X -> Gerenciamento de Disco -> botao direito no volume -> Diminuir volume"
    Write-Host ("  informe {0} MB e NAO crie volume no espaco nao alocado" -f ($TargetGB * 1024))
    exit 0
} catch {
    Write-Host ("[FAIL] {0}" -f $_.Exception.Message)
    exit 1
}
