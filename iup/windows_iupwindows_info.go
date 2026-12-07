//go:build windows && !qt6 && !qt5 && !qml && !winui && !efl && !nocgo

package iup

/*
#include "external/src/win/iupwindows_info.c"
*/
import "C"
