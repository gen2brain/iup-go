//go:build darwin && !ios && media && !nocgo

package iup

/*
#include "external/srcmedia/iupapple_camera.m"
#include "external/srcmedia/iupapple_microphone.m"
*/
import "C"
