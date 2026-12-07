//go:build android && media && !nocgo

package iup

/*
#include "external/srcmedia/iupandroid_media.c"
#include "external/srcmedia/iupandroid_audio.c"
#include "external/srcmedia/iupandroid_camera.c"
#include "external/srcmedia/iupandroid_microphone.c"
*/
import "C"
