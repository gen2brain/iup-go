//go:build fltk && (aix || dragonfly || freebsd || linux || netbsd || openbsd || solaris || illumos) && !android && !nocgo

package iup

/*
#include "external/src/unix/iupunix_hotkey.c"
*/
import "C"
