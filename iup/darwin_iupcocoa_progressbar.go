//go:build ((darwin && !ios && !gtk3 && !gtk4 && !qt6 && !qt5 && !qml && !motif && !efl && !fltk) || gnustep) && !nocgo

package iup

/*
#include "external/src/cocoa/iupcocoa_progressbar.m"
*/
import "C"
