//go:build ctrl && !js && !nocgo

package iup

/*
// Matrix control files
#include "external/srcctrl/matrix/iupmat_aux.c"
#include "external/srcctrl/matrix/iupmat_mem.c"
#include "external/srcctrl/matrix/iupmat_getset.c"
#include "external/srcctrl/matrix/iupmat_draw.c"
#include "external/srcctrl/matrix/iupmat_colres.c"
#include "external/srcctrl/matrix/iupmat_edit.c"
#include "external/srcctrl/matrix/iupmat_key.c"
#include "external/srcctrl/matrix/iupmat_mark.c"
#include "external/srcctrl/matrix/iupmat_mouse.c"
#include "external/srcctrl/matrix/iupmat_numlc.c"
#include "external/srcctrl/matrix/iupmat_scroll.c"
#include "external/srcctrl/matrix/iupmat_ex.c"
#include "external/srcctrl/matrix/iupmatrix.c"

// MatrixList control (depends on matrix structures)
#include "external/srcctrl/iup_matrixlist.c"
*/
import "C"
