# Modified 2026-10-19/20 for Windows GPU UNLOCK; changes documented in CHANGES.md.
param(
    [string]$VcVars='C:\Program Files\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvars64.bat',
    [switch]$AllowUnsupportedCompiler,
    [ValidateSet('3090','3090ti','3070ti','3050','5060ti')][string]$Card='3090',
    [string]$CudaRoot='')
$ErrorActionPreference = 'Stop'
$root = $PSScriptRoot
$packages = Join-Path $root 'packages'
# Blackwell (sm_120) needs CUDA 13.x; the pinned 12.6 packages cannot target it.
$arch = if ($Card -eq '5060ti') { 'sm_120' } else { 'sm_86' }
if ($Card -eq '5060ti' -and (Test-Path -LiteralPath $packages)) {
    throw 'Card 5060ti (Blackwell, sm_120) requires an external CUDA 13.x toolkit: pass -CudaRoot or set CUDA_PATH. The pinned CUDA 12.6 packages do not support sm_120.'
}
if (Test-Path -LiteralPath $packages) {
    # Reproducible toolchain from setup.ps1: NVIDIA's pinned CUDA 12.6 redistributables.
    $nvcc = Join-Path $root 'packages\cuda_nvcc\cuda_nvcc-windows-x86_64-12.6.20-archive'
    $runtime = Join-Path $root 'packages\cuda_cudart\cuda_cudart-windows-x86_64-12.6.37-archive'
    $cccl = Join-Path $root 'packages\cuda_cccl\cuda_cccl-windows-x86_64-12.6.37-archive'
    $blas = Join-Path $root 'packages\libcublas\libcublas-windows-x86_64-12.6.0.22-archive'
    $nvccPath = Join-Path $nvcc 'bin\nvcc.exe'
    $includeDirs = @("$runtime\include", "$cccl\include", "$blas\include")
    $libraryDirs = @("$runtime\lib\x64", "$blas\lib\x64")
    $dllSource = Join-Path $blas 'bin'
    $dllFilter = '*.dll'
    $strictVersion = $true
} else {
    # External toolkit mode: use an installed CUDA instead of the pinned 12.6 packages.
    if (-not $CudaRoot) { $CudaRoot = $env:CUDA_PATH }
    if (-not $CudaRoot) { throw 'Pass -CudaRoot or set CUDA_PATH, or run setup.ps1 for pinned packages' }
    $nvccPath = Join-Path $CudaRoot 'bin\nvcc.exe'
    $includeDirs = @(Join-Path $CudaRoot 'include')
    $libraryDirs = @(Join-Path $CudaRoot 'lib\x64')
    $dllSource = Join-Path $CudaRoot 'bin\x64'
    $dllFilter = 'cublas*.dll'
    $strictVersion = $false
}
if (-not (Test-Path -LiteralPath $nvccPath)) { throw "nvcc not found: $nvccPath" }
if (-not (Test-Path -LiteralPath $dllSource)) { throw "cuBLAS DLL directory not found: $dllSource" }
$vcvars = $VcVars
if (-not (Test-Path -LiteralPath $vcvars)) { throw 'Required Visual Studio build tools missing; pass -VcVars' }
$bin = Join-Path $root 'bin'
New-Item -ItemType Directory -Force -Path $bin | Out-Null
# Import vcvars only into this child PowerShell process, never the user/machine environment.
$vcLines = & $env:ComSpec /d /c "`"$vcvars`" >nul && set"
if ($LASTEXITCODE -ne 0) { throw 'vcvars64 failed' }
foreach ($line in $vcLines) {
    if ($line -match '^([^=]+)=(.*)$') { [Environment]::SetEnvironmentVariable($Matches[1], $Matches[2], 'Process') }
}
# CUDA 12.6 nvcc predates MSVC 14.4x (VS 2022 17.14); opt in explicitly when building with it.
$arguments = @()
if ($AllowUnsupportedCompiler) { $arguments += '-allow-unsupported-compiler' }
$arguments += @('-std=c++17', '-O3', "-arch=$arch", '-Xcompiler', '/utf-8')
$arguments += @($includeDirs | ForEach-Object { "-I$_" })
$arguments += @($libraryDirs | ForEach-Object { "-L$_" })
$arguments += @((Join-Path $root "compute-benchmark-$Card.cu"), '-lcublas', '-o', (Join-Path $bin "compute-benchmark-$Card.exe"))
& $nvccPath @arguments
if ($LASTEXITCODE -ne 0) { throw "nvcc failed: $LASTEXITCODE" }
$dlls = @(Get-ChildItem -LiteralPath $dllSource -Filter $dllFilter -File)
if (-not $dlls) { throw "No cuBLAS runtime DLLs found in $dllSource" }
$dlls | Copy-Item -Destination $bin
$inspect = & (Join-Path $bin "compute-benchmark-$Card.exe") --inspect-only
if ($LASTEXITCODE -ne 0) { throw 'Metadata-only binary check failed' }
$versions = $inspect | ConvertFrom-Json
if ($strictVersion -and ($versions.cuda_runtime -ne 12060 -or $versions.cublas_major -ne 12 -or $versions.cublas_minor -ne 6 -or $versions.cublas_patch -ne 0)) { throw 'Unexpected CUDA/cuBLAS version' }
if (($versions.benchmark_protocol -isnot [int] -and $versions.benchmark_protocol -isnot [long]) -or $versions.benchmark_protocol -ne 2 -or $versions.tf32_allowed -isnot [bool]) { throw 'Unexpected four-mode TF32 metadata protocol' }
$inspect | Set-Content -LiteralPath (Join-Path $root 'runtime-verification.json') -Encoding utf8
$selectedArtifactNames = @("compute-benchmark-$Card.exe","compute-benchmark-$Card.exp","compute-benchmark-$Card.lib")
$artifactPaths = @((Join-Path $root "compute-benchmark-$Card.cu"),(Join-Path $root 'upstream-compute-benchmark.cu')) + @(Get-ChildItem -LiteralPath $bin -File | Where-Object { $_.Name -in $selectedArtifactNames -or $_.Extension -ieq '.dll' } | Select-Object -ExpandProperty FullName)
$artifactPaths | ForEach-Object { $f = Get-Item -LiteralPath $_; [pscustomobject]@{Path=$f.FullName.Substring($root.Length+1);Bytes=$f.Length;SHA256=(Get-FileHash -LiteralPath $f.FullName -Algorithm SHA256).Hash} } |
    ConvertTo-Json -Depth 3 | Set-Content -LiteralPath (Join-Path $root 'build-manifest.json') -Encoding utf8
Write-Output $inspect
Write-Output 'Build and metadata-only check passed. No GEMM workload was run.'
