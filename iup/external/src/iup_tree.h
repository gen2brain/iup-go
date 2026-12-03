/** \file
 * \brief Tree control (not exported API)
 *
 * See Copyright Notice in iup.h
 */

/** \defgroup drvtree Driver Tree Interface
 * \ingroup drv */

#ifndef __IUP_TREE_H
#define __IUP_TREE_H

#ifdef __cplusplus
extern "C" {
#endif

/* Kinds of node */
#define ITREE_BRANCH        0
#define ITREE_LEAF          1

#define ITREE_MARK_SINGLE 0
#define ITREE_MARK_MULTIPLE 1

#define ITREE_UPDATEIMAGE_LEAF      1
#define ITREE_UPDATEIMAGE_COLLAPSED 2
#define ITREE_UPDATEIMAGE_EXPANDED  3

/** \addtogroup drvtree
 * @{ */
IUP_SDK_API void iupdrvTreeInitClass(Iclass* ic);
IUP_SDK_API void iupdrvTreeAddNode(Ihandle* ih, int id, int kind, const char* title, int add);
IUP_SDK_API void iupdrvTreeUpdateMarkMode(Ihandle* ih);
IUP_SDK_API void iupdrvTreeAddBorders(Ihandle* ih, int* w, int* h);
/** @} */

char* iupTreeGetSpacingAttrib(Ihandle* ih);

#if defined(GTK_MAJOR_VERSION)
typedef char InodeHandle;   /* should be void, but we use char to force compiler checks */
#elif defined(XmVERSION)
typedef struct _WidgetRec InodeHandle;
#elif defined(WINVER)
typedef struct _TREEITEM InodeHandle;
#elif defined(__APPLE__) || defined(IUP_USE_COCOA)
typedef void InodeHandle;   /* should be id, but don't want Obj-C in C header, and don't want id* */
#else
typedef struct _InodeData InodeHandle;
#endif

typedef struct _InodeData
{
  InodeHandle* node_handle;  /* HTREEITEM (Windows), Widget (Motif), user_data (model-specific GTK), id (Apple) */
  void* userdata;
} InodeData;

typedef int (*iupTreeNodeFunc)(Ihandle* ih, InodeHandle* node_handle, int id, void* userdata);
int iupTreeForEach(Ihandle* ih, iupTreeNodeFunc func, void* userdata);
InodeHandle* iupTreeGetNode(Ihandle* ih, int id);
InodeHandle* iupTreeGetNodeFromString(Ihandle* ih, const char* name_id);
int iupTreeFindNodeId(Ihandle* ih, InodeHandle* node_handle);
int iupTreeGetBrother(Ihandle* ih, int id, const char* which);  /* NEXT, PREVIOUS, FIRST or LAST by node order and DEPTH, -1 if none */

/* SHOWRENAME: 0 = NO, 1 = YES (click twice, F2 and RENAME), 2 = KEY (F2 and RENAME only) */
int iupTreeShowRenameValue(const char* value);
char* iupTreeGetShowRenameAttrib(Ihandle* ih);

/** \addtogroup drvtree
 * @{ */
IUP_SDK_API InodeHandle* iupdrvTreeGetFocusNode(Ihandle* ih);
IUP_SDK_API int iupdrvTreeTotalChildCount(Ihandle* ih, InodeHandle* node_handle);
IUP_SDK_API void iupdrvTreeDragDropCopyNode(Ihandle* src, Ihandle* dst, InodeHandle* itemSrc, InodeHandle* itemDst);
/** @} */

void iupTreeSelectLastCollapsedBranch(Ihandle* ih, int* last_id);
IUP_SDK_API void iupTreeReportMarks(Ihandle* ih, int report);
void iupTreeDelFromCache(Ihandle* ih, int id, int count);
void iupTreeIncCacheMem(Ihandle* ih);
void iupTreeAddToCache(Ihandle* ih, int add, int kindPrev, InodeHandle* prevNode, InodeHandle* node_handle);
void iupTreeCopyMoveCache(Ihandle* ih, int id_src, int id_new, int count, int is_copy);

/* Structure of the tree */
struct _IcontrolData
{
  int mark_mode,
      add_expanded,
      show_dragdrop,
      show_rename,
      show_toggle,
      stamp,    /* GTK only */
      spacing;

  void* def_image_leaf;       /* Default image leaf */
  void* def_image_collapsed;  /* Default image collapsed */
  void* def_image_expanded;   /* Default image expanded */

  void* def_image_leaf_mask;       /* Motif Only */
  void* def_image_collapsed_mask;
  void* def_image_expanded_mask;

  InodeData* node_cache;   /* given the id returns node native handle and user_data */
  int node_cache_max, node_count;
};


#ifdef __cplusplus
}
#endif

#endif
