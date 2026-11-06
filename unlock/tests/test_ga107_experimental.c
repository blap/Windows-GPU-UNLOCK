/* Actual captured GA107 PROM + production app/core; all EFI I/O simulated.
   Exercises the opt-in write-capable profile only; hardware remains untested. */
#define GU_EXACT_FIXTURE
#include "test_ga107_preflight.c"
#undef main
#include "../sha256.h"
VOID GuLog(const char *,...);
VOID GuLogText(const char *);
/* Include production source so the experimental display gate and manual UI are
   executed unchanged instead of being re-implemented by the fixture. */
#include "../app.c"
#if !defined(GU_EXPERIMENTAL_GA107) || !defined(GU_ENTRY_LATCHED)
#error This test requires the opt-in GA107 entry-latched experimental profile
#endif

static void exact_load(const char *prom_path) {
  size_t n;UINT8 *data=read_file(prom_path,&n);CHECK(n==sizeof(prom));
  CHECK(GuHashMatches(data,n,GU_PROM_SHA256));memcpy(prom,data,n);free(data);
}
static EFI_PCI_IO_PROTOCOL parent;
static UINT32 parent_id=GU_BOARD_ID,parent_subsystem=GU_BOARD_SUBSYSTEM,parent_bus=1;
static BOOLEAN target_has_path=TRUE,console_has_path=FALSE,two_gops=TRUE;
static EFI_STATUS EFIAPI parent_location(EFI_PCI_IO_PROTOCOL *p,UINTN *s,UINTN *b,UINTN *d,UINTN *f) {
  CHECK(p==&parent);*s=0;*b=parent_bus;*d=*f=0;return EFI_SUCCESS;
}
static EFI_STATUS EFIAPI parent_read(EFI_PCI_IO_PROTOCOL *p,EFI_PCI_IO_PROTOCOL_WIDTH w,UINT32 o,UINTN n,VOID *v) {
  CHECK(p==&parent && w==EfiPciIoWidthUint32 && n==1 && (o==0 || o==0x2c));
  *(UINT32 *)v=o==0?parent_id:parent_subsystem;return EFI_SUCCESS;
}
static EFI_STATUS EFIAPI ga107_exp_resolve(EFI_GUID *g,EFI_DEVICE_PATH_PROTOCOL **path,EFI_HANDLE *h) {
  CHECK(guid(g,&pg));if(!target_has_path)return EFI_NOT_FOUND;
  *path=(EFI_DEVICE_PATH_PROTOCOL *)((UINT8 *)*path+18);*h=H(12);return EFI_SUCCESS;
}
static EFI_STATUS EFIAPI ga107_exp_handle(EFI_HANDLE h,EFI_GUID *g,VOID **p) {
  if(h==H(12) && guid(g,&pg)){*p=&parent;return EFI_SUCCESS;}
  if(h==H(6) && guid(g,&dg)) {
    if(!console_has_path)return EFI_UNSUPPORTED;
    *p=(VOID *)intel_path;return EFI_SUCCESS;
  }
  return handle(h,g,p);
}
static EFI_STATUS EFIAPI ga107_exp_locate(EFI_LOCATE_SEARCH_TYPE t,EFI_GUID *g,VOID *key,UINTN *n,EFI_HANDLE **h) {
  if(!guid(g,&gg))return locate(t,g,key,n,h);
  *n=two_gops?2:1;CHECK(!EFI_ERROR(allocate_pool(EfiLoaderData,*n*sizeof(**h),(VOID **)h)));
  (*h)[0]=H(5);if(two_gops)(*h)[1]=H(6);
  return EFI_SUCCESS;
}
static void ga107_exp_setup(enum app_case mode) {
  parent_id=GU_BOARD_ID;parent_subsystem=GU_BOARD_SUBSYSTEM;parent_bus=1;
  target_has_path=TRUE;console_has_path=FALSE;two_gops=TRUE;
  test_entry_ss0=0x74747021U;test_entry_ss1=6U;
  ga107_setup_mode(0xa1,0x00050011,mode);
  /* app_setup leaves an unsized console GOP info from APP_ZERO_INFO onward,
     which the shared handoff modes inherit. RUN06 exposes a sized shadow of the
     same scanout, so the GA107 gate and handoff flows must keep that topology. */
  infos[1]=infos[0];modes[1].SizeOfInfo=sizeof(infos[1]);modes[1].Info=&infos[1];
  modes[1].FrameBufferBase=modes[0].FrameBufferBase;
  modes[1].FrameBufferSize=modes[0].FrameBufferSize;
  memset(&parent,0,sizeof(parent));parent.GetLocation=parent_location;parent.Pci.Read=parent_read;
  bs.HandleProtocol=ga107_exp_handle;bs.LocateDevicePath=ga107_exp_resolve;
  bs.LocateHandleBuffer=ga107_exp_locate;
}
static void no_effects(void) {
  CHECK(!Gu.started && !Gu.armed && !Gu.allocations && !Gu.owned);
  CHECK(!fake.mmio_writes && !fake.pci_writes && !fake.maps && !fake.flrs && !fake.master_enables);
  CHECK(!disconnect_calls && !attribute_enables && !halted && !exclusive && !fake.pool_live);
}
static EFI_STATUS EFIAPI changed_display_disconnect(EFI_HANDLE h,EFI_HANDLE a,EFI_HANDLE c) {
  EFI_STATUS result=disconnect(h,a,c);parent_id^=1;return result;
}
/* Re-binding the released firmware driver reinstalls the GOP whose PCI parent
   is the target again; the restore path must then see the panel route return. */
static EFI_STATUS EFIAPI ga107_exp_connect(EFI_HANDLE h,EFI_HANDLE *image,
    EFI_DEVICE_PATH_PROTOCOL *remaining,BOOLEAN recursive) {
  CHECK(parent_id!=GU_BOARD_ID); /* the route really was lost before re-binding */
  EFI_STATUS status=connect_controller(h,image,remaining,recursive);
  parent_id=GU_BOARD_ID;parent_subsystem=GU_BOARD_SUBSYSTEM;return status;
}
static EFI_STATUS EFIAPI changed_cold_disconnect(EFI_HANDLE h,EFI_HANDLE a,EFI_HANDLE c) {
  EFI_STATUS result=disconnect(h,a,c);registers[SS0/4]^=1;return result;
}
static UINT32 transition_ss0;
static EFI_STATUS EFIAPI transition_key(EFI_SIMPLE_TEXT_INPUT_PROTOCOL *p,EFI_INPUT_KEY *key) {
  EFI_STATUS result=read_key(p,key);
  if(!EFI_ERROR(result))registers[SS0/4]=transition_ss0;
  return result;
}
static EFI_STATUS EFIAPI transition_disconnect(EFI_HANDLE h,EFI_HANDLE a,EFI_HANDLE c) {
  EFI_STATUS result=disconnect(h,a,c);registers[SS0/4]=transition_ss0;return result;
}
int main(int argc,char **argv) {
  CHECK(argc==3 || argc==4);exact_load(argv[1]);
  struct gpu_unlock_fwsec fw;CHECK(!gpu_unlock_vbios_fwsec(prom,sizeof(prom),&fw));
  CHECK(fw.image_off==0x41af4 && fw.image_size==0xed00 && fw.imem_size==0xe300 &&
    fw.dmem_size==0x980 && fw.pkc_off==0x724 && fw.interface_off==0x1c &&
    fw.engine_mask==0x400 && fw.ucode_id==9 && fw.sig_count==4 &&
    fw.sig_versions==0xf && fw.sig_bytes==1536);
  UINT8 image[0xed00];memcpy(image,prom+fw.image_off,sizeof(image));
  UINT32 sig_at=0;CHECK(!gpu_unlock_fwsec_sig_offset(fw.sig_versions,2,384,&sig_at) && sig_at==0x300);
  CHECK(gpu_unlock_fwsec_sig_offset(fw.sig_versions,4,384,&sig_at));
  CHECK(!gpu_unlock_fwsec_patch_frts(image,&fw,0x17fe00000ULL));
  image[fw.data_off+fw.interface_off]=0xff;
  CHECK(gpu_unlock_fwsec_patch_frts(image,&fw,0x17fe00000ULL));
  puts("PASS actual RTX3050 PROM FWSEC parser, 6GB FRTS patch, signature selection and layout rejection");

  const UINT32 offsets[]={0,0x1183a4,0x118128,0x118234,0x110100,0x1fa828,PLM};
  for(unsigned i=0;i<sizeof(offsets)/sizeof(offsets[0]);i++) {
    ga107_exp_setup(APP_SUCCESS);registers[offsets[i]/4]^=1;
    CHECK(EFI_ERROR(efi_main(H(1),&st)));no_effects();
    CHECK(!Gu.profile_verified && !key_calls && !exclusive_calls);dispose_host_fixture();
  }
  /* SS0/SS1 are entry values: a mutation present before the first fully valid
     read is indistinguishable from the entry itself. The latch must refuse any
     change afterwards, with no MMIO writes of its own. */
  for(unsigned i=0;i<2;i++) {
    ga107_exp_setup(APP_SUCCESS);Table=&st;Gu.prom_verified=TRUE;Gu.armed=FALSE;
    CHECK(!EFI_ERROR(GuIoOpen(H(1),&st)));
    CHECK(!EFI_ERROR(ColdCheck()));
    registers[(i?SS1:SS0)/4]^=1;
    CHECK(EFI_ERROR(ColdCheck()) && !Gu.profile_verified);
    CHECK(!fake.mmio_writes && !fake.pci_writes);
    CHECK(!EFI_ERROR(GuIoClose()));dispose_host_fixture();
  }
  const UINT32 rejected_ss0[]={0,0xffffffffU,0x88888888U,0xbadf0001U};
  for(unsigned i=0;i<sizeof(rejected_ss0)/sizeof(rejected_ss0[0]);i++) {
    ga107_exp_setup(APP_SUCCESS);registers[SS0/4]=rejected_ss0[i];
    CHECK(EFI_ERROR(efi_main(H(1),&st)));no_effects();
    CHECK(!Gu.profile_verified && !key_calls && !exclusive_calls);dispose_host_fixture();
  }
  ga107_exp_setup(APP_SUCCESS);registers[SS1/4]=0x10U;
  CHECK(EFI_ERROR(efi_main(H(1),&st)));no_effects();CHECK(!Gu.profile_verified);dispose_host_fixture();
  ga107_exp_setup(APP_SUCCESS);registers[0x300000/4]^=1;
  CHECK(efi_main(H(1),&st)==EFI_CRC_ERROR);no_effects();CHECK(!Gu.profile_verified);dispose_host_fixture();
  puts("PASS eight cold mutations, four invalid SS0 values, oversized SS1 and a wrong PROM hash rejected before side effects");

  /* Display gate: exactly one target GOP whose PCI parent is 10de:25ec, plus
     at most one pathless console shadow. The panel is on the target GPU. */
  const struct {BOOLEAN path,console_path,two;UINT32 id,bus;} displays[]={
    {TRUE,FALSE,TRUE,GU_BOARD_ID,1},{TRUE,FALSE,FALSE,GU_BOARD_ID,1},
    {FALSE,FALSE,TRUE,GU_BOARD_ID,1},{TRUE,FALSE,TRUE,0x123410deU,1},
    {TRUE,FALSE,TRUE,GU_BOARD_ID,2},{TRUE,TRUE,TRUE,GU_BOARD_ID,1}};
  for(unsigned i=0;i<sizeof(displays)/sizeof(displays[0]);i++) {
    ga107_exp_setup(APP_SUCCESS);target_has_path=displays[i].path;console_has_path=displays[i].console_path;
    two_gops=displays[i].two;parent_id=displays[i].id;parent_bus=displays[i].bus;
    if(displays[i].two) {
      infos[1]=infos[0];modes[1].FrameBufferBase=modes[0].FrameBufferBase;
      modes[1].FrameBufferSize=modes[0].FrameBufferSize;
    }
    EFI_STATUS result=efi_main(H(1),&st);
    BOOLEAN expect_ok=i<2;
    CHECK(expect_ok?result==EFI_NOT_FOUND:result==EFI_UNSUPPORTED);
    CHECK(!key_calls);
    if(expect_ok) {
      CHECK(Gu.prom_verified && Gu.profile_verified && exclusive_calls==1 &&
        strstr(report_text,"stage=assets"));
    } else {
      no_effects();
      CHECK(!Gu.prom_verified && !Gu.profile_verified && strstr(report_text,"stage=display"));
    }
    dispose_host_fixture();
  }
  puts("PASS experimental GA107 display accepts one target GOP and rejects wrong parents/routes");
  for(unsigned i=0;i<3;i++) {
    ga107_exp_setup(i==0?APP_SUCCESS:i==1?APP_ESCAPE:APP_TIMEOUT);
    Table=&st;GuIoOpen(H(1),&st);Gu.prom_verified=TRUE;Gu.armed=FALSE;
    CHECK(!EFI_ERROR(ColdCheck()));
    EFI_STATUS armed=Arm();
    CHECK(armed==(i==0?EFI_SUCCESS:i==1?EFI_ABORTED:EFI_TIMEOUT));
    CHECK(key_reset && prompt && key_calls==(i==2?300U:1U));
    CHECK(!Gu.armed && !fake.mmio_writes && !fake.maps && !disconnect_calls);
    CHECK(!EFI_ERROR(GuIoClose()));dispose_host_fixture();
  }
  puts("PASS production manual U, Esc and 30-second timeout UI");
  ga107_exp_setup(APP_SUCCESS);Table=&st;Gu.profile_verified=FALSE;Gu.armed=FALSE;
  CHECK(Arm()==EFI_ACCESS_DENIED && !key_calls && !key_reset);dispose_host_fixture();
  if(argc!=4) {
    puts("PARTIAL: stock app transaction and manual-input mocks require -Assets fixtures");return 0;
  }
  load_fixture_assets(argv[1],argv[3]);
  memcpy(originals,GuAssets,sizeof(originals));
  const UINT32 transitions[]={0x03000062U,0,0xffffffffU,0x88888888U};
  for(unsigned handoff=0;handoff<2;handoff++)for(unsigned i=0;i<sizeof(transitions)/sizeof(transitions[0]);i++) {
    ga107_exp_setup(handoff?APP_HANDOFF:APP_SUCCESS);transition_ss0=transitions[i];
    if(handoff)bs.DisconnectController=transition_disconnect;else conin.ReadKeyStroke=transition_key;
    EFI_STATUS result=EFI_ABORTED;if(!setjmp(escape_halt))result=efi_main(H(1),&st);
    CHECK(EFI_ERROR(result) && !Gu.profile_verified && key_calls==1);
    CHECK(!Gu.started && !fake.mmio_writes && !fake.pci_writes && !fake.maps && !fake.flrs && !fake.master_enables && !fake.master_disables && !attribute_enables);
    CHECK(strstr(report_text,GU_STOCK_PROFILE_NAME) && strstr(report_text,"cold expected:") && strstr(report_text,"cold observed:"));
    if(handoff)CHECK(halted && Gu.retained && disconnect_calls==1 && strstr(report_text,"stage=cold-after-release") && !Gu.allocations);
    else {no_effects();CHECK(strstr(report_text,"stage=armed-cold-state"));}
    dispose_host_fixture();
  }
  puts("PASS SS0 transitions at U and handoff rejected with no GPU writes/DMA/FLR");
  const enum app_case modes_to_test[]={APP_SUCCESS,APP_ESCAPE,APP_TIMEOUT,APP_HANDOFF,APP_HANDOFF_ESCAPE,
    APP_HANDOFF_TIMEOUT,APP_HANDOFF_PROM,APP_HANDOFF_CONFIG,APP_DIRTY,APP_UNMAP,APP_HANDOFF,APP_HANDOFF};
  for(unsigned i=0;i<sizeof(modes_to_test)/sizeof(modes_to_test[0]);i++) {
    enum app_case mode=modes_to_test[i];ga107_exp_setup(mode);
    BOOLEAN changed_cold=i==10;if(changed_cold)bs.DisconnectController=changed_cold_disconnect;
    BOOLEAN changed_display=i==11;
    if(changed_display){bs.DisconnectController=changed_display_disconnect;bs.ConnectController=ga107_exp_connect;}
    EFI_STATUS result=EFI_ABORTED;if(!setjmp(escape_halt))result=efi_main(H(1),&st);
    if(!changed_cold && !changed_display && (mode==APP_SUCCESS || mode==APP_HANDOFF || mode==APP_HANDOFF_CONFIG)) {
      CHECK(result==EFI_SUCCESS && !halted && Gu.started && Gu.quiesced && !Gu.allocations);
      CHECK(fake.gsp_starts==1 && fake.sec2_starts==1 && fake.flrs==1);
      CHECK(registers[SS0/4]==0x88888888 && !(config[4]&4));
#ifdef GU_ENTRY_LATCHED_SS1_PRESERVE
      CHECK(registers[SS1/4]==test_entry_ss1);
#else
      CHECK(registers[SS1/4]==8);
#endif
      CHECK(key_calls==1 && key_reset && prompt && !Gu.armed);
      if(mode!=APP_SUCCESS)CHECK(disconnect_calls==1 && strstr(report_text,"stage=prom-after-release status=0"));
    } else if(mode==APP_ESCAPE || mode==APP_TIMEOUT || mode==APP_HANDOFF_ESCAPE || mode==APP_HANDOFF_TIMEOUT) {
      CHECK(result==(mode==APP_ESCAPE || mode==APP_HANDOFF_ESCAPE?EFI_ABORTED:EFI_TIMEOUT));
      no_effects();CHECK(prompt && key_reset && key_calls==(UINTN)(mode==APP_TIMEOUT || mode==APP_HANDOFF_TIMEOUT?300:1));
    } else {
      CHECK(halted && Gu.retained && !(config[4]&4));
      if(changed_display) {
        /* The lost route is restored for visibility, but the run still aborts
           and halts: nothing is allowed to continue into the transaction. */
        CHECK(connect_calls==1 && close_protocol_calls==1 && !Gu.owned && !Gu.started);
        CHECK(strstr(report_text,"console restore: status=0 display=1"));
        CHECK(!fake.maps && !Gu.profile_verified);
      } else if(mode==APP_HANDOFF_PROM || changed_cold)CHECK(!Gu.started && !fake.maps && !Gu.profile_verified);
      else CHECK(Gu.started && Gu.allocations);
    }
    if(!changed_display)CHECK(connect_calls==0);
    printf("Exact GA107 app %s: PASS (simulated)\n",app_names[mode]);dispose_host_fixture();
  }
  for(int i=0;i<5;i++)free((VOID *)originals[i].firmware.data);
  puts("PASS exact-card manual input and stock app transactions; hardware untested");return 0;
}
