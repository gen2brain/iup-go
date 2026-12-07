//go:build (qt6 || qt5) && (aix || dragonfly || freebsd || linux || netbsd || openbsd || solaris || illumos) && !android && !nocgo

package iup

/*
#include "external/src/unix/iupunix_wlpointer.c"
*/
import "C"
