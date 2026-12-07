/*
 * bind_callbacks.h
 *
 * This file contains all extern and static declarations for CGO callbacks.
 */

#ifndef BIND_CALLBACKS_H
#define BIND_CALLBACKS_H

#include <stdlib.h>
#include <stdint.h>
#include "iup.h"
#include "iup_key.h"

#if defined(_WIN32)
#define CGO_EXPORT __declspec(dllexport)
#else
#define CGO_EXPORT
#endif

// ============================================================================
// CORE IUP CALLBACKS
// ============================================================================

CGO_EXPORT extern int goIupIdleCB();
static void goIupSetIdleFunc() {
	IupSetFunction("IDLE_ACTION", (Icallback) goIupIdleCB);
}

CGO_EXPORT extern void goIupEntryPointCB();
static void goIupSetEntryPointFunc() {
	IupSetFunction("ENTRY_POINT", (Icallback) goIupEntryPointCB);
}

CGO_EXPORT extern void goIupExitCB();
static void goIupSetExitFunc() {
	IupSetFunction("EXIT_CB", (Icallback) goIupExitCB);
}

CGO_EXPORT extern int goIupGlobalKeyPressCB(int, int);
static void goIupSetGlobalKeyPressFunc() {
	IupSetFunction("GLOBALKEYPRESS_CB", (Icallback) goIupGlobalKeyPressCB);
}

CGO_EXPORT extern int goIupGlobalButtonCB(int, int, int, int, char *);
static void goIupSetGlobalButtonFunc() {
	IupSetFunction("GLOBALBUTTON_CB", (Icallback) goIupGlobalButtonCB);
}

CGO_EXPORT extern int goIupGlobalMotionCB(int, int, char *);
static void goIupSetGlobalMotionFunc() {
	IupSetFunction("GLOBALMOTION_CB", (Icallback) goIupGlobalMotionCB);
}

CGO_EXPORT extern int goIupGlobalWheelCB(float, int, int, char *);
static void goIupSetGlobalWheelFunc() {
	IupSetFunction("GLOBALWHEEL_CB", (Icallback) goIupGlobalWheelCB);
}

CGO_EXPORT extern int goIupGlobalEnterModalCB(int);
static void goIupSetGlobalEnterModalFunc() {
	IupSetFunction("GLOBALENTERMODAL_CB", (Icallback) goIupGlobalEnterModalCB);
}

CGO_EXPORT extern int goIupGlobalLeaveModalCB(int);
static void goIupSetGlobalLeaveModalFunc() {
	IupSetFunction("GLOBALLEAVEMODAL_CB", (Icallback) goIupGlobalLeaveModalCB);
}

CGO_EXPORT extern int goIupClipboardChangedCB();
static void goIupSetClipboardChangedFunc() {
	IupSetFunction("CLIPBOARDCHANGED_CB", (Icallback) goIupClipboardChangedCB);
}

CGO_EXPORT extern int goIupHotKeyCB(int key);
static void goIupSetHotKeyFunc() {
	IupSetFunction("HOTKEY_CB", (Icallback) goIupHotKeyCB);
}

CGO_EXPORT extern int goIupMapCB(void *);
static void goIupSetMapFunc(Ihandle *ih) {
	IupSetCallback(ih, "MAP_CB", (Icallback) goIupMapCB);
}

CGO_EXPORT extern int goIupUnmapCB(void *);
static void goIupSetUnmapFunc(Ihandle *ih) {
	IupSetCallback(ih, "UNMAP_CB", (Icallback) goIupUnmapCB);
}

CGO_EXPORT extern int goIupDestroyCB(void *);
static void goIupSetDestroyFunc(Ihandle *ih) {
	IupSetCallback(ih, "DESTROY_CB", (Icallback) goIupDestroyCB);
}

CGO_EXPORT extern int goIupGetFocusCB(void *);
static void goIupSetGetFocusFunc(Ihandle *ih) {
	IupSetCallback(ih, "GETFOCUS_CB", (Icallback) goIupGetFocusCB);
}

CGO_EXPORT extern int goIupKillFocusCB(void *);
static void goIupSetKillFocusFunc(Ihandle *ih) {
	IupSetCallback(ih, "KILLFOCUS_CB", (Icallback) goIupKillFocusCB);
}

CGO_EXPORT extern int goIupEnterWindowCB(void *);
static void goIupSetEnterWindowFunc(Ihandle *ih) {
	IupSetCallback(ih, "ENTERWINDOW_CB", (Icallback) goIupEnterWindowCB);
}

CGO_EXPORT extern int goIupLeaveWindowCB(void *);
static void goIupSetLeaveWindowFunc(Ihandle *ih) {
	IupSetCallback(ih, "LEAVEWINDOW_CB", (Icallback) goIupLeaveWindowCB);
}

CGO_EXPORT extern int goIupTipsCB(void *, int x, int y);
static void goIupSetTipsFunc(Ihandle *ih) {
	IupSetCallback(ih, "TIPS_CB", (Icallback) goIupTipsCB);
}

CGO_EXPORT extern int goIupKAnyCB(void *, int c);
static void goIupSetKAnyFunc(Ihandle *ih) {
	IupSetCallback(ih, "K_ANY", (Icallback) goIupKAnyCB);
}

CGO_EXPORT extern int goIupKeyCB(void *, int c, char *name);
static int goIupKeyNameCB(Ihandle *ih, int c) {
	char *name = iupKeyCodeToName(c);
	if (!name)
		return IUP_DEFAULT;
	return goIupKeyCB(ih, c, name);
}
static void goIupSetKeyFunc(Ihandle *ih, const char *name) {
	IupSetCallback(ih, name, (Icallback) goIupKeyNameCB);
}

CGO_EXPORT extern int goIupHelpCB(void *);
static void goIupSetHelpFunc(Ihandle *ih) {
	IupSetCallback(ih, "HELP_CB", (Icallback) goIupHelpCB);
}

CGO_EXPORT extern int goIupActionCB(void *);
static void goIupSetActionFunc(Ihandle *ih) {
	IupSetCallback(ih, "ACTION", (Icallback) goIupActionCB);
}

CGO_EXPORT extern int goIupFlatActionCB(void *);
static void goIupSetFlatActionFunc(Ihandle *ih) {
	IupSetCallback(ih, "FLAT_ACTION", (Icallback) goIupFlatActionCB);
}

CGO_EXPORT extern int goIupButtonCB(void *, int button, int pressed, int x, int y, void *status);
static void goIupSetButtonFunc(Ihandle *ih) {
	IupSetCallback(ih, "BUTTON_CB", (Icallback) goIupButtonCB);
}

CGO_EXPORT extern int goIupTouchCB(void *, int id, int x, int y, void *state);
static void goIupSetTouchFunc(Ihandle *ih) {
	IupSetCallback(ih, "TOUCH_CB", (Icallback) goIupTouchCB);
}

CGO_EXPORT extern int goIupMultiTouchCB(void *, int count, int *pid, int *px, int *py, int *pstate);
static void goIupSetMultiTouchFunc(Ihandle *ih) {
	IupSetCallback(ih, "MULTITOUCH_CB", (Icallback) goIupMultiTouchCB);
}

CGO_EXPORT extern int goIupGestureCB(void *, int gesture, int state, int x, int y, double v1, double v2);
static void goIupSetGestureFunc(Ihandle *ih) {
	IupSetCallback(ih, "GESTURE_CB", (Icallback) goIupGestureCB);
}

CGO_EXPORT extern int goIupTerminalInputCB(void *, void *bytes, int len);
static void goIupSetTerminalInputFunc(Ihandle *ih) {
	IupSetCallback(ih, "INPUT_CB", (Icallback) goIupTerminalInputCB);
}

CGO_EXPORT extern int goIupTerminalOutputCB(void *, void *bytes, int len);
static void goIupSetTerminalOutputFunc(Ihandle *ih) {
	IupSetCallback(ih, "OUTPUT_CB", (Icallback) goIupTerminalOutputCB);
}

CGO_EXPORT extern int goIupTerminalTitleChangedCB(void *, void *title);
static void goIupSetTerminalTitleChangedFunc(Ihandle *ih) {
	IupSetCallback(ih, "TITLECHANGED_CB", (Icallback) goIupTerminalTitleChangedCB);
}

CGO_EXPORT extern int goIupTerminalBellCB(void *);
static void goIupSetTerminalBellFunc(Ihandle *ih) {
	IupSetCallback(ih, "BELL_CB", (Icallback) goIupTerminalBellCB);
}

CGO_EXPORT extern int goIupTerminalSizeCB(void *, int cols, int lines);
static void goIupSetTerminalSizeFunc(Ihandle *ih) {
	IupSetCallback(ih, "TERMSIZE_CB", (Icallback) goIupTerminalSizeCB);
}

CGO_EXPORT extern int goIupTerminalExecExitCB(void *, int status);
static void goIupSetTerminalExecExitFunc(Ihandle *ih) {
	IupSetCallback(ih, "EXECEXIT_CB", (Icallback) goIupTerminalExecExitCB);
}

CGO_EXPORT extern int goIupTerminalCommandExitCB(void *, int status);
static void goIupSetTerminalCommandExitFunc(Ihandle *ih) {
	IupSetCallback(ih, "COMMANDEXIT_CB", (Icallback) goIupTerminalCommandExitCB);
}

CGO_EXPORT extern int goIupTerminalDirChangedCB(void *, void *path);
static void goIupSetTerminalDirChangedFunc(Ihandle *ih) {
	IupSetCallback(ih, "DIRCHANGED_CB", (Icallback) goIupTerminalDirChangedCB);
}

CGO_EXPORT extern int goIupTextInputCB(void *, void *text);
static void goIupSetTextInputFunc(Ihandle *ih) {
	IupSetCallback(ih, "TEXTINPUT_CB", (Icallback) goIupTextInputCB);
}

CGO_EXPORT extern int goIupDropFilesCB(void *, void *filename, int num, int x, int y);
static void goIupSetDropFilesFunc(Ihandle *ih) {
	IupSetCallback(ih, "DROPFILES_CB", (Icallback) goIupDropFilesCB);
}

CGO_EXPORT extern int goIupCopyDataCB(void *, void *cmdLine, int size);
static void goIupSetCopyDataFunc(Ihandle *ih) {
	IupSetCallback(ih, "COPYDATA_CB", (Icallback) goIupCopyDataCB);
}

CGO_EXPORT extern int goIupPaginateCB(void *, int width, int height);
static void goIupSetPaginateFunc(Ihandle *ih) {
	IupSetCallback(ih, "PAGINATE_CB", (Icallback) goIupPaginateCB);
}

CGO_EXPORT extern int goIupPrintPageCB(void *, int page, int width, int height);
static void goIupSetPrintPageFunc(Ihandle *ih) {
	IupSetCallback(ih, "PRINTPAGE_CB", (Icallback) goIupPrintPageCB);
}

CGO_EXPORT extern int goIupListActionCB(void *, void *text, int item, int state);
static void goIupSetListActionFunc(Ihandle *ih) {
	IupSetCallback(ih, "ACTION", (Icallback) goIupListActionCB);
}

CGO_EXPORT extern char* goIupListValueCB(void *, int pos);
static void goIupSetListValueFunc(Ihandle *ih) {
	IupSetCallback(ih, "VALUE_CB", (Icallback) goIupListValueCB);
}

CGO_EXPORT extern char* goIupListImageCB(void *, int pos);
static void goIupSetListImageFunc(Ihandle *ih) {
	IupSetCallback(ih, "IMAGE_CB", (Icallback) goIupListImageCB);
}

CGO_EXPORT extern int goIupFlatListActionCB(void *, void *text, int item, int state);
static void goIupSetFlatListActionFunc(Ihandle *ih) {
	IupSetCallback(ih, "FLAT_ACTION", (Icallback) goIupFlatListActionCB);
}

CGO_EXPORT extern int goIupCaretCB(void *, int lin, int col, int pos);
static void goIupSetCaretFunc(Ihandle *ih) {
	IupSetCallback(ih, "CARET_CB", (Icallback) goIupCaretCB);
}

CGO_EXPORT extern int goIupDblclickCB(void *, int item, void *text);
static void goIupSetDblclickFunc(Ihandle *ih) {
	IupSetCallback(ih, "DBLCLICK_CB", (Icallback) goIupDblclickCB);
}

CGO_EXPORT extern int goIupEditCB(void *, int c, void *newValue);
static void goIupSetEditFunc(Ihandle *ih) {
	IupSetCallback(ih, "EDIT_CB", (Icallback) goIupEditCB);
}

CGO_EXPORT extern int goIupMotionCB(void *, int x, int y, void *status);
static void goIupSetMotionFunc(Ihandle *ih) {
	IupSetCallback(ih, "MOTION_CB", (Icallback) goIupMotionCB);
}

CGO_EXPORT extern int goIupMultiselectCB(void *, void *text);
static void goIupSetMultiselectFunc(Ihandle *ih) {
	IupSetCallback(ih, "MULTISELECT_CB", (Icallback) goIupMultiselectCB);
}

CGO_EXPORT extern int goIupValueChangedCB(void *);
static void goIupSetValueChangedFunc(Ihandle *ih) {
	IupSetCallback(ih, "VALUECHANGED_CB", (Icallback) goIupValueChangedCB);
}

CGO_EXPORT extern int goIupTextActionCB(void *ih, int ch, void *newValue);
static void goIupSetTextActionFunc(Ihandle *ih) {
	IupSetCallback(ih, "ACTION", (Icallback) goIupTextActionCB);
}

CGO_EXPORT extern int goIupToggleActionCB(void *, int state);
static void goIupSetToggleActionFunc(Ihandle *ih) {
	IupSetCallback(ih, "ACTION", (Icallback) goIupToggleActionCB);
}

CGO_EXPORT extern int goIupFlatToggleActionCB(void *, int state);
static void goIupSetFlatToggleActionFunc(Ihandle *ih) {
	IupSetCallback(ih, "FLAT_ACTION", (Icallback) goIupFlatToggleActionCB);
}

CGO_EXPORT extern int goIupTabChangeCB(void *ih, void *new_tab, void *old_tab);
static void goIupSetTabChangeFunc(Ihandle *ih) {
	IupSetCallback(ih, "TABCHANGE_CB", (Icallback) goIupTabChangeCB);
}

CGO_EXPORT extern int goIupTabChangePosCB(void *ih, int old_pos, int new_pos);
static void goIupSetTabChangePosFunc(Ihandle *ih) {
	IupSetCallback(ih, "TABCHANGEPOS_CB", (Icallback) goIupTabChangePosCB);
}

CGO_EXPORT extern int goIupReorderCB(void *ih, int old_pos, int new_pos);
static void goIupSetReorderFunc(Ihandle *ih) {
	IupSetCallback(ih, "REORDER_CB", (Icallback) goIupReorderCB);
}

CGO_EXPORT extern int goIupSpinCB(void *ih, int inc);
static void goIupSetSpinFunc(Ihandle *ih) {
	IupSetCallback(ih, "SPIN_CB", (Icallback) goIupSpinCB);
}

CGO_EXPORT extern int goIupPostMessageCB(void *ih, void *s, int i, double d, void *p);
static void goIupSetPostMessageFunc(Ihandle *ih) {
	IupSetCallback(ih, "POSTMESSAGE_CB", (Icallback) goIupPostMessageCB);
}

CGO_EXPORT extern int goIupCloseCB(void *);
static void goIupSetCloseFunc(Ihandle *ih) {
	IupSetCallback(ih, "CLOSE_CB", (Icallback) goIupCloseCB);
}

CGO_EXPORT extern int goIupPointerGrabCB(void *, void *mode);
static void goIupSetPointerGrabFunc(Ihandle *ih) {
	IupSetCallback(ih, "POINTERGRAB_CB", (Icallback) goIupPointerGrabCB);
}

CGO_EXPORT extern int goIupRelMotionCB(void *, double dx, double dy, void *status);
static void goIupSetRelMotionFunc(Ihandle *ih) {
	IupSetCallback(ih, "RELMOTION_CB", (Icallback) goIupRelMotionCB);
}

CGO_EXPORT extern int goIupKeyboardGrabCB(void *, int granted);
static void goIupSetKeyboardGrabFunc(Ihandle *ih) {
	IupSetCallback(ih, "KEYBOARDGRAB_CB", (Icallback) goIupKeyboardGrabCB);
}

CGO_EXPORT extern int goIupFocusCB(void *, int c);
static void goIupSetFocusFunc(Ihandle *ih) {
	IupSetCallback(ih, "FOCUS_CB", (Icallback) goIupFocusCB);
}

CGO_EXPORT extern int goIupMoveCB(void *, int x, int y);
static void goIupSetMoveFunc(Ihandle *ih) {
	IupSetCallback(ih, "MOVE_CB", (Icallback) goIupMoveCB);
}

CGO_EXPORT extern int goIupResizeCB(void *, int width, int height);
static void goIupSetResizeFunc(Ihandle *ih) {
	IupSetCallback(ih, "RESIZE_CB", (Icallback) goIupResizeCB);
}

CGO_EXPORT extern int goIupShowCB(void *ih, int state);
static void goIupSetShowFunc(Ihandle *ih) {
	IupSetCallback(ih, "SHOW_CB", (Icallback) goIupShowCB);
}

CGO_EXPORT extern int goIupChangeCB(void *, unsigned char r, unsigned char g, unsigned char b);
static void goIupSetChangeFunc(Ihandle *ih) {
	IupSetCallback(ih, "CHANGE_CB", (Icallback) goIupChangeCB);
}

CGO_EXPORT extern int goIupDragCB(void *, unsigned char r, unsigned char g, unsigned char b);
static void goIupSetDragFunc(Ihandle *ih) {
	IupSetCallback(ih, "DRAG_CB", (Icallback) goIupDragCB);
}

CGO_EXPORT extern int goIupDetachedCB(void *ih, void *newParent, int x, int y);
static void goIupSetDetachedFunc(Ihandle *ih) {
	IupSetCallback(ih, "DETACHED_CB", (Icallback) goIupDetachedCB);
}

CGO_EXPORT extern int goIupRestoredCB(void *ih, void *oldParent, int x, int y);
static void goIupSetRestoredFunc(Ihandle *ih) {
	IupSetCallback(ih, "RESTORED_CB", (Icallback) goIupRestoredCB);
}

CGO_EXPORT extern int goIupSwapBuffersCB(void *);
static void goIupSetSwapBuffersFunc(Ihandle *ih) {
	IupSetCallback(ih, "SWAPBUFFERS_CB", (Icallback) goIupSwapBuffersCB);
}

CGO_EXPORT extern int goIupCancelCB(void *);
static void goIupSetCancelFunc(Ihandle *ih) {
	IupSetCallback(ih, "CANCEL_CB", (Icallback) goIupCancelCB);
}

CGO_EXPORT extern int goIupTimerActionCB(void *);
static void goIupSetTimerActionFunc(Ihandle *ih) {
	IupSetCallback(ih, "ACTION_CB", (Icallback) goIupTimerActionCB);
}

CGO_EXPORT extern int goIupThreadCB(void *);
static void goIupSetThreadFunc(Ihandle *ih) {
	IupSetCallback(ih, "THREAD_CB", (Icallback) goIupThreadCB);
}

CGO_EXPORT extern int goIupScrollCB(void *, int op, float posx, float posy);
static void goIupSetScrollFunc(Ihandle *ih) {
	IupSetCallback(ih, "SCROLL_CB", (Icallback) goIupScrollCB);
}

CGO_EXPORT extern int goIupTrayClickCB(void *, int but, int pressed, int dclick);
static void goIupSetTrayClickFunc(Ihandle *ih) {
	IupSetCallback(ih, "TRAYCLICK_CB", (Icallback) goIupTrayClickCB);
}

CGO_EXPORT extern int goIupTabCloseCB(void *, int pos);
static void goIupSetTabCloseFunc(Ihandle *ih) {
	IupSetCallback(ih, "TABCLOSE_CB", (Icallback) goIupTabCloseCB);
}

CGO_EXPORT extern int goIupRightClickCB(void *, int pos);
static void goIupSetRightClickFunc(Ihandle *ih) {
	IupSetCallback(ih, "RIGHTCLICK_CB", (Icallback) goIupRightClickCB);
}

CGO_EXPORT extern int goIupFlatButtonCB(void *, int button, int pressed, int x, int y, void *status);
static void goIupSetFlatButtonFunc(Ihandle *ih) {
	IupSetCallback(ih, "FLAT_BUTTON_CB", (Icallback) goIupFlatButtonCB);
}

CGO_EXPORT extern int goIupFlatMotionCB(void *, int x, int y, void *status);
static void goIupSetFlatMotionFunc(Ihandle *ih) {
	IupSetCallback(ih, "FLAT_MOTION_CB", (Icallback) goIupFlatMotionCB);
}

CGO_EXPORT extern int goIupFlatWheelCB(void *, float delta, int x, int y, void *status);
static void goIupSetFlatWheelFunc(Ihandle *ih) {
	IupSetCallback(ih, "FLAT_WHEEL_CB", (Icallback) goIupFlatWheelCB);
}

CGO_EXPORT extern int goIupFlatFocusCB(void *, int c);
static void goIupSetFlatFocusFunc(Ihandle *ih) {
	IupSetCallback(ih, "FLAT_FOCUS_CB", (Icallback) goIupFlatFocusCB);
}

CGO_EXPORT extern int goIupFlatGetFocusCB(void *);
static void goIupSetFlatGetFocusFunc(Ihandle *ih) {
	IupSetCallback(ih, "FLAT_GETFOCUS_CB", (Icallback) goIupFlatGetFocusCB);
}

CGO_EXPORT extern int goIupFlatKillFocusCB(void *);
static void goIupSetFlatKillFocusFunc(Ihandle *ih) {
	IupSetCallback(ih, "FLAT_KILLFOCUS_CB", (Icallback) goIupFlatKillFocusCB);
}

CGO_EXPORT extern int goIupFlatEnterWindowCB(void *);
static void goIupSetFlatEnterWindowFunc(Ihandle *ih) {
	IupSetCallback(ih, "FLAT_ENTERWINDOW_CB", (Icallback) goIupFlatEnterWindowCB);
}

CGO_EXPORT extern int goIupFlatLeaveWindowCB(void *);
static void goIupSetFlatLeaveWindowFunc(Ihandle *ih) {
	IupSetCallback(ih, "FLAT_LEAVEWINDOW_CB", (Icallback) goIupFlatLeaveWindowCB);
}

CGO_EXPORT extern int goIupExtraButtonCB(void *, int button, int pressed);
static void goIupSetExtraButtonFunc(Ihandle *ih) {
	IupSetCallback(ih, "EXTRABUTTON_CB", (Icallback) goIupExtraButtonCB);
}

CGO_EXPORT extern int goIupOpenCloseCB(void *, int state);
static void goIupSetOpenCloseFunc(Ihandle *ih) {
	IupSetCallback(ih, "OPENCLOSE_CB", (Icallback) goIupOpenCloseCB);
}

CGO_EXPORT extern int goIupValueChangingCB(void *, int start);
static void goIupSetValueChangingFunc(Ihandle *ih) {
	IupSetCallback(ih, "VALUECHANGING_CB", (Icallback) goIupValueChangingCB);
}

CGO_EXPORT extern int goIupDropDownCB(void *, int state);
static void goIupSetDropDownFunc(Ihandle *ih) {
	IupSetCallback(ih, "DROPDOWN_CB", (Icallback) goIupDropDownCB);
}

CGO_EXPORT extern int goIupDropShowCB(void *, int state);
static void goIupSetDropShowFunc(Ihandle *ih) {
	IupSetCallback(ih, "DROPSHOW_CB", (Icallback) goIupDropShowCB);
}

CGO_EXPORT extern int goIupKeyPressCB(void *ih, int c, int press);
static void goIupSetKeyPressFunc(Ihandle *ih) {
	IupSetCallback(ih, "KEYPRESS_CB", (Icallback) goIupKeyPressCB);
}

CGO_EXPORT extern char *goIupCellCB(void *ih, int cell);
static void goIupSetCellFunc(Ihandle *ih) {
	IupSetCallback(ih, "CELL_CB", (Icallback) goIupCellCB);
}

CGO_EXPORT extern int goIupExtendedCB(void *ih, int cell);
static void goIupSetExtendedFunc(Ihandle *ih) {
	IupSetCallback(ih, "EXTENDED_CB", (Icallback) goIupExtendedCB);
}

CGO_EXPORT extern int goIupSelectCB(void *ih, int cell, int type);
static void goIupSetSelectFunc(Ihandle *ih) {
	IupSetCallback(ih, "SELECT_CB", (Icallback) goIupSelectCB);
}

CGO_EXPORT extern int goIupSwitchCB(void *ih, int primCell, int secCell);
static void goIupSetSwitchFunc(Ihandle *ih) {
	IupSetCallback(ih, "SWITCH_CB", (Icallback) goIupSwitchCB);
}

CGO_EXPORT extern int goIupLinkActionCB(void *, void *url);
static void goIupSetLinkActionFunc(Ihandle *ih) {
	IupSetCallback(ih, "ACTION", (Icallback) goIupLinkActionCB);
}

CGO_EXPORT extern int goIupTextLinkCB(void *, void *url);
static void goIupSetTextLinkFunc(Ihandle *ih) {
	IupSetCallback(ih, "LINK_CB", (Icallback) goIupTextLinkCB);
}

CGO_EXPORT extern int goIupMaskFailCB(void *, void *newValue);
static void goIupSetMaskFailFunc(Ihandle *ih) {
	IupSetCallback(ih, "MASKFAIL_CB", (Icallback) goIupMaskFailCB);
}

CGO_EXPORT extern int goIupWheelCB(void *, float delta, int x, int y, void *status);
static void goIupSetWheelFunc(Ihandle *ih) {
	IupSetCallback(ih, "WHEEL_CB", (Icallback) goIupWheelCB);
}

CGO_EXPORT extern int goIupHWheelCB(void *, float delta, int x, int y, void *status);
static void goIupSetHWheelFunc(Ihandle *ih) {
	IupSetCallback(ih, "HWHEEL_CB", (Icallback) goIupHWheelCB);
}

CGO_EXPORT extern int goIupDragDropCB(void *, int dragId, int dropId, int isShift, int isControl);
static void goIupSetDragDropFunc(Ihandle *ih) {
	IupSetCallback(ih, "DRAGDROP_CB", (Icallback) goIupDragDropCB);
}

CGO_EXPORT extern int goIupDragBeginCB(void *, int x, int y);
static void goIupSetDragBeginFunc(Ihandle *ih) {
	IupSetCallback(ih, "DRAGBEGIN_CB", (Icallback) goIupDragBeginCB);
}

CGO_EXPORT extern int goIupDragDataSizeCB(void *, char *dragType);
static void goIupSetDragDataSizeFunc(Ihandle *ih) {
	IupSetCallback(ih, "DRAGDATASIZE_CB", (Icallback) goIupDragDataSizeCB);
}

CGO_EXPORT extern int goIupDragDataCB(void *, char *dragType, void *data, int size);
static void goIupSetDragDataFunc(Ihandle *ih) {
	IupSetCallback(ih, "DRAGDATA_CB", (Icallback) goIupDragDataCB);
}

CGO_EXPORT extern int goIupDragEndCB(void *, int action);
static void goIupSetDragEndFunc(Ihandle *ih) {
	IupSetCallback(ih, "DRAGEND_CB", (Icallback) goIupDragEndCB);
}

CGO_EXPORT extern int goIupDropDataCB(void *, char *dragType, void *data, int size, int x, int y);
static void goIupSetDropDataFunc(Ihandle *ih) {
	IupSetCallback(ih, "DROPDATA_CB", (Icallback) goIupDropDataCB);
}

CGO_EXPORT extern int goIupDropMotionCB(void *, int x, int y, char *status);
static void goIupSetDropMotionFunc(Ihandle *ih) {
	IupSetCallback(ih, "DROPMOTION_CB", (Icallback) goIupDropMotionCB);
}

CGO_EXPORT extern int goIupSelectionCB(void *ih, int id, int status);
static void goIupSetSelectionFunc(Ihandle *ih) {
	IupSetCallback(ih, "SELECTION_CB", (Icallback) goIupSelectionCB);
}

CGO_EXPORT extern int goIupBranchOpenCB(void *ih, int id);
static void goIupSetBranchOpenFunc(Ihandle *ih) {
	IupSetCallback(ih, "BRANCHOPEN_CB", (Icallback) goIupBranchOpenCB);
}

CGO_EXPORT extern int goIupBranchCloseCB(void *ih, int id);
static void goIupSetBranchCloseFunc(Ihandle *ih) {
	IupSetCallback(ih, "BRANCHCLOSE_CB", (Icallback) goIupBranchCloseCB);
}

CGO_EXPORT extern int goIupExecuteLeafCB(void *ih, int id);
static void goIupSetExecuteLeafFunc(Ihandle *ih) {
	IupSetCallback(ih, "EXECUTELEAF_CB", (Icallback) goIupExecuteLeafCB);
}

CGO_EXPORT extern int goIupExecuteBranchCB(void *ih, int id);
static void goIupSetExecuteBranchFunc(Ihandle *ih) {
	IupSetCallback(ih, "EXECUTEBRANCH_CB", (Icallback) goIupExecuteBranchCB);
}

CGO_EXPORT extern int goIupShowRenameCB(void *ih, int id);
static void goIupSetShowRenameFunc(Ihandle *ih) {
	IupSetCallback(ih, "SHOWRENAME_CB", (Icallback) goIupShowRenameCB);
}

CGO_EXPORT extern int goIupRenameCB(void *, int id, void *title);
static void goIupSetRenameFunc(Ihandle *ih) {
	IupSetCallback(ih, "RENAME_CB", (Icallback) goIupRenameCB);
}

CGO_EXPORT extern int goIupToggleValueCB(void *ih, int id, int state);
static void goIupSetToggleValueFunc(Ihandle *ih) {
	IupSetCallback(ih, "TOGGLEVALUE_CB", (Icallback) goIupToggleValueCB);
}

CGO_EXPORT extern int goIupNodeRemovedCB(void *, void *userData);
static void goIupSetNodeRemovedFunc(Ihandle *ih) {
	IupSetCallback(ih, "NODEREMOVED_CB", (Icallback) goIupNodeRemovedCB);
}

CGO_EXPORT extern int goIupMultiSelectionCB(void *ih, int* ids, int n);
static void goIupSetMultiSelectionFunc(Ihandle *ih) {
	IupSetCallback(ih, "MULTISELECTION_CB", (Icallback) goIupMultiSelectionCB);
}

CGO_EXPORT extern int goIupMultiUnselectionCB(void *ih, int* ids, int n);
static void goIupSetMultiUnselectionFunc(Ihandle *ih) {
	IupSetCallback(ih, "MULTIUNSELECTION_CB", (Icallback) goIupMultiUnselectionCB);
}

CGO_EXPORT extern int goIupMenuOpenCB(void *);
static void goIupSetMenuOpenFunc(Ihandle *ih) {
	IupSetCallback(ih, "MENUOPEN_CB", (Icallback) goIupMenuOpenCB);
}

CGO_EXPORT extern int goIupAppearanceChangedCB(void *, int darkMode);
static void goIupSetAppearanceChangedFunc(Ihandle *ih) {
	IupSetCallback(ih, "APPEARANCECHANGED_CB", (Icallback) goIupAppearanceChangedCB);
}

CGO_EXPORT extern int goIupUpdateCB(void *);
static void goIupSetUpdateFunc(Ihandle *ih) {
	IupSetCallback(ih, "UPDATE_CB", (Icallback) goIupUpdateCB);
}

CGO_EXPORT extern int goIupTableEditChangedCB(void *, int lin, int col, char* update);
static void goIupSetTableEditChangedFunc(Ihandle *ih) {
	IupSetCallback(ih, "EDITCHANGED_CB", (Icallback) goIupTableEditChangedCB);
}

CGO_EXPORT extern int goIupTableRightClickCB(void *, int lin, int col);
static void goIupSetTableRightClickFunc(Ihandle *ih) {
	IupSetCallback(ih, "RIGHTCLICK_CB", (Icallback) goIupTableRightClickCB);
}

CGO_EXPORT extern int goIupTerminalRightClickCB(void *, int lin, int col);
static void goIupSetTerminalRightClickFunc(Ihandle *ih) {
	IupSetCallback(ih, "RIGHTCLICK_CB", (Icallback) goIupTerminalRightClickCB);
}

CGO_EXPORT extern int goIupCellSelectionCB(void *, int lin1, int col1, int lin2, int col2);
static void goIupSetCellSelectionFunc(Ihandle *ih) {
	IupSetCallback(ih, "CELLSELECTION_CB", (Icallback) goIupCellSelectionCB);
}

CGO_EXPORT extern int goIupTableValueChangedCB(void *, int lin, int col);
static void goIupSetTableValueChangedFunc(Ihandle *ih) {
	IupSetCallback(ih, "VALUECHANGED_CB", (Icallback) goIupTableValueChangedCB);
}

CGO_EXPORT extern char* goIupTableValueCB(void *, int lin, int col);
static void goIupSetTableValueFunc(Ihandle *ih) {
	IupSetCallback(ih, "VALUE_CB", (Icallback) goIupTableValueCB);
}

CGO_EXPORT extern char* goIupTableImageCB(void *, int lin, int col);
static void goIupSetTableImageFunc(Ihandle *ih) {
	IupSetCallback(ih, "IMAGE_CB", (Icallback) goIupTableImageCB);
}

CGO_EXPORT extern int goIupTableSortCB(void *, int col);
static void goIupSetTableSortFunc(Ihandle *ih) {
	IupSetCallback(ih, "SORT_CB", (Icallback) goIupTableSortCB);
}

CGO_EXPORT extern int goIupFileCB(void *, char *filename, char *status);
static void goIupSetFileFunc(Ihandle *ih) {
	IupSetCallback(ih, "FILE_CB", (Icallback) goIupFileCB);
}

CGO_EXPORT extern int goIupLayoutUpdateCB(void *);
static void goIupSetLayoutUpdateFunc(Ihandle *ih) {
	IupSetCallback(ih, "LAYOUTUPDATE_CB", (Icallback) goIupLayoutUpdateCB);
}

CGO_EXPORT extern int goIupHighlightCB(void *);
static void goIupSetHighlightFunc(Ihandle *ih) {
	IupSetCallback(ih, "HIGHLIGHT_CB", (Icallback) goIupHighlightCB);
}

CGO_EXPORT extern int goIupMenuCloseCB(void *);
static void goIupSetMenuCloseFunc(Ihandle *ih) {
	IupSetCallback(ih, "MENUCLOSE_CB", (Icallback) goIupMenuCloseCB);
}

CGO_EXPORT extern int goIupColorUpdateCB(void *);
static void goIupSetColorUpdateFunc(Ihandle *ih) {
	IupSetCallback(ih, "COLORUPDATE_CB", (Icallback) goIupColorUpdateCB);
}

CGO_EXPORT extern int goIupRecentCB(void *);

CGO_EXPORT extern int goIupNotifyCB(void *, int action_id);
static void goIupSetNotifyFunc(Ihandle *ih) {
	IupSetCallback(ih, "NOTIFY_CB", (Icallback) goIupNotifyCB);
}

CGO_EXPORT extern int goIupNotifyDismissCB(void *, int reason);
static void goIupSetNotifyDismissFunc(Ihandle *ih) {
	IupSetCallback(ih, "DISMISS_CB", (Icallback) goIupNotifyDismissCB);
}

CGO_EXPORT extern int goIupLocationCB(void *, double latitude, double longitude);
static void goIupSetLocationFunc(Ihandle *ih) {
	IupSetCallback(ih, "LOCATION_CB", (Icallback) goIupLocationCB);
}

CGO_EXPORT extern int goIupSensorCB(void *, double x, double y, double z);
static void goIupSetSensorFunc(Ihandle *ih) {
	IupSetCallback(ih, "SENSOR_CB", (Icallback) goIupSensorCB);
}

CGO_EXPORT extern int goIupSecretCB(void *, char *request, char *status, void *data, int size);
static void goIupSetSecretFunc(Ihandle *ih) {
	IupSetCallback(ih, "SECRET_CB", (Icallback) goIupSecretCB);
}

CGO_EXPORT extern int goIupPermissionCB(void *, int granted);
static void goIupSetPermissionFunc(Ihandle *ih) {
	IupSetCallback(ih, "PERMISSION_CB", (Icallback) goIupPermissionCB);
}

CGO_EXPORT extern int goIupGetParamCB(void *, int, void *);
static int goIupGetParamTrampoline(Ihandle *dialog, int param_index, void *user_data) {
	return goIupGetParamCB((void *)dialog, param_index, user_data);
}

static int goIupCallGetParamv(const char *title, uintptr_t user_data, const char *format, int param_count, int param_extra, void **param_data) {
	return IupGetParamv(title, goIupGetParamTrampoline, (void *)user_data, format, param_count, param_extra, param_data);
}

static int goIupCallGetParamvNoAction(const char *title, const char *format, int param_count, int param_extra, void **param_data) {
	return IupGetParamv(title, NULL, NULL, format, param_count, param_extra, param_data);
}

CGO_EXPORT extern int goIupParamCB(void *, int, void *);
static void goIupSetParamFunc(Ihandle *ih) {
	IupSetCallback(ih, "PARAM_CB", (Icallback) goIupParamCB);
}

CGO_EXPORT extern int goIupLDestroyCB(void *);
static void goIupSetLDestroyFunc(Ihandle *ih) {
	IupSetCallback(ih, "LDESTROY_CB", (Icallback) goIupLDestroyCB);
}

static void goIupPostMessageHandle(Ihandle *ih, const char *s, int i, uintptr_t handle) {
	IupPostMessage(ih, s, i, 0.0, (void *)handle);
}

// ============================================================================
// CTRL CALLBACKS (Cells, Matrix, MatrixList, MatrixEx)
// ============================================================================

CGO_EXPORT extern int goIupListReleaseCB(void *, int lin, int col, char *status);
static void goIupSetListReleaseFunc(Ihandle *ih) {
	IupSetCallback(ih, "LISTRELEASE_CB", (Icallback) goIupListReleaseCB);
}

CGO_EXPORT extern int goIupListInsertCB(void *, int pos);
static void goIupSetListInsertFunc(Ihandle *ih) {
	IupSetCallback(ih, "LISTINSERT_CB", (Icallback) goIupListInsertCB);
}

CGO_EXPORT extern int goIupListRemoveCB(void *, int pos);
static void goIupSetListRemoveFunc(Ihandle *ih) {
	IupSetCallback(ih, "LISTREMOVE_CB", (Icallback) goIupListRemoveCB);
}

CGO_EXPORT extern int goIupListEditionCB(void *, int lin, int col, int mode, int update);
static void goIupSetListEditionFunc(Ihandle *ih) {
	IupSetCallback(ih, "LISTEDITION_CB", (Icallback) goIupListEditionCB);
}

CGO_EXPORT extern int goIupListDrawCB(void *, int lin, int col, int x1, int x2, int y1, int y2);
static void goIupSetListDrawFunc(Ihandle *ih) {
	IupSetCallback(ih, "LISTDRAW_CB", (Icallback) goIupListDrawCB);
}

CGO_EXPORT extern int goIupBusyCB(void *, int lin, int col, char *status);
static void goIupSetBusyFunc(Ihandle *ih) {
	IupSetCallback(ih, "BUSY_CB", (Icallback) goIupBusyCB);
}

CGO_EXPORT extern int goIupMenuContextCB(void *, void *menu, int lin, int col);
static void goIupSetMenuContextFunc(Ihandle *ih) {
	IupSetCallback(ih, "MENUCONTEXT_CB", (Icallback) goIupMenuContextCB);
}

CGO_EXPORT extern int goIupMenuContextCloseCB(void *, void *menu, int lin, int col);
static void goIupSetMenuContextCloseFunc(Ihandle *ih) {
	IupSetCallback(ih, "MENUCONTEXTCLOSE_CB", (Icallback) goIupMenuContextCloseCB);
}

CGO_EXPORT extern int goIupPasteSizeCB(void *, int numlin, int numcol);
static void goIupSetPasteSizeFunc(Ihandle *ih) {
	IupSetCallback(ih, "PASTESIZE_CB", (Icallback) goIupPasteSizeCB);
}

CGO_EXPORT extern double goIupNumericGetValueCB(void *, int lin, int col);
static void goIupSetNumericGetValueFunc(Ihandle *ih) {
	IupSetCallback(ih, "NUMERICGETVALUE_CB", (Icallback) goIupNumericGetValueCB);
}

CGO_EXPORT extern int goIupNumericSetValueCB(void *, int lin, int col, double value);
static void goIupSetNumericSetValueFunc(Ihandle *ih) {
	IupSetCallback(ih, "NUMERICSETVALUE_CB", (Icallback) goIupNumericSetValueCB);
}

CGO_EXPORT extern int goIupSortColumnCompareCB(void *, int col, int lin1, int lin2);
static void goIupSetSortColumnCompareFunc(Ihandle *ih) {
	IupSetCallback(ih, "SORTCOLUMNCOMPARE_CB", (Icallback) goIupSortColumnCompareCB);
}

CGO_EXPORT extern int goIupCellsDrawCB(void *, int i, int j, int xmin, int xmax, int ymin, int ymax);
static void goIupSetCellsDrawFunc(Ihandle *ih) {
	IupSetCallback(ih, "DRAW_CB", (Icallback) goIupCellsDrawCB);
}

CGO_EXPORT extern int goIupMouseClickCB(void *, int button, int pressed, int i, int j, int x, int y, void *status);
static void goIupSetMouseClickFunc(Ihandle *ih) {
	IupSetCallback(ih, "MOUSECLICK_CB", (Icallback) goIupMouseClickCB);
}

CGO_EXPORT extern int goIupMouseMotionCB(void *, int i, int j, int x, int y, void *status);
static void goIupSetMouseMotionFunc(Ihandle *ih) {
	IupSetCallback(ih, "MOUSEMOTION_CB", (Icallback) goIupMouseMotionCB);
}

CGO_EXPORT extern int goIupScrollingCB(void *, int i, int j);
static void goIupSetScrollingFunc(Ihandle *ih) {
	IupSetCallback(ih, "SCROLLING_CB", (Icallback) goIupScrollingCB);
}

CGO_EXPORT extern int goIupNColsCB(void *);
static void goIupSetNColsFunc(Ihandle *ih) {
	IupSetCallback(ih, "NCOLS_CB", (Icallback) goIupNColsCB);
}

CGO_EXPORT extern int goIupNLinesCB(void *);
static void goIupSetNLinesFunc(Ihandle *ih) {
	IupSetCallback(ih, "NLINES_CB", (Icallback) goIupNLinesCB);
}

CGO_EXPORT extern int goIupHSpanCB(void *, int i, int j);
static void goIupSetHSpanFunc(Ihandle *ih) {
	IupSetCallback(ih, "HSPAN_CB", (Icallback) goIupHSpanCB);
}

CGO_EXPORT extern int goIupVSpanCB(void *, int i, int j);
static void goIupSetVSpanFunc(Ihandle *ih) {
	IupSetCallback(ih, "VSPAN_CB", (Icallback) goIupVSpanCB);
}

CGO_EXPORT extern int goIupHeightCB(void *, int i);
static void goIupSetHeightFunc(Ihandle *ih) {
	IupSetCallback(ih, "HEIGHT_CB", (Icallback) goIupHeightCB);
}

CGO_EXPORT extern int goIupWidthCB(void *, int j);
static void goIupSetWidthFunc(Ihandle *ih) {
	IupSetCallback(ih, "WIDTH_CB", (Icallback) goIupWidthCB);
}

CGO_EXPORT extern int goIupBgColorCB(void *, int lin, int col, int *r, int *g, int *b);
static void goIupSetBgColorFunc(Ihandle *ih) {
	IupSetCallback(ih, "BGCOLOR_CB", (Icallback) goIupBgColorCB);
}

CGO_EXPORT extern int goIupClickCB(void *, int lin, int col, void *status);
static void goIupSetClickFunc(Ihandle *ih) {
	IupSetCallback(ih, "CLICK_CB", (Icallback) goIupClickCB);
}

CGO_EXPORT extern int goIupListClickCB(void *, int lin, int col, void *status);
static void goIupSetListClickFunc(Ihandle *ih) {
	IupSetCallback(ih, "LISTCLICK_CB", (Icallback) goIupListClickCB);
}

CGO_EXPORT extern int goIupColResizeCB(void *, int col);
static void goIupSetColResizeFunc(Ihandle *ih) {
	IupSetCallback(ih, "COLRESIZE_CB", (Icallback) goIupColResizeCB);
}

CGO_EXPORT extern int goIupDropCheckCB(void *, int lin, int col);
static void goIupSetDropCheckFunc(Ihandle *ih) {
	IupSetCallback(ih, "DROPCHECK_CB", (Icallback) goIupDropCheckCB);
}

CGO_EXPORT extern int goIupDropSelectCB(void *, int lin, int col, void *drop, char *text, int item, int col2);
static void goIupSetDropSelectFunc(Ihandle *ih) {
	IupSetCallback(ih, "DROPSELECT_CB", (Icallback) goIupDropSelectCB);
}

CGO_EXPORT extern int goIupEditBeginCB(void *, int lin, int col);
static void goIupSetEditBeginFunc(Ihandle *ih) {
	IupSetCallback(ih, "EDITBEGIN_CB", (Icallback) goIupEditBeginCB);
}

CGO_EXPORT extern int goIupEditClickCB(void *, int lin, int col, char *status);
static void goIupSetEditClickFunc(Ihandle *ih) {
	IupSetCallback(ih, "EDITCLICK_CB", (Icallback) goIupEditClickCB);
}

CGO_EXPORT extern int goIupEditEndCB(void *, int lin, int col, char* newValue, int apply);
static void goIupSetEditEndFunc(Ihandle *ih) {
	IupSetCallback(ih, "EDITEND_CB", (Icallback) goIupEditEndCB);
}

CGO_EXPORT extern int goIupEditMouseMoveCB(void *, int lin, int col);
static void goIupSetEditMouseMoveFunc(Ihandle *ih) {
	IupSetCallback(ih, "EDITMOUSEMOVE_CB", (Icallback) goIupEditMouseMoveCB);
}

CGO_EXPORT extern int goIupEditReleaseCB(void *, int lin, int col, char *status);
static void goIupSetEditReleaseFunc(Ihandle *ih) {
	IupSetCallback(ih, "EDITRELEASE_CB", (Icallback) goIupEditReleaseCB);
}

CGO_EXPORT extern int goIupEditionCB(void *, int lin, int col, int mode, int update);
static void goIupSetEditionFunc(Ihandle *ih) {
	IupSetCallback(ih, "EDITION_CB", (Icallback) goIupEditionCB);
}

CGO_EXPORT extern int goIupEnterItemCB(void *, int lin, int col);
static void goIupSetEnterItemFunc(Ihandle *ih) {
	IupSetCallback(ih, "ENTERITEM_CB", (Icallback) goIupEnterItemCB);
}

CGO_EXPORT extern int goIupFgColorCB(void *, int lin, int col, int *r, int *g, int *b);
static void goIupSetFgColorFunc(Ihandle *ih) {
	IupSetCallback(ih, "FGCOLOR_CB", (Icallback) goIupFgColorCB);
}

CGO_EXPORT extern int goIupLeaveItemCB(void *, int lin, int col);
static void goIupSetLeaveItemFunc(Ihandle *ih) {
	IupSetCallback(ih, "LEAVEITEM_CB", (Icallback) goIupLeaveItemCB);
}

CGO_EXPORT extern int goIupMarkEditCB(void *, int lin, int col, int marked);
static void goIupSetMarkEditFunc(Ihandle *ih) {
	IupSetCallback(ih, "MARKEDIT_CB", (Icallback) goIupMarkEditCB);
}

CGO_EXPORT extern int goIupMarkCB(void *, int lin, int col);
static void goIupSetMarkFunc(Ihandle *ih) {
	IupSetCallback(ih, "MARK_CB", (Icallback) goIupMarkCB);
}

CGO_EXPORT extern int goIupMatrixActionCB(void *, int key, int lin, int col, int edition, char *status);
static void goIupSetMatrixActionFunc(Ihandle *ih) {
	IupSetCallback(ih, "ACTION_CB", (Icallback) goIupMatrixActionCB);
}

CGO_EXPORT extern int goIupMatrixDrawCB(void *, int lin, int col, int x1, int x2, int y1, int y2);
static void goIupSetMatrixDrawFunc(Ihandle *ih) {
	IupSetCallback(ih, "DRAW_CB", (Icallback) goIupMatrixDrawCB);
}

CGO_EXPORT extern int goIupMatrixDropCB(void *, void *drop, int lin, int col);
static void goIupSetMatrixDropFunc(Ihandle *ih) {
	IupSetCallback(ih, "DROP_CB", (Icallback) goIupMatrixDropCB);
}

CGO_EXPORT extern char* goIupMatrixFontCB(void *, int lin, int col);
static void goIupSetMatrixFontFunc(Ihandle *ih) {
	IupSetCallback(ih, "FONT_CB", (Icallback) goIupMatrixFontCB);
}

CGO_EXPORT extern int goIupMatrixMouseMoveCB(void *, int lin, int col);
static void goIupSetMatrixMouseMoveFunc(Ihandle *ih) {
	IupSetCallback(ih, "MOUSEMOVE_CB", (Icallback) goIupMatrixMouseMoveCB);
}

CGO_EXPORT extern int goIupMatrixToggleValueCB(void *, int lin, int col, int value);
static void goIupSetMatrixToggleValueFunc(Ihandle *ih) {
	IupSetCallback(ih, "TOGGLEVALUE_CB", (Icallback) goIupMatrixToggleValueCB);
}

CGO_EXPORT extern char* goIupMatrixTypeCB(void *, int lin, int col);
static void goIupSetMatrixTypeFunc(Ihandle *ih) {
	IupSetCallback(ih, "TYPE_CB", (Icallback) goIupMatrixTypeCB);
}

CGO_EXPORT extern char* goIupMatrixValueCB(void *, int lin, int col);
static void goIupSetMatrixValueFunc(Ihandle *ih) {
	IupSetCallback(ih, "VALUE_CB", (Icallback) goIupMatrixValueCB);
}

CGO_EXPORT extern int goIupMenuDropCB(void *, void *menu, int lin, int col);
static void goIupSetMenuDropFunc(Ihandle *ih) {
	IupSetCallback(ih, "MENUDROP_CB", (Icallback) goIupMenuDropCB);
}

CGO_EXPORT extern int goIupReleaseCB(void *, int lin, int col, void *status);
static void goIupSetReleaseFunc(Ihandle *ih) {
	IupSetCallback(ih, "RELEASE_CB", (Icallback) goIupReleaseCB);
}

CGO_EXPORT extern int goIupResizeMatrixCB(void *, int width, int height);
static void goIupSetResizeMatrixFunc(Ihandle *ih) {
	IupSetCallback(ih, "RESIZEMATRIX_CB", (Icallback) goIupResizeMatrixCB);
}

CGO_EXPORT extern int goIupScrollTopCB(void *, int lin, int col);
static void goIupSetScrollTopFunc(Ihandle *ih) {
	IupSetCallback(ih, "SCROLLTOP_CB", (Icallback) goIupScrollTopCB);
}

CGO_EXPORT extern char* goIupTranslateValueCB(void *, int lin, int col, char *value);
static void goIupSetTranslateValueFunc(Ihandle *ih) {
	IupSetCallback(ih, "TRANSLATEVALUE_CB", (Icallback) goIupTranslateValueCB);
}

CGO_EXPORT extern int goIupValueEditCB(void *, int lin, int col, void *newval);
static void goIupSetValueEditFunc(Ihandle *ih) {
	IupSetCallback(ih, "VALUE_EDIT_CB", (Icallback) goIupValueEditCB);
}

CGO_EXPORT extern int goIupMatrixListActionCB(void *, int item, int state);
static void goIupSetMatrixListActionFunc(Ihandle *ih) {
	IupSetCallback(ih, "ACTION_CB", (Icallback) goIupMatrixListActionCB);
}

CGO_EXPORT extern int goIupImageValueChangedCB(void *, int item, int state);
static void goIupSetImageValueChangedFunc(Ihandle *ih) {
	IupSetCallback(ih, "IMAGEVALUECHANGED_CB", (Icallback) goIupImageValueChangedCB);
}

// ============================================================================
// PLOT CALLBACKS (IupPlot)
// ============================================================================

CGO_EXPORT extern int goIupPlotPreDrawCB(void *);
static void goIupSetPlotPreDrawFunc(Ihandle *ih) {
	IupSetCallback(ih, "PREDRAW_CB", (Icallback) goIupPlotPreDrawCB);
}

CGO_EXPORT extern int goIupPlotPostDrawCB(void *);
static void goIupSetPlotPostDrawFunc(Ihandle *ih) {
	IupSetCallback(ih, "POSTDRAW_CB", (Icallback) goIupPlotPostDrawCB);
}

CGO_EXPORT extern int goIupPlotClickSampleCB(void *, int, int, double, double, int);
static void goIupSetPlotClickSampleFunc(Ihandle *ih) {
	IupSetCallback(ih, "CLICKSAMPLE_CB", (Icallback) goIupPlotClickSampleCB);
}

CGO_EXPORT extern int goIupPlotClickSegmentCB(void *, int, int, double, double, int, double, double, int);
static void goIupSetPlotClickSegmentFunc(Ihandle *ih) {
	IupSetCallback(ih, "CLICKSEGMENT_CB", (Icallback) goIupPlotClickSegmentCB);
}

CGO_EXPORT extern int goIupPlotDrawSampleCB(void *, int, int, double, double, int);
static void goIupSetPlotDrawSampleFunc(Ihandle *ih) {
	IupSetCallback(ih, "DRAWSAMPLE_CB", (Icallback) goIupPlotDrawSampleCB);
}

CGO_EXPORT extern int goIupPlotMotionCB(void *, double, double, void *);
static void goIupSetPlotMotionFunc(Ihandle *ih) {
	IupSetCallback(ih, "PLOTMOTION_CB", (Icallback) goIupPlotMotionCB);
}

CGO_EXPORT extern int goIupPlotButtonCB(void *, int, int, double, double, void *);
static void goIupSetPlotButtonFunc(Ihandle *ih) {
	IupSetCallback(ih, "PLOTBUTTON_CB", (Icallback) goIupPlotButtonCB);
}

CGO_EXPORT extern int goIupPlotEditSampleCB(void *, int, int, double, double);
static void goIupSetPlotEditSampleFunc(Ihandle *ih) {
	IupSetCallback(ih, "EDITSAMPLE_CB", (Icallback) goIupPlotEditSampleCB);
}

CGO_EXPORT extern int goIupPlotDeleteCB(void *, int, int, double, double);
static void goIupSetPlotDeleteFunc(Ihandle *ih) {
	IupSetCallback(ih, "DELETE_CB", (Icallback) goIupPlotDeleteCB);
}

CGO_EXPORT extern int goIupPlotDeleteBeginCB(void *);
static void goIupSetPlotDeleteBeginFunc(Ihandle *ih) {
	IupSetCallback(ih, "DELETEBEGIN_CB", (Icallback) goIupPlotDeleteBeginCB);
}

CGO_EXPORT extern int goIupPlotDeleteEndCB(void *);
static void goIupSetPlotDeleteEndFunc(Ihandle *ih) {
	IupSetCallback(ih, "DELETEEND_CB", (Icallback) goIupPlotDeleteEndCB);
}

CGO_EXPORT extern int goIupPlotSelectCB(void *, int, int, double, double, int);
static void goIupSetPlotSelectFunc(Ihandle *ih) {
	IupSetCallback(ih, "SELECT_CB", (Icallback) goIupPlotSelectCB);
}

CGO_EXPORT extern int goIupPlotSelectBeginCB(void *);
static void goIupSetPlotSelectBeginFunc(Ihandle *ih) {
	IupSetCallback(ih, "SELECTBEGIN_CB", (Icallback) goIupPlotSelectBeginCB);
}

CGO_EXPORT extern int goIupPlotSelectEndCB(void *);
static void goIupSetPlotSelectEndFunc(Ihandle *ih) {
	IupSetCallback(ih, "SELECTEND_CB", (Icallback) goIupPlotSelectEndCB);
}

CGO_EXPORT extern int goIupPlotMenuContextCB(void *, void *, int, int);
static void goIupSetPlotMenuContextFunc(Ihandle *ih) {
	IupSetCallback(ih, "MENUCONTEXT_CB", (Icallback) goIupPlotMenuContextCB);
}

CGO_EXPORT extern int goIupPlotMenuContextCloseCB(void *, void *, int, int);
static void goIupSetPlotMenuContextCloseFunc(Ihandle *ih) {
	IupSetCallback(ih, "MENUCONTEXTCLOSE_CB", (Icallback) goIupPlotMenuContextCloseCB);
}

CGO_EXPORT extern int goIupPlotPropertiesChangedCB(void *);
static void goIupSetPlotPropertiesChangedFunc(Ihandle *ih) {
	IupSetCallback(ih, "PROPERTIESCHANGED_CB", (Icallback) goIupPlotPropertiesChangedCB);
}

CGO_EXPORT extern int goIupPlotPropertiesValidateCB(void *, void *, void *);
static void goIupSetPlotPropertiesValidateFunc(Ihandle *ih) {
	IupSetCallback(ih, "PROPERTIESVALIDATE_CB", (Icallback) goIupPlotPropertiesValidateCB);
}

CGO_EXPORT extern int goIupPlotDSPropertiesChangedCB(void *, int);
static void goIupSetPlotDSPropertiesChangedFunc(Ihandle *ih) {
	IupSetCallback(ih, "DSPROPERTIESCHANGED_CB", (Icallback) goIupPlotDSPropertiesChangedCB);
}

CGO_EXPORT extern int goIupPlotDSPropertiesValidateCB(void *, void *, int);
static void goIupSetPlotDSPropertiesValidateFunc(Ihandle *ih) {
	IupSetCallback(ih, "DSPROPERTIESVALIDATE_CB", (Icallback) goIupPlotDSPropertiesValidateCB);
}

CGO_EXPORT extern int goIupPlotXTickFormatNumberCB(void *, void *, void *, double, void *);
static void goIupSetPlotXTickFormatNumberFunc(Ihandle *ih) {
	IupSetCallback(ih, "XTICKFORMATNUMBER_CB", (Icallback) goIupPlotXTickFormatNumberCB);
}

CGO_EXPORT extern int goIupPlotYTickFormatNumberCB(void *, void *, void *, double, void *);
static void goIupSetPlotYTickFormatNumberFunc(Ihandle *ih) {
	IupSetCallback(ih, "YTICKFORMATNUMBER_CB", (Icallback) goIupPlotYTickFormatNumberCB);
}

// ============================================================================
// WEB CALLBACKS (WebBrowser)
// ============================================================================

CGO_EXPORT extern int goIupCompletedCB(void *, void *url);
static void goIupSetCompletedFunc(Ihandle *ih) {
	IupSetCallback(ih, "COMPLETED_CB", (Icallback) goIupCompletedCB);
}

CGO_EXPORT extern int goIupErrorCB(void *, void *url);
static void goIupSetErrorFunc(Ihandle *ih) {
	IupSetCallback(ih, "ERROR_CB", (Icallback) goIupErrorCB);
}

CGO_EXPORT extern int goIupNavigateCB(void *, void *url);
static void goIupSetNavigateFunc(Ihandle *ih) {
	IupSetCallback(ih, "NAVIGATE_CB", (Icallback) goIupNavigateCB);
}

CGO_EXPORT extern int goIupNewWindowCB(void *, void *url);
static void goIupSetNewWindowFunc(Ihandle *ih) {
	IupSetCallback(ih, "NEWWINDOW_CB", (Icallback) goIupNewWindowCB);
}

// ============================================================================
// MEDIA CALLBACKS (Audio, Camera, Microphone)
// ============================================================================

CGO_EXPORT extern int goIupPlayEndCB(void *);
static void goIupSetPlayEndFunc(Ihandle *ih) {
	IupSetCallback(ih, "PLAYEND_CB", (Icallback) goIupPlayEndCB);
}

CGO_EXPORT extern int goIupReadyCB(void *);
static void goIupSetReadyFunc(Ihandle *ih) {
	IupSetCallback(ih, "READY_CB", (Icallback) goIupReadyCB);
}

CGO_EXPORT extern int goIupStateChangedCB(void *, void *);
static void goIupSetStateChangedFunc(Ihandle *ih) {
	IupSetCallback(ih, "STATECHANGED_CB", (Icallback) goIupStateChangedCB);
}

CGO_EXPORT extern int goIupFrameCB(void *, int width, int height, void *data);
static void goIupSetFrameFunc(Ihandle *ih) {
	IupSetCallback(ih, "FRAME_CB", (Icallback) goIupFrameCB);
}

CGO_EXPORT extern int goIupSamplesCB(void *, int frames, int channels, void *samples);
static void goIupSetSamplesFunc(Ihandle *ih) {
	IupSetCallback(ih, "SAMPLES_CB", (Icallback) goIupSamplesCB);
}

CGO_EXPORT extern int goIupCustomFrameDrawCB(void *);
static void goIupSetCustomFrameDrawFunc(Ihandle *ih) {
	IupSetCallback(ih, "CUSTOMFRAMEDRAW_CB", (Icallback) goIupCustomFrameDrawCB);
}

CGO_EXPORT extern int goIupCustomFrameActivateCB(void *, int active);
static void goIupSetCustomFrameActivateFunc(Ihandle *ih) {
	IupSetCallback(ih, "CUSTOMFRAMEACTIVATE_CB", (Icallback) goIupCustomFrameActivateCB);
}

CGO_EXPORT extern int goIupWomCB(void *, int state);
static void goIupSetWomFunc(Ihandle *ih) {
	IupSetCallback(ih, "WOM_CB", (Icallback) goIupWomCB);
}

#endif /* BIND_CALLBACKS_H */
