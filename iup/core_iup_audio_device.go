//go:build media && !haiku && !android && !js && !nocgo

package iup

/*
#include "external/srcmedia/iup_audio_device.c"
*/
import "C"
