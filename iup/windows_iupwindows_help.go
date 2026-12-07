//go:build windows && !qt6 && !qt5 && !qml && !winui && !nocgo

package iup

/*
#include "external/src/win/iupwindows_help.c"
*/
import "C"
