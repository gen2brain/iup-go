//go:build (aix || dragonfly || freebsd || linux || netbsd || openbsd || solaris || illumos) && !motif && !qt6 && !qt5 && !qml && !gtk4 && !efl && !fltk && !gnustep && xembed && !android && !nocgo

package iup

/*
#include "external/src/gtk/iupgtk_tray_xembed.c"
*/
import "C"
