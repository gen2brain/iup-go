//go:build (windows || (darwin && !ios)) && gtk3 && web && !nocgo

package iup

/*
#include "external/srcweb/iupgtk_webhost.c"
*/
import "C"
