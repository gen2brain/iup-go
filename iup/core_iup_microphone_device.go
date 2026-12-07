//go:build media && !haiku && !js && !nocgo

package iup

/*
#include "external/srcmedia/iup_microphone_device.c"
*/
import "C"
