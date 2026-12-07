//go:build motif && !darwin && !nocgo

package iup

/*
#include "external/src/unix/iupunix_portal.c"
*/
import "C"
