/** \file
 * \brief Canvas keyboard grab with a low-level keyboard hook, shared by the Win32 and WinUI drivers
 *
 * See Copyright Notice in "iup.h"
 */

#ifndef __IUPWIN_KEYBOARDGRAB_H
#define __IUPWIN_KEYBOARDGRAB_H

#ifdef __cplusplus
extern "C" {
#endif

typedef int (*IwinKeyDecodeFunc)(int wincode, int extended);

int iupwinKeyboardGrabStart(Ihandle* ih, HWND dialog, IwinKeyDecodeFunc decode);
void iupwinKeyboardGrabStop(Ihandle* ih);

#ifdef __cplusplus
}
#endif

#endif
