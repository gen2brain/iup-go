## IupAudio

Creates an audio player. Plays one sound file, or a stream of samples written by the application, through the default output device or the one selected by AUDIODEVICE; several elements play at the same time and are mixed.
It is not a visual element. Each element should be destroyed using [IupDestroy](../func/iup_destroy.md).

Decodes WAV, FLAC, MP3 and Ogg Vorbis files.

In WebAssembly, the page must be a secure context, and output is silent until the first click or key press when the page was not opened from a user gesture.

### Initialization and Usage

The **IupMediaOpen** function must be called after **IupOpen**.
The "iupmedia.h" file must also be included in the source code.
The program must be linked to the media library (iupmedia).

    int IupMediaOpen(void);

**Returns:** IUP_NOERROR, IUP_OPENED when already open, or IUP_ERROR when IupOpen was not called.

### Creation

    Ihandle* IupAudio(void);

**Returns:** the identifier of the created element, or NULL if an error occurs.

### Attributes

**FILE** (non-inheritable): Path of the file to play. Setting it stops the current playback and loads the new file, rewound to the start.
If the file cannot be loaded, ERROR_CB is called and FILE returns NULL.
NULL unloads the file. Setting it closes an open stream, discarding its queued samples.

**STREAM** (non-inheritable): "YES" opens a stream of samples written with WRITEDATA, in the format given by SAMPLERATE and CHANNELS, replacing the loaded file or the open stream. The stream starts stopped; PLAY starts it.
"NO" closes the stream after the queued samples have played and then calls PLAYEND_CB; when not playing, it closes at once, discarding the queued samples.
Returns "YES" while a stream is open, until its queued samples have played after "NO".

**WRITEDATA** (write-only) (non-inheritable): Queues WRITEDATASIZE bytes of 16-bit signed integer samples in native byte order, interleaved by channel, at the end of the stream. A frame holds one sample per channel. The buffer is not kept.
The queue grows as needed. When it runs out, silence is played until more samples are written.
Ignored when no stream is open and after STREAM="NO".

**WRITEDATASIZE** (non-inheritable): Number of bytes used by WRITEDATA. Must be set before WRITEDATA.

**QUEUED** (read-only): Duration of the samples queued and not played yet, in milliseconds.

**PLAY** (write-only): Starts playback, or resumes it after PAUSE. Ignored when no file is loaded and no stream is open.

**PAUSE** (write-only): Pauses playback keeping the current position.

**STOP** (write-only): Stops playback and rewinds to the start. Closes a stream at once, discarding the queued samples.

**STATE** (read-only): Returns "PLAYING", "PAUSED" or "STOPPED".

**VOLUME** (non-inheritable): Playback volume from 0 (silent) to 100. Default: "100".

**PAN** (non-inheritable): Stereo balance from -100 (left) to 100 (right). Default: "0".

**AUDIODEVICE** (non-inheritable): Index of the audio output device, from 0. Index 0 is the system default output. Default: "0".
Changing it during playback moves the audio to the new device.

**AUDIODEVICECOUNT** (read-only): Number of audio output devices, counting the default at index 0. Each query lists the devices again.

**AUDIODEVICENAMEid** (read-only): Name of the audio output device at index "id", or NULL. AUDIODEVICENAME0 is "Default".
In iOS, the devices are the outputs of the current route, which the system chooses.
In WebAssembly, the devices are listed only after media access has been granted and when the browser can select the output device.

**PITCH** (non-inheritable): Playback speed factor, greater than 0. Changes both speed and pitch. Default: "1.0".

**LOOP** (non-inheritable): Restarts from the beginning of the file when the end is reached. Can be "YES" or "NO". Default: "NO". Ignored for a stream.
While "YES", PLAYEND_CB is not called.

**POSITION** (non-inheritable): Playback position in seconds, as a floating point number. Setting it seeks.
For a stream, the duration of the samples played since it was opened; setting it is ignored.

**DURATION** (read-only): Length of the loaded file in seconds, as a floating point number, or "0" when unknown or for a stream.

**CHANNELS**, **SAMPLERATE** (non-inheritable): Channel count and sample rate in Hz of the next stream, from 1 to 254 channels and from 1 to 384000 Hz. Default: "2" and "44100".
Return the format of the loaded file or of the open stream.

### Callbacks

**PLAYEND_CB**: Called when playback reaches the end of the file, or when a stream closed with STREAM="NO" has played its queued samples. Not called after STOP, nor for a file while LOOP is "YES".

    int function(Ihandle *ih);

**ih**: identifier of the element that activated the event.

**Returns**: IUP_CLOSE will be processed.

**ERROR_CB**: Called when a file cannot be loaded, a stream cannot be opened, WRITEDATA runs out of memory, or the device selected by AUDIODEVICE cannot be used.

    int function(Ihandle *ih, const char *message);

**ih**: identifier of the element that activated the event.\
**message**: description of the failure.

**Returns**: IUP_CLOSE will be processed.

Both callbacks are called from the main loop. Set WRITEDATA in the main loop too; a thread that produces samples hands them over with [IupPostMessage](../func/iup_postmessage.md) to another element, since IupAudio uses its own POSTMESSAGE_CB.

### Examples

[Browse for Example Files](../../examples/)

### See Also

[IupTimer](../elem/iup_timer.md), [IupVideo](iup_video.md), [IupMicrophone](iup_microphone.md)
