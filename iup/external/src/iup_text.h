/** \file
 * \brief Text Control (not exported API)
 *
 * See Copyright Notice in "iup.h"
 */

#ifndef __IUP_TEXT_H
#define __IUP_TEXT_H

#ifdef __cplusplus
extern "C" {
#endif

/** \defgroup drvtext Driver Text Interface
 * \ingroup drv
 * @{ */
IUP_SDK_API void iupdrvTextInitClass(Iclass* ic);
IUP_SDK_API void iupdrvTextAddBorders(Ihandle* ih, int* w, int* h);
IUP_SDK_API void iupdrvTextAddExtraPadding(Ihandle* ih, int* w, int* h);
IUP_SDK_API void iupdrvTextAddSpin(Ihandle* ih, int* w, int h);
IUP_SDK_API void* iupdrvTextAddFormatTagStartBulk(Ihandle* ih);
IUP_SDK_API void iupdrvTextAddFormatTagStopBulk(Ihandle* ih, void* state);
IUP_SDK_API void iupdrvTextAddFormatTag(Ihandle* ih, Ihandle* formattag, int bulk);
IUP_SDK_API int iupdrvTextGetFormatTags(Ihandle* ih, Ihandle* bulk_tag);
/** Converts line/col to char position. */
IUP_SDK_API void iupdrvTextConvertLinColToPos(Ihandle* ih, int lin, int col, int* pos);
/** Converts char position to line/col. */
IUP_SDK_API void iupdrvTextConvertPosToLinCol(Ihandle* ih, int pos, int* lin, int* col);

/** Scrolls so the line of the character position pos (0 based) is at the top of the view. */
IUP_SDK_API void iupdrvTextScrollToTop(Ihandle* ih, int pos);

/** Opens a link of a formatted text: a "#name" link scrolls to the heading anchor, other links go to IupHelp. */
IUP_SDK_API void iupTextOpenLink(Ihandle* ih, const char* url);
/** @} */

/* Used by List and Text, implemented in Text */
int iupEditCallActionCb(Ihandle* ih, IFnis cb, const char* insert_value, int start, int end, void* mask, int nc, int remove_dir, int utf8);
int iupEditCheckNewValue(Ihandle* ih, IFnis cb, const char* new_value, void* mask, int nc, int utf8);
int iupEditCheckNewValueKey(Ihandle* ih, IFnis cb, int key, const char* new_value, void* mask, int nc, int utf8);

void iupTextUpdateFormatTags(Ihandle* ih);

char* iupTextGetPaddingAttrib(Ihandle* ih);
char* iupTextGetNCAttrib(Ihandle* ih);
int iupTextSetFormattingAttrib(Ihandle* ih, const char* value);
char* iupTextGetFormattingAttrib(Ihandle* ih);
int iupTextSetAddFormatTagAttrib(Ihandle* ih, const char* value);
int iupTextSetAddFormatTagHandleAttrib(Ihandle* ih, const char* value);

struct _IcontrolData
{
  int is_multiline,
      has_formatting,
      append_newline,
      append_scroll,
      disable_callbacks,
      nc,
      sb,                           /* scrollbar configuration, can be changed only before map */
      horiz_padding, vert_padding,  /* button margin */
      last_caret_pos;
  Iarray* formattags;
  Imask* mask;
};


#ifdef __cplusplus
}
#endif

#endif
