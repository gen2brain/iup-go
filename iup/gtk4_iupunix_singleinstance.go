//go:build gtk4 && !windows && !darwin && !android && !nocgo

package iup

/*
#include "external/src/unix/iupunix_singleinstance.c"
*/
import "C"
