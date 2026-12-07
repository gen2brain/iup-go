//go:build motif && web && !darwin && !nocgo

package iup

/*
#include "external/srcweb/iupmot_webhost.c"
*/
import "C"
