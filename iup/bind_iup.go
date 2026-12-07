//go:build !js && !nocgo

package iup

import (
	"os"
	"runtime"
	"unsafe"
)

/*
#include <stdlib.h>
#include "iup.h"
*/
import "C"

func init() {
	runtime.LockOSThread()
}

// openShared is the platform-independent portion of Open.
// Per-platform wrappers live in bind_iup_default.go, bind_iup_android.go, and bind_iup_ios.go.
func openShared() int {
	ret := int(C.IupOpen(nil, nil))

	SetGlobal("UTF8MODE", "YES")
	SetGlobal("UTF8MODE_FILE", "YES")
	if len(os.Args) > 0 {
		SetGlobal("ARGV0", os.Args[0])
	}
	return ret
}

// Version returns a string with the IUP version number.
//
// https://gen2brain.github.io/iup-go/func/iup_version.html
func Version() string {
	return C.GoString(C.IupVersion())
}

// VersionDate returns a string with the IUP version date.
//
// https://gen2brain.github.io/iup-go/func/iup_version.html
func VersionDate() string {
	return C.GoString(C.IupVersionDate())
}

// VersionNumber returns a string with the IUP version number.
//
// https://gen2brain.github.io/iup-go/func/iup_version.html
func VersionNumber() int {
	return int(C.IupVersionNumber())
}

func bool2int(v bool) int {
	if v {
		return 1
	}
	return 0
}

// IsOpened returns true when Open was already called.
//
// https://gen2brain.github.io/iup-go/func/iup_isopened.html
func IsOpened() bool {
	return C.IupIsOpened() != 0
}

func cStrOrNull(s string) *C.char {
	if len(s) == 0 {
		return nil
	}
	return C.CString(s)
}

func cStrFree(p *C.char) {
	if p != nil {
		C.free(unsafe.Pointer(p))
	}
}

const cReturnPoolSize = 16

var (
	cReturnPool [cReturnPoolSize]*C.char
	cReturnIdx  int
)

func cReturnStr(s string) *C.char {
	if s == "" {
		return nil
	}
	cStrFree(cReturnPool[cReturnIdx])
	p := C.CString(s)
	cReturnPool[cReturnIdx] = p
	cReturnIdx = (cReturnIdx + 1) % cReturnPoolSize
	return p
}
