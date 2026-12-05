## IupCanvas

Creates an interface element that is a canvas - a drawing area.

### Creation

    Ihandle* IupCanvas(void);

**Returns:** the identifier of the created element, or NULL if an error occurs.

### Attributes

**BACKINGSTORE** [Motif Only]: Controls the canvas backing store flag. Default: "YES".

[BGCOLOR](../attrib/iup_bgcolor.md): Background color.
The background is painted only if the ACTION callback is not defined.
If the callback is defined the application must draw all the canvas contents.
In GTK and Motif, when ACTION is set after map, BGCOLOR must also be set to any value right after it, or the first redraw is lost.
Default: same as [DLGBGCOLOR](../attrib/iup_globals.md#dlgbgcolor) (system dialog background, follows the active theme including dark mode).

**BORDER** (creation-only): Shows a border around the canvas. Default: "YES".

**CANFOCUS** (creation-only) (non-inheritable): enables the focus traversal of the control.
In Windows, the canvas will respect CANFOCUS differently to some other controls.
Default: YES.

**PROPAGATEFOCUS** (non-inheritable): enables the focus callback forwarding to the next native parent with FOCUS_CB defined.
Default: NO.

**CAIRO_CR** (non-inheritable): Contains the "cairo_t*" of the internal drawing callback. Valid only during the ACTION callback.
Available in GTK 3, GTK 4 and FLTK (FLTK only when built with Cairo).

**CLIPRECT** (only during ACTION): Specifies a rectangle that has its region invalidated for painting, it could be used for clipping.
The application may repaint only this rectangle; pixels outside it are preserved.
Format: "%d %d %d %d"="x1 y1 x2 y2".
Not supported in WebAssembly.
In QML, it is always the whole canvas.

**UPDATERECT** (write-only): Requests a redraw limited to a rectangle of the canvas, received in the ACTION callback as CLIPRECT.
The driver can expand the rectangle; successive values set before the redraw happens are combined into their bounding rectangle.
Format: "%d %d %d %d"="x1 y1 x2 y2".
An invalid value or a driver without support redraws the whole canvas.
Not supported in iOS, Android, WebAssembly and QML.

[CURSOR](../attrib/iup_cursor.md) (non-inheritable): Defines a cursor for the canvas.

**DROPFILESTARGET** (non-inheritable): Enable or disable the drop of files.
Default: NO, but if DROPFILES_CB is defined when the element is mapped then it will be automatically enabled.

**DRAWSIZE** (non-inheritable): The size of the drawing area in pixels.
This size is also used in the RESIZE_CB callback.

The drawing area size is not the same as RASTERSIZE.
The SCROLLBAR and BORDER attributes affect the size of the drawing area.

**DRAWDRIVER** (read-only): returns the name of the draw driver in use by the IupDraw API.
Can be: D2D, GDI+ (Windows), CAIRO (GTK), COCOA (macOS), COCOATOUCH (iOS), QT, EFL_VG (EFL), FLTK, HAIKU, ANDROID, or X11 (Motif).

**DRAWIMAGE** (read-only): returns the offscreen drawing buffer as an [IupImage](iup_image.md) handle name.
Must be used between IupDrawBegin and IupDrawEnd.
The image is cached and automatically destroyed on the next query.

**DRAWABLE** (non-inheritable) (read-only): Returns the native drawing surface handle.
Available in GTK 3, Qt, Cocoa, iOS, EFL, FLTK and Motif.

[EXPAND](../attrib/iup_expand.md) (non-inheritable): Default: "YES".
The natural size is the size of 1 character.

**HDC_WMPAINT** [Win32 Only] (non-inheritable): Contains the HDC created with the BeginPaint inside the WM_PAINT message.
Valid only during the ACTION callback.

**HWND** [Windows Only] (non-inheritable) (read-only): Returns the Windows Window handle.
Available in any driver when running on Windows (Win32, GTK, GTK 4, Qt, FLTK and EFL).

[SCROLLBAR](../attrib/iup_scrollbar.md) (creation-only): Associates a horizontal and/or vertical scrollbar to the canvas.
Default: "NO". The secondary attributes are all non-inheritable.

[DX](../attrib/iup_dx.md): Size of the thumb in the horizontal scrollbar. Also, the horizontal page size.
Default: "0.1".\
[DY](../attrib/iup_dy.md): Size of the thumb in the vertical scrollbar. Also, the vertical page size.
Default: "0.1".\
[POSX](../attrib/iup_posx.md): Position of the thumb in the horizontal scrollbar. Default: "0.0".\
[POSY](../attrib/iup_posy.md): Position of the thumb in the vertical scrollbar. Default: "0.0".\
[XMIN](../attrib/iup_xmin.md): Minimum value of the horizontal scrollbar. Default: "0.0".\
[XMAX](../attrib/iup_xmax.md): Maximum value of the horizontal scrollbar. Default: "1.0".\
[YMIN](../attrib/iup_ymin.md): Minimum value of the vertical scrollbar. Default: "0.0".\
[YMAX](../attrib/iup_ymax.md): Maximum value of the vertical scrollbar. Default: "1.0".\
**LINEX**: The amount the thumb moves when an horizontal step is performed.
Default: 1/10th of DX.\
**LINEY**: The amount the thumb moves when a vertical step is performed.
Default: 1/10th of DY.\
**XAUTOHIDE**: When enabled, if DX >= XMAX-XMIN then the horizontal scrollbar is hidden.
Default: "YES".\
**YAUTOHIDE**: When enabled, if DY >= YMAX-YMIN then the vertical scrollbar is hidden.
Default: "YES".\
**SCROLLVISIBLE** (read-only): Returns which scrollbars are visible at the moment.
Can be: YES (both), VERTICAL, HORIZONTAL, NO.
Supported in Win32, WinUI, Qt, QML and macOS.

**TOUCH** [Win32, GTK, GTK 4, WebAssembly, iOS and Android Only]: enable the touch processing if touch support is available.
In GTK, GTK 4, Qt, QML, WebAssembly, iOS and Android, touch events are always enabled.

**GESTURE** [Win32, Android and iOS Only]: disable the OS gesture processing so raw touch events are delivered to TOUCH_CB/MULTITOUCH_CB and GESTURE_CB is not called.
Accepts only the NO value.
In Android and iOS, a long press still generates the BUTTON3 click.

**WHEELDROPFOCUS** (non-inheritable): when the wheel is used the focus control receives a SHOWDROPDOWN=NO.

**POINTERGRAB** (non-inheritable): requests that the pointer is kept in the canvas.
Can be "NO", "CONFINE" or "LOCK". Default: "NO".
CONFINE keeps the pointer inside the canvas; motion is reported as usual in MOTION_CB.
LOCK hides the pointer and keeps it in place; the motion is reported as relative deltas in RELMOTION_CB instead of
MOTION_CB.
The grab is applied when the canvas gets the focus and released when it loses the focus; the request remains set.
When retrieved, returns the mode the system has granted, or NO. POINTERGRAB_CB reports when the grab starts, is refused or
ends.
In X11 (GTK, GTK 4, Qt and Motif), the pointer is grabbed and confined to the canvas; in LOCK the pointer is moved back to
the center of the canvas after each motion, so the deltas include the pointer acceleration.
In Wayland (GTK, GTK 4 and Qt 6.9 or newer), the compositor is asked to confine or lock the pointer; it can refuse, and
activates it only while the pointer is over the canvas.
In Windows (Win32 and WinUI), CONFINE clips the cursor to the canvas, and LOCK clips it to the center of the canvas and
reports the raw mouse deltas.
In macOS, only LOCK is supported.
Not supported in QML, EFL, FLTK, GNUstep, Haiku, Android, iOS and WebAssembly; the request is reported as refused.

**KEYBOARDGRAB** (non-inheritable): requests that the system keyboard shortcuts, such as Alt+Tab and the Windows or
Super key, are sent to the canvas instead of the system. Can be "YES" or "NO". Default: "NO".
The grab is applied when the canvas gets the focus and released when it loses the focus; the request remains set.
When retrieved, returns YES only while the system has granted the grab. KEYBOARDGRAB_CB reports when the grab is granted,
refused or released.
While the grab is active, the menu shortcuts and the menu bar mnemonics of the dialog are not activated; those keys go
to the canvas, and the menus can still be used with the mouse.
Keys reserved by the system, such as Ctrl+Alt+Del, are never received.
In X11 (GTK, GTK 4, Qt, QML and Motif), the keyboard is grabbed.
In Wayland (GTK and GTK 4), the compositor is asked to inhibit its shortcuts; it can refuse or ask the user, and remembers
the answer only when [APPID](../attrib/iup_globals.md#appid), or the executable name when it is not set, matches the name
of the application's .desktop file. In GTK, the grant is reported when the request is made, before the compositor answers.
In GTK 4, the grant is reported when the compositor answers, and a refusal is not reported.
In Windows (Win32 and WinUI), while the grab is active every key except Caps Lock, Num Lock and Scroll Lock goes to K_ANY
and KEYPRESS_CB, and TEXTINPUT_CB is not called.
In macOS, while the grab is active, Command+Tab does not switch applications and the application cannot be hidden,
but those keys are not reported to the canvas.
Not supported in Qt and QML under Wayland, EFL, FLTK, GNUstep, Haiku, Android, iOS and WebAssembly; the request is
reported as refused.

**CGCONTEXT** [macOS and iOS Only] (non-inheritable) (read-only): Returns the CoreGraphics context (CGContextRef).

**NSVIEW** [macOS Only] (non-inheritable) (read-only): Returns the NSView handle.

**UIVIEW** [iOS Only] (non-inheritable) (read-only): Returns the UIView handle.

**NATIVEFOCUSRING** [macOS Only] (non-inheritable): Controls whether the canvas uses the native macOS focus ring (blue glow) instead of a cross-platform dotted rectangle for focus indication.
Can be "YES" or "NO". Default: "NO".

**XDISPLAY** [Unix Only] (non-inheritable) (read-only): Returns the X-Windows Display.
Available in Motif, GTK and FLTK on X11.

**XWINDOW** [Unix Only] (non-inheritable) (read-only): Returns the X-Windows Window (Drawable).
Available in Motif, GTK, GTK 4, Qt, EFL and FLTK on X11.

**XSCREEN** [Motif Only] (non-inheritable) (read-only): Returns the X-Windows Screen.

**WL_SURFACE** [Unix Only] (non-inheritable) (read-only): Returns the Wayland surface handle.
Available in GTK, GTK 4, Qt, EFL and FLTK on Wayland.

> 
>
> ------------------------------------------------------------------------

[ACTIVE](../attrib/iup_active.md), [FONT](../attrib/iup_font.md), [SCREENPOSITION](../attrib/iup_screenposition.md), [POSITION](../attrib/iup_position.md), [MINSIZE](../attrib/iup_minsize.md), [MAXSIZE](../attrib/iup_maxsize.md), [WID](../attrib/iup_wid.md), [TIP](../attrib/iup_tip.md), [SIZE](../attrib/iup_size.md), [RASTERSIZE](../attrib/iup_rastersize.md), [ZORDER](../attrib/iup_zorder.md), [VISIBLE](../attrib/iup_visible.md), [THEME](../attrib/iup_theme.md): also accepted.

[Drag & Drop](../attrib/iup_dragdrop.md) attributes and callbacks are supported. 

### Callbacks

[ACTION](../call/iup_action.md): Action generated when the canvas needs to be redrawn.

    int function(Ihandle *ih);

**ih**: identifier of the element that activated the event.

Use the [POSX](../attrib/iup_posx.md) and [POSY](../attrib/iup_posy.md) attributes to read the current scroll thumb position from inside the callback.

[BUTTON_CB](../call/iup_button_cb.md): Action generated when any mouse button is pressed or released.

[DROPFILES_CB](../call/iup_dropfiles_cb.md): Action generated when one or more files are dropped in the element.

**POINTERGRAB_CB**: Called when the pointer grab requested with POINTERGRAB starts, is refused, ends or is taken away by
the system.

    int function(Ihandle *ih, char *mode);

**ih**: identifier of the element that activated the event.\
**mode**: "CONFINE" or "LOCK" when the grab became active, "NO" when it was refused or ended.

**RELMOTION_CB**: Action generated when the mouse is moved while POINTERGRAB is LOCK.

    int function(Ihandle *ih, double dx, double dy, char *status);

**ih**: identifier of the element that activated the event.\
**dx**, **dy**: the relative motion in pixels.\
**status**: status of mouse buttons and certain keyboard keys at the moment the event was generated.
The same macros used for [BUTTON_CB](../call/iup_button_cb.md) can be used for this status.

**KEYBOARDGRAB_CB**: Called when the keyboard grab requested with KEYBOARDGRAB is granted, refused, released or taken
away by the system.

    int function(Ihandle *ih, int granted);

**ih**: identifier of the element that activated the event.\
**granted**: non-zero when the grab became active, zero when it was refused or ended.

**FOCUS_CB**: Called when the canvas gets or loses the focus.
It is called after the common callbacks GETFOCUS_CB and KILLFOCUS_CB.

    int function(Ihandle *ih, int focus);

**ih**: identifier of the element that activated the event.\
**focus**: is non-zero if the canvas is getting the focus, is zero if it is losing the focus.

[MOTION_CB](../call/iup_motion_cb.md): Action generated when the mouse is moved.

[KEYPRESS_CB](../call/iup_keypress_cb.md): Action generated when a key is pressed or released.
It is called after the common callback K_ANY.

When the canvas has the focus, pressing the arrow keys may change the focus to another control in some systems.
If the callback processes the arrow keys, return IUP_IGNORE so the canvas keeps the focus.

[TEXTINPUT_CB](../call/iup_textinput_cb.md): Action generated when the user commits text input
(plain characters, dead-key composition, IME).

[RESIZE_CB](../call/iup_resize_cb.md): Action generated when the canvas size is changed.

[SCROLL_CB](../call/iup_scroll_cb.md): Called when the scrollbar is manipulated.

**TOUCH_CB** [Win32, GTK, GTK 4, Qt, QML, WebAssembly, iOS and Android Only]: Action generated when a touch event occurred.
Multiple touch events will trigger several calls.
In Win32, TOUCH=YES must be set to receive this event. In GTK, GTK 4, Qt, QML, iOS and Android, touch events are always enabled.

    int function(Ihandle* ih, int id, int x, int y, char* state);

**ih**: identifier of the element that activated the event.\
**id**: identifies the touchpoint.\
**x**, **y**: position in pixels, relative to the top-left corner of the canvas.\
**state**: the touchpoint state. Can be: DOWN, MOVE or UP.
If the point is a "primary" point, then "-PRIMARY" is appended to the string.

**Returns**: IUP_CLOSE will be processed.

**MULTITOUCH_CB** [Win32, GTK, GTK 4, Qt, QML, WebAssembly, iOS and Android Only]: Action generated when multiple touch events occurred.
In Win32, TOUCH=YES must be set to receive this event; in GTK, GTK 4, Qt, QML, iOS and Android, touch events are always enabled.

    int function(Ihandle *ih, int count, int* pid, int* px, int* py, int* pstate);

**ih**: identifier of the element that activated the event.\
**count**: Number of touch points in the array.\
**pid**: Array of touch point ids.\
**px**: Array of touch point x coordinates in pixels, relative to the top-left corner of the canvas.\
**py**: Array of touch point y coordinates in pixels, relative to the top-left corner of the canvas.\
**pstate**: Array of touch point states. Can be 'D' (DOWN), 'U' (UP) or 'M' (MOVE).

**Returns**: IUP_CLOSE will be processed.

**GESTURE_CB**: Action generated when a touch gesture is recognized.
Not supported in Motif, FLTK and Haiku.
In Win32, only PINCH, ROTATE and PAN are reported, and only when TOUCH is not set.
In macOS, only PINCH, ROTATE and SWIPE are reported.
In QML, SWIPE is not reported.
From a mouse, GTK, GTK 4 and EFL report SWIPE, TAP and LONGPRESS, Qt reports LONGPRESS and WinUI reports TAP; the other gestures need a touch screen or a trackpad.

    int function(Ihandle* ih, int gesture, int state, int x, int y, double v1, double v2);

**ih**: identifier of the element that activated the event.\
**gesture**: the gesture type: IUP_GESTURE_PINCH, IUP_GESTURE_ROTATE, IUP_GESTURE_PAN, IUP_GESTURE_SWIPE, IUP_GESTURE_TAP or IUP_GESTURE_LONGPRESS.\
**state**: for the continuous gestures (PINCH, ROTATE, PAN) one of IUP_GESTURE_BEGIN, IUP_GESTURE_CHANGED, IUP_GESTURE_END or IUP_GESTURE_CANCEL; the discrete gestures (SWIPE, TAP, LONGPRESS) report IUP_GESTURE_END.\
**x**, **y**: gesture center position in pixels, relative to the top-left corner of the canvas.\
**v1**, **v2**: payload that depends on **gesture**:

- PINCH: **v1** is the scale factor accumulated since BEGIN (1.0 means no change).
- ROTATE: **v1** is the rotation in degrees accumulated since BEGIN, clockwise-positive.
- PAN: **v1** and **v2** are the horizontal and vertical offset in pixels accumulated since BEGIN.
- SWIPE: **v1** is the direction: IUP_GESTURE_SWIPE_RIGHT, IUP_GESTURE_SWIPE_LEFT, IUP_GESTURE_SWIPE_UP or IUP_GESTURE_SWIPE_DOWN.
- TAP: **v1** is the number of taps (1 or 2).
- LONGPRESS: not used.

A single touch interaction can trigger several gestures at once (for example PINCH, ROTATE and PAN with two fingers); each is reported independently.

**Returns**: IUP_CLOSE will be processed.

[WHEEL_CB](../call/iup_wheel_cb.md): Action generated when the mouse wheel is rotated.

[HWHEEL_CB](../call/iup_hwheel_cb.md): Action generated when the mouse wheel is moved horizontally.

**WOM_CB** [Win32 Only]: Action generated when a waveform audio output device opened with the canvas window as its callback window sends an event.

    int function(Ihandle *ih, int state);

**ih**: identifier of the element that activated the event.\
**state**: 1 when the device is opened, 0 when a buffer finished playing, -1 when the device is closed.

> 
>
> ------------------------------------------------------------------------

[MAP_CB](../call/iup_map_cb.md), [UNMAP_CB](../call/iup_unmap_cb.md), [DESTROY_CB](../call/iup_destroy_cb.md), [GETFOCUS_CB](../call/iup_getfocus_cb.md), [KILLFOCUS_CB](../call/iup_killfocus_cb.md), [ENTERWINDOW_CB](../call/iup_enterwindow_cb.md), [LEAVEWINDOW_CB](../call/iup_leavewindow_cb.md), [K_ANY](../call/iup_k_any.md), [HELP_CB](../call/iup_help_cb.md): All common callbacks are supported.

[Drag & Drop](../attrib/iup_dragdrop.md) attributes and callbacks are supported.

### Notes

Some keys might remove the focus from the canvas.
To avoid this, return IUP_IGNORE in the [K_ANY](../call/iup_k_any.md) callback.
A focused canvas receives Tab, Esc, the Alt key alone and with a letter, F10, Print Screen and Pause in K_ANY and
KEYPRESS_CB. In Win32, Print Screen is reported only when it is released. In GNUstep, Print Screen and Pause are not
reported. Keys reserved by the system, such as Alt+Tab and Ctrl+Alt+Del, never reach the application.

The mouse cursor position can be programmatically controlled using the global attribute [CURSORPOS](../attrib/iup_globals.md#cursorpos).

When the canvas is displayed for the first time, the callback call order is always:

    MAP_CB()
    RESIZE_CB()
    ACTION()

When the canvas is resized, the ACTION callback is always called after the RESIZE_CB callback.

The [IupDraw](../func/iup_draw.md) API can be used to draw in the canvas.
The ACTION callback cannot be called by the application; to redraw, call [IupRedraw](../func/iup_redraw.md) or [IupUpdate](../func/iup_update.md).

### Examples

[Browse for Example Files](../../examples/)

|                                   |                                 |                                  |                                  |
|-----------------------------------|---------------------------------|----------------------------------|----------------------------------|
| GTK                               | Qt                              | Win32                            | macOS                            |
| ![](../images/iupcanvas_gtk3.png) | ![](../images/iupcanvas_qt.png) | ![](../images/iupcanvas_win.png) | ![](../images/iupcanvas_mac.png) |

### See Also

[IupGLCanvas](../ctrl/iup_glcanvas.md), [IupBackgroundBox](iup_backgroundbox.md), [IupDraw](../func/iup_draw.md)
