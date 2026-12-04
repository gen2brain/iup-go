/** \file
 * \brief Wayland pointer confine and lock for a canvas, shared by the GTK, GTK 4 and Qt drivers
 *
 * See Copyright Notice in "iup.h"
 */

#include <string.h>
#include <stdint.h>
#include <dlfcn.h>

#include "iup.h"

#include "iup_object.h"
#include "iup_canvas.h"

#include "iupunix_wlpointer.h"


struct wl_proxy;
struct wl_event_queue;
struct wl_registry;

struct wl_message
{
  const char* name;
  const char* signature;
  const struct wl_interface** types;
};

struct wl_interface
{
  const char* name;
  int version;
  int method_count;
  const struct wl_message* methods;
  int event_count;
  const struct wl_message* events;
};

#define IWL_DISPLAY_GET_REGISTRY 1
#define IWL_REGISTRY_BIND 0
#define IWL_COMPOSITOR_CREATE_REGION 1
#define IWL_REGION_DESTROY 0
#define IWL_REGION_ADD 1
#define IWL_CONSTRAINTS_LOCK_POINTER 1
#define IWL_CONSTRAINTS_CONFINE_POINTER 2
#define IWL_CONSTRAINTS_LIFETIME_PERSISTENT 2
#define IWL_RELATIVE_MANAGER_GET_RELATIVE_POINTER 1
#define IWL_DESTROY 0

static struct wl_event_queue* (*iupwl_display_create_queue)(struct wl_display*);
static int (*iupwl_display_roundtrip_queue)(struct wl_display*, struct wl_event_queue*);
static int (*iupwl_display_flush)(struct wl_display*);
static void (*iupwl_event_queue_destroy)(struct wl_event_queue*);
static void (*iupwl_proxy_set_queue)(struct wl_proxy*, struct wl_event_queue*);
static void (*iupwl_proxy_marshal)(struct wl_proxy*, uint32_t, ...);
static struct wl_proxy* (*iupwl_proxy_marshal_constructor)(struct wl_proxy*, uint32_t, const struct wl_interface*, ...);
static struct wl_proxy* (*iupwl_proxy_marshal_constructor_versioned)(struct wl_proxy*, uint32_t, const struct wl_interface*, uint32_t, ...);
static int (*iupwl_proxy_add_listener)(struct wl_proxy*, void (**)(void), void*);
static void (*iupwl_proxy_destroy)(struct wl_proxy*);
static const struct wl_interface* iupwl_registry_interface;
static const struct wl_interface* iupwl_compositor_interface;
static const struct wl_interface* iupwl_region_interface;
static const struct wl_interface* iupwl_surface_interface;
static const struct wl_interface* iupwl_pointer_interface;

static const struct wl_interface iupwl_locked_pointer_interface;
static const struct wl_interface iupwl_confined_pointer_interface;
static const struct wl_interface iupwl_relative_pointer_interface;

static const struct wl_interface* iupwl_types[] = {
  NULL, NULL, NULL, NULL, NULL, NULL,
  &iupwl_locked_pointer_interface, NULL, NULL, NULL, NULL,
  &iupwl_confined_pointer_interface, NULL, NULL, NULL, NULL,
  NULL,
  &iupwl_relative_pointer_interface, NULL
};

static const struct wl_message iupwl_constraints_requests[] = {
  { "destroy", "", iupwl_types + 0 },
  { "lock_pointer", "noo?ou", iupwl_types + 6 },
  { "confine_pointer", "noo?ou", iupwl_types + 11 }
};

static const struct wl_interface iupwl_constraints_interface = {
  "zwp_pointer_constraints_v1", 1,
  3, iupwl_constraints_requests,
  0, NULL
};

static const struct wl_message iupwl_locked_pointer_requests[] = {
  { "destroy", "", iupwl_types + 0 },
  { "set_cursor_position_hint", "ff", iupwl_types + 0 },
  { "set_region", "?o", iupwl_types + 16 }
};

static const struct wl_message iupwl_locked_pointer_events[] = {
  { "locked", "", iupwl_types + 0 },
  { "unlocked", "", iupwl_types + 0 }
};

static const struct wl_interface iupwl_locked_pointer_interface = {
  "zwp_locked_pointer_v1", 1,
  3, iupwl_locked_pointer_requests,
  2, iupwl_locked_pointer_events
};

static const struct wl_message iupwl_confined_pointer_requests[] = {
  { "destroy", "", iupwl_types + 0 },
  { "set_region", "?o", iupwl_types + 16 }
};

static const struct wl_message iupwl_confined_pointer_events[] = {
  { "confined", "", iupwl_types + 0 },
  { "unconfined", "", iupwl_types + 0 }
};

static const struct wl_interface iupwl_confined_pointer_interface = {
  "zwp_confined_pointer_v1", 1,
  2, iupwl_confined_pointer_requests,
  2, iupwl_confined_pointer_events
};

static const struct wl_message iupwl_relative_manager_requests[] = {
  { "destroy", "", iupwl_types + 0 },
  { "get_relative_pointer", "no", iupwl_types + 17 }
};

static const struct wl_interface iupwl_relative_manager_interface = {
  "zwp_relative_pointer_manager_v1", 1,
  2, iupwl_relative_manager_requests,
  0, NULL
};

static const struct wl_message iupwl_relative_pointer_requests[] = {
  { "destroy", "", iupwl_types + 0 }
};

static const struct wl_message iupwl_relative_pointer_events[] = {
  { "relative_motion", "uuffff", iupwl_types + 0 }
};

static const struct wl_interface iupwl_relative_pointer_interface = {
  "zwp_relative_pointer_v1", 1,
  1, iupwl_relative_pointer_requests,
  1, iupwl_relative_pointer_events
};

static void* wlPointerSymbol(void* handle, const char* name, int* missing)
{
  void* symbol = dlsym(handle, name);
  if (!symbol)
    *missing = 1;
  return symbol;
}

static int wlPointerLoad(void)
{
  static int loaded = 0, ok = 0;
  int missing = 0;
  void* handle;

  if (loaded)
    return ok;
  loaded = 1;

  handle = dlopen("libwayland-client.so.0", RTLD_LAZY | RTLD_LOCAL);
  if (!handle)
    return 0;

  *(void**)&iupwl_display_create_queue = wlPointerSymbol(handle, "wl_display_create_queue", &missing);
  *(void**)&iupwl_display_roundtrip_queue = wlPointerSymbol(handle, "wl_display_roundtrip_queue", &missing);
  *(void**)&iupwl_display_flush = wlPointerSymbol(handle, "wl_display_flush", &missing);
  *(void**)&iupwl_event_queue_destroy = wlPointerSymbol(handle, "wl_event_queue_destroy", &missing);
  *(void**)&iupwl_proxy_set_queue = wlPointerSymbol(handle, "wl_proxy_set_queue", &missing);
  *(void**)&iupwl_proxy_marshal = wlPointerSymbol(handle, "wl_proxy_marshal", &missing);
  *(void**)&iupwl_proxy_marshal_constructor = wlPointerSymbol(handle, "wl_proxy_marshal_constructor", &missing);
  *(void**)&iupwl_proxy_marshal_constructor_versioned = wlPointerSymbol(handle, "wl_proxy_marshal_constructor_versioned", &missing);
  *(void**)&iupwl_proxy_add_listener = wlPointerSymbol(handle, "wl_proxy_add_listener", &missing);
  *(void**)&iupwl_proxy_destroy = wlPointerSymbol(handle, "wl_proxy_destroy", &missing);
  iupwl_registry_interface = (const struct wl_interface*)wlPointerSymbol(handle, "wl_registry_interface", &missing);
  iupwl_compositor_interface = (const struct wl_interface*)wlPointerSymbol(handle, "wl_compositor_interface", &missing);
  iupwl_region_interface = (const struct wl_interface*)wlPointerSymbol(handle, "wl_region_interface", &missing);
  iupwl_surface_interface = (const struct wl_interface*)wlPointerSymbol(handle, "wl_surface_interface", &missing);
  iupwl_pointer_interface = (const struct wl_interface*)wlPointerSymbol(handle, "wl_pointer_interface", &missing);

  if (missing)
    return 0;

  iupwl_types[7] = iupwl_surface_interface;
  iupwl_types[8] = iupwl_pointer_interface;
  iupwl_types[9] = iupwl_region_interface;
  iupwl_types[12] = iupwl_surface_interface;
  iupwl_types[13] = iupwl_pointer_interface;
  iupwl_types[14] = iupwl_region_interface;
  iupwl_types[16] = iupwl_region_interface;
  iupwl_types[18] = iupwl_pointer_interface;

  ok = 1;
  return ok;
}

static void wlPointerDestroy(struct wl_proxy* proxy)
{
  iupwl_proxy_marshal(proxy, IWL_DESTROY);
  iupwl_proxy_destroy(proxy);
}


struct iupwl_registry_listener
{
  void (*global)(void* data, struct wl_registry* registry, uint32_t name, const char* interface, uint32_t version);
  void (*global_remove)(void* data, struct wl_registry* registry, uint32_t name);
};

struct iupwl_constraint_listener
{
  void (*constrained)(void* data, struct wl_proxy* proxy);
  void (*unconstrained)(void* data, struct wl_proxy* proxy);
};

struct iupwl_relative_listener
{
  void (*relative_motion)(void* data, struct wl_proxy* proxy, uint32_t utime_hi, uint32_t utime_lo,
                          int32_t dx, int32_t dy, int32_t dx_unaccel, int32_t dy_unaccel);
};

static struct wl_display* wl_ptr_display = NULL;
static struct wl_proxy* wl_ptr_compositor = NULL;
static struct wl_proxy* wl_ptr_constraints = NULL;
static struct wl_proxy* wl_ptr_relative_manager = NULL;

static Ihandle* wl_ptr_ih = NULL;
static struct wl_proxy* wl_ptr_locked = NULL;
static struct wl_proxy* wl_ptr_confined = NULL;
static struct wl_proxy* wl_ptr_relative = NULL;
static IunixWlRelMotionFunc wl_ptr_relmotion = NULL;
static int wl_ptr_lock_active = 0;

static struct wl_proxy* wlPointerRegistryBind(struct wl_registry* registry, uint32_t name, const struct wl_interface* interface)
{
  struct wl_proxy* proxy = iupwl_proxy_marshal_constructor_versioned((struct wl_proxy*)registry, IWL_REGISTRY_BIND, interface, 1,
                                                                     name, interface->name, 1, NULL);
  iupwl_proxy_set_queue(proxy, NULL);
  return proxy;
}

static void wlPointerRegistryGlobal(void* data, struct wl_registry* registry, uint32_t name, const char* interface, uint32_t version)
{
  (void)data;
  (void)version;

  if (strcmp(interface, iupwl_compositor_interface->name) == 0)
    wl_ptr_compositor = wlPointerRegistryBind(registry, name, iupwl_compositor_interface);
  else if (strcmp(interface, iupwl_constraints_interface.name) == 0)
    wl_ptr_constraints = wlPointerRegistryBind(registry, name, &iupwl_constraints_interface);
  else if (strcmp(interface, iupwl_relative_manager_interface.name) == 0)
    wl_ptr_relative_manager = wlPointerRegistryBind(registry, name, &iupwl_relative_manager_interface);
}

static void wlPointerRegistryGlobalRemove(void* data, struct wl_registry* registry, uint32_t name)
{
  (void)data;
  (void)registry;
  (void)name;
}

static const struct iupwl_registry_listener wl_ptr_registry_listener = {
  wlPointerRegistryGlobal,
  wlPointerRegistryGlobalRemove
};

static void wlPointerBind(struct wl_display* display)
{
  struct wl_event_queue* queue;
  struct wl_proxy* registry;

  if (wl_ptr_display == display)
    return;

  wl_ptr_display = display;
  wl_ptr_compositor = NULL;
  wl_ptr_constraints = NULL;
  wl_ptr_relative_manager = NULL;

  queue = iupwl_display_create_queue(display);
  registry = iupwl_proxy_marshal_constructor((struct wl_proxy*)display, IWL_DISPLAY_GET_REGISTRY, iupwl_registry_interface, NULL);
  iupwl_proxy_set_queue(registry, queue);
  iupwl_proxy_add_listener(registry, (void (**)(void))&wl_ptr_registry_listener, NULL);
  iupwl_display_roundtrip_queue(display, queue);
  iupwl_proxy_destroy(registry);
  iupwl_event_queue_destroy(queue);
}

static void wlPointerLocked(void* data, struct wl_proxy* locked)
{
  (void)data;
  (void)locked;
  wl_ptr_lock_active = 1;
  if (wl_ptr_ih && iupObjectCheck(wl_ptr_ih))
    iupCanvasPointerGrabChanged(wl_ptr_ih, "LOCK");
}

static void wlPointerUnlocked(void* data, struct wl_proxy* locked)
{
  (void)data;
  (void)locked;
  wl_ptr_lock_active = 0;
  if (wl_ptr_ih && iupObjectCheck(wl_ptr_ih))
    iupCanvasPointerGrabChanged(wl_ptr_ih, NULL);
}

static const struct iupwl_constraint_listener wl_ptr_locked_listener = {
  wlPointerLocked,
  wlPointerUnlocked
};

static void wlPointerConfined(void* data, struct wl_proxy* confined)
{
  (void)data;
  (void)confined;
  if (wl_ptr_ih && iupObjectCheck(wl_ptr_ih))
    iupCanvasPointerGrabChanged(wl_ptr_ih, "CONFINE");
}

static void wlPointerUnconfined(void* data, struct wl_proxy* confined)
{
  (void)data;
  (void)confined;
  if (wl_ptr_ih && iupObjectCheck(wl_ptr_ih))
    iupCanvasPointerGrabChanged(wl_ptr_ih, NULL);
}

static const struct iupwl_constraint_listener wl_ptr_confined_listener = {
  wlPointerConfined,
  wlPointerUnconfined
};

static void wlPointerRelativeMotion(void* data, struct wl_proxy* relative, uint32_t utime_hi, uint32_t utime_lo,
                                    int32_t dx, int32_t dy, int32_t dx_unaccel, int32_t dy_unaccel)
{
  (void)data;
  (void)relative;
  (void)utime_hi;
  (void)utime_lo;
  (void)dx_unaccel;
  (void)dy_unaccel;
  if (wl_ptr_ih && iupObjectCheck(wl_ptr_ih) && wl_ptr_lock_active && wl_ptr_relmotion)
    wl_ptr_relmotion(wl_ptr_ih, dx / 256.0, dy / 256.0);
}

static const struct iupwl_relative_listener wl_ptr_relative_listener = {
  wlPointerRelativeMotion
};

int iupUnixWlPointerGrab(Ihandle* ih, struct wl_display* display, struct wl_surface* surface, struct wl_pointer* pointer,
                         int x, int y, int width, int height, int lock, IunixWlRelMotionFunc relmotion)
{
  struct wl_proxy* region;

  if (!display || !surface || !pointer || !wlPointerLoad())
    return 0;

  wlPointerBind(display);
  if (!wl_ptr_compositor || !wl_ptr_constraints || (lock && !wl_ptr_relative_manager))
    return 0;

  if (wl_ptr_ih)
    iupUnixWlPointerRelease(wl_ptr_ih);

  wl_ptr_ih = ih;
  wl_ptr_relmotion = relmotion;

  region = iupwl_proxy_marshal_constructor(wl_ptr_compositor, IWL_COMPOSITOR_CREATE_REGION, iupwl_region_interface, NULL);
  iupwl_proxy_marshal(region, IWL_REGION_ADD, x, y, width, height);

  if (lock)
  {
    wl_ptr_locked = iupwl_proxy_marshal_constructor(wl_ptr_constraints, IWL_CONSTRAINTS_LOCK_POINTER, &iupwl_locked_pointer_interface,
                                                    NULL, surface, pointer, region, IWL_CONSTRAINTS_LIFETIME_PERSISTENT);
    iupwl_proxy_add_listener(wl_ptr_locked, (void (**)(void))&wl_ptr_locked_listener, NULL);
    wl_ptr_relative = iupwl_proxy_marshal_constructor(wl_ptr_relative_manager, IWL_RELATIVE_MANAGER_GET_RELATIVE_POINTER,
                                                      &iupwl_relative_pointer_interface, NULL, pointer);
    iupwl_proxy_add_listener(wl_ptr_relative, (void (**)(void))&wl_ptr_relative_listener, NULL);
  }
  else
  {
    wl_ptr_confined = iupwl_proxy_marshal_constructor(wl_ptr_constraints, IWL_CONSTRAINTS_CONFINE_POINTER, &iupwl_confined_pointer_interface,
                                                      NULL, surface, pointer, region, IWL_CONSTRAINTS_LIFETIME_PERSISTENT);
    iupwl_proxy_add_listener(wl_ptr_confined, (void (**)(void))&wl_ptr_confined_listener, NULL);
  }

  iupwl_proxy_marshal(region, IWL_REGION_DESTROY);
  iupwl_proxy_destroy(region);
  iupwl_display_flush(display);
  return 1;
}

void iupUnixWlPointerRelease(Ihandle* ih)
{
  if (!ih || ih != wl_ptr_ih)
    return;

  if (wl_ptr_relative)
  {
    wlPointerDestroy(wl_ptr_relative);
    wl_ptr_relative = NULL;
  }
  if (wl_ptr_locked)
  {
    wlPointerDestroy(wl_ptr_locked);
    wl_ptr_locked = NULL;
  }
  if (wl_ptr_confined)
  {
    wlPointerDestroy(wl_ptr_confined);
    wl_ptr_confined = NULL;
  }

  wl_ptr_ih = NULL;
  wl_ptr_relmotion = NULL;
  wl_ptr_lock_active = 0;

  if (wl_ptr_display)
    iupwl_display_flush(wl_ptr_display);
}
