/** \file
 * \brief Clipboard file lists (CF_HDROP), shared by the Win32 and WinUI drivers
 *
 * See Copyright Notice in "iup.h"
 */

#ifndef __IUPWIN_CLIPBOARDFILES_H
#define __IUPWIN_CLIPBOARDFILES_H

#ifdef __cplusplus
extern "C" {
#endif

void iupwinClipboardSetFiles(const WCHAR* files);
WCHAR* iupwinClipboardGetFiles(void);
int iupwinClipboardFilesAvailable(void);

#ifdef __cplusplus
}
#endif

#endif
