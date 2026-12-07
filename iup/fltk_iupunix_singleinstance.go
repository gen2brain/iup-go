//go:build fltk && !windows && !darwin && !android && !nocgo

package iup

/*
#include "external/src/unix/iupunix_singleinstance.c"
*/
import "C"
