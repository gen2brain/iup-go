//go:build fltk && !windows && !nocgo

package iup

/*
#include "external/src/unix/iupunix_info.c"
*/
import "C"
