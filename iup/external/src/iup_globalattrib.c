/** \file
 * \brief global attributes environment
 *
 * See Copyright Notice in "iup.h"
 */

#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>

#include "iup.h"
#include "iupcbs.h"

#include "iup_hashtable.h"
#include "iup_globalattrib.h"
#include "iup_globalreg.h"
#include "iup_class.h"
#include "iup_drv.h"
#include "iup_drvfont.h"
#include "iup_drvinfo.h"
#include "iup_assert.h"
#include "iup_str.h"
#include "iup_strmessage.h"
#include "iup_attrib.h"
#include "iup_dlglist.h"
#include "iup_object.h"
#include "iup_key.h"


static Itable* iglobal_table = NULL;
static int iglobal_appearance = IUP_APPEARANCE_SYSTEM;
static int iglobal_keepawake = 0;
static int iglobal_keepawake_count = 0;
static int iglobal_appearance_applying = 0;
static int iglobal_palette_forced = 0;
static int iglobal_appearance_native = 0;
static char iglobal_theme_state[256] = "";

static const char* iglobal_env_names[] = { "APPEARANCE", "EFLACCEL", "EFLTHEME", "FLTKTHEME", "GNUSTEPTHEME", "HELPAPP", NULL };

static const char* iGlobalGetEnv(const char* name)
{
  int i;
  for (i = 0; iglobal_env_names[i]; i++)
  {
    if (iupStrEqual(name, iglobal_env_names[i]))
    {
      char env_name[64];
      const char* value;
      snprintf(env_name, sizeof(env_name), "IUP_%s", name);
      value = getenv(env_name);
      return (value && value[0]) ? value : NULL;
    }
  }
  return NULL;
}

int iupGlobalIsEnvName(const char* name)
{
  int i;
  for (i = 0; iglobal_env_names[i]; i++)
  {
    if (iupStrEqual(name, iglobal_env_names[i]))
      return 1;
  }
  return 0;
}

void iupGlobalSetFromEnv(int opened)
{
  int i;
  for (i = 0; iglobal_env_names[i]; i++)
  {
    const char* value = iGlobalGetEnv(iglobal_env_names[i]);
    int before_open = iupStrEqual(iglobal_env_names[i], "APPEARANCE");
    if (value && before_open != opened)
      IupStoreGlobal(iglobal_env_names[i], value);
  }
}

void iupGlobalAttribInit(void)
{
  iglobal_table = iupTableCreate(IUPTABLE_STRINGINDEXED);
}

IUP_SDK_API void iupGlobalKeepAwake(int acquire)
{
  if (acquire)
  {
    if (iglobal_keepawake_count++ == 0)
      iupdrvSetKeepAwake(1);
  }
  else if (iglobal_keepawake_count > 0 && --iglobal_keepawake_count == 0)
    iupdrvSetKeepAwake(0);
}

void iupGlobalAttribFinish(void)
{
  iglobal_keepawake_count = 0;
  iglobal_keepawake = 0;

  iupTableDestroy(iglobal_table);
  iglobal_table = NULL;
  iglobal_appearance = IUP_APPEARANCE_SYSTEM;
  iglobal_palette_forced = 0;
  iglobal_appearance_native = 0;
  iglobal_theme_state[0] = 0;
}

static void iGlobalUpdateThemeTree(Ihandle* ih)
{
  Ihandle* child;

  if (ih->handle)
    iupClassObjectUpdateGlobalDefaults(ih);

  for (child = ih->firstchild; child; child = child->brother)
    iGlobalUpdateThemeTree(child);
}

static void iGlobalThemeState(char* state, int size)
{
  static const char* names[] = {"DLGBGCOLOR", "DLGFGCOLOR", "TXTBGCOLOR", "TXTFGCOLOR",
                                "MENUBGCOLOR", "MENUFGCOLOR", "LINKFGCOLOR", "ACCENTCOLOR"};
  int i, count = sizeof(names)/sizeof(names[0]);
  int len = snprintf(state, size, "%d", iupGlobalIsDarkMode());

  for (i = 0; i < count && len < size; i++)
  {
    char* color = IupGetGlobal(names[i]);
    len += snprintf(state + len, size - len, "|%s", color ? color : "");
  }
}

IUP_SDK_API void iupGlobalSeedThemeState(void)
{
  iGlobalThemeState(iglobal_theme_state, sizeof(iglobal_theme_state));
}

IUP_SDK_API void iupGlobalNotifyThemeChanged(void)
{
  char state[256];
  int dark;
  Ihandle* dialog;

  if (iglobal_appearance_applying)
    return;

  iGlobalThemeState(state, sizeof(state));
  if (iupStrEqual(state, iglobal_theme_state))
    return;
  iupStrCopyN(iglobal_theme_state, sizeof(iglobal_theme_state), state);

  dark = iupGlobalIsDarkMode();
  dialog = iupDlgListFirst();
  while (dialog)
  {
    IFni cb = (IFni)IupGetCallback(dialog, "APPEARANCECHANGED_CB");
    if (cb && cb(dialog, dark) == IUP_CLOSE)
      IupExitLoop();
    dialog = iupDlgListNext();
  }
}

static int iglobal_quitting = 0;

IUP_SDK_API void iupGlobalSetQuitting(int quitting)
{
  iglobal_quitting = quitting;
}

IUP_SDK_API void iupGlobalUpdateThemeColors(void)
{
  Ihandle* dialog = iupDlgListFirst();
  while (dialog)
  {
    iGlobalUpdateThemeTree(dialog);
    IupRedraw(dialog, 1);
    dialog = iupDlgListNext();
  }
}

IUP_SDK_API void iupGlobalSetAppearanceColors(int dark)
{
  if (dark)
  {
    iupGlobalSetDefaultColorAttrib("DLGBGCOLOR", 32, 32, 32);
    iupGlobalSetDefaultColorAttrib("DLGFGCOLOR", 255, 255, 255);
    iupGlobalSetDefaultColorAttrib("TXTBGCOLOR", 45, 45, 45);
    iupGlobalSetDefaultColorAttrib("TXTFGCOLOR", 255, 255, 255);
    iupGlobalSetDefaultColorAttrib("MENUBGCOLOR", 43, 43, 43);
    iupGlobalSetDefaultColorAttrib("MENUFGCOLOR", 255, 255, 255);
    iupGlobalSetDefaultColorAttrib("LINKFGCOLOR", 100, 180, 255);
  }
  else
  {
    iupGlobalSetDefaultColorAttrib("DLGBGCOLOR", 240, 240, 240);
    iupGlobalSetDefaultColorAttrib("DLGFGCOLOR", 0, 0, 0);
    iupGlobalSetDefaultColorAttrib("TXTBGCOLOR", 255, 255, 255);
    iupGlobalSetDefaultColorAttrib("TXTFGCOLOR", 0, 0, 0);
    iupGlobalSetDefaultColorAttrib("MENUBGCOLOR", 240, 240, 240);
    iupGlobalSetDefaultColorAttrib("MENUFGCOLOR", 0, 0, 0);
    iupGlobalSetDefaultColorAttrib("LINKFGCOLOR", 0, 0, 238);
  }
}

IUP_SDK_API int iupGlobalGetAppearance(void)
{
  return iglobal_appearance;
}

IUP_SDK_API void iupGlobalSetPaletteForced(int forced)
{
  iglobal_palette_forced = forced;
}

IUP_SDK_API int iupGlobalIsPaletteForced(void)
{
  return iglobal_appearance != IUP_APPEARANCE_SYSTEM || iglobal_palette_forced;
}

IUP_SDK_API void iupGlobalSetAppearanceNative(int native)
{
  iglobal_appearance_native = native;
}

IUP_SDK_API int iupGlobalIsAppearanceNative(void)
{
  return iglobal_appearance_native;
}

IUP_SDK_API int iupGlobalIsDarkMode(void)
{
  unsigned char br, bg, bb, fr, fg, fb;

  if (!iupStrToRGB(IupGetGlobal("DLGBGCOLOR"), &br, &bg, &bb) ||
      !iupStrToRGB(IupGetGlobal("DLGFGCOLOR"), &fr, &fg, &fb))
    return 0;

  return (0.2126 * br + 0.7152 * bg + 0.0722 * bb) < (0.2126 * fr + 0.7152 * fg + 0.0722 * fb)? 1: 0;
}

static int iGlobalChangingDefaultColor(const char* name)
{
  if (iupClassIsGlobalDefault(name, 1))
  {
    char str[50];
    snprintf(str, sizeof(str), "_IUP_USER_DEFAULT_%s", name);
    iupTableSet(iglobal_table, str, (void*)"1", IUPTABLE_POINTER);  /* mark as changed by the User */
    return 1;
  }
  return 0;
}

int iupGlobalDefaultColorChanged(const char* name)
{
  char str[50];
  snprintf(str, sizeof(str), "_IUP_USER_DEFAULT_%s", name);
  return iupTableGet(iglobal_table, str) != NULL;
}

void iupGlobalSetDefaultColorAttrib(const char* name, int r, int g, int b)
{
  if (!iupGlobalDefaultColorChanged(name))
  {
    char value[50];
    snprintf(value, sizeof(value), "%d %d %d", r, g, b);
    iupTableSet(iglobal_table, name, (void*)value, IUPTABLE_STRING);
  }
}

#define IGLOBAL_HOTKEY_MAX 64

static void iGlobalTableSet(const char* name, const char* value, int store)
{
  if (!value)
    iupTableRemove(iglobal_table, name);
  else if (store)
    iupTableSet(iglobal_table, name, (void*)value, IUPTABLE_STRING);
  else
    iupTableSet(iglobal_table, name, (void*)value, IUPTABLE_POINTER);
}

static void iGlobalSet(const char* name, const char* value, int store)
{
  const char* env;

  iupASSERT(name!=NULL);
  if (!name) return;

  env = iGlobalGetEnv(name);
  if (env && (!value || !iupStrEqual(value, env)))
    return;

  if (iupStrEqual(name, "ERRORCOLOR"))
    return;

  if (iupStrEqual(name, "DEFAULTFONTSIZE"))
  {
    iupSetDefaultFontSizeGlobalAttrib(value);
    return;
  }
  if (iupStrEqual(name, "DEFAULTFONTSTYLE"))
  {
    iupSetDefaultFontStyleGlobalAttrib(value);
    return;
  }
  if (iupStrEqual(name, "DEFAULTFONTFACE"))
  {
    iupSetDefaultFontFaceGlobalAttrib(value);
    return;
  }
  if (iupStrEqual(name, "KEYPRESS"))
  {
    int key;
    if (iupStrToInt(value, &key))
      iupdrvSendKey(key, 0x01);
    return;
  }
  if (iupStrEqual(name, "KEYRELEASE"))
  {
    int key;
    if (iupStrToInt(value, &key))
      iupdrvSendKey(key, 0x02);
    return;
  }
  if (iupStrEqual(name, "KEY"))
  {
    int key;
    if (iupStrToInt(value, &key))
      iupdrvSendKey(key, 0x03);
    return;
  }
  if (iupStrEqual(name, "LANGUAGE"))
  {
    char* old_language = (char*)iupTableGet(iglobal_table, "LANGUAGE");
    if (!iupStrEqualNoCase(old_language, value))
    {
      iGlobalTableSet(name, value, store);
      iupStrMessageUpdateLanguage(value);
    }
    return;
  }
  if (iupStrEqual(name, "CURSORPOS"))
  {
    int x, y;
    if (iupStrToIntInt(value, &x, &y, 'x') == 2)
      iupdrvWarpPointer(x, y);
    return;
  }
  if (iupStrEqual(name, "MOUSEBUTTON"))
  {
    int x, y, status;
    char bt;
    if (value && sscanf(value, "%dx%d %c %d", &x, &y, &bt, &status) == 4)
      iupdrvSendMouse(x, y, bt, status);
    return;
  }
  if (iupStrEqual(name, "APPEARANCE"))
  {
    int appearance;
    if (iupStrEqualNoCase(value, "DARK"))
      appearance = IUP_APPEARANCE_DARK;
    else if (iupStrEqualNoCase(value, "LIGHT"))
      appearance = IUP_APPEARANCE_LIGHT;
    else if (!value || iupStrEqualNoCase(value, "SYSTEM"))
      appearance = IUP_APPEARANCE_SYSTEM;
    else
      return;

    if (appearance != iglobal_appearance)
    {
      iglobal_appearance = appearance;

      if (iglobal_table)  /* before IupOpen it is applied by iupdrvOpen */
      {
        iglobal_appearance_applying = 1;
        iupdrvSetAppearance(appearance);
        iglobal_appearance_applying = 0;

        iupGlobalUpdateThemeColors();
        iupGlobalNotifyThemeChanged();
      }
    }
    return;
  }
  if (iupStrEqual(name, "KEEPAWAKE"))
  {
    int keep = iupStrBoolean(value);
    if (keep != iglobal_keepawake)
    {
      iglobal_keepawake = keep;
      iupGlobalKeepAwake(keep);
    }
    iGlobalTableSet(name, keep ? "YES" : "NO", 0);
    return;
  }
  if (iupStrEqual(name, "HOTKEYS"))
  {
    char tokens[1024];
    char granted_list[1024] = "";
    char* descs[IGLOBAL_HOTKEY_MAX];
    int keys[IGLOBAL_HOTKEY_MAX], granted[IGLOBAL_HOTKEY_MAX];
    int count = 0, i;
    char* p = tokens;

    iupStrCopyN(tokens, sizeof(tokens), value ? value : "");
    while (*p && count < IGLOBAL_HOTKEY_MAX)
    {
      char* end;
      while (*p == ' ')
        p++;
      if (!*p)
        break;
      end = p;
      while (*end && *end != ' ')
        end++;
      if (*end)
        *end++ = 0;
      keys[count] = iupKeyDescriptionToCode(p);
      if (keys[count])
      {
        descs[count] = p;
        count++;
      }
      p = end;
    }

    iupdrvHotKeySet(keys, (const char**)descs, count, granted);

    for (i = 0; i < count; i++)
    {
      if (granted[i] && strlen(granted_list) + strlen(descs[i]) + 2 < sizeof(granted_list))
      {
        if (granted_list[0])
          strcat(granted_list, " ");
        strcat(granted_list, descs[i]);
      }
    }

    iGlobalTableSet(name, granted_list[0] ? granted_list : NULL, 1);
    return;
  }
  if (iupStrEqual(name, "APPID"))
  {
    if (iupdrvSetGlobalAppIDAttrib(value))
      iGlobalTableSet(name, value, store);
    return;
  }
  if (iupStrEqual(name, "APPNAME"))
  {
    if (iupdrvSetGlobalAppNameAttrib(value))
      iGlobalTableSet(name, value, store);
    return;
  }

  if (iGlobalChangingDefaultColor(name))
  {
    iGlobalTableSet(name, value, store);
    iupdrvSetGlobal(name, value);
  }
  else if (iupdrvSetGlobal(name, value))
    iGlobalTableSet(name, value, store);
}

IUP_SDK_API void iupHotKeySetGranted(const char* list)
{
  iGlobalTableSet("HOTKEYS", (list && list[0]) ? list : NULL, 1);
}

IUP_SDK_API void iupHotKeyCall(int key)
{
  IFhotkey cb = (IFhotkey)IupGetFunction("HOTKEY_CB");
  if (cb && cb(key) == IUP_CLOSE)
    IupExitLoop();
}

IUP_API void IupSetGlobal(const char* name, const char* value)
{
  iGlobalSet(name, value, 0);
}

IUP_API void IupStoreGlobal(const char* name, const char* value)
{
  iGlobalSet(name, value, 1);
}

IUP_API void IupSetStrGlobal(const char* name, const char* value)
{
  iGlobalSet(name, value, 1);
}

static int iGlobalIsDirectory(const char* path)
{
  struct stat st;
  return stat(path, &st) == 0 && (st.st_mode & S_IFMT) == S_IFDIR;
}

static int iGlobalGetResourceDir(char* path, int size)
{
  char dir[10240], title[1024], candidate[10240];
  char* exe = iupdrvExeFileName();
  char sep;
  int len, i;

  if (!exe)
    return 0;

  dir[0] = 0;
  title[0] = 0;
  iupStrFileNameSplit(exe, dir, (int)sizeof(dir), title, (int)sizeof(title));
  len = (int)strlen(dir);
  if (len < 2 || !title[0])
    return 0;

  sep = dir[len - 1];
  dir[len - 1] = 0;

  for (i = len - 2; i >= 0; i--)
  {
    if (dir[i] == '/' || dir[i] == '\\')
      break;
  }

  if (i > 0)
  {
    snprintf(candidate, sizeof(candidate), "%.*s%cResources", i, dir, sep);
    if (iGlobalIsDirectory(candidate))
    {
      iupStrCopyN(path, size, candidate);
      return 1;
    }

    snprintf(candidate, sizeof(candidate), "%.*s%cshare%c%s", i, dir, sep, sep, title);
    if (iGlobalIsDirectory(candidate))
    {
      iupStrCopyN(path, size, candidate);
      return 1;
    }
  }

  if (i < 0)
    snprintf(path, size, "%s%c", dir, sep);
  else
    iupStrCopyN(path, size, dir);
  return 1;
}

IUP_API char* IupGetGlobal(const char* name)
{
  char* value;

  iupASSERT(name!=NULL);
  if (!name)
    return NULL;

  if (iupStrEqual(name, "DEFAULTFONTSIZE"))
    return iupGetDefaultFontSizeGlobalAttrib();
  if (iupStrEqual(name, "DEFAULTFONTSTYLE"))
    return iupGetDefaultFontStyleGlobalAttrib();
  if (iupStrEqual(name, "DEFAULTFONTFACE"))
    return iupGetDefaultFontFaceGlobalAttrib();
  if (iupStrEqual(name, "CURSORPOS"))
  {
    int x, y;
    iupdrvGetCursorPos(&x, &y);
    return iupStrReturnIntInt(x, y, 'x');
  }
  if (iupStrEqual(name, "SHIFTKEY"))
  {
    char key[5];
    iupdrvGetKeyState(key);
    return iupStrReturnChecked(key[0] == 'S');
  }
  if (iupStrEqual(name, "CONTROLKEY"))
  {
    char key[5];
    iupdrvGetKeyState(key);
    return iupStrReturnChecked(key[1] == 'C');
  }
  if (iupStrEqual(name, "MODKEYSTATE"))
  {
    char* str = iupStrGetMemory(5);
    iupdrvGetKeyState(str);
    return str;
  }
  if (iupStrEqual(name, "LOCKKEYSTATE"))
  {
    char* str = iupStrGetMemory(4);
    iupdrvGetLockKeyState(str);
    return str;
  }
  if (iupStrEqual(name, "KEYSCANCODE"))
    return iupStrReturnInt(iupKeyGetScanCode());
  if (iupStrEqual(name, "QUITTING"))
    return iupStrReturnBoolean(iglobal_quitting);
  if (iupStrEqual(name, "FONTLIST") || iupStrEqual(name, "MONOSPACEFONTLIST"))
  {
    int filter = iupStrEqual(name, "MONOSPACEFONTLIST") ? IUP_FONTFAMILY_MONOSPACE : 0;
    char** families;
    int i, count = iupdrvFontGetFamilyList(&families);
    char* str = NULL;

    if (count > 0 && families)
    {
      int size = 0;
      for (i = 0; i < count; i++)
        size += (int)strlen(families[i]) + 1;

      str = iupStrGetMemory(size + 1);
      str[0] = 0;

      for (i = 0; i < count; i++)
      {
        if (!filter || (iupdrvFontGetFamilyFlags(families[i]) & filter))
        {
          strcat(str, families[i]);
          strcat(str, "\n");
        }
        free(families[i]);
      }
    }

    if (families)
      free(families);

    return str;
  }
  if (iupStrEqual(name, "SCREENSIZE"))
  {
    int w, h;
    iupdrvGetScreenSize(&w, &h);
    return iupStrReturnIntInt(w, h, 'x');
  }
  if (iupStrEqual(name, "FULLSIZE"))
  {
    int w, h;
    iupdrvGetFullSize(&w, &h);
    return iupStrReturnIntInt(w, h, 'x');
  }
  if (iupStrEqual(name, "SCREENDEPTH"))
  {
    int bpp = iupdrvGetScreenDepth();
    return iupStrReturnInt(bpp);
  }
  if (iupStrEqual(name, "SCREENDPI"))
  {
    double dpi = iupdrvGetScreenDpi();
    return iupStrReturnDouble(dpi);
  }
  if (iupStrEqual(name, "SCREENSCALE"))
    return iupStrReturnDouble(iupdrvGetScreenScale());
  if (iupStrEqual(name, "DARKMODE"))
    return iupStrReturnBoolean(iupGlobalIsDarkMode());
  if (iupStrEqual(name, "APPEARANCE"))
  {
    if (iglobal_appearance == IUP_APPEARANCE_DARK)
      return "DARK";
    if (iglobal_appearance == IUP_APPEARANCE_LIGHT)
      return "LIGHT";
    return "SYSTEM";
  }
  if (iupStrEqual(name, "SYSTEMLOCALE"))
    return iupdrvLocaleInfo();
  if (iupStrEqual(name, "SYSTEMLANGUAGE"))
    return iupdrvLanguageInfo();
  if (iupStrEqual(name, "EXEFILENAME"))
    return iupdrvExeFileName();
  if (iupStrEqual(name, "SCROLLBARSIZE"))
    return iupStrReturnInt(iupdrvGetScrollbarSize());
  if (iupStrEqual(name, "ERRORCOLOR"))
  {
    value = (char*)iupTableGet(iglobal_table, name);
    if (value)
      return value;
    return iupGlobalIsDarkMode() ? "255 153 164" : "196 43 28";
  }
  if (iupStrEqual(name, "TOUCHREADY"))
  {
    /* driver answers if it detects touch; otherwise it is definitively No */
    char* touch = iupdrvGetGlobal(name);
    return touch ? touch : iupStrReturnBoolean(0);
  }

  {
    int kind = -1;
    if (iupStrEqual(name, "CACHEDIR"))       kind = IUP_USER_DIR_CACHE;
    else if (iupStrEqual(name, "DATADIR"))   kind = IUP_USER_DIR_DATA;
    else if (iupStrEqual(name, "CONFIGDIR")) kind = IUP_USER_DIR_CONFIG;
    else if (iupStrEqual(name, "TMPDIR"))    kind = IUP_USER_DIR_TEMP;
    else if (iupStrEqual(name, "RESOURCEDIR")) kind = IUP_USER_DIR_RESOURCE;
    if (kind != -1)
    {
      char buffer[10240];
      if (iupdrvGetUserDir(buffer, (int)sizeof(buffer), kind))
        return iupStrReturnStr(buffer);
      if (kind == IUP_USER_DIR_RESOURCE && iGlobalGetResourceDir(buffer, (int)sizeof(buffer)))
        return iupStrReturnStr(buffer);
      return NULL;
    }
  }

  value = iupdrvGetGlobal(name);

  if (!value)
    value = (char*)iupTableGet(iglobal_table, name);

  return value;
}

IUP_SDK_API int iupGlobalIsPointer(const char* name)
{
  const iGlobalRegEntry* e = iupGlobalRegFind(name);
  return (e && (e->flags & IUPGF_POINTER)) ? 1 : 0;
}

int iupGetGlobalAttributes(char** names, int n)
{
  int count = iupTableCount(iglobal_table);
  char * name;
  int i = 0;

  if (n == 0 || n == -1)
    return count;

  name = iupTableFirst(iglobal_table);
  while (name)
  {
    if (!iupATTRIB_ISINTERNAL(name))
    {
      names[i] = name;
      i++;
      if (i == n)
        break;
    }

    name = iupTableNext(iglobal_table);
  }

  return i;
}
