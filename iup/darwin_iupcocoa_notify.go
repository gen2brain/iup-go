//go:build darwin && !ios && !motif && !nocgo

package iup

/*
#include "external/src/cocoa/iupcocoa_notify.m"
*/
import "C"
