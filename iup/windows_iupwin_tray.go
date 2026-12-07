//go:build windows && !gtk3 && !gtk4 && !winui && !nocgo

package iup

/*
#include "external/src/win/iupwin_tray.c"
*/
import "C"
