//go:build darwin && !ios && !motif && !nocgo

package iup

/*
#include "external/src/cocoa/iupcocoa_location.m"
*/
import "C"
