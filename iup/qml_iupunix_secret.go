//go:build qml && !windows && !darwin && !android && !haiku

package iup

/*
#include "external/src/unix/iupunix_secret.c"
*/
import "C"
