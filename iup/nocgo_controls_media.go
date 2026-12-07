//go:build (!cgo || nocgo) && !js && media

package iup

import "github.com/ebitengine/purego"

var (
	iupMediaOpen  func() int32
	iupAudio      func() uintptr
	iupVideo      func() uintptr
	iupGLVideo    func() uintptr
	iupCamera     func() uintptr
	iupMicrophone func() uintptr
)

func init() {
	ensureBase()
	lib := openLib("iupmedia")
	if lib == 0 {
		panic("iup: cannot load libiupmedia")
	}
	purego.RegisterLibFunc(&iupMediaOpen, lib, "IupMediaOpen")
	purego.RegisterLibFunc(&iupAudio, lib, "IupAudio")
	purego.RegisterLibFunc(&iupVideo, lib, "IupVideo")
	purego.RegisterLibFunc(&iupGLVideo, lib, "IupGLVideo")
	purego.RegisterLibFunc(&iupCamera, lib, "IupCamera")
	purego.RegisterLibFunc(&iupMicrophone, lib, "IupMicrophone")
}

// MediaOpen must be called after Open, so that the media elements can be used.
//
// https://gen2brain.github.io/iup-go/ctrl/iup_audio.html
func MediaOpen() int {
	return int(iupMediaOpen())
}

// Audio creates an audio player.
//
// https://gen2brain.github.io/iup-go/ctrl/iup_audio.html
func Audio() Ihandle {
	return mkih(iupAudio())
}

// Video creates a video player.
//
// https://gen2brain.github.io/iup-go/ctrl/iup_video.html
func Video() Ihandle {
	return mkih(iupVideo())
}

// GLVideo creates a video player that presents on the GPU.
// GLCanvasOpen and MediaOpen must be called first.
//
// https://gen2brain.github.io/iup-go/ctrl/iup_glvideo.html
func GLVideo() Ihandle {
	return mkih(iupGLVideo())
}

// Camera creates a canvas that shows the live picture of a camera.
//
// https://gen2brain.github.io/iup-go/ctrl/iup_camera.html
func Camera() Ihandle {
	return mkih(iupCamera())
}

// Microphone creates an audio capture source.
//
// https://gen2brain.github.io/iup-go/ctrl/iup_microphone.html
func Microphone() Ihandle {
	return mkih(iupMicrophone())
}
