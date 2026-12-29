// Read-only ScreenBroker D-Bus introspection probe. Does not register or activate.
#include <gio/gio.h>
#include <cstdio>
#include <cstring>
int main(int argc,char**argv){
 if(argc>2||(argc==2&&strcmp(argv[1],"--introspect"))){
  fprintf(stderr,"Usage: %s [--introspect]\n",argv[0]);return 2;
 }
 GError* e=nullptr;
 GDBusConnection* bus=g_bus_get_sync(G_BUS_TYPE_SESSION,nullptr,&e);
 if(!bus){fprintf(stderr,"No session D-Bus: %s\n",e?e->message:"unknown");g_clear_error(&e);return 3;}
 GVariant* ret=g_dbus_connection_call_sync(
  bus,"at.feat.screenbroker","/at/feat/screenbroker",
  "org.freedesktop.DBus.Introspectable","Introspect",nullptr,G_VARIANT_TYPE("(s)"),
  G_DBUS_CALL_FLAGS_NONE,2500,nullptr,&e);
 if(!ret){fprintf(stderr,"ScreenBroker introspection failed: %s\n",e?e->message:"unknown");g_clear_error(&e);g_object_unref(bus);return 4;}
 const gchar* xml=nullptr;g_variant_get(ret,"(&s)",&xml);
 bool reg=xml && strstr(xml,"RegisterSurface")!=nullptr;
 bool act=xml && strstr(xml,"ActivateApplication")!=nullptr;
 fprintf(stdout,"ScreenBroker service reachable; RegisterSurface=%d ActivateApplication=%d\n",reg,act);
 if(argc==2&&xml)puts(xml);
 g_variant_unref(ret);g_object_unref(bus);
 return reg&&act?0:5;
}

