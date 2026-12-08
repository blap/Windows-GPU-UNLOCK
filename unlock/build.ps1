# Modified 2026-10-19/20 for Windows GPU UNLOCK; changes documented in CHANGES.md.
param(
 [string]$Clang='clang',
 [string]$LldLink='lld-link',
 [string]$Python='python',
 [ValidateSet('RTX3090','GA107-25EC','GB206-2D04')][string]$Gpu='RTX3090',
 [switch]$ExperimentalUnlock,
 [switch]$ExperimentalGA107,
 [switch]$BlackwellPromCapture,
 [ValidateSet('original03100062','observed03000062','entryLatchedSs1Preserve','entryLatchedSs1Full')][string]$StockProfile
)
$ErrorActionPreference='Stop'
Push-Location -LiteralPath $PSScriptRoot
try {
 if(!(Test-Path -LiteralPath $PSScriptRoot)){throw 'Missing output parent'}
 if($ExperimentalUnlock -and $ExperimentalGA107){throw 'Select exactly one experimental profile'}
 if($ExperimentalGA107 -and $Gpu -ne 'GA107-25EC'){throw '-ExperimentalGA107 requires -Gpu GA107-25EC'}
 if($ExperimentalUnlock -and $Gpu -ne 'RTX3090'){throw '-ExperimentalUnlock requires -Gpu RTX3090'}
 if($Gpu -eq 'GA107-25EC' -and !$ExperimentalGA107 -and ($ExperimentalUnlock -or $PSBoundParameters.ContainsKey('StockProfile'))){throw 'GA107-25EC is diagnostic-only unless -ExperimentalGA107 is selected'}
 if(($ExperimentalUnlock -or $ExperimentalGA107) -and !$PSBoundParameters.ContainsKey('StockProfile')){throw '-StockProfile is required with an experimental profile'}
 if(!$ExperimentalUnlock -and !$ExperimentalGA107 -and $PSBoundParameters.ContainsKey('StockProfile')){throw '-StockProfile is only valid with an experimental profile'}
 if($ExperimentalGA107 -and $StockProfile -notlike 'entryLatchedSs1*'){throw 'GA107 has no evidenced fixed selector; select an entryLatchedSs1* policy'}
 if($BlackwellPromCapture -and $Gpu -ne 'GB206-2D04'){throw '-BlackwellPromCapture requires -Gpu GB206-2D04'}
 if($Gpu -eq 'GB206-2D04' -and ($ExperimentalUnlock -or $ExperimentalGA107 -or $PSBoundParameters.ContainsKey('StockProfile'))){throw 'GB206-2D04 is a read-only Blackwell diagnostic; no experimental or stock-profile build exists'}
 $ga107=$Gpu -eq 'GA107-25EC'
 $gb206=$Gpu -eq 'GB206-2D04'
 $ga107exp=[bool]$ExperimentalGA107
 $out=if($ga107exp){"build/ga107-experimental/$StockProfile"}elseif($ga107){'build/ga107'}elseif($gb206){'build/gb206'}elseif($ExperimentalUnlock){"build/experimental/$StockProfile"}else{'build'}
 $name=if($ga107exp){"RTX3050-EXPERIMENTAL-$StockProfile"}elseif($ga107){'RTX3050-6GB-LAPTOP-PREFLIGHT'}elseif($gb206){'RTX5060TI-PREFLIGHT'}elseif($ExperimentalUnlock){"RTX3090-EXPERIMENTAL-$StockProfile"}else{'RTX3090-PREFLIGHT'}
 $pciDefine=if($ga107){'-DGU_TARGET_PCI_ID=0x25ec10deU'}elseif($gb206){'-DGU_TARGET_PCI_ID=0x2d0410deU'}else{'-DGU_TARGET_PCI_ID=0x220410deU'}
 $profileDefine=switch($StockProfile){'original03100062'{'-DGU_STOCK_PROFILE_ORIGINAL_03100062'} 'observed03000062'{'-DGU_STOCK_PROFILE_OBSERVED_03000062'} 'entryLatchedSs1Preserve'{'-DGU_ENTRY_LATCHED_SS1_PRESERVE'} 'entryLatchedSs1Full'{'-DGU_ENTRY_LATCHED_SS1_FULL'}}
 $defines=@()
 if($ga107exp){$defines+='-DGU_GA107_25EC';$defines+='-DGU_EXPERIMENTAL_GA107';$defines+=$profileDefine}
 elseif($ga107){$defines+='-DGU_GA107_25EC'}
 elseif($gb206){$defines+='-DGU_GB206_2D04';if($BlackwellPromCapture){$defines+='-DGU_GB206_PROM_CAPTURE'}}
 elseif($ExperimentalUnlock){$defines+='-DGU_EXPERIMENTAL_3090';$defines+=$profileDefine}
 New-Item -ItemType Directory -Path $out -Force | Out-Null
 $sources=@('app','app_io','ownership','format','runtime','sha256','checks','port','compat',
  'vendor/unlock_610','vendor/prep_610','vendor/layout_610','vendor/vbios_610','vendor/gfw_eval')
 $objects=@()
 foreach($source in $sources) {
  $object="$out/"+($source -replace '/','_')+'.obj'
  & $Clang -target x86_64-pc-windows-msvc -std=c11 -ffreestanding -fno-builtin -fno-stack-protector -mno-red-zone -fshort-wchar -Os -Wall -Wextra -Werror -Wno-unused-parameter -D__KERNEL__ -DGU_UEFI_PORT $pciDefine @defines -I compat -I ../deps/edk2/MdePkg/Include -I ../deps/edk2/MdePkg/Include/X64 -c "$source.c" -o $object
  if($LASTEXITCODE -ne 0){throw "Compile failed: $source"};$objects+=$object
 }
 & $LldLink /nologo /nodefaultlib /subsystem:efi_application /entry:efi_main /machine:x64 /base:0 /dynamicbase /nxcompat /timestamp:0 /opt:ref /opt:icf "/map:$out/$name.map" "/out:$out/$name.EFI" @objects
 if($LASTEXITCODE -ne 0){throw 'EFI link failed'}
 & $Python verify_pe.py "$out/$name.EFI" "$out/$name.map" --output "$out/pe-verification.json"
 if($LASTEXITCODE -ne 0){throw 'PE verification failed'}
 [ordered]@{BuiltUtc=[DateTime]::UtcNow.ToString('o');TargetPci=$(if($ga107){'25ec10de'}elseif($gb206){'2d0410de'}else{'220410de'});Subsystem=$(if($ga107){'3d0617aa'}elseif($gb206){'53511462'}else{'145410de'});
  Mode=$(if($ga107exp){'experimental-exact-card-manual-unlock'}elseif($ga107){'ga107-diagnostic-preflight-only'}elseif($gb206){'gb206-diagnostic-preflight-only'}elseif($ExperimentalUnlock){'experimental-exact-card-manual-unlock'}else{'diagnostic-preflight-only'});
  CanArm=[bool]($ExperimentalUnlock -or $ga107exp);Defines=$defines;ManualConfirmation=$(if(($ga107 -and !$ga107exp) -or $gb206){'none; read-only diagnostic'}else{'U once; Esc or 30-second timeout cancels'});
  StockProfile=$(if($ExperimentalUnlock -or $ga107exp){$StockProfile}else{$null});ColdChipExpected=$(if($ga107exp){'0xb77000a1'}elseif($ga107){'0xb77000a1 expected; runtime capture authoritative'}elseif($gb206){'unknown; only PMC BOOT_0/1 read on Blackwell'}else{'0xb72000a1'});ColdSS0Expected=$(if($ga107exp){'first fully validated cold entry; immutable'}elseif($ga107){'captured at runtime; no baseline asserted'}elseif($gb206){'not read; Ampere selector offsets unverified on Blackwell'}elseif($StockProfile -like 'entryLatchedSs1*'){'first fully validated cold entry; immutable'}elseif($ExperimentalUnlock){if($StockProfile -eq 'original03100062'){'0x03100062'}else{'0x03000062'}}else{'unknown'});ColdSS1Expected=$(if($ga107exp){'first fully validated cold entry <= 0xf; immutable'}elseif($ga107){'captured at runtime; no baseline asserted'}elseif($gb206){'not read; Ampere selector offsets unverified on Blackwell'}elseif($StockProfile -like 'entryLatchedSs1*'){'first fully validated cold entry <= 0xf; immutable'}else{'0x6'});
  SS0Target=$(if($gb206){'none; no unlock path exists for Blackwell'}elseif($ga107 -and !$ga107exp){'0x88888888 (future target only; unreachable in this build)'}else{'0x88888888'});SS1Target=$(if($gb206){'none; no writes'}elseif($ga107exp){if($StockProfile -eq 'entryLatchedSs1Preserve'){'preserve entry; no SS1 writes'}else{'0x8; one guarded write'}}elseif($ga107){'0x8 (future target only; unreachable in this build)'}elseif($StockProfile -eq 'entryLatchedSs1Preserve'){'preserve entry; no SS1 writes'}elseif($StockProfile -eq 'entryLatchedSs1Full'){'0x8; one guarded write'}elseif($ExperimentalUnlock){'0x8'}else{'no writes'});
  OriginalBaselineCapture=$(if($ga107 -or $gb206){$null}else{'G:/RTX3090-PREFLIGHT/RUN00/REPORT.TXT'});
  StockProfileSource=$(if($StockProfile -like 'entryLatchedSs1*'){'Explicit immutable validated entry latch; no fixed stock selector assumption'}elseif($StockProfile -eq 'observed03000062'){'Explicit observed03000062 experiment selection; original baseline capture does not evidence this SS0'}elseif($ExperimentalUnlock){'OriginalBaselineCapture'}else{'preflight has no selected stock profile'});
  PromSha256=$(if($ga107exp){'875f06080b2f44e2aa1a594c443be7f268ec4ba2021d2f03f0336dfe2bb59cce'}elseif($ga107){'not pinned; runtime SHA-256 recorded in REPORT.TXT'}elseif($gb206){if($BlackwellPromCapture){'not pinned; runtime SHA-256 recorded in REPORT.TXT (opt-in PROM capture)'}else{'not captured; Blackwell PROM window unverified, capture skipped by default'}}else{'8ea297373e9e5d3600ff41ad9fae88f2d14c98c017d100669f7333981da673b4'});
  DeviceMemorySize=$(if($ga107){'0x1800'}elseif($gb206){'0x4000'}else{'0x6000'});HardwareTested=$false;
  EfiSha256=(Get-FileHash -LiteralPath "$out/$name.EFI" -Algorithm SHA256).Hash;
  Headers=@(Get-ChildItem -LiteralPath . -Recurse -File -Filter '*.h' | Where-Object {$_.FullName -notlike '*\build\*'} | Sort-Object FullName | ForEach-Object {[ordered]@{Path=$_.FullName.Substring($PSScriptRoot.Length+1);Sha256=(Get-FileHash -LiteralPath $_.FullName -Algorithm SHA256).Hash}});
  Sources=@($sources | ForEach-Object {[ordered]@{Path="$_.c";Sha256=(Get-FileHash -LiteralPath "$_.c" -Algorithm SHA256).Hash}})
  } | ConvertTo-Json -Depth 5 | Set-Content -Encoding UTF8 -LiteralPath "$out/build-manifest.json"
 "Built $name.EFI; Experimental=$([bool]($ExperimentalUnlock -or $ga107exp)); hardware untested."
} finally {Pop-Location}
