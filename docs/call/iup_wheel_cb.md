## WHEEL_CB

Action generated when the mouse wheel is rotated.
If this callback is not defined, the wheel will automatically scroll the canvas in the vertical direction by some lines, the SCROLL_CB callback if defined will be called with the IUP_SBDRAGV operation.

### Callback

    int function(Ihandle *ih, float delta, int x, int y, char *status);

**ih**: identifier of the element that activated the event.\
**delta**: the amount the wheel was rotated in notches.\
**x**, **y**: position in the canvas where the event has occurred, in pixels.\
**status**: status of mouse buttons and certain keyboard keys at the moment the event was generated.
The same macros used for [BUTTON_CB](../call/iup_button_cb.md) can be used for this status.

### Notes

Only the vertical wheel is reported; in IupCanvas the horizontal wheel is reported by
[HWHEEL_CB](../call/iup_hwheel_cb.md).

In GTK and GTK 4, delta is 1 or -1 for a wheel and fractional for smooth scrolling devices such as touchpads.
In Motif, FLTK, EFL, Haiku and WebAssembly, delta is always 1 or -1.
In Win32, WinUI, Qt and QML, delta is normalized in WHEEL_DELTA units (1 per notch typical, fractional or 2 and more on some devices).
In macOS and iOS, delta can be fractional (precision or trackpad scrolling reports sub-notch values).
In macOS, the sign follows the system scroll direction setting (natural scrolling).

### Affects

[IupCanvas](../elem/iup_canvas.md), [IupGLCanvas](../ctrl/iup_glcanvas.md), [IupText](../elem/iup_text.md)
