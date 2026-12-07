//go:build qml && !windows && !darwin && !android && !haiku && !nocgo

package iup

/*
#include "external/src/unix/iupunix_location.c"
*/
import "C"
