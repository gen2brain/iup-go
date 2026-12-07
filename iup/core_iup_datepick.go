//go:build ((!windows && !qt6 && !qt5 && !android && !ios) || ((windows || darwin) && (gtk3 || gtk4)) || motif || winui || efl || fltk || qml) && !js && !nocgo

package iup

/*
#include "external/src/iup_datepick.c"
*/
import "C"
