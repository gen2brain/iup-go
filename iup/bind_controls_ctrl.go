//go:build ctrl && !js && !nocgo

package iup

import (
	"unsafe"
)

/*
#include <stdlib.h>
#include "iup.h"
#include "iupctrl.h"
*/
import "C"

// ControlsOpen initializes the additional controls library: Cells, Matrix, MatrixList, MatrixEx, DropButton, Gauge and the Flat controls.
// Must be called after IupOpen.
//
// Returns NOERROR on success, OPENED if already opened, ERROR on failure.
func ControlsOpen() int {
	return int(C.IupControlsOpen())
}

// Cells create a grid widget with custom drawing callbacks.
// It is a canvas-based control that displays a scrollable grid of cells.
// Each cell can be individually drawn via the DRAW_CB callback.
//
// https://gen2brain.github.io/iup-go/ctrl/iup_cells.html
func Cells() Ihandle {
	h := mkih(C.IupCells())
	return h
}

// Matrix creates a matrix control for displaying and editing tabular data.
// The matrix is a grid of cells that can contain text, dropdowns, toggles, colors, images, and fill indicators.
//
// https://gen2brain.github.io/iup-go/ctrl/iup_matrix.html
func Matrix() Ihandle {
	h := mkih(C.IupMatrix())
	return h
}

// MatrixList creates a matrix-based list control.
// It is a specialized version of the matrix control designed for displaying lists with columns.
// Supports label, color, and image columns.
//
// https://gen2brain.github.io/iup-go/ctrl/iup_matrixlist.html
func MatrixList() Ihandle {
	h := mkih(C.IupMatrixList())
	return h
}

// MatrixEx creates an extended matrix control with additional features.
// It provides extra functionality on top of the standard Matrix control,
// including undo/redo, copy/paste, sorting, searching, units conversion, etc.
//
// https://gen2brain.github.io/iup-go/ctrl/iup_matrixex.html
func MatrixEx() Ihandle {
	h := mkih(C.IupMatrixEx())
	return h
}

// FlatButton creates an interface element that is a button, but it does not have native decorations.
// When selected, this element activates a function in the application.
// Its visual presentation can contain a text and/or an image.
//
// It behaves just like a Button, but since it is not a native control, it has more flexibility for additional options.
// It can also behave like a Toggle (without the checkmark).
//
// https://gen2brain.github.io/iup-go/ctrl/iup_flatbutton.html
func FlatButton(title string) Ihandle {
	cTitle := cStrOrNull(title)
	defer cStrFree(cTitle)

	h := mkih(C.IupFlatButton(cTitle))
	return h
}

// FlatLabel creates an interface element that is a label, but it does not have native decorations.
// Its visual presentation can contain a text and/or an image.
//
// https://gen2brain.github.io/iup-go/ctrl/iup_flatlabel.html
func FlatLabel(title string) Ihandle {
	cTitle := cStrOrNull(title)
	defer cStrFree(cTitle)

	h := mkih(C.IupFlatLabel(cTitle))
	return h
}

// FlatToggle creates an interface element that is a toggle, but it does not have native decorations.
// When selected, this element activates a function in the application. Its visual presentation can contain a text and/or an image.
//
// https://gen2brain.github.io/iup-go/ctrl/iup_flattoggle.html
func FlatToggle(title string) Ihandle {
	cTitle := cStrOrNull(title)
	defer cStrFree(cTitle)

	h := mkih(C.IupFlatToggle(cTitle))
	return h
}

// FlatList creates an interface element that displays a list of items, but it does not have native decorations.
//
// https://gen2brain.github.io/iup-go/ctrl/iup_flatlist.html
func FlatList() Ihandle {
	h := mkih(C.IupFlatList())
	return h
}

// FlatTree creates a tree containing nodes of branches or leaves. Both branches and leaves can have an associated text and image.
//
// https://gen2brain.github.io/iup-go/ctrl/iup_flattree.html
func FlatTree() Ihandle {
	h := mkih(C.IupFlatTree())
	return h
}

// FlatVal creates a Valuator control, but it does not have native decorations.
// Selects a value in a limited interval. Also known as Scale or Trackbar in native systems.
//
// https://gen2brain.github.io/iup-go/ctrl/iup_flatval.html
func FlatVal(orientation string) Ihandle {
	cOrientation := cStrOrNull(orientation)
	defer cStrFree(cOrientation)

	h := mkih(C.IupFlatVal(cOrientation))
	return h
}

// FlatFrame creates a native container, which draws a frame with a title around its child.
// The decorations are manually drawn. The control inherits from BackgroundBox.
//
// https://gen2brain.github.io/iup-go/ctrl/iup_flatframe.html
func FlatFrame(child Ihandle) Ihandle {
	h := mkih(C.IupFlatFrame(child.ptr()))
	return h
}

// FlatTabs creates a native container for composing elements in hidden layers with only one layer visible (just like Zbox),
// but its visibility can be interactively controlled.
// The interaction is done in a line of tabs with titles and arranged according to the tab type.
// Also known as Notebook in native systems.
// Identical to the Tabs control but the decorations and buttons are manually drawn.
//
// https://gen2brain.github.io/iup-go/ctrl/iup_flattabs.html
func FlatTabs(children ...Ihandle) Ihandle {
	children = append(children, Ihandle(0))

	h := mkih(C.IupFlatTabsv((**C.Ihandle)(unsafe.Pointer(&(children[0])))))
	return h
}

// FlatScrollBox creates a native container that allows its child to be scrolled. It inherits from IupCanvas.
// The difference from ScrollBox is that its scrollbars are drawn.
//
// https://gen2brain.github.io/iup-go/ctrl/iup_flatscrollbox.html
func FlatScrollBox(child Ihandle) Ihandle {
	h := mkih(C.IupFlatScrollBox(child.ptr()))
	return h
}

// DropButton creates an interface element that is a button with a drop-down arrow.
// It can function as a button and as a dropdown. Its visual presentation can contain a text and/or an image.
//
// https://gen2brain.github.io/iup-go/ctrl/iup_dropbutton.html
func DropButton(dropChild Ihandle) Ihandle {
	h := mkih(C.IupDropButton(dropChild.ptr()))
	return h
}

// Gauge creates a Gauge control. Shows a percent value that can be updated to simulate a progression.
//
// https://gen2brain.github.io/iup-go/ctrl/iup_gauge.html
func Gauge() Ihandle {
	h := mkih(C.IupGauge())
	return h
}
