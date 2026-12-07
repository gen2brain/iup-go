//go:build windows && !gtk3 && !gtk4 && !qt6 && !qt5 && !qml && !winui && !efl && !fltk && !nocgo

package iup

/*
#include "external/src/win/iupwin_clipboardfiles.c"
*/
import "C"
