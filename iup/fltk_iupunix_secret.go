//go:build fltk && !windows && !darwin && !android && !nocgo

package iup

/*
#include "external/src/unix/iupunix_secret.c"
*/
import "C"
