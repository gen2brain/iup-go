/** \file
 * \brief Wayland pointer confine and lock for a canvas, shared by the GTK, GTK 4 and Qt drivers
 *
 * See Copyright Notice in "iup.h"
 */

#ifndef __IUPUNIX_WLPOINTER_H
#define __IUPUNIX_WLPOINTER_H

#ifdef __cplusplus
extern "C" {
#endif

struct wl_display;
struct wl_surface;
struct wl_pointer;

typedef void (*IunixWlRelMotionFunc)(Ihandle* ih, double dx, double dy);

int iupUnixWlPointerGrab(Ihandle* ih, struct wl_display* display, struct wl_surface* surface, struct wl_pointer* pointer,
                         int x, int y, int width, int height, int lock, IunixWlRelMotionFunc relmotion);
void iupUnixWlPointerRelease(Ihandle* ih);

#ifdef __cplusplus
}
#endif

#endif
