/* Modified 2026-10-19/20 for Windows GPU UNLOCK; changes documented in CHANGES.md. */ /* The actual app, core, compatibility and port run together; firmware services are fake. */
#define main transaction_fixture_main
#define GuLog FixtureLog
#define GuLogText FixtureLogText
#include "test_efi_transaction.c"
#undef main
#undef GuLog
#undef GuLogText
#include "../app.h"
#include <Protocol/LoadedImage.h>
#include <Protocol/SimpleFileSystem.h>
#include <Protocol/GraphicsOutput.h>
#include <Protocol/DriverBinding.h>
#include <Protocol/EdidActive.h>
#include <Protocol/EdidDiscovered.h>
#include <Guid/Acpi.h>
#include <Guid/SmBios.h>
#include <Guid/FileInfo.h>
#include <Guid/GlobalVariable.h>
#include <IndustryStandard/Acpi.h>
#include <setjmp.h>
enum app_case { APP_SUCCESS, APP_ESCAPE, APP_TIMEOUT, APP_OLD_KEY, APP_OWNER,
 APP_SECUREBOOT, APP_DUPLICATE, APP_BAD_BAR, APP_BAD_GOP, APP_RTX_GOP,
 APP_NO_USB, APP_SHORT_WRITE, APP_FLUSH, APP_BAD_SIZE, APP_BAD_HASH,
 APP_BAD_PROM, APP_WATCHDOG, APP_BME, APP_DIRTY, APP_UNMAP, APP_LOG_DIRTY,
 APP_CONFIG, APP_OWNER_RACE, APP_SELECTOR, APP_FINAL_LOG, APP_CLOSE, APP_BAR_MAX, APP_BAR_CHECKSUM,
 APP_EDK2_BAR, APP_BAD_ALIGNMENT, APP_ZERO_INFO, APP_QUERY_ERROR, APP_QUERY_SHORT,
 APP_QUERY_NULL, APP_QUERY_RGB, APP_ZERO_PHYSICAL, APP_SHORT_INFO, APP_QUERY_MISSING,
 APP_QUERY_FREE, APP_QUERY_MODE_CHANGE, APP_QUERY_FB_CHANGE, APP_QUERY_RECHECK,
 APP_QUERY_FORWARD, APP_QUERY_FORWARD_REVERSED, APP_QUERY_OTHER_CONSOLE, APP_QUERY_GEOMETRY, APP_QUERY_LATE,
 APP_CACHED_RGB, APP_FWSEC_NO_WPR, APP_FWSEC_PIO_UNAVAILABLE, APP_FWSEC_DIAG_LOG,
 APP_HANDOFF, APP_HANDOFF_ESCAPE, APP_HANDOFF_TIMEOUT, APP_HANDOFF_MULTI,
 APP_HANDOFF_BINDING, APP_HANDOFF_IMAGE, APP_HANDOFF_CHILD, APP_HANDOFF_BAD_CHILD,
 APP_HANDOFF_OTHER_CHILD, APP_HANDOFF_CHANGED, APP_HANDOFF_FAIL, APP_HANDOFF_NOOP,
 APP_HANDOFF_REBIND, APP_HANDOFF_CONFIG, APP_HANDOFF_DISPLAY, APP_HANDOFF_PROM,
 APP_HANDOFF_MISSING_PCI, APP_HANDOFF_REPLACED_PCI, APP_HANDOFF_BME,
 APP_HANDOFF_LOG, APP_HANDOFF_CLOSE, APP_HANDOFF_LATE_MISSING, APP_HANDOFF_LATE_REPLACED,
 APP_DECODE_BOTH, APP_DECODE_IO, APP_DECODE_OTHER, APP_DECODE_BME, APP_DECODE_GET_ERROR,
 APP_DECODE_UNSUPPORTED, APP_DECODE_ENABLE_ERROR, APP_DECODE_NOOP, APP_DECODE_PARTIAL,
 APP_DECODE_EXTRA_BME, APP_DECODE_LOG_FAIL, APP_DECODE_READ_FAIL, APP_DECODE_NO_API,
 APP_DECODE_SUPPORT_ERROR, APP_DECODE_ENABLE_ERROR_MATCH,
 APP_MASTER_ENABLE_ERROR, APP_MASTER_DISABLE_ERROR, APP_MASTER_ENABLE_ERROR_CLEAR_BAD, APP_COUNT };
static const char *app_names[]={"success","escape","timeout","old-key","driver-owner",
 "secure-boot","duplicate-target","bad-bar","unknown-gop","rtx-gop","not-usb",
 "partial-report-write","report-flush","asset-size","asset-hash","prom-hash",
 "watchdog","bme-readback","fwsec-timeout","unmap-failure","log-after-start","config-guard","owner-notify-race",
 "selector-lost","final-log-failure","report-close-failure","bar-max","bar-checksum","edk2-bar-alignment","bad-bar-alignment",
 "console-zero-info","console-query-error","console-query-short","console-query-null","console-query-rgb",
 "physical-zero-info","console-short-info","console-no-query","console-query-free-error",
 "console-query-mode-change","console-query-framebuffer-change","console-query-recheck",
 "console-forwarded-intel","console-forwarded-reversed","console-forwarded-wrong-handle",
 "console-forwarded-wrong-geometry","console-query-after-start","console-cached-rgb",
 "pio-unavailable-no-wpr-retains","pio-unavailable-fwsec-success","fwsec-diagnostic-log-failure",
 "handoff-success","handoff-escape","handoff-timeout","handoff-multiple-owner",
 "handoff-bad-binding","handoff-bad-image","handoff-child-refused","handoff-intel-child",
 "handoff-other-protocol-child","handoff-owner-changed","handoff-stop-failure","handoff-stop-noop",
 "handoff-new-owner","handoff-memory-decode-restored","handoff-display-change","handoff-prom-change",
 "handoff-pci-missing","handoff-pci-replaced","handoff-bme-failure","handoff-log-failure","handoff-close-failure",
 "handoff-pci-lost-before-claim","handoff-pci-replaced-before-claim",
 "decode-io-memory","decode-io-only","decode-extra-config-change","decode-preexisting-bme",
 "decode-get-error","decode-unsupported","decode-enable-error","decode-enable-noop",
 "decode-partial-result","decode-unwanted-bme","decode-intent-log-failure","decode-readback-error","decode-missing-api",
 "decode-support-query-error","decode-enable-error-matching-readback",
 "master-enable-error-after-write","master-disable-error-retains","master-nonstarted-bad-hardware-cleanup"};
static enum app_case app_mode;
static EFI_SYSTEM_TABLE st;
static EFI_RUNTIME_SERVICES rt;
static EFI_SIMPLE_TEXT_OUTPUT_PROTOCOL conout;
static EFI_SIMPLE_TEXT_INPUT_PROTOCOL conin;
static EFI_LOADED_IMAGE_PROTOCOL loaded;
static EFI_LOADED_IMAGE_PROTOCOL owner_image;
static EFI_DRIVER_BINDING_PROTOCOL owner_binding;
static EFI_PCI_IO_PROTOCOL replacement_pci;
static BOOLEAN bound,late_pci_change;
static UINTN disconnect_calls,connect_calls;
static UINTN attribute_enables;
static UINT64 enabled_attributes;
static EFI_SIMPLE_FILE_SYSTEM_PROTOCOL fs;
static EFI_GRAPHICS_OUTPUT_PROTOCOL gops[2];
static EFI_GRAPHICS_OUTPUT_PROTOCOL_MODE modes[2];
static EFI_GRAPHICS_OUTPUT_MODE_INFORMATION infos[2];
static EFI_GUID pg=EFI_PCI_IO_PROTOCOL_GUID,lg=EFI_LOADED_IMAGE_PROTOCOL_GUID,
  dg=EFI_DEVICE_PATH_PROTOCOL_GUID,fg=EFI_SIMPLE_FILE_SYSTEM_PROTOCOL_GUID,
  gg=EFI_GRAPHICS_OUTPUT_PROTOCOL_GUID,ig=EFI_FILE_INFO_ID,bg=EFI_DRIVER_BINDING_PROTOCOL_GUID,
  eag=EFI_EDID_ACTIVE_PROTOCOL_GUID,edg=EFI_EDID_DISCOVERED_PROTOCOL_GUID,
  acpi_guid=EFI_ACPI_20_TABLE_GUID,smbios3_guid=SMBIOS3_TABLE_GUID;
static const UINT8 intel_path[]={2,1,12,0,0xd0,0x41,3,0xa,0,0,0,0,1,1,6,0,0,2,2,3,8,0,0x11,0x43,1,0x80,0x7f,0xff,4,0};
static const UINT8 rtx_path[]={2,1,12,0,0xd0,0x41,3,0xa,0,0,0,0,1,1,6,0,0,1,1,1,6,0,0,0,0x7f,0xff,4,0};
static UINT8 usb_path[]={3,5,6,0,1,0,0x7f,0xff,4,0};
#define H(n) ((EFI_HANDLE)(UINTN)(n))
typedef struct {EFI_FILE_PROTOCOL protocol;int kind;UINTN position;BOOLEAN open;} FILE_FAKE;
static FILE_FAKE files[16]; /* root, parent, run, report, five assets, PROM.BIN, six captures */
static UINT8 prom_file[1048576];
static UINTN prom_bytes;
enum { CAP_ACPI=10, CAP_SMBIOS=11, CAP_EDID=12, CAP_CONFIG=13, CAP_PCI=14, CAP_MMIO=15 };
static UINT8 capture_files[16][8192];
static UINTN capture_bytes[16];
static GU_ASSET originals[5];
static UINT32 captured_config[64];
/* Synthetic firmware tables: RSDP -> XSDT -> {FACP, SSDT...}, with the FACP
   pointing at the DSDT and FACS the way real firmware does, plus one SMBIOS3
   entry point with a BIOS structure and end-of-table marker. */
static UINT8 acpi_rsdp[36],acpi_xsdt[36+48*8],acpi_facp[276],acpi_dsdt[256],acpi_facs[64];
static UINT8 acpi_ssdt[48][64];
static UINTN acpi_extra_ssdts;
static UINT8 smbios_eps[24],smbios_table[64];
static EFI_CONFIGURATION_TABLE config_tables[2];
static EFI_EDID_ACTIVE_PROTOCOL edid_active[2];
static EFI_EDID_DISCOVERED_PROTOCOL edid_discovered[2];
static UINT8 edid_blob[128];
static UINTN firmware_table_entries=2;
static UINTN exclusive_calls,close_protocol_calls,key_calls,watchdog_calls,report_bytes,file_closes;
static UINTN query_calls;
static VOID *query_allocation;
static char report_text[262144];
static EFI_TPL current_tpl;
static BOOLEAN exclusive,halted,key_sent,key_reset,prompt,run_created,owner_raced;
static jmp_buf escape_halt;
static int guid(EFI_GUID *a,EFI_GUID *b){return !memcmp(a,b,sizeof(*a));}
static void narrow(char *d,UINTN n,CHAR16 *s){UINTN i=0;while(i+1<n && s[i]){d[i]=(char)s[i];i++;}d[i]=0;}
static EFI_STATUS EFIAPI app_output(EFI_SIMPLE_TEXT_OUTPUT_PROTOCOL *p,CHAR16 *s) {
  CHECK(p==&conout);char text[2048];narrow(text,sizeof(text),s);
  UINTN used=strlen(fake.log),n=strlen(text);if(n<sizeof(fake.log)-used)memcpy(fake.log+used,text,n+1);
  if(strstr(fake.log,"Press U to attempt"))prompt=TRUE;
  if(strstr(fake.log,"POWER OFF"))halted=TRUE;
  return EFI_SUCCESS;
}
static EFI_STATUS EFIAPI input_reset(EFI_SIMPLE_TEXT_INPUT_PROTOCOL *p,BOOLEAN extended) {
  CHECK(p==&conin && !extended);key_reset=TRUE;key_sent=FALSE;return EFI_SUCCESS;
}
static EFI_STATUS EFIAPI read_key(EFI_SIMPLE_TEXT_INPUT_PROTOCOL *p,EFI_INPUT_KEY *key) {
  CHECK(p==&conin);key_calls++;
  if(!prompt || key_sent || app_mode==APP_TIMEOUT || app_mode==APP_OLD_KEY || app_mode==APP_HANDOFF_TIMEOUT)return EFI_NOT_READY;
  BOOLEAN cancel=app_mode==APP_ESCAPE || app_mode==APP_HANDOFF_ESCAPE;
  CHECK(key_reset);key_sent=TRUE;key->ScanCode=cancel?0x17:0;
  key->UnicodeChar=cancel?0:'U';return EFI_SUCCESS;
}
static EFI_STATUS EFIAPI app_stall(UINTN n) {
  if(halted)longjmp(escape_halt,1);return stall(n);
}
static EFI_STATUS EFIAPI watchdog(UINTN timeout,UINT64 code,UINTN bytes,CHAR16 *data) {
  CHECK(!timeout && !code && !bytes && !data);watchdog_calls++;
  return app_mode==APP_WATCHDOG?EFI_DEVICE_ERROR:EFI_SUCCESS;
}
static EFI_STATUS EFIAPI get_variable(CHAR16 *name,EFI_GUID *g,UINT32 *attributes,UINTN *n,VOID *data) {
  char text[64];narrow(text,sizeof(text),name);CHECK(!strcmp(text,"SecureBoot") && g && *n==1);
  if(attributes)*attributes=6;*(UINT8 *)data=app_mode==APP_SECUREBOOT;*n=1;return EFI_SUCCESS;
}
static EFI_STATUS EFIAPI locate(EFI_LOCATE_SEARCH_TYPE search,EFI_GUID *g,VOID *key,UINTN *n,EFI_HANDLE **h) {
  CHECK(search==ByProtocol && !key);
  if(guid(g,&eag) || guid(g,&edg)) {
    *n=1;CHECK(!EFI_ERROR(allocate_pool(EfiLoaderData,sizeof(**h),(VOID **)h)));(*h)[0]=H(5);return EFI_SUCCESS;
  }
  *n=guid(g,&pg)?(app_mode==APP_DUPLICATE?2:1):2;
  CHECK(guid(g,&pg) || guid(g,&gg));CHECK(!EFI_ERROR(allocate_pool(EfiLoaderData,*n*sizeof(**h),(VOID **)h)));
  for(UINTN i=0;i<*n;i++)(*h)[i]=guid(g,&pg)?H(3+i):
    app_mode==APP_QUERY_FORWARD_REVERSED?H(6-i):H(5+i);
  return EFI_SUCCESS;
}
static EFI_STATUS EFIAPI handle(EFI_HANDLE h,EFI_GUID *g,VOID **p) {
  *p=NULL;
  if(h==H(1) && guid(g,&lg))*p=&loaded;
  else if(h==H(2) && guid(g,&fg))*p=&fs;
  else if((h==H(3) || h==H(4)) && guid(g,&pg)) {
    if((disconnect_calls && app_mode==APP_HANDOFF_MISSING_PCI) || (late_pci_change && app_mode==APP_HANDOFF_LATE_MISSING))return EFI_NOT_FOUND;
    *p=(disconnect_calls && app_mode==APP_HANDOFF_REPLACED_PCI) || (late_pci_change && app_mode==APP_HANDOFF_LATE_REPLACED)?&replacement_pci:&pci;
  }
  else if(h==H(8) && guid(g,&bg))*p=&owner_binding;
  else if(h==H(9) && guid(g,&lg))*p=&owner_image;
  else if((h==H(5) || h==H(6)) && guid(g,&gg))*p=&gops[(UINTN)h-5];
  else if((h==H(5) || h==H(6)) && guid(g,&eag))*p=&edid_active[(UINTN)h-5];
  else if((h==H(5) || h==H(6)) && guid(g,&edg))*p=&edid_discovered[(UINTN)h-5];
  else if(guid(g,&dg)) {
    if(h==H(2) && app_mode!=APP_NO_USB)*p=usb_path;
    else if(h==H(5))*p=(VOID *)(app_mode==APP_RTX_GOP || (disconnect_calls && app_mode==APP_HANDOFF_DISPLAY)?rtx_path:intel_path);
    else if(h==H(10))*p=(VOID *)(app_mode==APP_HANDOFF_BAD_CHILD || app_mode==APP_HANDOFF_OTHER_CHILD?intel_path:rtx_path);
    else return EFI_UNSUPPORTED;
  } else return EFI_UNSUPPORTED;
  return *p?EFI_SUCCESS:EFI_UNSUPPORTED;
}
static EFI_STATUS EFIAPI query_mode(EFI_GRAPHICS_OUTPUT_PROTOCOL *g,UINT32 mode,
    UINTN *bytes,EFI_GRAPHICS_OUTPUT_MODE_INFORMATION **info) {
  CHECK(g==&gops[1] && mode==3 && !modes[1].FrameBufferBase && !modes[1].FrameBufferSize);
  query_calls++;*info=NULL;*bytes=0;
  if(app_mode==APP_QUERY_ERROR || (app_mode==APP_QUERY_RECHECK && query_calls==2) ||
    (app_mode==APP_QUERY_LATE && query_calls==3))return EFI_DEVICE_ERROR;
  if(app_mode==APP_QUERY_NULL){*bytes=sizeof(**info);return EFI_SUCCESS;}
  *bytes=app_mode==APP_QUERY_SHORT?sizeof(**info)-1:sizeof(**info);
  CHECK(!EFI_ERROR(allocate_pool(EfiLoaderData,*bytes,(VOID **)info)));query_allocation=*info;
  if(*bytes>=sizeof(**info)) {
    **info=infos[1];if(app_mode==APP_QUERY_RGB)(*info)->PixelFormat=PixelRedGreenBlueReserved8BitPerColor;
    if(app_mode>=APP_QUERY_FORWARD && app_mode<=APP_QUERY_GEOMETRY)(*info)->PixelFormat=infos[0].PixelFormat;
    if(app_mode==APP_QUERY_GEOMETRY)(*info)->HorizontalResolution=512;
  }
  if(app_mode==APP_QUERY_MODE_CHANGE)modes[1].Mode++;
  if(app_mode==APP_QUERY_FB_CHANGE)modes[1].FrameBufferBase=0x6000000000ULL;
  return EFI_SUCCESS;
}
static EFI_STATUS EFIAPI app_free_pool(VOID *memory) {
  BOOLEAN query=memory==query_allocation;
  EFI_STATUS result=free_pool(memory);if(query)query_allocation=NULL;
  return query && app_mode==APP_QUERY_FREE?EFI_DEVICE_ERROR:result;
}
static EFI_TPL EFIAPI raise_tpl(EFI_TPL t){EFI_TPL old=current_tpl;CHECK(t==TPL_CALLBACK || t==TPL_NOTIFY);current_tpl=t;return old;}
static VOID EFIAPI restore_tpl(EFI_TPL t){CHECK(current_tpl==TPL_CALLBACK || current_tpl==TPL_NOTIFY);current_tpl=t;}
static EFI_STATUS EFIAPI open_info(EFI_HANDLE h,EFI_GUID *g,EFI_OPEN_PROTOCOL_INFORMATION_ENTRY **e,UINTN *n) {
  CHECK(h==H(3) && (guid(g,&pg) || guid(g,&dg)) && current_tpl>=TPL_CALLBACK);
  *n=app_mode==APP_OWNER && guid(g,&pg)?1:0;*e=NULL;
  if(bound && guid(g,&pg))*n=app_mode==APP_HANDOFF_MULTI || app_mode==APP_HANDOFF_CHILD || app_mode==APP_HANDOFF_BAD_CHILD?2:1;
  if(bound && guid(g,&dg) && app_mode==APP_HANDOFF_OTHER_CHILD)*n=1;
  if(*n) {
    CHECK(!EFI_ERROR(allocate_pool(EfiLoaderData,*n*sizeof(**e),(VOID **)e)));
    (*e)[0].Attributes=EFI_OPEN_PROTOCOL_BY_DRIVER;
    if(bound) {
      (*e)[0].AgentHandle=app_mode==APP_HANDOFF_CHANGED && key_sent?H(11):H(8);
      if(disconnect_calls && app_mode==APP_HANDOFF_REBIND)(*e)[0].AgentHandle=H(11);
      (*e)[0].ControllerHandle=H(3);(*e)[0].OpenCount=1;
      if(*n==2) {
        (*e)[1]=(*e)[0];
        if(app_mode==APP_HANDOFF_MULTI)(*e)[1].AgentHandle=H(11);
        else {(*e)[1].Attributes=EFI_OPEN_PROTOCOL_BY_CHILD_CONTROLLER;(*e)[1].ControllerHandle=H(10);}
      }
      if(guid(g,&dg)){(*e)[0].Attributes=EFI_OPEN_PROTOCOL_BY_CHILD_CONTROLLER;(*e)[0].ControllerHandle=H(10);}
    }
  }
  if(app_mode==APP_OWNER_RACE && current_tpl<TPL_NOTIFY)owner_raced=TRUE;
  return EFI_SUCCESS;
}
static EFI_STATUS EFIAPI protocols(EFI_HANDLE h,EFI_GUID ***out,UINTN *n) {
  CHECK(h==H(3) && current_tpl==TPL_NOTIFY);*n=2;
  CHECK(!EFI_ERROR(allocate_pool(EfiLoaderData,2*sizeof(**out),(VOID **)out)));
  (*out)[0]=&pg;(*out)[1]=&dg;
  if(late_pci_change && app_mode==APP_HANDOFF_LATE_MISSING){*n=1;(*out)[0]=&dg;}
  return EFI_SUCCESS;
}
static EFI_STATUS EFIAPI owner_stop(EFI_DRIVER_BINDING_PROTOCOL *b,EFI_HANDLE h,UINTN n,EFI_HANDLE *c) {
  (void)b;(void)h;(void)n;(void)c;CHECK(0);return EFI_UNSUPPORTED; /* Direct Stop is forbidden. */
}
static EFI_STATUS EFIAPI stale_read(EFI_PCI_IO_PROTOCOL *p,EFI_PCI_IO_PROTOCOL_WIDTH w,UINT32 o,UINTN n,VOID *d) {
  (void)p;(void)w;(void)o;(void)n;(void)d;CHECK(0);return EFI_DEVICE_ERROR;
}
static EFI_STATUS EFIAPI disconnect(EFI_HANDLE h,EFI_HANDLE agent,EFI_HANDLE child) {
  CHECK(h==H(3) && agent==H(8) && agent!=owner_binding.ImageHandle && !child);
  CHECK(current_tpl==TPL_APPLICATION && key_sent && prompt && key_reset && !disconnect_calls && !exclusive);
  CHECK(GuAssets[4].firmware.data && !fake.mmio_writes && !fake.flrs && !fake.maps);
  CHECK(strstr(report_text,"release RTX firmware driver"));disconnect_calls++;
  if(app_mode==APP_HANDOFF_FAIL){config[4]|=4;return EFI_DEVICE_ERROR;}
  if(app_mode==APP_HANDOFF_NOOP || app_mode==APP_HANDOFF_REBIND)return EFI_SUCCESS;
  bound=FALSE;
  if(app_mode==APP_HANDOFF_CONFIG)config[4]&=(UINT8)~2U;
  if(app_mode>=APP_DECODE_BOTH && app_mode<=APP_DECODE_ENABLE_ERROR_MATCH) {
    UINT8 remove=app_mode==APP_DECODE_IO?1:app_mode==APP_DECODE_BOTH || app_mode==APP_DECODE_PARTIAL?3:2;
    config[4]&=(UINT8)~remove;
    if(app_mode==APP_DECODE_OTHER)config[0x10]^=0x10;
    if(app_mode==APP_DECODE_BME)config[4]|=4;
  }
  fake.pci_attributes=(config[4]&1?EFI_PCI_IO_ATTRIBUTE_IO:0)|
    (config[4]&2?EFI_PCI_IO_ATTRIBUTE_MEMORY:0)|(config[4]&4?EFI_PCI_IO_ATTRIBUTE_BUS_MASTER:0);
  if(app_mode==APP_HANDOFF_PROM)registers[0x300000/4]^=1;
  if(app_mode==APP_HANDOFF_MISSING_PCI)pci.Pci.Read=stale_read;
  return EFI_SUCCESS;
}
static EFI_STATUS EFIAPI connect_controller(EFI_HANDLE h,EFI_HANDLE *image,EFI_DEVICE_PATH_PROTOCOL *remaining,BOOLEAN recursive) {
  /* Only the pre-transaction display-loss path may reconnect drivers, and only
     after releasing our own EXCLUSIVE PciIo open. */
  CHECK(h==H(3) && !image && !remaining && recursive);
  CHECK(disconnect_calls==1 && close_protocol_calls==1);
  CHECK(!exclusive && !Gu.owned && Gu.armed && !Gu.started && !Gu.allocations && !Gu.fault);
  connect_calls++;return EFI_SUCCESS;
}
static EFI_STATUS EFIAPI open_protocol(EFI_HANDLE h,EFI_GUID *g,VOID **p,EFI_HANDLE agent,EFI_HANDLE controller,UINT32 attributes) {
  CHECK(h==H(3) && guid(g,&pg) && agent==H(1) && !controller);
  CHECK(attributes==EFI_OPEN_PROTOCOL_EXCLUSIVE && app_mode!=APP_OWNER && current_tpl>=TPL_CALLBACK);
  CHECK(!owner_raced && !bound); /* EXCLUSIVE must never disconnect an owner. */
  exclusive=TRUE;exclusive_calls++;*p=late_pci_change && app_mode==APP_HANDOFF_LATE_REPLACED?&replacement_pci:&pci;return EFI_SUCCESS;
}
static EFI_STATUS EFIAPI close_protocol(EFI_HANDLE h,EFI_GUID *g,EFI_HANDLE agent,EFI_HANDLE controller) {
  CHECK(h==H(3) && guid(g,&pg) && agent==H(1) && !controller && exclusive);
  CHECK(GuSafeToReturn() && !Gu.allocations);exclusive=FALSE;close_protocol_calls++;return EFI_SUCCESS;
}
static EFI_STATUS EFIAPI location(EFI_PCI_IO_PROTOCOL *p,UINTN *s,UINTN *b,UINTN *d,UINTN *f) {
  CHECK(p==&pci || p==&replacement_pci);*s=*d=*f=0;*b=1;return EFI_SUCCESS;
}
static EFI_STATUS EFIAPI replacement_read(EFI_PCI_IO_PROTOCOL *p,EFI_PCI_IO_PROTOCOL_WIDTH w,UINT32 o,UINTN n,VOID *d) {
  CHECK(p==&replacement_pci);return read_config(&pci,w,o,n,d);
}
static EFI_STATUS EFIAPI replacement_write(EFI_PCI_IO_PROTOCOL *p,EFI_PCI_IO_PROTOCOL_WIDTH w,UINT32 o,UINTN n,VOID *d) {
  CHECK(p==&replacement_pci);return write_config(&pci,w,o,n,d);
}
static EFI_STATUS EFIAPI app_read_config(EFI_PCI_IO_PROTOCOL *p,EFI_PCI_IO_PROTOCOL_WIDTH w,UINT32 o,UINTN n,VOID *d) {
  if(app_mode==APP_DECODE_READ_FAIL && attribute_enables && o==0x10)return EFI_DEVICE_ERROR;
  return read_config(p,w,o,n,d);
}
static EFI_STATUS EFIAPI attributes(EFI_PCI_IO_PROTOCOL *p,EFI_PCI_IO_PROTOCOL_ATTRIBUTE_OPERATION op,UINT64 mask,UINT64 *out) {
  CHECK(current_tpl<=TPL_NOTIFY);
  if((mask&EFI_PCI_IO_ATTRIBUTE_BUS_MASTER) || fake.maps || Gu.master_attributes_pending) {
    CHECK(Gu.owned && Gu.armed && Gu.display_ok && exclusive);
    if(app_mode==APP_MASTER_DISABLE_ERROR && op==EfiPciIoAttributeOperationDisable) {
      fake.master_disables++;return EFI_DEVICE_ERROR;
    }
    EFI_STATUS result=master_attributes(p,op,mask,out);
    if(app_mode==APP_MASTER_ENABLE_ERROR_CLEAR_BAD && op==EfiPciIoAttributeOperationDisable)config[4]&=(UINT8)~2U;
    return (app_mode==APP_MASTER_ENABLE_ERROR || app_mode==APP_MASTER_ENABLE_ERROR_CLEAR_BAD) &&
      op==EfiPciIoAttributeOperationEnable?EFI_DEVICE_ERROR:result;
  }
  CHECK(p==&pci && disconnect_calls==1 && exclusive && Gu.owned && Gu.armed && Gu.display_ok);
  CHECK(!Gu.started && !fake.mmio_writes && !fake.flrs && !fake.maps);
  if(op==EfiPciIoAttributeOperationSupported) {
    CHECK(out && !mask);*out=app_mode==APP_DECODE_UNSUPPORTED?0:
      EFI_PCI_IO_ATTRIBUTE_IO|EFI_PCI_IO_ATTRIBUTE_MEMORY|EFI_PCI_IO_ATTRIBUTE_BUS_MASTER;
    return app_mode==APP_DECODE_SUPPORT_ERROR?EFI_DEVICE_ERROR:EFI_SUCCESS;
  }
  if(op==EfiPciIoAttributeOperationGet) {
    CHECK(out && !mask);*out=fake.pci_attributes;
    return app_mode==APP_DECODE_GET_ERROR?EFI_DEVICE_ERROR:EFI_SUCCESS;
  }
  CHECK(op==EfiPciIoAttributeOperationEnable && !out && mask &&
    !(mask & ~(EFI_PCI_IO_ATTRIBUTE_IO|EFI_PCI_IO_ATTRIBUTE_MEMORY)));
  CHECK(!(config[4]&4) && strstr(report_text,"decode restore intent"));
  CHECK(!attribute_enables);attribute_enables++;enabled_attributes=mask;
  if(app_mode==APP_DECODE_NOOP)return EFI_SUCCESS;
  if((mask&EFI_PCI_IO_ATTRIBUTE_IO) && app_mode!=APP_DECODE_PARTIAL)config[4]|=1;
  if(mask&EFI_PCI_IO_ATTRIBUTE_MEMORY)config[4]|=2;
  if(app_mode==APP_DECODE_EXTRA_BME || app_mode==APP_DECODE_ENABLE_ERROR)config[4]|=4;
  fake.pci_attributes=(config[4]&1?EFI_PCI_IO_ATTRIBUTE_IO:0)|
    (config[4]&2?EFI_PCI_IO_ATTRIBUTE_MEMORY:0)|(config[4]&4?EFI_PCI_IO_ATTRIBUTE_BUS_MASTER:0);
  return app_mode==APP_DECODE_ENABLE_ERROR || app_mode==APP_DECODE_ENABLE_ERROR_MATCH?EFI_DEVICE_ERROR:EFI_SUCCESS;
}
static EFI_STATUS EFIAPI bar_info(EFI_PCI_IO_PROTOCOL *p,UINT8 bar,UINT64 *supports,VOID **resources) {
  CHECK(p==&pci && !bar);if(supports)*supports=0;
  EFI_ACPI_ADDRESS_SPACE_DESCRIPTOR *r;
  CHECK(!EFI_ERROR(allocate_pool(EfiLoaderData,sizeof(*r)+2,(VOID **)&r)));
  r->Desc=ACPI_ADDRESS_SPACE_DESCRIPTOR;r->Len=sizeof(*r)-3;r->ResType=0;r->AddrSpaceGranularity=32;
  r->AddrRangeMin=0x84000000;r->AddrRangeMax=0x84ffffff;r->AddrLen=app_mode==APP_BAD_BAR?4096:0x1000000;
  if(app_mode==APP_BAR_MAX)r->AddrRangeMax=0x83000000;
  /* Pinned EDK2 PciIo.c returns PciBar.Alignment, not the inclusive end. */
  if(app_mode==APP_EDK2_BAR)r->AddrRangeMax=0x00ffffff;
  if(app_mode==APP_BAD_ALIGNMENT)r->AddrRangeMax=0x01ffffff;
  ((UINT8 *)(r+1))[0]=ACPI_END_TAG_DESCRIPTOR;
  if(app_mode==APP_BAR_CHECKSUM)((UINT8 *)(r+1))[1]=1;
  *resources=r;return EFI_SUCCESS;
}
static EFI_STATUS EFIAPI file_close(EFI_FILE_PROTOCOL *f){
  FILE_FAKE *v=(FILE_FAKE *)f;CHECK(v->open && !Gu.retained);v->open=FALSE;
  if(Gu.started)file_closes++;
  return (app_mode==APP_CLOSE || app_mode==APP_HANDOFF_CLOSE) && v->kind==3?EFI_DEVICE_ERROR:EFI_SUCCESS;
}
static EFI_STATUS EFIAPI file_open(EFI_FILE_PROTOCOL *f,EFI_FILE_PROTOCOL **out,CHAR16 *name,UINT64 mode,UINT64 attributes) {
  FILE_FAKE *v=(FILE_FAKE *)f;char path[128];narrow(path,sizeof(path),name);CHECK(v->open);*out=NULL;
  int target=-1;
#if defined(GU_EXPERIMENTAL_GA107)
  if(v->kind==0 && !strcmp(path,"\\GA107-EXPERIMENTAL"))target=1;
#elif defined(GU_GA107_25EC)
  if(v->kind==0 && !strcmp(path,"\\GA107-PREFLIGHT"))target=1;
#elif defined(GU_GB206_2D04)
  if(v->kind==0 && !strcmp(path,"\\GB206-PREFLIGHT"))target=1;
#elif defined(GU_EXPERIMENTAL_3090)
  if(v->kind==0 && !strcmp(path,"\\RTX3090-UNLOCK"))target=1;
#else
  if(v->kind==0 && !strcmp(path,"\\RTX3090-PREFLIGHT"))target=1;
#endif
  else if(v->kind==1 && !strncmp(path,"RUN",3)) {
    CHECK(!strcmp(path,"RUN00") || !strcmp(path,"RUN01") || !strcmp(path,"RUN02"));
    if(strcmp(path,"RUN02"))target=2;
    else if(mode&EFI_FILE_MODE_CREATE){CHECK(attributes==EFI_FILE_DIRECTORY && !run_created);run_created=TRUE;target=2;}
    else return EFI_NOT_FOUND;
  } else if(v->kind==2 && !strcmp(path,"REPORT.TXT")) {
    if(!(mode&EFI_FILE_MODE_CREATE))return EFI_NOT_FOUND;
    CHECK(run_created && !report_bytes);target=3;
  } else if(v->kind==2 && !strcmp(path,"PROM.BIN")) {
    CHECK(mode&EFI_FILE_MODE_CREATE);CHECK(run_created && !prom_bytes);target=9;
  } else if(v->kind==2 && !strcmp(path,"ACPI.BIN")) {
    CHECK(mode&EFI_FILE_MODE_CREATE);CHECK(run_created && !capture_bytes[CAP_ACPI]);target=CAP_ACPI;
  } else if(v->kind==2 && !strcmp(path,"SMBIOS.BIN")) {
    CHECK(mode&EFI_FILE_MODE_CREATE);CHECK(run_created && !capture_bytes[CAP_SMBIOS]);target=CAP_SMBIOS;
  } else if(v->kind==2 && !strcmp(path,"EDID.BIN")) {
    CHECK(mode&EFI_FILE_MODE_CREATE);CHECK(run_created && !capture_bytes[CAP_EDID]);target=CAP_EDID;
  } else if(v->kind==2 && !strcmp(path,"CONFIG.BIN")) {
    CHECK(mode&EFI_FILE_MODE_CREATE);CHECK(run_created && !capture_bytes[CAP_CONFIG]);target=CAP_CONFIG;
  } else if(v->kind==2 && !strcmp(path,"PCI.BIN")) {
    CHECK(mode&EFI_FILE_MODE_CREATE);CHECK(run_created && !capture_bytes[CAP_PCI]);target=CAP_PCI;
  } else if(v->kind==2 && !strcmp(path,"MMIO.BIN")) {
    CHECK(mode&EFI_FILE_MODE_CREATE);CHECK(run_created && !capture_bytes[CAP_MMIO]);target=CAP_MMIO;
  } else if(v->kind==1) {
    for(int i=0;i<5;i++) {
      if(!originals[i].name)continue;
      const char *base=strrchr(originals[i].name,'/')+1;
      if(!strncmp(path,"ASSETS\\",7) && !strcmp(path+7,base))target=4+i;
    }
  }
  if(target<0)return EFI_NOT_FOUND;
  CHECK(!files[target].open);files[target].open=TRUE;files[target].position=0;*out=&files[target].protocol;return EFI_SUCCESS;
}
static EFI_STATUS EFIAPI file_info(EFI_FILE_PROTOCOL *f,EFI_GUID *g,UINTN *size,VOID *data) {
  FILE_FAKE *v=(FILE_FAKE *)f;CHECK(guid(g,&ig) && v->open && *size>=sizeof(EFI_FILE_INFO));
  memset(data,0,sizeof(EFI_FILE_INFO));EFI_FILE_INFO *info=data;info->Size=sizeof(*info);
  if(v->kind<3)info->Attribute=EFI_FILE_DIRECTORY;
  if(v->kind>=4 && v->kind<9)info->FileSize=originals[v->kind-4].firmware.size+(app_mode==APP_BAD_SIZE?1:0);
  if(v->kind==9)info->FileSize=prom_bytes;
  if(v->kind>=CAP_ACPI && v->kind<=CAP_MMIO)info->FileSize=capture_bytes[v->kind];
  *size=sizeof(*info);return EFI_SUCCESS;
}
static EFI_STATUS EFIAPI file_read(EFI_FILE_PROTOCOL *f,UINTN *n,VOID *data) {
  FILE_FAKE *v=(FILE_FAKE *)f;CHECK(v->open && v->kind>=4);
  const struct firmware *asset=&originals[v->kind-4].firmware;UINTN remain=asset->size-v->position;
  if(*n>remain)*n=remain;memcpy(data,asset->data+v->position,*n);
  if(app_mode==APP_BAD_HASH && !v->position && *n)((UINT8 *)data)[0]^=1;
  v->position+=*n;return EFI_SUCCESS;
}
static EFI_STATUS EFIAPI file_write(EFI_FILE_PROTOCOL *f,UINTN *n,VOID *data) {
  CHECK(current_tpl==TPL_APPLICATION);
  FILE_FAKE *v=(FILE_FAKE *)f;CHECK(v->open && data);
  if(v->kind==9) {
    CHECK(prom_bytes+*n<=sizeof(prom_file));memcpy(prom_file+prom_bytes,data,*n);
    prom_bytes+=*n;return EFI_SUCCESS;
  }
  if(v->kind>=CAP_ACPI && v->kind<=CAP_MMIO) {
    CHECK(capture_bytes[v->kind]+*n<=sizeof(capture_files[v->kind]));
    memcpy(capture_files[v->kind]+capture_bytes[v->kind],data,*n);
    capture_bytes[v->kind]+=*n;return EFI_SUCCESS;
  }
  CHECK(v->kind==3);
  if(app_mode==APP_SHORT_WRITE && *n)(*n)--;
  if(app_mode==APP_LOG_DIRTY && Gu.started)return EFI_DEVICE_ERROR;
  if(app_mode==APP_FWSEC_DIAG_LOG && !strncmp(data,"FWSEC snapshot: phase=pre-start",30))return EFI_DEVICE_ERROR;
  if(app_mode==APP_HANDOFF_LOG && disconnect_calls)return EFI_DEVICE_ERROR;
  if(app_mode==APP_DECODE_LOG_FAIL && !strncmp(data,"decode restore intent",21))return EFI_DEVICE_ERROR;
  if(app_mode==APP_FINAL_LOG && !strncmp(data,"FINAL ",6))return EFI_DEVICE_ERROR;
  CHECK(report_bytes+*n<sizeof(report_text));memcpy(report_text+report_bytes,data,*n);
  if((app_mode==APP_HANDOFF_LATE_MISSING || app_mode==APP_HANDOFF_LATE_REPLACED) && !strncmp(data,"driver release:",15)) {
    late_pci_change=TRUE;pci.Pci.Read=stale_read;
    if(app_mode==APP_HANDOFF_LATE_REPLACED)config[4]|=4;
  }
  report_bytes+=*n;report_text[report_bytes]=0;return EFI_SUCCESS;
}
static EFI_STATUS EFIAPI file_flush(EFI_FILE_PROTOCOL *f) {
  CHECK(((FILE_FAKE *)f)->open);return app_mode==APP_FLUSH?EFI_DEVICE_ERROR:EFI_SUCCESS;
}
static EFI_STATUS EFIAPI volume(EFI_SIMPLE_FILE_SYSTEM_PROTOCOL *p,EFI_FILE_PROTOCOL **root) {
  CHECK(p==&fs);files[0].open=TRUE;*root=&files[0].protocol;return EFI_SUCCESS;
}
static void put32le(UINT8 *p,UINT32 v){memcpy(p,&v,4);}
static void put64le(UINT8 *p,UINT64 v){memcpy(p,&v,8);}
static void build_firmware_tables(void) {
  memset(acpi_rsdp,0,sizeof(acpi_rsdp));memset(acpi_xsdt,0,sizeof(acpi_xsdt));
  memset(acpi_facp,0,sizeof(acpi_facp));memset(acpi_dsdt,0,sizeof(acpi_dsdt));
  memset(acpi_facs,0,sizeof(acpi_facs));
  for(UINTN i=0;i<sizeof(acpi_ssdt)/sizeof(acpi_ssdt[0]);i++) {
    memset(acpi_ssdt[i],0,sizeof(acpi_ssdt[i]));
    memcpy(acpi_ssdt[i],"SSDT",4);put32le(acpi_ssdt[i]+4,sizeof(acpi_ssdt[i]));
    acpi_ssdt[i][8]=2;acpi_ssdt[i][36]=(UINT8)(i+1);
  }
  memcpy(acpi_rsdp,"RSD PTR ",8);acpi_rsdp[15]=2;
  put32le(acpi_rsdp+16,(UINT32)(UINTN)acpi_xsdt);
  put32le(acpi_rsdp+20,sizeof(acpi_rsdp));
  put64le(acpi_rsdp+24,(UINT64)(UINTN)acpi_xsdt);
  UINTN entries=1+acpi_extra_ssdts;
  if(entries>sizeof(acpi_ssdt)/sizeof(acpi_ssdt[0]))entries=sizeof(acpi_ssdt)/sizeof(acpi_ssdt[0]);
  memcpy(acpi_xsdt,"XSDT",4);put32le(acpi_xsdt+4,(UINT32)(36+entries*8));acpi_xsdt[8]=1;
  put64le(acpi_xsdt+36,(UINT64)(UINTN)acpi_facp);
  for(UINTN i=1;i<entries;i++)put64le(acpi_xsdt+36+i*8,(UINT64)(UINTN)acpi_ssdt[i-1]);
  memcpy(acpi_facp,"FACP",4);put32le(acpi_facp+4,sizeof(acpi_facp));acpi_facp[8]=6;
  /* Extended 64-bit pointers only; the legacy 32-bit fields stay zero so the
     fallback path cannot mask a missing X_DSDT/X_FIRMWARE_CTRL read. */
  put64le(acpi_facp+132,(UINT64)(UINTN)acpi_facs);
  put64le(acpi_facp+140,(UINT64)(UINTN)acpi_dsdt);
  memcpy(acpi_dsdt,"DSDT",4);put32le(acpi_dsdt+4,sizeof(acpi_dsdt));acpi_dsdt[8]=2;
  memcpy(acpi_facs,"FACS",4);put32le(acpi_facs+4,sizeof(acpi_facs));
  memset(smbios_table,0,sizeof(smbios_table));
  smbios_table[0]=0;smbios_table[1]=0x12;smbios_table[2]=0;smbios_table[3]=1;
  memcpy(smbios_table+0x12,"Fixture Vendor",14);
  memcpy(smbios_table+0x22,"\x7f\x04\x00\x00\x00\x00",6);
  memset(smbios_eps,0,sizeof(smbios_eps));
  memcpy(smbios_eps,"_SM3_",5);smbios_eps[6]=0x18;smbios_eps[7]=3;smbios_eps[8]=2;smbios_eps[9]=0;
  smbios_eps[10]=1;put32le(smbios_eps+12,sizeof(smbios_table));
  put64le(smbios_eps+16,(UINT64)(UINTN)smbios_table);
  config_tables[0].VendorGuid=acpi_guid;config_tables[0].VendorTable=acpi_rsdp;
  config_tables[1].VendorGuid=smbios3_guid;config_tables[1].VendorTable=smbios_eps;
  memset(edid_blob,0,sizeof(edid_blob));
  edid_blob[0]=0;edid_blob[1]=0xff;edid_blob[2]=0xff;edid_blob[3]=0xff;
  edid_blob[4]=0xff;edid_blob[5]=0xff;edid_blob[6]=0xff;edid_blob[7]=0;edid_blob[8]=0x30;
  edid_blob[9]=0xae;edid_blob[0x10]=1;edid_blob[0x12]=0x95;edid_blob[0x13]=0x1e;
  edid_blob[0x15]=0x1e;edid_blob[0x16]=0xa0;edid_blob[0x17]=0x50;
  edid_blob[0x18]=0x20;edid_blob[0x19]=0x1a;edid_blob[0x1a]=0x26;edid_blob[0x1b]=0x30;
  memset(edid_active,0,sizeof(edid_active));memset(edid_discovered,0,sizeof(edid_discovered));
  edid_active[0].SizeOfEdid=sizeof(edid_blob);edid_active[0].Edid=edid_blob;
}
static void app_setup(enum app_case mode) {
  setup(mode==APP_BME || mode==APP_HANDOFF_BME?BME_READBACK_FAIL:mode==APP_DIRTY?FWSEC_TIMEOUT:mode==APP_UNMAP?UNMAP_FAIL:mode==APP_SELECTOR?SELECTOR_LOST:
    mode==APP_FWSEC_NO_WPR?PIO_UNAVAILABLE_NO_WPR:mode==APP_FWSEC_PIO_UNAVAILABLE?PIO_UNAVAILABLE:SUCCESS);
  app_mode=mode;memcpy(config,captured_config,sizeof(captured_config));
  memset(&st,0,sizeof(st));memset(&rt,0,sizeof(rt));memset(files,0,sizeof(files));memset(&loaded,0,sizeof(loaded));
  memset(capture_bytes,0,sizeof(capture_bytes));memset(capture_files,0,sizeof(capture_files));
  exclusive_calls=close_protocol_calls=key_calls=watchdog_calls=report_bytes=file_closes=0;prom_bytes=0;
  query_calls=0;query_allocation=NULL;
  disconnect_calls=0;connect_calls=0;bound=mode>=APP_HANDOFF && mode!=APP_MASTER_ENABLE_ERROR_CLEAR_BAD;
  late_pci_change=FALSE;attribute_enables=0;enabled_attributes=0;
  memset(&owner_binding,0,sizeof(owner_binding));memset(&owner_image,0,sizeof(owner_image));
  owner_binding.DriverBindingHandle=mode==APP_HANDOFF_BINDING?H(11):H(8);
  owner_binding.ImageHandle=H(9);owner_binding.Stop=owner_stop;owner_binding.Version=0x1234;
  owner_image.ImageBase=mode==APP_HANDOFF_IMAGE?NULL:(VOID *)(UINTN)0x800000;
  owner_image.ImageSize=0x20000;owner_image.ImageCodeType=EfiBootServicesCode;owner_image.ImageDataType=EfiBootServicesData;owner_image.DeviceHandle=H(3);
  memset(report_text,0,sizeof(report_text));
  exclusive=halted=key_sent=key_reset=prompt=run_created=owner_raced=FALSE;current_tpl=TPL_APPLICATION;
  st.BootServices=&bs;st.RuntimeServices=&rt;st.ConOut=&conout;st.ConIn=&conin;
  st.ConsoleOutHandle=mode==APP_QUERY_OTHER_CONSOLE?H(7):H(6);
  build_firmware_tables();
  st.ConfigurationTable=config_tables;st.NumberOfTableEntries=firmware_table_entries;
  rt.GetVariable=get_variable;conout.OutputString=app_output;conin.Reset=input_reset;conin.ReadKeyStroke=read_key;
  bs.Stall=app_stall;bs.SetWatchdogTimer=watchdog;bs.HandleProtocol=handle;bs.LocateHandleBuffer=locate;
  bs.FreePool=app_free_pool;
  bs.OpenProtocolInformation=open_info;bs.OpenProtocol=open_protocol;bs.CloseProtocol=close_protocol;
  bs.ProtocolsPerHandle=protocols;bs.DisconnectController=disconnect;bs.ConnectController=connect_controller;
  bs.RaiseTPL=raise_tpl;bs.RestoreTPL=restore_tpl;pci.GetLocation=location;pci.GetBarAttributes=bar_info;
  pci.Pci.Read=app_read_config;pci.Attributes=mode==APP_DECODE_NO_API?NULL:attributes;
  replacement_pci=pci;replacement_pci.Pci.Read=replacement_read;replacement_pci.Pci.Write=replacement_write;
  loaded.DeviceHandle=H(2);fs.OpenVolume=volume;
  for(int i=0;i<16;i++) {
    files[i].kind=i;files[i].protocol.Open=file_open;files[i].protocol.Close=file_close;
    files[i].protocol.GetInfo=file_info;files[i].protocol.Read=file_read;
    files[i].protocol.Write=file_write;files[i].protocol.Flush=file_flush;
  }
  for(int i=0;i<2;i++) {
    memset(&modes[i],0,sizeof(modes[i]));memset(&infos[i],0,sizeof(infos[i]));
    memset(&gops[i],0,sizeof(gops[i]));gops[i].Mode=&modes[i];gops[i].QueryMode=query_mode;
    modes[i].Mode=3;modes[i].MaxMode=4;modes[i].Info=&infos[i];modes[i].SizeOfInfo=sizeof(infos[i]);
    infos[i].HorizontalResolution=infos[i].PixelsPerScanLine=1024;infos[i].VerticalResolution=768;
    infos[i].PixelFormat=i?PixelBltOnly:PixelBlueGreenRedReserved8BitPerColor;
  }
  modes[0].FrameBufferBase=0x4000000000ULL;modes[0].FrameBufferSize=0x300000;
  if(mode>=APP_ZERO_INFO) {
    modes[1].SizeOfInfo=0;
    /* Unsized Info must never be dereferenced; use the QueryMode-owned copy. */
    modes[1].Info=(VOID *)(UINTN)1;
  }
  if(mode==APP_ZERO_PHYSICAL) {
    modes[0].SizeOfInfo=0;modes[0].Info=(VOID *)(UINTN)1;
    modes[1].SizeOfInfo=sizeof(infos[1]);modes[1].Info=&infos[1];
  }
  if(mode==APP_SHORT_INFO)modes[1].SizeOfInfo=sizeof(infos[1])-1;
  if(mode==APP_QUERY_MISSING)gops[1].QueryMode=NULL;
  if(mode==APP_CACHED_RGB) {
    modes[1].SizeOfInfo=sizeof(infos[1]);modes[1].Info=&infos[1];
    infos[1].PixelFormat=PixelBlueGreenRedReserved8BitPerColor;
  }
  if(mode==APP_BAD_GOP)modes[1].FrameBufferBase=0x6000000000ULL;
  if(mode==APP_BAD_PROM)registers[0x300000/4]^=1;
  if(mode==APP_CONFIG)config[0xc8]^=1;
}
#ifdef GU_EMPTY_APP
EFI_STATUS EFIAPI efi_main(EFI_HANDLE image,EFI_SYSTEM_TABLE *table){(void)image;(void)table;return EFI_SUCCESS;}
VOID GuLog(const char *f,...){(void)f;}
VOID GuLogText(const char *s){(void)s;}
#endif
#ifdef GU_PREFLIGHT_FIXTURE
#define main legacy_app_main
#endif
int main(int argc,char **argv) {
  CHECK(argc==4 || argc==5);size_t n;UINT8 *data=read_file(argv[1],&n);CHECK(n==sizeof(prom));memcpy(prom,data,n);free(data);
  const char *names[]={"booter_load_ga102.bin","v67-ga102-610.43.03.bin","gsp_ga10x.bin","gsp_boot_ga102.bin","gsp_boot_desc_ga102.bin"};
  for(int i=0;i<5;i++) {
    char path[1024];snprintf(path,sizeof(path),"%s/%s",argv[2],names[i]);
    static char full_names[5][128];snprintf(full_names[i],128,"gpu-unlock/610.43.03/%s",names[i]);
    originals[i].name=full_names[i];originals[i].firmware.data=read_file(path,&originals[i].firmware.size);
  }
  FILE *capture=fopen(argv[3],"r");CHECK(capture);char line[256];unsigned count=0;unsigned long long offset,value;
  while(fgets(line,sizeof(line),capture))if(sscanf(line,"config_offset=0x%llx",&offset)==1) {
    CHECK(count<64 && offset==count*4 && fgets(line,sizeof(line),capture));CHECK(sscanf(line,"value=0x%llx",&value)==1);
    captured_config[count++]=(UINT32)value;
  }
  fclose(capture);CHECK(count==64);
  for(int mode=0;mode<APP_COUNT;mode++) {
    if(argc==5 && strcmp(argv[4],app_names[mode]))continue;
    app_setup((enum app_case)mode);EFI_STATUS result=EFI_ABORTED;
    if(!setjmp(escape_halt))result=efi_main(H(1),&st);
    if(mode==APP_SUCCESS || mode==APP_OWNER_RACE || mode==APP_EDK2_BAR || mode==APP_ZERO_INFO ||
       mode==APP_QUERY_FORWARD || mode==APP_QUERY_FORWARD_REVERSED || mode==APP_HANDOFF ||
       mode==APP_HANDOFF_CONFIG || mode==APP_DECODE_BOTH || mode==APP_DECODE_IO || mode==APP_FWSEC_PIO_UNAVAILABLE) {
      CHECK(result==EFI_SUCCESS && !halted && Gu.started && Gu.quiesced && !Gu.allocations);
      CHECK(fake.flrs==1 && exclusive_calls==1 && close_protocol_calls==1 && report_bytes && watchdog_calls==1);
      if(mode==APP_ZERO_INFO)CHECK(query_calls>=2 && strstr(report_text,"console QueryMode: status=0"));
      if(mode==APP_QUERY_FORWARD || mode==APP_QUERY_FORWARD_REVERSED)
        CHECK(query_calls==3 && strstr(report_text,"console forwarded Intel match=1"));
      if(mode>=APP_HANDOFF)CHECK(disconnect_calls==1 && !bound && strstr(report_text,"driver_release=1"));
      if(mode==APP_HANDOFF_CONFIG || mode==APP_DECODE_BOTH || mode==APP_DECODE_IO) {
        UINT64 expected=mode==APP_DECODE_IO?EFI_PCI_IO_ATTRIBUTE_IO:
          mode==APP_DECODE_BOTH?(EFI_PCI_IO_ATTRIBUTE_IO|EFI_PCI_IO_ATTRIBUTE_MEMORY):EFI_PCI_IO_ATTRIBUTE_MEMORY;
        CHECK(attribute_enables==1 && enabled_attributes==expected && strstr(report_text,"decode readback matched=1"));
      } else CHECK(!attribute_enables);
    } else if(mode==APP_MASTER_ENABLE_ERROR || mode==APP_MASTER_DISABLE_ERROR || mode==APP_MASTER_ENABLE_ERROR_CLEAR_BAD) {
      CHECK(halted && Gu.retained && exclusive && !close_protocol_calls && !(config[4]&4));
      CHECK(fake.master_enables==1 && fake.master_disables && !fake.flrs);
      CHECK(Gu.fault && strstr(report_text,"BME containment:"));
      if(mode==APP_MASTER_ENABLE_ERROR) {
        CHECK(!Gu.started && !fake.mmio_writes && !fake.live_maps && !fake.live_buffers);
        CHECK(!Gu.master_attributes_pending && !(fake.pci_attributes&EFI_PCI_IO_ATTRIBUTE_BUS_MASTER));
      } else if(mode==APP_MASTER_DISABLE_ERROR) {
        CHECK(Gu.started && !Gu.quiesced && Gu.master_attributes_pending);
        CHECK(Gu.allocations && fake.live_maps && fake.live_buffers && !fake.unmaps && !fake.frees);
        CHECK(EFI_ERROR(Gu.master_attribute_status) && !EFI_ERROR(Gu.master_hardware_status));
      } else {
        CHECK(!Gu.started && !fake.mmio_writes && !disconnect_calls && Gu.master_attributes_pending);
        CHECK(Gu.allocations && fake.live_maps && fake.live_buffers && !fake.unmaps && !fake.frees);
        CHECK(!EFI_ERROR(Gu.master_attribute_status) && EFI_ERROR(Gu.master_hardware_status));
        CHECK((config[4]&3)==1 && fake.pci_attributes==(EFI_PCI_IO_ATTRIBUTE_IO|EFI_PCI_IO_ATTRIBUTE_MEMORY));
      }
    } else if(mode>=APP_HANDOFF_FAIL) {
      CHECK(halted && Gu.retained && disconnect_calls==1 && !close_protocol_calls && fake.pool_live);
      CHECK(!fake.live_buffers && !fake.live_maps && !(config[4]&4));
      if(mode==APP_HANDOFF_CLOSE)CHECK(Gu.started && Gu.quiesced && fake.flrs==1 && exclusive);
      else CHECK(!Gu.started && !fake.flrs && !fake.mmio_writes);
      if(mode==APP_HANDOFF_MISSING_PCI || mode==APP_HANDOFF_LATE_MISSING)CHECK(!Gu.pci);
      if(mode==APP_HANDOFF_REPLACED_PCI || mode==APP_HANDOFF_LATE_REPLACED)CHECK(Gu.pci==&replacement_pci);
      if(mode>=APP_DECODE_BOTH) {
        BOOLEAN enabled=mode==APP_DECODE_ENABLE_ERROR || mode==APP_DECODE_NOOP || mode==APP_DECODE_PARTIAL ||
          mode==APP_DECODE_EXTRA_BME || mode==APP_DECODE_READ_FAIL || mode==APP_DECODE_ENABLE_ERROR_MATCH;
        CHECK(attribute_enables==(UINTN)enabled);
        if(mode!=APP_DECODE_LOG_FAIL)CHECK(strstr(report_text,"config before decode restore") && strstr(report_text,"config[00]"));
        if(mode==APP_DECODE_ENABLE_ERROR)CHECK(strstr(report_text,"config after decode restore") && strstr(report_text,"decode readback matched=0"));
        if(mode==APP_DECODE_ENABLE_ERROR_MATCH)CHECK(strstr(report_text,"decode readback matched=1"));
        if(mode==APP_DECODE_READ_FAIL)CHECK(strstr(report_text,"valid_bytes=16; snapshot incomplete"));
      }
    } else if(mode==APP_DIRTY || mode==APP_UNMAP || mode==APP_LOG_DIRTY || mode==APP_SELECTOR || mode==APP_QUERY_LATE ||
              mode==APP_FWSEC_NO_WPR || mode==APP_FWSEC_DIAG_LOG) {
      CHECK(halted && exclusive && Gu.retained && !(config[4]&4));
      CHECK(Gu.allocations && fake.live_buffers && !close_protocol_calls);
      if(mode==APP_QUERY_LATE)CHECK(query_calls==3 && !fake.flrs && Gu.started && !Gu.quiesced);
      if(mode==APP_FWSEC_NO_WPR || mode==APP_FWSEC_DIAG_LOG) {
        CHECK(!fake.sec2_starts && !fake.flrs && !fake.unmaps && !fake.frees);
        CHECK(fake.gsp_starts==(UINTN)(mode==APP_FWSEC_NO_WPR));
        CHECK(Gu.started && !Gu.quiesced && registers[SS0/4]==0x46254040 && registers[SS1/4]==3);
        if(mode==APP_FWSEC_NO_WPR)CHECK(strstr(report_text,"FWSEC snapshot: phase=post-halt") && strstr(report_text,"observed_nonhalt=0"));
        if(mode==APP_FWSEC_DIAG_LOG)CHECK(Gu.fault);
      }
    } else if(mode==APP_FINAL_LOG || mode==APP_CLOSE) {
      CHECK(halted && exclusive && Gu.retained && !(config[4]&4) && !close_protocol_calls);
      CHECK(!fake.live_maps && !fake.live_buffers && fake.pool_live && Gu.quiesced);
      if(mode==APP_CLOSE)CHECK(!files[3].open && file_closes==1);
    } else {
      CHECK(EFI_ERROR(result) && !halted && !Gu.started && !fake.mmio_writes && !fake.flrs);
      CHECK(!(config[4]&4) && !fake.live_maps && !fake.live_buffers);
      if(mode!=APP_BME)CHECK(!fake.pci_writes);
      if(mode==APP_OWNER)CHECK(!exclusive_calls);
      if(mode==APP_BAR_MAX || mode==APP_BAD_BAR || mode==APP_BAD_ALIGNMENT) {
        CHECK(strstr(report_text,"stage=bar0") && strstr(report_text,"bar0 descriptor:"));
      }
      if(mode==APP_CONFIG)CHECK(strstr(report_text,"stage=target") && strstr(report_text,"config["));
      if(mode==APP_BAD_GOP || mode==APP_RTX_GOP)CHECK(strstr(report_text,"stage=display") && strstr(report_text,"GOP["));
      if(mode>=APP_ZERO_INFO && mode<APP_HANDOFF) {
        CHECK(!prompt || mode==APP_QUERY_RECHECK);
        CHECK(strstr(report_text,mode==APP_QUERY_RECHECK?"stage=armed-display":"stage=display"));
        CHECK(query_calls==((mode==APP_ZERO_PHYSICAL || mode==APP_SHORT_INFO || mode==APP_QUERY_MISSING || mode==APP_CACHED_RGB)?0:
          mode==APP_QUERY_RECHECK?2:1));
      }
      if(mode>=APP_HANDOFF)CHECK(!disconnect_calls && bound && !exclusive_calls);
    }
    if(!halted){CHECK(!exclusive && !fake.pool_live);for(int i=0;i<16;i++)CHECK(!files[i].open);}
    CHECK(!fake.pio_reads && !fake.pio_writes && !fake.dmem_reads);
    CHECK(current_tpl==TPL_APPLICATION);printf("EFI app %s: %s PASS\n",app_names[mode],halted?"halted with retained resources":"returned cleanly");
    dispose_host_fixture();
  }
  for(int i=0;i<5;i++)free((VOID *)originals[i].firmware.data);
  if(argc==5)puts("Selected app regression passed.");
  else printf("%d app + real transaction scenarios passed; hardware behavior simulated.\n",APP_COUNT);
  return 0;
}
