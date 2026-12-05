/** \file
 * \brief Canvas Control (not exported API)
 *
 * See Copyright Notice in "iup.h"
 */

#ifndef __IUP_CANVAS_H
#define __IUP_CANVAS_H

#ifdef __cplusplus
extern "C" {
#endif


/** \addtogroup drv
 * @{ */
IUP_SDK_API void iupdrvCanvasInitClass(Iclass* ic);

/** Starts (grab=1) or stops (grab=0) the keyboard grab of a focused canvas.
 * The driver reports the result with iupCanvasKeyboardGrabChanged.
 * \ingroup drv */
IUP_SDK_API void iupdrvCanvasKeyboardGrab(Ihandle* ih, int grab);

/** Starts the pointer grab of a focused canvas in the given mode ("CONFINE" or "LOCK"), or stops it when mode is NULL.
 * The driver reports the result with iupCanvasPointerGrabChanged.
 * \ingroup drv */
IUP_SDK_API void iupdrvCanvasPointerGrab(Ihandle* ih, const char* mode);
/** @} */

/** Called by the driver when the keyboard grab of the canvas is granted (1), refused or taken away (0). */
IUP_SDK_API void iupCanvasKeyboardGrabChanged(Ihandle* ih, int granted);

/** Returns non-zero when ih is a canvas whose keyboard grab is granted. */
IUP_SDK_API int iupCanvasKeyboardGrabActive(Ihandle* ih);

/** Called by the driver when the pointer grab of the canvas starts in a mode ("CONFINE" or "LOCK"), or ends or is refused (NULL). */
IUP_SDK_API void iupCanvasPointerGrabChanged(Ihandle* ih, const char* mode);

void iupCanvasCalcScrollIntPos(double min, double max, double page, double pos, int imin, int imax, int* ipage, int* ipos);
void iupCanvasCalcScrollRealPos(double min, double max, double* pos, int imin, int imax, int ipage, int* ipos);
char* iupCanvasGetPosXAttrib(Ihandle* ih);
char* iupCanvasGetPosYAttrib(Ihandle* ih);

#define IUP_SB_MIN 0
#define IUP_SB_MAX (INT_MAX-1)

/* this must match the iupCanvas public definition in "iup_stdcontrols.h" */
struct _IcontrolData
{
  int sb;    /* scrollbar configuration, valid only after map, use iupBaseGetScrollbar before map */
  double posx, posy;
  int inside_resize;
};


#ifdef __cplusplus
}
#endif

#endif
