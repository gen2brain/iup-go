//go:build darwin && gtk3 && !gtk4 && !nocgo

package iup

/*
#include "external/src/cocoa/iupcocoa_info.m"
*/
import "C"
