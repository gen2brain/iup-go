## HWHEEL_CB

Action generated when the mouse wheel is moved horizontally (a tilt wheel, a horizontal wheel or horizontal
trackpad scrolling).
If this callback is not defined, the horizontal wheel will automatically scroll the canvas in the horizontal
direction, and the SCROLL_CB callback if defined will be called.

### Callback

    int function(Ihandle *ih, float delta, int x, int y, char *status);

**ih**: identifier of the element that activated the event.\
**delta**: the amount the wheel was moved in notches. Positive is towards the left, as a positive delta of
[WHEEL_CB](../call/iup_wheel_cb.md) is towards the top.\
**x**, **y**: position in the canvas where the event has occurred, in pixels.\
**status**: status of mouse buttons and certain keyboard keys at the moment the event was generated.
The same macros used for [BUTTON_CB](../call/iup_button_cb.md) can be used for this status.

### Notes

The delta follows the same rules as in [WHEEL_CB](../call/iup_wheel_cb.md).

### Affects

[IupCanvas](../elem/iup_canvas.md), [IupGLCanvas](../ctrl/iup_glcanvas.md)
