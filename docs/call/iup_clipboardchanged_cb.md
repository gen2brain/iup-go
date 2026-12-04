## CLIPBOARDCHANGED_CB

Global callback called when the contents of the system clipboard change.

### Callback

    int function(void);

**Returns**: IUP_CLOSE will be processed.

### Notes

It can only be set using **IupSetFunction**("CLIPBOARDCHANGED_CB", func).
The clipboard is watched only while the callback is set; set it to NULL to stop watching.

It is called for changes made by other applications and by the application itself.
Only the clipboard is watched, not the PRIMARY selection.
It can be called more than once for a single change: in Windows when an application stores each format separately, and in GTK 4 while the formats of the new contents are being received.
Use an [IupClipboard](../elem/iup_clipboard.md) inside the callback to read the new contents.

In macOS and GNUstep, the clipboard is checked twice per second, so the callback can be called up to half a second after the change.
In GNUstep, changes are reported when a GNUstep application changes the clipboard and when another application takes it over from one; changes between other applications are not reported.
In FLTK, changes made by the application itself are not reported.
In Wayland, a change made by another application is received only while the application has the keyboard focus, so it is reported when the application gets the focus.
In iOS, a change made while the application was in the background is reported when it becomes active again.
Not supported in WebAssembly.

### See Also

[IupSetFunction](../func/iup_setfunction.md), [IupClipboard](../elem/iup_clipboard.md)
