//go:build efl && windows && !nocgo

package iup

/*
#include "external/src/efl/iupefl_info.c"
#include "external/src/win/iupwindows_info.c"
*/
import "C"
