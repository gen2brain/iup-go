//go:build media && !ios && !js && !nocgo

package iup

/*
#include "external/srcmedia/iup_miniaudio.c"
*/
import "C"
