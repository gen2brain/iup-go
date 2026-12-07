//go:build media && !js && !nocgo

package iup

/*
#include "external/srcmedia/iup_media.c"
#include "external/srcmedia/iup_audio.c"
*/
import "C"
