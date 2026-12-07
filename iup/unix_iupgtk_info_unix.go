//go:build (aix || dragonfly || freebsd || linux || netbsd || openbsd || solaris || illumos) && !motif && !qt6 && !qt5 && !qml && !gtk4 && !efl && !fltk && !gnustep && !android && !nocgo

package iup

/*
#include "external/src/gtk/iupgtk_info.c"
#include "external/src/unix/iupunix_info.c"
*/
import "C"
