## IupTabs

Creates a native container for composing elements in hidden layers with only one layer visible (just like **[IupZbox](iup_zbox.md)**), but its visibility can be interactively controlled.
The interaction is done in a line of tabs with titles and arranged according to the tab type.
Also known as Notebook in native systems.

### Creation

    Ihandle* IupTabs(Ihandle* child, ...);
    Ihandle* IupTabsV(Ihandle* child, va_list arglist);
    Ihandle* IupTabsv(Ihandle** children);

**child, ...**: List of the elements that will be placed in the box.
NULL must be used to define the end of the list in C.
It can be empty, but in C must have at least the NULL terminator.

**Returns:** the identifier of the created element, or NULL if an error occurs.

### Attributes

[BGCOLOR](../attrib/iup_bgcolor.md): In Win32, the tab buttons background is always defined by the system and cannot be changed; its default also differs from the dialog background.
Default: the global attribute DLGBGCOLOR.

**CHILDOFFSET**: Allow specifying a position offset for the child. Available for native containers only.
It will not affect the natural size, and allows to position controls outside the client area.
Format "*dx*x*dy*", where *dx* and *dy* are integer values corresponding to the horizontal and vertical offsets, respectively, in pixels.
Default: 0x0.

**CHILDSIZEALL** (non-inheritable): compute the natural size using all children.
If set to NO will compute using only the current tab. Default: YES.

**COUNT** (read-only) (non-inheritable)**:** returns the number of tabs.
Same value returned by **IupGetChildCount**.

[EXPAND](../attrib/iup_expand.md) (non-inheritable): The default value is "YES".

[FGCOLOR](../attrib/iup_fgcolor.md): Tabs title color.
Not supported in EFL.
In Win32, it is applied only when SHOWCLOSE=YES or in dark mode; in FLTK, only the selected tab title is colored.
Default: the global attribute DLGFGCOLOR.

**ALLOWREORDER** (non-inheritable): enables the user to reorder tabs by dragging them.
Can be "YES" or "NO". Default: "NO".
Not supported in Motif.

**MULTILINE** [Win32 and Qt Only] (non-inheritable): Enable multiple lines of tab buttons.
This will hide the tab scroll and fits to make all tab buttons visible. Can be "YES" or "NO".
Default: "NO". It is always enabled when TABTYPE=LEFT or TABTYPE=RIGHT.

**SHOWCLOSE** (non-inheritable): enables the close button on each tab.
Default value: "NO". In Windows, the close button implies the classic visual for the control.
In macOS, the close button is at the left side of the tab.
By default, when closed the tab is hidden.
To change that behavior, use the TABCLOSE_CB callback.

**SHOWCLOSEONHOVER** [macOS Only] (non-inheritable): When SHOWCLOSE=YES, close buttons on tabs are only shown when hovering over the tab.
Can be "YES" or "NO". Default: "NO".

**TABLIST** [macOS Only] (non-inheritable): Shows a dropdown menu control in the tab bar that lists all tabs. Useful when there are too many tabs to display.
Can be "YES" or "NO". Default: "NO".

[SIZE](../attrib/iup_size.md) (non-inheritable): The default size is the smallest size that fits its largest child and all its tab buttons.
All child elements are considered even invisible ones.
When the Tabs is smaller than that (dialog SHRINK=YES), the tab bar scrolls and keeps the current tab visible.

**TABORIENTATION** (non-inheritable): Indicates the orientation of tab text, which can be "HORIZONTAL" or "VERTICAL".
Default: "HORIZONTAL". VERTICAL can be set in GTK, GTK 4, Qt, macOS and WebAssembly.
In Win32 and Haiku, VERTICAL is also available but is not set directly: it follows the TABTYPE attribute, with TABTYPE=LEFT or TABTYPE=RIGHT giving VERTICAL and TABTYPE=TOP or TABTYPE=BOTTOM giving HORIZONTAL.

**TABPADDING** (non-inheritable): internal margin of the tab title.
Works just like the MARGIN attribute of the IupHbox and IupVbox containers, but uses a different name to avoid inheritance problems.
Default value: "0x0".

**TABTYPE** (non-inheritable): Indicates the type of tab, which can be "TOP", "BOTTOM", "LEFT" or "RIGHT".
Default: "TOP".
LEFT and RIGHT are supported in Win32, GTK, GTK 4, Motif, Qt, QML, macOS and Haiku. In iOS, FLTK and Android, only TOP and BOTTOM are supported. In EFL and WinUI, only TOP is supported.
It can be changed after map in GTK, GTK 4, Motif, macOS, iOS, Android and WebAssembly; in Win32, Qt, QML, FLTK and Haiku, it is set only before mapping.
In Win32, TABTYPE=LEFT or TABTYPE=RIGHT also sets MULTILINE=YES and TABORIENTATION=VERTICAL, and TABTYPE=TOP or TABTYPE=BOTTOM sets TABORIENTATION=HORIZONTAL.
In Win32, when not TOP the visual style is removed from the tabs.

#### Tab Attributes

**TABIMAGEid** (non-inheritable): image name to be used in the respective tab.
Use [IupSetHandle](../func/iup_sethandle.md) or [IupSetAttributeHandle](../func/iup_setattributehandle.md) to associate an image to a name. id starts at 0.
See also [IupImage](iup_image.md). In Motif, the image is shown only if **TABTITLEid** is NULL.
In Windows and Motif, set the BGCOLOR attribute before setting the image.
When set after map will update the TABIMAGE attribute on the respective child.

**TABIMAGESIZE** (non-inheritable): target size for tab icons, as "WxH",
"N" (NxN), or "NATIVE" to keep the source size. Default: font-derived.
Images larger than the box are downscaled with aspect preserved.

**TABVISIBLEid** (non-inheritable): Allows to hide a tab. id starts at 0.
When a tab is hidden the tabs indices are not changed. Can be YES or NO. Default: YES.

**TABTITLEid** (non-inheritable): Contains the text to be shown in the respective tab title. id starts at 0.
If this value is NULL, it will remain empty.
The "&" character can be used to define a mnemonic, the next character will be used as a key.
Use "&&" to show the "&" character instead of defining a mnemonic.
The tab can be selected from any control in the dialog using the "Alt+key" combination.
When set after map it will update the TABTITLE attribute on the respective child.

**TABTIPid** (non-inheritable): tooltip text shown when the cursor hovers over the respective tab. id starts at 0.

**TABFORECOLORid** (non-inheritable): text color of the respective tab title, in the format "r g b". id starts at 0.
When NULL, the title uses FGCOLOR. Default: NULL.
When set after map it will update the TABFORECOLOR attribute on the respective child.
In Win32, setting it makes the tabs owner-drawn, as with SHOWCLOSE=YES.
Not supported in iOS.

#### Current Tab

**VALUE** (non-inheritable): Changes the current tab by its name.
The value passed must be the name of one of the elements contained in the tabs.
Use [IupSetHandle](../func/iup_sethandle.md) or [IupSetAttributeHandle](../func/iup_setattributehandle.md) to associate a child to a name.

**VALUE_HANDLE** (non-inheritable): Changes the current tab by its handle.
The value passed must be the handle of a child contained in the tabs.
When the tabs are created, the first element inserted is set as the visible child.

**VALUEPOS** (non-inheritable): Changes the current tab by its position, starting at 0.
When the tabs are created, the first element inserted is set as the visible child.
In GTK, inside the callback the returned value is still the previous one.

> 
>
> ------------------------------------------------------------------------

[ACTIVE](../attrib/iup_active.md), [FONT](../attrib/iup_font.md), [SCREENPOSITION](../attrib/iup_screenposition.md), [POSITION](../attrib/iup_position.md), [CLIENTSIZE](../attrib/iup_clientsize.md), [CLIENTOFFSET](../attrib/iup_clientoffset.md), [MINSIZE](../attrib/iup_minsize.md), [MAXSIZE](../attrib/iup_maxsize.md), [WID](../attrib/iup_wid.md), [TIP](../attrib/iup_tip.md), [RASTERSIZE](../attrib/iup_rastersize.md), [ZORDER](../attrib/iup_zorder.md), [VISIBLE](../attrib/iup_visible.md), [THEME](../attrib/iup_theme.md): also accepted.

### Attributes (at Children)

[FLOATING](../attrib/iup_floating.md) (non-inheritable) **(at children only)**: If a child has FLOATING=YES then its size and position will be ignored by the layout processing.
Default: "NO".

**TABTITLE** (non-inheritable) **(at children only)**: Same as **TABTITLEid** but set in each child.
Works only if set before the child is added to the tabs.

**TABIMAGE** (non-inheritable) **(at children only)**: Same as **TABIMAGEid** but set in each child.
Works only if set before the child is added to the tabs.

**TABFORECOLOR** (non-inheritable) **(at children only)**: Same as **TABFORECOLORid** but set in each child.
Works only if set before the child is added to the tabs.

### Callbacks

**TABCHANGE_CB**: Callback called when the user changes the current tab.
It is not called when the current tab is programmatically changed or removed.

    int function(Ihandle* ih, Ihandle* new_tab, Ihandle* old_tab);

**ih**: identifier of the element that activated the event.\
**new_tab**: the new tab selected by the user\
**old_tab**: the previously selected tab

**TABCHANGEPOS_CB**: Callback called when the user changes the current tab.
Called only when TABCHANGE_CB is not defined.

    int function(Ihandle* ih, int new_pos, int old_pos);

**ih**: identifier of the element that activated the event.\
**new_pos**: the new tab position selected by the user\
**old_pos**: the previously selected tab position

**TABCLOSE_CB**: Callback called when the user clicks on the close button.
Called only when SHOWCLOSE=YES.

    int function(Ihandle* ih, int pos);

**ih**: identifier of the element that activated the event.\
**pos**: the tab position

**Returns**: the tab will be hidden if the callback returns IUP_DEFAULT or if it does not exist.
If IUP_CONTINUE is returned the tab is removed and its children are destroyed.
If IUP_IGNORE is returned does nothing.

**FOCUS_CB**: Called when a child of the container gets or loses the focus.
It is called only if PROPAGATEFOCUS is defined in the child.

    int function(Ihandle *ih, int focus);

**ih**: identifier of the element that activated the event.\
**focus**: is non-zero if the child is getting the focus, is zero if it is losing the focus.

**RIGHTCLICK_CB**: Callback called when the user clicks on some tab using the right mouse button.
Not supported in Android and iOS.

    int function(Ihandle* ih, int pos);

**ih**: identifier of the element that activated the event.\
**pos**: the tab position

**REORDER_CB**: Callback called when the user reorders a tab by dragging it to a new position.
Called only when ALLOWREORDER=YES. Not supported in Motif.

    int function(Ihandle* ih, int old_pos, int new_pos);

**ih**: identifier of the element that activated the event.\
**old_pos**: the original tab position before the reorder (0-based, as in VALUEPOS).\
**new_pos**: the new tab position after the reorder (0-based, as in VALUEPOS).

**Returns**: if IUP_IGNORE is returned the reorder is rejected and the tab returns to its original position.

>
>
> ------------------------------------------------------------------------

[MAP_CB](../call/iup_map_cb.md), [UNMAP_CB](../call/iup_unmap_cb.md), [DESTROY_CB](../call/iup_destroy_cb.md), [GETFOCUS_CB](../call/iup_getfocus_cb.md), [KILLFOCUS_CB](../call/iup_killfocus_cb.md), [ENTERWINDOW_CB](../call/iup_enterwindow_cb.md), [LEAVEWINDOW_CB](../call/iup_leavewindow_cb.md), [K_ANY](../call/iup_k_any.md), [HELP_CB](../call/iup_help_cb.md): All common callbacks are supported.

### Notes

The Tabs can be created with no children and be dynamically filled using [IupAppend](../func/iup_append.md).

An IupTabs without tabs takes no space and draws nothing, not even the tab strip. The strip appears when the first tab is added and the layout is refreshed with [IupRefresh](../func/iup_refresh.md). VISIBLE keeps the value set by the application.

The ENTERWINDOW_CB and LEAVEWINDOW_CB callbacks are called only when the mouse enters or leaves the tabs buttons area.

Its children automatically receive a name when the child is appended or inserted into the tabs.

Differently from **IupZbox**, **IupTabs** does NOT depend on the VISIBLE attribute.

When the current tab is removed or hidden, the nearest visible tab to its right becomes the current tab, or the nearest visible tab to its left when there is none to the right.
Appending or inserting a tab does not change the current tab.

In GTK, when the tabs buttons are scrolled, the current tab is also changed.

Changing the current tab usually does not change the focus.
To control the focus, call **IupSetFocus** in the TABCHANGE_CB callback.
This does not work in GTK and Motif, where the system sets the focus after the callback is called.

There is no attribute to disable a single tab.

### Utility Functions

These functions can be used to set and get attributes from the element:

    void  IupSetAttributeId(Ihandle *ih, const char* name, int id, const char* value);
    char* IupGetAttributeId(Ihandle *ih, const char* name, int id);
    int   IupGetIntId(Ihandle *ih, const char* name, int id);
    float IupGetFloatId(Ihandle *ih, const char* name, int id);
    void  IupSetfAttributeId(Ihandle *ih, const char* name, int id, const char* format, ...);
    void  IupSetIntId(Ihandle* ih, const char* name, int id, int value);
    void  IupSetFloatId(Ihandle* ih, const char* name, int id, float value);

They work just like the respective traditional set and get functions.
But the attribute string is complemented with the id value. For ex:

    IupSetAttributeId(ih, "TABTITLE", 3, value) == IupSetAttribute(ih, "TABTITLE3", value)

But these functions are faster than the traditional functions because they do not need to parse the attribute name string and the application does not need to concatenate the attribute name with the id.

### Examples

[Browse for Example Files](../../examples/)


|                                 |                               |                                |                                |
|---------------------------------|-------------------------------|--------------------------------|--------------------------------|
| GTK                             | Qt                            | Win32                          | macOS                          |
| ![](../images/iuptabs_gtk3.png) | ![](../images/iuptabs_qt.png) | ![](../images/iuptabs_win.png) | ![](../images/iuptabs_mac.png) |

### See Also

[IupFlatTabs](../ctrl/iup_flattabs.md), [IupZbox](iup_zbox.md)
