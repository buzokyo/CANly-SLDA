#pragma once
// Compatibility wrappers for the factory Wayland 1.2-era client library.
// Include after <wayland-client.h>. Never link a modern Wayland runtime into SLDA.
// wl_proxy_marshal_constructor requires a NULL new_id argument in the exact
// protocol signature position; placing it last causes invalid FD serialization.
#include <wayland-client.h>

static inline wl_registry* slda_registry(wl_display* d) {
 return reinterpret_cast<wl_registry*>(wl_proxy_marshal_constructor(reinterpret_cast<wl_proxy*>(d),1,&wl_registry_interface,nullptr));
}
static inline void* slda_bind(wl_registry* r,uint32_t name,const wl_interface* interface,uint32_t version) {
 return wl_proxy_marshal_constructor(reinterpret_cast<wl_proxy*>(r),0,interface,name,interface->name,version,nullptr);
}
static inline int slda_registry_listener(wl_registry* r,const wl_registry_listener* l,void* d) {
 return wl_proxy_add_listener(reinterpret_cast<wl_proxy*>(r),reinterpret_cast<void (**)(void)>(const_cast<wl_registry_listener*>(l)),d);
}
static inline void slda_registry_destroy(wl_registry* r) { wl_proxy_destroy(reinterpret_cast<wl_proxy*>(r)); }
static inline wl_shm_pool* slda_shm_pool(wl_shm* s,int fd,int size) {
 return reinterpret_cast<wl_shm_pool*>(wl_proxy_marshal_constructor(reinterpret_cast<wl_proxy*>(s),0,&wl_shm_pool_interface,nullptr,fd,size));
}
static inline wl_buffer* slda_pool_buffer(wl_shm_pool* p,int off,int w,int h,int stride,uint32_t format) {
 return reinterpret_cast<wl_buffer*>(wl_proxy_marshal_constructor(reinterpret_cast<wl_proxy*>(p),0,&wl_buffer_interface,nullptr,off,w,h,stride,format));
}
static inline void slda_pool_destroy(wl_shm_pool* p) { wl_proxy_marshal(reinterpret_cast<wl_proxy*>(p),1);wl_proxy_destroy(reinterpret_cast<wl_proxy*>(p)); }
static inline wl_surface* slda_surface(wl_compositor* c) {
 return reinterpret_cast<wl_surface*>(wl_proxy_marshal_constructor(reinterpret_cast<wl_proxy*>(c),0,&wl_surface_interface,nullptr));
}
static inline wl_shell_surface* slda_shell_surface(wl_shell* s,wl_surface* surface) {
 return reinterpret_cast<wl_shell_surface*>(wl_proxy_marshal_constructor(reinterpret_cast<wl_proxy*>(s),0,&wl_shell_surface_interface,nullptr,surface));
}
static inline int slda_shell_listener(wl_shell_surface* s,const wl_shell_surface_listener* l,void* d) {
 return wl_proxy_add_listener(reinterpret_cast<wl_proxy*>(s),reinterpret_cast<void (**)(void)>(const_cast<wl_shell_surface_listener*>(l)),d);
}
static inline void slda_shell_title(wl_shell_surface* s,const char* title) { wl_proxy_marshal(reinterpret_cast<wl_proxy*>(s),8,title); }
static inline void slda_shell_fullscreen(wl_shell_surface* s,uint32_t method,uint32_t framerate,wl_output* output) {
 wl_proxy_marshal(reinterpret_cast<wl_proxy*>(s),5,method,framerate,output);
}
static inline void slda_shell_pong(wl_shell_surface* s,uint32_t serial) { wl_proxy_marshal(reinterpret_cast<wl_proxy*>(s),0,serial); }
static inline void slda_attach(wl_surface* s,wl_buffer* b,int x,int y) { wl_proxy_marshal(reinterpret_cast<wl_proxy*>(s),1,b,x,y); }
static inline void slda_damage(wl_surface* s,int x,int y,int w,int h) { wl_proxy_marshal(reinterpret_cast<wl_proxy*>(s),2,x,y,w,h); }
static inline void slda_commit(wl_surface* s) { wl_proxy_marshal(reinterpret_cast<wl_proxy*>(s),6); }
static inline void slda_shell_surface_destroy(wl_shell_surface* p) { wl_proxy_destroy(reinterpret_cast<wl_proxy*>(p)); }
static inline void slda_surface_destroy(wl_surface* p) { wl_proxy_marshal(reinterpret_cast<wl_proxy*>(p),0);wl_proxy_destroy(reinterpret_cast<wl_proxy*>(p)); }
static inline void slda_buffer_destroy(wl_buffer* p) { wl_proxy_marshal(reinterpret_cast<wl_proxy*>(p),0);wl_proxy_destroy(reinterpret_cast<wl_proxy*>(p)); }
static inline void slda_shell_destroy(wl_shell* p) { wl_proxy_destroy(reinterpret_cast<wl_proxy*>(p)); }
static inline void slda_shm_destroy(wl_shm* p) { wl_proxy_destroy(reinterpret_cast<wl_proxy*>(p)); }
static inline void slda_compositor_destroy(wl_compositor* p) { wl_proxy_destroy(reinterpret_cast<wl_proxy*>(p)); }

#define wl_display_get_registry slda_registry
#define wl_registry_bind slda_bind
#define wl_registry_add_listener slda_registry_listener
#define wl_registry_destroy slda_registry_destroy
#define wl_shm_create_pool slda_shm_pool
#define wl_shm_pool_create_buffer slda_pool_buffer
#define wl_shm_pool_destroy slda_pool_destroy
#define wl_compositor_create_surface slda_surface
#define wl_shell_get_shell_surface slda_shell_surface
#define wl_shell_surface_add_listener slda_shell_listener
#define wl_shell_surface_set_title slda_shell_title
#define wl_shell_surface_set_fullscreen slda_shell_fullscreen
#define wl_shell_surface_pong slda_shell_pong
#define wl_surface_attach slda_attach
#define wl_surface_damage slda_damage
#define wl_surface_commit slda_commit
#define wl_shell_surface_destroy slda_shell_surface_destroy
#define wl_surface_destroy slda_surface_destroy
#define wl_buffer_destroy slda_buffer_destroy
#define wl_shell_destroy slda_shell_destroy
#define wl_shm_destroy slda_shm_destroy
#define wl_compositor_destroy slda_compositor_destroy

