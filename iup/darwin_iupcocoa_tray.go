//go:build darwin && !ios && !gtk3 && !gtk4 && !efl && !nocgo

package iup

/*
#include "external/src/cocoa/iupcocoa_tray.m"
*/
import "C"
