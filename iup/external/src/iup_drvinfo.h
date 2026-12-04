/** \file
 * \brief Driver Information Functions
 *
 * See Copyright Notice in "iup.h"
 */

#ifndef __IUP_DRVINFO_H
#define __IUP_DRVINFO_H

#ifdef __cplusplus
extern "C" {
#endif

/** \defgroup drvinfo Driver Information Interface
 * \par
 * Each driver must export the symbols defined here.
 * But in this case the functions are shared by different drivers in the same system.
 * \par
 * For example, the GTK driver and the Windows driver share the same implementation
 * of these functions when the GTK driver is compiled in Windows.
 * The GTK driver and the Motif driver share the same implementation
 * of these functions when the GTK driver is compiled in UNIX.
 * \par
 * See \ref iup_drvinfo.h
 * \ingroup drv */


/** Retrieve the main desktop full size (size of the main monitor).
 * \ingroup drvinfo */
IUP_SDK_API void iupdrvGetFullSize(int* width, int* height);

/** Retrieve the main desktop available size (full size less taskbar/menubar space).
 * \ingroup drvinfo */
IUP_SDK_API void iupdrvGetScreenSize(int* width, int* height);

/** Adds the main desktop offset because of a taskbar/menubar positioning.
 * Only useful in Windows. In X-Windows the position of the origin 0,0 is already adjusted
 * to be after the taskbar/menubar.
 * \ingroup drvinfo */
IUP_SDK_API void iupdrvAddScreenOffset(int* x, int* y, int add);

/** Retrieve the default desktop bits per pixel.
 * \ingroup drvinfo */
IUP_SDK_API int iupdrvGetScreenDepth(void);

/** Retrieve the default desktop resolution in dpi (dots or pixels per inch).
 * \ingroup drvinfo */
IUP_SDK_API double iupdrvGetScreenDpi(void);

/** Returns the number of screen pixels in a logical unit of the default desktop (1 at 100%, 2 at 200%).
 * \ingroup drvinfo */
IUP_SDK_API double iupdrvGetScreenScale(void);

/** Returns the number of screen pixels in a layout unit, 1 when the layout is in screen pixels.
 * \ingroup drvinfo */
IUP_SDK_API double iupdrvGetDevicePixelRatio(void);

/** Returns a string with the system version number.
 * \ingroup drvinfo */
IUP_SDK_API char* iupdrvGetSystemVersion(void);

/** Returns a string with the system name.
 * \ingroup drvinfo */
IUP_SDK_API char* iupdrvGetSystemName(void);

/** Returns a string with the computer name.
 * \ingroup drvinfo */
IUP_SDK_API char* iupdrvGetComputerName(void);

/** Returns a string with the username.
 * \ingroup drvinfo */
IUP_SDK_API char* iupdrvGetUserName(void);

/** Returns the key state for Shift, Ctrl, Alt and sYs, in this order.
 * Left and right keys are considered.
 * Should declare "char key[5]".
 * Values could be space (" ") or "SCAY".
 * \ingroup drvinfo */
IUP_SDK_API void iupdrvGetKeyState(char* key);

/** Returns the state of the lock keys: Caps Lock, Num Lock and Scroll Lock.
 * In the format of 3 characters: "CNS". When off, the respective letter is replaced by a space " ".
 * The buffer must be at least 4 characters long.
 * \ingroup drvinfo */
IUP_SDK_API void iupdrvGetLockKeyState(char* key);

/** Returns the current position of the mouse cursor.
 * \ingroup drvinfo */
IUP_SDK_API void iupdrvGetCursorPos(int* x, int* y);

/** Returns the driver "Display" in UNIX and NULL in Windows.
 * Must be implemented somewhere else.
 * \ingroup drvinfo */
IUP_SDK_API void* iupdrvGetDisplay(void);

/** Returns the character encoding of the C runtime, like "UTF-8" or "CP1252".
 * \ingroup drvinfo */
IUP_SDK_API char* iupdrvLocaleInfo(void);

/** Returns the BCP 47 tag of the user's preferred UI language, like "en-US", or NULL.
 * \ingroup drvinfo */
IUP_SDK_API char* iupdrvLanguageInfo(void);

/** Returns the full path of the running executable, or NULL.
 * \ingroup drvinfo */
IUP_SDK_API char* iupdrvExeFileName(void);

/** Keeps the display and the system awake while \p keep is 1.
 * \ingroup drvinfo */
IUP_SDK_API void iupdrvSetKeepAwake(int keep);

/** Returns the full path to a configuration file for the given app name.
 * Creates necessary directories if they don't exist.
 * \ingroup drvinfo */
IUP_SDK_API int iupdrvGetPreferencePath(char* filename, const char* app_name, int use_system);

/** Directory kinds for \ref iupdrvGetUserDir. \ingroup drvinfo */
enum {
  IUP_USER_DIR_CACHE    = 0,
  IUP_USER_DIR_DATA     = 1,
  IUP_USER_DIR_CONFIG   = 2,
  IUP_USER_DIR_TEMP     = 3,
  IUP_USER_DIR_RESOURCE = 4
};

/** Writes the per-user standard directory for the requested kind into \p path
 * (NUL-terminated, no trailing separator). Returns 1 on success, 0 otherwise.
 * \ingroup drvinfo */
IUP_SDK_API int iupdrvGetUserDir(char* path, int size, int kind);

/** Changes the current directory.
* \ingroup drvinfo */
IUP_SDK_API int iupdrvSetCurrentDirectory(const char* dir);

/** Returns the current directory.
* \ingroup drvinfo */
IUP_SDK_API char* iupdrvGetCurrentDirectory(void);


#ifdef __cplusplus
}
#endif

#endif
