//go:build (!cgo || nocgo) && !js

package iup

import (
	"slices"
	"strconv"
	"strings"
	"sync"
	"unsafe"

	"github.com/ebitengine/purego"
)

// Go callbacks live in a process-wide registry keyed by an int id; the base36 id
// is stored as an _IUPGO_<CB> attribute so one trampoline per name serves all elements.
var cbReg = struct {
	sync.Mutex
	m    map[uint64]any
	next uint64
}{m: make(map[uint64]any)}

func cbStore(f any) uint64 {
	cbReg.Lock()
	defer cbReg.Unlock()
	cbReg.next++
	if cbReg.next == 0 {
		cbReg.next++
	}
	id := cbReg.next
	cbReg.m[id] = f
	return id
}

func cbLoad(id uint64) any {
	if id == 0 {
		return nil
	}
	cbReg.Lock()
	defer cbReg.Unlock()
	return cbReg.m[id]
}

func cbDelete(id uint64) {
	cbReg.Lock()
	defer cbReg.Unlock()
	delete(cbReg.m, id)
}

func idToStr(id uint64) string {
	return strconv.FormatUint(id, 36)
}

func strToID(s string) uint64 {
	if s == "" {
		return 0
	}
	n, err := strconv.ParseUint(s, 36, 64)
	if err != nil {
		return 0
	}
	return n
}

// iupgoRegistryAttr lists the _IUPGO_* keys set on an element so LDESTROY can
// free them; _IUP* names are skipped by IupGetAllAttributes.
const iupgoRegistryAttr = "_IUPGO_REGISTRY"

func storeCallback(ih Ihandle, key string, f any) {
	if old := strToID(ih.GetAttribute(key)); old != 0 {
		cbDelete(old)
	} else {
		list := ih.GetAttribute(iupgoRegistryAttr)
		switch {
		case list == "":
			ih.SetAttribute(iupgoRegistryAttr, key)
			iupSetCallback(uintptr(ih), "LDESTROY_CB", ldestroyCB)
		case !slices.Contains(strings.Split(list, ","), key):
			ih.SetAttribute(iupgoRegistryAttr, list+","+key)
		}
	}
	ih.SetAttribute(key, idToStr(cbStore(f)))
}

func loadCallback(ih Ihandle, key string) any {
	return cbLoad(strToID(ih.GetAttribute(key)))
}

func clearCallback(ih Ihandle, key string) {
	if old := strToID(ih.GetAttribute(key)); old != 0 {
		cbDelete(old)
		ih.SetAttribute(key, "")
	}
}

var ldestroyCB = purego.NewCallback(func(ih uintptr) int {
	h := Ihandle(ih)
	releasePostPayloads(h)
	list := h.GetAttribute(iupgoRegistryAttr)
	if list == "" {
		return 0
	}
	for _, key := range strings.Split(list, ",") {
		if id := strToID(h.GetAttribute(key)); id != 0 {
			cbDelete(id)
			h.SetAttribute(key, "")
		}
	}
	h.SetAttribute(iupgoRegistryAttr, "")
	return 0
})

func GetCallback(ih Ihandle, name string) uintptr {
	return iupGetCallback(uintptr(ih), name)
}

func SetCallback(ih Ihandle, name string, fn interface{}) {
	if fn != nil {
		fn = checkCallback(name, fn)
	}
	if fn == nil {
		clearCallback(ih, "_IUPGO_"+name)
		if name == "POSTMESSAGE_CB" {
			releasePostPayloads(ih)
		}
		iupSetCallback(uintptr(ih), name, 0)
		return
	}

	switch name {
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
	case "DROPDOWN_CB":
		setDropDownFunc(ih, fn.(DropDownFunc))
	case "MULTISELECT_CB":
		setMultiselectFunc(ih, fn.(MultiselectFunc))
	case "EDIT_CB":
		setEditFunc(ih, fn.(EditFunc))
	case "DETACHED_CB":
		setDetachedFunc(ih, fn.(DetachedFunc))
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
	case "VALUECHANGED_CB":
		switch v := fn.(type) {
		case ValueChangedFunc:
			setValueChangedFunc(ih, v)
		case TableValueChangedFunc:
			setTableValueChangedFunc(ih, v)
		}
	case "CLOSE_CB":
		setCloseFunc(ih, fn.(CloseFunc))
	case "HELP_CB":
		setHelpFunc(ih, fn.(HelpFunc))
	case "CANCEL_CB":
		setCancelFunc(ih, fn.(CancelFunc))
	case "COLORUPDATE_CB":
		setColorUpdateFunc(ih, fn.(ColorUpdateFunc))
	case "HIGHLIGHT_CB":
		setHighlightFunc(ih, fn.(HighlightFunc))
	case "LAYOUTUPDATE_CB":
		setLayoutUpdateFunc(ih, fn.(LayoutUpdateFunc))
	case "MENUCLOSE_CB":
		setMenuCloseFunc(ih, fn.(MenuCloseFunc))
	case "MENUOPEN_CB":
		setMenuOpenFunc(ih, fn.(MenuOpenFunc))
	case "SWAPBUFFERS_CB":
		setSwapBuffersFunc(ih, fn.(SwapBuffersFunc))
	case "THREAD_CB":
		setThreadFunc(ih, fn.(ThreadFunc))
	case "UPDATE_CB":
		setUpdateFunc(ih, fn.(UpdateFunc))
	case "CELL_CB":
		setCellFunc(ih, fn.(CellFunc))
	case "CHANGE_CB":
		setChangeFunc(ih, fn.(ChangeFunc))
	case "DRAG_CB":
		setDragFunc(ih, fn.(DragFunc))
	case "DROPMOTION_CB":
		setDropMotionFunc(ih, fn.(DropMotionFunc))
	case "DROPSHOW_CB":
		setDropShowFunc(ih, fn.(DropShowFunc))
	case "EXTENDED_CB":
		setExtendedFunc(ih, fn.(ExtendedFunc))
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
	case "FILE_CB":
		setFileFunc(ih, fn.(FileFunc))
	case "FOCUS_CB":
		setFocusFunc(ih, fn.(FocusFunc))
	case "KEYBOARDGRAB_CB":
		setKeyboardGrabFunc(ih, fn.(KeyboardGrabFunc))
	case "POINTERGRAB_CB":
		setPointerGrabFunc(ih, fn.(PointerGrabFunc))
	case "RELMOTION_CB":
		setRelMotionFunc(ih, fn.(RelMotionFunc))
	case "GESTURE_CB":
		setGestureFunc(ih, fn.(GestureFunc))
	case "MASKFAIL_CB":
		setMaskFailFunc(ih, fn.(MaskFailFunc))
	case "MULTITOUCH_CB":
		setMultiTouchFunc(ih, fn.(MultiTouchFunc))
	case "MULTIUNSELECTION_CB":
		setMultiUnselectionFunc(ih, fn.(MultiUnselectionFunc))
	case "NOTIFY_CB":
		setNotifyFunc(ih, fn.(NotifyFunc))
	case "DISMISS_CB":
		setNotifyDismissFunc(ih, fn.(NotifyDismissFunc))
	case "IMAGEVALUECHANGED_CB":
		setImageValueChangedFunc(ih, fn.(MatrixListActionFunc))
	case "LOCATION_CB":
		setLocationFunc(ih, fn.(LocationFunc))
	case "SENSOR_CB":
		setSensorFunc(ih, fn.(SensorFunc))
	case "SECRET_CB":
		setSecretFunc(ih, fn.(SecretFunc))
	case "PERMISSION_CB":
		setPermissionFunc(ih, fn.(PermissionFunc))
	case "OPENCLOSE_CB":
		setOpenCloseFunc(ih, fn.(OpenCloseFunc))
	case "PARAM_CB":
		setParamFunc(ih, fn.(ParamFunc))
	case "POSTMESSAGE_CB":
		setPostMessageFunc(ih, fn.(PostMessageFunc))
	case "REORDER_CB":
		setReorderFunc(ih, fn.(ReorderFunc))
	case "RESTORED_CB":
		setRestoredFunc(ih, fn.(RestoredFunc))
	case "RIGHTCLICK_CB":
		switch v := fn.(type) {
		case RightClickFunc:
			setRightClickFunc(ih, v)
		case TableRightClickFunc:
			setTableRightClickFunc(ih, v)
		case TerminalRightClickFunc:
			setTerminalRightClickFunc(ih, v)
		}
	case "SELECT_CB":
		switch v := fn.(type) {
		case SelectFunc:
			setSelectFunc(ih, v)
		case PlotSelectFunc:
			setPlotSelectFunc(ih, v)
		}
	case "SHOW_CB":
		setShowFunc(ih, fn.(ShowFunc))
	case "SWITCH_CB":
		setSwitchFunc(ih, fn.(SwitchFunc))
	case "TABCLOSE_CB":
		setTabCloseFunc(ih, fn.(TabCloseFunc))
	case "EDITION_CB":
		setEditionFunc(ih, fn.(EditionFunc))
	case "EDITCHANGED_CB":
		setTableEditChangedFunc(ih, fn.(TableEditChangedFunc))
	case "SORT_CB":
		setTableSortFunc(ih, fn.(TableSortFunc))
	case "LINK_CB":
		setTextLinkFunc(ih, fn.(TextLinkFunc))
	case "APPEARANCECHANGED_CB":
		setAppearanceChangedFunc(ih, fn.(AppearanceChangedFunc))
	case "TOGGLEVALUE_CB":
		switch v := fn.(type) {
		case ToggleValueFunc:
			setToggleValueFunc(ih, v)
		case MatrixToggleValueFunc:
			setMatrixToggleValueFunc(ih, v)
		}
	case "TOUCH_CB":
		setTouchFunc(ih, fn.(TouchFunc))
	case "TRAYCLICK_CB":
		setTrayClickFunc(ih, fn.(TrayClickFunc))
	case "VALUECHANGING_CB":
		setValueChangingFunc(ih, fn.(ValueChangingFunc))
	case "K_ANY":
		setKAnyFunc(ih, fn.(KAnyFunc))
	case "TIPS_CB":
		setTipsFunc(ih, fn.(TipsFunc))
	case "BUTTON_CB":
		setButtonFunc(ih, fn.(ButtonFunc))
	case "MOTION_CB":
		setMotionFunc(ih, fn.(MotionFunc))
	case "WHEEL_CB":
		setWheelFunc(ih, fn.(WheelFunc))
	case "HWHEEL_CB":
		setHWheelFunc(ih, fn.(WheelFunc))
	case "RESIZE_CB":
		setResizeFunc(ih, fn.(ResizeFunc))
	case "MOVE_CB":
		setMoveFunc(ih, fn.(MoveFunc))
	case "DBLCLICK_CB":
		setDblclickFunc(ih, fn.(DblclickFunc))
	case "CARET_CB":
		setCaretFunc(ih, fn.(CaretFunc))
	case "SPIN_CB":
		setSpinFunc(ih, fn.(SpinFunc))
	case "TABCHANGE_CB":
		setTabChangeFunc(ih, fn.(TabChangeFunc))
	case "TABCHANGEPOS_CB":
		setTabChangePosFunc(ih, fn.(TabChangePosFunc))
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
	case "SCROLL_CB":
		setScrollFunc(ih, fn.(ScrollFunc))
	case "KEYPRESS_CB":
		setKeyPressFunc(ih, fn.(KeyPressFunc))
	case "SELECTION_CB":
		setSelectionFunc(ih, fn.(SelectionFunc))
	case "MULTISELECTION_CB":
		setMultiSelectionFunc(ih, fn.(MultiSelectionFunc))
	case "CELLSELECTION_CB":
		setCellSelectionFunc(ih, fn.(CellSelectionFunc))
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
	case "NODEREMOVED_CB":
		setNodeRemovedFunc(ih, fn.(NodeRemovedFunc))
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
	case "BUSY_CB":
		setBusyFunc(ih, fn.(BusyFunc))
	case "CLICKSAMPLE_CB":
		setPlotClickSampleFunc(ih, fn.(PlotClickSampleFunc))
	case "CLICKSEGMENT_CB":
		setPlotClickSegmentFunc(ih, fn.(PlotClickSegmentFunc))
	case "CLICK_CB":
		setClickFunc(ih, fn.(ClickFunc))
	case "COLRESIZE_CB":
		setColResizeFunc(ih, fn.(ColResizeFunc))
	case "COMPLETED_CB":
		setCompletedFunc(ih, fn.(CompletedFunc))
	case "DELETEBEGIN_CB":
		setPlotDeleteBeginFunc(ih, fn.(PlotDeleteBeginFunc))
	case "DELETEEND_CB":
		setPlotDeleteEndFunc(ih, fn.(PlotDeleteEndFunc))
	case "DELETE_CB":
		setPlotDeleteFunc(ih, fn.(PlotDeleteFunc))
	case "DRAWSAMPLE_CB":
		setPlotDrawSampleFunc(ih, fn.(PlotDrawSampleFunc))
	case "DRAW_CB":
		switch v := fn.(type) {
		case CellsDrawFunc:
			setCellsDrawFunc(ih, v)
		case MatrixDrawFunc:
			setMatrixDrawFunc(ih, v)
		}
	case "DROPCHECK_CB":
		setDropCheckFunc(ih, fn.(DropCheckFunc))
	case "DROPSELECT_CB":
		setDropSelectFunc(ih, fn.(DropSelectFunc))
	case "DROP_CB":
		setMatrixDropFunc(ih, fn.(MatrixDropFunc))
	case "DSPROPERTIESCHANGED_CB":
		setPlotDSPropertiesChangedFunc(ih, fn.(PlotDSPropertiesChangedFunc))
	case "DSPROPERTIESVALIDATE_CB":
		setPlotDSPropertiesValidateFunc(ih, fn.(PlotDSPropertiesValidateFunc))
	case "EDITBEGIN_CB":
		setEditBeginFunc(ih, fn.(EditBeginFunc))
	case "EDITCLICK_CB":
		setEditClickFunc(ih, fn.(EditClickFunc))
	case "EDITEND_CB":
		setEditEndFunc(ih, fn.(EditEndFunc))
	case "EDITMOUSEMOVE_CB":
		setEditMouseMoveFunc(ih, fn.(EditMouseMoveFunc))
	case "EDITRELEASE_CB":
		setEditReleaseFunc(ih, fn.(EditReleaseFunc))
	case "EDITSAMPLE_CB":
		setPlotEditSampleFunc(ih, fn.(PlotEditSampleFunc))
	case "ENTERITEM_CB":
		setEnterItemFunc(ih, fn.(EnterItemFunc))
	case "ERROR_CB":
		setErrorFunc(ih, fn.(ErrorFunc))
	case "FLAT_ACTION":
		switch v := fn.(type) {
		case FlatActionFunc:
			setFlatActionFunc(ih, v)
		case FlatListActionFunc:
			setFlatListActionFunc(ih, v)
		case FlatToggleActionFunc:
			setFlatToggleActionFunc(ih, v)
		}
	case "HEIGHT_CB":
		setHeightFunc(ih, fn.(HeightFunc))
	case "HSPAN_CB":
		setHSpanFunc(ih, fn.(HSpanFunc))
	case "LEAVEITEM_CB":
		setLeaveItemFunc(ih, fn.(LeaveItemFunc))
	case "LISTDRAW_CB":
		setListDrawFunc(ih, fn.(ListDrawFunc))
	case "LISTCLICK_CB":
		setListClickFunc(ih, fn.(ClickFunc))
	case "LISTEDITION_CB":
		setListEditionFunc(ih, fn.(ListEditionFunc))
	case "LISTINSERT_CB":
		setListInsertFunc(ih, fn.(ListInsertFunc))
	case "LISTRELEASE_CB":
		setListReleaseFunc(ih, fn.(ListReleaseFunc))
	case "LISTREMOVE_CB":
		setListRemoveFunc(ih, fn.(ListRemoveFunc))
	case "MARKEDIT_CB":
		setMarkEditFunc(ih, fn.(MarkEditFunc))
	case "MARK_CB":
		setMarkFunc(ih, fn.(MarkFunc))
	case "MENUCONTEXTCLOSE_CB":
		switch v := fn.(type) {
		case MenuContextCloseFunc:
			setMenuContextCloseFunc(ih, v)
		case PlotMenuContextCloseFunc:
			setPlotMenuContextCloseFunc(ih, v)
		}
	case "MENUCONTEXT_CB":
		switch v := fn.(type) {
		case MenuContextFunc:
			setMenuContextFunc(ih, v)
		case PlotMenuContextFunc:
			setPlotMenuContextFunc(ih, v)
		}
	case "MENUDROP_CB":
		setMenuDropFunc(ih, fn.(MenuDropFunc))
	case "MOUSECLICK_CB":
		setMouseClickFunc(ih, fn.(MouseClickFunc))
	case "MOUSEMOTION_CB":
		setMouseMotionFunc(ih, fn.(MouseMotionFunc))
	case "MOUSEMOVE_CB":
		setMatrixMouseMoveFunc(ih, fn.(MatrixMouseMoveFunc))
	case "NAVIGATE_CB":
		setNavigateFunc(ih, fn.(NavigateFunc))
	case "NCOLS_CB":
		setNColsFunc(ih, fn.(NColsFunc))
	case "NEWWINDOW_CB":
		setNewWindowFunc(ih, fn.(NewWindowFunc))
	case "NLINES_CB":
		setNLinesFunc(ih, fn.(NLinesFunc))
	case "NUMERICSETVALUE_CB":
		setNumericSetValueFunc(ih, fn.(NumericSetValueFunc))
	case "PASTESIZE_CB":
		setPasteSizeFunc(ih, fn.(PasteSizeFunc))
	case "PLOTBUTTON_CB":
		setPlotButtonFunc(ih, fn.(PlotButtonFunc))
	case "PLOTMOTION_CB":
		setPlotMotionFunc(ih, fn.(PlotMotionFunc))
	case "PROPERTIESCHANGED_CB":
		setPlotPropertiesChangedFunc(ih, fn.(PlotPropertiesChangedFunc))
	case "PROPERTIESVALIDATE_CB":
		setPlotPropertiesValidateFunc(ih, fn.(PlotPropertiesValidateFunc))
	case "RELEASE_CB":
		setReleaseFunc(ih, fn.(ReleaseFunc))
	case "RESIZEMATRIX_CB":
		setResizeMatrixFunc(ih, fn.(ResizeMatrixFunc))
	case "SCROLLING_CB":
		setScrollingFunc(ih, fn.(ScrollingFunc))
	case "SCROLLTOP_CB":
		setScrollTopFunc(ih, fn.(ScrollTopFunc))
	case "SELECTBEGIN_CB":
		setPlotSelectBeginFunc(ih, fn.(PlotSelectBeginFunc))
	case "SELECTEND_CB":
		setPlotSelectEndFunc(ih, fn.(PlotSelectEndFunc))
	case "SORTCOLUMNCOMPARE_CB":
		setSortColumnCompareFunc(ih, fn.(SortColumnCompareFunc))
	case "VALUE_EDIT_CB":
		setValueEditFunc(ih, fn.(ValueEditFunc))
	case "VSPAN_CB":
		setVSpanFunc(ih, fn.(VSpanFunc))
	case "WIDTH_CB":
		setWidthFunc(ih, fn.(WidthFunc))
	case "BGCOLOR_CB":
		setBgColorFunc(ih, fn.(BgColorFunc))
	case "FGCOLOR_CB":
		setFgColorFunc(ih, fn.(FgColorFunc))
	case "TYPE_CB":
		setMatrixTypeFunc(ih, fn.(MatrixTypeFunc))
	case "FONT_CB":
		setMatrixFontFunc(ih, fn.(MatrixFontFunc))
	case "TRANSLATEVALUE_CB":
		setTranslateValueFunc(ih, fn.(TranslateValueFunc))
	case "NUMERICGETVALUE_CB":
		setNumericGetValueFunc(ih, fn.(NumericGetValueFunc))
	case "PREDRAW_CB":
		setPlotPreDrawFunc(ih, fn.(PlotDrawFunc))
	case "POSTDRAW_CB":
		setPlotPostDrawFunc(ih, fn.(PlotDrawFunc))
	case "XTICKFORMATNUMBER_CB":
		setPlotXTickFormatNumberFunc(ih, fn.(PlotTickFormatNumberFunc))
	case "YTICKFORMATNUMBER_CB":
		setPlotYTickFormatNumberFunc(ih, fn.(PlotTickFormatNumberFunc))
	case "ACTION_CB":
		switch v := fn.(type) {
		case TimerActionFunc:
			setTimerActionFunc(ih, v)
		case MatrixActionFunc:
			setMatrixActionFunc(ih, v)
		case MatrixListActionFunc:
			setMatrixListActionFunc(ih, v)
		}
	case "VALUE_CB":
		switch v := fn.(type) {
		case ListValueFunc:
			setListValueFunc(ih, v)
		case TableValueFunc:
			setTableValueFunc(ih, v)
		case MatrixValueFunc:
			setMatrixValueFunc(ih, v)
		}
	case "IMAGE_CB":
		switch v := fn.(type) {
		case ListImageFunc:
			setListImageFunc(ih, v)
		case TableImageFunc:
			setTableImageFunc(ih, v)
		}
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

// Global (IupSetFunction) callbacks are per-process; plain package vars hold them (no cgo.Handle without cgo).
var (
	globalIdle  IdleFunc
	globalEntry EntryPointFunc
	globalExit  ExitFunc

	globalKeyPress   GlobalKeyPressFunc
	globalButton     GlobalButtonFunc
	globalMotion     GlobalMotionFunc
	globalWheel      GlobalWheelFunc
	globalEnterModal GlobalEnterModalFunc
	globalLeaveModal GlobalLeaveModalFunc

	clipboardChanged ClipboardChangedFunc
	hotKey           HotKeyFunc
)

var idleCB = purego.NewCallback(func() int {
	if globalIdle != nil {
		return globalIdle()
	}
	return 0
})

var entryPointCB = purego.NewCallback(func() int {
	if globalEntry != nil {
		globalEntry()
	}
	return 0
})

var exitCB = purego.NewCallback(func() int {
	if globalExit != nil {
		globalExit()
	}
	return 0
})

var globalKeyPressCB = sync.OnceValue(func() uintptr {
	return purego.NewCallback(func(c, press int32) int {
		if globalKeyPress != nil {
			return globalKeyPress(int(c), int(press))
		}
		return 0
	})
})

var globalButtonCB = sync.OnceValue(func() uintptr {
	return purego.NewCallback(func(button, pressed, x, y int32, status uintptr) int {
		if globalButton != nil {
			return globalButton(int(button), int(pressed), int(x), int(y), goString(status))
		}
		return 0
	})
})

var globalMotionCB = sync.OnceValue(func() uintptr {
	return purego.NewCallback(func(x, y int32, status uintptr) int {
		if globalMotion != nil {
			return globalMotion(int(x), int(y), goString(status))
		}
		return 0
	})
})

var globalWheelCB = sync.OnceValue(func() uintptr {
	return newFloatCallback(func(delta float32, x, y int32, status uintptr) int {
		if globalWheel != nil {
			return globalWheel(float64(delta), int(x), int(y), goString(status))
		}
		return 0
	})
})

var globalEnterModalCB = sync.OnceValue(func() uintptr {
	return purego.NewCallback(func(level int32) int {
		if globalEnterModal != nil {
			return globalEnterModal(int(level))
		}
		return 0
	})
})

var hotKeyCB = sync.OnceValue(func() uintptr {
	return purego.NewCallback(func(key int32) int {
		if hotKey != nil {
			return hotKey(int(key))
		}
		return 0
	})
})

var clipboardChangedCB = sync.OnceValue(func() uintptr {
	return purego.NewCallback(func() int {
		if clipboardChanged != nil {
			return clipboardChanged()
		}
		return 0
	})
})

var globalLeaveModalCB = sync.OnceValue(func() uintptr {
	return purego.NewCallback(func(level int32) int {
		if globalLeaveModal != nil {
			return globalLeaveModal(int(level))
		}
		return 0
	})
})

func GetFunction(name string) uintptr {
	return iupGetFunction(name)
}

func SetFunction(name string, fn interface{}) {
	if fn == nil {
		switch name {
		case "IDLE_ACTION":
			globalIdle = nil
		case "ENTRY_POINT":
			globalEntry = nil
		case "EXIT_CB":
			globalExit = nil
		case "GLOBALKEYPRESS_CB":
			globalKeyPress = nil
		case "GLOBALBUTTON_CB":
			globalButton = nil
		case "GLOBALMOTION_CB":
			globalMotion = nil
		case "GLOBALWHEEL_CB":
			globalWheel = nil
		case "GLOBALENTERMODAL_CB":
			globalEnterModal = nil
		case "GLOBALLEAVEMODAL_CB":
			globalLeaveModal = nil
		case "CLIPBOARDCHANGED_CB":
			clipboardChanged = nil
		case "HOTKEY_CB":
			hotKey = nil
		}
		iupSetFunction(name, 0)
		return
	}

	switch name {
	case "IDLE_ACTION":
		globalIdle = fn.(IdleFunc)
		iupSetFunction("IDLE_ACTION", idleCB)
	case "ENTRY_POINT":
		globalEntry = fn.(EntryPointFunc)
		iupSetFunction("ENTRY_POINT", entryPointCB)
	case "EXIT_CB":
		globalExit = fn.(ExitFunc)
		iupSetFunction("EXIT_CB", exitCB)
	case "GLOBALKEYPRESS_CB":
		globalKeyPress = fn.(GlobalKeyPressFunc)
		iupSetFunction("GLOBALKEYPRESS_CB", globalKeyPressCB())
	case "GLOBALBUTTON_CB":
		globalButton = fn.(GlobalButtonFunc)
		iupSetFunction("GLOBALBUTTON_CB", globalButtonCB())
	case "GLOBALMOTION_CB":
		globalMotion = fn.(GlobalMotionFunc)
		iupSetFunction("GLOBALMOTION_CB", globalMotionCB())
	case "GLOBALWHEEL_CB":
		globalWheel = fn.(GlobalWheelFunc)
		iupSetFunction("GLOBALWHEEL_CB", globalWheelCB())
	case "GLOBALENTERMODAL_CB":
		globalEnterModal = fn.(GlobalEnterModalFunc)
		iupSetFunction("GLOBALENTERMODAL_CB", globalEnterModalCB())
	case "GLOBALLEAVEMODAL_CB":
		globalLeaveModal = fn.(GlobalLeaveModalFunc)
		iupSetFunction("GLOBALLEAVEMODAL_CB", globalLeaveModalCB())
	case "CLIPBOARDCHANGED_CB":
		clipboardChanged = fn.(ClipboardChangedFunc)
		iupSetFunction("CLIPBOARDCHANGED_CB", clipboardChangedCB())
	case "HOTKEY_CB":
		hotKey = fn.(HotKeyFunc)
		iupSetFunction("HOTKEY_CB", hotKeyCB())
	}
}

// One trampoline per func(Ihandle) int name; callbacks store the base func type
// (not the named type) so the shared trampoline can dispatch.
var ihIntCB = map[string]uintptr{}

func init() {
	for _, name := range []string{
		"ACTION", "MAP_CB", "UNMAP_CB", "DESTROY_CB",
		"GETFOCUS_CB", "KILLFOCUS_CB", "ENTERWINDOW_CB", "LEAVEWINDOW_CB",
		"FLAT_GETFOCUS_CB", "FLAT_KILLFOCUS_CB", "FLAT_ENTERWINDOW_CB", "FLAT_LEAVEWINDOW_CB",
		"VALUECHANGED_CB", "CLOSE_CB", "HELP_CB",
		"CANCEL_CB", "COLORUPDATE_CB", "HIGHLIGHT_CB", "LAYOUTUPDATE_CB",
		"MENUCLOSE_CB", "MENUOPEN_CB", "SWAPBUFFERS_CB", "THREAD_CB", "UPDATE_CB",
		"BELL_CB", "CUSTOMFRAMEDRAW_CB",
	} {
		key := "_IUPGO_" + name
		isThread := name == "THREAD_CB"
		ihIntCB[name] = purego.NewCallback(func(ih uintptr) int {
			if isThread {
				id := enterIupThread()
				defer leaveIupThread(id)
			}
			if f, ok := loadCallback(Ihandle(ih), key).(func(Ihandle) int); ok {
				return f(Ihandle(ih))
			}
			return 0
		})
	}
}

func setIhIntFunc(ih Ihandle, name string, f func(Ihandle) int) {
	storeCallback(ih, "_IUPGO_"+name, f)
	iupSetCallback(uintptr(ih), name, ihIntCB[name])
}

func setActionFunc(ih Ihandle, f ActionFunc) { setIhIntFunc(ih, "ACTION", (func(Ihandle) int)(f)) }

func setMapFunc(ih Ihandle, f MapFunc) { setIhIntFunc(ih, "MAP_CB", (func(Ihandle) int)(f)) }

func setUnmapFunc(ih Ihandle, f UnmapFunc) { setIhIntFunc(ih, "UNMAP_CB", (func(Ihandle) int)(f)) }

func setDestroyFunc(ih Ihandle, f DestroyFunc) {
	setIhIntFunc(ih, "DESTROY_CB", (func(Ihandle) int)(f))
}

func setGetFocusFunc(ih Ihandle, f GetFocusFunc) {
	setIhIntFunc(ih, "GETFOCUS_CB", (func(Ihandle) int)(f))
}

func setKillFocusFunc(ih Ihandle, f KillFocusFunc) {
	setIhIntFunc(ih, "KILLFOCUS_CB", (func(Ihandle) int)(f))
}

func setEnterWindowFunc(ih Ihandle, f EnterWindowFunc) {
	setIhIntFunc(ih, "ENTERWINDOW_CB", (func(Ihandle) int)(f))
}

func setLeaveWindowFunc(ih Ihandle, f LeaveWindowFunc) {
	setIhIntFunc(ih, "LEAVEWINDOW_CB", (func(Ihandle) int)(f))
}

func setValueChangedFunc(ih Ihandle, f ValueChangedFunc) {
	setIhIntFunc(ih, "VALUECHANGED_CB", (func(Ihandle) int)(f))
}

func setCloseFunc(ih Ihandle, f CloseFunc) { setIhIntFunc(ih, "CLOSE_CB", (func(Ihandle) int)(f)) }

func setHelpFunc(ih Ihandle, f HelpFunc) { setIhIntFunc(ih, "HELP_CB", (func(Ihandle) int)(f)) }

func setCancelFunc(ih Ihandle, f CancelFunc) { setIhIntFunc(ih, "CANCEL_CB", (func(Ihandle) int)(f)) }

func setColorUpdateFunc(ih Ihandle, f ColorUpdateFunc) {
	setIhIntFunc(ih, "COLORUPDATE_CB", (func(Ihandle) int)(f))
}

func setHighlightFunc(ih Ihandle, f HighlightFunc) {
	setIhIntFunc(ih, "HIGHLIGHT_CB", (func(Ihandle) int)(f))
}

func setLayoutUpdateFunc(ih Ihandle, f LayoutUpdateFunc) {
	setIhIntFunc(ih, "LAYOUTUPDATE_CB", (func(Ihandle) int)(f))
}

func setMenuCloseFunc(ih Ihandle, f MenuCloseFunc) {
	setIhIntFunc(ih, "MENUCLOSE_CB", (func(Ihandle) int)(f))
}

func setMenuOpenFunc(ih Ihandle, f MenuOpenFunc) {
	setIhIntFunc(ih, "MENUOPEN_CB", (func(Ihandle) int)(f))
}

func setSwapBuffersFunc(ih Ihandle, f SwapBuffersFunc) {
	setIhIntFunc(ih, "SWAPBUFFERS_CB", (func(Ihandle) int)(f))
}

func setThreadFunc(ih Ihandle, f ThreadFunc) { setIhIntFunc(ih, "THREAD_CB", (func(Ihandle) int)(f)) }

func setUpdateFunc(ih Ihandle, f UpdateFunc) { setIhIntFunc(ih, "UPDATE_CB", (func(Ihandle) int)(f)) }

var timerActionCB = purego.NewCallback(func(ih uintptr) int {
	if f, ok := loadCallback(Ihandle(ih), "_IUPGO_TIMER_ACTION").(func(Ihandle) int); ok {
		return f(Ihandle(ih))
	}
	return 0
})

func setTimerActionFunc(ih Ihandle, f TimerActionFunc) {
	storeCallback(ih, "_IUPGO_TIMER_ACTION", (func(Ihandle) int)(f))
	iupSetCallback(uintptr(ih), "ACTION_CB", timerActionCB)
}

// cReturnStr returns a C pointer to s from a rotating 16-buffer pool: IUP reads a
// callback's char* result synchronously and never frees it, so we keep the last few alive.
const cReturnPoolSize = 16

var (
	cReturnPool [cReturnPoolSize][]byte
	cReturnIdx  int
)

func cReturnStr(s string) uintptr {
	if s == "" {
		return 0
	}
	b := append([]byte(s), 0)
	cReturnPool[cReturnIdx] = b
	cReturnIdx = (cReturnIdx + 1) % cReturnPoolSize
	return uintptr(unsafe.Pointer(&b[0]))
}

var listValueCB = purego.NewCallback(func(ih uintptr, pos int32) uintptr {
	if f, ok := loadCallback(Ihandle(ih), "_IUPGO_LIST_VALUE_CB").(ListValueFunc); ok {
		return cReturnStr(f(Ihandle(ih), int(pos)))
	}
	return 0
})

func setListValueFunc(ih Ihandle, f ListValueFunc) {
	storeCallback(ih, "_IUPGO_LIST_VALUE_CB", f)
	iupSetCallback(uintptr(ih), "VALUE_CB", listValueCB)
}

var listImageCB = purego.NewCallback(func(ih uintptr, pos int32) uintptr {
	if f, ok := loadCallback(Ihandle(ih), "_IUPGO_LIST_IMAGE_CB").(ListImageFunc); ok {
		return cReturnStr(f(Ihandle(ih), int(pos)))
	}
	return 0
})

func setListImageFunc(ih Ihandle, f ListImageFunc) {
	storeCallback(ih, "_IUPGO_LIST_IMAGE_CB", f)
	iupSetCallback(uintptr(ih), "IMAGE_CB", listImageCB)
}

var tableValueCB = purego.NewCallback(func(ih uintptr, lin, col int32) uintptr {
	if f, ok := loadCallback(Ihandle(ih), "_IUPGO_TABLE_VALUE_CB").(TableValueFunc); ok {
		return cReturnStr(f(Ihandle(ih), int(lin), int(col)))
	}
	return 0
})

func setTableValueFunc(ih Ihandle, f TableValueFunc) {
	storeCallback(ih, "_IUPGO_TABLE_VALUE_CB", f)
	iupSetCallback(uintptr(ih), "VALUE_CB", tableValueCB)
}

var tableImageCB = purego.NewCallback(func(ih uintptr, lin, col int32) uintptr {
	if f, ok := loadCallback(Ihandle(ih), "_IUPGO_TABLE_IMAGE_CB").(TableImageFunc); ok {
		return cReturnStr(f(Ihandle(ih), int(lin), int(col)))
	}
	return 0
})

func setTableImageFunc(ih Ihandle, f TableImageFunc) {
	storeCallback(ih, "_IUPGO_TABLE_IMAGE_CB", f)
	iupSetCallback(uintptr(ih), "IMAGE_CB", tableImageCB)
}

var kAnyCB = purego.NewCallback(func(ih uintptr, c int32) int {
	if f, ok := loadCallback(Ihandle(ih), "_IUPGO_K_ANY").(KAnyFunc); ok {
		return f(Ihandle(ih), int(c))
	}
	return 0
})

func setKAnyFunc(ih Ihandle, f KAnyFunc) {
	storeCallback(ih, "_IUPGO_K_ANY", f)
	iupSetCallback(uintptr(ih), "K_ANY", kAnyCB)
}

var keyCB = purego.NewCallback(func(ih uintptr, c int32) int {
	name := goString(iupKeyCodeToName(c))
	if name == "" {
		return DEFAULT
	}
	if f, ok := loadCallback(Ihandle(ih), "_IUPGO_"+name).(KAnyFunc); ok {
		return f(Ihandle(ih), int(c))
	}
	return DEFAULT
})

func setKeyFunc(ih Ihandle, name string, f KAnyFunc) {
	storeCallback(ih, "_IUPGO_"+name, f)
	iupSetCallback(uintptr(ih), name, keyCB)
}

var keyPressCB = purego.NewCallback(func(ih uintptr, c, press int32) int {
	if f, ok := loadCallback(Ihandle(ih), "_IUPGO_KEYPRESS_CB").(KeyPressFunc); ok {
		return f(Ihandle(ih), int(c), int(press))
	}
	return 0
})

func setKeyPressFunc(ih Ihandle, f KeyPressFunc) {
	storeCallback(ih, "_IUPGO_KEYPRESS_CB", f)
	iupSetCallback(uintptr(ih), "KEYPRESS_CB", keyPressCB)
}

var tipsCB = purego.NewCallback(func(ih uintptr, x, y int32) int {
	if f, ok := loadCallback(Ihandle(ih), "_IUPGO_TIPS_CB").(TipsFunc); ok {
		return f(Ihandle(ih), int(x), int(y))
	}
	return 0
})

func setTipsFunc(ih Ihandle, f TipsFunc) {
	storeCallback(ih, "_IUPGO_TIPS_CB", f)
	iupSetCallback(uintptr(ih), "TIPS_CB", tipsCB)
}

var moveCB = purego.NewCallback(func(ih uintptr, x, y int32) int {
	if f, ok := loadCallback(Ihandle(ih), "_IUPGO_MOVE_CB").(MoveFunc); ok {
		return f(Ihandle(ih), int(x), int(y))
	}
	return 0
})

func setMoveFunc(ih Ihandle, f MoveFunc) {
	storeCallback(ih, "_IUPGO_MOVE_CB", f)
	iupSetCallback(uintptr(ih), "MOVE_CB", moveCB)
}

var resizeCB = purego.NewCallback(func(ih uintptr, width, height int32) int {
	if f, ok := loadCallback(Ihandle(ih), "_IUPGO_RESIZE_CB").(ResizeFunc); ok {
		return f(Ihandle(ih), int(width), int(height))
	}
	return 0
})

func setResizeFunc(ih Ihandle, f ResizeFunc) {
	storeCallback(ih, "_IUPGO_RESIZE_CB", f)
	iupSetCallback(uintptr(ih), "RESIZE_CB", resizeCB)
}

var spinCB = purego.NewCallback(func(ih uintptr, inc int32) int {
	if f, ok := loadCallback(Ihandle(ih), "_IUPGO_SPIN_CB").(SpinFunc); ok {
		return f(Ihandle(ih), int(inc))
	}
	return 0
})

func setSpinFunc(ih Ihandle, f SpinFunc) {
	storeCallback(ih, "_IUPGO_SPIN_CB", f)
	iupSetCallback(uintptr(ih), "SPIN_CB", spinCB)
}

var caretCB = purego.NewCallback(func(ih uintptr, lin, col, pos int32) int {
	if f, ok := loadCallback(Ihandle(ih), "_IUPGO_CARET_CB").(CaretFunc); ok {
		return f(Ihandle(ih), int(lin), int(col), int(pos))
	}
	return 0
})

func setCaretFunc(ih Ihandle, f CaretFunc) {
	storeCallback(ih, "_IUPGO_CARET_CB", f)
	iupSetCallback(uintptr(ih), "CARET_CB", caretCB)
}

var tabChangePosCB = purego.NewCallback(func(ih uintptr, newPos, oldPos int32) int {
	if f, ok := loadCallback(Ihandle(ih), "_IUPGO_TABCHANGEPOS_CB").(TabChangePosFunc); ok {
		return f(Ihandle(ih), int(newPos), int(oldPos))
	}
	return 0
})

func setTabChangePosFunc(ih Ihandle, f TabChangePosFunc) {
	storeCallback(ih, "_IUPGO_TABCHANGEPOS_CB", f)
	iupSetCallback(uintptr(ih), "TABCHANGEPOS_CB", tabChangePosCB)
}

var tabChangeCB = purego.NewCallback(func(ih, newTab, oldTab uintptr) int {
	if f, ok := loadCallback(Ihandle(ih), "_IUPGO_TABCHANGE_CB").(TabChangeFunc); ok {
		return f(Ihandle(ih), Ihandle(newTab), Ihandle(oldTab))
	}
	return 0
})

func setTabChangeFunc(ih Ihandle, f TabChangeFunc) {
	storeCallback(ih, "_IUPGO_TABCHANGE_CB", f)
	iupSetCallback(uintptr(ih), "TABCHANGE_CB", tabChangeCB)
}

var dblclickCB = purego.NewCallback(func(ih uintptr, item int32, text uintptr) int {
	if f, ok := loadCallback(Ihandle(ih), "_IUPGO_DBLCLICK_CB").(DblclickFunc); ok {
		return f(Ihandle(ih), int(item), goString(text))
	}
	return 0
})

func setDblclickFunc(ih Ihandle, f DblclickFunc) {
	storeCallback(ih, "_IUPGO_DBLCLICK_CB", f)
	iupSetCallback(uintptr(ih), "DBLCLICK_CB", dblclickCB)
}

var motionCB = purego.NewCallback(func(ih uintptr, x, y int32, status uintptr) int {
	if f, ok := loadCallback(Ihandle(ih), "_IUPGO_MOTION_CB").(MotionFunc); ok {
		return f(Ihandle(ih), int(x), int(y), goString(status))
	}
	return 0
})

func setMotionFunc(ih Ihandle, f MotionFunc) {
	storeCallback(ih, "_IUPGO_MOTION_CB", f)
	iupSetCallback(uintptr(ih), "MOTION_CB", motionCB)
}

var buttonCB = purego.NewCallback(func(ih uintptr, button, pressed, x, y int32, status uintptr) int {
	if f, ok := loadCallback(Ihandle(ih), "_IUPGO_BUTTON_CB").(ButtonFunc); ok {
		return f(Ihandle(ih), int(button), int(pressed), int(x), int(y), goString(status))
	}
	return 0
})

func setButtonFunc(ih Ihandle, f ButtonFunc) {
	storeCallback(ih, "_IUPGO_BUTTON_CB", f)
	iupSetCallback(uintptr(ih), "BUTTON_CB", buttonCB)
}

var dropFilesCB = purego.NewCallback(func(ih, filename uintptr, num, x, y int32) int {
	if f, ok := loadCallback(Ihandle(ih), "_IUPGO_DROPFILES_CB").(DropFilesFunc); ok {
		return f(Ihandle(ih), goString(filename), int(num), int(x), int(y))
	}
	return 0
})

func setDropFilesFunc(ih Ihandle, f DropFilesFunc) {
	storeCallback(ih, "_IUPGO_DROPFILES_CB", f)
	iupSetCallback(uintptr(ih), "DROPFILES_CB", dropFilesCB)
}

var copyDataCB = purego.NewCallback(func(ih, cmdLine uintptr, size int32) int {
	if f, ok := loadCallback(Ihandle(ih), "_IUPGO_COPYDATA_CB").(CopyDataFunc); ok {
		return f(Ihandle(ih), goString(cmdLine), int(size))
	}
	return 0
})

func setCopyDataFunc(ih Ihandle, f CopyDataFunc) {
	storeCallback(ih, "_IUPGO_COPYDATA_CB", f)
	iupSetCallback(uintptr(ih), "COPYDATA_CB", copyDataCB)
}

var paginateCB = purego.NewCallback(func(ih uintptr, width, height int32) int {
	if f, ok := loadCallback(Ihandle(ih), "_IUPGO_PAGINATE_CB").(PaginateFunc); ok {
		return f(Ihandle(ih), int(width), int(height))
	}
	return 0
})

func setPaginateFunc(ih Ihandle, f PaginateFunc) {
	storeCallback(ih, "_IUPGO_PAGINATE_CB", f)
	iupSetCallback(uintptr(ih), "PAGINATE_CB", paginateCB)
}

var printPageCB = purego.NewCallback(func(ih uintptr, page, width, height int32) int {
	if f, ok := loadCallback(Ihandle(ih), "_IUPGO_PRINTPAGE_CB").(PrintPageFunc); ok {
		return f(Ihandle(ih), int(page), int(width), int(height))
	}
	return 0
})

func setPrintPageFunc(ih Ihandle, f PrintPageFunc) {
	storeCallback(ih, "_IUPGO_PRINTPAGE_CB", f)
	iupSetCallback(uintptr(ih), "PRINTPAGE_CB", printPageCB)
}

var terminalInputCB = purego.NewCallback(func(ih, b uintptr, length int32) int {
	if f, ok := loadCallback(Ihandle(ih), "_IUPGO_TERMINAL_INPUT").(TerminalInputFunc); ok {
		out := make([]byte, int(length))
		if length > 0 {
			copy(out, unsafe.Slice((*byte)(goPtr(b)), int(length)))
		}
		return f(Ihandle(ih), out)
	}
	return 0
})

func setTerminalInputFunc(ih Ihandle, f TerminalInputFunc) {
	storeCallback(ih, "_IUPGO_TERMINAL_INPUT", f)
	iupSetCallback(uintptr(ih), "INPUT_CB", terminalInputCB)
}

var terminalOutputCB = purego.NewCallback(func(ih, b uintptr, length int32) int {
	if f, ok := loadCallback(Ihandle(ih), "_IUPGO_TERMINAL_OUTPUT").(TerminalOutputFunc); ok {
		out := make([]byte, int(length))
		if length > 0 {
			copy(out, unsafe.Slice((*byte)(goPtr(b)), int(length)))
		}
		return f(Ihandle(ih), out)
	}
	return 0
})

func setTerminalOutputFunc(ih Ihandle, f TerminalOutputFunc) {
	storeCallback(ih, "_IUPGO_TERMINAL_OUTPUT", f)
	iupSetCallback(uintptr(ih), "OUTPUT_CB", terminalOutputCB)
}

var terminalTitleChangedCB = purego.NewCallback(func(ih, title uintptr) int {
	if f, ok := loadCallback(Ihandle(ih), "_IUPGO_TITLECHANGED_CB").(TerminalTitleChangedFunc); ok {
		return f(Ihandle(ih), goString(title))
	}
	return 0
})

func setTerminalTitleChangedFunc(ih Ihandle, f TerminalTitleChangedFunc) {
	storeCallback(ih, "_IUPGO_TITLECHANGED_CB", f)
	iupSetCallback(uintptr(ih), "TITLECHANGED_CB", terminalTitleChangedCB)
}

func setTerminalBellFunc(ih Ihandle, f TerminalBellFunc) {
	setIhIntFunc(ih, "BELL_CB", (func(Ihandle) int)(f))
}

var terminalSizeCB = purego.NewCallback(func(ih uintptr, cols, lines int32) int {
	if f, ok := loadCallback(Ihandle(ih), "_IUPGO_TERMINAL_SIZE").(TerminalSizeFunc); ok {
		return f(Ihandle(ih), int(cols), int(lines))
	}
	return 0
})

func setTerminalSizeFunc(ih Ihandle, f TerminalSizeFunc) {
	storeCallback(ih, "_IUPGO_TERMINAL_SIZE", f)
	iupSetCallback(uintptr(ih), "TERMSIZE_CB", terminalSizeCB)
}

var terminalExecExitCB = purego.NewCallback(func(ih uintptr, status int32) int {
	if f, ok := loadCallback(Ihandle(ih), "_IUPGO_EXECEXIT_CB").(TerminalExecExitFunc); ok {
		return f(Ihandle(ih), int(status))
	}
	return 0
})

func setTerminalExecExitFunc(ih Ihandle, f TerminalExecExitFunc) {
	storeCallback(ih, "_IUPGO_EXECEXIT_CB", f)
	iupSetCallback(uintptr(ih), "EXECEXIT_CB", terminalExecExitCB)
}

var terminalCommandExitCB = purego.NewCallback(func(ih uintptr, status int32) int {
	if f, ok := loadCallback(Ihandle(ih), "_IUPGO_COMMANDEXIT_CB").(TerminalCommandExitFunc); ok {
		return f(Ihandle(ih), int(status))
	}
	return 0
})

func setTerminalCommandExitFunc(ih Ihandle, f TerminalCommandExitFunc) {
	storeCallback(ih, "_IUPGO_COMMANDEXIT_CB", f)
	iupSetCallback(uintptr(ih), "COMMANDEXIT_CB", terminalCommandExitCB)
}

var terminalDirChangedCB = purego.NewCallback(func(ih, path uintptr) int {
	if f, ok := loadCallback(Ihandle(ih), "_IUPGO_DIRCHANGED_CB").(TerminalDirChangedFunc); ok {
		return f(Ihandle(ih), goString(path))
	}
	return 0
})

func setTerminalDirChangedFunc(ih Ihandle, f TerminalDirChangedFunc) {
	storeCallback(ih, "_IUPGO_DIRCHANGED_CB", f)
	iupSetCallback(uintptr(ih), "DIRCHANGED_CB", terminalDirChangedCB)
}

var textInputCB = purego.NewCallback(func(ih, text uintptr) int {
	if f, ok := loadCallback(Ihandle(ih), "_IUPGO_TEXTINPUT").(TextInputFunc); ok {
		return f(Ihandle(ih), goString(text))
	}
	return 0
})

func setTextInputFunc(ih Ihandle, f TextInputFunc) {
	storeCallback(ih, "_IUPGO_TEXTINPUT", f)
	iupSetCallback(uintptr(ih), "TEXTINPUT_CB", textInputCB)
}

var wheelCB = sync.OnceValue(func() uintptr {
	return newFloatCallback(func(ih uintptr, delta float32, x, y int32, status uintptr) int {
		if f, ok := loadCallback(Ihandle(ih), "_IUPGO_WHEEL_CB").(WheelFunc); ok {
			return f(Ihandle(ih), float64(delta), int(x), int(y), goString(status))
		}
		return 0
	})
})

func setWheelFunc(ih Ihandle, f WheelFunc) {
	storeCallback(ih, "_IUPGO_WHEEL_CB", f)
	iupSetCallback(uintptr(ih), "WHEEL_CB", wheelCB())
}

var hwheelCB = sync.OnceValue(func() uintptr {
	return newFloatCallback(func(ih uintptr, delta float32, x, y int32, status uintptr) int {
		if f, ok := loadCallback(Ihandle(ih), "_IUPGO_HWHEEL_CB").(WheelFunc); ok {
			return f(Ihandle(ih), float64(delta), int(x), int(y), goString(status))
		}
		return 0
	})
})

func setHWheelFunc(ih Ihandle, f WheelFunc) {
	storeCallback(ih, "_IUPGO_HWHEEL_CB", f)
	iupSetCallback(uintptr(ih), "HWHEEL_CB", hwheelCB())
}

var scrollCB = sync.OnceValue(func() uintptr {
	return newFloatCallback(func(ih uintptr, op int32, posx, posy float32) int {
		if f, ok := loadCallback(Ihandle(ih), "_IUPGO_SCROLL_CB").(ScrollFunc); ok {
			return f(Ihandle(ih), int(op), float64(posx), float64(posy))
		}
		return 0
	})
})

func setScrollFunc(ih Ihandle, f ScrollFunc) {
	storeCallback(ih, "_IUPGO_SCROLL_CB", f)
	iupSetCallback(uintptr(ih), "SCROLL_CB", scrollCB())
}

var listActionCB = purego.NewCallback(func(ih, text uintptr, item, state int32) int {
	if f, ok := loadCallback(Ihandle(ih), "_IUPGO_LIST_ACTION").(ListActionFunc); ok {
		return f(Ihandle(ih), goString(text), int(item), int(state))
	}
	return 0
})

func setListActionFunc(ih Ihandle, f ListActionFunc) {
	storeCallback(ih, "_IUPGO_LIST_ACTION", f)
	iupSetCallback(uintptr(ih), "ACTION", listActionCB)
}

var textActionCB = purego.NewCallback(func(ih uintptr, c int32, newValue uintptr) int {
	if f, ok := loadCallback(Ihandle(ih), "_IUPGO_TEXT_ACTION").(TextActionFunc); ok {
		return f(Ihandle(ih), int(c), goString(newValue))
	}
	return 0
})

func setTextActionFunc(ih Ihandle, f TextActionFunc) {
	storeCallback(ih, "_IUPGO_TEXT_ACTION", f)
	iupSetCallback(uintptr(ih), "ACTION", textActionCB)
}

var toggleActionCB = purego.NewCallback(func(ih uintptr, state int32) int {
	if f, ok := loadCallback(Ihandle(ih), "_IUPGO_TOGGLE_ACTION").(ToggleActionFunc); ok {
		return f(Ihandle(ih), int(state))
	}
	return 0
})

func setToggleActionFunc(ih Ihandle, f ToggleActionFunc) {
	storeCallback(ih, "_IUPGO_TOGGLE_ACTION", f)
	iupSetCallback(uintptr(ih), "ACTION", toggleActionCB)
}

var linkActionCB = purego.NewCallback(func(ih, url uintptr) int {
	if f, ok := loadCallback(Ihandle(ih), "_IUPGO_LINK_ACTION").(LinkActionFunc); ok {
		return f(Ihandle(ih), goString(url))
	}
	return 0
})

func setLinkActionFunc(ih Ihandle, f LinkActionFunc) {
	storeCallback(ih, "_IUPGO_LINK_ACTION", f)
	iupSetCallback(uintptr(ih), "ACTION", linkActionCB)
}

var dropDownCB = purego.NewCallback(func(ih uintptr, state int32) int {
	if f, ok := loadCallback(Ihandle(ih), "_IUPGO_DROPDOWN_CB").(DropDownFunc); ok {
		return f(Ihandle(ih), int(state))
	}
	return 0
})

func setDropDownFunc(ih Ihandle, f DropDownFunc) {
	storeCallback(ih, "_IUPGO_DROPDOWN_CB", f)
	iupSetCallback(uintptr(ih), "DROPDOWN_CB", dropDownCB)
}

var multiselectCB = purego.NewCallback(func(ih, text uintptr) int {
	if f, ok := loadCallback(Ihandle(ih), "_IUPGO_MULTISELECT_CB").(MultiselectFunc); ok {
		return f(Ihandle(ih), goString(text))
	}
	return 0
})

func setMultiselectFunc(ih Ihandle, f MultiselectFunc) {
	storeCallback(ih, "_IUPGO_MULTISELECT_CB", f)
	iupSetCallback(uintptr(ih), "MULTISELECT_CB", multiselectCB)
}

var editCB = purego.NewCallback(func(ih uintptr, item int32, text uintptr) int {
	if f, ok := loadCallback(Ihandle(ih), "_IUPGO_EDIT_CB").(EditFunc); ok {
		return f(Ihandle(ih), int(item), goString(text))
	}
	return 0
})

func setEditFunc(ih Ihandle, f EditFunc) {
	storeCallback(ih, "_IUPGO_EDIT_CB", f)
	iupSetCallback(uintptr(ih), "EDIT_CB", editCB)
}

var detachedCB = purego.NewCallback(func(ih, newParent uintptr, x, y int32) int {
	if f, ok := loadCallback(Ihandle(ih), "_IUPGO_DETACHED_CB").(DetachedFunc); ok {
		return f(Ihandle(ih), Ihandle(newParent), int(x), int(y))
	}
	return 0
})

func setDetachedFunc(ih Ihandle, f DetachedFunc) {
	storeCallback(ih, "_IUPGO_DETACHED_CB", f)
	iupSetCallback(uintptr(ih), "DETACHED_CB", detachedCB)
}

var selectionCB = purego.NewCallback(func(ih uintptr, id, status int32) int {
	if f, ok := loadCallback(Ihandle(ih), "_IUPGO_SELECTION_CB").(SelectionFunc); ok {
		return f(Ihandle(ih), int(id), int(status))
	}
	return 0
})

func setSelectionFunc(ih Ihandle, f SelectionFunc) {
	storeCallback(ih, "_IUPGO_SELECTION_CB", f)
	iupSetCallback(uintptr(ih), "SELECTION_CB", selectionCB)
}

var multiSelectionCB = purego.NewCallback(func(ih, ids uintptr, n int32) int {
	if f, ok := loadCallback(Ihandle(ih), "_IUPGO_MULTISELECTION_CB").(MultiSelectionFunc); ok {
		cints := unsafe.Slice((*int32)(goPtr(ids)), int(n))
		goIds := make([]int, n)
		for i, v := range cints {
			goIds[i] = int(v)
		}
		return f(Ihandle(ih), goIds, int(n))
	}
	return 0
})

func setMultiSelectionFunc(ih Ihandle, f MultiSelectionFunc) {
	storeCallback(ih, "_IUPGO_MULTISELECTION_CB", f)
	iupSetCallback(uintptr(ih), "MULTISELECTION_CB", multiSelectionCB)
}

var branchOpenCB = purego.NewCallback(func(ih uintptr, id int32) int {
	if f, ok := loadCallback(Ihandle(ih), "_IUPGO_BRANCHOPEN_CB").(BranchOpenFunc); ok {
		return f(Ihandle(ih), int(id))
	}
	return 0
})

func setBranchOpenFunc(ih Ihandle, f BranchOpenFunc) {
	storeCallback(ih, "_IUPGO_BRANCHOPEN_CB", f)
	iupSetCallback(uintptr(ih), "BRANCHOPEN_CB", branchOpenCB)
}

var branchCloseCB = purego.NewCallback(func(ih uintptr, id int32) int {
	if f, ok := loadCallback(Ihandle(ih), "_IUPGO_BRANCHCLOSE_CB").(BranchCloseFunc); ok {
		return f(Ihandle(ih), int(id))
	}
	return 0
})

func setBranchCloseFunc(ih Ihandle, f BranchCloseFunc) {
	storeCallback(ih, "_IUPGO_BRANCHCLOSE_CB", f)
	iupSetCallback(uintptr(ih), "BRANCHCLOSE_CB", branchCloseCB)
}

var executeLeafCB = purego.NewCallback(func(ih uintptr, id int32) int {
	if f, ok := loadCallback(Ihandle(ih), "_IUPGO_EXECUTELEAF_CB").(ExecuteLeafFunc); ok {
		return f(Ihandle(ih), int(id))
	}
	return 0
})

func setExecuteLeafFunc(ih Ihandle, f ExecuteLeafFunc) {
	storeCallback(ih, "_IUPGO_EXECUTELEAF_CB", f)
	iupSetCallback(uintptr(ih), "EXECUTELEAF_CB", executeLeafCB)
}

var executeBranchCB = purego.NewCallback(func(ih uintptr, id int32) int {
	if f, ok := loadCallback(Ihandle(ih), "_IUPGO_EXECUTEBRANCH_CB").(ExecuteBranchFunc); ok {
		return f(Ihandle(ih), int(id))
	}
	return 0
})

func setExecuteBranchFunc(ih Ihandle, f ExecuteBranchFunc) {
	storeCallback(ih, "_IUPGO_EXECUTEBRANCH_CB", f)
	iupSetCallback(uintptr(ih), "EXECUTEBRANCH_CB", executeBranchCB)
}

var showRenameCB = purego.NewCallback(func(ih uintptr, id int32) int {
	if f, ok := loadCallback(Ihandle(ih), "_IUPGO_SHOWRENAME_CB").(ShowRenameFunc); ok {
		return f(Ihandle(ih), int(id))
	}
	return 0
})

func setShowRenameFunc(ih Ihandle, f ShowRenameFunc) {
	storeCallback(ih, "_IUPGO_SHOWRENAME_CB", f)
	iupSetCallback(uintptr(ih), "SHOWRENAME_CB", showRenameCB)
}

var renameCB = purego.NewCallback(func(ih uintptr, id int32, title uintptr) int {
	if f, ok := loadCallback(Ihandle(ih), "_IUPGO_RENAME_CB").(RenameFunc); ok {
		return f(Ihandle(ih), int(id), goString(title))
	}
	return 0
})

func setRenameFunc(ih Ihandle, f RenameFunc) {
	storeCallback(ih, "_IUPGO_RENAME_CB", f)
	iupSetCallback(uintptr(ih), "RENAME_CB", renameCB)
}

var nodeRemovedCB = purego.NewCallback(func(ih, userData uintptr) int {
	if f, ok := loadCallback(Ihandle(ih), "_IUPGO_NODEREMOVED_CB").(NodeRemovedFunc); ok {
		return f(Ihandle(ih), userData)
	}
	return 0
})

func setNodeRemovedFunc(ih Ihandle, f NodeRemovedFunc) {
	storeCallback(ih, "_IUPGO_NODEREMOVED_CB", f)
	iupSetCallback(uintptr(ih), "NODEREMOVED_CB", nodeRemovedCB)
}

var dragDropCB = purego.NewCallback(func(ih uintptr, dragId, dropId, isShift, isControl int32) int {
	if f, ok := loadCallback(Ihandle(ih), "_IUPGO_DRAGDROP_CB").(DragDropFunc); ok {
		return f(Ihandle(ih), int(dragId), int(dropId), int(isShift), int(isControl))
	}
	return 0
})

func setDragDropFunc(ih Ihandle, f DragDropFunc) {
	storeCallback(ih, "_IUPGO_DRAGDROP_CB", f)
	iupSetCallback(uintptr(ih), "DRAGDROP_CB", dragDropCB)
}

var dragBeginCB = purego.NewCallback(func(ih uintptr, x, y int32) int {
	if f, ok := loadCallback(Ihandle(ih), "_IUPGO_DRAGBEGIN_CB").(DragBeginFunc); ok {
		return f(Ihandle(ih), int(x), int(y))
	}
	return 0
})

func setDragBeginFunc(ih Ihandle, f DragBeginFunc) {
	storeCallback(ih, "_IUPGO_DRAGBEGIN_CB", f)
	iupSetCallback(uintptr(ih), "DRAGBEGIN_CB", dragBeginCB)
}

var dragDataSizeCB = purego.NewCallback(func(ih, dragType uintptr) int {
	if f, ok := loadCallback(Ihandle(ih), "_IUPGO_DRAGDATASIZE_CB").(DragDataSizeFunc); ok {
		return f(Ihandle(ih), goString(dragType))
	}
	return 0
})

func setDragDataSizeFunc(ih Ihandle, f DragDataSizeFunc) {
	storeCallback(ih, "_IUPGO_DRAGDATASIZE_CB", f)
	iupSetCallback(uintptr(ih), "DRAGDATASIZE_CB", dragDataSizeCB)
}

var dragDataCB = purego.NewCallback(func(ih, dragType, data uintptr, size int32) int {
	if f, ok := loadCallback(Ihandle(ih), "_IUPGO_DRAGDATA_CB").(DragDataFunc); ok {
		return f(Ihandle(ih), goString(dragType), goPtr(data), int(size))
	}
	return 0
})

func setDragDataFunc(ih Ihandle, f DragDataFunc) {
	storeCallback(ih, "_IUPGO_DRAGDATA_CB", f)
	iupSetCallback(uintptr(ih), "DRAGDATA_CB", dragDataCB)
}

var dragEndCB = purego.NewCallback(func(ih uintptr, action int32) int {
	if f, ok := loadCallback(Ihandle(ih), "_IUPGO_DRAGEND_CB").(DragEndFunc); ok {
		return f(Ihandle(ih), int(action))
	}
	return 0
})

func setDragEndFunc(ih Ihandle, f DragEndFunc) {
	storeCallback(ih, "_IUPGO_DRAGEND_CB", f)
	iupSetCallback(uintptr(ih), "DRAGEND_CB", dragEndCB)
}

var dropDataCB = purego.NewCallback(func(ih, dragType, data uintptr, size, x, y int32) int {
	if f, ok := loadCallback(Ihandle(ih), "_IUPGO_DROPDATA_CB").(DropDataFunc); ok {
		return f(Ihandle(ih), goString(dragType), goPtr(data), int(size), int(x), int(y))
	}
	return 0
})

func setDropDataFunc(ih Ihandle, f DropDataFunc) {
	storeCallback(ih, "_IUPGO_DROPDATA_CB", f)
	iupSetCallback(uintptr(ih), "DROPDATA_CB", dropDataCB)
}

func intSlice(p uintptr, n int32) []int {
	if p == 0 || n <= 0 {
		return nil
	}
	src := unsafe.Slice((*int32)(goPtr(p)), int(n))
	out := make([]int, n)
	for i, v := range src {
		out[i] = int(v)
	}
	return out
}

var cellCB = purego.NewCallback(func(ih uintptr, cell int32) uintptr {
	if f, ok := loadCallback(Ihandle(ih), "_IUPGO_CELL_CB").(CellFunc); ok {
		return cReturnStr(f(Ihandle(ih), int(cell)))
	}
	return 0
})

func setCellFunc(ih Ihandle, f CellFunc) {
	storeCallback(ih, "_IUPGO_CELL_CB", f)
	iupSetCallback(uintptr(ih), "CELL_CB", cellCB)
}

var extendedCB = purego.NewCallback(func(ih uintptr, cell int32) int {
	if f, ok := loadCallback(Ihandle(ih), "_IUPGO_EXTENDED_CB").(ExtendedFunc); ok {
		return f(Ihandle(ih), int(cell))
	}
	return 0
})

func setExtendedFunc(ih Ihandle, f ExtendedFunc) {
	storeCallback(ih, "_IUPGO_EXTENDED_CB", f)
	iupSetCallback(uintptr(ih), "EXTENDED_CB", extendedCB)
}

var changeCB = purego.NewCallback(func(ih uintptr, r, g, b uint8) int {
	if f, ok := loadCallback(Ihandle(ih), "_IUPGO_CHANGE_CB").(ChangeFunc); ok {
		return f(Ihandle(ih), r, g, b)
	}
	return 0
})

func setChangeFunc(ih Ihandle, f ChangeFunc) {
	storeCallback(ih, "_IUPGO_CHANGE_CB", f)
	iupSetCallback(uintptr(ih), "CHANGE_CB", changeCB)
}

var dragCB = purego.NewCallback(func(ih uintptr, r, g, b uint8) int {
	if f, ok := loadCallback(Ihandle(ih), "_IUPGO_DRAG_CB").(DragFunc); ok {
		return f(Ihandle(ih), r, g, b)
	}
	return 0
})

func setDragFunc(ih Ihandle, f DragFunc) {
	storeCallback(ih, "_IUPGO_DRAG_CB", f)
	iupSetCallback(uintptr(ih), "DRAG_CB", dragCB)
}

var dropMotionCB = purego.NewCallback(func(ih uintptr, x, y int32, status uintptr) int {
	if f, ok := loadCallback(Ihandle(ih), "_IUPGO_DROPMOTION_CB").(DropMotionFunc); ok {
		return f(Ihandle(ih), int(x), int(y), goString(status))
	}
	return 0
})

func setDropMotionFunc(ih Ihandle, f DropMotionFunc) {
	storeCallback(ih, "_IUPGO_DROPMOTION_CB", f)
	iupSetCallback(uintptr(ih), "DROPMOTION_CB", dropMotionCB)
}

var dropShowCB = purego.NewCallback(func(ih uintptr, state int32) int {
	if f, ok := loadCallback(Ihandle(ih), "_IUPGO_DROPSHOW_CB").(DropShowFunc); ok {
		return f(Ihandle(ih), int(state))
	}
	return 0
})

func setDropShowFunc(ih Ihandle, f DropShowFunc) {
	storeCallback(ih, "_IUPGO_DROPSHOW_CB", f)
	iupSetCallback(uintptr(ih), "DROPSHOW_CB", dropShowCB)
}

var extraButtonCB = purego.NewCallback(func(ih uintptr, button, pressed int32) int {
	if f, ok := loadCallback(Ihandle(ih), "_IUPGO_EXTRABUTTON_CB").(ExtraButtonFunc); ok {
		return f(Ihandle(ih), int(button), int(pressed))
	}
	return 0
})

func setExtraButtonFunc(ih Ihandle, f ExtraButtonFunc) {
	storeCallback(ih, "_IUPGO_EXTRABUTTON_CB", f)
	iupSetCallback(uintptr(ih), "EXTRABUTTON_CB", extraButtonCB)
}

var fileCB = purego.NewCallback(func(ih, filename, status uintptr) int {
	if f, ok := loadCallback(Ihandle(ih), "_IUPGO_FILE_CB").(FileFunc); ok {
		return f(Ihandle(ih), goString(filename), goString(status))
	}
	return 0
})

func setFileFunc(ih Ihandle, f FileFunc) {
	storeCallback(ih, "_IUPGO_FILE_CB", f)
	iupSetCallback(uintptr(ih), "FILE_CB", fileCB)
}

var focusCB = purego.NewCallback(func(ih uintptr, c int32) int {
	if f, ok := loadCallback(Ihandle(ih), "_IUPGO_FOCUS_CB").(FocusFunc); ok {
		return f(Ihandle(ih), int(c))
	}
	return 0
})

func setFocusFunc(ih Ihandle, f FocusFunc) {
	storeCallback(ih, "_IUPGO_FOCUS_CB", f)
	iupSetCallback(uintptr(ih), "FOCUS_CB", focusCB)
}

var keyboardGrabCB = sync.OnceValue(func() uintptr {
	return purego.NewCallback(func(ih uintptr, granted int32) int {
		if f, ok := loadCallback(Ihandle(ih), "_IUPGO_KEYBOARDGRAB_CB").(KeyboardGrabFunc); ok {
			return f(Ihandle(ih), int(granted))
		}
		return 0
	})
})

func setKeyboardGrabFunc(ih Ihandle, f KeyboardGrabFunc) {
	storeCallback(ih, "_IUPGO_KEYBOARDGRAB_CB", f)
	iupSetCallback(uintptr(ih), "KEYBOARDGRAB_CB", keyboardGrabCB())
}

var pointerGrabCB = sync.OnceValue(func() uintptr {
	return purego.NewCallback(func(ih, mode uintptr) int {
		if f, ok := loadCallback(Ihandle(ih), "_IUPGO_POINTERGRAB_CB").(PointerGrabFunc); ok {
			return f(Ihandle(ih), goString(mode))
		}
		return 0
	})
})

func setPointerGrabFunc(ih Ihandle, f PointerGrabFunc) {
	storeCallback(ih, "_IUPGO_POINTERGRAB_CB", f)
	iupSetCallback(uintptr(ih), "POINTERGRAB_CB", pointerGrabCB())
}

var relMotionCB = sync.OnceValue(func() uintptr {
	return newFloatCallback(func(ih uintptr, dx, dy float64, status uintptr) int {
		if f, ok := loadCallback(Ihandle(ih), "_IUPGO_RELMOTION_CB").(RelMotionFunc); ok {
			return f(Ihandle(ih), dx, dy, goString(status))
		}
		return 0
	})
})

func setRelMotionFunc(ih Ihandle, f RelMotionFunc) {
	storeCallback(ih, "_IUPGO_RELMOTION_CB", f)
	iupSetCallback(uintptr(ih), "RELMOTION_CB", relMotionCB())
}

var gestureCB = sync.OnceValue(func() uintptr {
	return newFloatCallback(func(ih uintptr, gesture, state, x, y int32, v1, v2 float64) int {
		if f, ok := loadCallback(Ihandle(ih), "_IUPGO_GESTURE_CB").(GestureFunc); ok {
			return f(Ihandle(ih), int(gesture), int(state), int(x), int(y), v1, v2)
		}
		return 0
	})
})

func setGestureFunc(ih Ihandle, f GestureFunc) {
	storeCallback(ih, "_IUPGO_GESTURE_CB", f)
	iupSetCallback(uintptr(ih), "GESTURE_CB", gestureCB())
}

var maskFailCB = purego.NewCallback(func(ih, newValue uintptr) int {
	if f, ok := loadCallback(Ihandle(ih), "_IUPGO_MASKFAIL_CB").(MaskFailFunc); ok {
		return f(Ihandle(ih), goString(newValue))
	}
	return 0
})

func setMaskFailFunc(ih Ihandle, f MaskFailFunc) {
	storeCallback(ih, "_IUPGO_MASKFAIL_CB", f)
	iupSetCallback(uintptr(ih), "MASKFAIL_CB", maskFailCB)
}

var multiTouchCB = purego.NewCallback(func(ih uintptr, count int32, pid, px, py, pstate uintptr) int {
	if f, ok := loadCallback(Ihandle(ih), "_IUPGO_MULTITOUCH_CB").(MultiTouchFunc); ok {
		return f(Ihandle(ih), int(count), intSlice(pid, count), intSlice(px, count), intSlice(py, count), intSlice(pstate, count))
	}
	return 0
})

func setMultiTouchFunc(ih Ihandle, f MultiTouchFunc) {
	storeCallback(ih, "_IUPGO_MULTITOUCH_CB", f)
	iupSetCallback(uintptr(ih), "MULTITOUCH_CB", multiTouchCB)
}

var multiUnselectionCB = purego.NewCallback(func(ih, ids uintptr, n int32) int {
	if f, ok := loadCallback(Ihandle(ih), "_IUPGO_MULTIUNSELECTION_CB").(MultiUnselectionFunc); ok {
		return f(Ihandle(ih), intSlice(ids, n), int(n))
	}
	return 0
})

func setMultiUnselectionFunc(ih Ihandle, f MultiUnselectionFunc) {
	storeCallback(ih, "_IUPGO_MULTIUNSELECTION_CB", f)
	iupSetCallback(uintptr(ih), "MULTIUNSELECTION_CB", multiUnselectionCB)
}

var notifyCB = purego.NewCallback(func(ih uintptr, actionId int32) int {
	if f, ok := loadCallback(Ihandle(ih), "_IUPGO_NOTIFY_CB").(NotifyFunc); ok {
		return f(Ihandle(ih), int(actionId))
	}
	return 0
})

func setNotifyFunc(ih Ihandle, f NotifyFunc) {
	storeCallback(ih, "_IUPGO_NOTIFY_CB", f)
	iupSetCallback(uintptr(ih), "NOTIFY_CB", notifyCB)
}

var notifyDismissCB = purego.NewCallback(func(ih uintptr, reason int32) int {
	if f, ok := loadCallback(Ihandle(ih), "_IUPGO_DISMISS_CB").(NotifyDismissFunc); ok {
		return f(Ihandle(ih), int(reason))
	}
	return 0
})

func setNotifyDismissFunc(ih Ihandle, f NotifyDismissFunc) {
	storeCallback(ih, "_IUPGO_DISMISS_CB", f)
	iupSetCallback(uintptr(ih), "DISMISS_CB", notifyDismissCB)
}

var locationCB = sync.OnceValue(func() uintptr {
	return newFloatCallback(func(ih uintptr, latitude, longitude float64) int {
		if f, ok := loadCallback(Ihandle(ih), "_IUPGO_LOCATION_CB").(LocationFunc); ok {
			return f(Ihandle(ih), latitude, longitude)
		}
		return 0
	})
})

func setLocationFunc(ih Ihandle, f LocationFunc) {
	storeCallback(ih, "_IUPGO_LOCATION_CB", f)
	iupSetCallback(uintptr(ih), "LOCATION_CB", locationCB())
}

var sensorCB = sync.OnceValue(func() uintptr {
	return newFloatCallback(func(ih uintptr, x, y, z float64) int {
		if f, ok := loadCallback(Ihandle(ih), "_IUPGO_SENSOR_CB").(SensorFunc); ok {
			return f(Ihandle(ih), x, y, z)
		}
		return 0
	})
})

func setSensorFunc(ih Ihandle, f SensorFunc) {
	storeCallback(ih, "_IUPGO_SENSOR_CB", f)
	iupSetCallback(uintptr(ih), "SENSOR_CB", sensorCB())
}

var secretCB = purego.NewCallback(func(ih, request, status, data uintptr, size int32) int {
	if f, ok := loadCallback(Ihandle(ih), "_IUPGO_SECRET_CB").(SecretFunc); ok {
		var b []byte
		if data != 0 {
			b = unsafe.Slice((*byte)(goPtr(data)), int(size))
		}
		return f(Ihandle(ih), goString(request), goString(status), b)
	}
	return 0
})

func setSecretFunc(ih Ihandle, f SecretFunc) {
	storeCallback(ih, "_IUPGO_SECRET_CB", f)
	iupSetCallback(uintptr(ih), "SECRET_CB", secretCB)
}

var permissionCB = purego.NewCallback(func(ih uintptr, granted int32) int {
	if f, ok := loadCallback(Ihandle(ih), "_IUPGO_PERMISSION_CB").(PermissionFunc); ok {
		return f(Ihandle(ih), int(granted))
	}
	return 0
})

func setPermissionFunc(ih Ihandle, f PermissionFunc) {
	storeCallback(ih, "_IUPGO_PERMISSION_CB", f)
	iupSetCallback(uintptr(ih), "PERMISSION_CB", permissionCB)
}

var openCloseCB = purego.NewCallback(func(ih uintptr, state int32) int {
	if f, ok := loadCallback(Ihandle(ih), "_IUPGO_OPENCLOSE_CB").(OpenCloseFunc); ok {
		return f(Ihandle(ih), int(state))
	}
	return 0
})

func setOpenCloseFunc(ih Ihandle, f OpenCloseFunc) {
	storeCallback(ih, "_IUPGO_OPENCLOSE_CB", f)
	iupSetCallback(uintptr(ih), "OPENCLOSE_CB", openCloseCB)
}

var paramCB = purego.NewCallback(func(ih uintptr, paramIndex int32, userData uintptr) int {
	if f, ok := loadCallback(Ihandle(ih), "_IUPGO_PARAM_CB").(ParamFunc); ok {
		return f(Ihandle(ih), int(paramIndex))
	}
	return 1
})

func setParamFunc(ih Ihandle, f ParamFunc) {
	storeCallback(ih, "_IUPGO_PARAM_CB", f)
	iupSetCallback(uintptr(ih), "PARAM_CB", paramCB)
}

var reorderCB = purego.NewCallback(func(ih uintptr, oldPos, newPos int32) int {
	if f, ok := loadCallback(Ihandle(ih), "_IUPGO_REORDER_CB").(ReorderFunc); ok {
		return f(Ihandle(ih), int(oldPos), int(newPos))
	}
	return 0
})

func setReorderFunc(ih Ihandle, f ReorderFunc) {
	storeCallback(ih, "_IUPGO_REORDER_CB", f)
	iupSetCallback(uintptr(ih), "REORDER_CB", reorderCB)
}

var restoredCB = purego.NewCallback(func(ih, oldParent uintptr, x, y int32) int {
	if f, ok := loadCallback(Ihandle(ih), "_IUPGO_RESTORED_CB").(RestoredFunc); ok {
		return f(Ihandle(ih), Ihandle(oldParent), int(x), int(y))
	}
	return 0
})

func setRestoredFunc(ih Ihandle, f RestoredFunc) {
	storeCallback(ih, "_IUPGO_RESTORED_CB", f)
	iupSetCallback(uintptr(ih), "RESTORED_CB", restoredCB)
}

var rightClickCB = purego.NewCallback(func(ih uintptr, pos int32) int {
	if f, ok := loadCallback(Ihandle(ih), "_IUPGO_RIGHTCLICK_CB").(RightClickFunc); ok {
		return f(Ihandle(ih), int(pos))
	}
	return 0
})

func setRightClickFunc(ih Ihandle, f RightClickFunc) {
	storeCallback(ih, "_IUPGO_RIGHTCLICK_CB", f)
	iupSetCallback(uintptr(ih), "RIGHTCLICK_CB", rightClickCB)
}

var selectCB = purego.NewCallback(func(ih uintptr, cell, typ int32) int {
	if f, ok := loadCallback(Ihandle(ih), "_IUPGO_SELECT_CB").(SelectFunc); ok {
		return f(Ihandle(ih), int(cell), int(typ))
	}
	return 0
})

func setSelectFunc(ih Ihandle, f SelectFunc) {
	storeCallback(ih, "_IUPGO_SELECT_CB", f)
	iupSetCallback(uintptr(ih), "SELECT_CB", selectCB)
}

var showCB = purego.NewCallback(func(ih uintptr, state int32) int {
	if f, ok := loadCallback(Ihandle(ih), "_IUPGO_SHOW_CB").(ShowFunc); ok {
		return f(Ihandle(ih), int(state))
	}
	return 0
})

func setShowFunc(ih Ihandle, f ShowFunc) {
	storeCallback(ih, "_IUPGO_SHOW_CB", f)
	iupSetCallback(uintptr(ih), "SHOW_CB", showCB)
}

var switchCB = purego.NewCallback(func(ih uintptr, primCell, secCell int32) int {
	if f, ok := loadCallback(Ihandle(ih), "_IUPGO_SWITCH_CB").(SwitchFunc); ok {
		return f(Ihandle(ih), int(primCell), int(secCell))
	}
	return 0
})

func setSwitchFunc(ih Ihandle, f SwitchFunc) {
	storeCallback(ih, "_IUPGO_SWITCH_CB", f)
	iupSetCallback(uintptr(ih), "SWITCH_CB", switchCB)
}

var tabCloseCB = purego.NewCallback(func(ih uintptr, pos int32) int {
	if f, ok := loadCallback(Ihandle(ih), "_IUPGO_TABCLOSE_CB").(TabCloseFunc); ok {
		return f(Ihandle(ih), int(pos))
	}
	return 0
})

func setTabCloseFunc(ih Ihandle, f TabCloseFunc) {
	storeCallback(ih, "_IUPGO_TABCLOSE_CB", f)
	iupSetCallback(uintptr(ih), "TABCLOSE_CB", tabCloseCB)
}

var tableEditChangedCB = purego.NewCallback(func(ih uintptr, lin, col int32, update uintptr) int {
	if f, ok := loadCallback(Ihandle(ih), "_IUPGO_EDITCHANGED_CB").(TableEditChangedFunc); ok {
		return f(Ihandle(ih), int(lin), int(col), goString(update))
	}
	return 0
})

func setTableEditChangedFunc(ih Ihandle, f TableEditChangedFunc) {
	storeCallback(ih, "_IUPGO_EDITCHANGED_CB", f)
	iupSetCallback(uintptr(ih), "EDITCHANGED_CB", tableEditChangedCB)
}

var tableRightClickCB = purego.NewCallback(func(ih uintptr, lin, col int32) int {
	if f, ok := loadCallback(Ihandle(ih), "_IUPGO_RIGHTCLICK_CB").(TableRightClickFunc); ok {
		return f(Ihandle(ih), int(lin), int(col))
	}
	return 0
})

func setTableRightClickFunc(ih Ihandle, f TableRightClickFunc) {
	storeCallback(ih, "_IUPGO_RIGHTCLICK_CB", f)
	iupSetCallback(uintptr(ih), "RIGHTCLICK_CB", tableRightClickCB)
}

var terminalRightClickCB = purego.NewCallback(func(ih uintptr, lin, col int32) int {
	if f, ok := loadCallback(Ihandle(ih), "_IUPGO_RIGHTCLICK_CB").(TerminalRightClickFunc); ok {
		return f(Ihandle(ih), int(lin), int(col))
	}
	return 0
})

func setTerminalRightClickFunc(ih Ihandle, f TerminalRightClickFunc) {
	storeCallback(ih, "_IUPGO_RIGHTCLICK_CB", f)
	iupSetCallback(uintptr(ih), "RIGHTCLICK_CB", terminalRightClickCB)
}

var cellSelectionCB = purego.NewCallback(func(ih uintptr, lin1, col1, lin2, col2 int32) int {
	if f, ok := loadCallback(Ihandle(ih), "_IUPGO_CELLSELECTION_CB").(CellSelectionFunc); ok {
		return f(Ihandle(ih), int(lin1), int(col1), int(lin2), int(col2))
	}
	return 0
})

func setCellSelectionFunc(ih Ihandle, f CellSelectionFunc) {
	storeCallback(ih, "_IUPGO_CELLSELECTION_CB", f)
	iupSetCallback(uintptr(ih), "CELLSELECTION_CB", cellSelectionCB)
}

var tableSortCB = purego.NewCallback(func(ih uintptr, col int32) int {
	if f, ok := loadCallback(Ihandle(ih), "_IUPGO_SORT_CB").(TableSortFunc); ok {
		return f(Ihandle(ih), int(col))
	}
	return 0
})

func setTableSortFunc(ih Ihandle, f TableSortFunc) {
	storeCallback(ih, "_IUPGO_SORT_CB", f)
	iupSetCallback(uintptr(ih), "SORT_CB", tableSortCB)
}

var tableValueChangedCB = purego.NewCallback(func(ih uintptr, lin, col int32) int {
	if f, ok := loadCallback(Ihandle(ih), "_IUPGO_TABLE_VALUECHANGED_CB").(TableValueChangedFunc); ok {
		return f(Ihandle(ih), int(lin), int(col))
	}
	return 0
})

func setTableValueChangedFunc(ih Ihandle, f TableValueChangedFunc) {
	storeCallback(ih, "_IUPGO_TABLE_VALUECHANGED_CB", f)
	iupSetCallback(uintptr(ih), "VALUECHANGED_CB", tableValueChangedCB)
}

var textLinkCB = purego.NewCallback(func(ih, url uintptr) int {
	if f, ok := loadCallback(Ihandle(ih), "_IUPGO_LINK_CB").(TextLinkFunc); ok {
		return f(Ihandle(ih), goString(url))
	}
	return 0
})

func setTextLinkFunc(ih Ihandle, f TextLinkFunc) {
	storeCallback(ih, "_IUPGO_LINK_CB", f)
	iupSetCallback(uintptr(ih), "LINK_CB", textLinkCB)
}

var appearanceChangedCB = purego.NewCallback(func(ih uintptr, darkMode int32) int {
	if f, ok := loadCallback(Ihandle(ih), "_IUPGO_APPEARANCECHANGED_CB").(AppearanceChangedFunc); ok {
		return f(Ihandle(ih), int(darkMode))
	}
	return 0
})

func setAppearanceChangedFunc(ih Ihandle, f AppearanceChangedFunc) {
	storeCallback(ih, "_IUPGO_APPEARANCECHANGED_CB", f)
	iupSetCallback(uintptr(ih), "APPEARANCECHANGED_CB", appearanceChangedCB)
}

var toggleValueCB = purego.NewCallback(func(ih uintptr, id, state int32) int {
	if f, ok := loadCallback(Ihandle(ih), "_IUPGO_TOGGLEVALUE_CB").(ToggleValueFunc); ok {
		return f(Ihandle(ih), int(id), int(state))
	}
	return 0
})

func setToggleValueFunc(ih Ihandle, f ToggleValueFunc) {
	storeCallback(ih, "_IUPGO_TOGGLEVALUE_CB", f)
	iupSetCallback(uintptr(ih), "TOGGLEVALUE_CB", toggleValueCB)
}

var touchCB = purego.NewCallback(func(ih uintptr, id, x, y int32, state uintptr) int {
	if f, ok := loadCallback(Ihandle(ih), "_IUPGO_TOUCH_CB").(TouchFunc); ok {
		return f(Ihandle(ih), int(id), int(x), int(y), goString(state))
	}
	return 0
})

func setTouchFunc(ih Ihandle, f TouchFunc) {
	storeCallback(ih, "_IUPGO_TOUCH_CB", f)
	iupSetCallback(uintptr(ih), "TOUCH_CB", touchCB)
}

var trayClickCB = purego.NewCallback(func(ih uintptr, but, pressed, dclick int32) int {
	if f, ok := loadCallback(Ihandle(ih), "_IUPGO_TRAYCLICK_CB").(TrayClickFunc); ok {
		return f(Ihandle(ih), int(but), int(pressed), int(dclick))
	}
	return 0
})

func setTrayClickFunc(ih Ihandle, f TrayClickFunc) {
	storeCallback(ih, "_IUPGO_TRAYCLICK_CB", f)
	iupSetCallback(uintptr(ih), "TRAYCLICK_CB", trayClickCB)
}

var valueChangingCB = purego.NewCallback(func(ih uintptr, start int32) int {
	if f, ok := loadCallback(Ihandle(ih), "_IUPGO_VALUECHANGING_CB").(ValueChangingFunc); ok {
		return f(Ihandle(ih), int(start))
	}
	return 0
})

func setValueChangingFunc(ih Ihandle, f ValueChangingFunc) {
	storeCallback(ih, "_IUPGO_VALUECHANGING_CB", f)
	iupSetCallback(uintptr(ih), "VALUECHANGING_CB", valueChangingCB)
}

// Payload ids of posted messages not yet delivered, per element with a Go POSTMESSAGE_CB.
var (
	postMu      sync.Mutex
	postPending = map[Ihandle]map[uint64]struct{}{}
)

func newPostPayload(ih Ihandle, p any) uint64 {
	postMu.Lock()
	defer postMu.Unlock()
	pending, ok := postPending[ih]
	if !ok {
		return 0
	}
	id := cbStore(p)
	pending[id] = struct{}{}
	return id
}

func takePostPayload(ih Ihandle, id uint64) (any, bool) {
	postMu.Lock()
	_, ok := postPending[ih][id]
	delete(postPending[ih], id)
	postMu.Unlock()
	if !ok {
		return nil, false
	}
	p := cbLoad(id)
	cbDelete(id)
	return p, true
}

func releasePostPayloads(ih Ihandle) {
	postMu.Lock()
	defer postMu.Unlock()
	for id := range postPending[ih] {
		cbDelete(id)
	}
	delete(postPending, ih)
}

var postMessageCB = sync.OnceValue(func() uintptr {
	return newFloatCallback(func(ih, s uintptr, i int32, d float64, p uintptr) int {
		_ = d
		f, ok := loadCallback(Ihandle(ih), "_IUPGO_POSTMESSAGE_CB").(PostMessageFunc)
		if !ok {
			return 0
		}
		var payload any
		if p != 0 {
			if payload, ok = takePostPayload(Ihandle(ih), uint64(p)); !ok {
				return DEFAULT
			}
		}
		return f(Ihandle(ih), goString(s), int(i), payload)
	})
})

func setPostMessageFunc(ih Ihandle, f PostMessageFunc) {
	storeCallback(ih, "_IUPGO_POSTMESSAGE_CB", f)

	postMu.Lock()
	if postPending[ih] == nil {
		postPending[ih] = map[uint64]struct{}{}
	}
	postMu.Unlock()

	iupSetCallback(uintptr(ih), "POSTMESSAGE_CB", postMessageCB())
}

func PostMessage(ih Ihandle, s string, i int, p any) {
	var id uint64
	if p != nil {
		id = newPostPayload(ih, p)
	}
	iupPostMessage(uintptr(ih), s, int32(i), 0.0, uintptr(id))
}

var getParamCB = purego.NewCallback(func(dialog uintptr, paramIndex int32, userData uintptr) int {
	if f, ok := cbLoad(uint64(userData)).(GetParamFunc); ok {
		return f(Ihandle(dialog), int(paramIndex))
	}
	return 1
})

func setCustomFrameDrawFunc(ih Ihandle, f CustomFrameDrawFunc) {
	setIhIntFunc(ih, "CUSTOMFRAMEDRAW_CB", (func(Ihandle) int)(f))
}

var customFrameActivateCB = purego.NewCallback(func(ih uintptr, active int32) int {
	if f, ok := loadCallback(Ihandle(ih), "_IUPGO_CUSTOMFRAMEACTIVATE_CB").(CustomFrameActivateFunc); ok {
		return f(Ihandle(ih), int(active))
	}
	return 0
})

func setCustomFrameActivateFunc(ih Ihandle, f CustomFrameActivateFunc) {
	storeCallback(ih, "_IUPGO_CUSTOMFRAMEACTIVATE_CB", f)
	iupSetCallback(uintptr(ih), "CUSTOMFRAMEACTIVATE_CB", customFrameActivateCB)
}

var womCB = purego.NewCallback(func(ih uintptr, state int32) int {
	if f, ok := loadCallback(Ihandle(ih), "_IUPGO_WOM_CB").(WomFunc); ok {
		return f(Ihandle(ih), int(state))
	}
	return 0
})

func setWomFunc(ih Ihandle, f WomFunc) {
	storeCallback(ih, "_IUPGO_WOM_CB", f)
	iupSetCallback(uintptr(ih), "WOM_CB", womCB)
}
