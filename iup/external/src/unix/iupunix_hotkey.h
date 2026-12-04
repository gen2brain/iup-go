/** \file
 * \brief X11 system-wide hot keys, shared by the X11 drivers
 *
 * See Copyright Notice in "iup.h"
 */

#ifndef __IUPUNIX_HOTKEY_H
#define __IUPUNIX_HOTKEY_H

#define IUNIX_SHIFTMASK   (1 << 0)
#define IUNIX_LOCKMASK    (1 << 1)
#define IUNIX_CONTROLMASK (1 << 2)
#define IUNIX_MOD1MASK    (1 << 3)
#define IUNIX_MOD2MASK    (1 << 4)
#define IUNIX_MOD4MASK    (1 << 6)

#ifdef __cplusplus
extern "C" {
#endif

int iupUnixHotKeyGrab(void* display, unsigned long root, int key);
void iupUnixHotKeyUngrabAll(void* display, unsigned long root);
int iupUnixHotKeyPress(unsigned int keycode, unsigned int state);

#ifdef __cplusplus
}
#endif

#endif
