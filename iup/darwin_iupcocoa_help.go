//go:build darwin && !ios && !qt6 && !qt5 && !qml && !nocgo

package iup

/*
#include "external/src/cocoa/iupcocoa_help.m"
*/
import "C"
