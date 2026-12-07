//go:build motif && !xembed && !nocgo

package iup

/*
#include "external/src/unix/iupunix_sni.c"
*/
import "C"
