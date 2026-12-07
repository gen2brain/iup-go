//go:build !js && !nocgo

package iup

import (
	"unsafe"
)

/*
#include <stdlib.h>
#include "iup.h"
#include "bind_callbacks.h"
*/
import "C"

// MainLoop executes the user interaction until a callback returns CLOSE, ExitLoop is called, or hiding the last visible dialog.
//
// If MainLoop is called without any visible dialogs and no active timers, the application will hang and will not be possible to close the main loop.
// The process will have to be interrupted by the system.
//
// https://gen2brain.github.io/iup-go/func/iup_mainloop.html
func MainLoop() (ret int) {
	markUIThread()

	return int(C.IupMainLoop())
}

// MainLoopLevel returns the current cascade level of MainLoop. When no calls were done, return value is 0.
//
// You can use this function to check if MainLoop was already called and avoid calling it again.
//
// https://gen2brain.github.io/iup-go/func/iup_mainlooplevel.html
func MainLoopLevel() (ret int) {
	return int(C.IupMainLoopLevel())
}

// LoopStep runs one iteration of the message loop.
// It returns immediately after processing any messages or if there are no messages to process.
//
// This function is useful for allowing a second message loop to be managed by the application itself.
// This means that messages can be intercepted and callbacks can be processed inside an application loop.
//
// https://gen2brain.github.io/iup-go/func/iup_loopstep.html
func LoopStep() (ret int) {
	return int(C.IupLoopStep())
}

// LoopStepWait runs one iteration of the message loop.
//
// It puts the system in idle until a message is processed.
//
// https://gen2brain.github.io/iup-go/func/iup_loopstep.html
func LoopStepWait() (ret int) {
	return int(C.IupLoopStepWait())
}

// ExitLoop terminates the current message loop. It has the same effect of a callback returning CLOSE.
//
// https://gen2brain.github.io/iup-go/func/iup_exitloop.html
func ExitLoop() {
	C.IupExitLoop()
}

// PostMessage sends data to an element, that will be received by a callback when the main loop regains control.
// It is expected to be thread safe. The payload p is delivered only when ih has a POSTMESSAGE_CB at the time of the call.
//
// https://gen2brain.github.io/iup-go/func/iup_postmessage.html
func PostMessage(ih Ihandle, s string, i int, p any) {
	cS := C.CString(s)
	defer C.free(unsafe.Pointer(cS))

	var h C.uintptr_t
	if p != nil {
		h = C.uintptr_t(newPostPayload(ih, p))
	}

	C.goIupPostMessageHandle(ih.ptr(), cS, C.int(i), h)
}

// Flush processes all pending messages in the message queue.
//
// When you change an attribute of a certain element, the change may not take place immediately.
// For this update to occur faster than usual, call Flush after the attribute is changed.
//
// https://gen2brain.github.io/iup-go/func/iup_flush.html
func Flush() {
	C.IupFlush()
}

// GetCallback returns the callback associated to an event.
//
// https://gen2brain.github.io/iup-go/func/iup_getcallback.html
func GetCallback(ih Ihandle, name string) uintptr {
	cName := C.CString(name)
	defer C.free(unsafe.Pointer(cName))

	return uintptr(unsafe.Pointer(C.IupGetCallback(ih.ptr(), cName)))
}

// SetCallback associates a callback to an event.
//
// https://gen2brain.github.io/iup-go/func/iup_setcallback.html
func SetCallback(ih Ihandle, name string, fn interface{}) {
	if fn != nil {
		fn = checkCallback(name, fn)
	}
	if fn == nil {
		cName := C.CString(name)
		defer C.free(unsafe.Pointer(cName))

		clearCallback(ih, "_IUPGO_"+name)
		if name == "POSTMESSAGE_CB" {
			releasePostPayloads(ih)
		}

		C.IupSetCallback(ih.ptr(), cName, nil)
		return
	}

	switch name {
	case "MAP_CB":
		setMapFunc(ih, fn.(MapFunc))
	case "UNMAP_CB":
		setUnmapFunc(ih, fn.(UnmapFunc))
	case "DESTROY_CB":
		setDestroyFunc(ih, fn.(DestroyFunc))
	case "GETFOCUS_CB":
		setGetFocusFunc(ih, fn.(GetFocusFunc))
	case "KILLFOCUS_CB":
		setKillFocusFunc(ih, fn.(KillFocusFunc))
	case "ENTERWINDOW_CB":
		setEnterWindowFunc(ih, fn.(EnterWindowFunc))
	case "LEAVEWINDOW_CB":
		setLeaveWindowFunc(ih, fn.(LeaveWindowFunc))
	case "TIPS_CB":
		setTipsFunc(ih, fn.(TipsFunc))
	case "K_ANY":
		setKAnyFunc(ih, fn.(KAnyFunc))
	case "HELP_CB":
		setHelpFunc(ih, fn.(HelpFunc))
	case "ACTION":
		switch v := fn.(type) {
		case ActionFunc:
			setActionFunc(ih, v)
		case ListActionFunc:
			setListActionFunc(ih, v)
		case TextActionFunc:
			setTextActionFunc(ih, v)
		case ToggleActionFunc:
			setToggleActionFunc(ih, v)
		case LinkActionFunc:
			setLinkActionFunc(ih, v)
		}
	case "FLAT_ACTION":
		switch v := fn.(type) {
		case FlatActionFunc:
			setFlatActionFunc(ih, v)
		case FlatListActionFunc:
			setFlatListActionFunc(ih, v)
		case FlatToggleActionFunc:
			setFlatToggleActionFunc(ih, v)
		}
	case "BUTTON_CB":
		setButtonFunc(ih, fn.(ButtonFunc))
	case "TOUCH_CB":
		setTouchFunc(ih, fn.(TouchFunc))
	case "MULTITOUCH_CB":
		setMultiTouchFunc(ih, fn.(MultiTouchFunc))
	case "GESTURE_CB":
		setGestureFunc(ih, fn.(GestureFunc))
	case "DROPFILES_CB":
		setDropFilesFunc(ih, fn.(DropFilesFunc))
	case "COPYDATA_CB":
		setCopyDataFunc(ih, fn.(CopyDataFunc))
	case "CUSTOMFRAMEDRAW_CB":
		setCustomFrameDrawFunc(ih, fn.(CustomFrameDrawFunc))
	case "CUSTOMFRAMEACTIVATE_CB":
		setCustomFrameActivateFunc(ih, fn.(CustomFrameActivateFunc))
	case "WOM_CB":
		setWomFunc(ih, fn.(WomFunc))
	case "PAGINATE_CB":
		setPaginateFunc(ih, fn.(PaginateFunc))
	case "PRINTPAGE_CB":
		setPrintPageFunc(ih, fn.(PrintPageFunc))
	case "INPUT_CB":
		setTerminalInputFunc(ih, fn.(TerminalInputFunc))
	case "OUTPUT_CB":
		setTerminalOutputFunc(ih, fn.(TerminalOutputFunc))
	case "TITLECHANGED_CB":
		setTerminalTitleChangedFunc(ih, fn.(TerminalTitleChangedFunc))
	case "BELL_CB":
		setTerminalBellFunc(ih, fn.(TerminalBellFunc))
	case "TERMSIZE_CB":
		setTerminalSizeFunc(ih, fn.(TerminalSizeFunc))
	case "EXECEXIT_CB":
		setTerminalExecExitFunc(ih, fn.(TerminalExecExitFunc))
	case "COMMANDEXIT_CB":
		setTerminalCommandExitFunc(ih, fn.(TerminalCommandExitFunc))
	case "DIRCHANGED_CB":
		setTerminalDirChangedFunc(ih, fn.(TerminalDirChangedFunc))
	case "TEXTINPUT_CB":
		setTextInputFunc(ih, fn.(TextInputFunc))
	case "CARET_CB":
		setCaretFunc(ih, fn.(CaretFunc))
	case "DBLCLICK_CB":
		setDblclickFunc(ih, fn.(DblclickFunc))
	case "EDIT_CB":
		setEditFunc(ih, fn.(EditFunc))
	case "MOTION_CB":
		setMotionFunc(ih, fn.(MotionFunc))
	case "MULTISELECT_CB":
		setMultiselectFunc(ih, fn.(MultiselectFunc))
	case "VALUECHANGED_CB":
		switch v := fn.(type) {
		case ValueChangedFunc:
			setValueChangedFunc(ih, v)
		case TableValueChangedFunc:
			setTableValueChangedFunc(ih, v)
		}
	case "TABCHANGE_CB":
		setTabChangeFunc(ih, fn.(TabChangeFunc))
	case "TABCHANGEPOS_CB":
		setTabChangePosFunc(ih, fn.(TabChangePosFunc))
	case "REORDER_CB":
		setReorderFunc(ih, fn.(ReorderFunc))
	case "LINK_CB":
		setTextLinkFunc(ih, fn.(TextLinkFunc))
	case "MASKFAIL_CB":
		setMaskFailFunc(ih, fn.(MaskFailFunc))
	case "SPIN_CB":
		setSpinFunc(ih, fn.(SpinFunc))
	case "POSTMESSAGE_CB":
		setPostMessageFunc(ih, fn.(PostMessageFunc))
	case "CLOSE_CB":
		setCloseFunc(ih, fn.(CloseFunc))
	case "FOCUS_CB":
		setFocusFunc(ih, fn.(FocusFunc))
	case "KEYBOARDGRAB_CB":
		setKeyboardGrabFunc(ih, fn.(KeyboardGrabFunc))
	case "POINTERGRAB_CB":
		setPointerGrabFunc(ih, fn.(PointerGrabFunc))
	case "RELMOTION_CB":
		setRelMotionFunc(ih, fn.(RelMotionFunc))
	case "MOVE_CB":
		setMoveFunc(ih, fn.(MoveFunc))
	case "RESIZE_CB":
		setResizeFunc(ih, fn.(ResizeFunc))
	case "SHOW_CB":
		setShowFunc(ih, fn.(ShowFunc))
	case "CHANGE_CB":
		setChangeFunc(ih, fn.(ChangeFunc))
	case "DRAG_CB":
		setDragFunc(ih, fn.(DragFunc))
	case "DETACHED_CB":
		setDetachedFunc(ih, fn.(DetachedFunc))
	case "RESTORED_CB":
		setRestoredFunc(ih, fn.(RestoredFunc))
	case "SWAPBUFFERS_CB":
		setSwapBuffersFunc(ih, fn.(SwapBuffersFunc))
	case "CANCEL_CB":
		setCancelFunc(ih, fn.(CancelFunc))
	case "ACTION_CB":
		switch v := fn.(type) {
		case TimerActionFunc:
			setTimerActionFunc(ih, v)
		case MatrixActionFunc:
			setMatrixActionFunc(ih, v)
		case MatrixListActionFunc:
			setMatrixListActionFunc(ih, "ACTION_CB", v)
		}
	case "THREAD_CB":
		setThreadFunc(ih, fn.(ThreadFunc))
	case "SCROLL_CB":
		setScrollFunc(ih, fn.(ScrollFunc))
	case "TRAYCLICK_CB":
		setTrayClickFunc(ih, fn.(TrayClickFunc))
	case "NOTIFY_CB":
		setNotifyFunc(ih, fn.(NotifyFunc))
	case "DISMISS_CB":
		setNotifyDismissFunc(ih, fn.(NotifyDismissFunc))
	case "LOCATION_CB":
		setLocationFunc(ih, fn.(LocationFunc))
	case "SENSOR_CB":
		setSensorFunc(ih, fn.(SensorFunc))
	case "SECRET_CB":
		setSecretFunc(ih, fn.(SecretFunc))
	case "PERMISSION_CB":
		setPermissionFunc(ih, fn.(PermissionFunc))
	case "TABCLOSE_CB":
		setTabCloseFunc(ih, fn.(TabCloseFunc))
	case "RIGHTCLICK_CB":
		switch v := fn.(type) {
		case RightClickFunc:
			setRightClickFunc(ih, v)
		case TableRightClickFunc:
			setTableRightClickFunc(ih, v)
		case TerminalRightClickFunc:
			setTerminalRightClickFunc(ih, v)
		}
	case "FLAT_BUTTON_CB":
		setFlatButtonFunc(ih, fn.(ButtonFunc))
	case "FLAT_MOTION_CB":
		setFlatMotionFunc(ih, fn.(MotionFunc))
	case "FLAT_WHEEL_CB":
		setFlatWheelFunc(ih, fn.(WheelFunc))
	case "FLAT_FOCUS_CB":
		setFlatFocusFunc(ih, fn.(FocusFunc))
	case "FLAT_GETFOCUS_CB":
		setFlatGetFocusFunc(ih, fn.(GetFocusFunc))
	case "FLAT_KILLFOCUS_CB":
		setFlatKillFocusFunc(ih, fn.(KillFocusFunc))
	case "FLAT_ENTERWINDOW_CB":
		setFlatEnterWindowFunc(ih, fn.(EnterWindowFunc))
	case "FLAT_LEAVEWINDOW_CB":
		setFlatLeaveWindowFunc(ih, fn.(LeaveWindowFunc))
	case "EXTRABUTTON_CB":
		setExtraButtonFunc(ih, fn.(ExtraButtonFunc))
	case "OPENCLOSE_CB":
		setOpenCloseFunc(ih, fn.(OpenCloseFunc))
	case "VALUECHANGING_CB":
		setValueChangingFunc(ih, fn.(ValueChangingFunc))
	case "DROPDOWN_CB":
		setDropDownFunc(ih, fn.(DropDownFunc))
	case "DROPSHOW_CB":
		setDropShowFunc(ih, fn.(DropShowFunc))
	case "MOUSEMOVE_CB":
		setMatrixMouseMoveFunc(ih, fn.(MatrixMouseMoveFunc))
	case "KEYPRESS_CB":
		setKeyPressFunc(ih, fn.(KeyPressFunc))
	case "CELL_CB":
		setCellFunc(ih, fn.(CellFunc))
	case "EXTENDED_CB":
		setExtendedFunc(ih, fn.(ExtendedFunc))
	case "SELECT_CB":
		switch v := fn.(type) {
		case SelectFunc:
			setSelectFunc(ih, v)
		case PlotSelectFunc:
			setPlotSelectFunc(ih, v)
		}
	case "SWITCH_CB":
		setSwitchFunc(ih, fn.(SwitchFunc))
	case "WHEEL_CB":
		setWheelFunc(ih, fn.(WheelFunc))
	case "HWHEEL_CB":
		setHWheelFunc(ih, fn.(WheelFunc))
	case "DRAGDROP_CB":
		setDragDropFunc(ih, fn.(DragDropFunc))
	case "DRAGBEGIN_CB":
		setDragBeginFunc(ih, fn.(DragBeginFunc))
	case "DRAGDATASIZE_CB":
		setDragDataSizeFunc(ih, fn.(DragDataSizeFunc))
	case "DRAGDATA_CB":
		setDragDataFunc(ih, fn.(DragDataFunc))
	case "DRAGEND_CB":
		setDragEndFunc(ih, fn.(DragEndFunc))
	case "DROPDATA_CB":
		setDropDataFunc(ih, fn.(DropDataFunc))
	case "DROPMOTION_CB":
		setDropMotionFunc(ih, fn.(DropMotionFunc))
	case "SELECTION_CB":
		setSelectionFunc(ih, fn.(SelectionFunc))
	case "BRANCHOPEN_CB":
		setBranchOpenFunc(ih, fn.(BranchOpenFunc))
	case "BRANCHCLOSE_CB":
		setBranchCloseFunc(ih, fn.(BranchCloseFunc))
	case "EXECUTELEAF_CB":
		setExecuteLeafFunc(ih, fn.(ExecuteLeafFunc))
	case "EXECUTEBRANCH_CB":
		setExecuteBranchFunc(ih, fn.(ExecuteBranchFunc))
	case "SHOWRENAME_CB":
		setShowRenameFunc(ih, fn.(ShowRenameFunc))
	case "RENAME_CB":
		setRenameFunc(ih, fn.(RenameFunc))
	case "TOGGLEVALUE_CB":
		switch v := fn.(type) {
		case ToggleValueFunc:
			setToggleValueFunc(ih, v)
		case MatrixToggleValueFunc:
			setMatrixToggleValueFunc(ih, v)
		}
	case "NODEREMOVED_CB":
		setNodeRemovedFunc(ih, fn.(NodeRemovedFunc))
	case "MULTISELECTION_CB":
		setMultiSelectionFunc(ih, fn.(MultiSelectionFunc))
	case "CELLSELECTION_CB":
		setCellSelectionFunc(ih, fn.(CellSelectionFunc))
	case "MULTIUNSELECTION_CB":
		setMultiUnselectionFunc(ih, fn.(MultiUnselectionFunc))
	case "MENUOPEN_CB":
		setMenuOpenFunc(ih, fn.(MenuOpenFunc))
	case "APPEARANCECHANGED_CB":
		setAppearanceChangedFunc(ih, fn.(AppearanceChangedFunc))
	case "COMPLETED_CB":
		setCompletedFunc(ih, fn.(CompletedFunc))
	case "ERROR_CB":
		setErrorFunc(ih, fn.(ErrorFunc))
	case "NAVIGATE_CB":
		setNavigateFunc(ih, fn.(NavigateFunc))
	case "NEWWINDOW_CB":
		setNewWindowFunc(ih, fn.(NewWindowFunc))
	case "UPDATE_CB":
		setUpdateFunc(ih, fn.(UpdateFunc))
	case "DRAW_CB":
		switch v := fn.(type) {
		case CellsDrawFunc:
			setCellsDrawFunc(ih, v)
		case MatrixDrawFunc:
			setMatrixDrawFunc(ih, v)
		}
	case "MOUSECLICK_CB":
		setMouseClickFunc(ih, fn.(MouseClickFunc))
	case "MOUSEMOTION_CB":
		setMouseMotionFunc(ih, fn.(MouseMotionFunc))
	case "SCROLLING_CB":
		setScrollingFunc(ih, fn.(ScrollingFunc))
	case "NCOLS_CB":
		setNColsFunc(ih, fn.(NColsFunc))
	case "NLINES_CB":
		setNLinesFunc(ih, fn.(NLinesFunc))
	case "HSPAN_CB":
		setHSpanFunc(ih, fn.(HSpanFunc))
	case "VSPAN_CB":
		setVSpanFunc(ih, fn.(VSpanFunc))
	case "HEIGHT_CB":
		setHeightFunc(ih, fn.(HeightFunc))
	case "WIDTH_CB":
		setWidthFunc(ih, fn.(WidthFunc))
	case "ENTERITEM_CB":
		setEnterItemFunc(ih, fn.(EnterItemFunc))
	case "LEAVEITEM_CB":
		setLeaveItemFunc(ih, fn.(LeaveItemFunc))
	case "CLICK_CB":
		setClickFunc(ih, fn.(ClickFunc))
	case "RELEASE_CB":
		setReleaseFunc(ih, fn.(ReleaseFunc))
	case "EDITION_CB":
		setEditionFunc(ih, fn.(EditionFunc))
	case "EDITCHANGED_CB":
		setTableEditChangedFunc(ih, fn.(TableEditChangedFunc))
	case "EDITBEGIN_CB":
		setEditBeginFunc(ih, fn.(EditBeginFunc))
	case "EDITEND_CB":
		setEditEndFunc(ih, fn.(EditEndFunc))
	case "DROPCHECK_CB":
		setDropCheckFunc(ih, fn.(DropCheckFunc))
	case "MARK_CB":
		setMarkFunc(ih, fn.(MarkFunc))
	case "MARKEDIT_CB":
		setMarkEditFunc(ih, fn.(MarkEditFunc))
	case "VALUE_EDIT_CB":
		setValueEditFunc(ih, fn.(ValueEditFunc))
	case "COLRESIZE_CB":
		setColResizeFunc(ih, fn.(ColResizeFunc))
	case "RESIZEMATRIX_CB":
		setResizeMatrixFunc(ih, fn.(ResizeMatrixFunc))
	case "SCROLLTOP_CB":
		setScrollTopFunc(ih, fn.(ScrollTopFunc))
	case "BGCOLOR_CB":
		setBgColorFunc(ih, fn.(BgColorFunc))
	case "FGCOLOR_CB":
		setFgColorFunc(ih, fn.(FgColorFunc))
	case "DROP_CB":
		setMatrixDropFunc(ih, fn.(MatrixDropFunc))
	case "EDITCLICK_CB":
		setEditClickFunc(ih, fn.(EditClickFunc))
	case "EDITRELEASE_CB":
		setEditReleaseFunc(ih, fn.(EditReleaseFunc))
	case "EDITMOUSEMOVE_CB":
		setEditMouseMoveFunc(ih, fn.(EditMouseMoveFunc))
	case "FONT_CB":
		setMatrixFontFunc(ih, fn.(MatrixFontFunc))
	case "TYPE_CB":
		setMatrixTypeFunc(ih, fn.(MatrixTypeFunc))
	case "TRANSLATEVALUE_CB":
		setTranslateValueFunc(ih, fn.(TranslateValueFunc))
	case "VALUE_CB":
		switch v := fn.(type) {
		case TableValueFunc:
			setTableValueFunc(ih, v)
		case MatrixValueFunc:
			setMatrixValueFunc(ih, v)
		case ListValueFunc:
			setListValueFunc(ih, v)
		}
	case "IMAGE_CB":
		switch v := fn.(type) {
		case ListImageFunc:
			setListImageFunc(ih, v)
		case TableImageFunc:
			setTableImageFunc(ih, v)
		}
	case "SORT_CB":
		setTableSortFunc(ih, fn.(TableSortFunc))
	case "MENUDROP_CB":
		setMenuDropFunc(ih, fn.(MenuDropFunc))
	case "DROPSELECT_CB":
		setDropSelectFunc(ih, fn.(DropSelectFunc))
	case "IMAGEVALUECHANGED_CB":
		setMatrixListActionFunc(ih, "IMAGEVALUECHANGED_CB", fn.(MatrixListActionFunc))
	case "LISTCLICK_CB":
		setListClickFunc(ih, fn.(ClickFunc))
	case "FILE_CB":
		setFileFunc(ih, fn.(FileFunc))
	case "LAYOUTUPDATE_CB":
		setLayoutUpdateFunc(ih, fn.(LayoutUpdateFunc))
	case "HIGHLIGHT_CB":
		setHighlightFunc(ih, fn.(HighlightFunc))
	case "MENUCLOSE_CB":
		setMenuCloseFunc(ih, fn.(MenuCloseFunc))
	case "COLORUPDATE_CB":
		setColorUpdateFunc(ih, fn.(ColorUpdateFunc))
	case "PARAM_CB":
		setParamFunc(ih, fn.(ParamFunc))
	case "LISTRELEASE_CB":
		setListReleaseFunc(ih, fn.(ListReleaseFunc))
	case "LISTINSERT_CB":
		setListInsertFunc(ih, fn.(ListInsertFunc))
	case "LISTREMOVE_CB":
		setListRemoveFunc(ih, fn.(ListRemoveFunc))
	case "LISTEDITION_CB":
		setListEditionFunc(ih, fn.(ListEditionFunc))
	case "LISTDRAW_CB":
		setListDrawFunc(ih, fn.(ListDrawFunc))
	case "BUSY_CB":
		setBusyFunc(ih, fn.(BusyFunc))
	case "MENUCONTEXT_CB":
		switch v := fn.(type) {
		case MenuContextFunc:
			setMenuContextFunc(ih, v)
		case PlotMenuContextFunc:
			setPlotMenuContextFunc(ih, v)
		}
	case "MENUCONTEXTCLOSE_CB":
		switch v := fn.(type) {
		case MenuContextCloseFunc:
			setMenuContextCloseFunc(ih, v)
		case PlotMenuContextCloseFunc:
			setPlotMenuContextCloseFunc(ih, v)
		}
	case "PASTESIZE_CB":
		setPasteSizeFunc(ih, fn.(PasteSizeFunc))
	case "NUMERICGETVALUE_CB":
		setNumericGetValueFunc(ih, fn.(NumericGetValueFunc))
	case "NUMERICSETVALUE_CB":
		setNumericSetValueFunc(ih, fn.(NumericSetValueFunc))
	case "SORTCOLUMNCOMPARE_CB":
		setSortColumnCompareFunc(ih, fn.(SortColumnCompareFunc))
	case "PREDRAW_CB":
		setPlotPreDrawFunc(ih, fn.(PlotDrawFunc))
	case "POSTDRAW_CB":
		setPlotPostDrawFunc(ih, fn.(PlotDrawFunc))
	case "CLICKSAMPLE_CB":
		setPlotClickSampleFunc(ih, fn.(PlotClickSampleFunc))
	case "CLICKSEGMENT_CB":
		setPlotClickSegmentFunc(ih, fn.(PlotClickSegmentFunc))
	case "DRAWSAMPLE_CB":
		setPlotDrawSampleFunc(ih, fn.(PlotDrawSampleFunc))
	case "PLOTMOTION_CB":
		setPlotMotionFunc(ih, fn.(PlotMotionFunc))
	case "PLOTBUTTON_CB":
		setPlotButtonFunc(ih, fn.(PlotButtonFunc))
	case "EDITSAMPLE_CB":
		setPlotEditSampleFunc(ih, fn.(PlotEditSampleFunc))
	case "DELETE_CB":
		setPlotDeleteFunc(ih, fn.(PlotDeleteFunc))
	case "DELETEBEGIN_CB":
		setPlotDeleteBeginFunc(ih, fn.(PlotDeleteBeginFunc))
	case "DELETEEND_CB":
		setPlotDeleteEndFunc(ih, fn.(PlotDeleteEndFunc))
	case "SELECTBEGIN_CB":
		setPlotSelectBeginFunc(ih, fn.(PlotSelectBeginFunc))
	case "SELECTEND_CB":
		setPlotSelectEndFunc(ih, fn.(PlotSelectEndFunc))
	case "PROPERTIESCHANGED_CB":
		setPlotPropertiesChangedFunc(ih, fn.(PlotPropertiesChangedFunc))
	case "PROPERTIESVALIDATE_CB":
		setPlotPropertiesValidateFunc(ih, fn.(PlotPropertiesValidateFunc))
	case "DSPROPERTIESCHANGED_CB":
		setPlotDSPropertiesChangedFunc(ih, fn.(PlotDSPropertiesChangedFunc))
	case "DSPROPERTIESVALIDATE_CB":
		setPlotDSPropertiesValidateFunc(ih, fn.(PlotDSPropertiesValidateFunc))
	case "XTICKFORMATNUMBER_CB":
		setPlotXTickFormatNumberFunc(ih, fn.(PlotTickFormatNumberFunc))
	case "YTICKFORMATNUMBER_CB":
		setPlotYTickFormatNumberFunc(ih, fn.(PlotTickFormatNumberFunc))
	case "PLAYEND_CB":
		setPlayEndFunc(ih, fn.(PlayEndFunc))
	case "READY_CB":
		setReadyFunc(ih, fn.(ReadyFunc))
	case "STATECHANGED_CB":
		setStateChangedFunc(ih, fn.(StateChangedFunc))
	case "FRAME_CB":
		setFrameFunc(ih, fn.(FrameFunc))
	case "SAMPLES_CB":
		setSamplesFunc(ih, fn.(SamplesFunc))
	default:
		if isKeyCallback(name) {
			setKeyFunc(ih, name, fn.(KAnyFunc))
		}
	}
}

// GetFunction returns the function associated to an action only when they were set by SetFunction.
// It will not work if SetCallback were used.
//
// https://gen2brain.github.io/iup-go/func/iup_getfunction.html
func GetFunction(name string) uintptr {
	cName := C.CString(name)
	defer C.free(unsafe.Pointer(cName))

	return uintptr(unsafe.Pointer(C.IupGetFunction(cName)))
}

// SetFunction associates a function to an action as a global callback.
//
// This function should not be used by new applications, use it only for global callbacks.
// For regular elements use SetCallback instead.
//
// Notice that the application or libraries may set the same name for two different functions by mistake.
// SetCallback does not depends on global names.
//
// https://gen2brain.github.io/iup-go/func/iup_setfunction.html
func SetFunction(name string, fn interface{}) {
	if fn == nil {
		cName := C.CString(name)
		defer C.free(unsafe.Pointer(cName))

		switch name {
		case "IDLE_ACTION":
			clearGlobalHandle(&globalIdleHandle)
		case "ENTRY_POINT":
			clearGlobalHandle(&globalEntryHandle)
		case "EXIT_CB":
			clearGlobalHandle(&globalExitHandle)
		case "GLOBALKEYPRESS_CB":
			clearGlobalHandle(&globalKeyPressHandle)
		case "GLOBALBUTTON_CB":
			clearGlobalHandle(&globalButtonHandle)
		case "GLOBALMOTION_CB":
			clearGlobalHandle(&globalMotionHandle)
		case "GLOBALWHEEL_CB":
			clearGlobalHandle(&globalWheelHandle)
		case "GLOBALENTERMODAL_CB":
			clearGlobalHandle(&globalEnterModalHandle)
		case "GLOBALLEAVEMODAL_CB":
			clearGlobalHandle(&globalLeaveModalHandle)
		case "CLIPBOARDCHANGED_CB":
			clearGlobalHandle(&clipboardChangedHandle)
		case "HOTKEY_CB":
			clearGlobalHandle(&hotKeyHandle)
		}

		C.IupSetFunction(cName, nil)
		return
	}

	switch name {
	case "IDLE_ACTION":
		setIdleFunc(fn.(IdleFunc))
	case "ENTRY_POINT":
		setEntryPointFunc(fn.(EntryPointFunc))
	case "EXIT_CB":
		setExitFunc(fn.(ExitFunc))
	case "GLOBALKEYPRESS_CB":
		setGlobalKeyPressFunc(fn.(GlobalKeyPressFunc))
	case "GLOBALBUTTON_CB":
		setGlobalButtonFunc(fn.(GlobalButtonFunc))
	case "GLOBALMOTION_CB":
		setGlobalMotionFunc(fn.(GlobalMotionFunc))
	case "GLOBALWHEEL_CB":
		setGlobalWheelFunc(fn.(GlobalWheelFunc))
	case "GLOBALENTERMODAL_CB":
		setGlobalEnterModalFunc(fn.(GlobalEnterModalFunc))
	case "GLOBALLEAVEMODAL_CB":
		setGlobalLeaveModalFunc(fn.(GlobalLeaveModalFunc))
	case "CLIPBOARDCHANGED_CB":
		setClipboardChangedFunc(fn.(ClipboardChangedFunc))
	case "HOTKEY_CB":
		setHotKeyFunc(fn.(HotKeyFunc))
	}
}

// RecordInput records all mouse and keyboard input in a file for later reproduction.
//
// Any existing file will be replaced. Must stop recording before exiting the application.
// An empty fileName stops recording.
//
// https://gen2brain.github.io/iup-go/func/iup_recordinput.html
func RecordInput(fileName string, mode int) int {
	cFileName := cStrOrNull(fileName)
	defer cStrFree(cFileName)

	return int(C.IupRecordInput(cFileName, C.int(mode)))
}

// PlayInput reproduces all mouse and keyboard input from a given file.
//
// The file must had been saved using the RecordInput function. Record mode will be
// automatically detected. An empty fileName stops playing.
//
// https://gen2brain.github.io/iup-go/func/iup_playinput.html
func PlayInput(fileName string) int {
	cFileName := cStrOrNull(fileName)
	defer cStrFree(cFileName)

	return int(C.IupPlayInput(cFileName))
}
