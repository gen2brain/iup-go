//go:build ios && !gtk3 && !gtk4 && !qt6 && !qt5 && !qml && !motif && !efl && !fltk && !nocgo

package iup

/*
#include "external/src/cocoatouch/iupcocoatouch_singleinstance.m"
*/
import "C"
