/** \file
 * \brief Clipboard for the Qt Driver - Qt Implementation
 *
 * See Copyright Notice in "iup.h"
 */

#include <QClipboard>
#include <QMimeData>
#include <QPixmap>
#include <QGuiApplication>
#include <QString>
#include <QByteArray>
#include <QFile>
#include <QUrl>
#include <QDir>

#include <cstring>

extern "C" {
#include "iup.h"
#include "iupcbs.h"
#include "iup_object.h"
#include "iup_attrib.h"
#include "iup_str.h"
#include "iup_image.h"
#include "iup_drv.h"
}


/****************************************************************************
 * Helper Functions
 ****************************************************************************/

static QClipboard::Mode qtClipboardMode(Ihandle* ih)
{
  QClipboard* clipboard = QGuiApplication::clipboard();
  if (clipboard && clipboard->supportsSelection() && iupStrEqualNoCase(iupAttribGetStr(ih, "SELECTION"), "PRIMARY"))
    return QClipboard::Selection;
  return QClipboard::Clipboard;
}

static const char* qtClipboardGetFormatMimeType(Ihandle* ih)
{
  return iupAttribGetStr(ih, "FORMAT");
}

/****************************************************************************
 * TEXT Attribute
 ****************************************************************************/

static int qtClipboardSetTextAttrib(Ihandle* ih, const char* value)
{
  QClipboard* clipboard = QGuiApplication::clipboard();
  QClipboard::Mode mode = qtClipboardMode(ih);

  if (!clipboard)
    return 0;

  if (!value)
  {
    clipboard->clear(mode);
    return 0;
  }

  clipboard->setText(QString::fromUtf8(value), mode);
  return 0;
}

static char* qtClipboardGetTextAttrib(Ihandle* ih)
{
  QClipboard* clipboard = QGuiApplication::clipboard();
  QClipboard::Mode mode = qtClipboardMode(ih);

  if (!clipboard)
    return nullptr;

  QString text = clipboard->text(mode);

  return iupStrReturnStr(text.toUtf8().constData());
}

static char* qtClipboardGetTextAvailableAttrib(Ihandle* ih)
{
  QClipboard* clipboard = QGuiApplication::clipboard();
  QClipboard::Mode mode = qtClipboardMode(ih);

  if (!clipboard)
    return nullptr;

  const QMimeData* mimeData = clipboard->mimeData(mode);

  return iupStrReturnBoolean(mimeData && mimeData->hasText());
}

/****************************************************************************
 * IMAGE Attributes
 ****************************************************************************/

static int qtClipboardSetImageAttrib(Ihandle* ih, const char* value)
{
  QClipboard* clipboard = QGuiApplication::clipboard();
  QClipboard::Mode mode = qtClipboardMode(ih);

  if (!clipboard)
    return 0;

  if (!value)
  {
    clipboard->clear(mode);
    return 0;
  }

  auto* pixmap = static_cast<QPixmap*>(iupImageGetImage(value, ih, 0, nullptr));
  if (pixmap && !pixmap->isNull())
    clipboard->setPixmap(*pixmap, mode);

  return 0;
}

static int qtClipboardSetNativeImageAttrib(Ihandle* ih, const char* value)
{
  QClipboard* clipboard = QGuiApplication::clipboard();
  QClipboard::Mode mode = qtClipboardMode(ih);

  if (!clipboard)
    return 0;


  if (!value)
  {
    clipboard->clear(mode);
    return 0;
  }

  clipboard->setPixmap(*reinterpret_cast<const QPixmap*>(value), mode);
  return 0;
}

static char* qtClipboardGetNativeImageAttrib(Ihandle* ih)
{
  QClipboard* clipboard = QGuiApplication::clipboard();
  QClipboard::Mode mode = qtClipboardMode(ih);

  if (!clipboard)
    return nullptr;

  QPixmap pixmap = clipboard->pixmap(mode);

  if (pixmap.isNull())
    return nullptr;

  auto* result = new QPixmap(pixmap);

  return reinterpret_cast<char*>(result);
}

static char* qtClipboardGetImageAvailableAttrib(Ihandle* ih)
{
  QClipboard* clipboard = QGuiApplication::clipboard();
  QClipboard::Mode mode = qtClipboardMode(ih);

  if (!clipboard)
    return nullptr;

  const QMimeData* mimeData = clipboard->mimeData(mode);

  return iupStrReturnBoolean(mimeData && mimeData->hasImage());
}

/****************************************************************************
 * PDF/SVG Vector Image Attributes (Qt-specific, similar to Cocoa)
 ****************************************************************************/

static int qtClipboardSetNativeVectorImageAttrib(Ihandle* ih, const char* value)
{
  QClipboard* clipboard = QGuiApplication::clipboard();
  QClipboard::Mode mode = qtClipboardMode(ih);

  if (!clipboard)
    return 0;

  if (!value)
  {
    clipboard->clear(mode);
    return 0;
  }

  int data_size = iupAttribGetInt(ih, "FORMATDATASIZE");
  if (data_size > 0)
  {
    auto* mimeData = new QMimeData();
    QByteArray byteArray(value, data_size);

    mimeData->setData("application/pdf", byteArray);
    clipboard->setMimeData(mimeData, mode);
  }

  return 0;
}

static char* qtClipboardGetNativeVectorImageAttrib(Ihandle* ih)
{
  QClipboard* clipboard = QGuiApplication::clipboard();
  QClipboard::Mode mode = qtClipboardMode(ih);

  if (!clipboard)
    return nullptr;

  const QMimeData* mimeData = clipboard->mimeData(mode);
  if (!mimeData)
    return nullptr;

  QByteArray byteArray = mimeData->data("application/pdf");
  if (byteArray.isEmpty())
    return nullptr;

  int size = byteArray.size();
  void* data = iupStrGetMemory(size + 1);
  memcpy(data, byteArray.constData(), size);

  iupAttribSetInt(ih, "FORMATDATASIZE", size);
  return static_cast<char*>(data);
}

static char* qtClipboardGetPDFAvailableAttrib(Ihandle* ih)
{
  QClipboard* clipboard = QGuiApplication::clipboard();
  QClipboard::Mode mode = qtClipboardMode(ih);

  if (!clipboard)
    return nullptr;

  const QMimeData* mimeData = clipboard->mimeData(mode);

  return iupStrReturnBoolean(mimeData && mimeData->hasFormat("application/pdf"));
}

static int qtClipboardSetSaveNativeVectorImageAttrib(Ihandle* ih, const char* value)
{
  if (!value)
    return 0;

  QClipboard* clipboard = QGuiApplication::clipboard();
  QClipboard::Mode mode = qtClipboardMode(ih);
  if (!clipboard)
    return 0;

  const QMimeData* mimeData = clipboard->mimeData(mode);
  if (!mimeData)
    return 0;

  QByteArray byteArray = mimeData->data("application/pdf");
  if (byteArray.isEmpty())
    return 0;

  QFile file(QString::fromUtf8(value));
  if (file.open(QIODevice::WriteOnly))
  {
    file.write(byteArray);
    file.close();
  }

  return 0;
}

/****************************************************************************
 * HTML Attribute (Qt-specific)
 ****************************************************************************/

static int qtClipboardSetHTMLAttrib(Ihandle* ih, const char* value)
{
  QClipboard* clipboard = QGuiApplication::clipboard();
  QClipboard::Mode mode = qtClipboardMode(ih);

  if (!clipboard)
    return 0;

  if (!value)
  {
    clipboard->clear(mode);
    return 0;
  }

  auto* mimeData = new QMimeData();
  mimeData->setHtml(QString::fromUtf8(value));
  clipboard->setMimeData(mimeData, mode);

  return 0;
}

static char* qtClipboardGetHTMLAttrib(Ihandle* ih)
{
  QClipboard* clipboard = QGuiApplication::clipboard();
  QClipboard::Mode mode = qtClipboardMode(ih);

  if (!clipboard)
    return nullptr;

  const QMimeData* mimeData = clipboard->mimeData(mode);
  if (!mimeData || !mimeData->hasHtml())
    return nullptr;

  QString html = mimeData->html();

  return iupStrReturnStr(html.toUtf8().constData());
}

static char* qtClipboardGetHTMLAvailableAttrib(Ihandle* ih)
{
  QClipboard* clipboard = QGuiApplication::clipboard();
  QClipboard::Mode mode = qtClipboardMode(ih);

  if (!clipboard)
    return nullptr;

  const QMimeData* mimeData = clipboard->mimeData(mode);

  return iupStrReturnBoolean(mimeData && mimeData->hasHtml());
}

/****************************************************************************
 * FORMAT Attributes (Custom MIME types)
 ****************************************************************************/

static int qtClipboardSetFormatDataAttrib(Ihandle* ih, const char* value)
{
  QClipboard* clipboard = QGuiApplication::clipboard();
  QClipboard::Mode mode = qtClipboardMode(ih);

  if (!clipboard)
    return 0;

  if (!value)
  {
    clipboard->clear(mode);
    return 0;
  }

  const char* mime_type = qtClipboardGetFormatMimeType(ih);
  if (!mime_type)
    return 0;

  int size = iupAttribGetInt(ih, "FORMATDATASIZE");
  if (size <= 0)
    return 0;

  auto* mimeData = new QMimeData();
  QByteArray byteArray(value, size);
  mimeData->setData(QString::fromUtf8(mime_type), byteArray);

  clipboard->setMimeData(mimeData, mode);

  return 0;
}

static char* qtClipboardGetFormatDataAttrib(Ihandle* ih)
{
  QClipboard* clipboard = QGuiApplication::clipboard();
  QClipboard::Mode mode = qtClipboardMode(ih);

  if (!clipboard)
    return nullptr;

  const char* mime_type = qtClipboardGetFormatMimeType(ih);
  if (!mime_type)
    return nullptr;

  const QMimeData* mimeData = clipboard->mimeData(mode);
  if (!mimeData)
    return nullptr;

  QByteArray byteArray = mimeData->data(QString::fromUtf8(mime_type));

  if (byteArray.isEmpty())
    return nullptr;

  int size = byteArray.size();
  void* data = iupStrGetMemory(size + 1); /* reserve room for terminator */
  memcpy(data, byteArray.constData(), size);

  iupAttribSetInt(ih, "FORMATDATASIZE", size);
  return static_cast<char*>(data);
}

static char* qtClipboardGetFormatDataStringAttrib(Ihandle* ih)
{
  char* data = qtClipboardGetFormatDataAttrib(ih);
  if (!data)
    return nullptr;

  int size = iupAttribGetInt(ih, "FORMATDATASIZE");
  data[size] = 0;
  return iupStrReturnStr(data);
}

static int qtClipboardSetFormatDataStringAttrib(Ihandle* ih, const char* value)
{
  if (value)
  {
    int len = static_cast<int>(strlen(value));
    iupAttribSetInt(ih, "FORMATDATASIZE", len + 1);
    return qtClipboardSetFormatDataAttrib(ih, value);
  }
  else
    return qtClipboardSetFormatDataAttrib(ih, nullptr);
}

static char* qtClipboardGetFormatAvailableAttrib(Ihandle* ih)
{
  QClipboard* clipboard = QGuiApplication::clipboard();
  QClipboard::Mode mode = qtClipboardMode(ih);

  if (!clipboard)
    return nullptr;

  const char* mime_type = qtClipboardGetFormatMimeType(ih);
  if (!mime_type)
    return nullptr;

  const QMimeData* mimeData = clipboard->mimeData(mode);
  if (!mimeData)
    return iupStrReturnBoolean(0);

  return iupStrReturnBoolean(mimeData->hasFormat(QString::fromUtf8(mime_type)));
}

static int qtClipboardSetFilesAttrib(Ihandle* ih, const char* value)
{
  QClipboard* clipboard = QGuiApplication::clipboard();
  QClipboard::Mode mode = qtClipboardMode(ih);

  if (!clipboard)
    return 0;

  if (!value)
  {
    clipboard->clear(mode);
    return 0;
  }

  QList<QUrl> urls;
  const QStringList paths = QString::fromUtf8(value).split(QLatin1Char('\n'), Qt::SkipEmptyParts);
  for (const QString& path : paths)
  {
    if (QDir::isAbsolutePath(path))
      urls.append(QUrl::fromLocalFile(path));
  }

  if (urls.isEmpty())
    return 0;

  QMimeData* mimeData = new QMimeData();
  mimeData->setUrls(urls);
  clipboard->setMimeData(mimeData, mode);
  return 0;
}

static char* qtClipboardGetFilesAttrib(Ihandle* ih)
{
  QClipboard* clipboard = QGuiApplication::clipboard();
  QClipboard::Mode mode = qtClipboardMode(ih);

  if (!clipboard)
    return nullptr;

  const QMimeData* mimeData = clipboard->mimeData(mode);
  if (!mimeData || !mimeData->hasUrls())
    return nullptr;

  QStringList files;
  const QList<QUrl> urls = mimeData->urls();
  for (const QUrl& url : urls)
  {
    if (url.isLocalFile())
      files.append(url.toLocalFile());
  }

  if (files.isEmpty())
    return nullptr;

  return iupStrReturnStr(files.join(QLatin1Char('\n')).toUtf8().constData());
}

static char* qtClipboardGetFilesAvailableAttrib(Ihandle* ih)
{
  QClipboard* clipboard = QGuiApplication::clipboard();
  QClipboard::Mode mode = qtClipboardMode(ih);

  if (!clipboard)
    return nullptr;

  const QMimeData* mimeData = clipboard->mimeData(mode);
  return iupStrReturnBoolean(mimeData && mimeData->hasUrls());
}

static int qtClipboardSetAddFormatAttrib(Ihandle* ih, const char* value)
{
  (void)ih;
  (void)value;
  return 0;
}

static QMetaObject::Connection qt_clipboard_changed;

extern "C" IUP_SDK_API void iupdrvSetClipboardChangedFunction(Icallback func)
{
  QClipboard* clipboard = QGuiApplication::clipboard();
  if (!clipboard)
    return;

  if (func && !qt_clipboard_changed)
  {
    qt_clipboard_changed = QObject::connect(clipboard, &QClipboard::dataChanged, clipboard, []() {
      IFidle cb = (IFidle)IupGetFunction("CLIPBOARDCHANGED_CB");
      if (cb && cb() == IUP_CLOSE)
        IupExitLoop();
    });
  }
  else if (!func && qt_clipboard_changed)
  {
    QObject::disconnect(qt_clipboard_changed);
    qt_clipboard_changed = QMetaObject::Connection();
  }
}

/****************************************************************************
 * Class Initialization
 ****************************************************************************/

extern "C" IUP_API Ihandle* IupClipboard(void)
{
  return IupCreate("clipboard");
}

extern "C" Iclass* iupClipboardNewClass(void)
{
  Iclass* ic = iupClassNew(nullptr);

  ic->name = const_cast<char*>("clipboard");
  ic->format = nullptr;
  ic->nativetype = IUP_TYPEOTHER;
  ic->childtype = IUP_CHILDNONE;
  ic->is_interactive = 0;

  ic->New = iupClipboardNewClass;

  iupClassRegisterAttribute(ic, "TEXT", qtClipboardGetTextAttrib, qtClipboardSetTextAttrib, nullptr, nullptr, IUPAF_NOT_MAPPED|IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "TEXTAVAILABLE", qtClipboardGetTextAvailableAttrib, nullptr, nullptr, nullptr, IUPAF_READONLY|IUPAF_NOT_MAPPED|IUPAF_NO_INHERIT);

  iupClassRegisterAttribute(ic, "NATIVEIMAGE", qtClipboardGetNativeImageAttrib, qtClipboardSetNativeImageAttrib, nullptr, nullptr, IUPAF_NO_STRING|IUPAF_NOT_MAPPED|IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "IMAGE", nullptr, qtClipboardSetImageAttrib, nullptr, nullptr, IUPAF_IHANDLENAME|IUPAF_WRITEONLY|IUPAF_NOT_MAPPED|IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "IMAGEAVAILABLE", qtClipboardGetImageAvailableAttrib, nullptr, nullptr, nullptr, IUPAF_READONLY|IUPAF_NOT_MAPPED|IUPAF_NO_INHERIT);

  iupClassRegisterAttribute(ic, "NATIVEVECTORIMAGE", qtClipboardGetNativeVectorImageAttrib, qtClipboardSetNativeVectorImageAttrib, nullptr, nullptr, IUPAF_NO_STRING|IUPAF_NOT_MAPPED|IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "PDFAVAILABLE", qtClipboardGetPDFAvailableAttrib, nullptr, nullptr, nullptr, IUPAF_READONLY|IUPAF_NOT_MAPPED|IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "SAVENATIVEVECTORIMAGE", nullptr, qtClipboardSetSaveNativeVectorImageAttrib, nullptr, nullptr, IUPAF_WRITEONLY|IUPAF_NOT_MAPPED|IUPAF_NO_INHERIT);

  iupClassRegisterAttribute(ic, "HTML", qtClipboardGetHTMLAttrib, qtClipboardSetHTMLAttrib, nullptr, nullptr, IUPAF_NOT_MAPPED|IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "HTMLAVAILABLE", qtClipboardGetHTMLAvailableAttrib, nullptr, nullptr, nullptr, IUPAF_READONLY|IUPAF_NOT_MAPPED|IUPAF_NO_INHERIT);

  iupClassRegisterAttribute(ic, "FILES", qtClipboardGetFilesAttrib, qtClipboardSetFilesAttrib, nullptr, nullptr, IUPAF_NOT_MAPPED|IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "FILESAVAILABLE", qtClipboardGetFilesAvailableAttrib, nullptr, nullptr, nullptr, IUPAF_READONLY|IUPAF_NOT_MAPPED|IUPAF_NO_INHERIT);

  iupClassRegisterAttribute(ic, "ADDFORMAT", nullptr, qtClipboardSetAddFormatAttrib, nullptr, nullptr, IUPAF_WRITEONLY|IUPAF_NOT_MAPPED|IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "FORMAT", nullptr, nullptr, nullptr, nullptr, IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "FORMATAVAILABLE", qtClipboardGetFormatAvailableAttrib, nullptr, nullptr, nullptr, IUPAF_READONLY|IUPAF_NOT_MAPPED|IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "FORMATDATA", qtClipboardGetFormatDataAttrib, qtClipboardSetFormatDataAttrib, nullptr, nullptr, IUPAF_NO_STRING | IUPAF_NOT_MAPPED | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "FORMATDATASTRING", qtClipboardGetFormatDataStringAttrib, qtClipboardSetFormatDataStringAttrib, nullptr, nullptr, IUPAF_NOT_MAPPED | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "FORMATDATASIZE", nullptr, nullptr, nullptr, nullptr, IUPAF_NO_INHERIT);

  iupClassRegisterAttribute(ic, "SELECTION", nullptr, nullptr, "CLIPBOARD", nullptr, IUPAF_NOT_MAPPED|IUPAF_NO_INHERIT);

  return ic;
}
