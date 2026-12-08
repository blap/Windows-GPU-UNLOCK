# Modified 2026-10-19/20 for Windows GPU UNLOCK; changes documented in CHANGES.md.
param(
 [switch]$WithLocalFixtures,
 [string]$Capture='G:/RTX3090-PROBE/RUN00/REPORT.TXT',
 [string]$Prom='G:/RTX3090-PROBE/RUN00/PROM.BIN',
 [string]$ColdCapture='G:/RTX3090-PREFLIGHT/RUN00/REPORT.TXT',
 [string]$Assets=(Join-Path $PSScriptRoot '../analysis/pinned-assets'),
 [string]$Clang='clang',
 [string]$VcVars='C:/Program Files/Microsoft Visual Studio/18/Community/VC/Auxiliary/Build/vcvars64.bat',
 [ValidateSet('RTX3090','GA107-25EC','GB206-2D04')][string]$Gpu='RTX3090',
 [switch]$ExperimentalUnlock,
 [switch]$ExperimentalGA107,
 [ValidateSet('original03100062','observed03000062','entryLatchedSs1Preserve','entryLatchedSs1Full')][string]$StockProfile
)
$ErrorActionPreference='Stop'
Push-Location -LiteralPath $PSScriptRoot
try {
 if(!(Test-Path -LiteralPath $PSScriptRoot)){throw 'Missing output parent'}
 if($ExperimentalUnlock -and $ExperimentalGA107){throw 'Select exactly one experimental profile'}
 if($ExperimentalGA107 -and $Gpu -ne 'GA107-25EC'){throw '-ExperimentalGA107 requires -Gpu GA107-25EC'}
 if($ExperimentalUnlock -and $Gpu -ne 'RTX3090'){throw '-ExperimentalUnlock requires -Gpu RTX3090'}
 if($Gpu -eq 'GA107-25EC' -and !$ExperimentalGA107 -and ($ExperimentalUnlock -or $WithLocalFixtures)){throw 'GA107-25EC is diagnostic-only: no experimental or local write fixtures'}
 if($Gpu -eq 'GB206-2D04' -and ($ExperimentalUnlock -or $ExperimentalGA107 -or $WithLocalFixtures -or $PSBoundParameters.ContainsKey('StockProfile'))){throw 'GB206-2D04 is a read-only Blackwell diagnostic: no experimental, stock-profile or local write fixtures'}
 if(($ExperimentalUnlock -or $ExperimentalGA107) -and !$PSBoundParameters.ContainsKey('StockProfile')){throw '-StockProfile is required with an experimental profile'}
 if(!$ExperimentalUnlock -and !$ExperimentalGA107 -and $PSBoundParameters.ContainsKey('StockProfile')){throw '-StockProfile is only valid with an experimental profile'}
 if($ExperimentalGA107 -and $StockProfile -notlike 'entryLatchedSs1*'){throw 'GA107 has no evidenced fixed selector; select an entryLatchedSs1* policy'}
 $ga107=$Gpu -eq 'GA107-25EC'
 $gb206=$Gpu -eq 'GB206-2D04'
 $ga107exp=[bool]$ExperimentalGA107
 if($ga107exp -and !$PSBoundParameters.ContainsKey('Prom')){$Prom='F:/GA107-PREFLIGHT/RUN06/PROM.BIN'}
 $selection=if($ga107exp){"ga107-experimental-$StockProfile"}elseif($ga107){'ga107'}elseif($gb206){'gb206'}elseif($ExperimentalUnlock){$StockProfile}else{'default'}
 $out="build/tests/$selection"
 New-Item -ItemType Directory -Path $out -Force | Out-Null
 $profiles=if($ExperimentalUnlock -or $ga107exp){@($StockProfile)}else{@('original03100062','observed03000062','entryLatchedSs1Preserve','entryLatchedSs1Full')}
 function ProfileDefine([string]$profile) {
  switch($profile){'original03100062'{'-DGU_STOCK_PROFILE_ORIGINAL_03100062'} 'observed03000062'{'-DGU_STOCK_PROFILE_OBSERVED_03000062'} 'entryLatchedSs1Preserve'{'-DGU_ENTRY_LATCHED_SS1_PRESERVE'} 'entryLatchedSs1Full'{'-DGU_ENTRY_LATCHED_SS1_FULL'}}
 }
 # Import the Visual Studio host CRT/SDK environment for the official LLVM compiler.
 $vc=$VcVars
 $environment=& cmd.exe /d /c "call `"$vc`" >nul && set"
 if($LASTEXITCODE -ne 0){throw 'Visual Studio environment failed'}
 foreach($line in $environment){if($line -match '^([^=]+)=(.*)$'){[Environment]::SetEnvironmentVariable($matches[1],$matches[2],'Process')}}
 $flags=@('-std=c11','-O1','-Wall','-Wextra','-Werror','-Wno-unused-parameter','-Wno-unused-function','-D_CRT_SECURE_NO_WARNINGS','-Icompat','-I../deps/edk2/MdePkg/Include','-I../deps/edk2/MdePkg/Include/X64')
 $core=@('port.c','compat.c','vendor/unlock_610.c','vendor/prep_610.c','vendor/layout_610.c','vendor/vbios_610.c','vendor/gfw_eval.c')
 $defs=@('-D__KERNEL__','-DGU_UEFI_PORT',$(if($ga107){'-DGU_TARGET_PCI_ID=0x25ec10deU'}elseif($gb206){'-DGU_TARGET_PCI_ID=0x2d0410deU'}else{'-DGU_TARGET_PCI_ID=0x220410deU'}))
 & $Clang @flags -fno-builtin -Dmemcpy=GuTestMemcpy -Dmemset=GuTestMemset -Dmemchr=GuTestMemchr -Dmemcmp=GuTestMemcmp -Dstrcmp=GuTestStrcmp -Dstrlen=GuTestStrlen -c runtime.c -o "$out/runtime-host.obj"
 if($LASTEXITCODE -ne 0){throw 'Runtime host compile failed'}
 $jobs=@(
  @{Name='checks';Sources=@('tests/test_checks.c','checks.c');Defines=@();Args=@($Capture)},
  @{Name='port';Sources=@('tests/test_port.c','port.c');Defines=@('-DGU_HOST_WRITE_TEST');Args=@()},
  @{Name='preflight';Sources=@('tests/test_3090_preflight.c','app.c','app_io.c','ownership.c','format.c','sha256.c','checks.c')+$core;Defines=$defs;Args=@($Prom,$Capture)},
  @{Name='write-lock';Sources=@('tests/test_preflight_lock.c','port.c');Defines=@();Args=@()},
  @{Name='master-attributes';Sources=@('tests/test_master_attributes.c')+$core;Defines=$defs+@('-DGU_HOST_WRITE_TEST');Args=@()},
  @{Name='runtime';Sources=@('tests/test_runtime.c','format.c',"$out/runtime-host.obj");Defines=@('-fno-builtin');Args=@()}
 )
 if($ga107exp){
  $expDefs=$defs+@('-DGU_GA107_25EC','-DGU_EXPERIMENTAL_GA107',(ProfileDefine $StockProfile))
  $jobs=@(
   @{Name="profile-lock-$StockProfile";Sources=@('tests/test_profile_lock.c','port.c');Defines=$expDefs;Args=@()},
   @{Name="ga107-experimental-$StockProfile";Sources=@('tests/test_ga107_experimental.c','app_io.c','ownership.c','format.c','sha256.c','checks.c')+$core;Defines=$expDefs;Args=@($Prom,'-')}
  )
 }
 elseif($ga107){
  $jobs=@(
   @{Name='ga107-preflight';Sources=@('tests/test_ga107_preflight.c','app.c','app_io.c','ownership.c','format.c','sha256.c','checks.c')+$core;Defines=$defs+@('-DGU_GA107_25EC');Args=@()}
  )
 }
 elseif($gb206){
  $jobs=@(
   @{Name='gb206-preflight';Sources=@('tests/test_gb206_preflight.c','app.c','app_io.c','ownership.c','format.c','sha256.c','checks.c')+$core;Defines=$defs+@('-DGU_GB206_2D04');Args=@()}
  )
 }
 if(!$ga107 -and !$gb206){
  foreach($profile in $profiles) {
   $profileDefs=@('-DGU_EXPERIMENTAL_3090',(ProfileDefine $profile))
   $jobs+=@{Name="profile-lock-$profile";Sources=@('tests/test_profile_lock.c','port.c');Defines=$profileDefs;Args=@()}
  }
 }
  if($WithLocalFixtures) {
   # The PROM pin lives in port.h, so the hash job must see the same target definitions.
   $shaDefs=if($ga107exp){$expDefs}else{$defs}
   $jobs+=@{Name='sha';Sources=@('tests/test_sha256.c','sha256.c');Defines=$shaDefs;Args=@($Prom)}
   $experimentalArgs=@($Prom,$ColdCapture)
   $haveAssets=Test-Path -LiteralPath (Join-Path $Assets 'gsp_boot_desc_ga102.bin')
   if($haveAssets) {
    foreach($asset in (Get-Content -Raw -LiteralPath assets.json | ConvertFrom-Json)) {
     $path=Join-Path $Assets $asset.Name
     if(!(Test-Path -LiteralPath $path) -or (Get-Item -LiteralPath $path).Length -ne $asset.Bytes -or
        (Get-FileHash -LiteralPath $path -Algorithm SHA256).Hash -ne $asset.Sha256){throw "Asset verification failed: $($asset.Name)"}
    }
    $experimentalArgs+=$Assets
   }
   if($ga107exp) {
    if($haveAssets) {
     ($jobs | Where-Object {$_.Name -eq "ga107-experimental-$StockProfile"}).Args=@($Prom,'-',$Assets)
     $jobs+=@{Name="core6GB-$StockProfile";Sources=@('tests/test_efi_transaction.c')+$core;Defines=$expDefs;Args=@($Prom,$Assets)}
    }
   } else {
    foreach($profile in $profiles) {
     $profileDefs=$defs+@('-DGU_EXPERIMENTAL_3090',(ProfileDefine $profile))
     if($haveAssets){$jobs+=@{Name="core24GB-$profile";Sources=@('tests/test_efi_transaction.c')+$core;Defines=$profileDefs;Args=@($Prom,$Assets,$ColdCapture)}}
     $appTest=if($profile -like 'entryLatchedSs1*'){'tests/test_entry_latched.c'}else{'tests/test_3090_experimental.c'}
     $jobs+=@{Name="experimental-$profile";Sources=@($appTest,'app_io.c','ownership.c','format.c','sha256.c','checks.c')+$core;Defines=$profileDefs;Args=$experimentalArgs}
    }
   }
 }
  $results=@()
  if(!$ga107 -and !$gb206) {
   & python tests/test_stock_selection.py $Clang
   if($LASTEXITCODE -ne 0){throw 'Stock selection negative tests failed'}
  }
 foreach($job in $jobs) {
  $exe="$out/$($job.Name)-tests.exe"
  & $Clang @flags @($job.Defines) @($job.Sources) -o $exe
  if($LASTEXITCODE -ne 0){throw "Compile failed: $($job.Name)"}
  & "./$exe" @($job.Args)
  $code=$LASTEXITCODE;$results+=[ordered]@{Name=$job.Name;ExitCode=$code}
  if($code -ne 0){throw "Test failed: $($job.Name)"}
 }
 $peBase=if($ga107exp){"build/ga107-experimental/$StockProfile/RTX3050-EXPERIMENTAL-$StockProfile"}elseif($ga107){'build/ga107/RTX3050-6GB-LAPTOP-PREFLIGHT'}elseif($gb206){'build/gb206/RTX5060TI-PREFLIGHT'}elseif($ExperimentalUnlock){"build/experimental/$StockProfile/RTX3090-EXPERIMENTAL-$StockProfile"}else{'build/RTX3090-PREFLIGHT'}
 & python tests/test_pe.py "$peBase.EFI" "$peBase.map"
 if($LASTEXITCODE -ne 0){throw 'PE tests failed'}
  $stockComplete=([bool]$WithLocalFixtures -and [bool]$haveAssets)
  $resultPath=if($ga107exp){"$out/test-results-ga107-experimental.json"}elseif($ga107){"$out/test-results-ga107.json"}elseif($gb206){"$out/test-results-gb206.json"}elseif($WithLocalFixtures){"$out/test-results-local.json"}else{"$out/test-results.json"}
  $summary=[ordered]@{AllPassed=$(if(($ga107 -and !$ga107exp) -or $gb206){$true}else{(!$WithLocalFixtures -or $stockComplete)});ExecutedTestsPassed=$true;ExperimentalComplete=$stockComplete;HardwareAccess=$false;Mode=$(if($ga107exp){'ga107-experimental-host-mocks'}elseif($ga107){'ga107-diagnostic-preflight-host-mocks'}elseif($gb206){'gb206-diagnostic-preflight-host-mocks'}else{'preflight-and-experimental-host-mocks'});Results=$results;
   StockProfile=$(if($ExperimentalUnlock -or $ga107exp){$StockProfile}else{$null});TestedProfiles=$profiles;StockTransactions=$(if($ga107exp){if($haveAssets){'Actual GA107 PROM + shared GA10x assets (GA102 610.43.03), EFI mocked; GA107 asset compatibility unverified'}else{'BLOCKED: missing stock asset fixtures'}}elseif($ga107){'N/A: GA107 diagnostic target performs no transactions'}elseif($gb206){'N/A: GB206 diagnostic target performs no transactions; no unlock path exists for Blackwell'}elseif($haveAssets){'Actual PROM + verified stock assets, EFI mocked; selected SS0 simulated'}else{'BLOCKED: missing stock asset fixtures'});WithLocalFixtures=[bool]$WithLocalFixtures;Gpu=$Gpu
  }
  if(($ga107 -and !$ga107exp) -or $gb206){$summary.TestedProfiles=@()}
  $summary | ConvertTo-Json -Depth 5 | Set-Content -Encoding UTF8 -LiteralPath $resultPath
  "All $($jobs.Count) host mock groups and PE tests passed; hardware untested."
  if($WithLocalFixtures -and !$stockComplete) {
   Write-Warning "PARTIAL: stock transaction fixtures are missing. Experimental build is not fully verified; see $resultPath."
   exit 2
  }
} finally {Pop-Location}
