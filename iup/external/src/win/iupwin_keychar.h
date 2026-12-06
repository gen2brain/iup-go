/** \file
 * \brief Characters of the keyboard layout, shared by the Win32 and WinUI drivers
 *
 * See Copyright Notice in "iup.h"
 */

#ifndef __IUPWIN_KEYCHAR_H
#define __IUPWIN_KEYCHAR_H

#ifdef __cplusplus
extern "C" {
#endif

int iupwinKeyIsUnicodeChar(int code);
int iupwinKeyCharFromVirtualKey(int vk);
int iupwinKeyCharToVirtualKey(int code, int* shift);

#ifdef __cplusplus
}
#endif

#endif
