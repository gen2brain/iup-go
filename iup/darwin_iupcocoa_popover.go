//go:build ((darwin && !ios && !gtk3 && !gtk4 && !qt6 && !qt5 && !qml && !efl && !fltk) || gnustep) && !nocgo

package iup

/*
#include "external/src/cocoa/iupcocoa_popover.m"
*/
import "C"
