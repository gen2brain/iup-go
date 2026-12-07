/** \file
 * \brief Standard Controls Class Initialization functions (not exported API)
 *
 * See Copyright Notice in "iup.h"
 *
 */

#ifndef __IUP_STDCONTROLS_H
#define __IUP_STDCONTROLS_H

#ifdef __cplusplus
extern "C" {
#endif


Iclass* iupDialogNewClass(void);
Iclass* iupMessageDlgNewClass(void);
Iclass* iupColorDlgNewClass(void);
Iclass* iupFontDlgNewClass(void);
Iclass* iupFileDlgNewClass(void);
Iclass* iupPrintDlgNewClass(void);
Iclass* iupShareDlgNewClass(void);
Iclass* iupProgressDlgNewClass(void);

Iclass* iupLabelNewClass(void);
Iclass* iupButtonNewClass(void);
Iclass* iupToggleNewClass(void);
Iclass* iupRadioNewClass(void);
Iclass* iupCanvasNewClass(void);
Iclass* iupFrameNewClass(void);
Iclass* iupProgressBarNewClass(void);
Iclass* iupTextNewClass(void);
Iclass* iupMultilineNewClass(void);
Iclass* iupValNewClass(void);
Iclass* iupScrollbarNewClass(void);
Iclass* iupTabsNewClass(void);
Iclass* iupSpinNewClass(void);
Iclass* iupSpinboxNewClass(void);
Iclass* iupListNewClass(void);
Iclass* iupTreeNewClass(void);
Iclass* iupLinkNewClass(void);
Iclass* iupSeparatorNewClass(void);
Iclass* iupDialNewClass(void);
Iclass* iupTerminalNewClass(void);
Iclass* iupColorbarNewClass(void);
Iclass* iupColorBrowserNewClass(void);
Iclass* iupSpaceNewClass(void);
Iclass* iupThreadNewClass(void);

Iclass* iupMenuNewClass(void);
Iclass* iupMenuItemNewClass(void);
Iclass* iupMenuSeparatorNewClass(void);
Iclass* iupSubmenuNewClass(void);

Iclass* iupFillNewClass(void);
Iclass* iupHboxNewClass(void);
Iclass* iupVboxNewClass(void);
Iclass* iupZboxNewClass(void);
Iclass* iupCboxNewClass(void);
Iclass* iupSboxNewClass(void);
Iclass* iupNormalizerNewClass(void);
Iclass* iupSplitNewClass(void);
Iclass* iupScrollBoxNewClass(void);
Iclass* iupGridBoxNewClass(void);
Iclass* iupExpanderNewClass(void);
Iclass* iupDetachBoxNewClass(void);
Iclass* iupBackgroundBoxNewClass(void);
Iclass* iupAnimatedLabelNewClass(void);
Iclass* iupCalendarNewClass(void);
Iclass* iupDatePickNewClass(void);
Iclass* iupParamBoxNewClass(void);
Iclass* iupParamNewClass(void);
Iclass* iupMultiBoxNewClass(void);
Iclass* iupTableNewClass(void);
Iclass* iupPopoverNewClass(void);

Iclass* iupTimerNewClass(void);
Iclass* iupFdWatchNewClass(void);
Iclass* iupTrayNewClass(void);
Iclass* iupNotifyNewClass(void);
Iclass* iupLocationNewClass(void);
Iclass* iupSensorNewClass(void);
Iclass* iupSecretNewClass(void);
Iclass* iupImageNewClass(void);
Iclass* iupImageRGBNewClass(void);
Iclass* iupImageRGBANewClass(void);
Iclass* iupUserNewClass(void);
Iclass* iupDrawPathNewClass(void);
Iclass* iupClipboardNewClass(void);

/*************************************************/

/** \addtogroup drv
 * @{ */
IUP_SDK_API void iupdrvMessageDlgInitClass(Iclass* ic);
IUP_SDK_API void iupdrvFontDlgInitClass(Iclass* ic);
IUP_SDK_API void iupdrvFileDlgInitClass(Iclass* ic);
IUP_SDK_API void iupdrvPrintDlgInitClass(Iclass* ic);
IUP_SDK_API void iupdrvShareDlgInitClass(Iclass* ic);
/** @} */

IUP_SDK_API const char* iupPrintDlgGetJobName(Ihandle* ih);
IUP_SDK_API int iupPrintDlgPaginate(Ihandle* ih, int width, int height);
IUP_SDK_API int iupPrintDlgDrawPage(Ihandle* ih, void* context, int page, int width, int height);
IUP_SDK_API int iupPrintDlgPageSelected(Ihandle* ih, int page);
IUP_SDK_API char* iupPrintDlgGetPageSvg(Ihandle* ih, int page, int width, int height);

typedef struct _IprintDlgDriver {
  void (*FillPrinters)(Ihandle* list);
  void (*FillPapers)(Ihandle* list, const char* printer);
  int (*Print)(Ihandle* ih, const char* printer, const char* filename, const char* paper, int landscape, int copies);
} IprintDlgDriver;

IUP_SDK_API void iupPrintDlgCustomInitClass(Iclass* ic, const IprintDlgDriver* driver);

/************************************************/

IUP_SDK_API Iclass* iupBackgroundBoxNewBaseClass(Iclass* ic_base);

/* Common definition of the canvas class */
typedef struct _iupCanvas {
  int sb;    /* scrollbar configuration, valid only after map, use iupBaseGetScrollbar before map */
  double posx, posy;
  int inside_resize;
} iupCanvas;

#ifdef __cplusplus
}
#endif

#endif
