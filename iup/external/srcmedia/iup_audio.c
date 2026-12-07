/** \file
 * \brief Audio player
 *
 * See Copyright Notice in "iup.h"
 */

#include <stdlib.h>
#include <string.h>
#include <stdint.h>

#include "iup.h"
#include "iupcbs.h"
#include "iupmedia.h"

#include "iup_object.h"
#include "iup_attrib.h"
#include "iup_str.h"
#include "iup_media.h"
#include "iup_miniaudio.h"

enum { IAUDIO_MSG_END, IAUDIO_MSG_ERROR };

typedef struct _IaudioEngine
{
  ma_engine engine;
  ma_device_id id;
  int refs;
  struct _IaudioEngine* next;
} IaudioEngine;

typedef struct _IaudioStream
{
  ma_data_source_base base;
  ma_spinlock lock;
  ma_uint32 channels, rate;
  short* buffer;
  size_t capacity, head, count;
  ma_uint64 played;
  int draining;
  unsigned char partial[2 * MA_MAX_CHANNELS];
  int partial_size;
} IaudioStream;

struct _IcontrolData
{
  IaudioEngine* engine;
  ma_decoder decoder;
  ma_sound sound;
  IaudioStream* stream;
  int generation;
  int loaded;
  int paused;
};

static IaudioEngine iaudio_default_engine;
static int iaudio_default_ready = 0;
static IaudioEngine* iaudio_engines = NULL;
static ma_device_info* iaudio_devices = NULL;
static int iaudio_device_count = 0;

static int iAudioDefaultEngineInit(void)
{
  ma_engine_config config;

  if (iaudio_default_ready)
    return 1;

  config = ma_engine_config_init();
  config.pDevice = iupdrvAudioDeviceInit(&iaudio_default_engine.engine);
  if (ma_engine_init(&config, &iaudio_default_engine.engine) != MA_SUCCESS)
  {
    iupdrvAudioDeviceRelease();
    return 0;
  }

  iaudio_default_ready = 1;
  return 1;
}

static void iAudioEngineRelease(Iclass* ic)
{
  (void)ic;

  while (iaudio_engines)
  {
    IaudioEngine* engine = iaudio_engines;
    iaudio_engines = engine->next;
    ma_engine_uninit(&engine->engine);
    free(engine);
  }

  free(iaudio_devices);
  iaudio_devices = NULL;
  iaudio_device_count = 0;

  if (iaudio_default_ready)
  {
    ma_engine_uninit(&iaudio_default_engine.engine);
    iupdrvAudioDeviceRelease();
    iaudio_default_ready = 0;
  }
}

static void iAudioListDevices(void)
{
  free(iaudio_devices);
  iaudio_device_count = iupdrvAudioDeviceList(&iaudio_devices);
}

static IaudioEngine* iAudioEngineAcquire(int device)
{
  ma_engine_config config;
  ma_device_id* id;
  IaudioEngine* engine;

  if (device > 0 && !iaudio_devices)
    iAudioListDevices();

  if (device <= 0 || device > iaudio_device_count)
  {
    iaudio_default_engine.refs++;
    return &iaudio_default_engine;
  }

  id = &iaudio_devices[device - 1].id;
  for (engine = iaudio_engines; engine; engine = engine->next)
  {
    if (ma_device_id_equal(&engine->id, id))
    {
      engine->refs++;
      return engine;
    }
  }

  engine = (IaudioEngine*)calloc(1, sizeof(IaudioEngine));
  if (!engine)
    return NULL;
  engine->id = *id;

  config = ma_engine_config_init();
  config.pContext = iupdrvAudioContext();
  config.pPlaybackDeviceID = &engine->id;
  if (ma_engine_init(&config, &engine->engine) != MA_SUCCESS)
  {
    free(engine);
    return NULL;
  }

  engine->refs = 1;
  engine->next = iaudio_engines;
  iaudio_engines = engine;
  return engine;
}

static void iAudioEngineUnref(IaudioEngine* engine)
{
  IaudioEngine** link;

  engine->refs--;
  if (engine == &iaudio_default_engine || engine->refs > 0)
    return;

  for (link = &iaudio_engines; *link; link = &(*link)->next)
  {
    if (*link == engine)
    {
      *link = engine->next;
      break;
    }
  }

  ma_engine_uninit(&engine->engine);
  free(engine);
}

static void iAudioEndCallback(void* user_data, ma_sound* sound)
{
  Ihandle* ih = (Ihandle*)user_data;
  (void)sound;
  IupPostMessage(ih, NULL, IAUDIO_MSG_END, (double)ih->data->generation, NULL);
}

static ma_result iAudioStreamRead(ma_data_source* source, void* out, ma_uint64 frame_count, ma_uint64* frames_read)
{
  IaudioStream* stream = (IaudioStream*)source;
  short* dst = (short*)out;
  ma_uint64 n;
  int end;

  ma_spinlock_lock(&stream->lock);
  n = frame_count < stream->count ? frame_count : stream->count;
  if (n > 0)
  {
    size_t first = stream->capacity - stream->head;
    if (first > n)
      first = (size_t)n;
    memcpy(dst, stream->buffer + stream->head * stream->channels, first * stream->channels * sizeof(short));
    if (n > first)
      memcpy(dst + first * stream->channels, stream->buffer, (size_t)(n - first) * stream->channels * sizeof(short));
    stream->head = (stream->head + (size_t)n) % stream->capacity;
    stream->count -= (size_t)n;
    stream->played += n;
  }
  end = stream->draining && stream->count == 0;
  ma_spinlock_unlock(&stream->lock);

  if (end)
  {
    *frames_read = n;
    return n == 0 ? MA_AT_END : MA_SUCCESS;
  }

  if (n < frame_count)
    memset(dst + n * stream->channels, 0, (size_t)(frame_count - n) * stream->channels * sizeof(short));
  *frames_read = frame_count;
  return MA_SUCCESS;
}

static ma_result iAudioStreamSeek(ma_data_source* source, ma_uint64 frame)
{
  (void)source; (void)frame;
  return MA_NOT_IMPLEMENTED;
}

static ma_result iAudioStreamGetDataFormat(ma_data_source* source, ma_format* format, ma_uint32* channels, ma_uint32* rate, ma_channel* map, size_t map_cap)
{
  IaudioStream* stream = (IaudioStream*)source;
  *format = ma_format_s16;
  *channels = stream->channels;
  *rate = stream->rate;
  ma_channel_map_init_standard(ma_standard_channel_map_default, map, map_cap, stream->channels);
  return MA_SUCCESS;
}

static ma_result iAudioStreamGetCursor(ma_data_source* source, ma_uint64* cursor)
{
  IaudioStream* stream = (IaudioStream*)source;
  ma_spinlock_lock(&stream->lock);
  *cursor = stream->played;
  ma_spinlock_unlock(&stream->lock);
  return MA_SUCCESS;
}

static ma_result iAudioStreamGetLength(ma_data_source* source, ma_uint64* length)
{
  (void)source;
  *length = 0;
  return MA_NOT_IMPLEMENTED;
}

static ma_data_source_vtable iaudio_stream_vtable = {
  iAudioStreamRead, iAudioStreamSeek, iAudioStreamGetDataFormat, iAudioStreamGetCursor, iAudioStreamGetLength, NULL, 0
};

static IaudioStream* iAudioStreamCreate(ma_uint32 rate, ma_uint32 channels)
{
  ma_data_source_config config;
  IaudioStream* stream = (IaudioStream*)calloc(1, sizeof(IaudioStream));
  if (!stream)
    return NULL;

  stream->rate = rate;
  stream->channels = channels;

  config = ma_data_source_config_init();
  config.vtable = &iaudio_stream_vtable;
  if (ma_data_source_init(&config, &stream->base) != MA_SUCCESS)
  {
    free(stream);
    return NULL;
  }
  return stream;
}

static void iAudioStreamFree(IaudioStream* stream)
{
  ma_data_source_uninit(&stream->base);
  free(stream->buffer);
  free(stream);
}

static int iAudioStreamWrite(IaudioStream* stream, const unsigned char* data, size_t size)
{
  size_t frame_bytes = stream->channels * sizeof(short);
  size_t frames, total;
  unsigned char* joined = NULL;
  const unsigned char* src = data;

  if (stream->partial_size > 0)
  {
    joined = (unsigned char*)malloc(stream->partial_size + size);
    if (!joined)
      return 0;
    memcpy(joined, stream->partial, stream->partial_size);
    memcpy(joined + stream->partial_size, data, size);
    size += stream->partial_size;
    src = joined;
    stream->partial_size = 0;
  }

  frames = size / frame_bytes;
  stream->partial_size = (int)(size - frames * frame_bytes);
  if (stream->partial_size > 0)
    memcpy(stream->partial, src + frames * frame_bytes, stream->partial_size);

  if (frames == 0)
  {
    free(joined);
    return 1;
  }

  ma_spinlock_lock(&stream->lock);
  total = stream->count;
  ma_spinlock_unlock(&stream->lock);

  if (frames > SIZE_MAX / frame_bytes - total)
  {
    free(joined);
    return 0;
  }
  total += frames;

  if (total > stream->capacity)
  {
    size_t capacity = stream->capacity ? stream->capacity : stream->rate;
    short* buffer;
    short* old;

    while (capacity < total)
    {
      if (capacity > SIZE_MAX / frame_bytes / 2)
      {
        capacity = total;
        break;
      }
      capacity *= 2;
    }

    buffer = (short*)malloc(capacity * frame_bytes);
    if (!buffer)
    {
      free(joined);
      return 0;
    }

    ma_spinlock_lock(&stream->lock);
    if (stream->count > 0)
    {
      size_t first = stream->capacity - stream->head;
      if (first > stream->count)
        first = stream->count;
      memcpy(buffer, stream->buffer + stream->head * stream->channels, first * frame_bytes);
      if (stream->count > first)
        memcpy(buffer + first * stream->channels, stream->buffer, (stream->count - first) * frame_bytes);
    }
    old = stream->buffer;
    stream->buffer = buffer;
    stream->capacity = capacity;
    stream->head = 0;
    ma_spinlock_unlock(&stream->lock);
    free(old);
  }

  ma_spinlock_lock(&stream->lock);
  {
    size_t tail = (stream->head + stream->count) % stream->capacity;
    size_t first = stream->capacity - tail;
    if (first > frames)
      first = frames;
    memcpy(stream->buffer + tail * stream->channels, src, first * frame_bytes);
    if (frames > first)
      memcpy(stream->buffer, src + first * frame_bytes, (frames - first) * frame_bytes);
    stream->count += frames;
  }
  ma_spinlock_unlock(&stream->lock);

  free(joined);
  return 1;
}

static int iAudioHasSound(Ihandle* ih)
{
  return ih->data->loaded || ih->data->stream;
}

static void iAudioUnload(Ihandle* ih)
{
  if (ih->data->stream)
  {
    ma_sound_uninit(&ih->data->sound);
    iAudioStreamFree(ih->data->stream);
    ih->data->stream = NULL;
  }

  if (ih->data->loaded)
  {
    ma_sound_uninit(&ih->data->sound);
    ma_decoder_uninit(&ih->data->decoder);
    ih->data->loaded = 0;
  }

  ih->data->generation++;
  ih->data->paused = 0;
}

static int iAudioPostMessage(Ihandle* ih, const char* s, int i, double d, void* p)
{
  (void)p;

  if (i == IAUDIO_MSG_END)
  {
    Icallback cb;
    if ((int)d != ih->data->generation)
      return IUP_DEFAULT;
    if (ih->data->stream)
      iAudioUnload(ih);
    cb = IupGetCallback(ih, "PLAYEND_CB");
    if (cb && cb(ih) == IUP_CLOSE)
      IupExitLoop();
  }
  else if (i == IAUDIO_MSG_ERROR)
  {
    IFns cb = (IFns)IupGetCallback(ih, "ERROR_CB");
    if (cb && cb(ih, (char*)s) == IUP_CLOSE)
      IupExitLoop();
  }

  return IUP_DEFAULT;
}

static float iAudioPercent(int value)
{
  if (value < -100) value = -100;
  if (value > 100) value = 100;
  return (float)value / 100.0f;
}

static void iAudioApplySettings(Ihandle* ih)
{
  ma_sound* sound = &ih->data->sound;
  ma_sound_set_volume(sound, iAudioPercent(iupAttribGetInt(ih, "VOLUME")));
  ma_sound_set_pan(sound, iAudioPercent(iupAttribGetInt(ih, "PAN")));
  ma_sound_set_pitch(sound, (float)iupAttribGetDouble(ih, "PITCH"));
  ma_sound_set_looping(sound, !ih->data->stream && iupAttribGetBoolean(ih, "LOOP"));
}

static ma_result iAudioSoundInit(Ihandle* ih)
{
  ma_data_source* source = ih->data->stream ? (ma_data_source*)ih->data->stream : (ma_data_source*)&ih->data->decoder;
  ma_result result = ma_sound_init_from_data_source(&ih->data->engine->engine, source, MA_SOUND_FLAG_NO_SPATIALIZATION, NULL, &ih->data->sound);
  if (result != MA_SUCCESS)
    return result;

  ma_sound_set_end_callback(&ih->data->sound, iAudioEndCallback, ih);
  iAudioApplySettings(ih);
  return MA_SUCCESS;
}

static int iAudioSetFileAttrib(Ihandle* ih, const char* value)
{
  ma_result result;

  iAudioUnload(ih);

  if (!value)
    return 1;

  result = ma_decoder_init_file(value, NULL, &ih->data->decoder);
  if (result == MA_SUCCESS)
  {
    result = iAudioSoundInit(ih);
    if (result != MA_SUCCESS)
      ma_decoder_uninit(&ih->data->decoder);
  }

  if (result != MA_SUCCESS)
  {
    IupPostMessage(ih, ma_result_description(result), IAUDIO_MSG_ERROR, 0, NULL);
    return 0;
  }

  ih->data->loaded = 1;

  {
    ma_uint64 length;
    ma_sound_get_length_in_pcm_frames(&ih->data->sound, &length);
  }

  return 1;
}

static int iAudioSetAudioDeviceAttrib(Ihandle* ih, const char* value)
{
  IaudioEngine* engine;
  ma_uint64 cursor = 0;
  int playing = 0;
  int device = 0;

  if (value && (!iupStrToInt(value, &device) || device < 0))
    return 0;

  engine = iAudioEngineAcquire(device);
  if (!engine)
  {
    IupPostMessage(ih, "Audio device not available", IAUDIO_MSG_ERROR, 0, NULL);
    return 0;
  }

  if (engine == ih->data->engine)
  {
    iAudioEngineUnref(engine);
    return 1;
  }

  if (iAudioHasSound(ih))
  {
    if (ih->data->loaded)
      ma_sound_get_cursor_in_pcm_frames(&ih->data->sound, &cursor);
    playing = ma_sound_is_playing(&ih->data->sound);
    ma_sound_uninit(&ih->data->sound);
  }

  iAudioEngineUnref(ih->data->engine);
  ih->data->engine = engine;

  if (iAudioHasSound(ih))
  {
    ma_result result = iAudioSoundInit(ih);
    if (result != MA_SUCCESS)
    {
      if (ih->data->stream)
      {
        iAudioStreamFree(ih->data->stream);
        ih->data->stream = NULL;
      }
      if (ih->data->loaded)
        ma_decoder_uninit(&ih->data->decoder);
      ih->data->loaded = 0;
      ih->data->paused = 0;
      IupPostMessage(ih, ma_result_description(result), IAUDIO_MSG_ERROR, 0, NULL);
      return 1;
    }

    if (ih->data->loaded)
      ma_sound_seek_to_pcm_frame(&ih->data->sound, cursor);
    if (playing)
      ma_sound_start(&ih->data->sound);
  }

  return 1;
}

static char* iAudioGetAudioDeviceCountAttrib(Ihandle* ih)
{
  (void)ih;
  iAudioListDevices();
  return iupStrReturnInt(iaudio_device_count + 1);
}

static char* iAudioGetAudioDeviceNameAttrib(Ihandle* ih, int id)
{
  (void)ih;
  if (id == 0)
    return "Default";
  if (!iaudio_devices)
    iAudioListDevices();
  if (id < 0 || id > iaudio_device_count)
    return NULL;
  return iupStrReturnStr(iaudio_devices[id - 1].name);
}

static int iAudioSetPlayAttrib(Ihandle* ih, const char* value)
{
  (void)value;
  if (iAudioHasSound(ih))
  {
    ma_sound_start(&ih->data->sound);
    ih->data->paused = 0;
  }
  return 0;
}

static int iAudioSetPauseAttrib(Ihandle* ih, const char* value)
{
  (void)value;
  if (iAudioHasSound(ih) && ma_sound_is_playing(&ih->data->sound))
  {
    ma_sound_stop(&ih->data->sound);
    ih->data->paused = 1;
  }
  return 0;
}

static int iAudioSetStopAttrib(Ihandle* ih, const char* value)
{
  (void)value;
  if (ih->data->stream)
    iAudioUnload(ih);
  else if (ih->data->loaded)
  {
    ma_sound_stop(&ih->data->sound);
    ma_sound_seek_to_pcm_frame(&ih->data->sound, 0);
    ih->data->paused = 0;
  }
  return 0;
}

static char* iAudioGetStateAttrib(Ihandle* ih)
{
  if (iAudioHasSound(ih))
  {
    if (ma_sound_is_playing(&ih->data->sound))
      return "PLAYING";
    if (ih->data->paused)
      return "PAUSED";
  }
  return "STOPPED";
}

static int iAudioSetVolumeAttrib(Ihandle* ih, const char* value)
{
  int volume;
  if (!iupStrToInt(value, &volume) || volume < 0)
    return 0;
  if (iAudioHasSound(ih))
    ma_sound_set_volume(&ih->data->sound, iAudioPercent(volume));
  return 1;
}

static int iAudioSetPanAttrib(Ihandle* ih, const char* value)
{
  int pan;
  if (!iupStrToInt(value, &pan))
    return 0;
  if (iAudioHasSound(ih))
    ma_sound_set_pan(&ih->data->sound, iAudioPercent(pan));
  return 1;
}

static int iAudioSetPitchAttrib(Ihandle* ih, const char* value)
{
  double pitch;
  if (!iupStrToDouble(value, &pitch) || pitch <= 0)
    return 0;
  if (iAudioHasSound(ih))
    ma_sound_set_pitch(&ih->data->sound, (float)pitch);
  return 1;
}

static int iAudioSetLoopAttrib(Ihandle* ih, const char* value)
{
  if (ih->data->loaded)
    ma_sound_set_looping(&ih->data->sound, iupStrBoolean(value));
  return 1;
}

static int iAudioSetPositionAttrib(Ihandle* ih, const char* value)
{
  double position;
  if (!iupStrToDouble(value, &position) || position < 0)
    return 0;
  if (ih->data->loaded)
    ma_sound_seek_to_second(&ih->data->sound, (float)position);
  return 0;
}

static char* iAudioGetPositionAttrib(Ihandle* ih)
{
  float position = 0;
  if (ih->data->stream)
  {
    ma_uint64 played;
    iAudioStreamGetCursor((ma_data_source*)ih->data->stream, &played);
    return iupStrReturnDouble((double)played / ih->data->stream->rate);
  }
  if (ih->data->loaded)
    ma_sound_get_cursor_in_seconds(&ih->data->sound, &position);
  return iupStrReturnDouble(position);
}

static char* iAudioGetDurationAttrib(Ihandle* ih)
{
  float length = 0;
  if (ih->data->loaded)
    ma_sound_get_length_in_seconds(&ih->data->sound, &length);
  return iupStrReturnDouble(length);
}

static char* iAudioGetChannelsAttrib(Ihandle* ih)
{
  ma_uint32 channels = 0;
  if (ih->data->stream)
    return iupStrReturnInt((int)ih->data->stream->channels);
  if (ih->data->loaded)
  {
    ma_decoder_get_data_format(&ih->data->decoder, NULL, &channels, NULL, NULL, 0);
    return iupStrReturnInt((int)channels);
  }
  return NULL;
}

static char* iAudioGetSampleRateAttrib(Ihandle* ih)
{
  ma_uint32 rate = 0;
  if (ih->data->stream)
    return iupStrReturnInt((int)ih->data->stream->rate);
  if (ih->data->loaded)
  {
    ma_decoder_get_data_format(&ih->data->decoder, NULL, NULL, &rate, NULL, 0);
    return iupStrReturnInt((int)rate);
  }
  return NULL;
}

static int iAudioSetFormatAttrib(Ihandle* ih, const char* value)
{
  int number;
  (void)ih;
  return iupStrToInt(value, &number) && number > 0;
}

static int iAudioSetStreamAttrib(Ihandle* ih, const char* value)
{
  if (!iupStrBoolean(value))
  {
    if (ih->data->stream)
    {
      if (ma_sound_is_playing(&ih->data->sound))
      {
        ma_spinlock_lock(&ih->data->stream->lock);
        ih->data->stream->draining = 1;
        ma_spinlock_unlock(&ih->data->stream->lock);
      }
      else
        iAudioUnload(ih);
    }
    return 0;
  }

  iAudioUnload(ih);
  iupAttribSet(ih, "FILE", NULL);

  {
    int rate = iupAttribGetInt(ih, "SAMPLERATE");
    int channels = iupAttribGetInt(ih, "CHANNELS");
    ma_result result;

    if (rate < 1 || rate > 384000 || channels < 1 || channels > MA_MAX_CHANNELS)
    {
      IupPostMessage(ih, "Invalid stream format", IAUDIO_MSG_ERROR, 0, NULL);
      return 0;
    }

    ih->data->stream = iAudioStreamCreate((ma_uint32)rate, (ma_uint32)channels);
    if (!ih->data->stream)
    {
      IupPostMessage(ih, ma_result_description(MA_OUT_OF_MEMORY), IAUDIO_MSG_ERROR, 0, NULL);
      return 0;
    }

    result = iAudioSoundInit(ih);
    if (result != MA_SUCCESS)
    {
      iAudioStreamFree(ih->data->stream);
      ih->data->stream = NULL;
      IupPostMessage(ih, ma_result_description(result), IAUDIO_MSG_ERROR, 0, NULL);
    }
  }
  return 0;
}

static char* iAudioGetStreamAttrib(Ihandle* ih)
{
  return iupStrReturnBoolean(ih->data->stream != NULL);
}

static int iAudioSetWriteDataAttrib(Ihandle* ih, const char* value)
{
  int size = iupAttribGetInt(ih, "WRITEDATASIZE");

  if (!ih->data->stream || ih->data->stream->draining || !value || size <= 0)
    return 0;

  if (!iAudioStreamWrite(ih->data->stream, (const unsigned char*)value, (size_t)size))
    IupPostMessage(ih, ma_result_description(MA_OUT_OF_MEMORY), IAUDIO_MSG_ERROR, 0, NULL);
  return 0;
}

static char* iAudioGetQueuedAttrib(Ihandle* ih)
{
  IaudioStream* stream = ih->data->stream;
  size_t count;

  if (!stream)
    return "0";

  ma_spinlock_lock(&stream->lock);
  count = stream->count;
  ma_spinlock_unlock(&stream->lock);
  return iupStrReturnInt((int)((double)count * 1000.0 / stream->rate));
}

static int iAudioCreateMethod(Ihandle* ih, void** params)
{
  (void)params;

  if (!iAudioDefaultEngineInit())
    return IUP_ERROR;

  ih->data = iupALLOCCTRLDATA();
  ih->data->engine = iAudioEngineAcquire(0);
  IupSetCallback(ih, "POSTMESSAGE_CB", (Icallback)iAudioPostMessage);
  return IUP_NOERROR;
}

static void iAudioDestroyMethod(Ihandle* ih)
{
  iAudioUnload(ih);
  iAudioEngineUnref(ih->data->engine);
}

Iclass* iupAudioNewClass(void)
{
  Iclass* ic = iupClassNew(NULL);

  ic->name = "audio";
  ic->cons = "Audio";
  ic->format = NULL;
  ic->nativetype = IUP_TYPEOTHER;
  ic->childtype = IUP_CHILDNONE;
  ic->is_interactive = 0;
  ic->has_attrib_id = 1;

  ic->New = iupAudioNewClass;
  ic->Release = iAudioEngineRelease;
  ic->Create = iAudioCreateMethod;
  ic->Destroy = iAudioDestroyMethod;

  iupClassRegisterCallback(ic, "PLAYEND_CB", "");
  iupClassRegisterCallback(ic, "ERROR_CB", "s");

  iupClassRegisterAttribute(ic, "FILE", NULL, iAudioSetFileAttrib, NULL, NULL, IUPAF_NOT_MAPPED | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "PLAY", NULL, iAudioSetPlayAttrib, NULL, NULL, IUPAF_WRITEONLY | IUPAF_NOT_MAPPED | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "PAUSE", NULL, iAudioSetPauseAttrib, NULL, NULL, IUPAF_WRITEONLY | IUPAF_NOT_MAPPED | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "STOP", NULL, iAudioSetStopAttrib, NULL, NULL, IUPAF_WRITEONLY | IUPAF_NOT_MAPPED | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "STATE", iAudioGetStateAttrib, NULL, NULL, NULL, IUPAF_READONLY | IUPAF_NOT_MAPPED | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "VOLUME", NULL, iAudioSetVolumeAttrib, IUPAF_SAMEASSYSTEM, "100", IUPAF_NOT_MAPPED | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "PAN", NULL, iAudioSetPanAttrib, IUPAF_SAMEASSYSTEM, "0", IUPAF_NOT_MAPPED | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "PITCH", NULL, iAudioSetPitchAttrib, IUPAF_SAMEASSYSTEM, "1.0", IUPAF_NOT_MAPPED | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "LOOP", NULL, iAudioSetLoopAttrib, IUPAF_SAMEASSYSTEM, "NO", IUPAF_NOT_MAPPED | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "POSITION", iAudioGetPositionAttrib, iAudioSetPositionAttrib, NULL, NULL, IUPAF_NOT_MAPPED | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "DURATION", iAudioGetDurationAttrib, NULL, NULL, NULL, IUPAF_READONLY | IUPAF_NOT_MAPPED | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "CHANNELS", iAudioGetChannelsAttrib, iAudioSetFormatAttrib, IUPAF_SAMEASSYSTEM, "2", IUPAF_NOT_MAPPED | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "SAMPLERATE", iAudioGetSampleRateAttrib, iAudioSetFormatAttrib, IUPAF_SAMEASSYSTEM, "44100", IUPAF_NOT_MAPPED | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "STREAM", iAudioGetStreamAttrib, iAudioSetStreamAttrib, NULL, NULL, IUPAF_NOT_MAPPED | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "WRITEDATA", NULL, iAudioSetWriteDataAttrib, NULL, NULL, IUPAF_NO_STRING | IUPAF_WRITEONLY | IUPAF_NOT_MAPPED | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "WRITEDATASIZE", NULL, NULL, NULL, NULL, IUPAF_NOT_MAPPED | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "QUEUED", iAudioGetQueuedAttrib, NULL, NULL, NULL, IUPAF_READONLY | IUPAF_NOT_MAPPED | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "AUDIODEVICE", NULL, iAudioSetAudioDeviceAttrib, IUPAF_SAMEASSYSTEM, "0", IUPAF_NOT_MAPPED | IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "AUDIODEVICECOUNT", iAudioGetAudioDeviceCountAttrib, NULL, NULL, NULL, IUPAF_READONLY | IUPAF_NOT_MAPPED | IUPAF_NO_INHERIT);
  iupClassRegisterAttributeId(ic, "AUDIODEVICENAME", iAudioGetAudioDeviceNameAttrib, NULL, IUPAF_READONLY | IUPAF_NOT_MAPPED | IUPAF_NO_INHERIT);

  return ic;
}
