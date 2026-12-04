/** \file
 * \brief global attributes environment (not exported API)
 *
 * See Copyright Notice in "iup.h"
 *
 */

#ifndef __IUP_GLOBALATTRIB_H
#define __IUP_GLOBALATTRIB_H

#ifdef __cplusplus
extern "C" {
#endif

/* called only in IupOpen and IupClose */
void iupGlobalAttribInit(void);
void iupGlobalSetFromEnv(int opened);
int iupGlobalIsEnvName(const char* name);
void iupGlobalAttribFinish(void);

IUP_SDK_API int iupGlobalIsPointer(const char* name);

/* The APPEARANCE global, one of IUP_APPEARANCE_*. */
IUP_SDK_API int iupGlobalGetAppearance(void);

IUP_SDK_API int iupGlobalIsDarkMode(void);

/* Seeds the palette for a forced appearance, for drivers with no native theme switch. */
IUP_SDK_API void iupGlobalSetAppearanceColors(int dark);

/* Drivers set it when they replace the toolkit palette with the one from iupGlobalSetAppearanceColors. */
IUP_SDK_API void iupGlobalSetPaletteForced(int forced);

/* Elements mapped while this is set get the global palette pushed at map. */
IUP_SDK_API int iupGlobalIsPaletteForced(void);

/* Drivers set it when their native controls follow a forced APPEARANCE by themselves. */
IUP_SDK_API void iupGlobalSetAppearanceNative(int native);

/* When set, the palette push skips the attributes whose default is the same as the system default. */
IUP_SDK_API int iupGlobalIsAppearanceNative(void);

/* Re-applies the global palette to every mapped element that did not set its own color. */
IUP_SDK_API void iupGlobalUpdateThemeColors(void);

/* Sets the QUITTING global, "YES" while a system quit request calls the CLOSE_CB of the dialogs. */
IUP_SDK_API void iupGlobalSetQuitting(int quitting);

/* Calls APPEARANCECHANGED_CB on every dialog, unless the palette and the dark mode are unchanged. */
IUP_SDK_API void iupGlobalNotifyThemeChanged(void);

IUP_SDK_API void iupGlobalKeepAwake(int acquire);

/* Records the current palette and dark mode as the baseline. */
IUP_SDK_API void iupGlobalSeedThemeState(void);

int iupGlobalDefaultColorChanged(const char* name);    /* check if user changed */
void iupGlobalSetDefaultColorAttrib(const char* name, int r, int g, int b);  /* internal change method */

int iupGetGlobalAttributes(char** names, int n);

/* Other functions declared in <iup.h> and implemented here.
IupSetGlobal
IupStoreGlobal
IupGetGlobal
*/

#ifdef __cplusplus
}
#endif

#endif
