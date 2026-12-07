//go:build web && !js && !(motif && darwin) && !(efl && (windows || darwin)) && !nocgo

package iup

/*
#include "external/srcweb/iup_webbrowser.c"
*/
import "C"
