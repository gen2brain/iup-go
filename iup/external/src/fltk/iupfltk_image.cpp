/** \file
 * \brief Image Resource - FLTK Implementation
 *
 * See Copyright Notice in "iup.h"
 */

#include <FL/Fl.H>
#include <FL/Fl_Shared_Image.H>
#include <FL/Fl_PNG_Image.H>
#include <FL/Fl_JPEG_Image.H>
#include <FL/Fl_BMP_Image.H>
#include <FL/Fl_GIF_Image.H>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <new>

extern "C" {
#include "iup.h"
#include "iupcbs.h"
#include "iup_object.h"
#include "iup_attrib.h"
#include "iup_str.h"
#include "iup_image.h"
}

/****************************************************************************
 * Image Data Extraction
 ****************************************************************************/

extern "C" IUP_SDK_API void iupdrvImageGetData(void* handle, unsigned char* imgdata)
{
  auto* image = static_cast<Fl_RGB_Image*>(handle);

  if (!image || !image->data() || !image->data()[0])
    return;

  int w = image->data_w();
  int h = image->data_h();
  int d = image->d();
  const auto* src = reinterpret_cast<const unsigned char*>(image->data()[0]);
  int ld = image->ld();
  if (ld == 0) ld = w * d;

  int channels = (d >= 4) ? 4 : 3;
  int line_size = w * channels;

  for (int y = 0; y < h; y++)
  {
    const unsigned char* src_line = src + y * ld;
    unsigned char* dst_line = imgdata + y * line_size;

    for (int x = 0; x < w; x++)
    {
      dst_line[x * channels + 0] = src_line[x * d + 0];
      dst_line[x * channels + 1] = src_line[x * d + 1];
      dst_line[x * channels + 2] = src_line[x * d + 2];
      if (channels == 4)
        dst_line[x * channels + 3] = (d >= 4) ? src_line[x * d + 3] : 255;
    }
  }
}

/****************************************************************************
 * Image Creation from IUP Image
 ****************************************************************************/

extern "C" IUP_SDK_API void* iupdrvImageCreateImage(Ihandle* ih, const char* bgcolor, int make_inactive)
{
  int bpp, colors_count = 0, has_alpha = 0;
  iupColor colors[256];
  unsigned char bg_r = 0, bg_g = 0, bg_b = 0;
  int flat_alpha = iupAttribGetBoolean(ih, "FLAT_ALPHA");

  bpp = iupAttribGetInt(ih, "BPP");

  if (bpp == 8)
    has_alpha = iupImageInitColorTable(ih, colors, &colors_count);
  else if (bpp == 32)
    has_alpha = 1;

  int channels = has_alpha ? 4 : 3;

  auto* data = new (std::nothrow) unsigned char[static_cast<size_t>(ih->currentwidth) * ih->currentheight * channels];
  if (!data)
    return nullptr;

  auto* imgdata = reinterpret_cast<unsigned char*>(iupAttribGetStr(ih, "WID"));

  if (make_inactive || flat_alpha)
    iupStrToRGB(bgcolor, &bg_r, &bg_g, &bg_b);

  if (bpp == 8)
  {
    if (make_inactive)
    {
      for (int i = 0; i < colors_count; i++)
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

    for (int y = 0; y < ih->currentheight; y++)
    {
      unsigned char* line_data = imgdata + y * ih->currentwidth;
      unsigned char* dst = data + y * ih->currentwidth * channels;

      for (int x = 0; x < ih->currentwidth; x++)
      {
        unsigned char index = line_data[x];
        iupColor* c = &colors[index];

        dst[x * channels + 0] = c->r;
        dst[x * channels + 1] = c->g;
        dst[x * channels + 2] = c->b;
        if (channels == 4)
          dst[x * channels + 3] = c->a;
      }
    }
  }
  else
  {
    int src_channels = (bpp == 32) ? 4 : 3;

    for (int y = 0; y < ih->currentheight; y++)
    {
      unsigned char* line_data = imgdata + y * ih->currentwidth * src_channels;
      unsigned char* dst = data + y * ih->currentwidth * channels;

      for (int x = 0; x < ih->currentwidth; x++)
      {
        unsigned char r = line_data[x * src_channels + 0];
        unsigned char g = line_data[x * src_channels + 1];
        unsigned char b = line_data[x * src_channels + 2];
        unsigned char a = (bpp == 32) ? line_data[x * src_channels + 3] : 255;

        if (flat_alpha && has_alpha && a != 255)
        {
          r = iupALPHABLEND(r, bg_r, a);
          g = iupALPHABLEND(g, bg_g, a);
          b = iupALPHABLEND(b, bg_b, a);
          a = 255;
        }

        if (make_inactive)
        {
          if (has_alpha && a != 255)
          {
            r = iupALPHABLEND(r, bg_r, a);
            g = iupALPHABLEND(g, bg_g, a);
            b = iupALPHABLEND(b, bg_b, a);
            a = 255;
          }

          iupImageColorMakeInactive(&r, &g, &b, bg_r, bg_g, bg_b);
        }

        dst[x * channels + 0] = r;
        dst[x * channels + 1] = g;
        dst[x * channels + 2] = b;
        if (channels == 4)
          dst[x * channels + 3] = a;
      }
    }
  }

  auto* image = new Fl_RGB_Image(data, ih->currentwidth, ih->currentheight, channels);
  image->alloc_array = 1;

  double scale = iupImageGetPixelScale(ih);
  if (scale != 1.0)
    image->scale(iupRound(ih->currentwidth / scale), iupRound(ih->currentheight / scale), 0, 1);

  if (make_inactive || (has_alpha && flat_alpha))
    iupAttribSet(ih, "_IUP_BGCOLOR_DEPEND", "1");

  IFvs cb = reinterpret_cast<IFvs>(IupGetFunction("IMAGECREATE_CB"));
  if (cb)
    cb(image, const_cast<char*>("Fl_RGB_Image"));

  return image;
}

extern "C" IUP_SDK_API void* iupdrvImageCreateIcon(Ihandle* ih)
{
  return iupdrvImageCreateImage(ih, nullptr, 0);
}

extern "C" IUP_SDK_API void* iupdrvImageCreateCursor(Ihandle* ih)
{
  return iupdrvImageCreateImage(ih, nullptr, 0);
}

/****************************************************************************
 * Image Loading
 ****************************************************************************/

static Fl_RGB_Image* fltkImageCopyRGB(const Fl_Image* image)
{
  int w = image->data_w();
  int h = image->data_h();
  int d = image->d();
  int out_d = (d == 2 || d == 4) ? 4 : 3;

  if (d < 1 || d > 4 || !image->data() || !image->data()[0])
    return nullptr;

  const auto* src = reinterpret_cast<const unsigned char*>(image->data()[0]);
  int ld = image->ld();
  if (ld == 0) ld = w * d;

  auto* data = new (std::nothrow) unsigned char[static_cast<size_t>(w) * h * out_d];
  if (!data)
    return nullptr;

  for (int y = 0; y < h; y++)
  {
    const unsigned char* line = src + y * ld;
    unsigned char* dst = data + static_cast<size_t>(y) * w * out_d;
    if (d >= 3)
      memcpy(dst, line, static_cast<size_t>(w) * d);
    else
    {
      for (int x = 0; x < w; x++, dst += out_d, line += d)
      {
        dst[0] = dst[1] = dst[2] = line[0];
        if (d == 2)
          dst[3] = line[1];
      }
    }
  }

  auto* result = new Fl_RGB_Image(data, w, h, out_d);
  result->alloc_array = 1;
  return result;
}

extern "C" IUP_SDK_API void* iupdrvImageLoad(const char* name, int type)
{
  if (!name)
    return nullptr;

  (void)type;

  fl_register_images();

  Fl_Shared_Image* shared = Fl_Shared_Image::get(name);
  if (!shared)
    return nullptr;

  Fl_RGB_Image* result = shared->d() >= 3 ? fltkImageCopyRGB(shared) : nullptr;
  shared->release();
  if (!result)
    return nullptr;

  IFvs cb = reinterpret_cast<IFvs>(IupGetFunction("IMAGECREATE_CB"));
  if (cb)
    cb(result, const_cast<char*>("Fl_RGB_Image"));

  return result;
}

extern "C" IUP_SDK_API void* iupdrvImageLoadFromBuffer(const unsigned char* data, int size)
{
  Fl_Image* image = nullptr;

  if (size >= 8 && memcmp(data, "\x89PNG", 4) == 0)
    image = new Fl_PNG_Image(nullptr, data, size);
  else if (size >= 3 && data[0] == 0xFF && data[1] == 0xD8 && data[2] == 0xFF)
    image = new Fl_JPEG_Image(nullptr, data, size);
  else if (size >= 2 && data[0] == 'B' && data[1] == 'M')
    image = new Fl_BMP_Image(nullptr, data, size);
  else if (size >= 6 && memcmp(data, "GIF8", 4) == 0)
  {
    auto* gif = new Fl_GIF_Image(nullptr, data, static_cast<size_t>(size));
    if (!gif->fail())
      image = new Fl_RGB_Image(gif);
    delete gif;
  }

  if (!image)
    return nullptr;

  Fl_RGB_Image* result = nullptr;
  if (!image->fail())
    result = fltkImageCopyRGB(image);
  delete image;
  return result;
}

/****************************************************************************
 * Image Information
 ****************************************************************************/

extern "C" IUP_SDK_API int iupdrvImageGetInfo(void* handle, int* w, int* h, int* bpp)
{
  auto* image = static_cast<Fl_RGB_Image*>(handle);

  if (!image)
  {
    if (w) *w = 0;
    if (h) *h = 0;
    if (bpp) *bpp = 0;
    return 0;
  }

  if (w) *w = image->data_w();
  if (h) *h = image->data_h();

  if (bpp)
  {
    int d = image->d();
    if (d >= 4)
      *bpp = iupImageNormBpp(32);
    else if (d == 3)
      *bpp = iupImageNormBpp(24);
    else
      *bpp = iupImageNormBpp(8);
  }

  return 1;
}

extern "C" IUP_SDK_API int iupdrvImageGetRawInfo(void* handle, int* w, int* h, int* bpp, iupColor* colors, int* colors_count)
{
  (void)colors;
  (void)colors_count;
  return iupdrvImageGetInfo(handle, w, h, bpp);
}

/****************************************************************************
 * Image Destruction
 ****************************************************************************/

extern "C" IUP_SDK_API void iupdrvImageDestroy(void* handle, int type)
{
  if (!handle)
    return;

  const char* type_str = "Fl_RGB_Image";
  if (type == IUPIMAGE_CURSOR)
    type_str = "CURSOR";
  else if (type == IUPIMAGE_ICON)
    type_str = "ICON";

  IFvs cb = reinterpret_cast<IFvs>(IupGetFunction("IMAGEDESTROY_CB"));
  if (cb)
    cb(handle, const_cast<char*>(type_str));

  auto* image = static_cast<Fl_RGB_Image*>(handle);
  delete image;
}

/****************************************************************************
 * Image Save
 ****************************************************************************/

static unsigned char* fltkImageToRGB(unsigned char* imgdata, int width, int height, int bpp, iupColor* colors, int colors_count, int* out_channels)
{
  int channels;
  unsigned char* data;

  if (bpp == 8)
  {
    channels = 3;
    data = static_cast<unsigned char*>(malloc(static_cast<size_t>(width) * height * 3));
    if (!data) return nullptr;

    for (int y = 0; y < height; y++)
    {
      for (int x = 0; x < width; x++)
      {
        int idx = imgdata[y * width + x];
        if (idx < colors_count)
        {
          data[(y * width + x) * 3 + 0] = colors[idx].r;
          data[(y * width + x) * 3 + 1] = colors[idx].g;
          data[(y * width + x) * 3 + 2] = colors[idx].b;
        }
      }
    }
  }
  else
  {
    channels = (bpp == 32) ? 4 : 3;
    data = static_cast<unsigned char*>(malloc(static_cast<size_t>(width) * height * channels));
    if (!data) return nullptr;
    memcpy(data, imgdata, static_cast<size_t>(width) * height * channels);
  }

  *out_channels = channels;
  return data;
}

extern "C" IUP_SDK_API int iupdrvImageSave(unsigned char* imgdata, int width, int height, int bpp, iupColor* colors, int colors_count, const char* filename, const char* format)
{
  if (iupStrEqualNoCase(format, "PNG"))
  {
    int channels;
    unsigned char* data = fltkImageToRGB(imgdata, width, height, bpp, colors, colors_count, &channels);
    if (!data) return 0;

    int ret = fl_write_png(filename, data, width, height, channels);
    free(data);
    return (ret == 0) ? 1 : 0;
  }

  if (iupStrEqualNoCase(format, "BMP"))
  {
    int size;
    unsigned char* bmp_data = iupImageWriteBMP(imgdata, width, height, bpp, colors, colors_count, &size);
    if (!bmp_data) return 0;

    FILE* f = fopen(filename, "wb");
    if (!f) { free(bmp_data); return 0; }

    int written = static_cast<int>(fwrite(bmp_data, 1, size, f));
    fclose(f);
    free(bmp_data);
    return (written == size) ? 1 : 0;
  }

  return 0;
}

extern "C" IUP_SDK_API unsigned char* iupdrvImageSaveToBuffer(unsigned char* imgdata, int width, int height, int bpp, iupColor* colors, int colors_count, const char* format, int* size)
{
  if (iupStrEqualNoCase(format, "BMP"))
    return iupImageWriteBMP(imgdata, width, height, bpp, colors, colors_count, size);

  return nullptr;
}

extern "C" IUP_SDK_API int iupdrvGetIconPixels(Ihandle* ih, const char* value, int* width, int* height, unsigned char** pixels)
{
  Fl_RGB_Image* image = nullptr;

  (void)ih;

  if (!value)
    return 0;

  image = static_cast<Fl_RGB_Image*>(iupImageGetIcon(value));
  if (!image || !image->data() || !image->data()[0])
    return 0;

  int w = image->data_w();
  int h = image->data_h();
  int d = image->d();
  const auto* src = reinterpret_cast<const unsigned char*>(image->data()[0]);
  int ld = image->ld();
  if (ld == 0) ld = w * d;

  auto* dst = static_cast<unsigned char*>(malloc(static_cast<size_t>(w) * h * 4));
  if (!dst)
    return 0;

  for (int y = 0; y < h; y++)
  {
    const unsigned char* src_line = src + y * ld;
    for (int x = 0; x < w; x++)
    {
      int offset = (y * w + x) * 4;

      dst[offset + 0] = (d >= 4) ? src_line[x * d + 3] : 255;
      dst[offset + 1] = src_line[x * d + 0];
      dst[offset + 2] = src_line[x * d + 1];
      dst[offset + 3] = src_line[x * d + 2];
    }
  }

  *width = w;
  *height = h;
  *pixels = dst;

  return 1;
}
