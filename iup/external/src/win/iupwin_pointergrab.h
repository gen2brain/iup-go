/** \file
 * \brief Canvas pointer confine and lock, shared by the Win32 and WinUI drivers
 *
 * See Copyright Notice in "iup.h"
 */

#ifndef __IUPWIN_POINTERGRAB_H
#define __IUPWIN_POINTERGRAB_H

#ifdef __cplusplus
extern "C" {
#endif

void iupwinPointerGrabStop(Ihandle* ih);

#ifdef __cplusplus
}
#endif

#endif
