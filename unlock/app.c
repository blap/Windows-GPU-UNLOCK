/* Modified 2026-10-19/20 for Windows GPU UNLOCK; changes documented in CHANGES.md. */ #include "app.h"
#include "app_io.h"
#include "compat/compat.h"
#include "checks.h"
#include "sha256.h"
#include "ownership.h"
#include "vendor/unlock_610.h"
#include "vendor/gfw_eval.h"
#include <Protocol/GraphicsOutput.h>
#include <IndustryStandard/Acpi.h>
#include <Guid/GlobalVariable.h>
#ifdef GU_DIAG_TARGET
#include <Guid/Acpi.h>
#include <Guid/SmBios.h>
#include <Protocol/EdidActive.h>
#include <Protocol/EdidDiscovered.h>
#endif
static EFI_GUID PciGuid=EFI_PCI_IO_PROTOCOL_GUID,GopGuid=EFI_GRAPHICS_OUTPUT_PROTOCOL_GUID,
  PathGuid=EFI_DEVICE_PATH_PROTOCOL_GUID,GlobalGuid=EFI_GLOBAL_VARIABLE;
#ifdef GU_DIAG_CAPTURE
static EFI_GUID AcpiGuid=EFI_ACPI_20_TABLE_GUID,Smbios3Guid=SMBIOS3_TABLE_GUID,Smbios2Guid=SMBIOS_TABLE_GUID,
  EdidActiveGuid=EFI_EDID_ACTIVE_PROTOCOL_GUID,EdidDiscoveredGuid=EFI_EDID_DISCOVERED_PROTOCOL_GUID;
#endif
static EFI_SYSTEM_TABLE *Table;
static UINT32 InitialConfig[64];
static const char *Stage;
static GU_RELEASE_OWNER PendingOwner;
static EFI_STATUS Step(EFI_STATUS Status) {
  GuLog("CHECK stage=%s status=%#llx\n",Stage,(unsigned long long)Status);
  return !GuLogReady() && !EFI_ERROR(Status)?EFI_DEVICE_ERROR:Status;
}
static VOID ConfigLog(const UINT32 *Config) {
  for(UINTN i=0;i<64;i+=4)GuLog("config[%02x]=%08x %08x %08x %08x\n",
    (unsigned)(i*4),Config[i],Config[i+1],Config[i+2],Config[i+3]);
}
static VOID GopInfoLog(UINTN Index,const EFI_GRAPHICS_OUTPUT_MODE_INFORMATION *Info) {
  GuLog("GOP[%u] format=%u size=%ux%u stride=%u\n",(unsigned)Index,
    (unsigned)Info->PixelFormat,Info->HorizontalResolution,Info->VerticalResolution,Info->PixelsPerScanLine);
}
#if !defined(GU_DIAG_TARGET)
static BOOLEAN ConsoleGopCheck(EFI_GRAPHICS_OUTPUT_PROTOCOL *Gop,UINTN Index,
    EFI_GRAPHICS_OUTPUT_MODE_INFORMATION *Output) {
  EFI_GRAPHICS_OUTPUT_PROTOCOL_MODE *mode=Gop->Mode;
  if(mode->Info && mode->SizeOfInfo>=sizeof(*mode->Info)) {
    *Output=*mode->Info;GopInfoLog(Index,Output);return Output->PixelFormat==PixelBltOnly;
  }
  /* RUN02's console aggregator leaves SizeOfInfo zero. Never read an unsized
     Info pointer: QueryMode supplies its own sized, callee-allocated buffer.
     The caller restricts this fallback to a pathless, zero-framebuffer GOP. */
  if(mode->SizeOfInfo || !Gop->QueryMode)return FALSE;
  UINT32 number=mode->Mode;UINTN bytes=0;EFI_GRAPHICS_OUTPUT_MODE_INFORMATION *info=NULL;
  EFI_STATUS status=Gop->QueryMode(Gop,number,&bytes,&info);
  GuLog("GOP[%u] console QueryMode: status=%#llx mode=%u info_bytes=%zu\n",
    (unsigned)Index,(unsigned long long)status,number,(size_t)bytes);
  BOOLEAN valid=!EFI_ERROR(status) && info && bytes>=sizeof(*info);
  if(valid) {
    *Output=*info;GopInfoLog(Index,Output);
    valid=(info->PixelFormat==PixelBltOnly || info->PixelFormat==PixelRedGreenBlueReserved8BitPerColor ||
      info->PixelFormat==PixelBlueGreenRedReserved8BitPerColor) && Gop->Mode==mode && mode->Mode==number &&
      !mode->FrameBufferBase && !mode->FrameBufferSize;
  }
  if(info) {
    status=Gu.bs->FreePool(info);
    if(EFI_ERROR(status)){GuLog("GOP[%u] query FreePool failed: %#llx\n",(unsigned)Index,(unsigned long long)status);valid=FALSE;}
  }
  return valid;
}
static BOOLEAN AmdGopParent(EFI_DEVICE_PATH_PROTOCOL *Path) {
  EFI_DEVICE_PATH_PROTOCOL *remaining=Path;EFI_HANDLE parent=NULL;
  EFI_PCI_IO_PROTOCOL *pci=NULL;UINT32 id=0,subsystem=0;UINTN s,b,d,f;
  if(!Gu.bs->LocateDevicePath)return FALSE;
  EFI_STATUS status=Gu.bs->LocateDevicePath(&PciGuid,&remaining,&parent);
  if(EFI_ERROR(status) || !parent || (UINT8 *)remaining!=(UINT8 *)Path+24)return FALSE;
  status=Gu.bs->HandleProtocol(parent,&PciGuid,(VOID **)&pci);
  if(EFI_ERROR(status) || !pci || !pci->GetLocation || !pci->Pci.Read)return FALSE;
  status=pci->GetLocation(pci,&s,&b,&d,&f);
  if(EFI_ERROR(status) || s || b!=12 || d || f)return FALSE;
  status=pci->Pci.Read(pci,EfiPciIoWidthUint32,0,1,&id);
  if(!EFI_ERROR(status))status=pci->Pci.Read(pci,EfiPciIoWidthUint32,0x2c,1,&subsystem);
  GuLog("AMD GOP PCI parent: status=%#llx id=%#x subsystem=%#x\n",(unsigned long long)status,id,subsystem);
  return !EFI_ERROR(status) && id==GU_AMD_ID && subsystem==GU_AMD_SUBSYSTEM;
}
static BOOLEAN DisplayCheck(VOID) {
  EFI_HANDLE *handles=NULL;UINTN count=0,intel=0;BOOLEAN valid=TRUE;
  EFI_GRAPHICS_OUTPUT_MODE_INFORMATION physical={0},forwarded={0};BOOLEAN forwarding=FALSE;
  EFI_STATUS status=Gu.bs->LocateHandleBuffer(ByProtocol,&GopGuid,NULL,&count,&handles);
  GuLog("GOP enumeration: status=%#llx handles=%zu\n",(unsigned long long)status,(size_t)count);
  if(EFI_ERROR(status) || !handles || !count || count>16){if(handles)GuFree(handles);return FALSE;}
  for(UINTN i=0;i<count;i++) {
    EFI_GRAPHICS_OUTPUT_PROTOCOL *gop=NULL;EFI_DEVICE_PATH_PROTOCOL *path=NULL;
    status=Gu.bs->HandleProtocol(handles[i],&GopGuid,(VOID **)&gop);
    if(EFI_ERROR(status) || !gop || !gop->Mode){
      GuLog("GOP[%u] invalid protocol/mode: status=%#llx\n",(unsigned)i,
        (unsigned long long)status);valid=FALSE;break;
    }
    EFI_GRAPHICS_OUTPUT_PROTOCOL_MODE *mode=gop->Mode;
    status=Gu.bs->HandleProtocol(handles[i],&PathGuid,(VOID **)&path);
    int route=!EFI_ERROR(status) && path?GuDisplayPath(path,256):0;
    GuLog("GOP[%u] path_status=%#llx route=%d framebuffer=%#llx bytes=%zu mode=%u max_mode=%u info_bytes=%zu console=%u\n",
      (unsigned)i,(unsigned long long)status,route,(unsigned long long)mode->FrameBufferBase,
      (size_t)mode->FrameBufferSize,mode->Mode,mode->MaxMode,(size_t)mode->SizeOfInfo,(unsigned)(handles[i]==Table->ConsoleOutHandle));
    if((status==EFI_UNSUPPORTED || status==EFI_NOT_FOUND) && !path && !mode->FrameBufferBase &&
       !mode->FrameBufferSize) {
      EFI_GRAPHICS_OUTPUT_MODE_INFORMATION info;
      if(ConsoleGopCheck(gop,i,&info)) {
        if(info.PixelFormat==PixelBltOnly)continue;
        /* EDK2 ConSplitter forwards QueryMode to its sole physical GOP. Accept
           that RGB/BGR result only on the system console, then match it against
            the one validated AMD GOP after enumeration (handle order varies). */
        if(handles[i]==Table->ConsoleOutHandle && !forwarding) {
          forwarded=info;forwarding=TRUE;continue;
        }
      }
      valid=FALSE;break;
    }
    if(!mode->Info || mode->SizeOfInfo<sizeof(*mode->Info)){valid=FALSE;break;}
    GopInfoLog(i,mode->Info);
     if(EFI_ERROR(status) || !path || route!=1 || !AmdGopParent(path) || !mode->FrameBufferBase ||
       !mode->FrameBufferSize || mode->Info->PixelFormat>PixelBlueGreenRedReserved8BitPerColor ||
       !mode->Info->HorizontalResolution || !mode->Info->VerticalResolution ||
       mode->Info->PixelsPerScanLine<mode->Info->HorizontalResolution ||
       (UINT64)mode->Info->PixelsPerScanLine*mode->Info->VerticalResolution>mode->FrameBufferSize/4) {
      valid=FALSE;break;
    }
    physical=*mode->Info;intel++;
  }
  if(forwarding) {
    BOOLEAN match=intel==1 && forwarded.Version==physical.Version && forwarded.PixelFormat==physical.PixelFormat &&
      forwarded.HorizontalResolution==physical.HorizontalResolution && forwarded.VerticalResolution==physical.VerticalResolution &&
      forwarded.PixelsPerScanLine==physical.PixelsPerScanLine;
    GuLog("GOP console forwarded AMD match=%u\n",match);valid=valid && match;
  }
  GuFree(handles);GuLog("GOP result: valid=%u amd_physical=%zu\n",valid,(size_t)intel);
  return valid && intel==1 && GuLogReady();
}
#else
/* This laptop's discrete GPU drives the panel while the integrated adapter is
   reported phantom. No AMD GOP exists, so the desktop route/parent pins cannot
   apply. GU_PREFLIGHT_ONLY already blocks every write, reset and DMA path;
   this function only records the topology for the family capture. */
#if !defined(GU_EXPERIMENTAL_GA107)
static VOID LogGopPci(UINTN Index,EFI_DEVICE_PATH_PROTOCOL *Path) {
  EFI_DEVICE_PATH_PROTOCOL *rest=Path;EFI_HANDLE parent=NULL;
  EFI_PCI_IO_PROTOCOL *pci=NULL;UINT32 id=0;UINTN s=0,b=0,d=0,f=0;
  EFI_STATUS status=EFI_UNSUPPORTED;
  if(Path && Gu.bs->LocateDevicePath)status=Gu.bs->LocateDevicePath(&PciGuid,&rest,&parent);
  if(!EFI_ERROR(status) && parent)status=Gu.bs->HandleProtocol(parent,&PciGuid,(VOID **)&pci);
  if(!EFI_ERROR(status) && pci && pci->GetLocation)status=pci->GetLocation(pci,&s,&b,&d,&f);
  if(!EFI_ERROR(status) && pci && pci->Pci.Read)status=pci->Pci.Read(pci,EfiPciIoWidthUint32,0,1,&id);
  GuLog("GOP[%u] pci status=%#llx id=%#x bdf=%zu:%zu:%zu.%zu (panel route source)\n",
    (unsigned)Index,(unsigned long long)status,id,(size_t)s,(size_t)b,(size_t)d,(size_t)f);
}
#endif
#if !defined(GU_EXPERIMENTAL_GA107)
static BOOLEAN DisplayCheck(VOID) {
  EFI_HANDLE *handles=NULL;UINTN count=0,usable=0;
  EFI_STATUS status=Gu.bs->LocateHandleBuffer(ByProtocol,&GopGuid,NULL,&count,&handles);
  GuLog("GOP enumeration: status=%#llx handles=%zu\n",(unsigned long long)status,(size_t)count);
  if(EFI_ERROR(status) || !handles || !count || count>16) {
    if(handles)GuFree(handles);
    GuLogText(GU_DIAG_PREFIX " DIAGNOSTIC: no usable GOP enumeration; display topology recorded as unavailable; read-only capture continues.\n");
    return GuLogReady();
  }
  for(UINTN i=0;i<count;i++) {
    EFI_GRAPHICS_OUTPUT_PROTOCOL *gop=NULL;EFI_DEVICE_PATH_PROTOCOL *path=NULL;
    status=Gu.bs->HandleProtocol(handles[i],&GopGuid,(VOID **)&gop);
    if(EFI_ERROR(status) || !gop || !gop->Mode) {
      GuLog("GOP[%u] invalid protocol/mode: status=%#llx\n",(unsigned)i,(unsigned long long)status);
      continue;
    }
    EFI_GRAPHICS_OUTPUT_PROTOCOL_MODE *mode=gop->Mode;
    status=Gu.bs->HandleProtocol(handles[i],&PathGuid,(VOID **)&path);
    int route=!EFI_ERROR(status) && path?GuDisplayPath(path,256):0;
    GuLog("GOP[%u] path_status=%#llx route=%d framebuffer=%#llx bytes=%zu mode=%u max_mode=%u info_bytes=%zu console=%u\n",
      (unsigned)i,(unsigned long long)status,route,(unsigned long long)mode->FrameBufferBase,
      (size_t)mode->FrameBufferSize,mode->Mode,mode->MaxMode,(size_t)mode->SizeOfInfo,(unsigned)(handles[i]==Table->ConsoleOutHandle));
    LogGopPci(i,path);
    if(mode->Info && mode->SizeOfInfo>=sizeof(*mode->Info)) {
      GopInfoLog(i,mode->Info);
      if(mode->Info->HorizontalResolution && mode->Info->VerticalResolution &&
         mode->Info->PixelsPerScanLine>=mode->Info->HorizontalResolution)usable++;
    } else GuLog("GOP[%u] mode info unavailable; topology entry recorded only\n",(unsigned)i);
  }
  GuFree(handles);
  GuLog(GU_DIAG_PREFIX " DIAGNOSTIC: gop_entries=%zu usable_modes=%zu; laptop display topology is recorded, not validated\n",
    (size_t)count,(size_t)usable);
  return GuLogReady();
}
#else
/* A GOP owns the panel only when LocateDevicePath resolves its parent to the
   exact target PciIo. The laptop firmware also exposes a pathless console
   shadow of the same scanout; that duplicate is acceptable, anything else is
   not because a write run must leave the scanout on the unlocked GPU. */
static BOOLEAN TargetGopParent(EFI_DEVICE_PATH_PROTOCOL *Path) {
  EFI_DEVICE_PATH_PROTOCOL *remaining=Path;EFI_HANDLE parent=NULL;
  EFI_PCI_IO_PROTOCOL *pci=NULL;UINT32 id=0,subsystem=0;UINTN s=0,b=0,d=0,f=0;
  if(!Path || !Gu.bs->LocateDevicePath)return FALSE;
  EFI_STATUS status=Gu.bs->LocateDevicePath(&PciGuid,&remaining,&parent);
  /* The PCI node must be consumed; its exact byte count varies with firmware. */
  if(EFI_ERROR(status) || !parent || (UINT8 *)remaining<=(UINT8 *)Path)return FALSE;
  status=Gu.bs->HandleProtocol(parent,&PciGuid,(VOID **)&pci);
  if(EFI_ERROR(status) || !pci || !pci->GetLocation || !pci->Pci.Read)return FALSE;
  status=pci->GetLocation(pci,&s,&b,&d,&f);
  if(EFI_ERROR(status) || s || b!=1 || d || f)return FALSE;
  status=pci->Pci.Read(pci,EfiPciIoWidthUint32,0,1,&id);
  if(!EFI_ERROR(status))status=pci->Pci.Read(pci,EfiPciIoWidthUint32,0x2c,1,&subsystem);
  GuLog("GA107 GOP PCI parent: status=%#llx id=%#x subsystem=%#x bdf=%zu:%zu:%zu.%zu\n",
    (unsigned long long)status,id,subsystem,(size_t)s,(size_t)b,(size_t)d,(size_t)f);
  return !EFI_ERROR(status) && id==GU_BOARD_ID && subsystem==GU_BOARD_SUBSYSTEM;
}
static BOOLEAN DisplayCheck(VOID) {
  EFI_HANDLE *handles=NULL;UINTN count=0,targets=0;BOOLEAN valid=TRUE;
  EFI_GRAPHICS_OUTPUT_MODE_INFORMATION physical={0},shadow={0};
  UINT64 physical_fb=0,shadow_fb=0;UINTN physical_size=0,shadow_size=0;BOOLEAN have_shadow=FALSE;
  EFI_STATUS status=Gu.bs->LocateHandleBuffer(ByProtocol,&GopGuid,NULL,&count,&handles);
  GuLog("GOP enumeration: status=%#llx handles=%zu\n",(unsigned long long)status,(size_t)count);
  if(EFI_ERROR(status) || !handles || !count || count>16) {
    if(handles)GuFree(handles);return FALSE;
  }
  for(UINTN i=0;i<count;i++) {
    EFI_GRAPHICS_OUTPUT_PROTOCOL *gop=NULL;EFI_DEVICE_PATH_PROTOCOL *path=NULL;
    status=Gu.bs->HandleProtocol(handles[i],&GopGuid,(VOID **)&gop);
    if(EFI_ERROR(status) || !gop || !gop->Mode) {
      GuLog("GOP[%u] invalid protocol/mode: status=%#llx\n",(unsigned)i,(unsigned long long)status);
      valid=FALSE;break;
    }
    EFI_GRAPHICS_OUTPUT_PROTOCOL_MODE *mode=gop->Mode;
    status=Gu.bs->HandleProtocol(handles[i],&PathGuid,(VOID **)&path);
    int route=!EFI_ERROR(status) && path?GuDisplayPath(path,256):0;
    GuLog("GOP[%u] path_status=%#llx route=%d framebuffer=%#llx bytes=%zu mode=%u max_mode=%u info_bytes=%zu console=%u\n",
      (unsigned)i,(unsigned long long)status,route,(unsigned long long)mode->FrameBufferBase,
      (size_t)mode->FrameBufferSize,mode->Mode,mode->MaxMode,(size_t)mode->SizeOfInfo,
      (unsigned)(handles[i]==Table->ConsoleOutHandle));
    if(!path) {
      /* Only the system console may shadow the physical target without a path. */
      if(handles[i]!=Table->ConsoleOutHandle || have_shadow || !mode->Info ||
         mode->SizeOfInfo<sizeof(*mode->Info)) {valid=FALSE;break;}
      shadow=*mode->Info;shadow_fb=mode->FrameBufferBase;shadow_size=mode->FrameBufferSize;
      have_shadow=TRUE;continue;
    }
    if(!mode->Info || mode->SizeOfInfo<sizeof(*mode->Info)) {valid=FALSE;break;}
    GopInfoLog(i,mode->Info);
    if(!TargetGopParent(path) || !mode->FrameBufferBase || !mode->FrameBufferSize ||
       mode->Info->PixelFormat>PixelBlueGreenRedReserved8BitPerColor ||
       !mode->Info->HorizontalResolution || !mode->Info->VerticalResolution ||
       mode->Info->PixelsPerScanLine<mode->Info->HorizontalResolution ||
       (UINT64)mode->Info->PixelsPerScanLine*mode->Info->VerticalResolution>mode->FrameBufferSize/4) {
      valid=FALSE;break;
    }
    physical=*mode->Info;physical_fb=mode->FrameBufferBase;physical_size=(UINTN)mode->FrameBufferSize;
    targets++;
  }
  if(valid && have_shadow) {
    BOOLEAN stub=shadow.PixelFormat==PixelBltOnly && !shadow_fb && !shadow_size;
    BOOLEAN match=!stub && shadow.Version==physical.Version && shadow.PixelFormat==physical.PixelFormat &&
      shadow.HorizontalResolution==physical.HorizontalResolution &&
      shadow.VerticalResolution==physical.VerticalResolution &&
      shadow.PixelsPerScanLine==physical.PixelsPerScanLine &&
      shadow_fb==physical_fb && shadow_size==physical_size;
    GuLog("GOP console shadow stub=%u match=%u\n",(unsigned)stub,(unsigned)match);
    valid=stub || match;
  }
  GuFree(handles);
  GuLog("GOP result: valid=%u target_physical=%zu\n",valid,(size_t)targets);
  return valid && targets==1 && GuLogReady();
}
#endif /* GU_EXPERIMENTAL_GA107 */
#endif
static EFI_STATUS ReadConfig(UINT32 *Config) {
  for(UINTN i=0;i<64;i++)if(EFI_ERROR(GuConfigRead(EfiPciIoWidthUint32,(UINT32)i*4,&Config[i]))) {
    GuLog("PCI config read failed: offset=%#x valid_bytes=%u; snapshot incomplete\n",(unsigned)(i*4),(unsigned)(i*4));
    return EFI_DEVICE_ERROR;
  }
  return EFI_SUCCESS;
}
#ifdef GU_DIAG_TARGET
static const char *PcieSpeed(UINT32 Code) {
  switch(Code) {
    case 1:return "2.5GT";
    case 2:return "5GT";
    case 3:return "8GT";
    case 4:return "16GT";
    case 5:return "32GT";
    default:return "unknown";
  }
}
#endif
#ifdef GU_DIAG_TARGET
/* GuCheckConfig stops at the first structural problem and leaves the capability
   offsets empty, but the raw config dump is complete. Walk the same read-only
   chain so the link state is still reported when the dGPU is undecoded. */
static UINTN FindPcieCap(const UINT32 Config[64]) {
  UINTN pointer=(UINT8)Config[0x34/4],steps=0;
  while(pointer && steps++<48 && pointer>=0x40 && pointer<=0xec && !(pointer&3)) {
    UINT32 dword=Config[pointer/4];
    if((dword&0xffU)==0x10U)return pointer;
    pointer=(dword>>8)&0xffU;
  }
  return 0;
}
#endif
static EFI_STATUS ConfigCheck(BOOLEAN Save) {
  UINT32 config[64];GU_CAPS caps;UINTN segment,bus,device,function;
  EFI_STATUS status=Gu.pci->GetLocation(Gu.pci,&segment,&bus,&device,&function);
  GuLog("target location: status=%#llx\n",(unsigned long long)status);
  if(EFI_ERROR(status))return status;
  status=ReadConfig(config);if(EFI_ERROR(status))return status;
  BOOLEAN checked=GuCheckConfig(config,segment,bus,device,function,&caps);
#ifdef GU_DIAG_TARGET
  /* Capture target: revision, MSI-X layout and BAR0 base are recorded, not
     pinned. Identity, class, decode state and capability structure remain
     enforced by GuCheckConfig. */
  BOOLEAN valid=checked && !(config[(caps.pcie+8)/4]&0x00200000U);
  GuLog(GU_DIAG_PREFIX " identity: revision=%#x bar0=%#x msix_cap=%#x subsystem=%#x\n",
    (unsigned)(config[2]&0xffU),(unsigned)config[0x10/4],(unsigned)caps.msix,(unsigned)config[0x2c/4]);
  UINTN pcie=caps.pcie?caps.pcie:FindPcieCap(config);
  if(pcie && pcie<=0xecU) {
    /* Standard PCIe capability: Link Capabilities at +0x0C, Link Control at
       +0x10 and Link Status at +0x12. Both v1 and v2 layouts keep them here.
       Width fields hold the lane count itself (x1=1, x2=2, x8=8, x16=16), not
       width minus one; the speed field is the encoded generation number. */
    UINT32 linkCap=config[(pcie+0x0c)/4],linkCtlStatus=config[(pcie+0x10)/4];
    GuLog(GU_DIAG_PREFIX " PCIe link: max=%s x%u current=%s x%u (cap=%#x ctl_status=%#x)\n",
      PcieSpeed(linkCap&0xfU),(unsigned)((linkCap>>4)&0x3fU),
      PcieSpeed(linkCtlStatus>>16&0xfU),(unsigned)((linkCtlStatus>>20)&0x3fU),
      linkCap,linkCtlStatus);
  } else GuLogText(GU_DIAG_PREFIX " PCIe link: capability missing; link state not captured\n");
  if(!checked && !(config[1]&2U))
    GuLog(GU_DIAG_PREFIX " hybrid note: firmware left the dGPU memory decode off (command=%#x); BAR0/PROM/MMIO stages are skipped by design and the config dump below is authoritative. Switch to Discrete Graphics for the full cold capture.\n",
      (unsigned)(config[1]&0xffffU));
#else
  BOOLEAN valid=checked && config[2]==0x030000a1 && config[0xc8/4]==0x00050011 &&
    config[0x10/4]==GU_BAR0_BASE && !(config[(caps.pcie+8)/4]&0x00200000U);
#endif
  BOOLEAN same=Save || !memcmp(config,InitialConfig,sizeof(config));
  if(Save || !valid || !same)ConfigLog(config);
  GuLog("target BDF=%zu:%zu:%zu.%zu checks=%u pm=%#x pcie=%#x msi=%#x msix=%#x\n",
    (size_t)segment,(size_t)bus,(size_t)device,(size_t)function,checked,
    (unsigned)caps.pm,(unsigned)caps.pcie,(unsigned)caps.msi,(unsigned)caps.msix);
  if(!valid)return EFI_UNSUPPORTED;
  if(!same)return EFI_NOT_READY;
  if(Save)memcpy(InitialConfig,config,sizeof(config));
  Gu.pm_cap=caps.pm;Gu.pcie_cap=caps.pcie;Gu.pcie_version=caps.pcie_version;Gu.msi_cap=caps.msi;Gu.msix_cap=caps.msix;
  return EFI_SUCCESS;
}
static EFI_STATUS RestoreDecode(VOID) {
  UINT32 current[64],normalized[64],after[64];UINTN segment,bus,device,function;
  if(GU_PREFLIGHT_ONLY || !Gu.profile_verified || !Gu.pci || !Gu.owned || !Gu.armed || !Gu.display_ok || Gu.started || Gu.allocations ||
    Gu.dma_count || Gu.fault || Gu.retained)return EFI_ACCESS_DENIED;
  EFI_STATUS status=Gu.pci->GetLocation(Gu.pci,&segment,&bus,&device,&function);
  if(EFI_ERROR(status))return status;
  status=ReadConfig(current);if(EFI_ERROR(status))return status;
  GuLogText("config before decode restore (256 valid bytes):\n");ConfigLog(current);
  if(!GuTargetConfig(current,segment,bus,device,function))return EFI_UNSUPPORTED;
  UINT32 missing=InitialConfig[1]&~current[1]&3U;
  memcpy(normalized,current,sizeof(normalized));normalized[1]|=missing;
  /* Restore only cleared, previously enabled IO/MEM bits. Every other bit,
     including BME, status, BAR, ROM and PM/capability state must be unchanged. */
  if(memcmp(normalized,InitialConfig,sizeof(normalized))) {
    GuLogText("decode restore refused: config differs beyond cleared original IO/MEM bits\n");
    return EFI_UNSUPPORTED;
  }
  if(!missing){GuLogText("decode restore not needed\n");return EFI_SUCCESS;}
  if(!Gu.pci->Attributes)return EFI_UNSUPPORTED;
  UINT64 needed=(missing&1?EFI_PCI_IO_ATTRIBUTE_IO:0)|(missing&2?EFI_PCI_IO_ATTRIBUTE_MEMORY:0);
  UINT64 supported=0,attributes=0;
  status=Gu.pci->Attributes(Gu.pci,EfiPciIoAttributeOperationSupported,0,&supported);
  GuLog("decode supported attributes: status=%#llx mask=%#llx\n",(unsigned long long)status,(unsigned long long)supported);
  if(EFI_ERROR(status))return status;
  if((supported&needed)!=needed)return EFI_UNSUPPORTED;
  status=Gu.pci->Attributes(Gu.pci,EfiPciIoAttributeOperationGet,0,&attributes);
  GuLog("decode current attributes: status=%#llx mask=%#llx\n",(unsigned long long)status,(unsigned long long)attributes);
  if(EFI_ERROR(status))return status;
  GuLog("decode restore intent: saved_command=%#x current_command=%#x missing=%#x attributes=%#llx\n",
    InitialConfig[1]&0xffff,current[1]&0xffff,missing,(unsigned long long)needed);
  if(!GuLogReady() || Gu.fault)return EFI_DEVICE_ERROR;
  /* Never use EFI_PCI_DEVICE_ENABLE: it would also enable bus mastering. */
  EFI_STATUS enabled=Gu.pci->Attributes(Gu.pci,EfiPciIoAttributeOperationEnable,needed,NULL);
  GuLog("decode enable status=%#llx\n",(unsigned long long)enabled);
  if(!GuLogReady() || Gu.fault)return EFI_ERROR(enabled)?enabled:EFI_DEVICE_ERROR;
  /* Even an error may follow a partial hardware effect. Capture it if readable,
     but never turn an API error into success merely because readback matches. */
  status=ReadConfig(after);
  BOOLEAN matched=FALSE;
  if(!EFI_ERROR(status)) {
    GuLogText("config after decode restore (256 valid bytes):\n");ConfigLog(after);
    matched=!memcmp(after,InitialConfig,sizeof(after));GuLog("decode readback matched=%u\n",matched);
  }
  if(EFI_ERROR(enabled))return enabled;
  if(EFI_ERROR(status))return status;
  if(!GuLogReady() || Gu.fault)return EFI_DEVICE_ERROR;
  return matched?EFI_SUCCESS:EFI_COMPROMISED_DATA;
}
static EFI_STATUS FindTarget(VOID) {
  EFI_HANDLE *handles=NULL;UINTN count=0,found=0;
#ifdef GU_DIAG_TARGET
  UINTN displays=0;BOOLEAN intel_display=FALSE;
#endif
  EFI_STATUS status=Gu.bs->LocateHandleBuffer(ByProtocol,&PciGuid,NULL,&count,&handles);
  GuLog("PCI enumeration: status=%#llx handles=%zu\n",(unsigned long long)status,(size_t)count);
  if(EFI_ERROR(status) || !handles || !count || count>256){if(handles)GuFree(handles);return EFI_NOT_FOUND;}
  for(UINTN i=0;i<count;i++) {
    EFI_PCI_IO_PROTOCOL *pci=NULL;UINT32 id=0;
    status=Gu.bs->HandleProtocol(handles[i],&PciGuid,(VOID **)&pci);
    if(!EFI_ERROR(status) && pci)status=pci->Pci.Read(pci,EfiPciIoWidthUint32,0,1,&id);
    if(EFI_ERROR(status) || !pci){GuLog("PCI scan failed: index=%zu status=%#llx\n",(size_t)i,(unsigned long long)status);status=EFI_DEVICE_ERROR;break;}
    if(id==GU_BOARD_ID){found++;Gu.handle=handles[i];Gu.pci=pci;}
#ifdef GU_DIAG_TARGET
    /* Inventory every display controller the firmware exposes. This shows
       whether the Intel iGPU is present at the platform level, separately
       from what Windows reports for the disabled adapter. */
    UINT32 cls=0;UINTN ls=0,lb=0,ld=0,lf=0;
    EFI_STATUS classStatus=pci->Pci.Read(pci,EfiPciIoWidthUint32,8,1,&cls);
    if(!EFI_ERROR(classStatus) && ((cls>>24)&0xffU)==3U) {
      EFI_STATUS locationStatus=pci->GetLocation?pci->GetLocation(pci,&ls,&lb,&ld,&lf):EFI_UNSUPPORTED;
      displays++;
      GuLog("PCI display[%u] id=%#x class=%#x rev=%u location=%#llx bdf=%zu:%zu:%zu.%zu\n",
        (unsigned)(displays-1),id,cls,(unsigned)(cls&0xffU),(unsigned long long)locationStatus,
        (size_t)ls,(size_t)lb,(size_t)ld,(size_t)lf);
      if((id&0xffffU)==0x8086U)intel_display=TRUE;
    }
#endif
  }
  GuFree(handles);GuLog("PCI target matches=%zu status=%#llx\n",(size_t)found,(unsigned long long)status);
#ifdef GU_DIAG_TARGET
  GuLog(GU_DIAG_PREFIX " iGPU: %s; display_controllers=%zu\n",
    intel_display?"present in firmware":"absent from firmware",(size_t)displays);
#endif
  if(EFI_ERROR(status) || found!=1)return EFI_UNSUPPORTED;
  return ConfigCheck(TRUE);
}
static EFI_STATUS BarCheck(VOID) {
  EFI_ACPI_ADDRESS_SPACE_DESCRIPTOR *r=NULL;
  EFI_STATUS status=Gu.pci->GetBarAttributes(Gu.pci,0,NULL,(VOID **)&r);
  GuLog("bar0 query: status=%#llx\n",(unsigned long long)status);
  if(!EFI_ERROR(status)) {
    if(r && r->Desc==ACPI_ADDRESS_SPACE_DESCRIPTOR && r->Len==sizeof(*r)-3)
      GuLog("bar0 descriptor: type=%u granularity=%llu min=%#llx max=%#llx length=%#llx translation=%#llx\n",
        (unsigned)r->ResType,(unsigned long long)r->AddrSpaceGranularity,(unsigned long long)r->AddrRangeMin,
        (unsigned long long)r->AddrRangeMax,(unsigned long long)r->AddrLen,(unsigned long long)r->AddrTranslationOffset);
#ifdef GU_DIAG_TARGET
    /* The laptop firmware does not place BAR0 at the pinned GA102 base. Accept
       a 32- or 64-bit, power-of-two aperture large enough for the 1 MiB PROM
       window at +0x300000, including a full Resizable BAR mapping, and record
       the actual placement and size for the capture. */
#ifdef GU_GB206_2D04
    const UINT64 max_aperture=0x400000000ULL; /* 16 GiB full ReBAR aperture */
#else
    const UINT64 max_aperture=0x200000000ULL;
#endif
    if(!r || r->Desc!=ACPI_ADDRESS_SPACE_DESCRIPTOR || r->Len!=sizeof(*r)-3 || r->ResType!=0 ||
      !r->AddrRangeMin || r->AddrTranslationOffset ||
      r->AddrLen<0x400000 || r->AddrLen>max_aperture || (r->AddrLen&(r->AddrLen-1)) ||
      (r->AddrSpaceGranularity!=32 && r->AddrSpaceGranularity!=64) ||
      ((UINT8 *)(r+1))[0]!=ACPI_END_TAG_DESCRIPTOR)status=EFI_UNSUPPORTED;
#else
    if(!r || r->Desc!=ACPI_ADDRESS_SPACE_DESCRIPTOR || r->Len!=sizeof(*r)-3 || r->ResType!=0 ||
      r->AddrRangeMin!=GU_BAR0_BASE || r->AddrLen!=0x1000000 || r->AddrTranslationOffset ||
      /* UEFI describes an inclusive end; pinned EDK2 PciBusDxe instead returns
         PciBar.Alignment. Both representations describe this exact 16 MiB BAR. */
      (r->AddrRangeMax!=0xf5ffffff && r->AddrRangeMax!=0x00ffffff) ||
      r->AddrSpaceGranularity!=32 || ((UINT8 *)(r+1))[0]!=ACPI_END_TAG_DESCRIPTOR)status=EFI_UNSUPPORTED;
#endif
    else {
      UINT8 *raw=(UINT8 *)r,sum=0;
      for(UINTN i=0;i<sizeof(*r)+2;i++)sum=(UINT8)(sum+raw[i]);
      if(raw[sizeof(*r)+1] && sum)status=EFI_COMPROMISED_DATA;
      else {
        Gu.bar_base=r->AddrRangeMin;Gu.bar_size=r->AddrLen;
#ifdef GU_DIAG_TARGET
        GuLog(GU_DIAG_PREFIX " BAR0: base=%#llx size=%#llx max=%#llx gran=%llu (runtime placement, not pinned)\n",
          (unsigned long long)r->AddrRangeMin,(unsigned long long)r->AddrLen,
          (unsigned long long)r->AddrRangeMax,(unsigned long long)r->AddrSpaceGranularity);
        /* Derived ReBAR indication: a full or large VRAM aperture needs a
           resizable BAR. The extended capability itself is not read here. */
        UINT64 vram=(UINT64)GU_DEVICE_MEMORY_SIZE<<20;
        const char *rebar=r->AddrLen>=vram?"full":(r->AddrLen>=0x10000000ULL?"partial":"off");
        GuLog(GU_DIAG_PREFIX " ReBAR: bar0=%#llx vram=%#llx above_4g=%u state=%s (derived from BAR0 aperture)\n",
          (unsigned long long)r->AddrLen,(unsigned long long)vram,
          (unsigned)(r->AddrRangeMin+r->AddrLen>0x100000000ULL),rebar);
#endif
      }
    }
  }
  if(r)GuFree(r);return status;
}
static EFI_STATUS ColdCheck(VOID) {
  Gu.profile_verified=FALSE;
#ifdef GU_GB206_2D04
  UINT32 chip=0,boot1=0;
  EFI_STATUS chip_status=GuRead32Optional(0,&chip),boot_status=GuRead32Optional(4,&boot1);
  GuLog("GB206 CAPTURE chip=%#x pmc_boot1=%#x read_status=%#llx/%#llx\n",chip,boot1,
    (unsigned long long)chip_status,(unsigned long long)boot_status);
  GuLogText("GB206 Blackwell: Ampere selector/GFW/WPR2 offsets are not read (unverified on this family); no unlock path exists.\n");
  GuLogText("DIAGNOSTIC PREFLIGHT ONLY: cannot arm; no GPU writes/reset/DMA/driver release\n");
  return (EFI_ERROR(chip_status)||EFI_ERROR(boot_status)||Gu.fault)?EFI_DEVICE_ERROR:EFI_NOT_READY;
#else
  UINT32 chip=GuRead32(0);
  struct gpu_unlock_gfw_sample s={.config_ok=true,.plm=GuRead32(GU_GFW_PLM_OFFSET),
    .boot=GuRead32(GU_GFW_BOOT_OFFSET),.cpuctl=GuRead32(GU_GFW_CPUCTL_OFFSET)};
  UINT32 hi=GuRead32(0x1fa828),plm=GuRead32(GU_FEAT_PLM_OFFSET),ss0=GuRead32(GU_FEAT_SS0_OFFSET),ss1=GuRead32(GU_FEAT_SS1_OFFSET);
  GuLog("cold state: chip=%#x plm=%#x gfw=%#x/%#x/%#x WPR2_HI=%#x SS0=%#x SS1=%#x\n",
    chip,plm,s.plm,s.boot,s.cpuctl,hi,ss0,ss1);
  UINT32 memory=GuRead32(0x1183a4);
#if !defined(GU_EXPERIMENTAL)
  GuLog("DIAGNOSTIC PREFLIGHT ONLY: chip baseline=UNKNOWN SS0 baseline=UNKNOWN memory=%#x expected=%#x; cannot arm; no GPU writes/reset/DMA/driver release\n",memory,GU_DEVICE_MEMORY_SIZE);
#ifdef GU_GA107_25EC
  GuLog(GU_DIAG_PREFIX " cold expected: chip=0xb77000a1 (family revision, runtime authoritative) memory=0x1800 subsystem=%#x\n",GU_BOARD_SUBSYSTEM);
  GuLog(GU_DIAG_PREFIX " CAPTURE chip=%#x memory=%#x ss0=%#x ss1=%#x plm=%#x gfw=%#x/%#x/%#x wpr2_hi=%#x\n",
    chip,memory,ss0,ss1,plm,s.plm,s.boot,s.cpuctl,hi);
  /* PMC BOOT_0/1 and the GSP Falcon config block are already powered and read
     by the capture above. The fuse block is deliberately not probed: an
     unclocked fuse read can stall the GPU before any report is flushed. */
  GuLog(GU_DIAG_PREFIX " straps: pmc_boot0=%#x pmc_boot1=%#x memory=%#x gsp_hwcfg2=%#x\n",
    chip,GuRead32(4),memory,GuRead32(0x110118));
  GuLogText(GU_DIAG_PREFIX " fuses: block not probed by design; straps, selectors, GFW state and PROM hash are the safe capture set.\n");
#endif
  return Gu.fault?EFI_DEVICE_ERROR:EFI_NOT_READY;
#else
#ifdef GU_ENTRY_LATCHED
  UINT32 entry0=0,entry1=0;BOOLEAN latched=GuGetEntrySelectors(&entry0,&entry1);
  GuLog("cold expected: profile=%s chip=%#x memory=%#x entry_latched=%u SS0=%#x SS1=%#x SS0target=0x88888888 SS1policy=%s entry=%#x target=0x8\n",
    GU_STOCK_PROFILE_NAME,GU_STOCK_PROFILE_CHIP,GU_DEVICE_MEMORY_SIZE,latched,entry0,entry1,
#ifdef GU_ENTRY_LATCHED_SS1_PRESERVE
    "preserve",
#else
    "target",
#endif
    entry1);
#else
  GuLog("cold expected: profile=%s chip=%#x memory=%#x SS0=%#x SS1=%#x\n",
    GU_STOCK_PROFILE_NAME,GU_STOCK_PROFILE_CHIP,GU_DEVICE_MEMORY_SIZE,GU_STOCK_PROFILE_SS0,6U);
#endif
  GuLog("cold observed: profile=%s chip=%#x memory=%#x SS0=%#x SS1=%#x\n",
    GU_STOCK_PROFILE_NAME,chip,memory,ss0,ss1);
  if(Gu.fault)return EFI_DEVICE_ERROR;
  if(chip!=GU_STOCK_PROFILE_CHIP || memory!=GU_DEVICE_MEMORY_SIZE ||
     gpu_unlock_gfw_assess(&s) || s.plm!=0x8b8f || s.boot!=0x3ff || s.cpuctl!=0x10 ||
     hi!=0 || plm!=0xffffff8f || !Gu.prom_verified)
    return EFI_NOT_READY;
#ifdef GU_ENTRY_LATCHED
  if(!GuLatchEntrySelectors(ss0,ss1))return EFI_NOT_READY;
  GuLog("entry selectors: latched_once=1 SS0=%#x SS1=%#x SS0target=0x88888888 SS1policy=%s SS1target=0x8\n",ss0,ss1,
#ifdef GU_ENTRY_LATCHED_SS1_PRESERVE
    "preserve",
#else
    "full",
#endif
    ss1);
  /* Logging is external I/O: a failed log never authorizes this profile. */
  if(!GuLogReady() || Gu.fault)return EFI_DEVICE_ERROR;
#else
  if(ss0!=GU_STOCK_PROFILE_SS0 || ss1!=6)return EFI_NOT_READY;
#endif
  Gu.profile_verified=TRUE;
#ifdef GU_ENTRY_LATCHED
  GuLog("EXPERIMENTAL exact-card profile %s verified; SS0target=0x88888888 SS1policy=%s entry=%#x target=0x8; hardware untested.\n",GU_STOCK_PROFILE_NAME,
#ifdef GU_ENTRY_LATCHED_SS1_PRESERVE
    "preserve",
#else
    "full",
#endif
    ss1);
#else
  GuLog("EXPERIMENTAL exact-card profile %s verified; SS1 target 8 effect remains hardware untested.\n",GU_STOCK_PROFILE_NAME);
#endif
  return EFI_SUCCESS;
#endif
#endif
}
#if defined(GU_DIAG_CAPTURE) && (!defined(GU_GB206_2D04) || defined(GU_GB206_PROM_CAPTURE))
static const char *HexSha256(const UINT8 Digest[32]) {
  static const char hex[]="0123456789abcdef";static char text[65];
  for(UINTN i=0;i<32;i++){text[i*2]=hex[Digest[i]>>4];text[i*2+1]=hex[Digest[i]&15];}
  text[64]=0;return text;
}
/* The driver-facing VBIOS image starts with "NVGI" and need not begin at the
   first byte of the 1 MiB PROM window. Report every image start with its hash
   so a dump taken from Windows can be matched byte for byte. */
static VOID LogPromImages(const UINT8 *Prom,UINTN Size) {
  for(UINTN i=0;i+4<=Size;i++) {
    UINT8 digest[32];
    if(Prom[i]!='N' || Prom[i+1]!='V' || Prom[i+2]!='G' || Prom[i+3]!='I')continue;
    GuSha256(Prom+i,Size-i,digest);
    GuLog(GU_DIAG_PREFIX " PROM image at +%#x bytes=%u sha256=%s\n",
      (unsigned)i,(unsigned)(Size-i),HexSha256(digest));
  }
}
#endif
#ifdef GU_DIAG_CAPTURE
/* Read-only capture set. Everything here is bounded, optional and non-faulting:
   a missing ACPI/SMBIOS table, an EDID-less panel or an unreadable register is
   recorded in REPORT.TXT instead of aborting the diagnostic. */
#define GU_CAPTURE_MAX_BYTES (1024*1024)
#define GU_ACPI_MAX_BYTES (2*1024*1024)
#define GU_ACPI_MAX_TABLES 64
static const UINT32 MmioAllowlist[]={
#ifdef GU_GB206_2D04
  /* Blackwell: only PMC BOOT_0/1 are architecturally stable. The Ampere
     selector/GFW/WPR2/layout offsets below are unverified on this family and
     an unclocked read can stall the GPU before the report is flushed. */
  0x00000000U,0x00000004U
#else
  0x00000000U,0x00000004U,0x00110100U,0x00110118U,0x00118128U,0x00118234U,
  0x001183a4U,0x001fa828U,0x00823804U,0x0082381cU,0x00823820U,
  /* Layout inputs read by the kernel's unlock_transaction_layout() before any
     firmware runs. The fuse block stays out: an unclocked fuse read can stall
     the GPU before the report is flushed. */
  0x00625f04U,0x001fa7c4U,0x001fa7c8U,0x001fa7ccU,0x001fa824U,0x001fa82cU,
  0x001fa830U,0x00823818U
#endif
};
static UINT32 Load32(const UINT8 *P) {
  return P[0]|((UINT32)P[1]<<8)|((UINT32)P[2]<<16)|((UINT32)P[3]<<24);
}
static UINT64 Load64(const UINT8 *P) {
  UINT64 value=0;for(UINTN i=8;i>0;i--)value=(value<<8)|P[i-1];return value;
}
static VOID Store32(UINT8 *P, UINT32 V) {memcpy(P,&V,4);}
static BOOLEAN PrintableSignature(const UINT8 *P) {
  for(UINTN i=0;i<4;i++)if(P[i]<0x20 || P[i]>0x7e)return FALSE;
  return TRUE;
}
static VOID *ConfigTable(EFI_GUID *Guid) {
  if(!Table->ConfigurationTable)return NULL;
  for(UINTN i=0;i<Table->NumberOfTableEntries;i++)
    if(!memcmp(&Table->ConfigurationTable[i].VendorGuid,Guid,sizeof(*Guid)) &&
       Table->ConfigurationTable[i].VendorTable)return Table->ConfigurationTable[i].VendorTable;
  return NULL;
}
typedef struct {UINT32 Signature,Length;const UINT8 *Data;} GU_CAPTURE_TABLE;
static EFI_STATUS CaptureAcpi(VOID) {
  GU_CAPTURE_TABLE items[GU_ACPI_MAX_TABLES];UINTN count=0;UINTN used=16;
  const UINT8 *rsdp=ConfigTable(&AcpiGuid),*xsdt=NULL;
  BOOLEAN xsdp=FALSE;const char *entry="none";
  if(rsdp && !memcmp(rsdp,"RSD PTR ",8) && Load32(rsdp+20)>=36 && Load32(rsdp+20)<=4096) {
    UINT8 revision=rsdp[15];
    if(revision>=2) {
      UINT64 address=Load64(rsdp+24);
      if(address){xsdt=(const UINT8 *)(UINTN)address;xsdp=TRUE;}
    }
    if(!xsdt) {
      UINT32 address=Load32(rsdp+16);
      if(address)xsdt=(const UINT8 *)(UINTN)address;
    }
    entry=xsdp?"XSDP":"RSDP";
    items[count].Signature=Load32(rsdp);items[count].Length=revision>=2?36:20;items[count].Data=rsdp;
    used+=16+((items[count].Length+3)&~(UINTN)3);count++;
  }
  if(xsdt && PrintableSignature(xsdt)) {
    UINT32 length=Load32(xsdt+4);
    BOOLEAN extended=!memcmp(xsdt,"XSDT",4);
    if((extended || !memcmp(xsdt,"RSDT",4)) && length>=36 && length<=GU_ACPI_MAX_BYTES) {
      UINTN stride=extended?8:4,available=(length-36)/stride;
      UINTN needed=16+((length+3)&~(UINTN)3);
      if(count<GU_ACPI_MAX_TABLES && used+needed<=GU_ACPI_MAX_BYTES) {
        items[count].Signature=Load32(xsdt);items[count].Length=length;items[count].Data=xsdt;
        used+=needed;count++;
      }
      for(UINTN i=0;i<available && count<GU_ACPI_MAX_TABLES;i++) {
        const UINT8 *slot=xsdt+36+i*stride;
        UINT64 address=extended?Load64(slot):(UINT64)Load32(slot);
        if(!address)continue;
        const UINT8 *table=(const UINT8 *)(UINTN)address;
        if(!PrintableSignature(table))continue;
        UINT32 table_length=Load32(table+4);
        if(table_length<36 || table_length>GU_ACPI_MAX_BYTES)continue;
        BOOLEAN seen=FALSE;
        for(UINTN j=0;j<count;j++)if(items[j].Data==table)seen=TRUE;
        if(seen)continue;
        needed=16+((table_length+3)&~(UINTN)3);
        if(used+needed>GU_ACPI_MAX_BYTES)break;
        items[count].Signature=Load32(table);items[count].Length=table_length;items[count].Data=table;
        used+=needed;count++;
      }
    }
  }
  /* The FACP, not the XSDT, points at the DSDT and FACS: follow both so the
     capture carries the tables the OS would actually consume. */
  UINTN dsdt=0,facs=0;
  const UINT8 *facp=NULL;
  for(UINTN i=0;i<count;i++)if(!memcmp(&items[i].Signature,"FACP",4))facp=items[i].Data;
  if(facp) {
    UINT32 facp_length=Load32(facp+4);
    UINT64 dsdt_address=0,facs_address=0;
    if(facp_length>=148){dsdt_address=Load64(facp+140);facs_address=Load64(facp+132);}
    if(!dsdt_address && facp_length>=44)dsdt_address=Load32(facp+40);
    if(!facs_address && facp_length>=40)facs_address=Load32(facp+36);
    const UINT8 *dsdt_ptr=dsdt_address?(const UINT8 *)(UINTN)dsdt_address:NULL;
    const UINT8 *facs_ptr=facs_address?(const UINT8 *)(UINTN)facs_address:NULL;
    if(dsdt_ptr && !memcmp(dsdt_ptr,"DSDT",4)) {
      UINT32 dsdt_length=Load32(dsdt_ptr+4);
      UINTN needed=16+((dsdt_length+3)&~(UINTN)3);
      BOOLEAN seen=FALSE;
      for(UINTN i=0;i<count;i++)if(items[i].Data==dsdt_ptr)seen=TRUE;
      if(!seen && dsdt_length>=36 && dsdt_length<=GU_ACPI_MAX_BYTES &&
         count<GU_ACPI_MAX_TABLES && used+needed<=GU_ACPI_MAX_BYTES) {
        items[count].Signature=Load32(dsdt_ptr);items[count].Length=dsdt_length;items[count].Data=dsdt_ptr;
        used+=needed;count++;dsdt=1;
      }
    }
    if(facs_ptr && !memcmp(facs_ptr,"FACS",4)) {
      UINT32 facs_length=Load32(facs_ptr+4);
      UINTN needed=16+((facs_length+3)&~(UINTN)3);
      BOOLEAN seen=FALSE;
      for(UINTN i=0;i<count;i++)if(items[i].Data==facs_ptr)seen=TRUE;
      if(!seen && facs_length>=64 && facs_length<=4096 &&
         count<GU_ACPI_MAX_TABLES && used+needed<=GU_ACPI_MAX_BYTES) {
        items[count].Signature=Load32(facs_ptr);items[count].Length=facs_length;items[count].Data=facs_ptr;
        used+=needed;count++;facs=1;
      }
    }
  }
  UINTN size=used;
  UINT8 *file=GuAlloc(size);if(!file)return EFI_OUT_OF_RESOURCES;
  memset(file,0,size);memcpy(file,"GUACPI01",8);
  Store32(file+8,(UINT32)count);Store32(file+12,(UINT32)size);
  UINTN offset=16+count*16;
  for(UINTN i=0;i<count;i++) {
    UINT8 *record=file+16+i*16;
    Store32(record,items[i].Signature);Store32(record+4,items[i].Length);
    Store32(record+8,(UINT32)offset);Store32(record+12,0);
    memcpy(file+offset,items[i].Data,items[i].Length);
    offset+=(items[i].Length+3)&~(UINTN)3;
  }
  GuLog(GU_DIAG_PREFIX " ACPI: tables=%u bytes=%u entry=%s\n",(unsigned)count,(unsigned)size,entry);
  GuLog(GU_DIAG_PREFIX " ACPI extras: dsdt=%u facs=%u\n",(unsigned)dsdt,(unsigned)facs);
  EFI_STATUS wrote=GuIoWriteFile(L"ACPI.BIN",file,size);
  GuFree(file);
  GuLog(GU_DIAG_PREFIX " ACPI file: name=ACPI.BIN bytes=%u status=%#llx\n",(unsigned)size,(unsigned long long)wrote);
  return GuLogReady()?EFI_SUCCESS:EFI_DEVICE_ERROR;
}
static EFI_STATUS CaptureSmbios(VOID) {
  const UINT8 *entry=ConfigTable(&Smbios3Guid),*table=NULL;
  UINT8 source=0,major=0,minor=0;UINT32 cap=0;
  if(entry && !memcmp(entry,"_SM3_",5) && entry[6]>=0x18) {
    source=3;major=entry[7];minor=entry[8];cap=Load32(entry+12);
    table=(const UINT8 *)(UINTN)Load64(entry+16);
  } else {
    entry=ConfigTable(&Smbios2Guid);
    if(entry && !memcmp(entry,"_SM_",4) && entry[5]>=0x1f) {
      source=2;major=entry[6];minor=entry[7];
      cap=(UINT32)entry[0x16]|((UINT32)entry[0x17]<<8);
      table=(const UINT8 *)(UINTN)Load32(entry+0x18);
    }
  }
  if(!table || cap<4 || cap>GU_CAPTURE_MAX_BYTES) {
    source=0;major=minor=0;cap=0;table=NULL;
  }
  /* The SMBIOS3 entry point only carries a maximum size; the real table end is
     the end-of-table structure, so walk both formats to find it. */
  UINTN structures=0,length=0;
  if(table) {
    UINTN offset=0;
    while(offset+4<=cap && structures<256) {
      UINT8 structure_length=table[offset+1];
      if(structure_length<4 || offset+structure_length>cap)break;
      structures++;
      UINTN next=offset+structure_length;
      while(next+1<cap && (table[next] || table[next+1]))next++;
      if(next+1>=cap)break;
      length=next+2;
      if(table[offset]==127)break;
      offset=length;
    }
  }
  UINTN size=20+length;
  UINT8 *file=GuAlloc(size);if(!file)return EFI_OUT_OF_RESOURCES;
  memset(file,0,size);memcpy(file,"GUSMBIOS",8);
  file[8]=source;file[9]=major;file[10]=minor;
  Store32(file+12,(UINT32)length);Store32(file+16,(UINT32)structures);
  if(length)memcpy(file+20,table,length);
  GuLog(GU_DIAG_PREFIX " SMBIOS: source=%s major=%u minor=%u structures=%u bytes=%u\n",
    source==3?"SMBIOS3":source==2?"SMBIOS2":"none",(unsigned)major,(unsigned)minor,
    (unsigned)structures,(unsigned)length);
  EFI_STATUS wrote=GuIoWriteFile(L"SMBIOS.BIN",file,size);
  GuFree(file);
  GuLog(GU_DIAG_PREFIX " SMBIOS file: name=SMBIOS.BIN bytes=%u status=%#llx\n",(unsigned)size,(unsigned long long)wrote);
  return GuLogReady()?EFI_SUCCESS:EFI_DEVICE_ERROR;
}
static EFI_STATUS FirmwareTables(VOID) {
  UINTN acpi=0,smbios=0;
  for(UINTN i=0;i<Table->NumberOfTableEntries;i++) {
    EFI_GUID *guid=&Table->ConfigurationTable[i].VendorGuid;
    if(!memcmp(guid,&AcpiGuid,sizeof(*guid)))acpi++;
    if(!memcmp(guid,&Smbios3Guid,sizeof(*guid)))smbios++;
  }
  GuLog(GU_DIAG_PREFIX " firmware tables: entries=%u acpi_rsdp=%u smbios3=%u\n",
    (unsigned)Table->NumberOfTableEntries,(unsigned)acpi,(unsigned)smbios);
  CaptureAcpi();
  CaptureSmbios();
  return GuLogReady()?EFI_SUCCESS:EFI_DEVICE_ERROR;
}
static EFI_STATUS CaptureConfig(VOID) {
  UINT8 *file=GuAlloc(0x1000);if(!file)return EFI_OUT_OF_RESOURCES;
  memset(file,0,0x1000);
  UINTN valid=0;
  for(UINTN offset=0;offset<0x1000;offset+=4) {
    UINT32 value=0;
    if(EFI_ERROR(GuConfigReadOptional(Gu.pci,EfiPciIoWidthUint32,(UINT32)offset,&value)))break;
    memcpy(file+offset,&value,4);valid=offset+4;
  }
  EFI_STATUS wrote=GuIoWriteFile(L"CONFIG.BIN",file,0x1000);
  GuFree(file);
  GuLog(GU_DIAG_PREFIX " config dump: name=CONFIG.BIN bytes=4096 valid=%u status=%#llx\n",
    (unsigned)valid,(unsigned long long)wrote);
  return GuLogReady()?EFI_SUCCESS:EFI_DEVICE_ERROR;
}
static EFI_STATUS CapturePci(VOID) {
  EFI_HANDLE *handles=NULL;UINTN count=0;
  EFI_STATUS status=Gu.bs->LocateHandleBuffer(ByProtocol,&PciGuid,NULL,&count,&handles);
  if(EFI_ERROR(status) || !handles)count=0;
  if(count>64)count=64;
  UINTN size=16+count*(16+256),recorded=0,failed=0,offset=16;
  UINT8 *file=GuAlloc(size);if(!file){if(handles)GuFree(handles);return EFI_OUT_OF_RESOURCES;}
  memset(file,0,size);memcpy(file,"GUPCI001",8);
  for(UINTN i=0;i<count;i++) {
    EFI_PCI_IO_PROTOCOL *pci=NULL;
    if(EFI_ERROR(Gu.bs->HandleProtocol(handles[i],&PciGuid,(VOID **)&pci)) || !pci){failed++;continue;}
    UINTN segment=0,bus=0,device=0,function=0;
    if(pci->GetLocation)pci->GetLocation(pci,&segment,&bus,&device,&function);
    UINT8 *record=file+offset;offset+=16+256;recorded++;
    Store32(record,(UINT32)segment);
    Store32(record+4,(UINT32)((bus<<16)|(device<<8)|function));
    for(UINTN d=0;d<64;d++) {
      UINT32 value=0;
      if(EFI_ERROR(GuConfigReadOptional(pci,EfiPciIoWidthUint32,(UINT32)d*4,&value)))break;
      memcpy(record+16+d*4,&value,4);
      if(d==0)Store32(record+8,value);
      if(d==2)Store32(record+12,value);
    }
  }
  GuFree(handles);
  Store32(file+8,(UINT32)recorded);Store32(file+12,(UINT32)(16+256));
  GuLog(GU_DIAG_PREFIX " PCI inventory: handles=%u recorded=%u failed=%u\n",
    (unsigned)count,(unsigned)recorded,(unsigned)failed);
  EFI_STATUS wrote=GuIoWriteFile(L"PCI.BIN",file,size);
  GuFree(file);
  GuLog(GU_DIAG_PREFIX " PCI file: name=PCI.BIN bytes=%u status=%#llx\n",(unsigned)size,(unsigned long long)wrote);
  return GuLogReady()?EFI_SUCCESS:EFI_DEVICE_ERROR;
}
static EFI_STATUS CaptureEdid(VOID) {
  EFI_GUID *sources[2]={&EdidActiveGuid,&EdidDiscoveredGuid};
  UINT8 *data=GuAlloc(4*4096);
  if(!data)return EFI_OUT_OF_RESOURCES;
  UINTN records=0,bytes=0;UINT32 sizes[4]={0},record_source=0;const char *source="none";
  for(UINTN s=0;s<2 && !records;s++) {
    EFI_HANDLE *handles=NULL;UINTN count=0;
    if(EFI_ERROR(Gu.bs->LocateHandleBuffer(ByProtocol,sources[s],NULL,&count,&handles)) || !handles)continue;
    if(count>64)count=64;
    for(UINTN i=0;i<count && records<4;i++) {
      EFI_EDID_ACTIVE_PROTOCOL *edid=NULL;
      if(EFI_ERROR(Gu.bs->HandleProtocol(handles[i],sources[s],(VOID **)&edid)) || !edid || !edid->Edid)continue;
      if(edid->SizeOfEdid<128 || edid->SizeOfEdid>4096)continue;
      if(memcmp(edid->Edid,"\x00\xff\xff\xff\xff\xff\xff\x00",8))continue;
      memcpy(data+bytes,edid->Edid,edid->SizeOfEdid);
      sizes[records]=edid->SizeOfEdid;
      bytes+=edid->SizeOfEdid;records++;
      record_source=s?0:1;source=s?"discovered":"active";
    }
    GuFree(handles);
  }
  UINTN size=16+records*12+bytes;
  UINT8 *file=GuAlloc(size);if(!file){GuFree(data);return EFI_OUT_OF_RESOURCES;}
  memset(file,0,size);memcpy(file,"GUEDID01",8);
  Store32(file+8,(UINT32)records);Store32(file+12,0);
  UINTN offset=16+records*12,copied=0;
  for(UINTN i=0;i<records;i++) {
    UINT8 *record=file+16+i*12;
    Store32(record,record_source);Store32(record+4,sizes[i]);Store32(record+8,(UINT32)offset);
    memcpy(file+offset,data+copied,sizes[i]);
    offset+=sizes[i];copied+=sizes[i];
  }
  GuFree(data);
  GuLog(GU_DIAG_PREFIX " EDID: records=%u bytes=%u source=%s\n",(unsigned)records,(unsigned)bytes,source);
  EFI_STATUS wrote=GuIoWriteFile(L"EDID.BIN",file,size);
  GuFree(file);
  GuLog(GU_DIAG_PREFIX " EDID file: name=EDID.BIN bytes=%u status=%#llx\n",(unsigned)size,(unsigned long long)wrote);
  return GuLogReady()?EFI_SUCCESS:EFI_DEVICE_ERROR;
}
/* Mirrors only the reservation arithmetic of the kernel's layout so the
   report can be compared one-to-one with its "layout inputs" log line. A
   missing or rejected input is reported as unavailable, never guessed. */
#ifndef GU_GB206_2D04
static VOID LayoutEstimate(const UINT8 *file,UINTN entries) {
  UINT32 fb=0,vga=0,plm=0,lo=0,hi=0;BOOLEAN have_fb=FALSE,have_vga=FALSE,
    have_plm=FALSE,have_lo=FALSE,have_hi=FALSE;
  for(UINTN i=0;i<entries;i++) {
    const UINT8 *record=file+16+i*16;UINT32 offset=Load32(record);
    if(Load32(record+8))continue;
    if(offset==0x1183a4){fb=Load32(record+4);have_fb=TRUE;}
    else if(offset==0x625f04){vga=Load32(record+4);have_vga=TRUE;}
    else if(offset==0x1fa7c8){plm=Load32(record+4);have_plm=TRUE;}
    else if(offset==0x1fa82c){lo=Load32(record+4);have_lo=TRUE;}
    else if(offset==0x1fa830){hi=Load32(record+4);have_hi=TRUE;}
  }
  if(!have_fb || !have_vga || !have_plm || !have_lo || !have_hi ||
     fb==~0U || vga==~0U || plm==~0U || lo==~0U || hi==~0U) {
    GuLog(GU_DIAG_PREFIX " layout estimate: unavailable\n");return;
  }
  UINT64 usable=(UINT64)fb<<20;
  if(usable<(256ULL<<20) || !(plm&1U)) {
    GuLog(GU_DIAG_PREFIX " layout estimate: unavailable (mmu lock disabled)\n");return;
  }
  UINT64 vga_base=usable-(1ULL<<20);
  if(vga&(1U<<3)) {
    vga_base=(UINT64)(vga>>8)<<16;
    if(vga_base<usable-(1ULL<<20))vga_base=usable-0x20000ULL;
  }
  if(vga_base>=usable) {
    GuLog(GU_DIAG_PREFIX " layout estimate: unavailable (vga base above usable fb)\n");return;
  }
  UINT64 lock_lo=(UINT64)(lo>>4)<<12, lock_hi=(UINT64)(hi>>4)<<12;
  UINT64 lock_top=lock_hi>~(UINT64)0-0xffffULL?~(UINT64)0:(lock_hi+0xffffULL)&~0xffffULL;
  BOOLEAN valid=lock_hi>=lock_lo && (lock_top>>20)==(usable>>20);
  UINT64 reserved=vga_base;BOOLEAN constrain=FALSE;
  if(valid && lock_lo<reserved){reserved=lock_lo;constrain=TRUE;}
  UINT64 wpr_end=reserved&~(0x20000ULL-1ULL);
  UINT64 frts=wpr_end-(1ULL<<20);
  GuLog(GU_DIAG_PREFIX " layout estimate: fb_mb=%#x vga=%#x vga_base=%#llx mmu_plm=%#x "
    "mmu_lo=%#x mmu_hi=%#x mmu_valid=%u mmu_constrain=%u wpr_end=%#llx frts=%#llx\n",
    fb,vga,(unsigned long long)vga_base,plm,lo,hi,(unsigned)valid,(unsigned)constrain,
    (unsigned long long)wpr_end,(unsigned long long)frts);
}
#endif
static EFI_STATUS CaptureMmio(VOID) {
  UINTN entries=sizeof(MmioAllowlist)/sizeof(MmioAllowlist[0]),size=16+entries*16,failed=0;
  UINT8 *file=GuAlloc(size);if(!file)return EFI_OUT_OF_RESOURCES;
  memset(file,0,size);memcpy(file,"GUMMIO01",8);
  Store32(file+8,(UINT32)entries);Store32(file+12,(UINT32)size);
  for(UINTN i=0;i<entries;i++) {
    UINT32 value=0;EFI_STATUS status=GuRead32Optional(MmioAllowlist[i],&value);
    UINT8 *record=file+16+i*16;
    Store32(record,MmioAllowlist[i]);
    Store32(record+4,EFI_ERROR(status)?0:value);
    Store32(record+8,(UINT32)status);
    if(EFI_ERROR(status))failed++;
  }
  GuLog(GU_DIAG_PREFIX " MMIO allowlist: entries=%u failed=%u\n",(unsigned)entries,(unsigned)failed);
#ifndef GU_GB206_2D04
  LayoutEstimate(file,entries);
#endif
  EFI_STATUS wrote=GuIoWriteFile(L"MMIO.BIN",file,size);
  GuFree(file);
  GuLog(GU_DIAG_PREFIX " MMIO file: name=MMIO.BIN bytes=%u status=%#llx\n",(unsigned)size,(unsigned long long)wrote);
  return GuLogReady()?EFI_SUCCESS:EFI_DEVICE_ERROR;
}
static EFI_STATUS FullCapture(VOID) {
  CaptureConfig();
  CapturePci();
  CaptureEdid();
  CaptureMmio();
  return GuLogReady()?EFI_SUCCESS:EFI_DEVICE_ERROR;
}
#endif
static EFI_STATUS PromCheck(VOID) {
  Gu.prom_verified=FALSE;
  Gu.profile_verified=FALSE;
#if defined(GU_GB206_2D04) && !defined(GU_GB206_PROM_CAPTURE)
  GuLogText("GB206 PROM capture skipped: the BAR0+0x300000 window is unverified on Blackwell. Rebuild with -BlackwellPromCapture to opt in.\n");
  return GuLogReady()?EFI_SUCCESS:EFI_DEVICE_ERROR;
#else
  VOID *prom=GuAlloc(1048576);if(!prom)return EFI_OUT_OF_RESOURCES;
  GuCopyFromIo(prom,(VOID *)(UINTN)(Gu.bar_base+0x300000),1048576);
#ifdef GU_DIAG_TARGET
#if defined(GU_EXPERIMENTAL_GA107)
  /* The write profile never saves a machine-specific VBIOS; it only proves the
     live window matches the reviewed dump pinned at build time. */
  BOOLEAN good=!Gu.fault && GuHashMatches(prom,1048576,GU_PROM_SHA256);
  GuFree(prom);Gu.prom_verified=good;GuLog("live PROM hash matched=%u\n",(unsigned)good);
  return good?EFI_SUCCESS:EFI_CRC_ERROR;
#else
  UINT8 digest[32];
  if(Gu.fault){GuFree(prom);GuLogText(GU_DIAG_PREFIX " PROM read failed; cold capture cannot be trusted.\n");return EFI_DEVICE_ERROR;}
  GuSha256(prom,1048576,digest);
  GuLog(GU_DIAG_PREFIX " PROM sha256=%s\n",HexSha256(digest));
  for(UINTN i=0;i<64;i+=16) {
    UINT32 w[4];memcpy(w,(UINT8 *)prom+i,16);
    GuLog(GU_DIAG_PREFIX " PROM[%02x]=%08x %08x %08x %08x\n",(unsigned)i,w[0],w[1],w[2],w[3]);
  }
  LogPromImages(prom,1048576);
  EFI_STATUS wrote=GuIoWriteFile(L"PROM.BIN",prom,1048576);
  GuFree(prom);
  GuLog(GU_DIAG_PREFIX " PROM image file: name=PROM.BIN bytes=%u status=%#llx\n",(unsigned)1048576,(unsigned long long)wrote);
  GuLogText(GU_DIAG_PREFIX " PROM pinned=0: no reviewed hash for this target; capture only, write paths remain blocked.\n");
  if(EFI_ERROR(wrote))return wrote;
  return GuLogReady()?EFI_SUCCESS:EFI_DEVICE_ERROR;
#endif
#else
  BOOLEAN good=!Gu.fault && GuHashMatches(prom,1048576,GU_PROM_SHA256);
  GuFree(prom);Gu.prom_verified=good;GuLog("live PROM hash matched=%u\n",(unsigned)good);return good?EFI_SUCCESS:EFI_CRC_ERROR;
#endif
#endif
}
static EFI_STATUS Arm(VOID) {
#if !defined(GU_EXPERIMENTAL)
  return EFI_UNSUPPORTED;
#else
  if(!Gu.profile_verified || Gu.fault || !Gu.display_ok)return EFI_ACCESS_DENIED;
  if(!Table->ConIn || !Table->ConIn->Reset || !Table->ConIn->ReadKeyStroke)return EFI_UNSUPPORTED;
  EFI_STATUS status=Table->ConIn->Reset(Table->ConIn,FALSE);if(EFI_ERROR(status))return status;
  GuLog("EXPERIMENTAL MANUAL UNLOCK: profile=%s exact %s / target display / verified PROM and assets.\n",
    GU_STOCK_PROFILE_NAME,GU_TARGET_NAME);
  if(PendingOwner.agent)GuLogText("U will release the RTX firmware driver, restore verified access settings if needed, then recheck and attempt once.\n");
  GuLogText("Press U to attempt once; Esc or 30-second timeout cancels.\n");
  if(!GuLogReady())return EFI_DEVICE_ERROR;
  for(UINTN i=0;i<300;i++) {
    EFI_INPUT_KEY key;status=Table->ConIn->ReadKeyStroke(Table->ConIn,&key);
    if(!EFI_ERROR(status)) {
      if(key.ScanCode==0x17 || key.UnicodeChar==27)return EFI_ABORTED;
      if(key.UnicodeChar=='u' || key.UnicodeChar=='U')return Gu.profile_verified && !Gu.fault?EFI_SUCCESS:EFI_ACCESS_DENIED;
    } else if(status!=EFI_NOT_READY)return status;
    GuStall(100000);
  }
  return EFI_TIMEOUT;
#endif
}
/* Best-effort console recovery for the narrow pre-transaction window: the
   firmware display driver was released, the panel route vanished, and no GPU
   write, DMA, mapping or FLR has happened. Re-bind the firmware drivers so the
   STOP message is visible; the caller still aborts the attempt. */
static EFI_STATUS RestoreConsole(VOID) {
  if(!Gu.bs || !Gu.bs->ConnectController || !Gu.handle)return EFI_UNSUPPORTED;
  if(Gu.started || Gu.dma_count || Gu.allocations || Gu.fault || Gu.retained)return EFI_ACCESS_DENIED;
  /* ConnectController cannot re-bind a driver while our EXCLUSIVE PciIo open
     is still held, so drop it first. */
  if(Gu.owned) {
    EFI_STATUS closed=Gu.bs->CloseProtocol(Gu.handle,&PciGuid,Gu.image,NULL);
    GuLog("console restore: ownership close=%#llx\n",(unsigned long long)closed);
    if(EFI_ERROR(closed))return closed;
    Gu.owned=FALSE;
  }
  EFI_STATUS status=Gu.bs->ConnectController(Gu.handle,NULL,NULL,TRUE);
  Gu.display_ok=DisplayCheck();
  GuLog("console restore: status=%#llx display=%u\n",(unsigned long long)status,(unsigned)Gu.display_ok);
  return GuLogReady()?status:EFI_DEVICE_ERROR;
}
static VOID Halt(VOID) {
  Gu.retained=TRUE;
  GuLogText("STOP: cleanup cannot be proven. Resources remain reserved.\nPOWER OFF using the physical power button; do not continue to Windows.\n");
  /* No ResetSystem, ExitBootServices, retry, protocol close or memory release. */
  for(;;)Gu.bs->Stall(1000000);
}
static VOID LogContainment(VOID) {
  /* Called only after any TPL_NOTIFY containment section has ended. */
  GuLog("BME containment: attribute_status=%#llx hardware_status=%#llx command=%#x cached=%#llx pending=%u\n",
    (unsigned long long)Gu.master_attribute_status,(unsigned long long)Gu.master_hardware_status,
    Gu.master_last_command,(unsigned long long)Gu.master_last_attributes,Gu.master_attributes_pending);
}
static VOID ReleaseHalt(EFI_STATUS Status,BOOLEAN Attempted) {
  /* A failed claim may follow interface removal/replacement during logging.
     Resolve, validate and clear BME without a callback window or stale access. */
  EFI_TPL old=Gu.bs->RaiseTPL(TPL_NOTIFY);
  EFI_STATUS refreshed=GuRefreshTargetPci();
  EFI_STATUS contained=EFI_ERROR(refreshed)?refreshed:GuClearMaster();
  Gu.bs->RestoreTPL(old);
  LogContainment();
  GuLog("FINAL status=%#llx stage=%s attempted=%u driver_release=1 clean=0 containment=%#llx pci_available=%u\n",
    (unsigned long long)Status,Stage,Attempted,(unsigned long long)contained,(unsigned)(Gu.pci!=NULL));
  Halt();
}
EFI_STATUS EFIAPI efi_main(EFI_HANDLE Image,EFI_SYSTEM_TABLE *St) {
  if(!St || !St->BootServices || !St->RuntimeServices)return EFI_INVALID_PARAMETER;
  Table=St;GuInit(St->BootServices,NULL);Gu.image=Image;Gu.display_check=DisplayCheck;
  memset(&PendingOwner,0,sizeof(PendingOwner));
  Stage="usb-log";EFI_STATUS status=GuIoOpen(Image,St);BOOLEAN attempted=FALSE,release_attempted=FALSE;
  if(EFI_ERROR(status))goto finish;
#if defined(GU_EXPERIMENTAL)
  GuLog("BUILD MODE: EXPERIMENTAL MANUAL UNLOCK; compile-time profile=%s target=%s. The shared I/O preflight banner above is superseded: exact-card checks and manual U can authorize one stock transaction.\n",GU_STOCK_PROFILE_NAME,GU_TARGET_NAME);
#endif
#ifdef GU_DIAG_CAPTURE
  GuLog("BUILD MODE: " GU_DIAG_PREFIX " DIAGNOSTIC PREFLIGHT (read-only); target %s subsystem=%#x; no writes, reset, DMA or driver release.\n",GU_TARGET_NAME,GU_BOARD_SUBSYSTEM);
#endif
  UINT8 secure=0xff;UINTN bytes=1;
  Stage="secure-boot";
  status=St->RuntimeServices->GetVariable(L"SecureBoot",&GlobalGuid,NULL,&bytes,&secure);
#ifdef GU_DIAG_CAPTURE
  /* This capture never writes, so the firmware security state is recorded for
     the future Windows handoff design instead of gating the diagnostic run. */
  GuLog(GU_DIAG_PREFIX " SecureBoot query: status=%#llx value=%u bytes=%zu (recorded, not enforced)\n",
    (unsigned long long)status,(unsigned)secure,(size_t)bytes);
  status=GuLogReady()?EFI_SUCCESS:EFI_DEVICE_ERROR;
#else
  if(EFI_ERROR(status) || bytes!=1 || secure){status=EFI_SECURITY_VIOLATION;goto finish;}
#endif
  status=Step(status);if(EFI_ERROR(status))goto finish;
#ifdef GU_DIAG_CAPTURE
  /* Firmware-provided ACPI/SMBIOS are captured before the target is touched;
     they are read-only RAM walks and never gate the run. */
  Stage="firmware-tables";status=Step(FirmwareTables());if(EFI_ERROR(status))goto finish;
#endif
  Stage="watchdog";status=Step(Gu.bs->SetWatchdogTimer(0,0,0,NULL));if(EFI_ERROR(status))goto finish;
  Stage="target";status=Step(FindTarget());if(EFI_ERROR(status))goto finish;
  Stage="display";Gu.display_ok=DisplayCheck();status=Step(Gu.display_ok?EFI_SUCCESS:EFI_UNSUPPORTED);if(EFI_ERROR(status))goto finish;
  /* Read-only validation precedes ownership, asset loading and manual input. */
  Stage="bar0";status=Step(BarCheck());if(EFI_ERROR(status))goto finish;
#ifdef GU_DIAG_CAPTURE
  /* BAR0 is now known, so config space, the PCI inventory, EDID and the fixed
     MMIO allowlist can be captured without touching the PROM window. */
  Stage="full-capture";status=Step(FullCapture());if(EFI_ERROR(status))goto finish;
#endif
  Stage="prom";status=Step(PromCheck());if(EFI_ERROR(status))goto finish;
  Stage="diagnostic-cold-state";status=Step(ColdCheck());
#if !defined(GU_EXPERIMENTAL)
  goto finish;
#else
  if(EFI_ERROR(status))goto finish;
#endif
  Stage="ownership";status=GuClaimController();
  if(status==EFI_ACCESS_DENIED) {
    status=GuFindReleaseOwner(St,&PendingOwner,TRUE);
    if(!EFI_ERROR(status))GuLogText("Exclusive ownership deferred until manual U and explicit driver release.\n");
  }
  status=Step(status);if(EFI_ERROR(status))goto finish;
  Stage="config-recheck";status=Step(ConfigCheck(FALSE));if(EFI_ERROR(status))goto finish;
  Stage="bar0";status=Step(BarCheck());if(EFI_ERROR(status))goto finish;
  Stage="prom";status=Step(PromCheck());if(EFI_ERROR(status))goto finish;
  Stage="cold-state";status=Step(ColdCheck());if(EFI_ERROR(status))goto finish;
  Stage="assets";status=Step(GuLoadAssets());if(EFI_ERROR(status))goto finish;
  Stage="arming";status=Step(Arm());if(EFI_ERROR(status))goto finish;
  Stage="armed-config";status=Step(ConfigCheck(FALSE));if(EFI_ERROR(status))goto finish;
  /* A lost display route means the cold-state evidence no longer describes the
     system we validated; ColdCheck clears the claim on any mismatch, so do the
     same here instead of leaving a stale profile_verified behind. */
  Stage="armed-display";Gu.display_ok=DisplayCheck();if(!Gu.display_ok)Gu.profile_verified=FALSE;
  status=Step(Gu.display_ok?EFI_SUCCESS:EFI_UNSUPPORTED);if(EFI_ERROR(status))goto finish;
  Stage="armed-cold-state";status=Step(ColdCheck());if(EFI_ERROR(status))goto finish;
  if(PendingOwner.agent) {
    GU_RELEASE_OWNER current;
    Stage="owner-recheck";
    GuLogText("Manual U confirmed: release RTX firmware driver once, then revalidate.\n");
    if(!GuLogReady()){status=EFI_DEVICE_ERROR;goto finish;}
    /* Durable intent precedes the last owner snapshot. No file IO between a
       successful final comparison and DisconnectController. */
    status=GuFindReleaseOwner(St,&current,FALSE);
    if(!EFI_ERROR(status) && !GuSameReleaseOwner(&PendingOwner,&current))status=EFI_ABORTED;
    if(EFI_ERROR(status)){status=Step(status);goto finish;}
    EFI_PCI_IO_PROTOCOL *prior=Gu.pci;
    Stage="driver-release";release_attempted=TRUE;Gu.armed=TRUE;Gu.pci=NULL;
    EFI_STATUS released=Gu.bs->DisconnectController(Gu.handle,current.agent,NULL);
    EFI_TPL refresh_tpl=Gu.bs->RaiseTPL(TPL_NOTIFY);
    EFI_STATUS refreshed=GuRefreshTargetPci();
    Gu.bs->RestoreTPL(refresh_tpl);
    GuLog("driver release: status=%#llx refresh=%#llx same_pci=%u\n",
      (unsigned long long)released,(unsigned long long)refreshed,(unsigned)(Gu.pci==prior));
    status=Step(EFI_ERROR(released)?released:EFI_ERROR(refreshed)?refreshed:Gu.pci!=prior?EFI_COMPROMISED_DATA:EFI_SUCCESS);
    if(EFI_ERROR(status))goto finish;
    Stage="ownership-after-release";status=Step(GuClaimController());if(EFI_ERROR(status))goto finish;
    Stage="display-after-release";Gu.display_ok=DisplayCheck();
    BOOLEAN lost=!Gu.display_ok;if(lost)Gu.profile_verified=FALSE;
    /* The attempt is over either way; recovering the console only makes the
       STOP message readable. Never re-evaluate the gate and continue. */
    if(lost && !attempted)RestoreConsole();
    status=Step(lost?EFI_UNSUPPORTED:EFI_SUCCESS);if(EFI_ERROR(status))goto finish;
    Stage="decode-after-release";status=Step(RestoreDecode());if(EFI_ERROR(status))goto finish;
    Stage="config-after-release";status=Step(ConfigCheck(FALSE));if(EFI_ERROR(status))goto finish;
    Stage="bar0-after-release";status=Step(BarCheck());if(EFI_ERROR(status))goto finish;
    Stage="prom-after-release";status=Step(PromCheck());if(EFI_ERROR(status))goto finish;
    Stage="cold-after-release";status=Step(ColdCheck());if(EFI_ERROR(status))goto finish;
  }
  Stage="final-prom";status=Step(PromCheck());if(EFI_ERROR(status))goto finish;
  Stage="final-cold";status=Step(ColdCheck());if(EFI_ERROR(status))goto finish;
  if(!Gu.profile_verified || Gu.fault){status=EFI_ACCESS_DENIED;goto finish;}
  GuLogText("ARMED: one transaction is starting. Do not reset or remove the USB.\n");
  if(!GuLogReady()){status=EFI_DEVICE_ERROR;goto finish;}
  Stage="transaction";Gu.armed=TRUE;attempted=TRUE;
  UINT64 mask=0xffffffffULL;
  struct pci_dev device={.dev={.dma_mask=&mask,.coherent_dma_mask=0xffffffffULL},.pm_cap=Gu.pm_cap,.refs=1};
  struct gpu_unlock_610_shared shared={0};
  int result=gpu_unlock_610_load_shared(&device,&shared);
  if(!result)result=gpu_unlock_610_unlock(&device,&shared);
  /* Also covers failures before GuStarted, including BME-enable readback. */
  EFI_STATUS contained=GuClearMaster();
  LogContainment();
  GuLog("transaction result=%d containment=%#llx started=%u quiesced=%u fault=%u retained=%u maps=%u FLR=%u\n",
    result,(unsigned long long)contained,Gu.started,Gu.quiesced,Gu.fault,Gu.retained,Gu.dma_count,Gu.flrs);
  if(EFI_ERROR(contained) || !GuSafeToReturn() || Gu.allocations || (Gu.started && result))Halt();
  gpu_unlock_610_release_shared(&shared);Gu.armed=FALSE;
  status=result?EFI_DEVICE_ERROR:EFI_SUCCESS;
 finish:
  if(release_attempted && (EFI_ERROR(status) || Gu.fault))ReleaseHalt(status,attempted);
  if(attempted && !GuSafeToReturn())Halt();
  Gu.armed=FALSE;
  if(GuLogReady())GuLog("FINAL status=%#llx stage=%s attempted=%u driver_release=%u clean=%u\n",(unsigned long long)status,Stage,attempted,release_attempted,GuSafeToReturn());
  else GuConsole("Preflight or logging failed; no new attempt will start.\n");
  if(!GuLogReady()){status=EFI_DEVICE_ERROR;if(release_attempted)ReleaseHalt(status,attempted);if(Gu.started)Halt();}
  if(attempted && !GuSafeToReturn())Halt();
  EFI_STATUS closed=GuIoClose();
  if(EFI_ERROR(closed)){if(release_attempted)ReleaseHalt(closed,attempted);if(Gu.started)Halt();status=closed;}
  if(Gu.owned) {
    closed=Gu.bs->CloseProtocol(Gu.handle,&PciGuid,Image,NULL);
    if(EFI_ERROR(closed)){if(release_attempted)ReleaseHalt(closed,attempted);if(Gu.started)Halt();status=closed;}else Gu.owned=FALSE;
  }
  GuReleaseAssets();
  if(!EFI_ERROR(status))GuConsole("UEFI transaction completed and cleaned up. Returning to firmware; Windows validation is pending.\n");
#ifdef GU_DIAG_CAPTURE
  else GuConsole(GU_DIAG_PREFIX " read-only diagnostic finished; no writes were attempted. Returning to firmware.\n");
#else
  else GuConsole("Attempt cancelled or rejected. Returning without another attempt.\n");
#endif
  return status;
}
