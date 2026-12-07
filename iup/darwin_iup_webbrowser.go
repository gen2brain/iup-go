//go:build darwin && !ios && web && !gtk3 && !gtk4 && !qt6 && !qt5 && !qml && !motif && !efl && !fltk && !nocgo

package iup

/*
#include "external/srcweb/iupcocoa_webbrowser.m"
*/
import "C"
