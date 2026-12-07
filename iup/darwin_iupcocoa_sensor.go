//go:build darwin && !ios && !motif && !nocgo

package iup

/*
#include "external/src/cocoa/iupcocoa_sensor.m"
*/
import "C"
