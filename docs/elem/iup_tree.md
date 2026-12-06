## IupTree

Creates a tree containing nodes of branches or leaves.
Both branches and leaves can have an associated text and image.

The branches can be expanded or collapsed.
When a branch is expanded, its immediate children are visible, and when it is collapsed they are hidden.

The leaves can generate "executed" or "renamed" actions, branches can only generate a "renamed" action.

The focus node is the node with the focus rectangle, marked nodes have their background inverted.

### Creation

    Ihandle* IupTree(void);

**Returns:** the identifier of the created element, or NULL if an error occurs.

### Attributes

#### [General](iup_tree_attrib.md#general)

AUTOREDRAW, BGCOLOR, COUNT, EXPAND, FGCOLOR, INDENTATION, RASTERSIZE, SPACING, TOPITEM, VISIBLECOLUMNS, VISIBLELINES

#### [Expanders](iup_tree_attrib.md)

HIDELINES, HIDEBUTTONS

#### [Nodes](iup_tree_attrib.md)

CHILDCOUNT, TOTALCHILDCOUNT, COLOR, DEPTH, KIND, PARENT, STATE, TITLE, TITLEFONT, USERDATA

#### [Toggle](iup_tree_attrib.md)

SHOWTOGGLE, EMPTYAS3STATE, TOGGLEVALUE, TOGGLEVISIBLE

#### [Images](iup_tree_attrib.md)

IMAGE, IMAGEEXPANDED, IMAGELEAF, IMAGEBRANCHCOLLAPSED, IMAGEBRANCHEXPANDED

#### [Focus](iup_tree_attrib.md#focus)

VALUE, CANFOCUS, PROPAGATEFOCUS

#### [Marks](iup_tree_attrib.md#marks)

MARK, MARKED, MARKEDNODES, MARKMODE, MARKSTART, MARKWHENTOGGLE

#### [Hierarchy](iup_tree_attrib.md)

ADDEXPANDED, ADDROOT, ADDLEAF, ADDBRANCH, COPYNODE, DELNODE, EXPANDALL, INSERTLEAF, INSERTBRANCH, MOVENODE

#### [Editing](iup_tree_attrib.md#editing)

RENAME, RENAMECARET, RENAMESELECTION, RENAMETEXT, SHOWRENAME

#### [Drag&Drop](iup_tree_attrib.md#dragdrop)

DRAGDROPTREE, DROPFILESTARGET, DROPEQUALDRAG, SHOWDRAGDROP

**CONTEXTMENU** [macOS Only] (non-inheritable): Sets a custom context (right-click) menu for the control. The value is an IUP menu handle.
Set to a menu handle to replace the default system context menu, or set to NULL to disable the context menu entirely.
If never set, the default system context menu is shown.
The menu is destroyed when the control is unmapped or destroyed, so a menu cannot be shared between controls.

[Drag & Drop](../attrib/iup_dragdrop.md) attributes and callbacks are supported, but SHOWDRAGDROP must be set to NO.

### [Callbacks](iup_tree_cb.md)

**SELECTION_CB**: Action generated when a node is selected or deselected.\
**MULTISELECTION_CB**: Action generated when multiple nodes are selected with the mouse and the shift key pressed.\
**MULTIUNSELECTION_CB**: Action generated before multiple nodes are unselected in one single operation.\
**BRANCHOPEN_CB**: Action generated when a branch is expanded.\
**BRANCHCLOSE_CB**: Action generated when a branch is collapsed.\
**EXECUTELEAF_CB**: Action generated when a leaf is executed.\
**EXECUTEBRANCH_CB**: Action generated when a branch is executed.\
**SHOWRENAME_CB**: Action generated before a node is renamed.\
**RENAME_CB**: Action generated after a node is renamed.\
**DRAGDROP_CB**: Action generated when an internal drag & drop is executed.\
**NODEREMOVED_CB**: Action generated when a node is about to be removed.\
**RIGHTCLICK_CB**: Action generated when the right mouse button is pressed over a node.\
**TOGGLEVALUE_CB**: Action generated when the toggle's state was changed.
The callback also receives the new toggle's state.

### Notes

#### Hierarchy

Branches can contain other branches or leaves. When ADDROOT=YES, the tree has initially one branch, the **root**.
The first node always has id=0 and depth=0.
The tree nodes have a sequential identification number (id), starting by the first, with id=0, and increases for each node independent of the node depth.
The following picture illustrates the numbering of the nodes in a tree.

![](../images/iuptree.png)\
**Tree nodes and Ids**

Each node must be added individually, and the tree can be created in several ways because the action attributes ADD* and INSERT* use an existing node to position the new node.
The following pseudocode initializes the tree from top to bottom sequentially:

    TITLE0 = "Figures"
      ADDLEAF0 = "Other"    // Use the previous node as reference
      ADDBRANCH1 = "triangle"
        ADDLEAF2 = "equilateral"
        ADDLEAF3 = "isosceles"
        ADDLEAF4 = "scalene"
      INSERTBRANCH2 = "parallelogram"  // Use the previous node at the same depth as reference
        ADDLEAF6 = "square"
        ADDLEAF7 = "diamond"
      INSERTBRANCH6 = "2D"
      INSERTBRANCH9 = "3D"

The following pseudo code initializes the tree from bottom to top sequentially (except for branches), and also uses the focus node:

    VALUE = 0  // Set the focus node at the first (default for a new element)
    TITLE = "Figures"
    ADDBRANCH = "3D"
    ADDBRANCH = "2D"
    ADDBRANCH = "parallelogram"
    ADDLEAF1 = "diamond"
    ADDLEAF1 = "square"
    ADDBRANCH = "triangle"
    ADDLEAF1 = "scalene"
    ADDLEAF1 = "isosceles"
    ADDLEAF1 = "equilateral"
    ADDLEAF = "Other"

In both cases, the initialization of the tree depends on the order of the operations.
The ADD* and INSERT* attributes are ignored before map, so the initialization must be performed after the tree is mapped.

Scrollbars are automatically displayed if the tree is greater than its display area.

The first node added to an empty tree will always be the focus node.

#### Manipulation

Node insertion or removal is done by means of attributes.
It is allowed to remove nodes and branches inside callbacks associated to opening or closing branches.

Nodes and branches can be inserted on demand when the parent branch is opened, allowing a larger IupTree without too much overhead.
When the parent branch is closed, the subtree can be removed.
The subtree must have at least 1 node, so the branch can be opened and closed, empty branches cannot be opened.

To filter the nodes, remove them with DELNODEid=CHILDREN and add the matching nodes again in order, each one after
the last added node. In Windows, set AUTOREDRAW=NO during the changes.
For a large tree, [IupFlatTree](../ctrl/iup_flattree.md) with AUTOREDRAW=NO is faster.

#### User Data

The node id does not always correspond to the same node as the tree is modified.
For example, an id=2 will always refer to the third node in the tree, so when a node is added before the third node, the node with id=2 will now refer to the new node, and the old node will now have id=3.
Each node can store a user data pointer uniquely identifying the node.
To set or retrieve the user data of a node use the **USERDATAid** attribute, or the **Extra Functions** below to associate a user data to a node and to find a node given its user data.

#### Images

IupTree has three types of images: one associated to the leaf, one to the collapsed branch and the other to the expanded branch.
Each image can be changed, both globally and individually.

The predefined images used in IupTree can be obtained with IupGetHandle.
The names of the predefined images are: IMGLEAF, IMGCOLLAPSED, IMGEXPANDED, IMGBLANK (blank sheet of paper) and IMGPAPER (written sheet of paper).
By default:

    "IMAGELEAF" uses "IMGLEAF"
    "IMAGEBRANCHCOLLAPSED" uses "IMGCOLLAPSED"
    "IMAGEBRANCHEXPANDED" uses "IMGEXPANDED"

    "IMGBLANK" and "IMGPAPER" are designed for use as "IMAGELEAF"

In Windows, IMAGELEAF, IMAGEBRANCHCOLLAPSED and IMAGEBRANCHEXPANDED must have the same size.
In other systems only IMAGEBRANCHCOLLAPSED and IMAGEBRANCHEXPANDED must have the same size.
In Windows, IMAGELEAF defines the size available for the image on all nodes.

IMGEMPTY can be used as branches or leaves to clear the image (a totally transparent image).

#### Simple Marking

It is the default operation mode (MARKMODE=SINGLE). In this mode, only one node can be selected.

#### Multiple Marking

IupTree allows marking several nodes simultaneously using the Shift and Control keys.
To use multiple marking set MARKMODE=MULTIPLE.
In GTK, GTK 4, Qt and QML, when MARKMODE=MULTIPLE multiple nodes can also be selected using a rubber band, controlled by the RUBBERBAND attribute. In GTK this requires SHOWDRAGDROP=NO.

When a user keeps the Control key pressed, the individual marking mode is used.
This way, the focus node can be modified without changing the marked node.
The space bar reverses a node marking.

When the user keeps the Shift key pressed, the block marking mode is used.
This way, all nodes between the focus node and the initial node are marked, and all others are unmarked.
The initial node is changed every time a node is marked without the Shift key being pressed.
This happens when any movement is done without Shift or Control keys being pressed, or when the space bar is pressed together with Control.

#### Navigation

Using the keyboard:

- **Arrow Up/Down**: Moves the focus node to the neighbor node, according to the arrow direction. If **Shift** is pressed and MARKMODE=MULTIPLE, a continuous range of nodes is selected.
- **Home/End**: Moves the focus node to the first/last node.
- **Page Up/Page Down**: Moves the focus node to the node one visible page above/below the focus node.
- **Enter**: If the focus node is an expanded branch, it is collapsed; if it is a collapsed branch, it is expanded; if it is a leaf, it is executed.
- **Ctrl+Arrow Up/Down**: Moves only the focus node.
- **Ctrl+Space**: Marks or unmarks the node at focus.
- **F2**: Calls the rename callback or invokes the in place rename.
- **Esc**: Cancels the in place rename.

In Motif when pressing Tab, the focus goes to the next visible node, if there is no next visible node, then the next control in the dialog receives the focus.
In other drivers, the focus goes directly to the next control.

Using the left mouse button:

- **Clicking a node**: Moves the focus node to the clicked node.
- **Clicking a (-/+) box**: Makes the branch to the right of the (-/+) box collapse/expand.
- **Double-clicking a node**: Moves the focus node to the clicked node. If the node is an expanded branch, it is collapsed; if it is a collapsed branch, it is expanded; if it is a leaf, it is executed.
- **Clicking twice a node**: Calls the rename callback or invokes the in place rename.
- **Clicking and dragging a node**: if SHOWDRAGDROP=YES starts a drag. When mouse is released, the DRAGDROP_CB callback is called. If the callback does not exist or if it returns IUP_CONTINUE then the node is moved to the new position. If Ctrl is pressed then the node is copied instead of moved.

#### Removing a Node with "Del"

By default, the Del key is not processed. It can be implemented using a simple K_ANY callback:

    int k_any(Ihandle* ih, int c)
    {
      if (c == K_DEL)
       IupSetAttribute(ih,"DELNODE","MARKED");
      return IUP_CONTINUE;
    }

#### Dragging Several Marked Nodes

SHOWDRAGDROP moves one node. To drag all the marked nodes of a tree with MARKMODE=MULTIPLE, use the generic [Drag & Drop](../attrib/iup_dragdrop.md) on the tree itself: set DRAGSOURCE, DROPTARGET, DRAGTYPES and DROPTYPES, send MARKEDNODES in DRAGDATA_CB, and in DROPDATA_CB find the drop node with [IupConvertXYToPos](../func/iup_convertxytopos.md) and move the nodes, for instance with MOVENODEid.

Pressing a marked node keeps the other marked nodes, so the drag carries all of them; a click without a drag then marks only the clicked node. In Haiku, the first click keeps the marked nodes and a second click marks only the clicked node.

    void app_move_nodes(Ihandle* ih, const char* marked, int drop_id);

    static char* drag_nodes = NULL;

    int dragbegin_cb(Ihandle* ih, int x, int y)
    {
      free(drag_nodes);
      drag_nodes = strdup(IupGetAttribute(ih, "MARKEDNODES"));
      return IUP_DEFAULT;
    }

    int dragdatasize_cb(Ihandle* ih, char* type)
    {
      return (int)strlen(drag_nodes) + 1;
    }

    int dragdata_cb(Ihandle* ih, char* type, void* data, int size)
    {
      memcpy(data, drag_nodes, size);
      return IUP_DEFAULT;
    }

    int dropdata_cb(Ihandle* ih, char* type, void* data, int size, int x, int y)
    {
      const char* marked = (const char*)data;
      int drop_id = IupConvertXYToPos(ih, x, y);
      app_move_nodes(ih, marked, drop_id);
      return IUP_DEFAULT;
    }

### Extra Functions

**IupTree** has functions that allow associating a pointer (or a user defined id) to a node.
The functions receive the id of the node and the pointer (userid); even if the node's id changes later on, the userid will still be associated with the given node.

**IupTree** shares the same functions with **IupFlatTree**.

------------------------------------------------------------------------

    int IupTreeSetUserId(Ihandle *ih, int id, void *userid);

**ih**: Identifier of the interface element.\
**id**: Node identifier.\
**userid**: User pointer to be associated with the node.
Use NULL to remove the association.

Returns a non-zero value if the node was found.

Associates a userid with a given id. If the id of the node is changed, the userid remains the same.

    void* IupTreeGetUserId(Ihandle *ih, int id);

**ih**: Identifier of the interface element.\
**id**: Node identifier.

Returns the pointer associated to the node or NULL if none was associated.
**IupTreeSetUserId** must have been called for the node with the given id.

    int IupTreeGetId(Ihandle *ih, void *userid);

**ih**: Identifier of the interface element.\
**userid**: Pointer associated to the node.

Returns the id of the node that has the userid on success or -1 if not found.
**IupTreeSetUserId** must have been called with the same userid.

------------------------------------------------------------------------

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
The attribute string is complemented with the id value. For example:

    IupSetAttributeId(ih, "KIND", 30, value) == IupSetAttribute(ih, "KIND30", value)
    IupSetAttributeId(ih, "ADDLEAF", 10, value) == IupSetAttribute(ih, "ADDLEAF10", value)

These functions are faster than the traditional functions because they do not parse the attribute name string and the application does not concatenate the attribute name with the id.

------------------------------------------------------------------------

### Examples

[Browse for Example Files](../../examples/)

|                                 |                               |                                |                                |
|---------------------------------|-------------------------------|--------------------------------|--------------------------------|
| GTK                             | Qt                            | Win32                          | macOS                          |
| ![](../images/iuptree_gtk3.png) | ![](../images/iuptree_qt.png) | ![](../images/iuptree_win.png) | ![](../images/iuptree_mac.png) |

### See Also

[IupFlatTree](../ctrl/iup_flattree.md), [IupList](iup_list.md), [IupTable](iup_table.md)

