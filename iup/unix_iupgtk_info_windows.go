//go:build windows && gtk3 && !gtk4 && !nocgo

package iup

/*
#include "external/src/gtk/iupgtk_info.c"
*/
import "C"
