// Factory-compatible staging for CANly SLDA UI experiments.
// No default ILM creation, ScreenBroker registration or activation.
// Do not use an unverified ILM pixel format on a running OEM HMI.
#pragma once
#include <wayland-client.h>
#include <gio/gio.h>
#include <dlfcn.h>
#include <cstdint>
#include <cstdio>
#include <cstring>
struct SldaActivation {
 void* common=nullptr; void* client=nullptr; GDBusConnection* bus=nullptr;
 uint32_t ilm_id=0xffffffffu,client_id=0xffffffffu,format=0;
 uint32_t connection_id=0xffffffffu;
 uint32_t request_id=1;
 bool created=false,registered=false,activated=false;
 using init_fn=int (*)();
 using create_fn=int (*)(uint32_t,uint32_t,uint32_t,uint32_t,uint32_t*);
 using remove_fn=int (*)(uint32_t);
 GVariant* request_arg() {
  // Factory main-surface request context is {requestId, clientId, 0}.
  // Request IDs are scoped to our independent unique D-Bus client connection.
  return g_variant_new("(uuu)",request_id++,client_id,0u);
 }
 bool init(uint32_t id,uint32_t fmt,uint32_t conn_id) {
  if(conn_id>0xffffu||fmt!=2u){fputs("ILM refused: connection ID must be <= 65535 and format must be 2\n",stderr);return false;}
  connection_id=conn_id;
  client_id=id;format=fmt;
  fprintf(stderr,"STAGE ILM_INIT client_id=%u format=%u\n",client_id,format);
  common=dlopen("libilmCommon.so",RTLD_NOW|RTLD_LOCAL);
  client=dlopen("libilmClient.so",RTLD_NOW|RTLD_LOCAL);
  if(!common||!client) {fprintf(stderr,"ILM dlopen failed: %s\n",dlerror());return false;}
  auto fn=reinterpret_cast<init_fn>(dlsym(common,"ilm_init"));
  if(!fn) {fputs("ILM ilm_init unavailable\n",stderr);return false;}
  int rc=fn();fprintf(stderr,"ILM ilm_init rc=%d\n",rc);
  return rc==0;
 }
 bool ensure_bus() {
  if(bus)return true;
  // A Wayland/ILM-only create-and-remove experiment requires no D-Bus session.
  // ScreenBroker registration/activation requires the OEM bus, never autolaunch.
  const char* address=g_getenv("DBUS_SESSION_BUS_ADDRESS");
  if(!address||!*address){fputs("ScreenBroker bus unavailable: DBUS_SESSION_BUS_ADDRESS is unset (no autolaunch)\n",stderr);return false;}
  GError* err=nullptr;
  bus=g_dbus_connection_new_for_address_sync(address,
    static_cast<GDBusConnectionFlags>(G_DBUS_CONNECTION_FLAGS_AUTHENTICATION_CLIENT|
                                      G_DBUS_CONNECTION_FLAGS_MESSAGE_BUS_CONNECTION),
    nullptr,nullptr,&err);
  if(!bus){fprintf(stderr,"ScreenBroker bus connection failed: %s\n",err?err->message:"unknown");g_clear_error(&err);return false;}
  fprintf(stderr,"D-Bus unique client=%s\n",g_dbus_connection_get_unique_name(bus));
  return g_dbus_connection_get_unique_name(bus)!=nullptr;
 }
 bool create_surface(wl_surface* surface) {
  if(!surface||created||!client)return false;
  auto create=reinterpret_cast<create_fn>(dlsym(client,"ilm_surfaceCreate"));
  if(!create){fputs("ilm_surfaceCreate symbol missing\n",stderr);return false;}
  // Factory Candera disassembly 0x49830ffc-0x49831024:
  // r0 = (GeniviWaylandContext::GetConnectionId() << 16) | wl_proxy.id;
  // r3 = 2 (pixel format), r1/r2 = width/height, [sp] = output ID.
  uint32_t surface_id=wl_proxy_get_id(reinterpret_cast<wl_proxy*>(surface));
  if(surface_id==0||surface_id>0xffffu){fputs("Invalid 16-bit Wayland surface ID\n",stderr);return false;}
  uint32_t native_id=(connection_id<<16)|surface_id;
  fprintf(stderr,"FACTORY_NATIVE_HANDLE connection=%u surface=%u packed=%#x\n",connection_id,surface_id,native_id);
  fprintf(stderr,"STAGE ILM_CREATE native_id=%u size=800x480 format=%u\n",native_id,format);
  int rc=create(native_id,800,480,format,&ilm_id);
  fprintf(stderr,"ILM_CREATE rc=%d surface_id=%u\n",rc,ilm_id);
  if(rc!=0||ilm_id==0xffffffffu)return false;
  created=true;
  return true;
 }
 bool register_surface() {
  if(!created||registered||!ensure_bus())return false;
  const gchar* unique=g_dbus_connection_get_unique_name(bus);
  if(!unique)return false;
  GError* err=nullptr;
  fprintf(stderr,"STAGE REGISTER screen_area=4000 surface_id=%u\n",ilm_id);
  GVariant* reply=g_dbus_connection_call_sync(bus,
    "at.feat.screenbroker","/at/feat/screenbroker","at.feat.screenbroker.service",
    "RegisterSurface",
    g_variant_new("(s@(uuu)uu)",unique,request_arg(),4000u,ilm_id),
    nullptr,G_DBUS_CALL_FLAGS_NONE,2500,nullptr,&err);
  if(!reply){fprintf(stderr,"REGISTER failed: %s\n",err?err->message:"unknown");g_clear_error(&err);return false;}
  fprintf(stderr,"REGISTER reply type=%s\n",g_variant_get_type_string(reply));
  // Factory ScreenBroker's synchronous methods return empty tuple () on
  // successful D-Bus completion. An empty reply is NOT proof that the
  // compositor displayed or even attached the surface.
  bool accepted=false;
  if(g_variant_is_of_type(reply,G_VARIANT_TYPE("()"))){
   fputs("REGISTER D-Bus completed (void reply); surface state not verified\n",stderr);
   accepted=true;
  }else if(g_variant_is_of_type(reply,G_VARIANT_TYPE("(b)"))){
   gboolean ok=FALSE;g_variant_get(reply,"(b)",&ok);
   fprintf(stderr,"REGISTER boolean reply=%u\n",unsigned(ok));
   accepted=ok;
  }else{
   fprintf(stderr,"REGISTER unexpected reply type=%s\n",g_variant_get_type_string(reply));
  }
  g_variant_unref(reply);
  if(!accepted){fputs("REGISTER rejected or unsupported reply; activation blocked\n",stderr);return false;}
  registered=true;
  fputs("REGISTER request completed; registration not independently verified\n",stderr);
  return true;
 }
 bool attach_to_empty_visible_layer() {
  // Experimental presentation fallback after ScreenBroker activation.
  // Layer 6500 was visible and empty in all four captured OEM HOME snapshots.
  // Refuse to modify it if the current compositor state differs.
  if(!created||!activated||ilm_id==0xffffffffu){
   fputs("OVERLAY blocked: no created/activated own surface\\n",stderr);return false;
  }
  void* control=dlopen("libilmControl.so",RTLD_NOW|RTLD_LOCAL);
  if(!control){fprintf(stderr,"OVERLAY control dlopen failed: %s\\n",dlerror());return false;}
  using vis_fn=int (*)(uint32_t,uint32_t*);
  using list_fn=int (*)(uint32_t,uint32_t*,uint32_t**);
  using attach_fn=int (*)(uint32_t,uint32_t);
  using setvis_fn=int (*)(uint32_t,uint32_t);
  using commit_fn=int (*)();
  auto getvis=reinterpret_cast<vis_fn>(dlsym(control,"ilm_layerGetVisibility"));
  auto getlist=reinterpret_cast<list_fn>(dlsym(control,"ilm_getSurfaceIDsOnLayer"));
  auto attach=reinterpret_cast<attach_fn>(dlsym(control,"ilm_layerAddSurface"));
  auto setvis=reinterpret_cast<setvis_fn>(dlsym(control,"ilm_surfaceSetVisibility"));
  auto commit=reinterpret_cast<commit_fn>(dlsym(control,"ilm_commitChanges"));
  if(!getvis||!getlist||!attach||!setvis||!commit){
   fputs("OVERLAY missing required ILM API; no writes made\\n",stderr);dlclose(control);return false;
  }
  constexpr uint32_t target_layer=6500;
  uint32_t layer_visible=0, count=0;
  uint32_t* ids=nullptr;
  int vrc=getvis(target_layer,&layer_visible);
  int lrc=getlist(target_layer,&count,&ids);
  fprintf(stderr,"OVERLAY PREFLIGHT layer=%u vis_rc=%d visible=%u list_rc=%d count=%u\\n",
          target_layer,vrc,layer_visible,lrc,count);
  if(vrc!=0||layer_visible!=1||lrc!=0||count!=0){
   fputs("OVERLAY blocked: target layer is not confirmed empty and visible\\n",stderr);
   dlclose(control);return false;
  }
  // Do not free the library-owned list; OEM ILM allocator ownership is unknown.
  int arc=attach(target_layer,ilm_id);
  fprintf(stderr,"OVERLAY ATTACH layer=%u own_surface=%u rc=%d\\n",target_layer,ilm_id,arc);
  if(arc!=0){dlclose(control);return false;}
  int src=setvis(ilm_id,1u);
  fprintf(stderr,"OVERLAY OWN_SURFACE_VISIBLE id=%u rc=%d\\n",ilm_id,src);
  int crc=commit();
  fprintf(stderr,"OVERLAY COMMIT rc=%d\\n",crc);
  dlclose(control);
  return src==0&&crc==0;
 }
 bool set_own_destination_rectangle(bool commit_after=false) {
  // Offline ARM disassembly of factory libilmControl.so at 0x48c83474
  // establishes five 32-bit arguments: surface, x, y, width, height.
  // It sends a synchronous IPC command (500 ms). This factory ILM ABI
  // returns ILM_SUCCESS=0, consistent with ScreenBroker and GENIVI examples.
  // ScreenBroker IlmAccessor::Commit calls ilm_commitChanges@plt, exported
  // by libilmCommon.so (NOT libilmControl.so). Its ILM_SUCCESS is 0.
  if(!created||!activated||ilm_id==0xffffffffu){
   fputs("DEST_RECT blocked: CANly surface not created/activated\n",stderr);
   return false;
  }
  void* control=dlopen("libilmControl.so",RTLD_NOW|RTLD_LOCAL);
  if(!control){fprintf(stderr,"DEST_RECT dlopen failed: %s\n",dlerror());return false;}
  using rect_fn=int (*)(uint32_t,int32_t,int32_t,uint32_t,uint32_t);
  auto rect=reinterpret_cast<rect_fn>(dlsym(control,"ilm_surfaceSetDestinationRectangle"));
  if(!rect){fputs("DEST_RECT symbol missing; no call made\n",stderr);dlclose(control);return false;}
  fprintf(stderr,"DEST_RECT CALL own_surface=%u x=0 y=0 width=800 height=480\n",ilm_id);
  int rc=rect(ilm_id,0,0,800,480);
  fprintf(stderr,"DEST_RECT RESULT rc=%d (ILM_SUCCESS=0)\n",rc);
  dlclose(control);
  if(rc!=0||!commit_after)return rc==0;
  // The common library is held open by SldaActivation::init().
  // This is the exact factory ScreenBroker geometry -> Commit sequence.
  using commit_fn=int (*)();
  auto commit=reinterpret_cast<commit_fn>(dlsym(common,"ilm_commitChanges"));
  if(!commit){fputs("DEST_RECT COMMIT missing ilm_commitChanges in libilmCommon; no commit\n",stderr);return false;}
  fputs("DEST_RECT COMMIT CALL (own surface only)\n",stderr);
  int crc=commit();
  fprintf(stderr,"DEST_RECT COMMIT RESULT rc=%d (ILM_SUCCESS=0)\n",crc);
  return crc==0;
 }
 bool configure_own_surface() {
  // Only configure the newly created CANly surface; never alter OEM layers.
  if(!created||ilm_id==0xffffffffu){fputs("OWN_SURFACE: no owned ILM surface\n",stderr);return false;}
  void* control=dlopen("libilmControl.so",RTLD_NOW|RTLD_LOCAL);
  if(!control)control=dlopen("libilmControl.so.1",RTLD_NOW|RTLD_LOCAL);
  if(!control){fprintf(stderr,"OWN_SURFACE: libilmControl unavailable: %s\n",dlerror());return false;}
  using rectangle_fn=int (*)(uint32_t,int32_t,int32_t,int32_t,int32_t);
  using position_fn=int (*)(uint32_t,int32_t,int32_t);
  using dimension_fn=int (*)(uint32_t,uint32_t,uint32_t);
  using visibility_fn=int (*)(uint32_t,uint32_t);
  using commit_fn=int (*)();
  auto source=reinterpret_cast<rectangle_fn>(dlsym(control,"ilm_surfaceSetSourceRectangle"));
  auto position=reinterpret_cast<position_fn>(dlsym(control,"ilm_surfaceSetPosition"));
  auto dimension=reinterpret_cast<dimension_fn>(dlsym(control,"ilm_surfaceSetDimension"));
  auto vis=reinterpret_cast<visibility_fn>(dlsym(control,"ilm_surfaceSetVisibility"));
  auto commit=reinterpret_cast<commit_fn>(dlsym(control,"ilm_commitChanges"));
  fprintf(stderr,"OWN_SURFACE SYMBOLS source=%u position=%u dimension=%u visibility=%u commit=%u\n",
    unsigned(source!=nullptr),unsigned(position!=nullptr),unsigned(dimension!=nullptr),
    unsigned(vis!=nullptr),unsigned(commit!=nullptr));
  // These are the actual symbols imported by the SLDA factory HMI.
  // Do not attempt calls with unknown signatures or missing functions.
  if(!position||!dimension||!vis||!commit){
   fputs("OWN_SURFACE: required position/dimension/visibility/commit symbol missing; no changes made\n",stderr);
   dlclose(control);return false;
  }
  // Source cropping is optional; factory libilmControl does not export it.
  // EGL framebuffer already matches the physical 800x480 dimensions.
  int src=source?source(ilm_id,0,0,800,480):-1;
  int pos=position(ilm_id,0,0);
  int dim=dimension(ilm_id,800,480);
  int visible=vis(ilm_id,1);
  int applied=commit();
  fprintf(stderr,"OWN_SURFACE CONFIG id=%u source_rc=%d source_skipped=%u position_rc=%d dimension_rc=%d visibility_rc=%d commit_rc=%d\n",
          ilm_id,src,unsigned(!source),pos,dim,visible,applied);
  dlclose(control);
  return (!source||src==0)&&pos==0&&dim==0&&visible==0&&applied==0;
 }
 bool activate() {
  if(!registered){fputs("ACTIVATE refused: no registration\n",stderr);return false;}
  const gchar* unique=g_dbus_connection_get_unique_name(bus);
  GError* err=nullptr;
  fprintf(stderr,"STAGE ACTIVATE surface_id=%u\n",ilm_id);
  GVariant* reply=g_dbus_connection_call_sync(bus,
    "at.feat.screenbroker","/at/feat/screenbroker","at.feat.screenbroker.service",
    "ActivateApplication",
    g_variant_new("(s@(uuu)u)",unique,request_arg(),ilm_id),
    nullptr,G_DBUS_CALL_FLAGS_NONE,2500,nullptr,&err);
  if(!reply){fprintf(stderr,"ACTIVATE failed: %s\n",err?err->message:"unknown");g_clear_error(&err);return false;}
  fprintf(stderr,"ACTIVATE reply type=%s\n",g_variant_get_type_string(reply));
  bool accepted=false;
  if(g_variant_is_of_type(reply,G_VARIANT_TYPE("()"))){
   fputs("ACTIVATE D-Bus completed (void reply); visibility not verified\n",stderr);
   accepted=true;
  }else if(g_variant_is_of_type(reply,G_VARIANT_TYPE("(b)"))){
   gboolean ok=FALSE;g_variant_get(reply,"(b)",&ok);
   fprintf(stderr,"ACTIVATE boolean reply=%u\n",unsigned(ok));
   accepted=ok;
  }else{
   fprintf(stderr,"ACTIVATE unexpected reply type=%s\n",g_variant_get_type_string(reply));
  }
  g_variant_unref(reply);
  if(!accepted){fputs("ACTIVATE rejected or unsupported reply\n",stderr);return false;}
  activated=true;
  fputs("ACTIVATE request returned; screen visibility not verified\n",stderr);
  return true;
 }
 void cleanup() {
  // Unlike the original prototype, explicitly invoke factory ClientTermination.
  // Cleanup is best effort; it does NOT guarantee OEM HomeScreen restoration.
  if(bus&&registered){
   const gchar* unique=g_dbus_connection_get_unique_name(bus);
   if(unique){
    GError* err=nullptr;
    fprintf(stderr,"STAGE TERMINATE own client=%s\n",unique);
    GVariant* reply=g_dbus_connection_call_sync(bus,
      "at.feat.screenbroker","/at/feat/screenbroker","at.feat.screenbroker.service",
      "ClientTermination",g_variant_new("(s)",unique),
      nullptr,G_DBUS_CALL_FLAGS_NONE,1500,nullptr,&err);
    if(!reply){fprintf(stderr,"TERMINATE failed: %s\n",err?err->message:"unknown");g_clear_error(&err);}
    else {fprintf(stderr,"TERMINATE D-Bus reply type=%s\n",g_variant_get_type_string(reply));if(g_variant_is_of_type(reply,G_VARIANT_TYPE("(b)"))){gboolean ok=FALSE;g_variant_get(reply,"(b)",&ok);fprintf(stderr,"TERMINATE success=%u\n",unsigned(ok));}g_variant_unref(reply);}
   }
   registered=false;
  }
  if(created&&client){
   auto remove=reinterpret_cast<remove_fn>(dlsym(client,"ilm_surfaceRemove"));
   if(remove){int rc=remove(ilm_id);fprintf(stderr,"ILM_REMOVE id=%u rc=%d\n",ilm_id,rc);}
   created=false;
  }
  if(bus){g_object_unref(bus);bus=nullptr;}
  if(client){dlclose(client);client=nullptr;}
  if(common){dlclose(common);common=nullptr;}
 }
 ~SldaActivation(){cleanup();}
};

