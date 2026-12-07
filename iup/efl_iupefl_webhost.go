//go:build efl && web && !windows && !darwin && !android && !nocgo

package iup

/*
#include "external/srcweb/iupefl_webhost.c"
*/
import "C"
