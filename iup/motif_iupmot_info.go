//go:build motif && !nocgo

package iup

/*
#include "external/src/mot/iupmot_info.c"
#include "external/src/unix/iupunix_info.c"
*/
import "C"
