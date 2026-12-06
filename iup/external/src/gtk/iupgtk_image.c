/** \file
 * \brief Image Resource.
 *
 * See Copyright Notice in "iup.h"
 */

#include <gtk/gtk.h>

#include <stdlib.h>
#include <memory.h>
#include <string.h>

#include "iup.h"

#include "iup_object.h"
#include "iup_attrib.h"
#include "iup_str.h"
#include "iup_image.h"

#include "iupgtk_drv.h"


IUP_SDK_API void iupdrvImageGetData(void* handle, unsigned char* imgdata)
{
  GdkPixbuf* pixbuf = (GdkPixbuf*)handle;
  int w, h, y, bpp;
  guchar* pixdata, *pixline_data;
  int rowstride;
  unsigned char* line_data;

  if (!iupdrvImageGetInfo(handle, &w, &h, &bpp))
    return;

  if (bpp == 8)
    return;

  pixdata = gdk_pixbuf_get_pixels(pixbuf);
  rowstride = gdk_pixbuf_get_rowstride(pixbuf);

  /* pixels are packed and top-bottom in this imgdata */
  int channels = bpp / 8;
  int line_size = w * channels;
  for (y = 0; y<h; y++)
  {
    line_data = imgdata + y * line_size;
    pixline_data = pixdata + y * rowstride;
    memcpy(line_data, pixline_data, line_size);
  }
}


IUP_SDK_API void* iupdrvImageCreateImage(Ihandle* ih, const char* bgcolor, int make_inactive)
{
  GdkPixbuf* pixbuf;
  guchar* pixdata, *pixline_data;
  int rowstride, channels;
  unsigned char* imgdata, *line_data, bg_r=0, bg_g=0, bg_b=0;
  int x, y, bpp, colors_count = 0, has_alpha = 0;
  iupColor colors[256];

  bpp = iupAttribGetInt(ih, "BPP");

  if (bpp == 8)
    has_alpha = iupImageInitColorTable(ih, colors, &colors_count);
  else if (bpp == 32)
    has_alpha = 1;

  pixbuf = gdk_pixbuf_new(GDK_COLORSPACE_RGB, has_alpha, 8, ih->currentwidth, ih->currentheight);
  if (!pixbuf)
    return NULL;

  pixdata = gdk_pixbuf_get_pixels(pixbuf);
  rowstride = gdk_pixbuf_get_rowstride(pixbuf);
  channels = gdk_pixbuf_get_n_channels(pixbuf);
  imgdata = (unsigned char*)iupAttribGetStr(ih, "WID");

  if (make_inactive)
    iupStrToRGB(bgcolor, &bg_r, &bg_g, &bg_b);

  if (bpp == 8)
  {
    if (make_inactive)
    {
      int i;

      for (i=0;i<colors_count;i++)
      {
        if (colors[i].a == 0)
        {
          colors[i].r = bg_r;
          colors[i].g = bg_g;
          colors[i].b = bg_b;
          colors[i].a = 255;
        }

        iupImageColorMakeInactive(&(colors[i].r), &(colors[i].g), &(colors[i].b), bg_r, bg_g, bg_b);
      }
    }

    for (y=0; y<ih->currentheight; y++)
    {
      pixline_data = pixdata + y * rowstride;
      line_data = imgdata + y * ih->currentwidth;

      for (x=0; x<ih->currentwidth; x++)
      {
        unsigned char index = line_data[x];
        iupColor* c = &colors[index];
        guchar* r = &pixline_data[channels*x],
               *g = r+1,
               *b = g+1,
               *a = b+1;

        *r = c->r;
        *g = c->g;
        *b = c->b;

        if (has_alpha)
          *a = c->a;
      }
    }
  }
  else /* bpp == 32 or bpp == 24 */
  {
    for (y=0; y<ih->currentheight; y++)
    {
      pixline_data = pixdata + y * rowstride;
      line_data = imgdata + y * ih->currentwidth*channels;

      memcpy(pixline_data, line_data, ih->currentwidth*channels);

      if (make_inactive)
      {
        for (x=0; x<ih->currentwidth; x++)
        {
          guchar* r = &pixline_data[channels*x],
                 *g = r+1,
                 *b = g+1,
                 *a = b+1;

          if (has_alpha)
          {
            if (*a != 255)
            {
              *r = iupALPHABLEND(*r, bg_r, *a);
              *g = iupALPHABLEND(*g, bg_g, *a);
              *b = iupALPHABLEND(*b, bg_b, *a);
            }
            else
              *a = 255;
          }

          iupImageColorMakeInactive(r, g, b, bg_r, bg_g, bg_b);
        }
      }
    }
  }

  iupgtkPixbufSetScale(pixbuf, iupRound(iupImageGetPixelScale(ih)));

  return pixbuf;
}

IUP_DRV_API void iupgtkPixbufSetScale(GdkPixbuf* pixbuf, int scale)
{
#if GTK_CHECK_VERSION(3, 10, 0)
  if (pixbuf && scale > 1)
    g_object_set_data(G_OBJECT(pixbuf), "_IUPGTK_SCALE", GINT_TO_POINTER(scale));
#else
  (void)pixbuf;
  (void)scale;
#endif
}

IUP_DRV_API int iupgtkPixbufGetScale(GdkPixbuf* pixbuf)
{
  int scale = pixbuf ? GPOINTER_TO_INT(g_object_get_data(G_OBJECT(pixbuf), "_IUPGTK_SCALE")) : 0;
  return scale > 1 ? scale : 1;
}

IUP_DRV_API void iupgtkPixbufGetSize(GdkPixbuf* pixbuf, int* w, int* h)
{
  int scale = iupgtkPixbufGetScale(pixbuf);
  if (w) *w = iupRound((double)gdk_pixbuf_get_width(pixbuf) / scale);
  if (h) *h = iupRound((double)gdk_pixbuf_get_height(pixbuf) / scale);
}

IUP_DRV_API GdkPixbuf* iupgtkPixbufFitHeight(GdkPixbuf* pixbuf, int height)
{
  int scale = iupgtkPixbufGetScale(pixbuf);
  int img_w, img_h;
  GdkPixbuf* scaled;

  iupgtkPixbufGetSize(pixbuf, &img_w, &img_h);
  if (img_h <= height || height <= 0)
    return NULL;

  scaled = gdk_pixbuf_scale_simple(pixbuf, ((img_w * height) / img_h) * scale, height * scale, GDK_INTERP_BILINEAR);
  iupgtkPixbufSetScale(scaled, scale);
  return scaled;
}

#if GTK_CHECK_VERSION(3, 10, 0)
static cairo_surface_t* gtkPixbufGetSurface(GdkPixbuf* pixbuf)
{
  cairo_surface_t* surface = (cairo_surface_t*)g_object_get_data(G_OBJECT(pixbuf), "_IUPGTK_SURFACE");
  if (!surface)
  {
    surface = gdk_cairo_surface_create_from_pixbuf(pixbuf, iupgtkPixbufGetScale(pixbuf), NULL);
    g_object_set_data_full(G_OBJECT(pixbuf), "_IUPGTK_SURFACE", surface, (GDestroyNotify)cairo_surface_destroy);
  }
  return surface;
}
#endif

IUP_DRV_API void iupgtkImageSetPixbuf(GtkImage* image, GdkPixbuf* pixbuf)
{
#if GTK_CHECK_VERSION(3, 10, 0)
  if (iupgtkPixbufGetScale(pixbuf) > 1)
  {
    gtk_image_set_from_surface(image, gtkPixbufGetSurface(pixbuf));
    g_object_set_data(G_OBJECT(image), "_IUPGTK_PIXBUF", pixbuf);
    return;
  }
  g_object_set_data(G_OBJECT(image), "_IUPGTK_PIXBUF", NULL);
#endif
  gtk_image_set_from_pixbuf(image, pixbuf);
}

IUP_DRV_API GdkPixbuf* iupgtkImageGetPixbuf(GtkImage* image)
{
#if GTK_CHECK_VERSION(3, 10, 0)
  GdkPixbuf* pixbuf = (GdkPixbuf*)g_object_get_data(G_OBJECT(image), "_IUPGTK_PIXBUF");
  if (pixbuf && gtk_image_get_storage_type(image) == GTK_IMAGE_SURFACE)
    return pixbuf;
  if (gtk_image_get_storage_type(image) != GTK_IMAGE_PIXBUF)
    return NULL;
#endif
  return gtk_image_get_pixbuf(image);
}

IUP_DRV_API GtkWidget* iupgtkImageNewFromPixbuf(GdkPixbuf* pixbuf)
{
  GtkWidget* image = gtk_image_new();
  iupgtkImageSetPixbuf((GtkImage*)image, pixbuf);
  return image;
}

IUP_DRV_API void iupgtkCellRendererSetPixbuf(GtkCellRenderer* renderer, GdkPixbuf* pixbuf)
{
#if GTK_CHECK_VERSION(3, 10, 0)
  if (iupgtkPixbufGetScale(pixbuf) > 1)
  {
    g_object_set(G_OBJECT(renderer), "surface", gtkPixbufGetSurface(pixbuf), NULL);
    return;
  }
#endif
  g_object_set(G_OBJECT(renderer), "pixbuf", pixbuf, NULL);
}

IUP_SDK_API void* iupdrvImageCreateIcon(Ihandle* ih)
{
  return iupdrvImageCreateImage(ih, NULL, 0);
}

IUP_SDK_API void* iupdrvImageCreateCursor(Ihandle* ih)
{
  GdkCursor* cursor;

  int hx=0, hy=0;
  iupStrToIntInt(iupAttribGet(ih, "HOTSPOT"), &hx, &hy, ':');

#if !GTK_CHECK_VERSION(3, 0, 0) && !defined(GDK_DISABLE_DEPRECATED)  /* not supported in GTK3 or when GDK deprecated APIs are disabled */
  if (iupAttribGetInt(ih, "BPP") == 8 && !iupAttribGet(ih, "3"))
  {
    GdkPixmap* source, *mask;
    GdkColor fg, bg;
    unsigned char r, g, b;
    char* sbits, *mbits, *sb, *mb;
    int y, x, line_size = (ih->currentwidth+7)/8;
    int size_bytes = line_size*ih->currentheight;
    unsigned char* imgdata = (unsigned char*)iupAttribGetStr(ih, "WID");

    r = 255; g = 255; b = 255;
    iupStrToRGB(iupAttribGet(ih, "1"), &r, &g, &b );
    iupgdkColorSetRGB(&fg, r, g, b);

    r = 0; g = 0; b = 0;
    iupStrToRGB(iupAttribGet(ih, "2"), &r, &g, &b );
    iupgdkColorSetRGB(&bg, r, g, b);

    sbits = (char*)malloc(2*size_bytes);
    if (!sbits) return NULL;
    memset(sbits, 0, 2*size_bytes);
    mbits = sbits + size_bytes;

    sb = sbits;
    mb = mbits;
    for (y=0; y<ih->currentheight; y++)
    {
      for (x=0; x<ih->currentwidth; x++)
      {
        int byte = x/8;
        int bit = x%8;
        int index = (int)imgdata[y*ih->currentwidth+x];
        /* index==0 is transparent */
        if (index == 1)
          sb[byte] = (char)(sb[byte] | (1<<bit));
        if (index != 0)
          mb[byte] = (char)(mb[byte] | (1<<bit));
      }

      sb += line_size;
      mb += line_size;
    }

    source = gdk_bitmap_create_from_data(NULL, sbits, ih->currentwidth, ih->currentheight);
    mask = gdk_bitmap_create_from_data(NULL, mbits, ih->currentwidth, ih->currentheight);

    cursor = gdk_cursor_new_from_pixmap(source, mask, &fg, &bg, hx, hy);

    g_object_unref(source);
    g_object_unref(mask);
    free(sbits);
  }
  else
#endif
  {
    GdkPixbuf* pixbuf = iupdrvImageCreateImage(ih, NULL, 0);
    cursor = gdk_cursor_new_from_pixbuf(gdk_display_get_default(), pixbuf, hx, hy);
    g_object_unref(pixbuf);
  }

  return cursor;
}

#if !GTK_CHECK_VERSION(3, 10, 0) /* Stock Items deprecated in GTK 3.10 */
static GdkPixbuf* gtkImageRenderPixbuf(GtkIconSet* icon_set, int render_icon_size, int dir)
{
  GdkPixbuf* pixbuf;

  GtkStyle* style = gtk_style_new();
  pixbuf = gtk_icon_set_render_icon(icon_set, style, dir, GTK_STATE_NORMAL, render_icon_size, NULL, NULL);
  g_object_unref(style);

  return pixbuf;
}

static GdkPixbuf* gtkImageLoadFactoryIcon(const char* name, int render_icon_size)
{
  GdkPixbuf* pixbuf = NULL;
  GtkIconSet* icon_set = gtk_icon_factory_lookup_default(name);
  if (icon_set)
    pixbuf = gtkImageRenderPixbuf(icon_set, render_icon_size, GTK_TEXT_DIR_NONE);
  else
  {
    if (strstr(name, "-ltr")!=0)
    {
      char sname[50];
      size_t slen;
      iupStrCopyN(sname, sizeof(sname), name);
      slen = strlen(sname);
      if (slen >= 4)
        sname[slen - 4] = 0;  /* remove the suffix and try again */

      icon_set = gtk_icon_factory_lookup_default(sname);
      if (icon_set)
      {
        pixbuf = gtkImageRenderPixbuf(icon_set, render_icon_size, GTK_TEXT_DIR_LTR);
        if (!pixbuf)
          pixbuf = gtkImageRenderPixbuf(icon_set, render_icon_size, GTK_TEXT_DIR_NONE);
      }
    }
    else if (strstr(name, "-rtl")!=0)
    {
      char sname[50];
      size_t slen;
      iupStrCopyN(sname, sizeof(sname), name);
      slen = strlen(sname);
      if (slen >= 4)
        sname[slen - 4] = 0;  /* remove the suffix and try again */

      icon_set = gtk_icon_factory_lookup_default(sname);
      if (icon_set)
      {
        pixbuf = gtkImageRenderPixbuf(icon_set, render_icon_size, GTK_TEXT_DIR_RTL);
        if (!pixbuf)
          pixbuf = gtkImageRenderPixbuf(icon_set, render_icon_size, GTK_TEXT_DIR_NONE);
      }
    }
  }

  return pixbuf;
}

static GtkIconSize gtkImageGetRenderIconSize(int stock_size)
{
  if (stock_size <= 16)
    return GTK_ICON_SIZE_MENU;
  else if (stock_size <= 24)
    return GTK_ICON_SIZE_LARGE_TOOLBAR;
  else if (stock_size <= 32)
    return GTK_ICON_SIZE_DND;
  else
    return GTK_ICON_SIZE_DIALOG;
}
#endif /* GTK < 3.10 */

IUP_SDK_API void* iupdrvImageLoad(const char* name, int type)
{
  if (type == IUPIMAGE_CURSOR)
    return gdk_cursor_new_from_name(gdk_display_get_default(), name);
  else /* IUPIMAGE_IMAGE or IUPIMAGE_ICON */
  {
    GdkPixbuf* pixbuf = NULL;
    GtkIconTheme* icon_theme;
    GError* error;
    int stock_size = iupImageStockGetSize();

    /* default approach */
    icon_theme = gtk_icon_theme_get_default();
    if (icon_theme)
    {
      error = NULL;
      pixbuf = gtk_icon_theme_load_icon(icon_theme, name, stock_size, 0, &error);
      if (error) g_error_free(error);
    }

    if (!pixbuf)
    {
#if GTK_CHECK_VERSION(3, 10, 0)
      /* approach for GTK version >= 3.10 */
      if (iupStrEqualPartial(name, "gtk-"))
      {
        /* try just removing the prefix */
        error = NULL;
        pixbuf = gtk_icon_theme_load_icon(icon_theme, name+4, stock_size, 0, &error);
        if (error) g_error_free(error);

        if (!pixbuf)
        {
          /* try the new names */
#define IUP_GTK_STOCK_NAMES 6
          int i;
          const char* old_names[IUP_GTK_STOCK_NAMES] = { "find", "sort-ascending", "sort-descending", "zoom-fit", "zoom-100", "media-play-rtl" };
          const char* new_names[IUP_GTK_STOCK_NAMES] = { "edit-find", "view-sort-ascending", "view-sort-descending", "zoom-fit-best", "zoom-original", "media-playback-start-rtl" };

          for (i = 0; i < IUP_GTK_STOCK_NAMES; i++)
          {
            if (iupStrEqual(name+4, old_names[i]))
            {
              error = NULL;
              pixbuf = gtk_icon_theme_load_icon(icon_theme, new_names[i], stock_size, 0, &error);
              if (error) g_error_free(error);
              break;
            }
          }
        }
      }
#else
      /* approach for newer GTK version but less than 3.10 */
      GtkIconSize render_icon_size = gtkImageGetRenderIconSize(stock_size);
      pixbuf = gtkImageLoadFactoryIcon(name, render_icon_size);
#endif
    }

    if (!pixbuf)
    {
      error = NULL;
      pixbuf = gdk_pixbuf_new_from_file(iupgtkStrConvertToSystem(name), &error);  /* filename here is in UTF-8, do NOT use iupgtkStrConvertToFilename */
      if (error) g_error_free(error);
    }

    return pixbuf;
  }
}

IUP_SDK_API void* iupdrvImageLoadFromBuffer(const unsigned char* data, int size)
{
  GdkPixbuf* pixbuf = NULL;
  GdkPixbufLoader* loader = gdk_pixbuf_loader_new();
  gboolean written = gdk_pixbuf_loader_write(loader, data, (gsize)size, NULL);

  if (gdk_pixbuf_loader_close(loader, NULL) && written)
  {
    pixbuf = gdk_pixbuf_loader_get_pixbuf(loader);
    if (pixbuf)
      g_object_ref(pixbuf);
  }

  g_object_unref(loader);
  return pixbuf;
}

IUP_SDK_API int iupdrvImageGetInfo(void* handle, int* w, int* h, int* bpp)
{
  GdkPixbuf* pixbuf = (GdkPixbuf*)handle;
  if (!GDK_IS_PIXBUF(pixbuf))
  {
    if (w) *w = 0;
    if (h) *h = 0;
    if (bpp) *bpp = 0;
    return 0;
  }
  if (w) *w = gdk_pixbuf_get_width(pixbuf);
  if (h) *h = gdk_pixbuf_get_height(pixbuf);
  if (bpp) *bpp = iupImageNormBpp(gdk_pixbuf_get_bits_per_sample(pixbuf)*gdk_pixbuf_get_n_channels(pixbuf));
  return 1;
}

IUP_SDK_API int iupdrvImageGetRawInfo(void* handle, int* w, int* h, int* bpp, iupColor* colors, int* colors_count)
{
  /* GdkPixbuf are only 24 bpp or 32 bpp */
  (void)colors;
  (void)colors_count;
  return iupdrvImageGetInfo(handle, w, h, bpp);
}

IUP_SDK_API void iupdrvImageDestroy(void* handle, int type)
{
#if !GTK_CHECK_VERSION(3, 0, 0)
  if (type == IUPIMAGE_CURSOR)
    gdk_cursor_unref((GdkCursor*)handle);
  else
#endif
    g_object_unref(handle);
  (void)type;
}

static unsigned char* iGtkImageExpandPalette(unsigned char* imgdata, int width, int height, iupColor* colors, int colors_count)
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

static GdkPixbuf* iGtkImageCreatePixbuf(unsigned char* imgdata, int width, int height, int bpp, iupColor* colors, int colors_count)
{
  unsigned char* data = imgdata;
  GdkPixbuf* pixbuf;
  gboolean has_alpha = FALSE;
  int channels = 3;

  if (bpp == 8)
  {
    data = iGtkImageExpandPalette(imgdata, width, height, colors, colors_count);
    if (!data) return NULL;
    has_alpha = TRUE;
    channels = 4;
  }
  else if (bpp == 32)
  {
    has_alpha = TRUE;
    channels = 4;
  }

  pixbuf = gdk_pixbuf_new(GDK_COLORSPACE_RGB, has_alpha, 8, width, height);
  if (pixbuf)
  {
    guchar* pixdata = gdk_pixbuf_get_pixels(pixbuf);
    int rowstride = gdk_pixbuf_get_rowstride(pixbuf);
    int src_stride = width * channels;
    int y;

    for (y = 0; y < height; y++)
      memcpy(pixdata + y * rowstride, data + y * src_stride, src_stride);
  }

  if (bpp == 8)
    free(data);

  return pixbuf;
}

static const char* iGtkImageGetType(const char* format)
{
  if (iupStrEqualNoCase(format, "PNG"))  return "png";
  if (iupStrEqualNoCase(format, "JPEG")) return "jpeg";
  if (iupStrEqualNoCase(format, "BMP"))  return "bmp";
  return NULL;
}

IUP_SDK_API int iupdrvImageSave(unsigned char* imgdata, int width, int height, int bpp, iupColor* colors, int colors_count, const char* filename, const char* format)
{
  GdkPixbuf* pixbuf;
  GError* error = NULL;
  gboolean ret;
  const char* type = iGtkImageGetType(format);
  if (!type) return 0;

  pixbuf = iGtkImageCreatePixbuf(imgdata, width, height, bpp, colors, colors_count);
  if (!pixbuf) return 0;

  if (iupStrEqualNoCase(format, "JPEG"))
  {
    char quality[16];
    const char* q = IupGetGlobal("IMAGESAVEQUALITY");
    if (!q) q = "85";
    iupStrCopyN(quality, sizeof(quality), q);
    ret = gdk_pixbuf_save(pixbuf, filename, type, &error, "quality", quality, NULL);
  }
  else
    ret = gdk_pixbuf_save(pixbuf, filename, type, &error, NULL);

  if (error) g_error_free(error);
  g_object_unref(pixbuf);
  return ret ? 1 : 0;
}

IUP_SDK_API unsigned char* iupdrvImageSaveToBuffer(unsigned char* imgdata, int width, int height, int bpp, iupColor* colors, int colors_count, const char* format, int* size)
{
  GdkPixbuf* pixbuf;
  GError* error = NULL;
  gboolean ret;
  gchar* buffer = NULL;
  gsize buffer_size = 0;
  unsigned char* result;
  const char* type = iGtkImageGetType(format);
  if (!type) return NULL;

  pixbuf = iGtkImageCreatePixbuf(imgdata, width, height, bpp, colors, colors_count);
  if (!pixbuf) return NULL;

  if (iupStrEqualNoCase(format, "JPEG"))
  {
    char quality[16];
    const char* q = IupGetGlobal("IMAGESAVEQUALITY");
    if (!q) q = "85";
    iupStrCopyN(quality, sizeof(quality), q);
    ret = gdk_pixbuf_save_to_buffer(pixbuf, &buffer, &buffer_size, type, &error, "quality", quality, NULL);
  }
  else
    ret = gdk_pixbuf_save_to_buffer(pixbuf, &buffer, &buffer_size, type, &error, NULL);

  g_object_unref(pixbuf);

  if (!ret || !buffer)
  {
    if (error) g_error_free(error);
    return NULL;
  }

  if (error) g_error_free(error);

  result = (unsigned char*)malloc(buffer_size);
  if (!result)
  {
    g_free(buffer);
    return NULL;
  }

  memcpy(result, buffer, buffer_size);
  g_free(buffer);

  *size = (int)buffer_size;
  return result;
}

IUP_SDK_API int iupdrvGetIconPixels(Ihandle* ih, const char* value, int* width, int* height, unsigned char** pixels)
{
  GdkPixbuf* pixbuf;
  int w, h, rowstride, n_channels;
  guchar* src;
  gboolean has_alpha;
  int x, y;
  unsigned char* dst;

  (void)ih;

  if (!value)
    return 0;

  pixbuf = (GdkPixbuf*)iupImageGetIcon(value);
  if (!pixbuf)
    return 0;

  w = gdk_pixbuf_get_width(pixbuf);
  h = gdk_pixbuf_get_height(pixbuf);
  rowstride = gdk_pixbuf_get_rowstride(pixbuf);
  n_channels = gdk_pixbuf_get_n_channels(pixbuf);
  src = gdk_pixbuf_get_pixels(pixbuf);
  has_alpha = gdk_pixbuf_get_has_alpha(pixbuf);

  dst = (unsigned char*)malloc((size_t)w * h * 4);
  if (!dst)
    return 0;

  for (y = 0; y < h; y++)
  {
    for (x = 0; x < w; x++)
    {
      guchar* pixel = src + y * rowstride + x * n_channels;
      int offset = (y * w + x) * 4;

      dst[offset + 0] = has_alpha ? pixel[3] : 0xff;  /* A */
      dst[offset + 1] = pixel[0];                      /* R */
      dst[offset + 2] = pixel[1];                      /* G */
      dst[offset + 3] = pixel[2];                      /* B */
    }
  }

  *width = w;
  *height = h;
  *pixels = dst;

  return 1;
}
