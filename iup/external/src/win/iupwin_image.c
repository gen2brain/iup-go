/** \file
 * \brief Image Resource.
 *
 * See Copyright Notice in "iup.h"
 */

#include <windows.h>
#include <initguid.h>
#include <wincodec.h>

#ifdef _MSC_VER
DEFINE_GUID(IID_IWICImagingFactory, 0xec5ec8a9, 0xc395, 0x4314, 0x9c,0x77, 0x54,0xd7,0xa9,0x35,0xff,0x70);
#endif

#include <stdio.h>
#include <stdlib.h>
#include <limits.h>
#include <memory.h>

#include "iup.h"
#include "iupcbs.h"

#include "iup_object.h"
#include "iup_attrib.h"
#include "iup_str.h"
#include "iup_image.h"

#include "iupwin_drv.h"
#include "iupwin_str.h"


/* RGB in RGBA DIBs are pre-multiplied by alpha to AlphaBlend usage. */
#define iupALPHAPRE(_src, _alpha) (((_src)*(_alpha))/255)

/* a bitmap loaded from a file is a DIB section, not a packed DIB in global memory */
static void* winImagePackDib(HBITMAP hBitmap, size_t* size)
{
  BITMAP bm;
  BITMAPINFO* bmi;
  BYTE* dib;
  HDC hdc;
  int bpp, colors_count = 0;
  size_t line_size, bits_size, extra;

  if (!GetObject(hBitmap, sizeof(BITMAP), &bm))
    return NULL;

  bpp = bm.bmBitsPixel * bm.bmPlanes;
  if (bpp <= 8)
    colors_count = 1 << bpp;
  extra = (size_t)colors_count * sizeof(RGBQUAD);

  line_size = (((size_t)bm.bmWidth * bpp + 31) / 32) * 4;
  bits_size = line_size * bm.bmHeight;

  dib = (BYTE*)malloc(sizeof(BITMAPINFOHEADER) + extra + bits_size);
  if (!dib)
    return NULL;
  *size = sizeof(BITMAPINFOHEADER) + extra + bits_size;

  bmi = (BITMAPINFO*)dib;
  memset(&bmi->bmiHeader, 0, sizeof(BITMAPINFOHEADER));
  bmi->bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
  bmi->bmiHeader.biWidth = bm.bmWidth;
  bmi->bmiHeader.biHeight = bm.bmHeight;   /* positive, GetDIBits returns it bottom-up */
  bmi->bmiHeader.biPlanes = 1;
  bmi->bmiHeader.biBitCount = (WORD)bpp;
  bmi->bmiHeader.biCompression = BI_RGB;

  hdc = CreateCompatibleDC(NULL);
  if (!GetDIBits(hdc, hBitmap, 0, bm.bmHeight, dib + sizeof(BITMAPINFOHEADER) + extra, bmi, DIB_RGB_COLORS))
  {
    DeleteDC(hdc);
    free(dib);
    return NULL;
  }
  DeleteDC(hdc);

  return dib;
}

static void* winImageLockDib(HANDLE handle, void** packed, size_t* size)
{
  *packed = NULL;
  *size = 0;
  if (GetObjectType(handle) == OBJ_BITMAP)
  {
    *packed = winImagePackDib((HBITMAP)handle, size);
    return *packed;
  }

  *size = GlobalSize(handle);
  return GlobalLock(handle);
}

static void winImageUnlockDib(HANDLE handle, void* packed)
{
  if (packed)
    free(packed);
  else
    GlobalUnlock(handle);
}

static BYTE* winDibGetBits(BITMAPINFOHEADER* bmih, size_t size)
{
  size_t colors, masks = 0, offset, line_size, height;
  int bitcount;

  if (!bmih || size < sizeof(BITMAPINFOHEADER) || bmih->biSize < sizeof(BITMAPINFOHEADER) || bmih->biSize > size)
    return NULL;

  bitcount = bmih->biBitCount;
  if (bitcount != 1 && bitcount != 4 && bitcount != 8 && bitcount != 16 && bitcount != 24 && bitcount != 32)
    return NULL;

  if (bmih->biCompression == BI_BITFIELDS)
  {
    unsigned int* mask = (unsigned int*)(((BYTE*)bmih) + sizeof(BITMAPINFOHEADER));
    if (bitcount != 16 && bitcount != 32)
      return NULL;
    if (sizeof(BITMAPINFOHEADER) + 3 * sizeof(DWORD) > size || !mask[0] || !mask[1] || !mask[2])
      return NULL;
    if (bmih->biSize == sizeof(BITMAPINFOHEADER))
      masks = 3 * sizeof(DWORD);
  }
  else if (bmih->biCompression != BI_RGB)
    return NULL;

  colors = bmih->biClrUsed;
  if (bitcount <= 8)
  {
    if (colors == 0)
      colors = (size_t)1 << bitcount;
    else if (colors > ((size_t)1 << bitcount))
      return NULL;
  }
  else if (colors > 256)
    return NULL;

  if (bmih->biWidth <= 0 || bmih->biHeight == 0 || bmih->biHeight == LONG_MIN)
    return NULL;
  height = bmih->biHeight < 0 ? (size_t)(-bmih->biHeight) : (size_t)bmih->biHeight;
  if (height > (INT_MAX / 4) / (size_t)bmih->biWidth)
    return NULL;

  line_size = (((size_t)bmih->biWidth * bitcount + 31) / 32) * 4;
  offset = bmih->biSize + masks + colors * sizeof(RGBQUAD);
  if (offset > size || height > (size - offset) / line_size)
    return NULL;

  return ((BYTE*)bmih) + offset;
}

IUP_SDK_API void iupdrvImageGetData(void* handle, unsigned char* imgdata)
{
  int x, y, w, h, bpp;
  size_t bmp_line_size, bits_size, dst_line_size;
  BYTE* bits;
  HANDLE hHandle = (HANDLE)handle;
  void* packed;
  size_t dib_size;
  void* dib = winImageLockDib(hHandle, &packed, &dib_size);
  BITMAPINFOHEADER* bmih = (BITMAPINFOHEADER*)dib;
  unsigned char* line_data;

  if (!dib)
    return;

  bits = winDibGetBits(bmih, dib_size);
  if (!bits)
  {
    winImageUnlockDib(hHandle, packed);
    return;
  }

  w = bmih->biWidth;
  h = abs(bmih->biHeight);
  bpp = iupImageNormBpp(bmih->biBitCount);
  bmp_line_size = (((size_t)w * bmih->biBitCount + 31) / 32) * 4;    /* DWORD aligned, 4 bytes boundary in a N bpp image */
  bits_size = bmp_line_size*h;
  dst_line_size = (size_t)w * (bpp / 8);   /* imgdata is packed: bpp/8 bytes per pixel (1 indexed, 3 rgb, 4 rgba) */

  /* windows bitmaps are bottom up */
  /* planes are packed and top-bottom in this imgdata */

  if (bmih->biHeight < 0)
    bits = bits + (bits_size - bmp_line_size); /* start of last line */

  if (bpp == 8)
  {
    for (y = 0; y < h; y++)
    {
      line_data = imgdata + (h - 1 - y) * dst_line_size;  /* imgdata is top-bottom */

      for (x = 0; x < w; x++)
      {
        switch (bmih->biBitCount)
        {
        case 1:
          *line_data++ = (unsigned char)((bits[x / 8] >> (7 - x % 8)) & 0x01);
          break;
        case 4:
          *line_data++ = (unsigned char)((bits[x / 2] >> ((1 - x % 2) * 4)) & 0x0F);
          break;
        case 8:
          *line_data++ = bits[x];
          break;
        }
      }

      if (bmih->biHeight < 0)
        bits -= bmp_line_size;
      else
        bits += bmp_line_size;
    }
  }
  else
  {
    int offset;
    unsigned short color;
    unsigned int rmask = 0, gmask = 0, bmask = 0,
      roff = 0, goff = 0, boff = 0; /* pixel bit mask control when reading 16 and 32 bpp images */

    if (bmih->biBitCount == 16)
      offset = bmp_line_size;  /* do not increment for each pixel, jump line */
    else
      offset = bmp_line_size - (w*bmih->biBitCount) / 8;   /* increment for each pixel, jump pad */

    if (bmih->biCompression == BI_BITFIELDS)
    {
      unsigned int Mask;
      unsigned int* palette = (unsigned int*)(((BYTE*)bmih) + sizeof(BITMAPINFOHEADER));

      rmask = Mask = palette[0];
      while (!(Mask & 0x01))
      {
        Mask >>= 1; roff++;
      }

      gmask = Mask = palette[1];
      while (!(Mask & 0x01))
      {
        Mask >>= 1; goff++;
      }

      bmask = Mask = palette[2];
      while (!(Mask & 0x01))
      {
        Mask >>= 1; boff++;
      }
    }
    else if (bmih->biBitCount == 16)
    {
      /* default mask if BI_BITFIELDS is not used */
      bmask = 0x001F;
      gmask = 0x03E0;
      rmask = 0x7C00;
      boff = 0;
      goff = 5;
      roff = 10;
    }

    for (y = 0; y < h; y++)
    {
      line_data = imgdata + (h - 1 - y) * dst_line_size;  /* imgdata is top-bottom */

      for (x = 0; x < w; x++)
      {
        if (bmih->biBitCount == 16)
        {
          color = ((unsigned short*)bits)[x];
          *line_data++ = (unsigned char)((((rmask & color) >> roff) * 255) / (rmask >> roff));
          *line_data++ = (unsigned char)((((gmask & color) >> goff) * 255) / (gmask >> goff));
          *line_data++ = (unsigned char)((((bmask & color) >> boff) * 255) / (bmask >> boff));
        }
        else
        {
          unsigned int b = *bits++;
          unsigned int g = *bits++;
          unsigned int r = *bits++;

          if (bmih->biBitCount == 32)
          {
            unsigned int a = *bits++;

            /* RGB is stored pre-multiplied by alpha, imgdata is not */
            if (a != 0 && a != 255)
            {
              r = (r * 255 + a / 2) / a;
              g = (g * 255 + a / 2) / a;
              b = (b * 255 + a / 2) / a;
              if (r > 255) r = 255;
              if (g > 255) g = 255;
              if (b > 255) b = 255;
            }

            line_data[3] = (unsigned char)a;
          }

          line_data[0] = (unsigned char)r;
          line_data[1] = (unsigned char)g;
          line_data[2] = (unsigned char)b;
          line_data += (bmih->biBitCount == 32) ? 4 : 3;
        }
      }

      bits += offset;

      if (bmih->biHeight < 0)
        bits -= 2 * bmp_line_size;
    }
  }

  winImageUnlockDib(hHandle, packed);
}


IUP_SDK_API int iupdrvImageGetRawInfo(void* handle, int* w, int* h, int* bpp, iupColor* colors, int* colors_count)
{
  HANDLE hHandle = (HANDLE)handle;
  void* packed;
  size_t dib_size;
  void* dib = winImageLockDib(hHandle, &packed, &dib_size);
  BITMAPINFOHEADER* bmih = (BITMAPINFOHEADER*)dib;

  if (dib && !winDibGetBits(bmih, dib_size))
  {
    winImageUnlockDib(hHandle, packed);
    dib = NULL;
  }

  if (!dib)
  {
    if (w) *w = 0;
    if (h) *h = 0;
    if (bpp) *bpp = 0;
    return 0;
  }

  if (w) *w = bmih->biWidth;
  if (h) *h = abs(bmih->biHeight);
  if (bpp) *bpp = iupImageNormBpp(bmih->biBitCount);

  if (bmih->biBitCount <= 8)
  {
    RGBQUAD* bitmap_colors = (RGBQUAD*)(((BYTE*)bmih) + bmih->biSize);
    int i;

    if (bmih->biClrUsed != 0)
      *colors_count = bmih->biClrUsed;
    else
      *colors_count = 1 << bmih->biBitCount;

    for (i=0;i<*colors_count;i++)
    {
      colors[i].r = bitmap_colors[i].rgbRed;
      colors[i].g = bitmap_colors[i].rgbGreen;
      colors[i].b = bitmap_colors[i].rgbBlue;
    }
  }

  winImageUnlockDib(hHandle, packed);
  return 1;
}

static int winImageInitDibColors(iupColor* colors, RGBQUAD* bmpcolors, int colors_count,
                                 unsigned char bg_r, unsigned char bg_g, unsigned char bg_b, int make_inactive)
{
  int i, ret = 0;
  for (i=0;i<colors_count;i++)
  {
    bmpcolors[i].rgbRed   = colors[i].r;
    bmpcolors[i].rgbGreen = colors[i].g;
    bmpcolors[i].rgbBlue  = colors[i].b;
    bmpcolors[i].rgbReserved = 0;

    if (colors[i].a == 0) /* full transparent alpha */
    {
      bmpcolors[i].rgbBlue = bg_b;
      bmpcolors[i].rgbGreen = bg_g;
      bmpcolors[i].rgbRed = bg_r;
      ret = 1;
    }

    if (make_inactive)
      iupImageColorMakeInactive(&(bmpcolors[i].rgbRed), &(bmpcolors[i].rgbGreen), &(bmpcolors[i].rgbBlue), bg_r, bg_g, bg_b);
  }

  return ret;
}

static void* winImageCreateBitmap(Ihandle* ih, const char* bgcolor, int make_inactive)
{
  unsigned char bg_r = 0, bg_g = 0, bg_b = 0;
  int y,x,bmp_line_size,data_line_size,
      width = ih->currentwidth,
      height = ih->currentheight,
      channels = iupAttribGetInt(ih, "CHANNELS"),
      flat_alpha = iupAttribGetBoolean(ih, "FLAT_ALPHA"),
      bpp = iupAttribGetInt(ih, "BPP");
  unsigned char* imgdata = (unsigned char*)iupAttribGetStr(ih, "WID");
  HBITMAP hBitmap;
  BYTE* bits;   /* DIB bitmap bits, created in CreateDIBSection and filled here */
  int colors_count = 0;
  iupColor colors[256];
  int dmp_bpp = bpp;

  iupStrToRGB(bgcolor, &bg_r, &bg_g, &bg_b);

  if (bpp == 8)
  {
    if (iupImageInitColorTable(ih, colors, &colors_count) && !flat_alpha) /* has alpha */
    {
      if (make_inactive)
      {
        int i;
        for (i = 0; i < colors_count; i++)
        {
          iupImageColorMakeInactive(&(colors[i].r), &(colors[i].g), &(colors[i].b), bg_r, bg_g, bg_b);
        }
      }

      dmp_bpp = 32;    /* convert to 32 bpp */
      colors_count = 0;
    }
  }

  {
    HDC hDC;
    BITMAPINFOHEADER* bmih = malloc(sizeof(BITMAPINFOHEADER) + sizeof(RGBQUAD)*colors_count);
    if (!bmih)
      return NULL;

    memset(bmih, 0, sizeof(BITMAPINFOHEADER));
    bmih->biSize = sizeof(BITMAPINFOHEADER);
    bmih->biWidth = width;
    bmih->biHeight = height;
    bmih->biPlanes = 1; /* not the same as PLANES */
    bmih->biBitCount = (WORD)dmp_bpp;
    bmih->biCompression = BI_RGB;
    bmih->biClrUsed = colors_count;

    if (colors_count)
    {
      /* since colors are only passed to the CreateDIBSection here, must update BGCOLOR and inactive here */
      RGBQUAD* bitmap_colors = (RGBQUAD*)(((BYTE*)bmih) + sizeof(BITMAPINFOHEADER));
      if (winImageInitDibColors(colors, bitmap_colors, colors_count, bg_r, bg_g, bg_b, make_inactive))
        iupAttribSet(ih, "_IUP_BGCOLOR_DEPEND", "1");
    }

    hDC = GetDC(NULL);
    hBitmap = CreateDIBSection(hDC, (BITMAPINFO*)bmih, DIB_RGB_COLORS, (void**)&bits, NULL, 0x0);
    ReleaseDC(NULL, hDC);
    free(bmih);
  }

  if (!hBitmap)
    return NULL;

  bmp_line_size = ((width * dmp_bpp + 31) / 32) * 4;    /* DWORD aligned, 4 bytes boundary in a N bpp image */
  data_line_size = width*channels;

  /* windows bitmaps are bottom up */
  imgdata += (height-1)*data_line_size;  /* iupimage is top down */

  for (y=0; y<height; y++)
  {
    for (x=0; x<width; x++)
    {
      if (bpp != 8) /* (bpp == 32 || bpp == 24) */
      {
        int offset = channels*x;
        /* Windows Bitmap order is BGRA */
        BYTE* b = &bits[offset],
             *g = b+1,
             *r = g+1,
             *a = r+1,
             *dat = &imgdata[offset];

        *r = *(dat);
        *g = *(dat+1);
        *b = *(dat+2);

        if (channels == 4)  /* bpp==32 */
        {
          *a = *(dat + 3);

          if (flat_alpha)
          {
            *r = iupALPHABLEND(*r, bg_r, *a);
            *g = iupALPHABLEND(*g, bg_g, *a);
            *b = iupALPHABLEND(*b, bg_b, *a);
            *a = 255;
          }

          if (make_inactive)
            iupImageColorMakeInactive(r, g, b, bg_r, bg_g, bg_b);

          if (!flat_alpha)
          {
            /* RGB in RGBA DIBs are pre-multiplied by alpha to AlphaBlend usage. */
            *r = iupALPHAPRE(*r,*a);
            *g = iupALPHAPRE(*g,*a);
            *b = iupALPHAPRE(*b,*a);
          }
        }
        else /* bpp==24 */
        {
          if (make_inactive)
            iupImageColorMakeInactive(r, g, b, bg_r, bg_g, bg_b);
        }
      }
      else /* bpp == 8 */
      {
        if (dmp_bpp == 32)
        {
          int offset = 4*x;
          /* Windows Bitmap order is BGRA */
          BYTE* b = &bits[offset],
               *g = b + 1,
               *r = g + 1,
               *a = r + 1,
               index = imgdata[x];

          /* RGB in RGBA DIBs are pre-multiplied by alpha to AlphaBlend usage. */
          if (colors[index].a == 0)  /* full transparent alpha */
          {
            *r = 0;
            *g = 0;
            *b = 0;
            *a = 0;
          }
          else
          {
            *r = colors[index].r;
            *g = colors[index].g;
            *b = colors[index].b;
            *a = 255;
          }
        }
        else
          bits[x] = imgdata[x];
      }
    }

    bits += bmp_line_size;
    imgdata -= data_line_size;    /* iupimage is top down */
  }

  if (make_inactive || (channels == 4 && flat_alpha))
    iupAttribSet(ih, "_IUP_BGCOLOR_DEPEND", "1");

  {
    IFvs cb = (IFvs)IupGetFunction("IMAGECREATE_CB");
    if (cb)
      cb(hBitmap, "BITMAP");
  }

  return hBitmap;
}

static HBITMAP winImageCreateBitmask(Ihandle* ih)
{
  int y, x, mask_line_size,data_line_size, colors_count, set,
      width = ih->currentwidth,
      height = ih->currentheight,
      channels = iupAttribGetInt(ih, "CHANNELS"),
      bpp = iupAttribGetInt(ih, "BPP");
  unsigned char* imgdata = (unsigned char*)iupAttribGetStr(ih, "WID");
  HBITMAP hBitmap;
  BYTE* bitmask, *bitmask_ptr;
  iupColor colors[256];

  if (bpp == 8)
    iupImageInitColorTable(ih, colors, &colors_count);

  mask_line_size = ((width + 15) / 16) * 2;      /* WORD aligned, 2 bytes boundary in a 1 bpp image */
  data_line_size = width*channels;

  bitmask = malloc(height * mask_line_size);
  memset(bitmask, 0, height * mask_line_size); /* opaque */

  /* mask and iupimage are top down */

  bitmask_ptr = bitmask;
  for (y=0; y<height; y++)
  {
    for (x=0; x<width; x++)
    {
      set = 0;

      if (bpp == 32)
      {
        BYTE* dat = &imgdata[channels*x];
        if (*(dat+3) == 0) /* full transparent alpha */
          set = 1;
      }
      else if (bpp == 8)
      {
        unsigned char index = imgdata[x];
        if (colors[index].a == 0) /* full transparent alpha */
          set = 1;
      }

      if (set)
        bitmask_ptr[x/8] |= 1 << (7 - (x % 8)); /* set transparent mask bit */
    }

    bitmask_ptr += mask_line_size;
    imgdata += data_line_size;
  }

  hBitmap = CreateBitmap(width, height, 1, 1, bitmask);
  free(bitmask);
  return hBitmap;
}

static HICON winImageCreateCursorIcon(Ihandle* ih, int is_cursor)
{
  HBITMAP hBitmap, hBitmapMask;
  ICONINFO iconinfo;
  HICON icon;
  char* color0 = NULL;

  /* If cursor and no transparency defined, assume 0 if transparent.
     We do this only in Windows and because of backward compatibility. */
  if (is_cursor)
  {
    int bpp = iupAttribGetInt(ih, "BPP");
    if (bpp == 8)
    {
      if (!iupStrEqual(iupAttribGet(ih, "0"), "BGCOLOR") &&
          !iupStrEqual(iupAttribGet(ih, "1"), "BGCOLOR") &&
          !iupStrEqual(iupAttribGet(ih, "2"), "BGCOLOR"))
      {
        color0 = iupStrDup(iupAttribGet(ih, "0"));
        iupAttribSet(ih, "0", "BGCOLOR");
      }
    }
  }

  hBitmap = iupdrvImageCreateImage(ih, NULL, 0);
  if (!hBitmap)
  {
    if (color0) free(color0);
    return NULL;
  }

  /* Transparency mask */
  hBitmapMask = winImageCreateBitmask(ih);
  if (!hBitmapMask)
  {
    DeleteObject(hBitmap);
    if (color0) free(color0);
    return NULL;
  }

  /* destination = (destination AND bitmask) XOR bitmap */
  iconinfo.hbmMask = hBitmapMask;   /* AND */
  iconinfo.hbmColor = hBitmap;      /* XOR */

  if (is_cursor)
  {
    int x=0,y=0;
    iupStrToIntInt(iupAttribGet(ih, "HOTSPOT"), &x, &y, ':');

    iconinfo.xHotspot = x;
    iconinfo.yHotspot = y;
    iconinfo.fIcon = FALSE;
  }
  else
    iconinfo.fIcon = TRUE;

  icon = CreateIconIndirect(&iconinfo);

  DeleteObject(hBitmap);
  DeleteObject(hBitmapMask);

  if (color0)
  {
    iupAttribSetStr(ih, "0", color0);
    free(color0);
  }

  return icon;
}

IUP_SDK_API void* iupdrvImageCreateImage(Ihandle* ih, const char* bgcolor, int make_inactive)
{
  void* handle = winImageCreateBitmap(ih, bgcolor, make_inactive);

  if (handle)
  {
    IFvs cb = (IFvs)IupGetFunction("IMAGECREATE_CB");
    if (cb)
      cb(handle, "BITMAP");
  }

  return handle;
}

IUP_SDK_API void* iupdrvImageCreateIcon(Ihandle* ih)
{
  void* handle = winImageCreateCursorIcon(ih, 0);

  if (handle)
  {
    IFvs cb = (IFvs)IupGetFunction("IMAGECREATE_CB");
    if (cb)
      cb(handle, "ICON");
  }

  return handle;
}

IUP_SDK_API void* iupdrvImageCreateCursor(Ihandle* ih)
{
  void* handle = winImageCreateCursorIcon(ih, 1);

  if (handle)
  {
    IFvs cb = (IFvs)IupGetFunction("IMAGECREATE_CB");
    if (cb)
      cb(handle, "CURSOR");
  }

  return handle;
}

IUP_SDK_API void* iupdrvImageLoad(const char* name, int type)
{
  int iup2win[3] = {IMAGE_BITMAP, IMAGE_ICON, IMAGE_CURSOR};
  HANDLE hImage = LoadImage(iupwin_hinstance, iupwinStrToSystem(name), iup2win[type], 0, 0, type == IUPIMAGE_IMAGE ? LR_CREATEDIBSECTION : 0);
  if (!hImage && iupwin_dll_hinstance)
    hImage = LoadImage(iupwin_dll_hinstance, iupwinStrToSystem(name), iup2win[type], 0, 0, type == IUPIMAGE_IMAGE ? LR_CREATEDIBSECTION : 0);
  if (!hImage)
    hImage = LoadImage(NULL, iupwinStrToSystemFilename(name), iup2win[type], 0, 0, LR_LOADFROMFILE | (type == IUPIMAGE_IMAGE ? LR_CREATEDIBSECTION : 0));
  if (!hImage && type == IUPIMAGE_IMAGE)
    hImage = (HANDLE)iupwinWdlLoadImageFile(iupwinStrToSystemFilename(name));

  if (hImage)
  {
    IFvs cb = (IFvs)IupGetFunction("IMAGECREATE_CB");
    if (cb)
    {
      char* type_str[3] = { "BITMAP", "ICON", "CURSOR" };
      cb(hImage, type_str[type]);
    }
  }

  return hImage;
}

IUP_SDK_API void* iupdrvImageLoadFromBuffer(const unsigned char* data, int size)
{
  return iupwinWdlLoadImageBuffer(data, size);
}

IUP_SDK_API int iupdrvImageGetInfo(void* handle, int* w, int* h, int* bpp)
{
  BITMAP bm;
  if (!GetObject((HBITMAP)handle, sizeof(BITMAP), (LPSTR)&bm))
  {
    if (w) *w = 0;
    if (h) *h = 0;
    if (bpp) *bpp = 0;
    return 0;
  }
  if (w) *w = bm.bmWidth;
  if (h) *h = abs(bm.bmHeight);
  if (bpp) *bpp = iupImageNormBpp(bm.bmBitsPixel*bm.bmPlanes);
  return 1;
}

IUP_SDK_API void iupdrvImageDestroy(void* handle, int type)
{
  char* type_str = NULL;
  IFvs cb;

  switch (type)
  {
  case IUPIMAGE_IMAGE:
    if (GetObjectType((HBITMAP)handle) == OBJ_BITMAP)
    {
      type_str = "BITMAP";
      DeleteObject((HBITMAP)handle);
    }
    else
    {
      type_str = "DIB";
      GlobalFree((HANDLE)handle);
    }
    break;
  case IUPIMAGE_ICON:
    type_str = "ICON";
    DestroyIcon((HICON)handle);
    break;
  case IUPIMAGE_CURSOR:
    type_str = "CURSOR";
    DestroyCursor((HCURSOR)handle);
    break;
  case IUPIMAGE_DRAWIMAGE:
    iupwinWdlImageDestroy(handle);
    return;
  }

  /* internal callback for memory monitoring called after release */
  cb = (IFvs)IupGetFunction("IMAGEDESTROY_CB");
  if (cb)
    cb(handle, type_str);
}

static const GUID* iWinImageGetContainerFormat(const char* format)
{
  if (iupStrEqualNoCase(format, "PNG"))  return &GUID_ContainerFormatPng;
  if (iupStrEqualNoCase(format, "JPEG")) return &GUID_ContainerFormatJpeg;
  if (iupStrEqualNoCase(format, "BMP"))  return &GUID_ContainerFormatBmp;
  return NULL;
}

static unsigned char* iWinImageExpandPalette(unsigned char* imgdata, int width, int height, iupColor* colors, int colors_count)
{
  size_t count = (size_t)width * height;
  int i;
  unsigned char* rgba = (unsigned char*)malloc(count * 4);
  if (!rgba) return NULL;

  (void)colors_count;

  for (i = 0; i < count; i++)
  {
    int idx = imgdata[i];
    rgba[i * 4]     = colors[idx].r;
    rgba[i * 4 + 1] = colors[idx].g;
    rgba[i * 4 + 2] = colors[idx].b;
    rgba[i * 4 + 3] = colors[idx].a;
  }

  return rgba;
}

static int iWinImageSaveToStream(unsigned char* imgdata, int width, int height, int bpp, iupColor* colors, int colors_count, const char* format, IStream* stream)
{
  IWICImagingFactory* factory = NULL;
  IWICBitmapEncoder* encoder = NULL;
  IWICBitmapFrameEncode* frame = NULL;
  IPropertyBag2* props = NULL;
  const GUID* container;
  HRESULT hr;
  unsigned char* data = imgdata;
  unsigned char* pixbuf = NULL;
  int channels, dst_channels, stride, i;
  int is_jpeg = iupStrEqualNoCase(format, "JPEG");
  WICPixelFormatGUID pixelFormat;

  container = iWinImageGetContainerFormat(format);
  if (!container) return 0;

  if (bpp == 8)
  {
    data = iWinImageExpandPalette(imgdata, width, height, colors, colors_count);
    if (!data) return 0;
    bpp = 32;
  }

  channels = (bpp == 32) ? 4 : 3;
  dst_channels = is_jpeg ? 3 : 4;
  stride = width * dst_channels;

  if (is_jpeg)
    pixelFormat = GUID_WICPixelFormat24bppBGR;
  else
    pixelFormat = GUID_WICPixelFormat32bppBGRA;

  pixbuf = (unsigned char*)malloc((size_t)width * height * dst_channels);
  if (!pixbuf)
  {
    if (data != imgdata) free(data);
    return 0;
  }

  for (i = 0; i < width * height; i++)
  {
    pixbuf[i * dst_channels]     = data[i * channels + 2];
    pixbuf[i * dst_channels + 1] = data[i * channels + 1];
    pixbuf[i * dst_channels + 2] = data[i * channels];
    if (!is_jpeg)
      pixbuf[i * 4 + 3] = (channels == 4) ? data[i * channels + 3] : 255;
  }

  if (data != imgdata) free(data);

  hr = CoCreateInstance(&CLSID_WICImagingFactory, NULL, CLSCTX_INPROC_SERVER, &IID_IWICImagingFactory, (void**)&factory);
  if (FAILED(hr)) { free(pixbuf); return 0; }

  hr = IWICImagingFactory_CreateEncoder(factory, container, NULL, &encoder);
  if (FAILED(hr)) { free(pixbuf); IWICImagingFactory_Release(factory); return 0; }

  hr = IWICBitmapEncoder_Initialize(encoder, stream, WICBitmapEncoderNoCache);
  if (FAILED(hr)) goto cleanup;

  hr = IWICBitmapEncoder_CreateNewFrame(encoder, &frame, &props);
  if (FAILED(hr)) goto cleanup;

  if (is_jpeg && props)
  {
    PROPBAG2 option = {0};
    VARIANT varValue;
    const char* q = IupGetGlobal("IMAGESAVEQUALITY");
    float quality = 0.85f;
    if (q && iupStrToFloat(q, &quality))
      quality /= 100.0f;

    option.pstrName = L"ImageQuality";
    VariantInit(&varValue);
    varValue.vt = VT_R4;
    varValue.fltVal = quality;
    IPropertyBag2_Write(props, 1, &option, &varValue);
  }

  hr = IWICBitmapFrameEncode_Initialize(frame, props);
  if (FAILED(hr)) goto cleanup;

  hr = IWICBitmapFrameEncode_SetSize(frame, width, height);
  if (FAILED(hr)) goto cleanup;

  hr = IWICBitmapFrameEncode_SetPixelFormat(frame, &pixelFormat);
  if (FAILED(hr)) goto cleanup;

  hr = IWICBitmapFrameEncode_WritePixels(frame, height, stride, stride * height, pixbuf);
  if (FAILED(hr)) goto cleanup;

  hr = IWICBitmapFrameEncode_Commit(frame);
  if (FAILED(hr)) goto cleanup;

  hr = IWICBitmapEncoder_Commit(encoder);

cleanup:
  free(pixbuf);
  if (frame) IWICBitmapFrameEncode_Release(frame);
  if (props) IPropertyBag2_Release(props);
  if (encoder) IWICBitmapEncoder_Release(encoder);
  IWICImagingFactory_Release(factory);

  return SUCCEEDED(hr) ? 1 : 0;
}

IUP_SDK_API int iupdrvImageSave(unsigned char* imgdata, int width, int height, int bpp, iupColor* colors, int colors_count, const char* filename, const char* format)
{
  IStream* stream = NULL;
  HGLOBAL hGlobal;
  STATSTG stat;
  HANDLE hFile;
  HRESULT hr;
  int ret;
  void* pData;
  DWORD written;

  hr = CreateStreamOnHGlobal(NULL, FALSE, &stream);
  if (FAILED(hr)) return 0;

  ret = iWinImageSaveToStream(imgdata, width, height, bpp, colors, colors_count, format, stream);
  if (!ret)
  {
    IStream_Release(stream);
    return 0;
  }

  hr = GetHGlobalFromStream(stream, &hGlobal);
  if (FAILED(hr))
  {
    IStream_Release(stream);
    return 0;
  }

  hr = IStream_Stat(stream, &stat, STATFLAG_NONAME);
  if (FAILED(hr))
  {
    IStream_Release(stream);
    GlobalFree(hGlobal);
    return 0;
  }

  hFile = CreateFileW(iupwinStrToSystemFilename(filename), GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
  if (hFile == INVALID_HANDLE_VALUE)
  {
    IStream_Release(stream);
    GlobalFree(hGlobal);
    return 0;
  }

  pData = GlobalLock(hGlobal);
  WriteFile(hFile, pData, stat.cbSize.LowPart, &written, NULL);
  GlobalUnlock(hGlobal);
  CloseHandle(hFile);

  IStream_Release(stream);
  GlobalFree(hGlobal);
  return (written == stat.cbSize.LowPart) ? 1 : 0;
}

IUP_SDK_API unsigned char* iupdrvImageSaveToBuffer(unsigned char* imgdata, int width, int height, int bpp, iupColor* colors, int colors_count, const char* format, int* size)
{
  IStream* stream = NULL;
  HRESULT hr;
  HGLOBAL hGlobal;
  STATSTG stat;
  unsigned char* result;
  void* pData;

  hr = CreateStreamOnHGlobal(NULL, FALSE, &stream);
  if (FAILED(hr)) return NULL;

  if (!iWinImageSaveToStream(imgdata, width, height, bpp, colors, colors_count, format, stream))
  {
    IStream_Release(stream);
    return NULL;
  }

  hr = GetHGlobalFromStream(stream, &hGlobal);
  if (FAILED(hr))
  {
    IStream_Release(stream);
    return NULL;
  }

  hr = IStream_Stat(stream, &stat, STATFLAG_NONAME);
  if (FAILED(hr))
  {
    IStream_Release(stream);
    GlobalFree(hGlobal);
    return NULL;
  }

  *size = (int)stat.cbSize.LowPart;
  result = (unsigned char*)malloc(*size);
  if (!result)
  {
    IStream_Release(stream);
    GlobalFree(hGlobal);
    return NULL;
  }

  pData = GlobalLock(hGlobal);
  memcpy(result, pData, *size);
  GlobalUnlock(hGlobal);

  IStream_Release(stream);
  GlobalFree(hGlobal);
  return result;
}

IUP_SDK_API int iupdrvGetIconPixels(Ihandle* ih, const char* value, int* width, int* height, unsigned char** pixels)
{
  Ihandle* image;
  unsigned char* imgdata;
  unsigned char* dst;
  int w, h, channels, bpp;
  int x, y;

  (void)ih;

  if (!value)
    return 0;

  image = IupGetHandle(value);
  if (!image)
    return 0;

  imgdata = (unsigned char*)iupAttribGet(image, "WID");
  if (!imgdata)
    return 0;

  w = image->currentwidth;
  h = image->currentheight;
  channels = iupAttribGetInt(image, "CHANNELS");
  bpp = iupAttribGetInt(image, "BPP");

  if (w <= 0 || h <= 0)
    return 0;

  dst = (unsigned char*)malloc((size_t)w * h * 4);
  if (!dst)
    return 0;

  if (bpp == 32 && channels == 4)
  {
    for (y = 0; y < h; y++)
    {
      for (x = 0; x < w; x++)
      {
        int src_offset = (y * w + x) * 4;
        int dst_offset = (y * w + x) * 4;
        unsigned char r = imgdata[src_offset + 0];
        unsigned char g = imgdata[src_offset + 1];
        unsigned char b = imgdata[src_offset + 2];
        unsigned char a = imgdata[src_offset + 3];

        dst[dst_offset + 0] = a;
        dst[dst_offset + 1] = r;
        dst[dst_offset + 2] = g;
        dst[dst_offset + 3] = b;
      }
    }
  }
  else if (bpp == 24 && channels == 3)
  {
    for (y = 0; y < h; y++)
    {
      for (x = 0; x < w; x++)
      {
        int src_offset = (y * w + x) * 3;
        int dst_offset = (y * w + x) * 4;
        unsigned char r = imgdata[src_offset + 0];
        unsigned char g = imgdata[src_offset + 1];
        unsigned char b = imgdata[src_offset + 2];

        dst[dst_offset + 0] = 255;
        dst[dst_offset + 1] = r;
        dst[dst_offset + 2] = g;
        dst[dst_offset + 3] = b;
      }
    }
  }
  else
  {
    free(dst);
    return 0;
  }

  *width = w;
  *height = h;
  *pixels = dst;
  return 1;
}
