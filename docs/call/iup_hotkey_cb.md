## HOTKEY_CB

Global callback called when a system-wide hot key registered with the global attribute HOTKEYS is pressed, in any
application.

### Callback

    int function(int key);

**key**: code of the pressed key, the same code K_ANY receives. See the [Keyboard Codes](../attrib/iup_keyboard_codes.md)
table.

**Returns**: IUP_CLOSE will be processed.

### Notes

It can only be set using **IupSetFunction**("HOTKEY_CB", func).
The keys are registered with the global attribute [HOTKEYS](../attrib/iup_globals.md#hotkeys).

### See Also

[IupSetFunction](../func/iup_setfunction.md), [K_ANY](iup_k_any.md)
