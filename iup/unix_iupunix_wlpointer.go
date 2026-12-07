//go:build (aix || dragonfly || freebsd || linux || netbsd || openbsd || solaris || illumos) && !motif && !qt6 && !qt5 && !qml && !gtk4 && !efl && !fltk && !gnustep && !android && !gtk2 && !nocgo

package iup

/*
#include "external/src/unix/iupunix_wlpointer.c"
*/
import "C"
