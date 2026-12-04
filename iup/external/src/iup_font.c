/** \file
 * \brief Font mapping
 *
 * See Copyright Notice in "iup.h"
 */

#include <stdlib.h>
#include <string.h>
#include <stdio.h>

#include "iup.h"

#include "iup_str.h"
#include "iup_drvfont.h"
#include "iup_attrib.h"
#include "iup_class.h"
#include "iup_object.h"


#ifdef _WIN32
#define iupStrtokR strtok_s
#else
#define iupStrtokR strtok_r
#endif


typedef struct _IfontNameMap {
  const char* pango;
  const char* x;
  const char* win;
  const char* mac;     /* iOS shares Mac column; both ship the same family names */
  const char* android; /* Typeface.create only knows monospace/serif/sans-serif */
} IfontNameMap;

#define IFONT_NAME_MAP_SIZE 7

static IfontNameMap ifont_name_map[IFONT_NAME_MAP_SIZE] = {
/*  pango        X11                      Windows                Mac                 Android       */
  {"sans",      "helvetica",              "arial",               "Helvetica Neue",   "sans-serif"},
  {NULL,        "new century schoolbook", "century schoolbook",  "BiauKai",          "serif"},      /* Century Schoolbook is private on Mac; BiauKai substitute. */
  {"monospace", "courier",                "courier new",         "Courier New",      "monospace"},
  {NULL,        "lucida",                 "lucida sans unicode", "Lucida Grande",    "sans-serif"},
  {NULL,        "lucidabright",           "lucida bright",       "Lucida Grande",    "serif"},
  {NULL,        "lucidatypewriter",       "lucida console",      "Menlo",            "monospace"},
  {"serif",     "times",                  "times new roman",     "Times New Roman",  "serif"}
};

const char* iupFontGetPangoName(const char* typeface)
{
  int i;
  if (!typeface)
    return NULL;
  for (i=0; i<IFONT_NAME_MAP_SIZE; i++)
  {
    if (iupStrEqualNoCase(ifont_name_map[i].win, typeface))
      return ifont_name_map[i].pango;
    if (iupStrEqualNoCase(ifont_name_map[i].x, typeface))
      return ifont_name_map[i].pango;
    if (iupStrEqualNoCase(ifont_name_map[i].mac, typeface))
      return ifont_name_map[i].pango;
  }

  return NULL;
}

const char* iupFontGetWinName(const char* typeface)
{
  int i;
  if (!typeface)
    return NULL;
  for (i=0; i<IFONT_NAME_MAP_SIZE; i++)
  {
    if (iupStrEqualNoCase(ifont_name_map[i].pango, typeface))
      return ifont_name_map[i].win;
    if (iupStrEqualNoCase(ifont_name_map[i].x, typeface))
      return ifont_name_map[i].win;
    if (iupStrEqualNoCase(ifont_name_map[i].mac, typeface))
      return ifont_name_map[i].win;
  }

  return NULL;
}

const char* iupFontGetXName(const char* typeface)
{
  int i;
  if (!typeface)
    return NULL;
  for (i=0; i<IFONT_NAME_MAP_SIZE; i++)
  {
    if (iupStrEqualNoCase(ifont_name_map[i].win, typeface))
      return ifont_name_map[i].x;
    if (iupStrEqualNoCase(ifont_name_map[i].pango, typeface))
      return ifont_name_map[i].x;
    if (iupStrEqualNoCase(ifont_name_map[i].mac, typeface))
      return ifont_name_map[i].x;
  }

  return NULL;
}

const char* iupFontGetMacName(const char* typeface)
{
  int i;
  if (!typeface)
    return NULL;
  for (i=0; i<IFONT_NAME_MAP_SIZE; i++)
  {
    if (iupStrEqualNoCase(ifont_name_map[i].win, typeface))
      return ifont_name_map[i].mac;
    if (iupStrEqualNoCase(ifont_name_map[i].pango, typeface))
      return ifont_name_map[i].mac;
  if (iupStrEqualNoCase(ifont_name_map[i].x, typeface))
      return ifont_name_map[i].mac;
  }

  return NULL;
}

const char* iupFontGetAndroidName(const char* typeface)
{
  int i;
  if (!typeface)
    return NULL;
  for (i=0; i<IFONT_NAME_MAP_SIZE; i++)
  {
    if (iupStrEqualNoCase(ifont_name_map[i].pango, typeface))
      return ifont_name_map[i].android;
    if (iupStrEqualNoCase(ifont_name_map[i].x, typeface))
      return ifont_name_map[i].android;
    if (iupStrEqualNoCase(ifont_name_map[i].win, typeface))
      return ifont_name_map[i].android;
    if (iupStrEqualNoCase(ifont_name_map[i].mac, typeface))
      return ifont_name_map[i].android;
  }

  return NULL;
}

IUP_SDK_API int iupFontGetFamilyFlagsByMeasure(const char* family)
{
  char font[256];
  int wide = 0, narrow = 0, h = 0;

  if (!family || !family[0])
    return 0;

  snprintf(font, sizeof(font), "%s, 12", family);
  iupdrvFontGetTextSize(font, "W", 1, &wide, &h);
  iupdrvFontGetTextSize(font, "i", 1, &narrow, &h);

  return (wide > 0 && wide == narrow) ? IUP_FONTFAMILY_MONOSPACE : 0;
}

IUP_SDK_API char* iupGetFontValue(Ihandle* ih)
{
  char* value = iupAttribGetStr(ih, "FONT");

  /* compensate the fact that FONT in IupMatrix is used with Id2 (lin,col) and does NOT have a default value. */
  if (!value && ih->iclass->nativetype == IUP_TYPECANVAS)
  {
    value = iupAttribGetInherit(ih, "FONT");
    if (!value)
      return IupGetGlobal("DEFAULTFONT");
  }

  return value;
}

void iupUpdateFontAttrib(Ihandle* ih)
{
  iupAttribSetClassObject(ih, "FONT", iupGetFontValue(ih));
}

static int iFontSizeCacheGet(Ihandle* ih, const char* prefix, const char* font, const char* str, int markup, int charwidth, int charheight, int* width, int* height)
{
  char name[64];
  char* last_font;
  char* last_str;
  char* last_value;
  int last_markup, last_charwidth, last_charheight;

  snprintf(name, sizeof(name), "%s_FONT", prefix);
  last_font = iupAttribGet(ih, name);
  snprintf(name, sizeof(name), "%s_STR", prefix);
  last_str = iupAttribGet(ih, name);
  snprintf(name, sizeof(name), "%s_VALUE", prefix);
  last_value = iupAttribGet(ih, name);

  return last_font && last_str && last_value &&
         sscanf(last_value, "%d %d %d %d %d", &last_markup, &last_charwidth, &last_charheight, width, height) == 5 &&
         last_markup == markup && last_charwidth == charwidth && last_charheight == charheight &&
         iupStrEqual(font, last_font) && iupStrEqual(str, last_str);
}

static void iFontSizeCacheSet(Ihandle* ih, const char* prefix, const char* font, const char* str, int markup, int charwidth, int charheight, int width, int height)
{
  char name[64];
  snprintf(name, sizeof(name), "%s_FONT", prefix);
  iupAttribSetStr(ih, name, font);
  snprintf(name, sizeof(name), "%s_STR", prefix);
  iupAttribSetStr(ih, name, str);
  snprintf(name, sizeof(name), "%s_VALUE", prefix);
  iupAttribSetStrf(ih, name, "%d %d %d %d %d", markup, charwidth, charheight, width, height);
}

IUP_SDK_API void iupFontGetMultiLineStringSize(Ihandle* ih, const char* str, int* w, int* h)
{
  char* font = iupGetFontValue(ih);
  int markup = iupAttribGetBoolean(ih, "MARKUP");
  int width, height, charwidth = 0, charheight = 0;

  if (str && font)
  {
    iupdrvFontGetCharSize(ih, &charwidth, &charheight);
    if (iFontSizeCacheGet(ih, "_IUPFONT_SIZE", font, str, markup, charwidth, charheight, &width, &height))
    {
      if (w) *w = width;
      if (h) *h = height;
      return;
    }
  }

  iupdrvFontGetMultiLineStringSize(ih, str, &width, &height);
  if (w) *w = width;
  if (h) *h = height;

  if (str && font)
    iFontSizeCacheSet(ih, "_IUPFONT_SIZE", font, str, markup, charwidth, charheight, width, height);
}

IUP_SDK_API int iupFontGetStringWidth(Ihandle* ih, const char* str)
{
  char* font = iupGetFontValue(ih);
  int markup = iupAttribGetBoolean(ih, "MARKUP");
  int width, height = 0, charwidth = 0, charheight = 0;

  if (str && font)
  {
    iupdrvFontGetCharSize(ih, &charwidth, &charheight);
    if (iFontSizeCacheGet(ih, "_IUPFONT_WIDTH", font, str, markup, charwidth, charheight, &width, &height))
      return width;
  }

  width = iupdrvFontGetStringWidth(ih, str);

  if (str && font)
    iFontSizeCacheSet(ih, "_IUPFONT_WIDTH", font, str, markup, charwidth, charheight, width, height);

  return width;
}

#define IFONT_ZEROS_MAX 20
#define IFONT_ZEROS_CACHE 32

typedef struct _IfontZeros
{
  char* font;
  int charwidth, charheight;
  int width[IFONT_ZEROS_MAX + 1];
} IfontZeros;

static IfontZeros ifont_zeros[IFONT_ZEROS_CACHE];
static int ifont_zeros_count = 0;

void iupFontFinish(void)
{
  int i;
  for (i = 0; i < ifont_zeros_count; i++)
    free(ifont_zeros[i].font);
  ifont_zeros_count = 0;
}

IUP_SDK_API int iupFontGetZerosWidth(Ihandle* ih, int count)
{
  static const char zeros[IFONT_ZEROS_MAX + 1] = "00000000000000000000";
  char* font = iupGetFontValue(ih);
  int charwidth = 0, charheight = 0, i;
  IfontZeros* entry = NULL;

  if (count < 1)
    return 0;
  if (count > IFONT_ZEROS_MAX)
    count = IFONT_ZEROS_MAX;

  if (!font)
    return iupdrvFontGetStringWidth(ih, zeros + IFONT_ZEROS_MAX - count);

  iupdrvFontGetCharSize(ih, &charwidth, &charheight);

  for (i = 0; i < ifont_zeros_count; i++)
  {
    if (ifont_zeros[i].charwidth == charwidth && ifont_zeros[i].charheight == charheight && iupStrEqual(ifont_zeros[i].font, font))
    {
      entry = &ifont_zeros[i];
      break;
    }
  }

  if (!entry)
  {
    if (ifont_zeros_count == IFONT_ZEROS_CACHE)
      iupFontFinish();

    entry = &ifont_zeros[ifont_zeros_count++];
    memset(entry, 0, sizeof(IfontZeros));
    entry->font = iupStrDup(font);
    entry->charwidth = charwidth;
    entry->charheight = charheight;
  }

  if (!entry->width[count])
    entry->width[count] = iupdrvFontGetStringWidth(ih, zeros + IFONT_ZEROS_MAX - count);

  return entry->width[count];
}

IUP_SDK_API int iupGetFontInfo(const char* font, char* typeface, int typeface_size, int* size, int* is_bold, int* is_italic, int* is_underline, int* is_strikeout)
{
  *size = 0;
  *is_bold = 0;
  *is_italic = 0;
  *is_underline = 0;
  *is_strikeout = 0;
  *typeface = 0;

  /* parse the old Windows format first */
  if (!iupFontParseWin(font, typeface, typeface_size, size, is_bold, is_italic, is_underline, is_strikeout))
  {
    if (!iupFontParseX(font, typeface, typeface_size, size, is_bold, is_italic, is_underline, is_strikeout))
    {
      if (!iupFontParsePango(font, typeface, typeface_size, size, is_bold, is_italic, is_underline, is_strikeout))
        return 0;
    }
  }

  return 1;
}

IUP_SDK_API char* iupGetFontFaceAttrib(Ihandle* ih)
{
  int size = 0;
  int is_bold = 0,
    is_italic = 0,
    is_underline = 0,
    is_strikeout = 0;
  char typeface[1024];
  char* font;

  font = iupGetFontValue(ih);

  if (!iupGetFontInfo(font, typeface, sizeof(typeface), &size, &is_bold, &is_italic, &is_underline, &is_strikeout))
    return NULL;

  return iupStrReturnStr(typeface);
}

IUP_SDK_API int iupSetFontFaceAttrib(Ihandle* ih, const char* value)
{
  int size = 0;
  int is_bold = 0,
    is_italic = 0,
    is_underline = 0,
    is_strikeout = 0;
  char typeface[1024];
  char* font;

  if (!value)
    return 0;

  font = iupGetFontValue(ih);

  if (!iupGetFontInfo(font, typeface, sizeof(typeface), &size, &is_bold, &is_italic, &is_underline, &is_strikeout))
    return 0;

  IupSetfAttribute(ih, "FONT", "%s, %s%s%s%s%d", value, is_bold ? "Bold " : "", is_italic ? "Italic " : "", is_underline ? "Underline " : "", is_strikeout ? "Strikeout " : "", size);
  return 0;
}

IUP_SDK_API char* iupGetFontSizeAttrib(Ihandle* ih)
{
  int size = 0;
  int is_bold = 0,
    is_italic = 0,
    is_underline = 0,
    is_strikeout = 0;
  char typeface[1024];
  char* font;

  font = iupGetFontValue(ih);

  if (!iupGetFontInfo(font, typeface, sizeof(typeface), &size, &is_bold, &is_italic, &is_underline, &is_strikeout))
    return NULL;

  return iupStrReturnInt(size);
}

IUP_SDK_API int iupSetFontSizeAttrib(Ihandle* ih, const char* value)
{
  int size = 0;
  int is_bold = 0,
    is_italic = 0,
    is_underline = 0,
    is_strikeout = 0;
  char typeface[1024];
  char* font;

  if (!value)
    return 0;

  font = iupGetFontValue(ih);

  if (!iupGetFontInfo(font, typeface, sizeof(typeface), &size, &is_bold, &is_italic, &is_underline, &is_strikeout))
    return 0;

  IupSetfAttribute(ih, "FONT", "%s, %s%s%s%s%s", typeface, is_bold?"Bold ":"", is_italic?"Italic ":"", is_underline?"Underline ":"", is_strikeout?"Strikeout ":"", value);
  return 0;
}

IUP_SDK_API char* iupGetFontStyleAttrib(Ihandle* ih)
{
  int size = 0;
  int is_bold = 0,
    is_italic = 0,
    is_underline = 0,
    is_strikeout = 0;
  char typeface[1024];
  char* font = iupGetFontValue(ih);
  char* style;
  int len;

  if (!iupGetFontInfo(font, typeface, sizeof(typeface), &size, &is_bold, &is_italic, &is_underline, &is_strikeout))
    return NULL;

  style = iupStrReturnStrf("%s%s%s%s", is_bold ? "Bold " : "", is_italic ? "Italic " : "", is_underline ? "Underline " : "", is_strikeout ? "Strikeout " : "");
  len = (int)strlen(style);
  if (len > 0 && style[len - 1] == ' ')
    style[len - 1] = 0;
  return style;
}

IUP_SDK_API int iupSetFontStyleAttrib(Ihandle* ih, const char* value)
{
  int size = 0;
  int is_bold = 0,
    is_italic = 0,
    is_underline = 0,
    is_strikeout = 0;
  char typeface[1024];
  char* font;

  if (!value)
    return 0;

  font = iupGetFontValue(ih);

  if (!iupGetFontInfo(font, typeface, sizeof(typeface), &size, &is_bold, &is_italic, &is_underline, &is_strikeout))
    return 0;

  IupSetfAttribute(ih, "FONT", "%s, %s%s%d", typeface, value, value[0] ? " " : "", size);

  return 0;
}

/**************************************************************************************/

char* iupGetDefaultFontFaceGlobalAttrib(void)
{
  int size = 0;
  int is_bold = 0,
    is_italic = 0,
    is_underline = 0,
    is_strikeout = 0;
  char typeface[1024];

  char* font = IupGetGlobal("DEFAULTFONT");

  if (!iupGetFontInfo(font, typeface, sizeof(typeface), &size, &is_bold, &is_italic, &is_underline, &is_strikeout))
    return NULL;

  return iupStrReturnStr(typeface);
}

int iupSetDefaultFontFaceGlobalAttrib(const char* value)
{
  int size = 0;
  int is_bold = 0,
    is_italic = 0,
    is_underline = 0,
    is_strikeout = 0;
  char typeface[1024];
  char* font;

  if (!value)
    return 0;

  font = IupGetGlobal("DEFAULTFONT");

  if (!iupGetFontInfo(font, typeface, sizeof(typeface), &size, &is_bold, &is_italic, &is_underline, &is_strikeout))
    return 0;

  IupSetfAttribute(NULL, "DEFAULTFONT", "%s, %s%s%s%s%d", value, is_bold ? "Bold " : "", is_italic ? "Italic " : "", is_underline ? "Underline " : "", is_strikeout ? "Strikeout " : "", size);

  return 0;
}

char* iupGetDefaultFontStyleGlobalAttrib(void)
{
  int size = 0;
  int is_bold = 0,
    is_italic = 0,
    is_underline = 0,
    is_strikeout = 0;
  char typeface[1024];

  char* font = IupGetGlobal("DEFAULTFONT");
  char* style;
  int len;

  if (!iupGetFontInfo(font, typeface, sizeof(typeface), &size, &is_bold, &is_italic, &is_underline, &is_strikeout))
    return NULL;

  style = iupStrReturnStrf("%s%s%s%s", is_bold ? "Bold " : "", is_italic ? "Italic " : "", is_underline ? "Underline " : "", is_strikeout ? "Strikeout " : "");
  len = (int)strlen(style);
  if (len > 0 && style[len - 1] == ' ')
    style[len - 1] = 0;
  return style;
}

int iupSetDefaultFontStyleGlobalAttrib(const char* value)
{
  int size = 0;
  int is_bold = 0,
    is_italic = 0,
    is_underline = 0,
    is_strikeout = 0;
  char typeface[1024];
  char* font;

  if (!value)
    return 0;

  font = IupGetGlobal("DEFAULTFONT");

  if (!iupGetFontInfo(font, typeface, sizeof(typeface), &size, &is_bold, &is_italic, &is_underline, &is_strikeout))
    return 0;

  IupSetfAttribute(NULL, "DEFAULTFONT", "%s, %s%s%d", typeface, value, value[0] ? " " : "", size);

  return 0;
}

void iupSetDefaultFontSizeGlobalAttrib(const char* value)
{
  int size = 0;
  int is_bold = 0,
    is_italic = 0,
    is_underline = 0,
    is_strikeout = 0;
  char typeface[1024];
  char* font;

  if (!value)
    return;

  font = IupGetGlobal("DEFAULTFONT");

  if (!iupGetFontInfo(font, typeface, sizeof(typeface), &size, &is_bold, &is_italic, &is_underline, &is_strikeout))
    return;

  IupSetfAttribute(NULL, "DEFAULTFONT", "%s, %s%s%s%s%s", typeface, is_bold?"Bold ":"", is_italic?"Italic ":"", is_underline?"Underline ":"", is_strikeout?"Strikeout ":"", value);
}

char* iupGetDefaultFontSizeGlobalAttrib(void)
{
  int size = 0;
  int is_bold = 0,
    is_italic = 0,
    is_underline = 0,
    is_strikeout = 0;
  char typeface[1024];

  char* font = IupGetGlobal("DEFAULTFONT");

  if (!iupGetFontInfo(font, typeface, sizeof(typeface), &size, &is_bold, &is_italic, &is_underline, &is_strikeout))
    return NULL;

  return iupStrReturnInt(size);
}

/**************************************************************/
/* Native Font Format, compatible with Pango Font Description */
/**************************************************************/

/*
The string contains the font name, the style and the size.
Style can be a free combination of some names separated by spaces.
Font name can be a list of font family names separated by comma.
*/

enum {                          /* style */
 FONT_PLAIN  = 0,
 FONT_BOLD   = 1,
 FONT_ITALIC = 2,
 FONT_UNDERLINE = 4,
 FONT_STRIKEOUT = 8
};

static int iFontFindStyleName(const char* name, int len, int* style)
{
#define STYLE_NUM_NAMES 21
  static struct { const char* name; int style; } style_names[STYLE_NUM_NAMES] = {
    {"Normal",         0},
    {"Oblique",        FONT_ITALIC},
    {"Italic",         FONT_ITALIC},
    {"Small-Caps",     0},
    {"Ultra-Light",    0},
    {"Light",          0},
    {"Medium",         0},
    {"Semi-Bold",      FONT_BOLD},
    {"Bold",           FONT_BOLD},
    {"Ultra-Bold",     FONT_BOLD},
    {"Heavy",          0},
    {"Ultra-Condensed",0},
    {"Extra-Condensed",0},
    {"Condensed",      0},
    {"Semi-Condensed", 0},
    {"Semi-Expanded",  0},
    {"Expanded",       0},
    {"Extra-Expanded", 0},
    {"Ultra-Expanded", 0},
    {"Underline", FONT_UNDERLINE},
    {"Strikeout", FONT_STRIKEOUT}
  };

  int i;
  for (i = 0; i < STYLE_NUM_NAMES; i++)
  {
    if (strlen(style_names[i].name) == (size_t)len &&
        iupStrEqualNoCasePartial(name, style_names[i].name))
    {
      *style = style_names[i].style;
      return 1;
    }
  }

  return 0;
}

#define is_style_sep(_x) ((_x) == ' ' || (_x) == ',' || (_x) == '_')

static const char * iFontGetStyleWord(const char* str, const char* last, int* wordlen)
{
  const char* result;

  while (last > str && is_style_sep(*(last - 1)))
    last--;

  result = last;
  while (result > str && !is_style_sep(*(result - 1)))
    result--;

  *wordlen = (int)(last - result);

  return result;
}

IUP_SDK_API int iupFontParsePango(const char* value, char* typeface, int typeface_size, int* size, int* bold, int* italic, int* underline, int* strikeout)
{
  const char* p, *last;
  int len, wordlen, style;

  if (value[0] == '-')  /* X font, abort */
    return 0;

  len = (int)strlen(value);
  last = value + len;
  p = iFontGetStyleWord(value, last, &wordlen);

  /* Look for a size at the end of the string */
  if (wordlen != 0)
  {
    int new_size = 0;
    iupStrToInt(p, &new_size);
    if (new_size != 0)
    {
      *size = new_size;
      last = p;
    }
  }

  /* Now parse style words */
  style = 0;
  p = iFontGetStyleWord(value, last, &wordlen);
  while (wordlen != 0)
  {
    int new_style = 0;

    if (!iFontFindStyleName(p, wordlen, &new_style))
      break;
    else
    {
      style |= new_style;

      last = p;
      p = iFontGetStyleWord(value, last, &wordlen);
    }
  }

  *bold = 0;
  *italic = 0;
  *underline = 0;
  *strikeout = 0;

  if (style&FONT_BOLD)
    *bold = 1;
  if (style&FONT_ITALIC)
    *italic = 1;
  if (style&FONT_UNDERLINE)
    *underline = 1;
  if (style&FONT_STRIKEOUT)
    *strikeout = 1;

  /* Remainder is font family list. */

  /* Trim off trailing separators */
  while (last > value && is_style_sep(*(last - 1)))
    last--;

  /* Trim off leading separators */
  while (last > value && is_style_sep(*value))
    value++;

  if (value != last)
  {
    len = (int)(last - value);
    if (len > typeface_size - 1) len = typeface_size - 1;
    strncpy(typeface, value, len);
    typeface[len] = 0;
    return 1;
  }
  else
    return 0;
}

IUP_SDK_API int iupFontParseWin(const char* value, char* typeface, int typeface_size, int* size, int* bold, int* italic, int* underline, int* strikeout)
{
  int c;

  if (value[0] == '-')  /* X font, abort */
    return 0;

  if (strstr(value, ":") == NULL)  /* check for the first separator */
    return 0;

  if (value[0] == ':')  /* check for NO typeface */
    value++;       /* skip separator */
  else
  {
    c = (int)strcspn(value, ":");      /* extract typeface */
    if (c == 0) return 0;
    if (c > typeface_size - 1) c = typeface_size - 1;
    strncpy(typeface, value, c);
    typeface[c] = '\0';
    value += c+1;  /* skip typeface and separator */
  }

  if (strstr(value, ":") == NULL)  /* check for the second separator */
    return 0;

  /* init style to none */
  *bold = 0;
  *italic = 0;
  *underline = 0;
  *strikeout = 0;

  if (value[0] == ':')  /* check for NO style list */
    value++;       /* skip separator */
  else
  {
    while (strlen(value))
    {
      char style[30];
      int copy_len;

      c = (int)strcspn(value, ":,");
      if (c == 0)
        break;

      copy_len = c > 29 ? 29 : c;
      strncpy(style, value, copy_len);
      style[copy_len] = '\0';

      if(iupStrEqual(style, "BOLD"))
        *bold = 1;
      else if(iupStrEqual(style,"ITALIC"))
        *italic = 1;
      else if(iupStrEqual(style,"UNDERLINE"))
        *underline = 1;
      else if(iupStrEqual(style,"STRIKEOUT"))
        *strikeout = 1;

      value += c; /* skip only the style */

      if(value[0] == ':')  /* end of style list */
      {
        value++;
        break;
      }

      value++;   /* skip separator */
    }
  }

  /* extract size in points */
  if (!iupStrToInt(value, size))
    return 0;

  if (*size == 0)
    return 0;

  return 1;
}

IUP_SDK_API int iupFontParseX(const char* value, char* typeface, int typeface_size, int* size, int* bold, int* italic, int* underline, int* strikeout)
{
  char style1[30], style2[30];
  char* token;
  char* save;
  char xfont[1024];

  if (value[0] != '-')
    return 0;

  iupStrCopyN(xfont, sizeof(xfont), value+1);  /* skip first '-' */

  *bold = 0;
  *italic = 0;
  *underline = 0;
  *strikeout = 0;

  /* fndry */
  token = iupStrtokR(xfont, "-", &save);
  if (!token) return 0;

  /* fmly */
  token = iupStrtokR(NULL, "-", &save);
  if (!token) return 0;
  iupStrCopyN(typeface, typeface_size, token);

  /* wght */
  token = iupStrtokR(NULL, "-", &save);
  if (!token) return 0;
  iupStrCopyN(style1, sizeof(style1), token);
  if (strstr("bold", style1))
    *bold = 1;

  /* slant */
  token = iupStrtokR(NULL, "-", &save);
  if (!token) return 0;
  iupStrCopyN(style2, sizeof(style2), token);
  if (*style2 == 'i' || *style2 == 'o')
    *italic = 1;

  /* sWdth */
  token = iupStrtokR(NULL, "-", &save);
  if (!token) return 0;
  /* adstyl */
  token = iupStrtokR(NULL, "-", &save);
  if (!token) return 0;

  /* pxlsz */
  token = iupStrtokR(NULL, "-", &save);
  if (!token) return 0;
  { int tmp = 0; iupStrToInt(token, &tmp); *size = -tmp; } /* size in pixels */

  if (*size < 0)
    return 1;

  /* ptSz */
  token = iupStrtokR(NULL, "-", &save);
  if (!token) return 0;
  { int tmp = 0; iupStrToInt(token, &tmp); *size = tmp/10; } /* size in deci-points */

  if (*size > 0)
    return 1;

  return 0;
}
