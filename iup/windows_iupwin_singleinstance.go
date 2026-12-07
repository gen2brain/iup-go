//go:build windows && !winui && !nocgo

package iup

/*
#include "external/src/win/iupwin_singleinstance.c"
*/
import "C"
