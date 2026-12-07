/** \file
 * \brief Terminal Control images: Kitty graphics protocol, sixel and iTerm2 inline images.
 *
 * See Copyright Notice in "iup.h"
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <sys/stat.h>
#include <fcntl.h>
#ifdef _WIN32
#include <io.h>
#else
#include <unistd.h>
#endif

#include "iup_terminal.h"

#ifdef _WIN32
typedef struct _stat ItermStat;
#define ITERM_OPEN(p) _open(p, _O_RDONLY | _O_BINARY)
#define ITERM_FSTAT _fstat
#define ITERM_LSEEK _lseek
#define ITERM_READ(fd, b, n) _read(fd, b, (unsigned int)(n))
#define ITERM_CLOSE _close
#else
typedef struct stat ItermStat;
#define ITERM_OPEN(p) open(p, O_RDONLY | O_NONBLOCK | O_NOCTTY)
#define ITERM_FSTAT fstat
#define ITERM_LSEEK lseek
#define ITERM_READ(fd, b, n) read(fd, b, n)
#define ITERM_CLOSE close
#endif

#define ITERM_IMG_MAXDIM 10000
#define ITERM_IMG_NOROW (-0x7FFFFFFF)
#define ITERM_KITTY_CTRL_MAX 1024
#define ITERM_DEF_QUOTA (320.0 * 1024 * 1024)

typedef struct _ItermKittyCmd
{
  char a, t, o, d;
  int f, s, v, S, O, m, x, y, w, h, X, Y, c, r, C, z, q, U, P;
  unsigned int i, I, p;
  int other;
} ItermKittyCmd;

typedef struct _ItermB64
{
  unsigned int acc;
  int bits;
  unsigned char* data;
  size_t len, alloc;
  int overflow;
} ItermB64;

struct _ItermKitty
{
  int phase;
  char ctrl[ITERM_KITTY_CTRL_MAX];
  int ctrl_len;
  ItermB64 buf;
  int loading;
  int ctrl_done;
  ItermKittyCmd cmd;
};

struct _ItermSixel
{
  int p2;
  int x, y;
  int color;
  unsigned int* pal;
  unsigned int priv[256];
  int ra_w, ra_h;
  int alloc_w, alloc_h;
  int max_x, max_y;
  unsigned char* px;
  int repeat;
  char cmd;
  int params[5];
  int nparams;
  int fail;
};


struct _ItermITerm
{
  ItermB64 buf;
  char args[ITERM_OSC_MAX];
  int active;
  int multipart;
};

/* VT340 default color registers, in percent */
static const unsigned char iterm_sixel_vt340[16][3] = {
  {  0,  0,  0 }, { 20, 20, 80 }, { 80, 13, 13 }, { 20, 80, 20 },
  { 80, 20, 80 }, { 20, 80, 80 }, { 80, 80, 20 }, { 53, 53, 53 },
  { 26, 26, 26 }, { 33, 33, 60 }, { 60, 26, 26 }, { 33, 60, 33 },
  { 60, 33, 60 }, { 33, 60, 60 }, { 60, 60, 33 }, { 80, 80, 80 }
};

static void itermImgRespond(Iterm* t, const char* str)
{
  if (t->cb.response)
    t->cb.response(t->cb_user, str, (int)strlen(str));
}

static void itermB64Trim(ItermB64* b)
{
  b->len = 0;
  b->overflow = 0;
  b->acc = 0;
  b->bits = 0;
  if (b->alloc > 4 * 1024 * 1024)
  {
    free(b->data);
    b->data = NULL;
    b->alloc = 0;
  }
}

static int itermBase64Value(unsigned char c)
{
  if (c >= 'A' && c <= 'Z') return c - 'A';
  if (c >= 'a' && c <= 'z') return c - 'a' + 26;
  if (c >= '0' && c <= '9') return c - '0' + 52;
  if (c == '+' || c == '-') return 62;
  if (c == '/' || c == '_') return 63;
  return -1;
}

static void itermB64Append(Iterm* t, ItermB64* b, unsigned char byte)
{
  if (b->overflow)
    return;
  if (b->len == b->alloc)
  {
    double limit = t->img_quota + 65536;
    size_t alloc = b->alloc ? 2 * b->alloc : 65536;
    unsigned char* data;
    if ((double)alloc > limit)
      alloc = (size_t)limit;
    if (alloc <= b->len)
    {
      b->overflow = 1;
      return;
    }
    data = (unsigned char*)realloc(b->data, alloc);
    if (!data)
    {
      b->overflow = 1;
      return;
    }
    b->data = data;
    b->alloc = alloc;
  }
  b->data[b->len++] = byte;
}

static void itermB64Byte(Iterm* t, ItermB64* b, unsigned char c)
{
  int v = itermBase64Value(c);
  if (v < 0)
    return;
  b->acc = (b->acc << 6) | (unsigned int)v;
  b->bits += 6;
  if (b->bits >= 8)
  {
    b->bits -= 8;
    itermB64Append(t, b, (unsigned char)(b->acc >> b->bits));
  }
}

static unsigned int itermLe16(const unsigned char* p) { return (unsigned int)p[0] | ((unsigned int)p[1] << 8); }
static unsigned int itermBe16(const unsigned char* p) { return ((unsigned int)p[0] << 8) | p[1]; }
static unsigned int itermLe24(const unsigned char* p) { return itermLe16(p) | ((unsigned int)p[2] << 16); }
static unsigned int itermLe32(const unsigned char* p) { return itermLe24(p) | ((unsigned int)p[3] << 24); }
static unsigned int itermBe32(const unsigned char* p) { return (itermBe16(p) << 16) | itermBe16(p + 2); }

/* the size is read from the file header, so no decoder allocates for a forged size */
static int itermImageSniff(const unsigned char* d, size_t len, unsigned int* w, unsigned int* h)
{
  if (len >= 24 && memcmp(d, "\x89PNG\r\n\x1a\n", 8) == 0 && memcmp(d + 12, "IHDR", 4) == 0)
  {
    *w = itermBe32(d + 16);
    *h = itermBe32(d + 20);
    return 1;
  }
  if (len >= 10 && (memcmp(d, "GIF87a", 6) == 0 || memcmp(d, "GIF89a", 6) == 0))
  {
    *w = itermLe16(d + 6);
    *h = itermLe16(d + 8);
    return 1;
  }
  if (len >= 26 && d[0] == 'B' && d[1] == 'M')
  {
    unsigned int uh;
    if (itermLe32(d + 14) == 12)
    {
      *w = itermLe16(d + 18);
      *h = itermLe16(d + 20);
      return 1;
    }
    uh = itermLe32(d + 22);
    *w = itermLe32(d + 18);
    *h = (uh & 0x80000000u) ? 0u - uh : uh;
    return 1;
  }
  if (len >= 30 && memcmp(d, "RIFF", 4) == 0 && memcmp(d + 8, "WEBP", 4) == 0)
  {
    if (memcmp(d + 12, "VP8 ", 4) == 0)
    {
      *w = itermLe16(d + 26) & 0x3FFF;
      *h = itermLe16(d + 28) & 0x3FFF;
      return 1;
    }
    if (memcmp(d + 12, "VP8L", 4) == 0 && d[20] == 0x2F)
    {
      *w = 1 + (((unsigned int)(d[22] & 0x3F) << 8) | d[21]);
      *h = 1 + (((unsigned int)(d[24] & 0x0F) << 10) | ((unsigned int)d[23] << 2) | ((d[22] & 0xC0) >> 6));
      return 1;
    }
    if (memcmp(d + 12, "VP8X", 4) == 0)
    {
      *w = 1 + itermLe24(d + 24);
      *h = 1 + itermLe24(d + 27);
      return 1;
    }
    return 0;
  }
  if (len >= 8 && (memcmp(d, "II*\0", 4) == 0 || memcmp(d, "MM\0*", 4) == 0))
  {
    int le = d[0] == 'I';
    size_t ifd = le ? itermLe32(d + 4) : itermBe32(d + 4);
    unsigned int n, k, found = 0;
    if (ifd >= len || len - ifd < 2)
      return 0;
    n = le ? itermLe16(d + ifd) : itermBe16(d + ifd);
    for (k = 0; k < n && (size_t)(k + 1) * 12 <= len - ifd - 2; k++)
    {
      const unsigned char* e = d + ifd + 2 + k * 12;
      unsigned int tag = le ? itermLe16(e) : itermBe16(e);
      unsigned int type = le ? itermLe16(e + 2) : itermBe16(e + 2);
      unsigned int value = type == 3 ? (le ? itermLe16(e + 8) : itermBe16(e + 8)) : (le ? itermLe32(e + 8) : itermBe32(e + 8));
      if (tag == 256)
      {
        *w = value;
        found |= 1;
      }
      else if (tag == 257)
      {
        *h = value;
        found |= 2;
      }
    }
    return found == 3;
  }
  if (len >= 4 && d[0] == 0xFF && d[1] == 0xD8)
  {
    size_t pos = 2;
    while (pos + 4 <= len)
    {
      unsigned char marker;
      if (d[pos] != 0xFF)
        return 0;
      marker = d[pos + 1];
      if (marker == 0xFF)
      {
        pos++;
        continue;
      }
      if (marker == 0x01 || (marker >= 0xD0 && marker <= 0xD9))
      {
        pos += 2;
        continue;
      }
      if (marker >= 0xC0 && marker <= 0xCF && marker != 0xC4 && marker != 0xC8 && marker != 0xCC)
      {
        if (pos + 9 > len)
          return 0;
        *h = itermBe16(d + pos + 5);
        *w = itermBe16(d + pos + 7);
        return 1;
      }
      pos += 2 + itermBe16(d + pos + 2);
    }
  }
  return 0;
}

static int itermImgCellW(Iterm* t)
{
  return t->cell_w > 0 ? t->cell_w : 8;
}

static int itermImgCellH(Iterm* t)
{
  return t->cell_h > 0 ? t->cell_h : 16;
}

static void itermSixelDefaultPalette(unsigned int* pal)
{
  int i;
  memset(pal, 0, 256 * sizeof(unsigned int));
  for (i = 0; i < 16; i++)
    pal[i] = ((unsigned int)((iterm_sixel_vt340[i][0] * 255 + 50) / 100) << 16) |
             ((unsigned int)((iterm_sixel_vt340[i][1] * 255 + 50) / 100) << 8) |
             (unsigned int)((iterm_sixel_vt340[i][2] * 255 + 50) / 100);
}

/*****************************************************************************/

static ItermImage* itermImageNew(Iterm* t, int width, int height, unsigned char* rgba)
{
  ItermImage* img = (ItermImage*)calloc(1, sizeof(ItermImage));
  if (!img)
    return NULL;

  if (t->images_count == t->images_alloc)
  {
    int alloc = t->images_alloc ? 2 * t->images_alloc : 16;
    ItermImage** images = (ItermImage**)realloc(t->images, alloc * sizeof(ItermImage*));
    if (!images)
    {
      free(img);
      return NULL;
    }
    t->images = images;
    t->images_alloc = alloc;
  }

  img->width = width;
  img->height = height;
  img->rgba = rgba;
  img->serial = ++t->img_serial;
  t->images[t->images_count++] = img;
  t->img_bytes += (double)width * height * 4;
  return img;
}

static void itermImageFree(Iterm* t, ItermImage* img)
{
  int i;
  for (i = 0; i < t->images_count; i++)
  {
    if (t->images[i] == img)
    {
      memmove(&t->images[i], &t->images[i + 1], (t->images_count - i - 1) * sizeof(ItermImage*));
      t->images_count--;
      break;
    }
  }
  t->img_bytes -= (double)img->width * img->height * 4;
  if (img->handle && t->cb.image_free)
    t->cb.image_free(t->cb_user, img->handle);
  free(img->rgba);
  free(img);
}

static ItermImage* itermImageById(Iterm* t, unsigned int id)
{
  int i;
  if (!id)
    return NULL;
  for (i = 0; i < t->images_count; i++)
  {
    if (!t->images[i]->cells && t->images[i]->id == id)
      return t->images[i];
  }
  return NULL;
}

static ItermImage* itermImageByNumber(Iterm* t, unsigned int number)
{
  ItermImage* found = NULL;
  int i;
  for (i = 0; i < t->images_count; i++)
  {
    ItermImage* img = t->images[i];
    if (!img->cells && img->number == number && (!found || img->serial > found->serial))
      found = img;
  }
  return found;
}

static ItermPlacement* itermPlaceAdd(Iterm* t, ItermImage* img)
{
  ItermPlacement* p;
  if (t->places_count == t->places_alloc)
  {
    int alloc = t->places_alloc ? 2 * t->places_alloc : 16;
    ItermPlacement* places = (ItermPlacement*)realloc(t->places, alloc * sizeof(ItermPlacement));
    if (!places)
      return NULL;
    t->places = places;
    t->places_alloc = alloc;
  }
  p = &t->places[t->places_count++];
  memset(p, 0, sizeof(ItermPlacement));
  p->image = img;
  img->refs++;
  if (img->cells)
    t->img_cells++;
  return p;
}

static void itermPlaceRemove(Iterm* t, int index, int free_image)
{
  ItermImage* img = t->places[index].image;

  int rows = t->places[index].rows, i;

  memmove(&t->places[index], &t->places[index + 1], (t->places_count - index - 1) * sizeof(ItermPlacement));
  t->places_count--;
  if (rows >= t->img_maxrows)
  {
    t->img_maxrows = 0;
    for (i = 0; i < t->places_count; i++)
    {
      if (t->places[i].rows > t->img_maxrows)
        t->img_maxrows = t->places[i].rows;
    }
  }

  img->refs--;
  if (img->cells)
    t->img_cells--;
  if (img->refs == 0 && (img->cells || free_image))
    itermImageFree(t, img);

  iupTermScreenDamageAll(t);
}

static void itermImageRemove(Iterm* t, ItermImage* img)
{
  int i, cells = img->cells;
  for (i = t->places_count - 1; i >= 0; i--)
  {
    if (t->places[i].image == img)
      itermPlaceRemove(t, i, 0);
  }
  if (!cells)
    itermImageFree(t, img);
}

/*****************************************************************************/

unsigned int iupTermImageLineTag(Iterm* t, ItermLine* line)
{
  if (!line->image)
  {
    t->img_next_tag++;
    if (!t->img_next_tag)
      t->img_next_tag = 1;
    line->image = t->img_next_tag;
  }
  return line->image;
}

void iupTermImageDropTag(Iterm* t, unsigned int tag)
{
  int i;
  for (i = t->places_count - 1; i >= 0; i--)
  {
    if (t->places[i].tag == tag)
      itermPlaceRemove(t, i, 0);
  }
}

static int itermCellClearRows(Iterm* t, ItermImage* img, int y0, int y1)
{
  int x, y;
  if (!img->rgba)
    return 1;
  if (y0 < 0) y0 = 0;
  if (y1 > img->height) y1 = img->height;
  for (y = y0; y < y1; y++)
  {
    unsigned char* px = img->rgba + (size_t)y * img->width * 4;
    for (x = 0; x < img->width; x++, px += 4)
    {
      if (px[3])
      {
        px[0] = px[1] = px[2] = px[3] = 0;
        img->opaque--;
      }
    }
  }
  if (img->handle && t->cb.image_free)
    t->cb.image_free(t->cb_user, img->handle);
  img->handle = NULL;
  return img->opaque > 0;
}

void iupTermImageCarry(Iterm* t, ItermLine* from, ItermLine* to)
{
  unsigned int tag = from->image;
  int i;

  from->image = 0;
  if (!tag)
    return;

  for (i = t->places_count - 1; i >= 0; i--)
  {
    ItermPlacement* p = &t->places[i];
    if (p->tag != tag)
      continue;
    if (p->skip + 1 >= p->rows)
      itermPlaceRemove(t, i, 0);
    else
    {
      p->skip++;
      p->tag = iupTermImageLineTag(t, to);
      if (p->image->cells && !itermCellClearRows(t, p->image, 0, p->skip * p->cell_h - p->off_y))
        itermPlaceRemove(t, i, 0);
    }
  }
}

void iupTermImageClearLines(Iterm* t, ItermLine* lines, int count)
{
  int i;
  for (i = 0; i < count; i++)
  {
    if (lines[i].image)
    {
      iupTermImageDropTag(t, lines[i].image);
      lines[i].image = 0;
    }
  }
}

static ItermLine* itermImgLine(Iterm* t, int row)
{
  if (row >= 0)
    return iupTermScreenLine(t, row);
  if (t->modes & ITERM_MODE_ALTSCREEN)
    return NULL;
  return iupTermScreenHistoryLine(t, t->sb_count + row);
}

static int itermPlaceTop(Iterm* t, ItermPlacement* p)
{
  int r;
  for (r = -t->img_maxrows; r < t->rows; r++)
  {
    ItermLine* line = itermImgLine(t, r);
    if (line && line->image == p->tag)
      return r - p->skip;
  }
  return ITERM_IMG_NOROW;
}

static int itermPlaceHits(Iterm* t, ItermPlacement* p, int row, int c0, int c1)
{
  int top = itermPlaceTop(t, p);
  if (top == ITERM_IMG_NOROW)
    return 0;
  if (row < top || row >= top + p->rows)
    return 0;
  return c1 >= p->col && c0 < p->col + p->cols;
}

static int itermPlaceOnScreen(Iterm* t, ItermPlacement* p)
{
  int top = itermPlaceTop(t, p);
  return top != ITERM_IMG_NOROW && top + p->rows > 0 && top < t->rows;
}

/* text clears the image pixels under the cells it writes, like the text on a VT340 graphics plane */
static int itermCellErase(Iterm* t, ItermPlacement* p, int ry, int c0, int c1)
{
  ItermImage* img = p->image;
  int x0, x1, y0, y1, x, y;

  if (!img->rgba)
    return 1;

  if (c0 < p->col) c0 = p->col;
  if (c1 > p->col + p->cols - 1) c1 = p->col + p->cols - 1;
  x0 = p->src_x + (int)((double)((c0 - p->col) * p->cell_w - p->off_x) * p->src_w / p->pix_w);
  x1 = p->src_x + (int)((double)((c1 - p->col + 1) * p->cell_w - p->off_x) * p->src_w / p->pix_w + 0.999);
  y0 = p->src_y + (int)((double)(ry * p->cell_h - p->off_y) * p->src_h / p->pix_h);
  y1 = p->src_y + (int)((double)((ry + 1) * p->cell_h - p->off_y) * p->src_h / p->pix_h + 0.999);
  if (x0 < 0) x0 = 0;
  if (y0 < 0) y0 = 0;
  if (x1 > img->width) x1 = img->width;
  if (y1 > img->height) y1 = img->height;
  if (x0 >= x1 || y0 >= y1)
    return 1;

  for (y = y0; y < y1; y++)
  {
    unsigned char* px = img->rgba + ((size_t)y * img->width + x0) * 4;
    for (x = x0; x < x1; x++, px += 4)
    {
      if (px[3])
      {
        px[0] = px[1] = px[2] = px[3] = 0;
        img->opaque--;
      }
    }
  }

  if (img->handle && t->cb.image_free)
    t->cb.image_free(t->cb_user, img->handle);
  img->handle = NULL;
  iupTermScreenDamageAll(t);
  return img->opaque > 0;
}

/* ED 2 removes the images that intersect the screen; the pixels of cell images on it were already erased */
void iupTermImageClearScreen(Iterm* t)
{
  int i;
  for (i = t->places_count - 1; i >= 0; i--)
  {
    if (!t->places[i].image->cells && itermPlaceOnScreen(t, &t->places[i]))
      itermPlaceRemove(t, i, 0);
  }
}

void iupTermImageTouch(Iterm* t, int row, int c0, int c1)
{
  int r, i;

  if (!t->img_cells)
    return;

  for (r = row - t->img_maxrows + 1; r < row + t->img_maxrows; r++)
  {
    ItermLine* line = itermImgLine(t, r);
    if (!line || !line->image)
      continue;
    for (i = t->places_count - 1; i >= 0; i--)
    {
      ItermPlacement* p = &t->places[i];
      int top;
      if (p->tag != line->image || !p->image->cells)
        continue;
      top = r - p->skip;
      if (row >= top && row < top + p->rows && c1 >= p->col && c0 < p->col + p->cols &&
          !itermCellErase(t, p, row - top, c0, c1))
        itermPlaceRemove(t, i, 0);
    }
  }
}

void iupTermImageEnforceQuota(Iterm* t, ItermImage* keep)
{
  while (t->img_bytes > t->img_quota)
  {
    ItermImage* oldest = NULL;
    int i;
    for (i = 0; i < t->images_count; i++)
    {
      ItermImage* img = t->images[i];
      if (img != keep && img->refs == 0 && (!oldest || img->serial < oldest->serial))
        oldest = img;
    }
    if (!oldest)
    {
      for (i = 0; i < t->images_count; i++)
      {
        ItermImage* img = t->images[i];
        if (img != keep && (!oldest || img->serial < oldest->serial))
          oldest = img;
      }
    }
    if (!oldest)
      break;
    itermImageRemove(t, oldest);
  }
}

static void itermImgMaxRows(Iterm* t, ItermPlacement* p)
{
  if (p->rows > t->img_maxrows)
    t->img_maxrows = p->rows;
}

void iupTermImageInit(Iterm* t)
{
  t->graphics = 1;
  t->img_quota = ITERM_DEF_QUOTA;
  itermSixelDefaultPalette(t->sixel_palette);
}

void iupTermImageReset(Iterm* t)
{
  int i;
  ItermLine* screens[2];

  screens[0] = t->lines;
  screens[1] = t->alt_lines;
  for (i = 0; i < 2; i++)
  {
    int r;
    if (!screens[i])
      continue;
    for (r = 0; r < t->rows; r++)
      screens[i][r].image = 0;
  }
  for (i = 0; i < t->sb_count; i++)
    iupTermScreenHistoryLine(t, i)->image = 0;

  t->places_count = 0;
  t->img_cells = 0;
  t->img_maxrows = 0;
  while (t->images_count > 0)
    itermImageFree(t, t->images[t->images_count - 1]);

  if (t->kitty)
    t->kitty->loading = 0;
  if (t->iterm)
  {
    t->iterm->active = 0;
    t->iterm->multipart = 0;
    itermB64Trim(&t->iterm->buf);
  }
  itermSixelDefaultPalette(t->sixel_palette);
  iupTermScreenDamageAll(t);
}

void iupTermImageRelease(Iterm* t)
{
  t->places_count = 0;
  while (t->images_count > 0)
    itermImageFree(t, t->images[t->images_count - 1]);
  free(t->images);
  free(t->places);
  t->images = NULL;
  t->places = NULL;
  t->images_alloc = t->places_alloc = 0;

  if (t->kitty)
  {
    free(t->kitty->buf.data);
    free(t->kitty);
    t->kitty = NULL;
  }
  if (t->sixel)
  {
    free(t->sixel->px);
    free(t->sixel);
    t->sixel = NULL;
  }
  if (t->iterm)
  {
    free(t->iterm->buf.data);
    free(t->iterm);
    t->iterm = NULL;
  }
}

/* drops cell images entirely inside the new rectangle, so redrawing at the same spot does not pile up */
static void itermCellReplace(Iterm* t, int row, int col, int rows, int cols)
{
  int i;
  for (i = t->places_count - 1; i >= 0; i--)
  {
    ItermPlacement* p = &t->places[i];
    int top;
    if (!p->image->cells)
      continue;
    top = itermPlaceTop(t, p);
    if (top == ITERM_IMG_NOROW)
      continue;
    if (top >= row && top + p->rows <= row + rows && p->col >= col && p->col + p->cols <= col + cols)
      itermPlaceRemove(t, i, 0);
  }
}

/*****************************************************************************/

static void itermKittyReply(Iterm* t, ItermKittyCmd* c, unsigned int id, const char* err)
{
  char buf[320];
  int len;

  if (!c->i && !c->I)
    return;
  if (c->q >= 2 || (!err && c->q >= 1))
    return;

  len = sprintf(buf, "\033_G");
  if (c->i || id)
    len += sprintf(buf + len, "i=%u", c->i ? c->i : id);
  if (c->I)
    len += sprintf(buf + len, "%sI=%u", len > 3 ? "," : "", c->I);
  if (c->p)
    len += sprintf(buf + len, ",p=%u", c->p);
  sprintf(buf + len, ";%.200s\033\\", err ? err : "OK");
  itermImgRespond(t, buf);
}

static int itermKittyInt(const char* value)
{
  long v = strtol(value, NULL, 10);
  if (v > 0x7FFFFFFFL) v = 0x7FFFFFFFL;
  if (v < -0x7FFFFFFFL) v = -0x7FFFFFFFL;
  return (int)v;
}

static void itermKittyParseCtrl(ItermKitty* k, ItermKittyCmd* c)
{
  char* s = k->ctrl;
  memset(c, 0, sizeof(ItermKittyCmd));
  k->ctrl[k->ctrl_len] = 0;

  while (*s)
  {
    char key = *s++;
    char* value;
    if (*s != '=')
      break;
    value = ++s;
    while (*s && *s != ',')
      s++;
    if (*s == ',')
      *s++ = 0;

    if (key != 'm' && key != 'q')
      c->other = 1;

    switch (key)
    {
    case 'a': c->a = value[0]; break;
    case 't': c->t = value[0]; break;
    case 'o': c->o = value[0]; break;
    case 'd': c->d = value[0]; break;
    case 'f': c->f = itermKittyInt(value); break;
    case 's': c->s = itermKittyInt(value); break;
    case 'v': c->v = itermKittyInt(value); break;
    case 'S': c->S = itermKittyInt(value); break;
    case 'O': c->O = itermKittyInt(value); break;
    case 'm': c->m = itermKittyInt(value); break;
    case 'x': c->x = itermKittyInt(value); break;
    case 'y': c->y = itermKittyInt(value); break;
    case 'w': c->w = itermKittyInt(value); break;
    case 'h': c->h = itermKittyInt(value); break;
    case 'X': c->X = itermKittyInt(value); break;
    case 'Y': c->Y = itermKittyInt(value); break;
    case 'c': c->c = itermKittyInt(value); break;
    case 'r': c->r = itermKittyInt(value); break;
    case 'C': c->C = itermKittyInt(value); break;
    case 'z': c->z = itermKittyInt(value); break;
    case 'q': c->q = itermKittyInt(value); break;
    case 'U': c->U = itermKittyInt(value); break;
    case 'P': c->P = itermKittyInt(value); break;
    case 'i': c->i = (unsigned int)strtoul(value, NULL, 10); break;
    case 'I': c->I = (unsigned int)strtoul(value, NULL, 10); break;
    case 'p': c->p = (unsigned int)strtoul(value, NULL, 10); break;
    }
  }
}

static char* itermRealPath(const char* path)
{
#ifdef _WIN32
  char* resolved = (char*)malloc(4096);
  if (resolved && !_fullpath(resolved, path, 4096))
  {
    free(resolved);
    resolved = NULL;
  }
  return resolved;
#else
  return realpath(path, NULL);
#endif
}

static int itermPathUnder(const char* path, const char* dir)
{
  char* rdir;
  size_t len;
  int under;

  if (!dir || !dir[0])
    return 0;
  rdir = itermRealPath(dir);
  if (!rdir)
    return 0;
  len = strlen(rdir);
  while (len > 1 && (rdir[len - 1] == '/' || rdir[len - 1] == '\\'))
    len--;
  under = strncmp(path, rdir, len) == 0 && (path[len] == '/' || path[len] == '\\');
  free(rdir);
  return under;
}

static int itermKittyPathAllowed(const char* path, char medium)
{
  const char* name = path + strlen(path);

  if (medium == 'f')
    return !itermPathUnder(path, "/proc") && !itermPathUnder(path, "/sys") && !itermPathUnder(path, "/dev");

  while (name > path && name[-1] != '/' && name[-1] != '\\')
    name--;
  if (!strstr(name, "tty-graphics-protocol"))
    return 0;
  return itermPathUnder(path, getenv("TMPDIR")) || itermPathUnder(path, getenv("TEMP")) ||
         itermPathUnder(path, getenv("TMP")) || itermPathUnder(path, "/tmp") || itermPathUnder(path, "/dev/shm");
}

static unsigned char* itermKittyReadFile(Iterm* t, ItermKittyCmd* c, const char* name, size_t* out_len, const char** err)
{
  ItermStat st;
  unsigned char* buf;
  size_t size, got = 0;
  char* path = itermRealPath(name);
  int fd;

  if (!path || !itermKittyPathAllowed(path, c->t))
  {
    free(path);
    *err = "EPERM:path not allowed";
    return NULL;
  }

  fd = ITERM_OPEN(path);
  if (fd < 0)
  {
    free(path);
    *err = "EBADF:cannot open file";
    return NULL;
  }
  if (ITERM_FSTAT(fd, &st) != 0 || (st.st_mode & S_IFMT) != S_IFREG)
  {
    ITERM_CLOSE(fd);
    free(path);
    *err = "EBADF:not a regular file";
    return NULL;
  }
  if (c->O < 0 || (double)c->O > (double)st.st_size)
  {
    ITERM_CLOSE(fd);
    free(path);
    *err = "EINVAL:bad offset";
    return NULL;
  }

  size = (size_t)st.st_size - (size_t)c->O;
  if (c->S > 0 && (size_t)c->S < size)
    size = (size_t)c->S;
  if ((double)size > t->img_quota)
  {
    ITERM_CLOSE(fd);
    free(path);
    *err = "EFBIG:file too large";
    return NULL;
  }

  buf = (unsigned char*)malloc(size ? size : 1);
  if (!buf || ITERM_LSEEK(fd, c->O, SEEK_SET) < 0)
  {
    free(buf);
    ITERM_CLOSE(fd);
    free(path);
    *err = "ENOMEM:cannot read file";
    return NULL;
  }
  while (got < size)
  {
    size_t chunk = size - got > 0x40000000 ? 0x40000000 : size - got;
    int n = (int)ITERM_READ(fd, buf + got, chunk);
    if (n <= 0)
      break;
    got += (size_t)n;
  }
  ITERM_CLOSE(fd);

  if (c->t == 't')
    remove(path);
  free(path);

  *out_len = got;
  return buf;
}

static unsigned char* itermKittyDecode(Iterm* t, ItermKittyCmd* c, const unsigned char* data, size_t len,
                                       int* width, int* height, const char** err)
{
  unsigned char* rgba;
  int format = c->f ? c->f : 32;

  if (format == 100)
  {
    unsigned int pw, ph;
    if (!t->cb.decode || len < 8 || len > 0x7FFFFFFF || memcmp(data, "\x89PNG", 4) != 0 || !itermImageSniff(data, len, &pw, &ph))
    {
      *err = "EBADPNG:not a PNG image";
      return NULL;
    }
    if (pw == 0 || ph == 0 || pw > ITERM_IMG_MAXDIM || ph > ITERM_IMG_MAXDIM)
    {
      *err = "EINVAL:bad image size";
      return NULL;
    }
    if ((double)pw * ph * 4 > t->img_quota)
    {
      *err = "EFBIG:image exceeds the memory quota";
      return NULL;
    }
    rgba = t->cb.decode(t->cb_user, data, (int)len, width, height);
    if (!rgba)
      *err = "EBADPNG:cannot decode PNG";
    return rgba;
  }

  if (format == 24 || format == 32)
  {
    int bpp = format / 8;
    size_t i, count;
    if (c->s <= 0 || c->v <= 0 || c->s > ITERM_IMG_MAXDIM || c->v > ITERM_IMG_MAXDIM)
    {
      *err = "EINVAL:bad image size";
      return NULL;
    }
    count = (size_t)c->s * c->v;
    if (len < count * bpp)
    {
      *err = "ENODATA:insufficient image data";
      return NULL;
    }
    rgba = (unsigned char*)malloc(count * 4);
    if (!rgba)
    {
      *err = "ENOMEM:out of memory";
      return NULL;
    }
    if (bpp == 4)
      memcpy(rgba, data, count * 4);
    else
    {
      for (i = 0; i < count; i++)
      {
        rgba[i * 4] = data[i * 3];
        rgba[i * 4 + 1] = data[i * 3 + 1];
        rgba[i * 4 + 2] = data[i * 3 + 2];
        rgba[i * 4 + 3] = 255;
      }
    }
    *width = c->s;
    *height = c->v;
    return rgba;
  }

  *err = "EINVAL:unknown format";
  return NULL;
}

static void itermKittyPlace(Iterm* t, ItermKittyCmd* c, ItermImage* img)
{
  int cw = itermImgCellW(t), ch = itermImgCellH(t);
  int sx, sy, sw, sh, pw, ph, i;
  int cols = c->c > ITERM_IMG_MAXDIM / cw ? ITERM_IMG_MAXDIM / cw : c->c;
  int rows = c->r > ITERM_IMG_MAXDIM / ch ? ITERM_IMG_MAXDIM / ch : c->r;
  ItermPlacement* p;

  sx = c->x < 0 ? 0 : (c->x >= img->width ? img->width - 1 : c->x);
  sy = c->y < 0 ? 0 : (c->y >= img->height ? img->height - 1 : c->y);
  sw = (c->w > 0 && c->w < img->width - sx) ? c->w : img->width - sx;
  sh = (c->h > 0 && c->h < img->height - sy) ? c->h : img->height - sy;

  if (cols > 0 && rows > 0)
  {
    pw = cols * cw;
    ph = rows * ch;
  }
  else if (cols > 0)
  {
    pw = cols * cw;
    ph = (int)((double)sh * pw / sw + 0.5);
  }
  else if (rows > 0)
  {
    ph = rows * ch;
    pw = (int)((double)sw * ph / sh + 0.5);
  }
  else
  {
    pw = sw;
    ph = sh;
  }
  if (pw < 1) pw = 1;
  if (ph < 1) ph = 1;
  if (pw > ITERM_IMG_MAXDIM) pw = ITERM_IMG_MAXDIM;
  if (ph > ITERM_IMG_MAXDIM) ph = ITERM_IMG_MAXDIM;

  if (c->p)
  {
    for (i = t->places_count - 1; i >= 0; i--)
    {
      if (t->places[i].image == img && t->places[i].pid == c->p)
        itermPlaceRemove(t, i, 0);
    }
  }

  p = itermPlaceAdd(t, img);
  if (!p)
    return;
  p->pid = c->p;
  p->tag = iupTermImageLineTag(t, iupTermScreenLine(t, t->cy));
  p->col = t->cx;
  p->src_x = sx;
  p->src_y = sy;
  p->src_w = sw;
  p->src_h = sh;
  p->off_x = c->X < 0 ? 0 : (c->X >= cw ? cw - 1 : c->X);
  p->off_y = c->Y < 0 ? 0 : (c->Y >= ch ? ch - 1 : c->Y);
  p->pix_w = pw;
  p->pix_h = ph;
  p->cell_w = cw;
  p->cell_h = ch;
  p->cols = (p->off_x + pw + cw - 1) / cw;
  p->rows = (p->off_y + ph + ch - 1) / ch;
  p->z = c->z;
  itermImgMaxRows(t, p);
  iupTermScreenDamageAll(t);

  if (c->C != 1)
  {
    rows = p->rows;
    cols = p->cols;
    for (i = 0; i < rows - 1; i++)
      iupTermScreenLineFeed(t);
    t->cx = t->cx + cols < t->cols ? t->cx + cols : t->cols - 1;
    t->pending_wrap = 0;
  }
}

static void itermKittyTransmit(Iterm* t, ItermKittyCmd* c, unsigned char* data, size_t len)
{
  const char* err = NULL;
  unsigned char* file_data = NULL;
  unsigned char* rgba;
  int width = 0, height = 0;
  unsigned int id;
  ItermImage* img;
  char medium = c->t ? c->t : 'd';

  if (c->o == 'z')
  {
    itermKittyReply(t, c, 0, "ENOTSUP:compression is not supported");
    return;
  }
  if (c->a == 'T' && (c->U || c->P))
  {
    itermKittyReply(t, c, 0, "ENOTSUP:placeholders and relative placements are not supported");
    return;
  }

  if (medium == 'f' || medium == 't')
  {
    char* path = (char*)malloc(len + 1);
    if (!path)
      return;
    memcpy(path, data, len);
    path[len] = 0;
    file_data = itermKittyReadFile(t, c, path, &len, &err);
    free(path);
    if (!file_data)
    {
      itermKittyReply(t, c, 0, err);
      return;
    }
    data = file_data;
  }
  else if (medium != 'd')
  {
    itermKittyReply(t, c, 0, "ENOTSUP:transmission medium is not supported");
    return;
  }

  rgba = itermKittyDecode(t, c, data, len, &width, &height, &err);
  free(file_data);
  if (rgba && (width <= 0 || height <= 0 || width > ITERM_IMG_MAXDIM || height > ITERM_IMG_MAXDIM))
  {
    free(rgba);
    rgba = NULL;
    err = "EINVAL:bad image size";
  }
  if (rgba && (double)width * height * 4 > t->img_quota)
  {
    free(rgba);
    rgba = NULL;
    err = "EFBIG:image exceeds the memory quota";
  }
  if (!rgba)
  {
    itermKittyReply(t, c, 0, err);
    return;
  }

  if (c->a == 'q')
  {
    free(rgba);
    itermKittyReply(t, c, 0, NULL);
    return;
  }

  if (c->i)
  {
    id = c->i;
    img = itermImageById(t, id);
    if (img)
      itermImageRemove(t, img);
  }
  else if (c->I)
  {
    do
    {
      t->img_next_id++;
      if (t->img_next_id == 0 || t->img_next_id > 0x7FFFFFFF)
        t->img_next_id = 1;
    } while (itermImageById(t, 0x80000000u | t->img_next_id));
    id = 0x80000000u | t->img_next_id;
  }
  else
    id = 0;

  img = itermImageNew(t, width, height, rgba);
  if (!img)
  {
    free(rgba);
    itermKittyReply(t, c, 0, "ENOMEM:out of memory");
    return;
  }
  img->id = id;
  img->number = c->I;
  iupTermImageEnforceQuota(t, img);

  if (c->a == 'T')
    itermKittyPlace(t, c, img);
  itermKittyReply(t, c, id, NULL);
}

static void itermKittyPut(Iterm* t, ItermKittyCmd* c)
{
  ItermImage* img = NULL;
  if (c->U || c->P)
  {
    itermKittyReply(t, c, 0, "ENOTSUP:placeholders and relative placements are not supported");
    return;
  }
  if (c->i)
    img = itermImageById(t, c->i);
  else if (c->I)
    img = itermImageByNumber(t, c->I);
  if (!img)
  {
    itermKittyReply(t, c, 0, "ENOENT:image not found");
    return;
  }
  itermKittyPlace(t, c, img);
  itermKittyReply(t, c, img->id, NULL);
}

static void itermKittyDelete(Iterm* t, ItermKittyCmd* c)
{
  char d = c->d ? c->d : 'a';
  int upper = (d >= 'A' && d <= 'Z');
  ItermImage* target = NULL;
  unsigned int target_id = 0;
  int i;

  if (upper)
    d = (char)(d - 'A' + 'a');
  if (d == 'i')
    target = itermImageById(t, c->i);
  else if (d == 'n')
  {
    target = itermImageByNumber(t, c->I);
    if (!target)
      return;
  }
  if (target)
    target_id = target->id;

  for (i = t->places_count - 1; i >= 0; i--)
  {
    ItermPlacement* p = &t->places[i];
    int match = 0;

    if (p->image->cells)
      continue;

    switch (d)
    {
    case 'a': match = itermPlaceOnScreen(t, p); break;
    case 'i':
    case 'n': match = p->image == target && (!c->p || p->pid == c->p); break;
    case 'c': match = itermPlaceHits(t, p, t->cy, t->cx, t->cx); break;
    case 'p': match = itermPlaceHits(t, p, c->y - 1, c->x - 1, c->x - 1); break;
    case 'q': match = p->z == c->z && itermPlaceHits(t, p, c->y - 1, c->x - 1, c->x - 1); break;
    case 'x': match = c->x - 1 >= p->col && c->x - 1 < p->col + p->cols && itermPlaceOnScreen(t, p); break;
    case 'y':
      {
        int top = itermPlaceTop(t, p);
        match = top != ITERM_IMG_NOROW && c->y - 1 >= top && c->y - 1 < top + p->rows;
      }
      break;
    case 'z': match = p->z == c->z; break;
    case 'r': match = p->image->id >= (unsigned int)c->x && p->image->id <= (unsigned int)c->y; break;
    }
    if (match)
      itermPlaceRemove(t, i, upper);
  }

  if (!upper)
    return;
  if ((d == 'i' || d == 'n') && target_id)
  {
    target = itermImageById(t, target_id);
    if (target && target->refs == 0)
      itermImageFree(t, target);
  }
  else if (d == 'r')
  {
    for (i = t->images_count - 1; i >= 0; i--)
    {
      ItermImage* img = t->images[i];
      if (!img->cells && img->refs == 0 && img->id >= (unsigned int)c->x && img->id <= (unsigned int)c->y)
        itermImageFree(t, img);
    }
  }
}

static void itermKittyExecute(Iterm* t, ItermKittyCmd* c, unsigned char* data, size_t len)
{
  switch (c->a ? c->a : 't')
  {
  case 't':
  case 'T':
  case 'q':
    itermKittyTransmit(t, c, data, len);
    break;
  case 'p':
    itermKittyPut(t, c);
    break;
  case 'd':
    itermKittyDelete(t, c);
    break;
  case 'f':
  case 'a':
  case 'c':
    itermKittyReply(t, c, 0, "ENOTSUP:animation is not supported");
    break;
  default:
    itermKittyReply(t, c, 0, "EINVAL:unknown action");
    break;
  }
}

void iupTermKittyStart(Iterm* t)
{
  ItermKitty* k = t->kitty;
  if (!k)
  {
    k = (ItermKitty*)calloc(1, sizeof(ItermKitty));
    if (!k)
      return;
    t->kitty = k;
  }
  k->phase = 1;
  k->ctrl_len = 0;
  k->ctrl_done = 0;
  k->buf.acc = 0;
  k->buf.bits = 0;
}

/* a chunk carrying keys other than m and q starts a new command, dropping an abandoned transfer */
static void itermKittyCtrlDone(ItermKitty* k)
{
  ItermKittyCmd cmd;
  itermKittyParseCtrl(k, &cmd);
  k->ctrl_done = 1;

  if (k->loading && !cmd.other)
  {
    k->cmd.m = cmd.m;
    if (cmd.q)
      k->cmd.q = cmd.q;
    return;
  }
  k->loading = 0;
  itermB64Trim(&k->buf);
  k->cmd = cmd;
}

void iupTermKittyByte(Iterm* t, unsigned char c)
{
  ItermKitty* k = t->kitty;

  if (!k)
    return;

  if (k->phase == 1)
  {
    if (c == ';')
    {
      itermKittyCtrlDone(k);
      k->phase = 2;
    }
    else if (k->ctrl_len < ITERM_KITTY_CTRL_MAX - 1)
      k->ctrl[k->ctrl_len++] = (char)c;
    return;
  }
  itermB64Byte(t, &k->buf, c);
}

void iupTermKittyEnd(Iterm* t, int cancel)
{
  ItermKitty* k = t->kitty;

  if (!k)
    return;
  if (!cancel && !k->ctrl_done)
    itermKittyCtrlDone(k);
  if (cancel || !t->graphics)
  {
    k->loading = 0;
    itermB64Trim(&k->buf);
    return;
  }

  if (k->cmd.m == 1)
  {
    k->loading = 1;
    return;
  }
  k->loading = 0;

  if (k->buf.overflow)
    itermKittyReply(t, &k->cmd, 0, "EFBIG:image data too large");
  else
    itermKittyExecute(t, &k->cmd, k->buf.data, k->buf.len);
  itermB64Trim(&k->buf);
}

/*****************************************************************************/

static unsigned int itermSixelHls(int hue, int lum, int sat)
{
  double l = (lum > 100 ? 100 : lum) / 100.0;
  double s = (sat > 100 ? 100 : sat) / 100.0;
  double h = ((hue % 360) + 240) % 360;
  double chroma = (1.0 - fabs(2.0 * l - 1.0)) * s;
  double x = chroma * (1.0 - fabs(fmod(h / 60.0, 2.0) - 1.0));
  double m = l - chroma / 2.0, r, g, b;

  if (h < 60) { r = chroma; g = x; b = 0; }
  else if (h < 120) { r = x; g = chroma; b = 0; }
  else if (h < 180) { r = 0; g = chroma; b = x; }
  else if (h < 240) { r = 0; g = x; b = chroma; }
  else if (h < 300) { r = x; g = 0; b = chroma; }
  else { r = chroma; g = 0; b = x; }

  return ((unsigned int)((r + m) * 255 + 0.5) << 16) | ((unsigned int)((g + m) * 255 + 0.5) << 8) |
         (unsigned int)((b + m) * 255 + 0.5);
}

static int itermSixelEnsure(Iterm* t, ItermSixel* s, int w, int h)
{
  int nw = s->alloc_w, nh = s->alloc_h, y;
  unsigned char* px;

  if (w <= s->alloc_w && h <= s->alloc_h)
    return 1;
  if (w <= 0 || h <= 0 || w > ITERM_IMG_MAXDIM || h > ITERM_IMG_MAXDIM || (double)w * h * 4 > t->img_quota)
    return 0;

  if (w > nw) nw = (w > 2 * nw) ? w : 2 * nw;
  if (h > nh) nh = (h > 2 * nh) ? h : 2 * nh;
  if (nw < 64) nw = 64;
  if (nh < 60) nh = 60;
  if (nw > ITERM_IMG_MAXDIM) nw = ITERM_IMG_MAXDIM;
  if (nh > ITERM_IMG_MAXDIM) nh = ITERM_IMG_MAXDIM;
  if ((double)nw * nh * 4 > t->img_quota)
  {
    nw = w > s->alloc_w ? w : s->alloc_w;
    nh = h > s->alloc_h ? h : s->alloc_h;
  }

  px = (unsigned char*)calloc((size_t)nw * nh, 4);
  if (!px)
    return 0;
  for (y = 0; y < s->alloc_h; y++)
    memcpy(px + (size_t)y * nw * 4, s->px + (size_t)y * s->alloc_w * 4, (size_t)s->alloc_w * 4);
  free(s->px);
  s->px = px;
  s->alloc_w = nw;
  s->alloc_h = nh;
  return 1;
}

static void itermSixelCommand(Iterm* t, ItermSixel* s)
{
  int n = s->nparams;
  switch (s->cmd)
  {
  case '!':
    s->repeat = s->params[0] > 0 ? s->params[0] : 1;
    break;
  case '#':
    s->color = s->params[0] & 255;
    if (n >= 5)
    {
      if (s->params[1] == 1)
        s->pal[s->color] = itermSixelHls(s->params[2], s->params[3], s->params[4]);
      else if (s->params[1] == 2)
      {
        int r = s->params[2] > 100 ? 100 : s->params[2];
        int g = s->params[3] > 100 ? 100 : s->params[3];
        int b = s->params[4] > 100 ? 100 : s->params[4];
        s->pal[s->color] = ((unsigned int)((r * 255 + 50) / 100) << 16) |
                           ((unsigned int)((g * 255 + 50) / 100) << 8) | (unsigned int)((b * 255 + 50) / 100);
      }
    }
    break;
  case '"':
    if (n >= 4 && s->params[2] > 0 && s->params[3] > 0)
    {
      s->ra_w = s->params[2] > ITERM_IMG_MAXDIM ? ITERM_IMG_MAXDIM : s->params[2];
      s->ra_h = s->params[3] > ITERM_IMG_MAXDIM ? ITERM_IMG_MAXDIM : s->params[3];
      if (!itermSixelEnsure(t, s, s->ra_w, s->ra_h))
        s->fail = 1;
    }
    break;
  }
  s->cmd = 0;
}

static void itermSixelDraw(Iterm* t, ItermSixel* s, int bits)
{
  int n = s->repeat, i, k;
  unsigned int color = s->pal[s->color];
  unsigned char r = (unsigned char)(color >> 16), g = (unsigned char)(color >> 8), b = (unsigned char)color;

  s->repeat = 1;
  if (s->x + n > ITERM_IMG_MAXDIM)
    n = ITERM_IMG_MAXDIM - s->x;
  if (n <= 0 || s->y + 6 > ITERM_IMG_MAXDIM)
    return;
  if (!itermSixelEnsure(t, s, s->x + n, s->y + 6))
  {
    s->fail = 1;
    return;
  }

  for (i = 0; i < 6; i++)
  {
    unsigned char* row;
    if (!(bits & (1 << i)))
      continue;
    row = s->px + ((size_t)(s->y + i) * s->alloc_w + s->x) * 4;
    for (k = 0; k < n; k++, row += 4)
    {
      row[0] = r;
      row[1] = g;
      row[2] = b;
      row[3] = 255;
    }
    if (s->y + i + 1 > s->max_y)
      s->max_y = s->y + i + 1;
  }
  s->x += n;
  if (s->x > s->max_x)
    s->max_x = s->x;
}

void iupTermSixelStart(Iterm* t, const int* params, int count)
{
  ItermSixel* s = t->sixel;
  if (!s)
  {
    s = (ItermSixel*)calloc(1, sizeof(ItermSixel));
    if (!s)
      return;
    t->sixel = s;
  }
  free(s->px);
  memset(s, 0, sizeof(ItermSixel));
  s->p2 = count > 1 ? params[1] : 0;
  s->repeat = 1;
  if (t->modes & ITERM_MODE_SIXELPRIV)
  {
    itermSixelDefaultPalette(s->priv);
    s->pal = s->priv;
  }
  else
    s->pal = t->sixel_palette;
}

void iupTermSixelByte(Iterm* t, unsigned char c)
{
  ItermSixel* s = t->sixel;
  if (!s || s->fail)
    return;

  if (s->cmd)
  {
    if (c >= '0' && c <= '9')
    {
      if (s->nparams == 0)
        s->nparams = 1;
      if (s->params[s->nparams - 1] < 100000)
        s->params[s->nparams - 1] = s->params[s->nparams - 1] * 10 + (c - '0');
      return;
    }
    if (c == ';')
    {
      if (s->nparams == 0)
        s->nparams = 1;
      if (s->nparams < 5)
        s->nparams++;
      return;
    }
    itermSixelCommand(t, s);
  }

  if (c >= '?' && c <= '~')
    itermSixelDraw(t, s, c - '?');
  else if (c == '#' || c == '!' || c == '"')
  {
    s->cmd = (char)c;
    s->nparams = 0;
    memset(s->params, 0, sizeof(s->params));
  }
  else if (c == '$')
    s->x = 0;
  else if (c == '-')
  {
    s->x = 0;
    if (s->y < ITERM_IMG_MAXDIM)
      s->y += 6;
  }
}

static void itermBilinear(const unsigned char* src, int w, int h, double fx, double fy, unsigned char* out)
{
  int x0 = (int)fx, y0 = (int)fy, x1, y1, c;
  double ax, ay, acc[4] = { 0, 0, 0, 0 };
  const unsigned char* taps[4];
  double weights[4];
  int k;

  if (x0 > w - 1) x0 = w - 1;
  if (y0 > h - 1) y0 = h - 1;
  x1 = x0 + 1 < w ? x0 + 1 : x0;
  y1 = y0 + 1 < h ? y0 + 1 : y0;
  ax = fx - x0;
  ay = fy - y0;
  taps[0] = src + ((size_t)y0 * w + x0) * 4;
  taps[1] = src + ((size_t)y0 * w + x1) * 4;
  taps[2] = src + ((size_t)y1 * w + x0) * 4;
  taps[3] = src + ((size_t)y1 * w + x1) * 4;
  weights[0] = (1 - ax) * (1 - ay);
  weights[1] = ax * (1 - ay);
  weights[2] = (1 - ax) * ay;
  weights[3] = ax * ay;

  for (k = 0; k < 4; k++)
  {
    double a = taps[k][3] * weights[k];
    acc[0] += taps[k][0] * a;
    acc[1] += taps[k][1] * a;
    acc[2] += taps[k][2] * a;
    acc[3] += a;
  }
  for (c = 0; c < 3; c++)
    out[c] = (unsigned char)(acc[3] > 0 ? acc[c] / acc[3] + 0.5 : 0);
  out[3] = (unsigned char)(acc[3] + 0.5);
}

/* cell images are kept at their display size, so text erases exactly the pixels under a cell */
static unsigned char* itermResample(const unsigned char* src, int w, int h, int dw, int dh)
{
  unsigned char* dst = (unsigned char*)malloc((size_t)dw * dh * 4);
  int x, y;

  if (!dst)
    return NULL;

  for (y = 0; y < dh; y++)
  {
    int sy0 = (int)((double)y * h / dh), sy1 = (int)((double)(y + 1) * h / dh);
    if (sy1 <= sy0) sy1 = sy0 + 1;
    for (x = 0; x < dw; x++)
    {
      unsigned char* out = dst + ((size_t)y * dw + x) * 4;
      int sx0 = (int)((double)x * w / dw), sx1 = (int)((double)(x + 1) * w / dw);
      if (sx1 <= sx0) sx1 = sx0 + 1;

      if (dw >= w || dh >= h)
        itermBilinear(src, w, h, ((x + 0.5) * w / dw) - 0.5 < 0 ? 0 : ((x + 0.5) * w / dw) - 0.5,
                      ((y + 0.5) * h / dh) - 0.5 < 0 ? 0 : ((y + 0.5) * h / dh) - 0.5, out);
      else
      {
        double r = 0, g = 0, b = 0, a = 0;
        int sx, sy, n = 0;
        for (sy = sy0; sy < sy1; sy++)
        {
          const unsigned char* px = src + ((size_t)sy * w + sx0) * 4;
          for (sx = sx0; sx < sx1; sx++, px += 4, n++)
          {
            r += px[0] * px[3];
            g += px[1] * px[3];
            b += px[2] * px[3];
            a += px[3];
          }
        }
        out[0] = (unsigned char)(a > 0 ? r / a + 0.5 : 0);
        out[1] = (unsigned char)(a > 0 ? g / a + 0.5 : 0);
        out[2] = (unsigned char)(a > 0 ? b / a + 0.5 : 0);
        out[3] = (unsigned char)(a / n + 0.5);
      }
    }
  }
  return dst;
}

/* sixel and iTerm2 images live in the cells: text erases them and they are freed with their placement */
static void itermCellPlace(Iterm* t, unsigned char* rgba, int w, int h, int pix_w, int pix_h, int row, int col, int move, int right)
{
  int cw = itermImgCellW(t), ch = itermImgCellH(t), rows, cols, i;
  ItermImage* img = NULL;
  ItermPlacement* p;
  size_t k;

  cols = (pix_w + cw - 1) / cw;
  rows = (pix_h + ch - 1) / ch;

  if ((double)pix_w * pix_h * 4 > t->img_quota)
  {
    free(rgba);
    rgba = NULL;
  }
  else if (pix_w != w || pix_h != h)
  {
    unsigned char* scaled = itermResample(rgba, w, h, pix_w, pix_h);
    free(rgba);
    rgba = scaled;
  }

  if (rgba)
    img = itermImageNew(t, pix_w, pix_h, rgba);
  if (rgba && !img)
    free(rgba);
  if (img)
  {
    size_t count = (size_t)pix_w * pix_h;
    img->cells = 1;
    for (k = 0; k < count; k++)
    {
      if (rgba[k * 4 + 3])
        img->opaque++;
    }
    if (!img->opaque)
    {
      itermImageFree(t, img);
      img = NULL;
    }
  }

  if (img)
  {
    itermCellReplace(t, row, col, rows, cols);
    p = itermPlaceAdd(t, img);
    if (!p)
    {
      itermImageFree(t, img);
      img = NULL;
    }
    else
    {
      p->tag = iupTermImageLineTag(t, iupTermScreenLine(t, row));
      p->col = col;
      p->src_w = pix_w;
      p->src_h = pix_h;
      p->pix_w = pix_w;
      p->pix_h = pix_h;
      p->cell_w = cw;
      p->cell_h = ch;
      p->cols = cols;
      p->rows = rows;
      itermImgMaxRows(t, p);
      iupTermScreenDamageAll(t);
    }
  }

  if (move)
  {
    for (i = 0; i < rows - 1; i++)
      iupTermScreenLineFeed(t);
    t->pending_wrap = 0;
    if (!right)
      t->cx = col;
    else if (col + cols < t->cols)
      t->cx = col + cols;
    else
    {
      t->cx = t->cols - 1;
      t->pending_wrap = 1;
    }
  }

  if (img)
    iupTermImageEnforceQuota(t, img);
}

void iupTermSixelEnd(Iterm* t)
{
  ItermSixel* s = t->sixel;
  int w, h, y;
  unsigned char* rgba;

  if (!s)
    return;
  if (s->cmd)
    itermSixelCommand(t, s);

  w = s->ra_w > s->max_x ? s->ra_w : s->max_x;
  h = s->ra_h > s->max_y ? s->ra_h : s->max_y;
  if (s->fail || !t->graphics || w <= 0 || h <= 0 || !itermSixelEnsure(t, s, w, h))
  {
    free(s->px);
    s->px = NULL;
    s->alloc_w = s->alloc_h = 0;
    return;
  }

  rgba = (unsigned char*)malloc((size_t)w * h * 4);
  if (!rgba)
    return;
  for (y = 0; y < h; y++)
    memcpy(rgba + (size_t)y * w * 4, s->px + (size_t)y * s->alloc_w * 4, (size_t)w * 4);
  free(s->px);
  s->px = NULL;
  s->alloc_w = s->alloc_h = 0;

  if (s->p2 != 1)
  {
    unsigned int bg = (t->pen.flags & ITERM_FL_BG_DEFAULT) ? t->def_bg : t->pen.bg;
    size_t count = (size_t)w * h, k;
    for (k = 0; k < count; k++)
    {
      unsigned char* px = rgba + k * 4;
      if (!px[3])
      {
        px[0] = (unsigned char)(bg >> 16);
        px[1] = (unsigned char)(bg >> 8);
        px[2] = (unsigned char)bg;
        px[3] = 255;
      }
    }
  }

  if (t->modes & ITERM_MODE_SIXELDM)
    itermCellPlace(t, rgba, w, h, w, h, 0, 0, 0, 0);
  else
    itermCellPlace(t, rgba, w, h, w, h, t->cy, t->cx, 1, (t->modes & ITERM_MODE_SIXELRIGHT) != 0);
}

void iupTermSixelCancel(Iterm* t)
{
  ItermSixel* s = t->sixel;
  if (!s)
    return;
  free(s->px);
  s->px = NULL;
  s->alloc_w = s->alloc_h = 0;
}

/*****************************************************************************/

static ItermITerm* itermITermGet(Iterm* t)
{
  if (!t->iterm)
    t->iterm = (ItermITerm*)calloc(1, sizeof(ItermITerm));
  return t->iterm;
}

static void itermITermArgs(ItermITerm* it, const char* args, int len)
{
  if (len < 0)
    len = 0;
  if (len > ITERM_OSC_MAX - 1)
    len = ITERM_OSC_MAX - 1;
  memcpy(it->args, args, (size_t)len);
  it->args[len] = 0;
}

static const char* itermITermArg(ItermITerm* it, const char* key, char* value, int max)
{
  size_t klen = strlen(key);
  const char* s = it->args;
  while (*s)
  {
    const char* end = strchr(s, ';');
    size_t len = end ? (size_t)(end - s) : strlen(s);
    if (len > klen && strncmp(s, key, klen) == 0 && s[klen] == '=')
    {
      size_t vlen = len - klen - 1;
      if (vlen > (size_t)max - 1)
        vlen = (size_t)max - 1;
      memcpy(value, s + klen + 1, vlen);
      value[vlen] = 0;
      return value;
    }
    if (!end)
      break;
    s = end + 1;
  }
  return NULL;
}

static int itermITermSize(const char* value, int cell, int screen)
{
  char* end;
  double v;
  if (!value || !value[0] || strcmp(value, "auto") == 0)
    return -1;
  v = strtod(value, &end);
  if (!(v > 0))
    return -1;
  if (strcmp(end, "%") == 0)
    v = v * screen / 100.0;
  else if (strcmp(end, "px") != 0)
    v = v * cell;
  return v > 1000000 ? 1000000 : (int)(v + 0.5);
}

static void itermITermShow(Iterm* t, ItermITerm* it)
{
  char value[64];
  unsigned int sw, sh;
  int w = 0, h = 0, pw, ph, cw = itermImgCellW(t), ch = itermImgCellH(t), preserve = 1;
  unsigned char* rgba;

  if (!t->graphics || it->buf.overflow || !t->cb.decode || it->buf.len > 0x7FFFFFFF)
    return;
  if (!itermITermArg(it, "inline", value, sizeof(value)) || atoi(value) != 1)
    return;
  if (!itermImageSniff(it->buf.data, it->buf.len, &sw, &sh) || sw == 0 || sh == 0 ||
      sw > ITERM_IMG_MAXDIM || sh > ITERM_IMG_MAXDIM || (double)sw * sh * 4 > t->img_quota)
    return;

  rgba = t->cb.decode(t->cb_user, it->buf.data, (int)it->buf.len, &w, &h);
  if (!rgba)
    return;
  if (w <= 0 || h <= 0 || w > ITERM_IMG_MAXDIM || h > ITERM_IMG_MAXDIM)
  {
    free(rgba);
    return;
  }

  if (itermITermArg(it, "preserveAspectRatio", value, sizeof(value)) && atoi(value) == 0)
    preserve = 0;
  pw = itermITermSize(itermITermArg(it, "width", value, sizeof(value)), cw, t->cols * cw);
  ph = itermITermSize(itermITermArg(it, "height", value, sizeof(value)), ch, t->rows * ch);

  if (pw < 0 && ph < 0)
  {
    pw = w;
    ph = h;
  }
  else if (pw < 0)
    pw = preserve ? (int)((double)w * ph / h > 1e6 ? 1e6 : (double)w * ph / h + 0.5) : w;
  else if (ph < 0)
    ph = preserve ? (int)((double)h * pw / w > 1e6 ? 1e6 : (double)h * pw / w + 0.5) : h;
  else if (preserve)
  {
    double scale = (double)pw / w < (double)ph / h ? (double)pw / w : (double)ph / h;
    pw = (int)(w * scale + 0.5);
    ph = (int)(h * scale + 0.5);
  }
  if (pw > ITERM_IMG_MAXDIM || ph > ITERM_IMG_MAXDIM)
  {
    double scale = pw > ph ? (double)ITERM_IMG_MAXDIM / pw : (double)ITERM_IMG_MAXDIM / ph;
    pw = (int)(pw * scale);
    ph = (int)(ph * scale);
  }
  if (pw < 1) pw = 1;
  if (ph < 1) ph = 1;

  itermCellPlace(t, rgba, w, h, pw, ph, t->cy, t->cx, 1, 1);
}

static int itermITermWanted(Iterm* t, ItermITerm* it)
{
  char value[16];
  return t->graphics && t->cb.decode && itermITermArg(it, "inline", value, sizeof(value)) && atoi(value) == 1;
}

void iupTermITermFile(Iterm* t, const char* args, int len)
{
  ItermITerm* it = itermITermGet(t);
  if (!it)
    return;
  itermB64Trim(&it->buf);
  itermITermArgs(it, args, len);
  it->multipart = 0;
  it->active = itermITermWanted(t, it);
}

void iupTermITermMultipart(Iterm* t, const char* args, int len)
{
  ItermITerm* it = itermITermGet(t);
  if (!it)
    return;
  itermB64Trim(&it->buf);
  itermITermArgs(it, args, len);
  it->multipart = itermITermWanted(t, it);
  it->active = 0;
}

void iupTermITermPart(Iterm* t)
{
  ItermITerm* it = t->iterm;
  if (it)
    it->active = it->multipart;
}

void iupTermITermByte(Iterm* t, unsigned char c)
{
  ItermITerm* it = t->iterm;
  if (it && it->active)
    itermB64Byte(t, &it->buf, c);
}

void iupTermITermEnd(Iterm* t, int cancel)
{
  ItermITerm* it = t->iterm;
  if (!it)
    return;
  if (cancel)
  {
    it->multipart = 0;
    it->active = 0;
    itermB64Trim(&it->buf);
    return;
  }
  if (it->active && !it->multipart)
  {
    itermITermShow(t, it);
    itermB64Trim(&it->buf);
  }
  it->active = 0;
}

void iupTermITermFileEnd(Iterm* t)
{
  ItermITerm* it = t->iterm;
  if (!it || !it->multipart)
    return;
  itermITermShow(t, it);
  it->multipart = 0;
  itermB64Trim(&it->buf);
}

/* lines moved down inside a scroll region with margins: image rows pushed past the bottom margin are cut */
void iupTermImageClipBottom(Iterm* t)
{
  int r, i;
  if (t->scroll_top == 0 && t->scroll_bot == t->rows - 1)
    return;
  for (r = t->scroll_top; r <= t->scroll_bot; r++)
  {
    ItermLine* line = iupTermScreenLine(t, r);
    if (!line || !line->image)
      continue;
    for (i = t->places_count - 1; i >= 0; i--)
    {
      ItermPlacement* p = &t->places[i];
      int top = r - p->skip, keep, src_h;
      if (p->tag != line->image || top + p->rows - 1 <= t->scroll_bot)
        continue;
      p->rows = t->scroll_bot - top + 1;
      keep = p->rows * p->cell_h - p->off_y;
      if (keep < p->pix_h)
      {
        src_h = (int)((double)p->src_h * keep / p->pix_h + 0.5);
        if (src_h < 1)
          src_h = 1;
        if (p->image->cells && !itermCellClearRows(t, p->image, p->src_y + src_h, p->src_y + p->src_h))
        {
          itermPlaceRemove(t, i, 0);
          continue;
        }
        p->src_h = src_h;
        p->pix_h = keep;
      }
    }
  }
  iupTermScreenDamageAll(t);
}
