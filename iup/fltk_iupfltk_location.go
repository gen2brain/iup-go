//go:build fltk && !windows && !darwin && !android && !nocgo

package iup

/*
#include "external/src/unix/iupunix_location.c"
*/
import "C"
