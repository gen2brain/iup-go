//go:build android && gl && !nocgo

package iup

/*
#include "external/srcgl/iup_glcanvas_android.c"
#include "external/srcgl/iup_glcanvas_android_jni.c"
*/
import "C"
