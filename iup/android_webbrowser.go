//go:build android && web && !nocgo

package iup

/*
#include "external/srcweb/iupandroid_webbrowser.c"
#include "external/srcweb/iupandroid_webbrowser_jni.c"
*/
import "C"
