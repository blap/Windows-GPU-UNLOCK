/* Real app + core on synthetic GB206 (10de:2d04) capture registers.
   Proves the Blackwell diagnostic never writes, never arms, reads only the
   architecturally stable PMC BOOT_0/1 MMIO pair and skips the unverified
   PROM window unless the build opts in. */
#define GU_PREFLIGHT_FIXTURE
#include "test_app.c"
#undef main
#if GU_PREFLIGHT_ONLY != 1
#error GB206 test requires the read-only preflight path; no experimental build exists
#endif

static UINT64 gb206_bar_base=0x90000000ULL;
static UINT64 gb206_bar_len=0x1000000ULL;
static UINT64 gb206_bar_granularity=32;

static EFI_STATUS EFIAPI gb206_bar(EFI_PCI_IO_PROTOCOL *p,UINT8 b,UINT64 *s,VOID **out) {
  EFI_STATUS status=bar_info(p,b,s,out);
  EFI_ACPI_ADDRESS_SPACE_DESCRIPTOR *r=*out;
  r->AddrRangeMin=gb206_bar_base;
  r->AddrLen=gb206_bar_len;
  r->AddrRangeMax=gb206_bar_base+gb206_bar_len-1;
  r->AddrSpaceGranularity=gb206_bar_granularity;
  return status;
}
static EFI_STATUS EFIAPI gb206_locate(EFI_LOCATE_SEARCH_TYPE t,EFI_GUID *g,VOID *key,UINTN *n,EFI_HANDLE **h) {
  if(!guid(g,&gg))return locate(t,g,key,n,h);
  *n=1;CHECK(!EFI_ERROR(allocate_pool(EfiLoaderData,sizeof(**h),(VOID **)h)));(*h)[0]=H(5);
  return EFI_SUCCESS;
}
/* Blackwell MMIO contract: only PMC BOOT_0/1 may be read. Any Ampere offset
   reaching Mem.Read is a containment bug, not a capture failure. */
static EFI_STATUS EFIAPI gb206_strict_mem_read(EFI_PCI_IO_PROTOCOL *p,EFI_PCI_IO_PROTOCOL_WIDTH w,
    UINT8 bar,UINT64 offset,UINTN count,VOID *value) {
  CHECK(offset==0 || offset==4);
  return read_memory(p,w,bar,offset,count,value);
}
static UINT32 unreadable_mmio=0xffffffffU;
static EFI_STATUS EFIAPI gb206_mem_read(EFI_PCI_IO_PROTOCOL *p,EFI_PCI_IO_PROTOCOL_WIDTH w,
    UINT8 bar,UINT64 offset,UINTN count,VOID *value) {
  CHECK(offset==0 || offset==4);
  if(w==EfiPciIoWidthUint32 && count==1 && offset==unreadable_mmio)return EFI_DEVICE_ERROR;
  return read_memory(p,w,bar,offset,count,value);
}
/* Synthetic GB206 config space: identity, PM/MSI/PCIe/MSI-X chain, BAR0 and
   ROM decode off. Revision and the MSI-X capability value are parameters so
   the test shows they are recorded rather than pinned. */
static void gb206_config(UINT32 revision,UINT32 msix) {
  memset(config,0,sizeof(config));
  UINT32 identity=GU_BOARD_ID,subsystem=GU_BOARD_SUBSYSTEM;
  memcpy(config,&identity,4);memcpy(config+0x2c,&subsystem,4);
  *(UINT32 *)(config+4)=0x00100003;
  *(UINT32 *)(config+8)=0x03000000U|revision;
  *(UINT32 *)(config+12)=0x00800010;
  *(UINT32 *)(config+0x10)=0x84000000;
  *(UINT32 *)(config+0x14)=0x0000000c;
  *(UINT32 *)(config+0x18)=0x00000060;
  *(UINT32 *)(config+0x1c)=0x0000000c;
  *(UINT32 *)(config+0x20)=0x00000064;
  *(UINT32 *)(config+0x24)=0x00005001;
  *(UINT32 *)(config+0x30)=0x85000000;config[0x34]=0x60;config[0x3c]=0xff;
  *(UINT32 *)(config+0x60)=0x48036801;
  *(UINT32 *)(config+0x68)=0x00807805;
  *(UINT32 *)(config+0x78)=0x0012c810;
  *(UINT32 *)(config+0x7c)=0x112c8de1;
  *(UINT32 *)(config+0x80)=0x00092930;
  /* Link Capabilities/Status: 16 GT/s x16, the expected desktop dGPU link.
     The capture accepts any value; width fields encode the lane count. */
  *(UINT32 *)(config+0x84)=0x00000104;
  *(UINT32 *)(config+0x88)=0x01040140;
  *(UINT32 *)(config+0xc8)=msix;
}
static void gb206_setup(UINT32 revision,UINT32 msix) {
  firmware_table_entries=2;
  app_setup(APP_SUCCESS);
  gb206_config(revision,msix);
  *(UINT32 *)(config+0x100)=0xdeadbeefU;
  /* Synthetic Blackwell PMC straps; the values are recorded, never pinned. */
  registers[0]=0x1b8000a1U;
  registers[1]=0x00000000U;
#ifdef GU_GB206_PROM_CAPTURE
  memcpy((UINT8 *)registers+0x300000+0x2000,"NVGI",4);
#endif
  bs.LocateHandleBuffer=gb206_locate;
  pci.GetBarAttributes=gb206_bar;
  pci.Mem.Read=gb206_strict_mem_read;
  infos[0].HorizontalResolution=2560;
  infos[0].PixelsPerScanLine=2560;
  infos[0].VerticalResolution=1440;
  modes[0].FrameBufferBase=0x4000000000ULL;
  modes[0].FrameBufferSize=0xe10000U;
}
static EFI_STATUS gb206_run(void) {
  EFI_STATUS result=efi_main(H(1),&st);
  CHECK(!Gu.armed && !Gu.owned && !Gu.started && !Gu.allocations && !Gu.fault);
  CHECK(!fake.mmio_writes && !fake.pci_writes && !fake.flrs && !fake.maps);
  CHECK(!fake.master_enables && !fake.master_disables && !disconnect_calls && !exclusive_calls);
  CHECK(!key_calls && !attribute_enables && !prompt && !halted);
  CHECK(!Gu.profile_verified && !Gu.prom_verified);
  return result;
}
static UINT32 capture_dword(const int Kind,UINTN Offset) {
  UINT32 value=0;memcpy(&value,capture_files[Kind]+Offset,4);return value;
}
#ifdef GU_EXACT_FIXTURE
#define main preflight_fixture_main
#endif
int main(void) {
  gb206_setup(0xa1,0x00050011);CHECK(gb206_run()==EFI_NOT_READY);
  CHECK(strstr(report_text,"BUILD MODE: GB206 DIAGNOSTIC PREFLIGHT"));
  CHECK(strstr(report_text,"RTX5060Ti 16GB (10de:2d04)"));
  CHECK(strstr(report_text,"GB206 identity: revision=0xa1"));
  CHECK(strstr(report_text,"base=0x90000000 size=0x1000000"));
  CHECK(strstr(report_text,"GB206 CAPTURE chip=0x1b8000a1 pmc_boot1=0 read_status=0/0"));
  CHECK(strstr(report_text,"GB206 Blackwell: Ampere selector/GFW/WPR2 offsets are not read"));
  CHECK(strstr(report_text,"DIAGNOSTIC PREFLIGHT ONLY: cannot arm"));
  /* The unverified Blackwell PROM window is skipped before any read. */
#ifndef GU_GB206_PROM_CAPTURE
  CHECK(strstr(report_text,"GB206 PROM capture skipped"));
  CHECK(!strstr(report_text,"PROM sha256=") && prom_bytes==0);
#else
  CHECK(strstr(report_text,"GB206 PROM sha256="));
  CHECK(strstr(report_text,"GB206 PROM image at +0x2000 bytes=1040384 sha256="));
  CHECK(strstr(report_text,"GB206 PROM image file: name=PROM.BIN bytes=1048576 status=0"));
  CHECK(prom_bytes==1048576 && !memcmp(prom_file,(UINT8 *)registers+0x300000,1048576));
  CHECK(strstr(report_text,"GB206 PROM pinned=0"));
#endif
  /* No Ampere layout arithmetic on Blackwell. */
  CHECK(!strstr(report_text,"layout estimate"));
  CHECK(strstr(report_text,"GB206 SecureBoot query:"));
  CHECK(strstr(report_text,"GB206 DIAGNOSTIC: gop_entries=1"));
  CHECK(strstr(report_text,"GB206 PCIe link: max=16GT x16 current=16GT x16"));
  CHECK(strstr(report_text,"GB206 ReBAR:") && strstr(report_text,"state=off (derived"));
  CHECK(strstr(report_text,"GB206 iGPU: absent"));
  CHECK(strstr(report_text,"CHECK stage=firmware-tables status=0"));
  CHECK(strstr(report_text,"CHECK stage=full-capture status=0"));
  CHECK(strstr(report_text,"GB206 firmware tables: entries=2 acpi_rsdp=1 smbios3=1"));
  CHECK(strstr(report_text,"GB206 ACPI file: name=ACPI.BIN bytes=772 status=0"));
  CHECK(strstr(report_text,"GB206 SMBIOS file: name=SMBIOS.BIN bytes=60 status=0"));
  CHECK(strstr(report_text,"GB206 EDID file: name=EDID.BIN bytes=156 status=0"));
  CHECK(strstr(report_text,"GB206 config dump: name=CONFIG.BIN bytes=4096 valid=4096 status=0"));
  CHECK(capture_bytes[CAP_CONFIG]==4096);
  CHECK(capture_dword(CAP_CONFIG,0)==GU_BOARD_ID && capture_dword(CAP_CONFIG,0x2c)==GU_BOARD_SUBSYSTEM);
  CHECK(capture_dword(CAP_CONFIG,0x100)==0xdeadbeefU);
  CHECK(strstr(report_text,"GB206 PCI inventory: handles=1 recorded=1 failed=0"));
  CHECK(capture_bytes[CAP_PCI]==288 && !memcmp(capture_files[CAP_PCI],"GUPCI001",8));
  /* Minimal Blackwell MMIO allowlist: PMC BOOT_0/1 only. */
  CHECK(strstr(report_text,"GB206 MMIO allowlist: entries=2 failed=0"));
  CHECK(strstr(report_text,"GB206 MMIO file: name=MMIO.BIN bytes=48 status=0"));
  CHECK(capture_bytes[CAP_MMIO]==48 && !memcmp(capture_files[CAP_MMIO],"GUMMIO01",8));
  CHECK(capture_dword(CAP_MMIO,16)==0 && capture_dword(CAP_MMIO,20)==0x1b8000a1U);
  CHECK(capture_dword(CAP_MMIO,32)==4 && capture_dword(CAP_MMIO,36)==0);
  UINT32 probe=0;
  pci.Mem.Read=read_memory;
  CHECK(!EFI_ERROR(GuRead32Optional(0,&probe)) && probe==0x1b8000a1U);
  CHECK(EFI_ERROR(GuRead32Optional(0x1000004,&probe)));
  CHECK(!Gu.fault);
  dispose_host_fixture();
  puts("PASS GB206 capture: identity/BAR recorded; PMC-only MMIO; no writes, DMA, reset or ownership");

  gb206_setup(0xb1,0x00070011);CHECK(gb206_run()==EFI_NOT_READY);
  CHECK(strstr(report_text,"GB206 identity: revision=0xb1"));
  dispose_host_fixture();
  puts("PASS GB206 accepts a different revision and MSI-X vector count");

  gb206_bar_base=0x91000000ULL;gb206_bar_len=0x2000000ULL;
  gb206_setup(0xa1,0x00050011);CHECK(gb206_run()==EFI_NOT_READY);
  CHECK(strstr(report_text,"base=0x91000000 size=0x2000000"));
  gb206_bar_base=0x90000000ULL;gb206_bar_len=0x1000000ULL;
  dispose_host_fixture();
  puts("PASS GB206 BAR0 placement and size are discovered rather than pinned");

  /* A full Resizable BAR mapping places the whole 16 GiB VRAM aperture above
     4 GiB with 64-bit granularity. The capture records it without assuming
     any pinned base. */
  gb206_bar_base=0x200000000ULL;gb206_bar_len=0x400000000ULL;gb206_bar_granularity=64;
  gb206_setup(0xa1,0x00050011);CHECK(gb206_run()==EFI_NOT_READY);
  CHECK(strstr(report_text,"base=0x200000000 size=0x400000000") &&
    strstr(report_text,"gran=64"));
  CHECK(strstr(report_text,"GB206 ReBAR:") && strstr(report_text,"state=full"));
  CHECK(strstr(report_text,"above_4g=1"));
  gb206_bar_base=0x90000000ULL;gb206_bar_len=0x1000000ULL;gb206_bar_granularity=32;
  dispose_host_fixture();
  puts("PASS GB206 records a full Resizable BAR aperture above 4 GiB");

  /* Memory decode off: identity and link still come from raw config; the
     capture names the state and stops before any BAR0 MMIO. */
  gb206_setup(0xa1,0x00050011);
  config[4]=config[5]=0;
  CHECK(EFI_ERROR(gb206_run()));
  CHECK(strstr(report_text,"GB206 identity: revision=0xa1"));
  CHECK(strstr(report_text,"GB206 PCIe link: max=16GT x16"));
  CHECK(strstr(report_text,"GB206 hybrid note:") && strstr(report_text,"command=0"));
  CHECK(!strstr(report_text,"GB206 BAR0:") && !strstr(report_text,"GB206 CAPTURE"));
  dispose_host_fixture();
  puts("PASS GB206 names an undecoded GPU and skips MMIO by design");

  gb206_setup(0xa1,0x00050011);
  UINT32 wrong=0x250410deU;memcpy(config,&wrong,4);
  CHECK(EFI_ERROR(gb206_run()));
  CHECK(!strstr(report_text,"GB206 BAR0:") && !strstr(report_text,"GB206 CAPTURE"));
  dispose_host_fixture();
  puts("PASS GB206 rejects a different device before any BAR read");

  gb206_setup(0xa1,0x00050011);
  UINT32 other=0x53541462U;memcpy(config+0x2c,&other,4);
  CHECK(EFI_ERROR(gb206_run()));
  CHECK(!strstr(report_text,"GB206 BAR0:") && !strstr(report_text,"GB206 CAPTURE"));
  dispose_host_fixture();
  puts("PASS GB206 rejects a different subsystem (sister MSI variant) before any BAR read");

  gb206_setup(0xa1,0x00000000U);CHECK(EFI_ERROR(gb206_run()));
  CHECK(!strstr(report_text,"GB206 BAR0:") && !strstr(report_text,"GB206 CAPTURE"));
  dispose_host_fixture();
  puts("PASS GB206 still requires the PCI capability chain to be structurally valid");

  gb206_bar_len=4096;gb206_setup(0xa1,0x00050011);CHECK(EFI_ERROR(gb206_run()));
  CHECK(!strstr(report_text,"GB206 BAR0:") && !strstr(report_text,"GB206 CAPTURE"));
  gb206_bar_len=0x1000000;dispose_host_fixture();
  puts("PASS GB206 rejects an aperture too small for the register window without reading it");

  acpi_extra_ssdts=40;gb206_setup(0xa1,0x00050011);CHECK(gb206_run()==EFI_NOT_READY);
  CHECK(strstr(report_text,"GB206 ACPI: tables=45 bytes=4292 entry=XSDP"));
  CHECK(capture_bytes[CAP_ACPI]==4292 && capture_dword(CAP_ACPI,8)==45);
  acpi_extra_ssdts=0;
  dispose_host_fixture();
  puts("PASS GB206 keeps every ACPI table past the old cap");

  gb206_setup(0xa1,0x00050011);st.NumberOfTableEntries=0;CHECK(gb206_run()==EFI_NOT_READY);
  CHECK(strstr(report_text,"GB206 firmware tables: entries=0 acpi_rsdp=0 smbios3=0"));
  CHECK(strstr(report_text,"GB206 ACPI: tables=0 bytes=16 entry=none"));
  CHECK(strstr(report_text,"GB206 SMBIOS: source=none major=0 minor=0 structures=0 bytes=0"));
  CHECK(capture_bytes[CAP_ACPI]==16 && capture_bytes[CAP_SMBIOS]==20);
  dispose_host_fixture();
  puts("PASS GB206 records empty firmware tables and keeps capturing");

  /* An unreadable PMC BOOT_1 is recorded in MMIO.BIN, then the mandatory
     cold-state read refuses with EFI_DEVICE_ERROR instead of guessing. */
  gb206_setup(0xa1,0x00050011);unreadable_mmio=4;pci.Mem.Read=gb206_mem_read;
  CHECK(EFI_ERROR(efi_main(H(1),&st)));
  CHECK(strstr(report_text,"GB206 MMIO allowlist: entries=2 failed=1"));
  CHECK(strstr(report_text,"CHECK stage=full-capture status=0"));
  CHECK(strstr(report_text,"CHECK stage=diagnostic-cold-state status=0x8000000000000007"));
  CHECK(capture_bytes[CAP_MMIO]==48);
  CHECK(capture_dword(CAP_MMIO,32)==4 && !capture_dword(CAP_MMIO,36) && capture_dword(CAP_MMIO,40));
  CHECK(capture_dword(CAP_MMIO,16)==0 && capture_dword(CAP_MMIO,20)==0x1b8000a1U);
  unreadable_mmio=0xffffffffU;
  dispose_host_fixture();
  puts("PASS GB206 records an unreadable PMC strap and refuses the cold state");
  return 0;
}