//go:build media && !js && !nocgo

package iup

/*
#include "iup.h"
#include "iupmedia.h"
*/
import "C"

// MediaOpen must be called after Open, so that the media elements can be used.
//
// https://gen2brain.github.io/iup-go/ctrl/iup_audio.html
func MediaOpen() int {
	return int(C.IupMediaOpen())
}

// Audio creates an audio player.
//
// https://gen2brain.github.io/iup-go/ctrl/iup_audio.html
func Audio() Ihandle {
	return mkih(C.IupAudio())
}

// Video creates a video player.
//
// https://gen2brain.github.io/iup-go/ctrl/iup_video.html
func Video() Ihandle {
	return mkih(C.IupVideo())
}

// GLVideo creates a video player that presents on the GPU.
// GLCanvasOpen and MediaOpen must be called first.
//
// https://gen2brain.github.io/iup-go/ctrl/iup_glvideo.html
func GLVideo() Ihandle {
	return mkih(C.IupGLVideo())
}

// Camera creates a canvas that shows the live picture of a camera.
//
// https://gen2brain.github.io/iup-go/ctrl/iup_camera.html
func Camera() Ihandle {
	return mkih(C.IupCamera())
}

// Microphone creates an audio capture source.
//
// https://gen2brain.github.io/iup-go/ctrl/iup_microphone.html
func Microphone() Ihandle {
	return mkih(C.IupMicrophone())
}
