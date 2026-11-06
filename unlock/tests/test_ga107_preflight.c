/* Real app + core on synthetic GA107 (10de:25ec) capture registers.
   Proves the diagnostic target never writes, never pins GA102 identities and
   records the fields a future family profile needs. */
#define GU_PREFLIGHT_FIXTURE
#include "test_app.c"
#undef main
#if GU_PREFLIGHT_ONLY != 1 && !defined(GU_EXPERIMENTAL_GA107)
#error GA107 test requires the read-only preflight path unless the experimental profile is selected
#endif

static UINT64 ga107_bar_base=0x90000000ULL;
static UINT64 ga107_bar_len=0x1000000ULL;
static UINT64 ga107_bar_granularity=32;

static EFI_STATUS EFIAPI ga107_bar(EFI_PCI_IO_PROTOCOL *p,UINT8 b,UINT64 *s,VOID **out) {
  EFI_STATUS status=bar_info(p,b,s,out);
  EFI_ACPI_ADDRESS_SPACE_DESCRIPTOR *r=*out;
  r->AddrRangeMin=ga107_bar_base;
  r->AddrLen=ga107_bar_len;
  r->AddrRangeMax=ga107_bar_base+ga107_bar_len-1;
  r->AddrSpaceGranularity=ga107_bar_granularity;
  return status;
}
static EFI_STATUS EFIAPI ga107_locate(EFI_LOCATE_SEARCH_TYPE t,EFI_GUID *g,VOID *key,UINTN *n,EFI_HANDLE **h) {
  if(!guid(g,&gg))return locate(t,g,key,n,h);
  *n=1;CHECK(!EFI_ERROR(allocate_pool(EfiLoaderData,sizeof(**h),(VOID **)h)));(*h)[0]=H(5);
  return EFI_SUCCESS;
}
/* One allowlisted register can be unreadable on real silicon; the capture
   must record the failure instead of poisoning the whole stage. */
static UINT32 unreadable_mmio=0xffffffffU;
static EFI_STATUS EFIAPI ga107_mem_read(EFI_PCI_IO_PROTOCOL *p,EFI_PCI_IO_PROTOCOL_WIDTH w,
    UINT8 bar,UINT64 offset,UINTN count,VOID *value) {
  if(w==EfiPciIoWidthUint32 && count==1 && offset==unreadable_mmio)return EFI_DEVICE_ERROR;
  return read_memory(p,w,bar,offset,count,value);
}
/* Synthetic GA107 config space: identity, PM/MSI/PCIe/MSI-X chain, BAR0 and
   ROM decode off. Revision and the MSI-X capability value are parameters so
   the test can show they are recorded rather than pinned. */
static void ga107_config(UINT32 revision,UINT32 msix) {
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
  /* Link Capabilities: 16 GT/s, x8. Link Status: 16 GT/s, x8. PCIe 4.0 x8 is
     the expected laptop dGPU link, but the capture accepts any value. Width
     fields encode the lane count directly (8 = x8). */
  *(UINT32 *)(config+0x84)=0x00000084;
  *(UINT32 *)(config+0x88)=0x00840140;
  *(UINT32 *)(config+0xc8)=msix;
}
static void ga107_setup_mode(UINT32 revision,UINT32 msix,enum app_case mode) {
  firmware_table_entries=2;
  app_setup(mode);
  ga107_config(revision,msix);
  *(UINT32 *)(config+0x100)=0xdeadbeefU;
  registers[0]=0xb77000a1U;
  registers[0x1183a4/4]=0x1800U;
  registers[PLM/4]=0xffffff8fU;
#ifdef GU_EXPERIMENTAL_GA107
  /* RUN06 cold values; the experimental profile latches them instead of
     assuming a fixed selector. */
  registers[SS0/4]=test_entry_ss0;
  registers[SS1/4]=test_entry_ss1;
#else
  registers[SS0/4]=0x03000062U;
  registers[SS1/4]=6U;
#endif
  /* Layout inputs from the kernel's own cold-state reads: VGA workspace with
     bit 3 clear (default top-of-FB base), MMU lock whose exclusive high end is
     not the FB top, so it is recorded but does not constrain the reservation. */
  registers[0x625f04/4]=0x00000001U;
  registers[0x1fa7c4/4]=0x00000030U;
  registers[0x1fa7c8/4]=0x0045cb8fU;
  registers[0x1fa7cc/4]=0x0000000fU;
  registers[0x1fa824/4]=0U;
  registers[0x1fa82c/4]=0x100000U;
  registers[0x1fa830/4]=0x16ffff0U;
  registers[0x823818/4]=0x0000000aU;
#ifndef GU_EXPERIMENTAL_GA107
  /* The read-only capture reports every NVGI image start. The experimental
     PROM hash is taken over the real 1 MiB dump, so the marker stays out. */
  memcpy((UINT8 *)registers+0x300000+0x2000,"NVGI",4);
#endif
  bs.LocateHandleBuffer=ga107_locate;
  pci.GetBarAttributes=ga107_bar;
  infos[0].HorizontalResolution=1920;
  infos[0].PixelsPerScanLine=2048;
  infos[0].VerticalResolution=1080;
  modes[0].FrameBufferBase=0x4000000000ULL;
  modes[0].FrameBufferSize=0x870000U;
}
static void ga107_setup(UINT32 revision,UINT32 msix) {
  ga107_setup_mode(revision,msix,APP_SUCCESS);
}
static EFI_STATUS ga107_run(void) {
  EFI_STATUS result=efi_main(H(1),&st);
  CHECK(!Gu.armed && !Gu.owned && !Gu.started && !Gu.allocations && !Gu.fault);
  CHECK(!fake.mmio_writes && !fake.pci_writes && !fake.flrs && !fake.maps);
  CHECK(!fake.master_enables && !fake.master_disables && !disconnect_calls && !exclusive_calls);
  CHECK(!key_calls && !attribute_enables && !prompt && !halted);
  CHECK(!Gu.profile_verified && !Gu.prom_verified);
  return result;
}
static BOOLEAN contains(const UINT8 *Haystack,UINTN Size,const char *Needle) {
  UINTN n=strlen(Needle);
  for(UINTN i=0;i+n<=Size;i++)if(!memcmp(Haystack+i,Needle,n))return TRUE;
  return FALSE;
}
static UINT32 capture_dword(const int Kind,UINTN Offset) {
  UINT32 value=0;memcpy(&value,capture_files[Kind]+Offset,4);return value;
}
#ifdef GU_EXACT_FIXTURE
#define main preflight_fixture_main
#endif
int main(void) {
  ga107_setup(0xa1,0x00050011);CHECK(ga107_run()==EFI_NOT_READY);
  CHECK(strstr(report_text,"BUILD MODE: GA107 DIAGNOSTIC PREFLIGHT"));
  CHECK(strstr(report_text,"GA107 identity: revision=0xa1"));
  CHECK(strstr(report_text,"base=0x90000000 size=0x1000000"));
  CHECK(strstr(report_text,"GA107 PROM sha256="));
  CHECK(strstr(report_text,"GA107 PROM image at +0x2000 bytes=1040384 sha256="));
  CHECK(strstr(report_text,"GA107 PROM[00]="));
  CHECK(strstr(report_text,"GA107 PROM image file: name=PROM.BIN bytes=1048576 status=0"));
  CHECK(prom_bytes==1048576 && !memcmp(prom_file,(UINT8 *)registers+0x300000,1048576));
  CHECK(strstr(report_text,"GA107 PROM pinned=0"));
  CHECK(strstr(report_text,"GA107 CAPTURE chip=0xb77000a1 memory=0x1800"));
  CHECK(strstr(report_text,"GA107 SecureBoot query:"));
  CHECK(strstr(report_text,"baseline=UNKNOWN") && strstr(report_text,"GA107 cold expected"));
  CHECK(strstr(report_text,"GA107 DIAGNOSTIC: gop_entries=1"));
  CHECK(strstr(report_text,"GA107 PCIe link: max=16GT x8 current=16GT x8"));
  CHECK(strstr(report_text,"GA107 ReBAR:") && strstr(report_text,"state=off (derived"));
  CHECK(strstr(report_text,"GA107 straps: pmc_boot0=0xb77000a1"));
  CHECK(strstr(report_text,"GA107 fuses: block not probed"));
  CHECK(strstr(report_text,"PCI display[0]") && strstr(report_text,"GA107 iGPU: absent"));
  CHECK(strstr(report_text,"GOP[0] pci status="));
  CHECK(strstr(report_text,"CHECK stage=firmware-tables status=0"));
  CHECK(strstr(report_text,"CHECK stage=full-capture status=0"));
  CHECK(strstr(report_text,"GA107 firmware tables: entries=2 acpi_rsdp=1 smbios3=1"));
  CHECK(strstr(report_text,"GA107 ACPI: tables=5 bytes=772 entry=XSDP"));
  CHECK(strstr(report_text,"GA107 ACPI extras: dsdt=1 facs=1"));
  CHECK(strstr(report_text,"GA107 ACPI file: name=ACPI.BIN bytes=772 status=0"));
  CHECK(capture_bytes[CAP_ACPI]==772 && !memcmp(capture_files[CAP_ACPI],"GUACPI01",8));
  CHECK(contains(capture_files[CAP_ACPI],capture_bytes[CAP_ACPI],"XSDT"));
  CHECK(contains(capture_files[CAP_ACPI],capture_bytes[CAP_ACPI],"FACP"));
  CHECK(contains(capture_files[CAP_ACPI],capture_bytes[CAP_ACPI],"DSDT"));
  CHECK(contains(capture_files[CAP_ACPI],capture_bytes[CAP_ACPI],"FACS"));
  CHECK(strstr(report_text,"GA107 SMBIOS: source=SMBIOS3 major=3 minor=2 structures=2 bytes=40"));
  CHECK(strstr(report_text,"GA107 SMBIOS file: name=SMBIOS.BIN bytes=60 status=0"));
  CHECK(capture_bytes[CAP_SMBIOS]==60 && !memcmp(capture_files[CAP_SMBIOS],"GUSMBIOS",8));
  CHECK(capture_files[CAP_SMBIOS][8]==3 && capture_files[CAP_SMBIOS][20]==0);
  CHECK(strstr(report_text,"GA107 EDID: records=1 bytes=128 source=active"));
  CHECK(strstr(report_text,"GA107 EDID file: name=EDID.BIN bytes=156 status=0"));
  CHECK(capture_bytes[CAP_EDID]==156 && !memcmp(capture_files[CAP_EDID],"GUEDID01",8));
  CHECK(capture_dword(CAP_EDID,8)==1 && capture_dword(CAP_EDID,16)==1);
  CHECK(capture_dword(CAP_EDID,20)==128 && capture_dword(CAP_EDID,24)==28);
  CHECK(!memcmp(capture_files[CAP_EDID]+28,edid_blob,8));
  CHECK(strstr(report_text,"GA107 config dump: name=CONFIG.BIN bytes=4096 valid=4096 status=0"));
  CHECK(capture_bytes[CAP_CONFIG]==4096);
  CHECK(capture_dword(CAP_CONFIG,0)==GU_BOARD_ID && capture_dword(CAP_CONFIG,0x2c)==GU_BOARD_SUBSYSTEM);
  CHECK(capture_dword(CAP_CONFIG,0x100)==0xdeadbeefU);
  CHECK(strstr(report_text,"GA107 PCI inventory: handles=1 recorded=1 failed=0"));
  CHECK(strstr(report_text,"GA107 PCI file: name=PCI.BIN bytes=288 status=0"));
  CHECK(capture_bytes[CAP_PCI]==288 && !memcmp(capture_files[CAP_PCI],"GUPCI001",8));
  CHECK(capture_dword(CAP_PCI,8)==1 && capture_dword(CAP_PCI,12)==272);
  CHECK(capture_dword(CAP_PCI,16)==0 && capture_dword(CAP_PCI,24)==GU_BOARD_ID);
  CHECK(capture_dword(CAP_PCI,32)==capture_dword(CAP_CONFIG,0));
  CHECK(strstr(report_text,"GA107 MMIO allowlist: entries=19 failed=0"));
  CHECK(strstr(report_text,"GA107 MMIO file: name=MMIO.BIN bytes=320 status=0"));
  CHECK(capture_bytes[CAP_MMIO]==320 && !memcmp(capture_files[CAP_MMIO],"GUMMIO01",8));
  BOOLEAN ss0=FALSE,memory=FALSE,vga=FALSE,mmu_hi=FALSE,readout=FALSE;
  for(UINTN i=0;i<19;i++) {
    UINT32 offset=capture_dword(CAP_MMIO,16+i*16),value=capture_dword(CAP_MMIO,20+i*16);
    if(offset==0x82381c && value==0x03000062U)ss0=TRUE;
    if(offset==0x1183a4 && value==0x1800U)memory=TRUE;
    if(offset==0x625f04 && value==0x1U)vga=TRUE;
    if(offset==0x1fa830 && value==0x16ffff0U)mmu_hi=TRUE;
    if(offset==0x823818 && value==0xaU)readout=TRUE;
  }
  CHECK(ss0 && memory && vga && mmu_hi && readout);
  /* Same arithmetic the kernel runs in unlock_transaction_layout: VGA base at
     the top of usable FB, top-locked MMU at the last MiB, 128 KiB WPR end. */
  CHECK(strstr(report_text,"GA107 layout estimate: fb_mb=0x1800 vga=0x1 vga_base=0x17ff00000 "
    "mmu_plm=0x45cb8f mmu_lo=0x100000 mmu_hi=0x16ffff0 mmu_valid=0 mmu_constrain=0 "
    "wpr_end=0x17ff00000 frts=0x17fe00000"));
  UINT32 probe=0;
  CHECK(!EFI_ERROR(GuRead32Optional(0x82381c,&probe)) && probe==0x03000062U);
  CHECK(EFI_ERROR(GuRead32Optional(0x1000004,&probe)));
  CHECK(!Gu.fault);
  CHECK(!EFI_ERROR(GuConfigReadOptional(&pci,EfiPciIoWidthUint32,0x100,&probe)) && probe==0xdeadbeefU);
  CHECK(EFI_ERROR(GuConfigReadOptional(&pci,EfiPciIoWidthUint32,0x1000,&probe)));
  CHECK(!Gu.fault);
  dispose_host_fixture();
  puts("PASS GA107 capture: unpinned identity/BAR/PROM recorded; no writes, DMA, reset or ownership");

  ga107_setup(0xb1,0x00070011);CHECK(ga107_run()==EFI_NOT_READY);
  CHECK(strstr(report_text,"GA107 identity: revision=0xb1"));
  CHECK(strstr(report_text,"GA107 PROM sha256="));
  dispose_host_fixture();
  puts("PASS GA107 accepts a different revision and MSI-X vector count");

  ga107_bar_base=0x91000000ULL;ga107_bar_len=0x2000000ULL;
  ga107_setup(0xa1,0x00050011);CHECK(ga107_run()==EFI_NOT_READY);
  CHECK(strstr(report_text,"base=0x91000000 size=0x2000000"));
  ga107_bar_base=0x90000000ULL;ga107_bar_len=0x1000000ULL;
  dispose_host_fixture();
  puts("PASS GA107 BAR0 placement and size are discovered rather than pinned");

  /* A full Resizable BAR mapping places the whole 6 GiB VRAM aperture above
     4 GiB with 64-bit granularity. The capture must record it and still read
     only the 1 MiB PROM window, never assuming the pinned GA102 base. */
  ga107_bar_base=0x200000000ULL;ga107_bar_len=0x200000000ULL;ga107_bar_granularity=64;
  ga107_setup(0xa1,0x00050011);CHECK(ga107_run()==EFI_NOT_READY);
  CHECK(strstr(report_text,"base=0x200000000 size=0x200000000") &&
    strstr(report_text,"gran=64"));
  CHECK(strstr(report_text,"GA107 ReBAR:") && strstr(report_text,"state=full"));
  CHECK(strstr(report_text,"above_4g=1"));
  ga107_bar_base=0x90000000ULL;ga107_bar_len=0x1000000ULL;ga107_bar_granularity=32;
  dispose_host_fixture();
  puts("PASS GA107 records a full Resizable BAR aperture above 4 GiB");

  /* Dynamic Graphics leaves the dGPU present but with memory decode off. The
     capture must still report identity and link from the raw config, name the
     state, and stop before any BAR0/PROM MMIO. */
  ga107_setup(0xa1,0x00050011);
  config[4]=config[5]=0;
  CHECK(EFI_ERROR(ga107_run()));
  CHECK(strstr(report_text,"GA107 identity: revision=0xa1"));
  CHECK(strstr(report_text,"GA107 PCIe link: max=16GT x8"));
  CHECK(strstr(report_text,"GA107 hybrid note:") && strstr(report_text,"command=0"));
  CHECK(!strstr(report_text,"GA107 BAR0:") && !strstr(report_text,"GA107 PROM sha256="));
  dispose_host_fixture();
  puts("PASS GA107 names an undecoded hybrid GPU and skips MMIO by design");

  ga107_setup(0xa1,0x00050011);
  UINT32 wrong=0x250410deU;memcpy(config,&wrong,4);
  CHECK(EFI_ERROR(ga107_run()));
  CHECK(!strstr(report_text,"GA107 BAR0:") && !strstr(report_text,"GA107 PROM sha256="));
  CHECK(strstr(report_text,"GA107 CAPTURE")==NULL);
  dispose_host_fixture();
  puts("PASS GA107 rejects a different device before any BAR or PROM read");

  ga107_setup(0xa1,0x00050011);
  UINT32 other=0x10de1454U;memcpy(config+0x2c,&other,4);
  CHECK(EFI_ERROR(ga107_run()));
  CHECK(!strstr(report_text,"GA107 BAR0:") && !strstr(report_text,"GA107 PROM sha256="));
  dispose_host_fixture();
  puts("PASS GA107 rejects a different subsystem before any BAR or PROM read");

  ga107_setup(0xa1,0x00000000U);CHECK(EFI_ERROR(ga107_run()));
  CHECK(!strstr(report_text,"GA107 BAR0:") && !strstr(report_text,"GA107 PROM sha256="));
  dispose_host_fixture();
  puts("PASS GA107 still requires the PCI capability chain to be structurally valid");

  ga107_bar_len=4096;ga107_setup(0xa1,0x00050011);CHECK(EFI_ERROR(ga107_run()));
  CHECK(!strstr(report_text,"GA107 BAR0:") && !strstr(report_text,"GA107 PROM sha256="));
  ga107_bar_len=0x1000000;dispose_host_fixture();
  puts("PASS GA107 rejects an aperture too small for the PROM window without reading it");

  /* A real XSDT can carry more than the old 33-entry cap. Capture must keep
     every entry within its byte budget instead of silently truncating. */
  acpi_extra_ssdts=40;ga107_setup(0xa1,0x00050011);CHECK(ga107_run()==EFI_NOT_READY);
  CHECK(strstr(report_text,"GA107 ACPI: tables=45 bytes=4292 entry=XSDP"));
  CHECK(strstr(report_text,"GA107 ACPI extras: dsdt=1 facs=1"));
  CHECK(strstr(report_text,"GA107 ACPI file: name=ACPI.BIN bytes=4292 status=0"));
  CHECK(capture_bytes[CAP_ACPI]==4292 && capture_dword(CAP_ACPI,8)==45);
  CHECK(contains(capture_files[CAP_ACPI],capture_bytes[CAP_ACPI],"SSDT"));
  acpi_extra_ssdts=0;
  dispose_host_fixture();
  puts("PASS GA107 keeps every ACPI table past the old cap");

  /* Firmware without ACPI/SMBIOS configuration tables still produces
     self-describing, empty capture files and does not fail the run. */
  ga107_setup(0xa1,0x00050011);st.NumberOfTableEntries=0;CHECK(ga107_run()==EFI_NOT_READY);
  CHECK(strstr(report_text,"GA107 firmware tables: entries=0 acpi_rsdp=0 smbios3=0"));
  CHECK(strstr(report_text,"GA107 ACPI: tables=0 bytes=16 entry=none"));
  CHECK(strstr(report_text,"GA107 ACPI extras: dsdt=0 facs=0"));
  CHECK(strstr(report_text,"GA107 ACPI file: name=ACPI.BIN bytes=16 status=0"));
  CHECK(strstr(report_text,"GA107 SMBIOS: source=none major=0 minor=0 structures=0 bytes=0"));
  CHECK(strstr(report_text,"GA107 SMBIOS file: name=SMBIOS.BIN bytes=20 status=0"));
  CHECK(capture_bytes[CAP_ACPI]==16 && !memcmp(capture_files[CAP_ACPI],"GUACPI01",8));
  CHECK(capture_bytes[CAP_SMBIOS]==20 && !memcmp(capture_files[CAP_SMBIOS],"GUSMBIOS",8));
  CHECK(capture_files[CAP_SMBIOS][8]==0);
  dispose_host_fixture();
  puts("PASS GA107 records empty firmware tables and keeps capturing");

  /* A single unreadable allowlisted register is recorded, not fatal: MMIO.BIN
     still lists every offset and the run proceeds to the next stage. */
  ga107_setup(0xa1,0x00050011);unreadable_mmio=0x1fa828U;pci.Mem.Read=ga107_mem_read;
  CHECK(EFI_ERROR(efi_main(H(1),&st)));
  CHECK(strstr(report_text,"GA107 MMIO allowlist: entries=19 failed=1"));
  CHECK(strstr(report_text,"CHECK stage=full-capture status=0"));
  /* The open-ended capture tolerates the failure, but the mandatory cold
     state read faults and must refuse with EFI_DEVICE_ERROR. */
  CHECK(strstr(report_text,"CHECK stage=diagnostic-cold-state status=0x8000000000000007"));
  CHECK(strstr(report_text,"GA107 PROM sha256="));
  CHECK(capture_bytes[CAP_MMIO]==320);
  BOOLEAN recorded=FALSE,ss0_ok=FALSE;
  for(UINTN i=0;i<19;i++) {
    UINT32 offset=capture_dword(CAP_MMIO,16+i*16),value=capture_dword(CAP_MMIO,20+i*16),
      status=capture_dword(CAP_MMIO,24+i*16);
    if(offset==0x1fa828 && !value && status)recorded=TRUE;
    if(offset==0x82381c && value==0x03000062U)ss0_ok=TRUE;
  }
  CHECK(recorded && ss0_ok);
  /* WPR2_HI is not a layout input, so the estimate still resolves. */
  CHECK(strstr(report_text,"frts=0x17fe00000"));
  unreadable_mmio=0xffffffffU;
  dispose_host_fixture();
  puts("PASS GA107 records an unreadable allowlisted register without aborting the capture");

  /* The MMU lock only constrains the reservation when its high end is the FB
     top; when it starts below the VGA base it lowers wpr_end and FRTS. */
  ga107_setup(0xa1,0x00050011);registers[0x1fa82c/4]=0x17ef000U;registers[0x1fa830/4]=0x1800000U;
  CHECK(ga107_run()==EFI_NOT_READY);
  CHECK(strstr(report_text,"mmu_valid=1 mmu_constrain=1 wpr_end=0x17ef00000 frts=0x17ee00000"));
  dispose_host_fixture();
  puts("PASS GA107 layout estimate follows a constraining top-locked MMU");

  /* VGA workspace bit 3 with a zero base falls back to FB - 128 KiB, which
     moves both wpr_end and FRTS by the same 128 KiB. */
  ga107_setup(0xa1,0x00050011);registers[0x625f04/4]=0x00000008U;
  registers[0x1fa830/4]=0U; /* no lock at the FB top: vga base alone decides */
  CHECK(ga107_run()==EFI_NOT_READY);
  CHECK(strstr(report_text,"vga_base=0x17ffe0000 mmu_plm=0x45cb8f"));
  CHECK(strstr(report_text,"mmu_valid=0 mmu_constrain=0 wpr_end=0x17ffe0000 frts=0x17fee0000"));
  dispose_host_fixture();
  puts("PASS GA107 layout estimate follows the VGA workspace fallback");

  /* An unreadable layout input degrades to one report line instead of a wrong
     estimate or a failed capture. */
  ga107_setup(0xa1,0x00050011);unreadable_mmio=0x625f04U;pci.Mem.Read=ga107_mem_read;
  CHECK(ga107_run()==EFI_NOT_READY);
  CHECK(strstr(report_text,"GA107 MMIO allowlist: entries=19 failed=1"));
  CHECK(strstr(report_text,"GA107 layout estimate: unavailable"));
  CHECK(strstr(report_text,"CHECK stage=full-capture status=0"));
  unreadable_mmio=0xffffffffU;
  dispose_host_fixture();
  puts("PASS GA107 reports an unavailable layout estimate instead of guessing");
  return 0;
}
