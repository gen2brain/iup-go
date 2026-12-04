/** \file
 * \brief Manage keys encoding and decoding.
 *
 * See Copyright Notice in "iup.h"
 */

#ifndef __IUP_KEY_H
#define __IUP_KEY_H

#ifdef __cplusplus
extern "C" {
#endif

/** \defgroup key Key Coding and Key Callbacks
 * \par
 * See \ref iup_key.h
 * \ingroup cpi */


/** Returns the key name from its code.
 * Returns NULL if code not found.
 * \ingroup key */
IUP_SDK_API char* iupKeyCodeToName(int code);

/** Returns the key code of a key description such as "Ctrl+Shift+S" or "Alt+F4", the syntax of a menu item shortcut.
 * Returns 0 if it is not a key description.
 * \ingroup key */
IUP_SDK_API int iupKeyDescriptionToCode(const char* desc);

/** Calls the K_ANY or K_* callbacks. Should be called when a keyboard event occurred.
 * \ingroup key */
IUP_SDK_API int iupKeyCallKeyCb(Ihandle* ih, int c);

/** Calls the KEYPRESS_CB callback. Should be called when a keyboard event occurred.
 * \ingroup key */
IUP_SDK_API int iupKeyCallKeyPressCb(Ihandle* ih, int code, int press);

/** Sets the physical key of the key event being processed, as an XT set 1 scancode
 * (extended keys as 0xE0nn), returned by the KEYSCANCODE global attribute. 0 means unknown.
 * Drivers call it before calling the key callbacks.
 * \ingroup key */
IUP_SDK_API void iupKeySetScanCode(int scancode);

/** Returns the scancode set by \ref iupKeySetScanCode.
 * \ingroup key */
IUP_SDK_API int iupKeyGetScanCode(void);

/** Converts a Linux evdev key code (X11 and Wayland keycodes minus 8) to an XT set 1 scancode, 0 if unknown.
 * \ingroup key */
IUP_SDK_API int iupKeyScanCodeFromEvdev(int code);

/** Converts a macOS virtual key code (kVK_*) to an XT set 1 scancode, 0 if unknown.
 * \ingroup key */
IUP_SDK_API int iupKeyScanCodeFromMac(int code);

/** Converts a USB HID keyboard usage (page 7) to an XT set 1 scancode, 0 if unknown.
 * \ingroup key */
IUP_SDK_API int iupKeyScanCodeFromHid(int usage);

/** Converts a Windows keyboard message scancode and extended flag to an XT set 1 scancode.
 * \ingroup key */
IUP_SDK_API int iupKeyScanCodeFromWin(int scancode, int extended);

/** Calls the TEXTINPUT_CB callback with committed UTF-8 text.
 * Returns IUP_IGNORE when the control consumed the text.
 * \ingroup key */
IUP_SDK_API int iupKeyCallTextInputCb(Ihandle* ih, const char* value);

/** Process Tab, DEFAULTENTER and DEFAULTESC in key press events.
 * \ingroup key */
IUP_SDK_API int iupKeyProcessNavigation(Ihandle* ih, int code, int shift);

/** Process mnemonics.
 * \ingroup key */
IUP_SDK_API int iupKeyProcessMnemonic(Ihandle* ih, int code);

/** Set the mnemonic of an element, or of a tab at pos in a tabs; code 0 removes it.
 * \ingroup key */
IUP_SDK_API void iupKeySetMnemonic(Ihandle* ih, int code, int pos);

/* Used only in IupOpen */
void iupKeyInit(void);


#define IUPKEY_STATUS_SIZE 11 /* 10 chars + null */
#define IUPKEY_STATUS_INIT "          "  /* 10 spaces */
#define iupKEY_SETSHIFT(_s)    ((_s)[0]='S')
#define iupKEY_SETCONTROL(_s)  ((_s)[1]='C')
#define iupKEY_SETBUTTON1(_s)  ((_s)[2]='1')
#define iupKEY_SETBUTTON2(_s)  ((_s)[3]='2')
#define iupKEY_SETBUTTON3(_s)  ((_s)[4]='3')
#define iupKEY_SETDOUBLE(_s)   ((_s)[5]='D')
#define iupKEY_SETALT(_s)      ((_s)[6]='A')
#define iupKEY_SETSYS(_s)      ((_s)[7]='Y')
#define iupKEY_SETBUTTON4(_s)  ((_s)[8]='4')
#define iupKEY_SETBUTTON5(_s)  ((_s)[9]='5')


#ifdef __cplusplus
}
#endif

#endif
