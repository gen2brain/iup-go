## IupImageFromBuffer

Creates an **IupImage** from encoded image data in memory, decoded by the native driver.

### Parameters/Return

    Ihandle* IupImageFromBuffer(const unsigned char* data, int size);

**data**: encoded image data, such as the contents of a PNG or JPEG file.

**size**: size of the data in bytes.

**Returns:** handle of a new **IupImage**, or NULL if the data cannot be decoded.

### Notes

The format is detected from the data. The available formats are the same as for files loaded by [IupImageGetHandle](iup_imagegethandle.md), except:

- **FLTK**: BMP, GIF, JPEG and PNG
- **Motif**: uncompressed BMP only
- **WebAssembly**: formats supported by the browser, when IUP runs in the Worker of the default page; uncompressed BMP only otherwise

When the driver cannot decode the data, IUP decodes uncompressed BMP itself (8 bpp with a palette, 24 bpp and 32 bpp, including alpha bit fields), so uncompressed BMP is available in every driver.

The returned image is not associated with a name; use **IupSetHandle** to name it.
The data is copied, so the caller keeps ownership of the buffer.
Destroy the image with **IupDestroy** when it is no longer needed.

### See Also

[IupImageSaveToBuffer](iup_imagesavetobuffer.md), [IupImageGetHandle](iup_imagegethandle.md), [IupImageFromNative](iup_imagefromnative.md), [IupImage](../elem/iup_image.md)
