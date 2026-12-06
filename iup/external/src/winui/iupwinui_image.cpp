/** \file
 * \brief Image Resource for WinUI Driver
 *
 * See Copyright Notice in "iup.h"
 */

#include <cstdlib>
#include <cstring>

#include <wincodec.h>
#include <shcore.h>

extern "C" {
#include "iup.h"
#include "iup_object.h"
#include "iup_attrib.h"
#include "iup_str.h"
#include "iup_image.h"
}

#include "iupwinui_drv.h"

#include <winrt/Windows.Storage.Streams.h>

using namespace winrt;
using namespace Microsoft::UI::Xaml::Media::Imaging;
using namespace Windows::Foundation;
using namespace Windows::Storage::Streams;


#define iupALPHAPRE(_src, _alpha) (((_src)*(_alpha))/255)

static void winuiImageSetPixelBGRA(uint8_t* pixels, int pos, uint8_t r, uint8_t g, uint8_t b, uint8_t a)
{
  pixels[pos + 0] = iupALPHAPRE(b, a);
  pixels[pos + 1] = iupALPHAPRE(g, a);
  pixels[pos + 2] = iupALPHAPRE(r, a);
  pixels[pos + 3] = a;
}

extern "C" IUP_SDK_API void* iupdrvImageCreateImage(Ihandle* ih, const char* bgcolor, int make_inactive)
{
  int width = ih->currentwidth;
  int height = ih->currentheight;
  int bpp = iupAttribGetInt(ih, "BPP");
  int channels = iupAttribGetInt(ih, "CHANNELS");
  auto* imgdata = reinterpret_cast<unsigned char*>(iupAttribGetStr(ih, "WID"));
  unsigned char bg_r = 0, bg_g = 0, bg_b = 0;
  iupColor colors[256];
  int colors_count = 0;
  int has_alpha = 0;

  if (!imgdata)
    return nullptr;

  if (bgcolor)
    iupStrToRGB(bgcolor, &bg_r, &bg_g, &bg_b);

  if (bpp == 8)
    has_alpha = iupImageInitColorTable(ih, colors, &colors_count);
  else if (bpp == 32)
    has_alpha = 1;

  WriteableBitmap bitmap(width, height);
  IBuffer buffer = bitmap.PixelBuffer();

  uint8_t* pixels = buffer.data();
  int stride = width * 4;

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
        iupImageColorMakeInactive(&colors[i].r, &colors[i].g, &colors[i].b, bg_r, bg_g, bg_b);
      }
    }

    for (int y = 0; y < height; y++)
    {
      unsigned char* line = imgdata + y * width;
      for (int x = 0; x < width; x++)
      {
        unsigned char index = line[x];
        iupColor* c = &colors[index];
        int pos = y * stride + x * 4;

        uint8_t a = has_alpha ? c->a : 255;
        winuiImageSetPixelBGRA(pixels, pos, c->r, c->g, c->b, a);
      }
    }
  }
  else
  {
    for (int y = 0; y < height; y++)
    {
      unsigned char* line = imgdata + y * width * channels;
      for (int x = 0; x < width; x++)
      {
        int src_pos = x * channels;
        int dst_pos = y * stride + x * 4;

        uint8_t r = line[src_pos];
        uint8_t g = line[src_pos + 1];
        uint8_t b = line[src_pos + 2];
        uint8_t a = (channels == 4) ? line[src_pos + 3] : 255;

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

        winuiImageSetPixelBGRA(pixels, dst_pos, r, g, b, a);
      }
    }
  }

  bitmap.Invalidate();

  void* handle = nullptr;
  winrt::copy_to_abi(bitmap, handle);
  return handle;
}

static HICON winuiImageCreateCursorIcon(Ihandle* ih, int is_cursor)
{
  int width = ih->currentwidth;
  int height = ih->currentheight;
  int bpp = iupAttribGetInt(ih, "BPP");
  int channels = iupAttribGetInt(ih, "CHANNELS");
  auto* imgdata = reinterpret_cast<unsigned char*>(iupAttribGetStr(ih, "WID"));
  iupColor colors[256];
  int colors_count = 0;
  int has_alpha = 0;

  if (!imgdata)
    return nullptr;

  if (bpp == 8)
    has_alpha = iupImageInitColorTable(ih, colors, &colors_count);
  else if (bpp == 32)
    has_alpha = 1;

  BITMAPV5HEADER bi;
  ZeroMemory(&bi, sizeof(bi));
  bi.bV5Size = sizeof(bi);
  bi.bV5Width = width;
  bi.bV5Height = -height;
  bi.bV5Planes = 1;
  bi.bV5BitCount = 32;
  bi.bV5Compression = BI_BITFIELDS;
  bi.bV5RedMask = 0x00FF0000;
  bi.bV5GreenMask = 0x0000FF00;
  bi.bV5BlueMask = 0x000000FF;
  bi.bV5AlphaMask = 0xFF000000;

  uint8_t* pixels = nullptr;
  HDC hdc = GetDC(nullptr);
  HBITMAP hBitmap = CreateDIBSection(hdc, reinterpret_cast<BITMAPINFO*>(&bi), DIB_RGB_COLORS, reinterpret_cast<void**>(&pixels), nullptr, 0);
  ReleaseDC(nullptr, hdc);

  if (!hBitmap)
    return nullptr;

  if (bpp == 8)
  {
    for (int y = 0; y < height; y++)
    {
      unsigned char* line = imgdata + y * width;
      for (int x = 0; x < width; x++)
      {
        unsigned char index = line[x];
        iupColor* c = &colors[index];
        int pos = (y * width + x) * 4;
        uint8_t a = has_alpha ? c->a : 255;

        pixels[pos + 0] = c->b;
        pixels[pos + 1] = c->g;
        pixels[pos + 2] = c->r;
        pixels[pos + 3] = a;
      }
    }
  }
  else
  {
    for (int y = 0; y < height; y++)
    {
      unsigned char* line = imgdata + y * width * channels;
      for (int x = 0; x < width; x++)
      {
        int src_pos = x * channels;
        int dst_pos = (y * width + x) * 4;

        uint8_t r = line[src_pos];
        uint8_t g = line[src_pos + 1];
        uint8_t b = line[src_pos + 2];
        uint8_t a = (channels == 4) ? line[src_pos + 3] : 255;

        pixels[dst_pos + 0] = b;
        pixels[dst_pos + 1] = g;
        pixels[dst_pos + 2] = r;
        pixels[dst_pos + 3] = a;
      }
    }
  }

  HBITMAP hMask = CreateBitmap(width, height, 1, 1, nullptr);
  if (!hMask)
  {
    DeleteObject(hBitmap);
    return nullptr;
  }

  ICONINFO iconinfo;
  iconinfo.hbmMask = hMask;
  iconinfo.hbmColor = hBitmap;

  if (is_cursor)
  {
    int x = 0, y = 0;
    iupStrToIntInt(iupAttribGet(ih, "HOTSPOT"), &x, &y, ':');
    iconinfo.xHotspot = x;
    iconinfo.yHotspot = y;
    iconinfo.fIcon = FALSE;
  }
  else
  {
    iconinfo.xHotspot = 0;
    iconinfo.yHotspot = 0;
    iconinfo.fIcon = TRUE;
  }

  HICON icon = CreateIconIndirect(&iconinfo);

  DeleteObject(hBitmap);
  DeleteObject(hMask);

  return icon;
}

extern "C" IUP_SDK_API void* iupdrvImageCreateIcon(Ihandle* ih)
{
  return reinterpret_cast<void*>(winuiImageCreateCursorIcon(ih, 0));
}

extern "C" IUP_SDK_API void* iupdrvImageCreateCursor(Ihandle* ih)
{
  return reinterpret_cast<void*>(winuiImageCreateCursorIcon(ih, 1));
}

static IWICImagingFactory* iWinUIGetWicFactory();

static WICBitmapTransformOptions winuiImageExifTransform(IWICBitmapFrameDecode* frame)
{
  WICBitmapTransformOptions options = WICBitmapTransformRotate0;
  com_ptr<IWICMetadataQueryReader> reader;
  if (FAILED(frame->GetMetadataQueryReader(reader.put())))
    return options;

  PROPVARIANT value;
  PropVariantInit(&value);
  if (SUCCEEDED(reader->GetMetadataByName(L"/app1/ifd/{ushort=274}", &value)) && value.vt == VT_UI2)
  {
    switch (value.uiVal)
    {
    case 2: options = WICBitmapTransformFlipHorizontal; break;
    case 3: options = WICBitmapTransformRotate180; break;
    case 4: options = WICBitmapTransformFlipVertical; break;
    case 5: options = static_cast<WICBitmapTransformOptions>(WICBitmapTransformRotate90 | WICBitmapTransformFlipHorizontal); break;
    case 6: options = WICBitmapTransformRotate90; break;
    case 7: options = static_cast<WICBitmapTransformOptions>(WICBitmapTransformRotate270 | WICBitmapTransformFlipHorizontal); break;
    case 8: options = WICBitmapTransformRotate270; break;
    }
  }
  PropVariantClear(&value);
  return options;
}

static void* winuiLoadImageDecoder(IWICImagingFactory* factory, IWICBitmapDecoder* decoder)
{
  com_ptr<IWICBitmapFrameDecode> frame;
  if (FAILED(decoder->GetFrame(0, frame.put())))
    return nullptr;

  com_ptr<IWICBitmapSource> source = frame.as<IWICBitmapSource>();
  WICBitmapTransformOptions options = winuiImageExifTransform(frame.get());
  com_ptr<IWICBitmapFlipRotator> rotator;
  if (options != WICBitmapTransformRotate0 &&
      SUCCEEDED(factory->CreateBitmapFlipRotator(rotator.put())) &&
      SUCCEEDED(rotator->Initialize(source.get(), options)))
    source = rotator.as<IWICBitmapSource>();

  com_ptr<IWICBitmapSource> converted;
  if (FAILED(WICConvertBitmapSource(GUID_WICPixelFormat32bppPBGRA, source.get(), converted.put())))
    return nullptr;

  UINT width = 0, height = 0;
  converted->GetSize(&width, &height);
  if (!width || !height)
    return nullptr;

  WriteableBitmap bitmap(width, height);
  IBuffer pixelBuffer = bitmap.PixelBuffer();
  if (FAILED(converted->CopyPixels(nullptr, width * 4, pixelBuffer.Length(), pixelBuffer.data())))
    return nullptr;
  bitmap.Invalidate();

  void* handle = nullptr;
  winrt::copy_to_abi(bitmap, handle);
  return handle;
}

static void* winuiLoadImageFile(const char* name)
{
  IWICImagingFactory* factory = iWinUIGetWicFactory();
  if (!factory)
    return nullptr;

  std::wstring wname = iupwinuiStringToWString(name);
  com_ptr<IWICBitmapDecoder> decoder;
  if (FAILED(factory->CreateDecoderFromFilename(wname.c_str(), nullptr, GENERIC_READ, WICDecodeMetadataCacheOnLoad, decoder.put())))
    return nullptr;

  return winuiLoadImageDecoder(factory, decoder.get());
}

extern "C" IUP_SDK_API void* iupdrvImageLoadFromBuffer(const unsigned char* data, int size)
{
  IWICImagingFactory* factory = iWinUIGetWicFactory();
  if (!factory)
    return nullptr;

  com_ptr<IWICStream> stream;
  com_ptr<IWICBitmapDecoder> decoder;
  if (FAILED(factory->CreateStream(stream.put())) ||
      FAILED(stream->InitializeFromMemory(const_cast<BYTE*>(data), static_cast<DWORD>(size))) ||
      FAILED(factory->CreateDecoderFromStream(stream.get(), nullptr, WICDecodeMetadataCacheOnLoad, decoder.put())))
    return nullptr;

  return winuiLoadImageDecoder(factory, decoder.get());
}

extern "C" IUP_SDK_API void* iupdrvImageLoad(const char* name, int type)
{
  if (type == IUPIMAGE_IMAGE)
    return winuiLoadImageFile(name);

  HANDLE hImage;

  hImage = LoadImageA(GetModuleHandle(nullptr), name, type == IUPIMAGE_ICON ? IMAGE_ICON : IMAGE_CURSOR, 0, 0, 0);

  if (!hImage)
    hImage = LoadImageA(nullptr, name, type == IUPIMAGE_ICON ? IMAGE_ICON : IMAGE_CURSOR, 0, 0, LR_LOADFROMFILE);

  return hImage;
}

WriteableBitmap winuiGetBitmapFromHandle(void* handle)
{
  if (!handle)
    return nullptr;

  Windows::Foundation::IInspectable obj{nullptr};
  winrt::copy_from_abi(obj, handle);
  return obj.try_as<WriteableBitmap>();
}

void winuiImageSetPixelSize(Ihandle* ih, Microsoft::UI::Xaml::Controls::Image const& img, int w, int h)
{
  double scale = iupwinuiGetScale(ih);
  img.Width(w / scale);
  img.Height(h / scale);
  img.Stretch(Microsoft::UI::Xaml::Media::Stretch::Fill);
  img.Tag(box_value(Size(static_cast<float>(w), static_cast<float>(h))));
}

void winuiImageUpdateScale(Microsoft::UI::Xaml::DependencyObject const& root, double scale)
{
  int count = Microsoft::UI::Xaml::Media::VisualTreeHelper::GetChildrenCount(root);
  for (int i = 0; i < count; i++)
  {
    Microsoft::UI::Xaml::DependencyObject child = Microsoft::UI::Xaml::Media::VisualTreeHelper::GetChild(root, i);
    Microsoft::UI::Xaml::Controls::Image img = child.try_as<Microsoft::UI::Xaml::Controls::Image>();
    if (img)
    {
      auto size = img.Tag().try_as<IReference<Size>>();
      if (size)
      {
        img.Width(size.Value().Width / scale);
        img.Height(size.Value().Height / scale);
      }
    }
    winuiImageUpdateScale(child, scale);
  }
}

void winuiImageSetSource(Ihandle* ih, Microsoft::UI::Xaml::Controls::Image const& img, WriteableBitmap const& bitmap)
{
  img.Source(bitmap);
  winuiImageSetPixelSize(ih, img, bitmap.PixelWidth(), bitmap.PixelHeight());
}

extern "C" IUP_SDK_API int iupdrvImageGetInfo(void* handle, int* w, int* h, int* bpp)
{
  WriteableBitmap bitmap = winuiGetBitmapFromHandle(handle);
  if (!bitmap)
  {
    if (w) *w = 0;
    if (h) *h = 0;
    if (bpp) *bpp = 0;
    return 0;
  }

  if (w) *w = bitmap.PixelWidth();
  if (h) *h = bitmap.PixelHeight();
  if (bpp) *bpp = 32;
  return 1;
}

static IWICImagingFactory* iWinUIGetWicFactory()
{
  static IWICImagingFactory* factory = nullptr;
  if (!factory)
  {
    CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&factory));
  }
  return factory;
}

IRandomAccessStream winuiBitmapToPngStream(WriteableBitmap const& bitmap, int width, int height)
{
  IWICImagingFactory* factory = iWinUIGetWicFactory();
  if (!factory || !bitmap)
    return nullptr;

  int src_w = bitmap.PixelWidth();
  int src_h = bitmap.PixelHeight();
  IBuffer pixels = bitmap.PixelBuffer();

  com_ptr<IWICBitmap> source;
  if (FAILED(factory->CreateBitmapFromMemory(src_w, src_h, GUID_WICPixelFormat32bppPBGRA, src_w * 4, pixels.Length(), pixels.data(), source.put())))
    return nullptr;

  com_ptr<IWICBitmapSource> frame_source = source.as<IWICBitmapSource>();
  com_ptr<IWICBitmapScaler> scaler;
  if (width > 0 && height > 0 && (width != src_w || height != src_h) &&
      SUCCEEDED(factory->CreateBitmapScaler(scaler.put())) &&
      SUCCEEDED(scaler->Initialize(frame_source.get(), width, height, WICBitmapInterpolationModeFant)))
    frame_source = scaler.as<IWICBitmapSource>();

  UINT out_w = 0, out_h = 0;
  frame_source->GetSize(&out_w, &out_h);

  com_ptr<IStream> stream;
  com_ptr<IWICBitmapEncoder> encoder;
  com_ptr<IWICBitmapFrameEncode> frame;
  WICPixelFormatGUID format = GUID_WICPixelFormat32bppBGRA;
  if (FAILED(CreateStreamOnHGlobal(nullptr, TRUE, stream.put())) ||
      FAILED(factory->CreateEncoder(GUID_ContainerFormatPng, nullptr, encoder.put())) ||
      FAILED(encoder->Initialize(stream.get(), WICBitmapEncoderNoCache)) ||
      FAILED(encoder->CreateNewFrame(frame.put(), nullptr)) ||
      FAILED(frame->Initialize(nullptr)) ||
      FAILED(frame->SetSize(out_w, out_h)) ||
      FAILED(frame->SetPixelFormat(&format)) ||
      FAILED(frame->WriteSource(frame_source.get(), nullptr)) ||
      FAILED(frame->Commit()) ||
      FAILED(encoder->Commit()))
    return nullptr;

  LARGE_INTEGER zero = {};
  stream->Seek(zero, STREAM_SEEK_SET, nullptr);

  IRandomAccessStream result{nullptr};
  if (FAILED(CreateRandomAccessStreamOverStream(stream.get(), BSOS_DEFAULT, guid_of<IRandomAccessStream>(), put_abi(result))))
    return nullptr;
  return result;
}

static int winuiImageReadDib(void* handle, int* w, int* h, unsigned char* imgdata)
{
  auto* bmih = static_cast<BITMAPINFOHEADER*>(GlobalLock(static_cast<HGLOBAL>(handle)));
  if (!bmih)
    return -1;
  if (reinterpret_cast<void*>(bmih) == handle)
  {
    GlobalUnlock(static_cast<HGLOBAL>(handle));
    return -1;
  }

  IWICImagingFactory* factory = iWinUIGetWicFactory();
  SIZE_T dib_size = GlobalSize(static_cast<HGLOBAL>(handle));
  DWORD colors = bmih->biClrUsed;
  if (!colors && bmih->biBitCount <= 8)
    colors = 1 << bmih->biBitCount;
  DWORD masks = (bmih->biSize == sizeof(BITMAPINFOHEADER) && bmih->biCompression == BI_BITFIELDS) ? 3 * sizeof(DWORD) : 0;

  BITMAPFILEHEADER bf = {};
  bf.bfType = 0x4D42;
  bf.bfSize = static_cast<DWORD>(sizeof(BITMAPFILEHEADER) + dib_size);
  bf.bfOffBits = static_cast<DWORD>(sizeof(BITMAPFILEHEADER) + bmih->biSize + masks + colors * sizeof(RGBQUAD));

  BYTE* file = static_cast<BYTE*>(malloc(bf.bfSize));
  int ret = 0;
  if (factory && file && dib_size >= sizeof(BITMAPINFOHEADER))
  {
    memcpy(file, &bf, sizeof(BITMAPFILEHEADER));
    memcpy(file + sizeof(BITMAPFILEHEADER), bmih, dib_size);

    IWICStream* stream = nullptr;
    IWICBitmapDecoder* decoder = nullptr;
    IWICBitmapFrameDecode* frame = nullptr;
    IWICBitmapSource* source = nullptr;
    UINT width = 0, height = 0;

    if (SUCCEEDED(factory->CreateStream(&stream)) &&
        SUCCEEDED(stream->InitializeFromMemory(file, bf.bfSize)) &&
        SUCCEEDED(factory->CreateDecoderFromStream(stream, &GUID_ContainerFormatBmp, WICDecodeMetadataCacheOnDemand, &decoder)) &&
        SUCCEEDED(decoder->GetFrame(0, &frame)) &&
        SUCCEEDED(WICConvertBitmapSource(GUID_WICPixelFormat32bppBGRA, frame, &source)) &&
        SUCCEEDED(source->GetSize(&width, &height)))
    {
      if (w) *w = static_cast<int>(width);
      if (h) *h = static_cast<int>(height);
      ret = 1;

      if (imgdata)
      {
        UINT stride = width * 4;
        if (SUCCEEDED(source->CopyPixels(nullptr, stride, stride * height, imgdata)))
        {
          size_t count = static_cast<size_t>(width) * height;
          for (size_t i = 0; i < count; i++)
          {
            unsigned char b = imgdata[i * 4];
            imgdata[i * 4] = imgdata[i * 4 + 2];
            imgdata[i * 4 + 2] = b;
          }
        }
      }
    }

    if (source) source->Release();
    if (frame) frame->Release();
    if (decoder) decoder->Release();
    if (stream) stream->Release();
  }

  free(file);
  GlobalUnlock(static_cast<HGLOBAL>(handle));
  return ret;
}

extern "C" IUP_SDK_API void iupdrvImageGetData(void* handle, unsigned char* imgdata)
{
  if (!handle || !imgdata)
    return;

  if (winuiImageReadDib(handle, nullptr, nullptr, imgdata) >= 0)
    return;

  WriteableBitmap bitmap = winuiGetBitmapFromHandle(handle);
  if (!bitmap)
    return;

  int width = bitmap.PixelWidth();
  int height = bitmap.PixelHeight();

  IBuffer buffer = bitmap.PixelBuffer();
  uint8_t* pixels = buffer.data();

  for (int y = 0; y < height; y++)
  {
    unsigned char* line_data = imgdata + y * width * 4;
    for (int x = 0; x < width; x++)
    {
      int src_pos = y * width * 4 + x * 4;
      unsigned int b = pixels[src_pos];
      unsigned int g = pixels[src_pos + 1];
      unsigned int r = pixels[src_pos + 2];
      unsigned int a = pixels[src_pos + 3];

      /* the bitmap is BGRA pre-multiplied by alpha, imgdata is not */
      if (a != 0 && a != 255)
      {
        r = (r * 255 + a / 2) / a;
        g = (g * 255 + a / 2) / a;
        b = (b * 255 + a / 2) / a;
        if (r > 255) r = 255;
        if (g > 255) g = 255;
        if (b > 255) b = 255;
      }

      line_data[0] = static_cast<unsigned char>(r);
      line_data[1] = static_cast<unsigned char>(g);
      line_data[2] = static_cast<unsigned char>(b);
      line_data[3] = static_cast<unsigned char>(a);
      line_data += 4;
    }
  }
}


extern "C" IUP_SDK_API int iupdrvImageGetRawInfo(void* handle, int* w, int* h, int* bpp, iupColor* colors, int* colors_count)
{
  (void)colors;
  if (colors_count) *colors_count = 0;
  int ret = winuiImageReadDib(handle, w, h, nullptr);
  if (ret > 0)
  {
    if (bpp) *bpp = 32;
    return 1;
  }
  if (ret == 0)
  {
    if (w) *w = 0;
    if (h) *h = 0;
    if (bpp) *bpp = 0;
    return 0;
  }
  return iupdrvImageGetInfo(handle, w, h, bpp);
}

extern "C" IUP_SDK_API void iupdrvImageDestroy(void* handle, int type)
{
  if (!handle)
    return;

  switch (type)
  {
  case IUPIMAGE_ICON:
    DestroyIcon(static_cast<HICON>(handle));
    break;
  case IUPIMAGE_CURSOR:
    DestroyCursor(static_cast<HCURSOR>(handle));
    break;
  default:
  {
    Windows::Foundation::IInspectable obj{nullptr};
    winrt::attach_abi(obj, handle);
    break;
  }
  }
}

static const GUID* iWinUIImageGetContainerFormat(const char* format)
{
  if (iupStrEqualNoCase(format, "PNG"))  return &GUID_ContainerFormatPng;
  if (iupStrEqualNoCase(format, "JPEG")) return &GUID_ContainerFormatJpeg;
  if (iupStrEqualNoCase(format, "BMP"))  return &GUID_ContainerFormatBmp;
  return nullptr;
}

static unsigned char* iWinUIImageExpandPalette(unsigned char* imgdata, int width, int height, iupColor* colors, int colors_count)
{
  size_t count = static_cast<size_t>(width) * height;
  int i;
  auto* rgba = static_cast<unsigned char*>(malloc(count * 4));
  if (!rgba) return nullptr;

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

static int iWinUIImageSaveToStream(unsigned char* imgdata, int width, int height, int bpp, iupColor* colors, int colors_count, const char* format, IStream* stream)
{
  IWICImagingFactory* factory = iWinUIGetWicFactory();
  IWICBitmapEncoder* encoder = nullptr;
  IWICBitmapFrameEncode* frame = nullptr;
  IPropertyBag2* props = nullptr;
  const GUID* container;
  HRESULT hr;
  unsigned char* data = imgdata;
  unsigned char* pixbuf = nullptr;
  int channels, dst_channels, stride, i;
  int is_jpeg = iupStrEqualNoCase(format, "JPEG");
  WICPixelFormatGUID pixelFormat;

  if (!factory) return 0;

  container = iWinUIImageGetContainerFormat(format);
  if (!container) return 0;

  if (bpp == 8)
  {
    data = iWinUIImageExpandPalette(imgdata, width, height, colors, colors_count);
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

  pixbuf = static_cast<unsigned char*>(malloc(static_cast<size_t>(width) * height * dst_channels));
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

  hr = factory->CreateEncoder(*container, nullptr, &encoder);
  if (FAILED(hr)) { free(pixbuf); return 0; }

  hr = encoder->Initialize(stream, WICBitmapEncoderNoCache);
  if (FAILED(hr)) goto cleanup;

  hr = encoder->CreateNewFrame(&frame, &props);
  if (FAILED(hr)) goto cleanup;

  if (is_jpeg && props)
  {
    PROPBAG2 option = {};
    VARIANT varValue;
    const char* q = IupGetGlobal("IMAGESAVEQUALITY");
    float quality = 0.85f;
    if (q && iupStrToFloat(q, &quality))
      quality /= 100.0f;

    option.pstrName = const_cast<LPOLESTR>(L"ImageQuality");
    VariantInit(&varValue);
    varValue.vt = VT_R4;
    varValue.fltVal = quality;
    props->Write(1, &option, &varValue);
  }

  hr = frame->Initialize(props);
  if (FAILED(hr)) goto cleanup;

  hr = frame->SetSize(width, height);
  if (FAILED(hr)) goto cleanup;

  hr = frame->SetPixelFormat(&pixelFormat);
  if (FAILED(hr)) goto cleanup;

  hr = frame->WritePixels(height, stride, stride * height, pixbuf);
  if (FAILED(hr)) goto cleanup;

  hr = frame->Commit();
  if (FAILED(hr)) goto cleanup;

  hr = encoder->Commit();

cleanup:
  free(pixbuf);
  if (frame) frame->Release();
  if (props) props->Release();
  encoder->Release();

  return SUCCEEDED(hr) ? 1 : 0;
}

extern "C" IUP_SDK_API int iupdrvImageSave(unsigned char* imgdata, int width, int height, int bpp, iupColor* colors, int colors_count, const char* filename, const char* format)
{
  IStream* stream = nullptr;
  HGLOBAL hGlobal;
  STATSTG stat;
  HANDLE hFile;
  HRESULT hr;
  int ret;
  void* pData;
  DWORD written;
  wchar_t wfilename[4096];

  hr = CreateStreamOnHGlobal(nullptr, FALSE, &stream);
  if (FAILED(hr)) return 0;

  ret = iWinUIImageSaveToStream(imgdata, width, height, bpp, colors, colors_count, format, stream);
  if (!ret)
  {
    stream->Release();
    return 0;
  }

  hr = GetHGlobalFromStream(stream, &hGlobal);
  if (FAILED(hr))
  {
    stream->Release();
    return 0;
  }

  hr = stream->Stat(&stat, STATFLAG_NONAME);
  if (FAILED(hr))
  {
    stream->Release();
    GlobalFree(hGlobal);
    return 0;
  }

  MultiByteToWideChar(CP_UTF8, 0, filename, -1, wfilename, 4096);
  hFile = CreateFileW(wfilename, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
  if (hFile == INVALID_HANDLE_VALUE)
  {
    stream->Release();
    GlobalFree(hGlobal);
    return 0;
  }

  pData = GlobalLock(hGlobal);
  WriteFile(hFile, pData, stat.cbSize.LowPart, &written, nullptr);
  GlobalUnlock(hGlobal);
  CloseHandle(hFile);

  stream->Release();
  GlobalFree(hGlobal);
  return (written == stat.cbSize.LowPart) ? 1 : 0;
}

extern "C" IUP_SDK_API unsigned char* iupdrvImageSaveToBuffer(unsigned char* imgdata, int width, int height, int bpp, iupColor* colors, int colors_count, const char* format, int* size)
{
  IStream* stream = nullptr;
  HRESULT hr;
  HGLOBAL hGlobal;
  STATSTG stat;
  unsigned char* result;
  void* pData;

  hr = CreateStreamOnHGlobal(nullptr, FALSE, &stream);
  if (FAILED(hr)) return nullptr;

  if (!iWinUIImageSaveToStream(imgdata, width, height, bpp, colors, colors_count, format, stream))
  {
    stream->Release();
    return nullptr;
  }

  hr = GetHGlobalFromStream(stream, &hGlobal);
  if (FAILED(hr))
  {
    stream->Release();
    return nullptr;
  }

  hr = stream->Stat(&stat, STATFLAG_NONAME);
  if (FAILED(hr))
  {
    stream->Release();
    GlobalFree(hGlobal);
    return nullptr;
  }

  *size = static_cast<int>(stat.cbSize.LowPart);
  result = static_cast<unsigned char*>(malloc(*size));
  if (!result)
  {
    stream->Release();
    GlobalFree(hGlobal);
    return nullptr;
  }

  pData = GlobalLock(hGlobal);
  memcpy(result, pData, *size);
  GlobalUnlock(hGlobal);

  stream->Release();
  GlobalFree(hGlobal);
  return result;
}

extern "C" IUP_SDK_API int iupdrvGetIconPixels(Ihandle* ih, const char* value, int* width, int* height, unsigned char** pixels)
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

  imgdata = reinterpret_cast<unsigned char*>(iupAttribGet(image, "WID"));
  if (!imgdata)
    return 0;

  w = image->currentwidth;
  h = image->currentheight;
  channels = iupAttribGetInt(image, "CHANNELS");
  bpp = iupAttribGetInt(image, "BPP");

  if (w <= 0 || h <= 0)
    return 0;

  dst = static_cast<unsigned char*>(malloc(static_cast<size_t>(w) * h * 4));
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
