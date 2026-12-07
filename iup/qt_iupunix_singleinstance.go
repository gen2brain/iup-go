//go:build (qt6 || qt5) && !windows && !darwin && !android && !haiku && !nocgo

package iup

/*
#include "external/src/unix/iupunix_singleinstance.c"
*/
import "C"
