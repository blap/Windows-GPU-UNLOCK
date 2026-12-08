/* Modified 2026-10-19/20 for Windows GPU UNLOCK; changes documented in CHANGES.md. */ #pragma once
#include <Uefi.h>
#include <Protocol/PciIo.h>
#include <Protocol/DevicePath.h>
#include <stddef.h>

#ifdef GU_GA107_25EC
/* GA107 target: RTX 3050 6GB Laptop, 10de:25ec, subsystem 17aa:3d06
 * (Lenovo 83KH). The default build is a read-only capture; the write-capable
 * path exists only behind GU_EXPERIMENTAL_GA107. BAR0 is always discovered at
 * runtime because this machine's firmware does not use the pinned GA102 base. */
#define GU_BOARD_ID 0x25ec10deU
#define GU_BOARD_SUBSYSTEM 0x3d0617aaU
#define GU_DEVICE_MEMORY_SIZE 0x1800U
#define GU_PROM_SHA256 "875f06080b2f44e2aa1a594c443be7f268ec4ba2021d2f03f0336dfe2bb59cce"
#define GU_TARGET_NAME "RTX3050 6GB Laptop (10de:25ec)"
#elif defined(GU_GB206_2D04)
/* GB206 target: RTX 5060 Ti 16GB, 10de:2d04, subsystem 1462:5351 (MSI).
 * Blackwell has no unlock path (encrypted RISC-V boot; upstream marks the
 * family "Not supported"). This target is a read-only pre-boot capture only,
 * stricter than GA107: no experimental or write-test build exists at all.
 * BAR0 is discovered at runtime; the PROM window is opt-in because its
 * Blackwell placement is unverified. */
#define GU_BOARD_ID 0x2d0410deU
#define GU_BOARD_SUBSYSTEM 0x53511462U
#define GU_DEVICE_MEMORY_SIZE 0x4000U
#define GU_PROM_SHA256 "not-pinned-blackwell-capture-only"
#define GU_TARGET_NAME "RTX5060Ti 16GB (10de:2d04)"
#else
#define GU_BOARD_ID 0x220410deU
#define GU_BOARD_SUBSYSTEM 0x145410deU
#define GU_AMD_ID 0x164e1002U
#define GU_AMD_SUBSYSTEM 0x88771043U
#define GU_BAR0_BASE 0xf5000000ULL
#define GU_DEVICE_MEMORY_SIZE 0x6000U
#define GU_PROM_SHA256 "8ea297373e9e5d3600ff41ad9fae88f2d14c98c017d100669f7333981da673b4"
#define GU_TARGET_NAME "RTX3090 24GB (10de:2204)"
#endif
/* Shared structural paths of the exact-card diagnostic targets (GA107 in any
   mode, GB206 always). GU_DIAG_CAPTURE is the read-only capture subset. */
#if defined(GU_GA107_25EC) || defined(GU_GB206_2D04)
#define GU_DIAG_TARGET 1
#endif
#if (defined(GU_GA107_25EC) && !defined(GU_EXPERIMENTAL_GA107)) || defined(GU_GB206_2D04)
#define GU_DIAG_CAPTURE 1
#ifdef GU_GB206_2D04
#define GU_DIAG_PREFIX "GB206"
#else
#define GU_DIAG_PREFIX "GA107"
#endif
#endif
/* The default artifact is read-only. Legacy host containment tests are never
   a production enable switch; experimental firmware requires its own define. */
#if defined(GU_HOST_WRITE_TEST) && __STDC_HOSTED__ != 1
#error GU_HOST_WRITE_TEST is forbidden in firmware builds
#endif
#if defined(GU_EXPERIMENTAL_3090) && defined(GU_EXPERIMENTAL_GA107)
#error Select exactly one experimental target
#endif
#if defined(GU_EXPERIMENTAL_GA107) && !defined(GU_GA107_25EC)
#error GU_EXPERIMENTAL_GA107 requires the GA107 target pins
#endif
#if defined(GU_EXPERIMENTAL_3090) || defined(GU_EXPERIMENTAL_GA107)
#define GU_EXPERIMENTAL 1
#endif
#if defined(GU_STOCK_PROFILE_SS0) || defined(GU_STOCK_PROFILE_NAME)
#error Stock profile value and name must be derived from the explicit selector
#endif
#if (defined(GU_STOCK_PROFILE_ORIGINAL_03100062) + defined(GU_STOCK_PROFILE_OBSERVED_03000062) + defined(GU_ENTRY_LATCHED_SS1_PRESERVE) + defined(GU_ENTRY_LATCHED_SS1_FULL)) > 1
#error Select exactly one stock profile
#endif
#if defined(GU_EXPERIMENTAL_GA107) && (defined(GU_STOCK_PROFILE_ORIGINAL_03100062) || defined(GU_STOCK_PROFILE_OBSERVED_03000062))
#error GA107 has no evidenced fixed selector; select an entry-latched SS1 policy
#endif
#if defined(GU_EXPERIMENTAL_3090) && defined(GU_STOCK_PROFILE_ORIGINAL_03100062)
#define GU_STOCK_PROFILE_SS0 0x03100062U
#define GU_STOCK_PROFILE_NAME "original03100062"
#elif defined(GU_EXPERIMENTAL_3090) && defined(GU_STOCK_PROFILE_OBSERVED_03000062)
#define GU_STOCK_PROFILE_SS0 0x03000062U
#define GU_STOCK_PROFILE_NAME "observed03000062"
#elif defined(GU_EXPERIMENTAL_3090) && defined(GU_ENTRY_LATCHED_SS1_PRESERVE)
#define GU_STOCK_PROFILE_NAME "entryLatchedSs1Preserve"
#elif defined(GU_EXPERIMENTAL_3090) && defined(GU_ENTRY_LATCHED_SS1_FULL)
#define GU_STOCK_PROFILE_NAME "entryLatchedSs1Full"
#elif defined(GU_EXPERIMENTAL_3090)
#error Experimental firmware requires exactly one explicit stock profile
#elif defined(GU_EXPERIMENTAL_GA107) && defined(GU_ENTRY_LATCHED_SS1_PRESERVE)
#define GU_STOCK_PROFILE_NAME "entryLatchedSs1Preserve"
#elif defined(GU_EXPERIMENTAL_GA107) && defined(GU_ENTRY_LATCHED_SS1_FULL)
#define GU_STOCK_PROFILE_NAME "entryLatchedSs1Full"
#elif defined(GU_EXPERIMENTAL_GA107)
#error Experimental GA107 requires exactly one entry-latched SS1 policy
#elif defined(GU_STOCK_PROFILE_ORIGINAL_03100062) || defined(GU_STOCK_PROFILE_OBSERVED_03000062) || defined(GU_ENTRY_LATCHED_SS1_PRESERVE) || defined(GU_ENTRY_LATCHED_SS1_FULL)
#error Stock profile selection requires experimental firmware
#endif
#if defined(GU_EXPERIMENTAL_GA107)
#define GU_STOCK_PROFILE_CHIP 0xb77000a1U
#elif defined(GU_EXPERIMENTAL_3090)
#define GU_STOCK_PROFILE_CHIP 0xb72000a1U
#endif
#if defined(GU_EXPERIMENTAL) || (defined(GU_HOST_WRITE_TEST) && __STDC_HOSTED__ == 1)
#define GU_PREFLIGHT_ONLY 0
#else
#define GU_PREFLIGHT_ONLY 1
#endif
#if defined(GU_GA107_25EC) && defined(GU_EXPERIMENTAL_3090)
#error GA107 target cannot use the RTX3090 profile
#endif
#if defined(GU_GA107_25EC) && defined(GU_HOST_WRITE_TEST)
#error GA107 target forbids write-test builds
#endif
#if defined(GU_GA107_25EC) && !defined(GU_EXPERIMENTAL_GA107) && GU_PREFLIGHT_ONLY != 1
#error GA107 target requires the read-only preflight path unless GU_EXPERIMENTAL_GA107 is selected
#endif
#if defined(GU_GB206_2D04) && defined(GU_GA107_25EC)
#error Select exactly one GPU target
#endif
#if defined(GU_GB206_2D04) && (defined(GU_EXPERIMENTAL_3090) || defined(GU_EXPERIMENTAL_GA107) || defined(GU_HOST_WRITE_TEST))
#error GB206 target is a read-only diagnostic; no experimental or write-test build exists for Blackwell
#endif
#if defined(GU_GB206_2D04) && GU_PREFLIGHT_ONLY != 1
#error GB206 target requires the read-only preflight path
#endif
#if defined(GU_GB206_PROM_CAPTURE) && !defined(GU_GB206_2D04)
#error GU_GB206_PROM_CAPTURE requires the GB206 target
#endif
#if defined(GU_ENTRY_LATCHED_SS1_PRESERVE) || defined(GU_ENTRY_LATCHED_SS1_FULL)
#define GU_ENTRY_LATCHED 1
#endif
#define GU_SELECTOR_PHASE_ENTRY 0U
#define GU_SELECTOR_PHASE_SS0_WRITTEN 1U
#define GU_SELECTOR_PHASE_SS1_WRITE 2U
#define GU_SELECTOR_PHASE_TARGET 3U
typedef struct GU_DMA GU_DMA;
struct GU_DMA {
  GU_DMA *next;
  VOID *cpu, *mapping;
  UINT64 dma;
  UINTN bytes, pages;
  BOOLEAN mapped;
};
typedef struct {
  EFI_BOOT_SERVICES *bs;
  EFI_PCI_IO_PROTOCOL *pci;
  EFI_HANDLE image, handle;
  UINT64 bar_base, bar_size, ticks;
  UINT16 pm_cap, pcie_cap, msi_cap, msix_cap;
  UINT32 saved_config[64];
  UINT16 saved_devctl, saved_devctl2;
  UINT8 pcie_version;
  BOOLEAN fault, retained, started, quiesced, armed, owned, display_ok, saved;
  BOOLEAN profile_verified, prom_verified;
  BOOLEAN master_attributes_pending;
  UINT64 master_original_attributes;
  UINT16 master_original_command;
  EFI_PCI_IO_PROTOCOL *master_pci;
  /* Containment may run at TPL_NOTIFY. Capture diagnostics without file IO;
     preserve first errors even if a later containment retry succeeds. */
  EFI_STATUS master_attribute_status, master_hardware_status;
  UINT64 master_last_attributes;
  UINT16 master_last_command;
  UINT32 flrs, mmio_writes, dma_count;
  GU_DMA *allocations;
  BOOLEAN (*display_check)(VOID);
} GU_PLATFORM;
extern GU_PLATFORM Gu;

VOID GuInit(EFI_BOOT_SERVICES *Bs, EFI_PCI_IO_PROTOCOL *Pci);
#ifdef GU_ENTRY_LATCHED
/* Only ColdCheck may latch, after all exact-card/cold/PROM checks. These
   values are private to port.c; the vendor core can only read/compare them. */
BOOLEAN GuLatchEntrySelectors(UINT32 Ss0, UINT32 Ss1);
BOOLEAN GuGetEntrySelectors(UINT32 *Ss0, UINT32 *Ss1);
BOOLEAN GuEntrySelectorsMatch(UINT32 Ss0, UINT32 Ss1);
#endif
#ifdef GU_ENTRY_LATCHED_SS1_FULL
/* The full policy owns the only permitted SS1 write phase. */
BOOLEAN GuSelectorPhase(UINT32 Phase);
#endif
BOOLEAN GuTargetConfig(const UINT32 *Config, UINTN Segment, UINTN Bus, UINTN Device, UINTN Function);
BOOLEAN GuSafeToReturn(VOID);
EFI_STATUS GuDmaAllocate(UINTN Bytes, VOID **Cpu, UINT64 *Dma);
EFI_STATUS GuDmaFree(VOID *Cpu, UINT64 Dma);
UINT32 GuRead32(UINT32 Offset);
/* Read-only capture helpers: never set Gu.fault, so an optional register or an
   absent extended-config space cannot poison the diagnostic stage. */
EFI_STATUS GuRead32Optional(UINT32 Offset, UINT32 *Value);
EFI_STATUS GuConfigReadOptional(EFI_PCI_IO_PROTOCOL *Pci, EFI_PCI_IO_PROTOCOL_WIDTH Width, UINT32 Offset, VOID *Value);
VOID GuWrite32(UINT32 Offset, UINT32 Value);
EFI_STATUS GuSavePci(VOID);
EFI_STATUS GuRestorePci(VOID);
EFI_STATUS GuFlr(VOID);
EFI_STATUS GuClearMaster(VOID);
EFI_STATUS GuEnableMaster(VOID);
EFI_STATUS GuConfigRead(EFI_PCI_IO_PROTOCOL_WIDTH Width, UINT32 Offset, VOID *Value);
EFI_STATUS GuConfigWrite(EFI_PCI_IO_PROTOCOL_WIDTH Width, UINT32 Offset, VOID *Value);
VOID GuStarted(VOID);
VOID GuQuiesced(VOID);
VOID GuLog(const char *Format, ...);
VOID GuLogText(const char *Text);
VOID GuCopyFromIo(VOID *Destination, const VOID *Source, size_t Bytes);
VOID *GuAlloc(size_t Bytes);
VOID GuFree(VOID *Memory);
VOID GuStall(UINTN Microseconds);
