/** \file
 * \brief WinUI Driver - Tree Control
 *
 * Uses WinUI TreeView control.
 *
 * See Copyright Notice in "iup.h"
 */

#include <cstdlib>
#include <cstring>
#include <cmath>
#include <algorithm>
#include <vector>

extern "C" {
#include "iup.h"
#include "iupcbs.h"
#include "iup_object.h"
#include "iup_attrib.h"
#include "iup_str.h"
#include "iup_drv.h"
#include "iup_drvfont.h"
#include "iup_tree.h"
#include "iup_image.h"
#include "iup_key.h"
#include "iup_drvinfo.h"
}

#include <winrt/Microsoft.UI.Xaml.Automation.h>

#include "iupwinui_drv.h"

#include <winrt/Windows.ApplicationModel.DataTransfer.h>

using namespace winrt;
using namespace Microsoft::UI::Xaml;
using namespace Microsoft::UI::Xaml::Controls;
using namespace Microsoft::UI::Xaml::Input;
using namespace Microsoft::UI::Xaml::Markup;
using namespace Microsoft::UI::Xaml::Media;
using namespace Microsoft::UI::Xaml::Media::Imaging;
using namespace Windows::Foundation;
using namespace Windows::Foundation::Collections;
using namespace Windows::UI::Text;
using namespace Windows::ApplicationModel::DataTransfer;


static TreeView winuiTreeGetTreeView(Ihandle* ih)
{
  return winuiGetHandle<TreeView>(ih);
}

static int winuiTreeFindNodeId(Ihandle* ih, TreeViewNode const& node)
{
  if (!node)
    return -1;

  return iupTreeFindNodeId(ih, static_cast<InodeHandle*>(winrt::get_abi(node)));
}

static void winuiTreeReleaseCacheNodes(Ihandle* ih, int id, int count)
{
  for (int i = 0; i < count; i++)
  {
    InodeHandle* handle = ih->data->node_cache[id + i].node_handle;
    if (handle)
    {
      IInspectable release{nullptr};
      winrt::attach_abi(release, handle);
    }
  }
}

static TreeViewNode winuiTreeGetNode(Ihandle* ih, int id)
{
  InodeHandle* handle = iupTreeGetNode(ih, id);
  if (!handle)
    return nullptr;

  TreeViewNode node{nullptr};
  winrt::copy_from_abi(node, handle);
  return node;
}

static IVector<TreeViewNode> winuiTreeGetSiblings(Ihandle* ih, TreeViewNode const& node)
{
  TreeViewNode parent = node.Parent();
  if (parent)
    return parent.Children();
  return winuiTreeGetTreeView(ih).RootNodes();
}

static void winuiTreeSetFocus(Ihandle* ih, int id);

static void winuiTreeSetNodeProperties(TreeViewNode const& node, std::initializer_list<std::pair<hstring, IInspectable>> values)
{
  auto oldPs = node.Content().try_as<Windows::Foundation::Collections::PropertySet>();
  if (!oldPs)
    return;

  Windows::Foundation::Collections::PropertySet newPs;
  for (auto const& pair : oldPs)
    newPs.Insert(pair.Key(), pair.Value());
  for (auto const& v : values)
    newPs.Insert(v.first, v.second);
  node.Content(newPs);
}

static int winuiTreeGetNodeToggleState(TreeViewNode const& node, bool* hidden)
{
  auto ps = node.Content().try_as<Windows::Foundation::Collections::PropertySet>();
  if (hidden)
    *hidden = ps && ps.HasKey(L"ToggleHidden") && unbox_value<bool>(ps.Lookup(L"ToggleHidden"));
  if (!ps || !ps.HasKey(L"ToggleState"))
    return 0;
  return unbox_value<int>(ps.Lookup(L"ToggleState"));
}

static void winuiTreeUpdateToggle(Ihandle* ih, TreeViewNode const& node, int state, bool hidden)
{
  bool mixed = !hidden && state == -1;
  bool empty_as_3state = hidden && iupAttribGetBoolean(ih, "EMPTYAS3STATE");

  winuiTreeSetNodeProperties(node, {
    { L"ToggleState", box_value(state) },
    { L"ToggleHidden", box_value(hidden) },
    { L"ToggleChecked", box_value(state == 1) },
    { L"ToggleVisible", box_value((hidden || mixed) ? Visibility::Collapsed : Visibility::Visible) },
    { L"Toggle3Visible", box_value((mixed || empty_as_3state) ? Visibility::Visible : Visibility::Collapsed) },
    { L"Toggle3Click", box_value(mixed) } });
}

static void winuiTreeToggleTapped(Ihandle* ih, IInspectable const& original_source)
{
  DependencyObject current = original_source.try_as<DependencyObject>();
  CheckBox check{ nullptr };
  while (current)
  {
    if (!check)
      check = current.try_as<CheckBox>();

    TreeViewItem tvi = current.try_as<TreeViewItem>();
    if (tvi)
    {
      if (!check || !check.IsHitTestVisible())
        return;

      TreeView tv = winuiTreeGetTreeView(ih);
      TreeViewNode node = tv ? tv.NodeFromContainer(tvi) : nullptr;
      if (!node)
        return;

      bool hidden;
      int state = winuiTreeGetNodeToggleState(node, &hidden);
      if (hidden)
        return;

      if (ih->data->show_toggle == 2)
        state = (state == 1) ? -1 : (state == -1 ? 0 : 1);
      else
        state = (state == 1) ? 0 : 1;
      winuiTreeUpdateToggle(ih, node, state, hidden);

      int id = winuiTreeFindNodeId(ih, node);
      IFnii cb = (IFnii)IupGetCallback(ih, "TOGGLEVALUE_CB");
      if (cb && cb(ih, id, state) == IUP_CLOSE)
        IupExitLoop();

      if (iupAttribGetBoolean(ih, "MARKWHENTOGGLE"))
        IupSetAttributeId(ih, "MARKED", id, state > 0 ? "Yes" : "No");
      return;
    }

    current = Media::VisualTreeHelper::GetParent(current);
  }
}

static void winuiTreeSetNodeProperty(TreeViewNode const& node, hstring const& key, IInspectable const& value)
{
  auto oldPs = node.Content().try_as<Windows::Foundation::Collections::PropertySet>();
  if (!oldPs)
    return;

  Windows::Foundation::Collections::PropertySet newPs;
  for (auto const& pair : oldPs)
    newPs.Insert(pair.Key(), pair.Value());
  newPs.Insert(key, value);
  node.Content(newPs);
}

/****************************************************************************
 * Node Content Helpers
 ****************************************************************************/

static void winuiTreeInsertImage(Ihandle* ih, Windows::Foundation::Collections::PropertySet const& ps, void* imghandle)
{
  WriteableBitmap bitmap = winuiGetBitmapFromHandle(imghandle);
  if (!bitmap)
    return;

  double scale = iupwinuiGetScale(ih);
  ps.Insert(L"ImageSource", bitmap);
  ps.Insert(L"ImageWidth", box_value(bitmap.PixelWidth() / scale));
  ps.Insert(L"ImageHeight", box_value(bitmap.PixelHeight() / scale));
}

static IInspectable winuiTreeCreateNodeContent(Ihandle* ih, const char* title, void* imghandle)
{
  Windows::Foundation::Collections::PropertySet ps;
  ps.Insert(L"Title", box_value(iupwinuiStringToHString(title ? title : "")));

  if (imghandle)
    winuiTreeInsertImage(ih, ps, imghandle);

  if (ih->data->show_toggle)
  {
    ps.Insert(L"ToggleState", box_value(0));
    ps.Insert(L"ToggleHidden", box_value(false));
    ps.Insert(L"ToggleChecked", box_value(false));
    ps.Insert(L"ToggleVisible", box_value(Visibility::Visible));
    ps.Insert(L"Toggle3Visible", box_value(Visibility::Collapsed));
    ps.Insert(L"Toggle3Click", box_value(false));
  }

  return ps;
}

static void winuiTreeSetNodeImage(Ihandle* ih, TreeViewNode const& node, void* imghandle)
{
  auto content = node.Content();
  auto oldPs = content.try_as<Windows::Foundation::Collections::PropertySet>();
  if (!oldPs)
    return;

  Windows::Foundation::Collections::PropertySet newPs;
  for (auto const& pair : oldPs)
  {
    if (pair.Key() != L"ImageSource" && pair.Key() != L"ImageWidth" && pair.Key() != L"ImageHeight")
      newPs.Insert(pair.Key(), pair.Value());
  }

  if (imghandle)
    winuiTreeInsertImage(ih, newPs, imghandle);

  node.Content(newPs);
}

/****************************************************************************
 * Item Template with Font
 ****************************************************************************/

static void winuiTreeApplyItemTemplate(Ihandle* ih, TreeView const& treeView, const char* fgcolor)
{
  TextBlock tempTb;
  iupwinuiUpdateTextBlockFont(ih, tempTb);

  int fontSize = static_cast<int>(tempTb.FontSize());
  hstring fontFamily = tempTb.FontFamily().Source();
  bool isBold = tempTb.FontWeight().Weight >= FontWeights::Bold().Weight;
  bool isItalic = tempTb.FontStyle() == winrt::Windows::UI::Text::FontStyle::Italic;

  std::wstring xaml =
    L"<DataTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'"
    L" xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'>"
    L"<StackPanel Orientation='Horizontal' Spacing='4'>";

  if (ih->data->show_toggle)
  {
    xaml += L"<CheckBox IsChecked='{Binding Content[ToggleChecked]}'"
            L" Visibility='{Binding Content[ToggleVisible], FallbackValue=Visible}'"
            L" MinWidth='0' Padding='0' VerticalAlignment='Center'";
    xaml += L"/>";
    xaml += L"<CheckBox IsChecked='{x:Null}' IsThreeState='True' IsTabStop='False'"
            L" IsHitTestVisible='{Binding Content[Toggle3Click], FallbackValue=False}'"
            L" Visibility='{Binding Content[Toggle3Visible], FallbackValue=Collapsed}'"
            L" MinWidth='0' Padding='0' VerticalAlignment='Center'/>";
  }

  xaml += L"<Image Source='{Binding Content[ImageSource]}' Width='{Binding Content[ImageWidth]}' Height='{Binding Content[ImageHeight]}' Stretch='Fill' VerticalAlignment='Center'/>"
          L"<TextBlock Text='{Binding Content[Title]}' VerticalAlignment='Center'";

  unsigned char fr, fg, fb;
  if (!fgcolor)
    fgcolor = IupGetGlobal("TXTFGCOLOR");
  if (iupStrToRGB(fgcolor, &fr, &fg, &fb))
  {
    wchar_t hexcolor[10];
    swprintf(hexcolor, 10, L"#%02X%02X%02X", fr, fg, fb);
    xaml += L" Foreground='{Binding Content[Color], FallbackValue=";
    xaml += hexcolor;
    xaml += L"}'";
  }
  else
  {
    xaml += L" Foreground='{Binding Content[Color]}'";
  }

  xaml += L" FontSize='";
  xaml += std::to_wstring(fontSize);
  xaml += L"'";

  if (!fontFamily.empty())
  {
    xaml += L" FontFamily='";
    xaml += fontFamily;
    xaml += L"'";
  }

  xaml += L" FontWeight='";
  xaml += isBold ? L"Bold" : L"Normal";
  xaml += L"'";

  xaml += L" FontStyle='";
  xaml += isItalic ? L"Italic" : L"Normal";
  xaml += L"'";

  xaml += L"/></StackPanel></DataTemplate>";

  auto itemTemplate = XamlReader::Load(hstring(xaml)).as<DataTemplate>();
  treeView.ItemTemplate(itemTemplate);
}

/****************************************************************************
 * Image Update Helpers
 ****************************************************************************/

void winuiTreeUpdateDpi(Ihandle* ih)
{
  for (int i = 0; i < ih->data->node_count; i++)
  {
    TreeViewNode node = winuiTreeGetNode(ih, i);
    if (!node)
      continue;

    auto ps = node.Content().try_as<Windows::Foundation::Collections::PropertySet>();
    if (!ps || !ps.HasKey(L"ImageSource"))
      continue;

    WriteableBitmap bitmap = ps.Lookup(L"ImageSource").try_as<WriteableBitmap>();
    if (bitmap)
      winuiTreeSetNodeImage(ih, node, winrt::get_abi(bitmap));
  }
}

static void winuiTreeUpdateImages(Ihandle* ih, int mode)
{
  for (int i = 0; i < ih->data->node_count; i++)
  {
    TreeViewNode node = winuiTreeGetNode(ih, i);
    if (!node)
      continue;

    bool isBranch = node.HasChildren() || node.HasUnrealizedChildren();

    if (isBranch)
    {
      if (node.IsExpanded())
      {
        if (mode == ITREE_UPDATEIMAGE_EXPANDED)
          winuiTreeSetNodeImage(ih, node, ih->data->def_image_expanded);
      }
      else
      {
        if (mode == ITREE_UPDATEIMAGE_COLLAPSED)
          winuiTreeSetNodeImage(ih, node, ih->data->def_image_collapsed);
      }
    }
    else
    {
      if (mode == ITREE_UPDATEIMAGE_LEAF)
        winuiTreeSetNodeImage(ih, node, ih->data->def_image_leaf);
    }
  }
}

static void winuiTreeUpdateBranchImage(Ihandle* ih, TreeViewNode const& node, int id)
{
  bool expanded = node.IsExpanded();
  char* name = iupAttribGetId(ih, expanded ? "_IUPWINUI_TREE_IMGEXP" : "IMAGE", id);
  void* imghandle = name ? iupImageGetImage(name, ih, 0, nullptr) : nullptr;
  if (!imghandle)
    imghandle = expanded ? ih->data->def_image_expanded : ih->data->def_image_collapsed;
  if (imghandle)
    winuiTreeSetNodeImage(ih, node, imghandle);
}

static void winuiTreeSetBranchExpanded(Ihandle* ih, TreeViewNode const& node, int id, bool expanded)
{
  node.IsExpanded(expanded);
  winuiTreeUpdateBranchImage(ih, node, id);
}

/****************************************************************************
 * Event Handlers
 ****************************************************************************/

static void winuiTreeExpandingHandler(Ihandle* ih, TreeViewNode const& node)
{
  if (!node.HasChildren() && !node.HasUnrealizedChildren())
  {
    node.IsExpanded(false);
    return;
  }

  int id = winuiTreeFindNodeId(ih, node);
  if (id < 0)
    return;

  IFni cb = reinterpret_cast<IFni>(IupGetCallback(ih, "BRANCHOPEN_CB"));
  if (cb)
  {
    int ret = cb(ih, id);
    if (ret == IUP_IGNORE)
    {
      node.IsExpanded(false);
      return;
    }
  }

  winuiTreeUpdateBranchImage(ih, node, id);
}

static void winuiTreeCollapsedHandler(Ihandle* ih, TreeViewNode const& node)
{
  if (!node.HasChildren() && !node.HasUnrealizedChildren())
    return;

  int id = winuiTreeFindNodeId(ih, node);
  if (id < 0)
    return;

  IFni cb = reinterpret_cast<IFni>(IupGetCallback(ih, "BRANCHCLOSE_CB"));
  if (cb)
    cb(ih, id);

  winuiTreeUpdateBranchImage(ih, node, id);
}

static TreeViewNode winuiTreeNodeFromSource(Ihandle* ih, IInspectable const& original_source)
{
  TreeView tv = winuiTreeGetTreeView(ih);
  DependencyObject source = original_source.try_as<DependencyObject>();
  while (tv && source)
  {
    auto tvi = source.try_as<Controls::TreeViewItem>();
    if (tvi)
      return tv.NodeFromContainer(tvi);
    source = Media::VisualTreeHelper::GetParent(source);
  }
  return nullptr;
}

static void winuiTreeItemInvokedHandler(Ihandle* ih, TreeViewNode const& node)
{
  if (!node)
    return;

  int id = winuiTreeFindNodeId(ih, node);
  if (id < 0)
    return;

  bool isBranch = node.HasChildren() || node.HasUnrealizedChildren();

  if (isBranch)
  {
    IFni cb = reinterpret_cast<IFni>(IupGetCallback(ih, "EXECUTEBRANCH_CB"));
    if (cb)
      cb(ih, id);
  }
  else
  {
    IFni cb = reinterpret_cast<IFni>(IupGetCallback(ih, "EXECUTELEAF_CB"));
    if (cb)
      cb(ih, id);
  }
}

static void winuiTreeStoreSelection(IupWinUITreeAux* aux, TreeView const& treeView)
{
  aux->selectedNodes.clear();
  for (TreeViewNode node : treeView.SelectedNodes())
    aux->selectedNodes.push_back(node);
}

static void winuiTreeSyncCurrent(Ihandle* ih, TreeView const& treeView)
{
  auto* aux = winuiGetAux<IupWinUITreeAux>(ih, IUPWINUI_TREE_AUX);
  if (!aux)
    return;

  auto selectedNodes = treeView.SelectedNodes();
  aux->currentId = selectedNodes.Size() > 0 ? winuiTreeFindNodeId(ih, selectedNodes.GetAt(0)) : -1;
  aux->anchorId = -1;
  winuiTreeStoreSelection(aux, treeView);
}

static void winuiTreeSelectionChangedHandler(Ihandle* ih)
{
  auto* aux = winuiGetAux<IupWinUITreeAux>(ih, IUPWINUI_TREE_AUX);
  if (!aux)
    return;

  if (aux->ignoreChange)
    return;

  TreeView treeView = winuiTreeGetTreeView(ih);
  if (!treeView)
    return;

  std::vector<TreeViewNode> previous = aux->selectedNodes;
  std::vector<int> removed, added;
  winuiTreeStoreSelection(aux, treeView);

  for (TreeViewNode const& node : previous)
  {
    if (std::find(aux->selectedNodes.begin(), aux->selectedNodes.end(), node) == aux->selectedNodes.end())
    {
      int id = winuiTreeFindNodeId(ih, node);
      if (id >= 0)
        removed.push_back(id);
    }
  }

  for (TreeViewNode const& node : aux->selectedNodes)
  {
    if (std::find(previous.begin(), previous.end(), node) == previous.end())
    {
      int id = winuiTreeFindNodeId(ih, node);
      if (id >= 0)
        added.push_back(id);
    }
  }

  if (aux->clickId >= 0)
  {
    aux->currentId = aux->clickId;
    aux->clickId = -1;
    winuiTreeSetFocus(ih, aux->currentId);
  }
  else if (aux->selectedNodes.empty())
    aux->currentId = -1;
  else if (!added.empty())
  {
    aux->currentId = added.front();
    winuiTreeSetFocus(ih, aux->currentId);
  }

  auto cb = reinterpret_cast<IFnii>(IupGetCallback(ih, "SELECTION_CB"));
  IFnIi multi_cb = nullptr;
  IFnIi multi_un_cb = nullptr;
  if (ih->data->mark_mode == ITREE_MARK_MULTIPLE)
  {
    multi_cb = reinterpret_cast<IFnIi>(IupGetCallback(ih, "MULTISELECTION_CB"));
    multi_un_cb = reinterpret_cast<IFnIi>(IupGetCallback(ih, "MULTIUNSELECTION_CB"));
  }

  if (!removed.empty())
  {
    if (multi_un_cb)
      multi_un_cb(ih, removed.data(), static_cast<int>(removed.size()));
    else if (cb)
    {
      for (int id : removed)
        cb(ih, id, 0);
    }
  }

  if (!added.empty())
  {
    if (multi_cb)
      multi_cb(ih, added.data(), static_cast<int>(added.size()));
    else if (cb)
    {
      for (int id : added)
        cb(ih, id, 1);
    }
  }
}

static void winuiTreeClickMark(Ihandle* ih, TreeViewNode const& node)
{
  auto* aux = winuiGetAux<IupWinUITreeAux>(ih, IUPWINUI_TREE_AUX);
  TreeView treeView = winuiTreeGetTreeView(ih);
  if (!aux || !treeView || !node)
    return;

  int id = winuiTreeFindNodeId(ih, node);
  if (id < 0)
    return;

  auto selected = treeView.SelectedNodes();
  int anchor = aux->anchorId >= 0 ? aux->anchorId : aux->currentId;
  aux->ignoreChange = true;
  if ((GetKeyState(VK_SHIFT) & 0x8000) && anchor >= 0)
  {
    int first = anchor < id ? anchor : id;
    int last = anchor < id ? id : anchor;
    if (!(GetKeyState(VK_CONTROL) & 0x8000))
      selected.Clear();
    for (int i = first; i <= last; i++)
    {
      uint32_t index;
      TreeViewNode n = winuiTreeGetNode(ih, i);
      if (n && !selected.IndexOf(n, index))
        selected.Append(n);
    }
  }
  else
  {
    uint32_t index;
    if (GetKeyState(VK_CONTROL) & 0x8000)
    {
      if (selected.IndexOf(node, index))
        selected.RemoveAt(index);
      else
        selected.Append(node);
    }
    else
    {
      selected.Clear();
      selected.Append(node);
    }
    aux->anchorId = id;
  }
  aux->ignoreChange = false;
  aux->clickId = id;

  Microsoft::UI::Dispatching::DispatcherQueue dq = Microsoft::UI::Dispatching::DispatcherQueue::GetForCurrentThread();
  if (dq)
  {
    dq.TryEnqueue([ih]() {
      if (iupObjectCheck(ih))
        winuiTreeSelectionChangedHandler(ih);
    });
  }
  else
    winuiTreeSelectionChangedHandler(ih);
}

/****************************************************************************
 * Navigation Attribute Handlers
 ****************************************************************************/

static char* winuiTreeGetDepthAttrib(Ihandle* ih, int id)
{
  TreeViewNode node = winuiTreeGetNode(ih, id);
  if (!node)
    return nullptr;

  /* RootNodes() are children of an implicit hidden root (its Parent() is null); do not count it */
  int depth = 0;
  TreeViewNode parent = node.Parent();
  while (parent && parent.Parent())
  {
    depth++;
    parent = parent.Parent();
  }

  return iupStrReturnInt(depth);
}

static char* winuiTreeGetParentAttrib(Ihandle* ih, int id)
{
  TreeViewNode node = winuiTreeGetNode(ih, id);
  if (!node)
    return nullptr;

  TreeViewNode parent = node.Parent();
  if (!parent)
    return nullptr;

  int parentId = winuiTreeFindNodeId(ih, parent);
  if (parentId < 0)
    return nullptr;

  return iupStrReturnInt(parentId);
}

static char* winuiTreeGetNextAttrib(Ihandle* ih, int id)
{
  TreeViewNode node = winuiTreeGetNode(ih, id);
  if (!node)
    return nullptr;

  auto siblings = winuiTreeGetSiblings(ih, node);
  uint32_t index;
  if (!siblings.IndexOf(node, index))
    return nullptr;

  if (index + 1 >= siblings.Size())
    return nullptr;

  TreeViewNode next = siblings.GetAt(index + 1);
  int nextId = winuiTreeFindNodeId(ih, next);
  if (nextId < 0)
    return nullptr;

  return iupStrReturnInt(nextId);
}

static char* winuiTreeGetPreviousAttrib(Ihandle* ih, int id)
{
  TreeViewNode node = winuiTreeGetNode(ih, id);
  if (!node)
    return nullptr;

  auto siblings = winuiTreeGetSiblings(ih, node);
  uint32_t index;
  if (!siblings.IndexOf(node, index))
    return nullptr;

  if (index == 0)
    return nullptr;

  TreeViewNode prev = siblings.GetAt(index - 1);
  int prevId = winuiTreeFindNodeId(ih, prev);
  if (prevId < 0)
    return nullptr;

  return iupStrReturnInt(prevId);
}

static char* winuiTreeGetFirstAttrib(Ihandle* ih, int id)
{
  TreeViewNode node = winuiTreeGetNode(ih, id);
  if (!node)
    return nullptr;

  auto siblings = winuiTreeGetSiblings(ih, node);
  if (siblings.Size() == 0)
    return nullptr;

  TreeViewNode first = siblings.GetAt(0);
  int firstId = winuiTreeFindNodeId(ih, first);
  if (firstId < 0)
    return nullptr;

  return iupStrReturnInt(firstId);
}

static char* winuiTreeGetLastAttrib(Ihandle* ih, int id)
{
  TreeViewNode node = winuiTreeGetNode(ih, id);
  if (!node)
    return nullptr;

  auto siblings = winuiTreeGetSiblings(ih, node);
  if (siblings.Size() == 0)
    return nullptr;

  TreeViewNode last = siblings.GetAt(siblings.Size() - 1);
  int lastId = winuiTreeFindNodeId(ih, last);
  if (lastId < 0)
    return nullptr;

  return iupStrReturnInt(lastId);
}

static char* winuiTreeGetRootCountAttrib(Ihandle* ih)
{
  TreeView treeView = winuiTreeGetTreeView(ih);
  if (!treeView)
    return nullptr;

  return iupStrReturnInt(static_cast<int>(treeView.RootNodes().Size()));
}

/****************************************************************************
 * EXPANDALL / TOPITEM
 ****************************************************************************/

static void winuiTreeExpandAllRec(TreeViewNode const& node, bool expand)
{
  auto children = node.Children();
  for (uint32_t i = 0; i < children.Size(); i++)
  {
    TreeViewNode child = children.GetAt(i);
    if (child.HasChildren() || child.HasUnrealizedChildren())
    {
      if (expand)
      {
        child.IsExpanded(true);
        winuiTreeExpandAllRec(child, expand);
      }
      else
      {
        winuiTreeExpandAllRec(child, expand);
        child.IsExpanded(false);
      }
    }
  }
}

static int winuiTreeSetExpandAllAttrib(Ihandle* ih, const char* value)
{
  TreeView treeView = winuiTreeGetTreeView(ih);
  if (!treeView)
    return 0;

  bool expand = iupStrBoolean(value) ? true : false;

  auto rootNodes = treeView.RootNodes();
  for (uint32_t i = 0; i < rootNodes.Size(); i++)
  {
    TreeViewNode root = rootNodes.GetAt(i);
    if (root.HasChildren() || root.HasUnrealizedChildren())
    {
      if (expand)
      {
        root.IsExpanded(true);
        winuiTreeExpandAllRec(root, expand);
      }
      else
      {
        winuiTreeExpandAllRec(root, expand);
        root.IsExpanded(false);
      }
    }
  }

  for (int i = 0; i < ih->data->node_count; i++)
  {
    TreeViewNode node = winuiTreeGetNode(ih, i);
    if (node && (node.HasChildren() || node.HasUnrealizedChildren()))
      winuiTreeUpdateBranchImage(ih, node, i);
  }

  return 0;
}

static int winuiTreeSetTopItemAttrib(Ihandle* ih, const char* value)
{
  TreeView treeView = winuiTreeGetTreeView(ih);
  if (!treeView)
    return 0;

  int id;
  if (!iupStrToInt(value, &id))
    return 0;

  TreeViewNode node = winuiTreeGetNode(ih, id);
  if (!node)
    return 0;

  TreeViewNode parent = node.Parent();
  while (parent)
  {
    winuiTreeSetBranchExpanded(ih, parent, winuiTreeFindNodeId(ih, parent), true);
    parent = parent.Parent();
  }

  DependencyObject container = treeView.ContainerFromNode(node);
  if (container)
  {
    UIElement elem = container.try_as<UIElement>();
    if (elem)
      elem.StartBringIntoView();
  }

  return 0;
}

/****************************************************************************
 * Attribute Handlers
 ****************************************************************************/

static void winuiTreeBuildFlat(IVector<TreeViewNode> const& nodes, std::vector<TreeViewNode>& out)
{
  for (uint32_t i = 0; i < nodes.Size(); i++)
  {
    TreeViewNode n = nodes.GetAt(i);
    out.push_back(n);
    if (n.IsExpanded())
      winuiTreeBuildFlat(n.Children(), out);
  }
}

/* TreeViewItem takes its name from Content.ToString(), the node type here, and its container only
   exists after a layout pass, so the names are applied from LayoutUpdated */
static void winuiTreeSetNodeAutomationName(Ihandle* ih, TreeViewNode const& node, const char* title)
{
  TreeView treeView = winuiTreeGetTreeView(ih);
  if (!treeView || !node)
    return;

  DependencyObject container = treeView.ContainerFromNode(node);
  if (!container)
    return;

  TreeViewItem tvi = container.try_as<TreeViewItem>();
  if (!tvi)
    return;

  Automation::AutomationProperties::SetName(tvi, iupwinuiStringToHString(title ? title : ""));
}

static void winuiTreeMarkAutomationNames(Ihandle* ih)
{
  auto* aux = winuiGetAux<IupWinUITreeAux>(ih, IUPWINUI_TREE_AUX);
  if (aux)
    aux->namesDirty = true;
}

static TextBlock winuiTreeFindTextBlock(DependencyObject const& parent)
{
  if (!parent)
    return nullptr;

  int count = VisualTreeHelper::GetChildrenCount(parent);
  for (int i = 0; i < count; i++)
  {
    DependencyObject child = VisualTreeHelper::GetChild(parent, i);

    TextBlock tb = child.try_as<TextBlock>();
    if (tb)
      return tb;

    tb = winuiTreeFindTextBlock(child);
    if (tb)
      return tb;
  }

  return nullptr;
}

static char* winuiTreeGetNodeFont(TreeViewNode const& node)
{
  auto ps = node ? node.Content().try_as<Windows::Foundation::Collections::PropertySet>() : nullptr;
  if (!ps || !ps.HasKey(L"NodeFont"))
    return nullptr;

  return iupwinuiHStringToString(unbox_value<hstring>(ps.Lookup(L"NodeFont")));
}

/* the glyph TextBlocks are siblings of the ContentPresenter, so descend through the template root */
static void winuiTreeApplyNodeFont(Ihandle* ih, TreeViewNode const& node, TreeViewItem const& tvi)
{
  if (!node || !tvi)
    return;

  TextBlock tb = winuiTreeFindTextBlock(tvi.ContentTemplateRoot().try_as<DependencyObject>());
  if (!tb)
    return;

  char* font = winuiTreeGetNodeFont(node);
  if (font)
    iupwinuiUpdateTextBlockFontStr(tb, font, ih);
  else
    iupwinuiUpdateTextBlockFont(ih, tb);
}

static void winuiTreeApplyNodeFontNow(Ihandle* ih, TreeViewNode const& node)
{
  TreeView treeView = winuiTreeGetTreeView(ih);
  if (!treeView || !node)
    return;

  DependencyObject container = treeView.ContainerFromNode(node);
  if (container)
    winuiTreeApplyNodeFont(ih, node, container.try_as<TreeViewItem>());
}

static void winuiTreeUpdateAutomationNames(Ihandle* ih)
{
  for (int i = 0; i < ih->data->node_count; i++)
  {
    TreeViewNode node = winuiTreeGetNode(ih, i);
    if (!node)
      continue;

    auto ps = node.Content().try_as<Windows::Foundation::Collections::PropertySet>();
    if (!ps || !ps.HasKey(L"Title"))
      continue;

    char* title = iupwinuiHStringToString(unbox_value<hstring>(ps.Lookup(L"Title")));
    winuiTreeSetNodeAutomationName(ih, node, title);
  }
}

static ListView winuiTreeFindListView(DependencyObject const& parent)
{
  if (!parent)
    return nullptr;

  int count = VisualTreeHelper::GetChildrenCount(parent);
  for (int i = 0; i < count; i++)
  {
    DependencyObject child = VisualTreeHelper::GetChild(parent, i);

    ListView lv = child.try_as<ListView>();
    if (lv)
      return lv;

    lv = winuiTreeFindListView(child);
    if (lv)
      return lv;
  }

  return nullptr;
}

static Grid winuiTreeFindTemplateGrid(DependencyObject const& parent, const wchar_t* name)
{
  int count = VisualTreeHelper::GetChildrenCount(parent);
  for (int i = 0; i < count; i++)
  {
    DependencyObject child = VisualTreeHelper::GetChild(parent, i);
    FrameworkElement fe = child.try_as<FrameworkElement>();
    if (fe && fe.Name() == name)
      return child.try_as<Grid>();

    Grid grid = winuiTreeFindTemplateGrid(child, name);
    if (grid)
      return grid;
  }
  return nullptr;
}

static void winuiTreeApplyItemMetrics(Ihandle* ih, TreeViewNode const& node, TreeViewItem const& tvi)
{
  if (!node || !tvi)
    return;

  tvi.ApplyTemplate();

  double scale = iupwinuiGetScale(ih);
  double spacing = ih->data->spacing / scale;
  tvi.MinHeight(spacing > 0 ? spacing * 2 : 0.0);

  Grid presenter = winuiTreeFindTemplateGrid(tvi, L"ContentPresenterGrid");
  if (presenter)
  {
    double border = tvi.BorderThickness().Left;
    presenter.Margin(Thickness{0, spacing, 0, spacing});
    presenter.Padding(Thickness{-border, -border, -border, -border});
  }

  int indent;
  if (iupStrToInt(iupAttribGet(ih, "INDENTATION"), &indent))
  {
    Grid multiSelect = winuiTreeFindTemplateGrid(tvi, L"MultiSelectGrid");
    if (multiSelect)
      multiSelect.Padding(Thickness{node.Depth() * indent / scale, 0, 0, 0});
  }
}

static void winuiTreeApplyItemMetricsAll(Ihandle* ih)
{
  TreeView treeView = winuiTreeGetTreeView(ih);
  if (!treeView)
    return;

  for (int i = 0; i < ih->data->node_count; i++)
  {
    TreeViewNode node = winuiTreeGetNode(ih, i);
    if (!node)
      continue;

    DependencyObject container = treeView.ContainerFromNode(node);
    if (container)
      winuiTreeApplyItemMetrics(ih, node, container.try_as<TreeViewItem>());
  }
}

static void winuiTreeHookContainerContentChanging(Ihandle* ih, IupWinUITreeAux* aux)
{
  if (aux->containerContentChangingToken.value)
    return;

  ListView listControl = winuiTreeFindListView(winuiTreeGetTreeView(ih));
  if (!listControl)
    return;

  aux->containerContentChangingToken = listControl.ContainerContentChanging(
    [ih](ListViewBase const&, ContainerContentChangingEventArgs const& args) {
      if (args.InRecycleQueue())
        return;

      TreeViewNode node = args.Item().try_as<TreeViewNode>();
      TreeViewItem tvi = args.ItemContainer().try_as<TreeViewItem>();
      winuiTreeApplyNodeFont(ih, node, tvi);
      winuiTreeApplyItemMetrics(ih, node, tvi);
    });
}

static char* winuiTreeGetScrollVisibleAttrib(Ihandle* ih)
{
  return iupwinuiScrollViewerVisible(iupwinuiFindScrollViewer(winuiTreeGetTreeView(ih)));
}

static void winuiTreeApplyFocusVisual(TreeView const& treeView, TreeViewNode const& node, bool on)
{
  if (!node)
    return;
  DependencyObject container = treeView.ContainerFromNode(node);
  if (!container)
    return;
  TreeViewItem tvi = container.try_as<TreeViewItem>();
  if (!tvi)
    return;
  double border = on ? 2 : 0;
  if (on)
  {
    Windows::UI::Color color;
    color.A = 255; color.R = 0x00; color.G = 0x78; color.B = 0xD4;
    tvi.BorderBrush(Media::SolidColorBrush(color));
  }
  tvi.BorderThickness(Thickness{border, border, border, border});
  Grid presenter = winuiTreeFindTemplateGrid(tvi, L"ContentPresenterGrid");
  if (presenter)
    presenter.Padding(Thickness{-border, -border, -border, -border});
}

static bool winuiTreeFocusIsInside(TreeView const& treeView)
{
  XamlRoot xamlRoot = treeView.XamlRoot();
  if (!xamlRoot)
    return false;

  auto current = FocusManager::GetFocusedElement(xamlRoot).try_as<DependencyObject>();
  auto treeViewDO = treeView.as<DependencyObject>();
  while (current)
  {
    if (current == treeViewDO)
      return true;
    current = VisualTreeHelper::GetParent(current);
  }
  return false;
}

static bool winuiTreeFocusRingVisible(TreeView const& treeView, TreeViewNode const& node)
{
  if (!node || !winuiTreeFocusIsInside(treeView))
    return false;

  uint32_t index;
  auto selected = treeView.SelectedNodes();
  if (selected.Size() <= 1 && selected.IndexOf(node, index))
    return false;

  DependencyObject container = treeView.ContainerFromNode(node);
  TreeViewItem tvi = container ? container.try_as<TreeViewItem>() : nullptr;
  return !tvi || tvi.FocusState() != FocusState::Keyboard;
}

static void winuiTreeUpdateFocusRing(Ihandle* ih)
{
  TreeView treeView = winuiTreeGetTreeView(ih);
  if (!treeView)
    return;

  TreeViewNode node = winuiTreeGetNode(ih, iupAttribGetInt(ih, "_IUPWINUI_FOCUS_ID"));
  winuiTreeApplyFocusVisual(treeView, node, winuiTreeFocusRingVisible(treeView, node));
}

static void winuiTreeSetFocus(Ihandle* ih, int id)
{
  TreeView treeView = winuiTreeGetTreeView(ih);
  if (!treeView)
    return;

  int old_id = iupAttribGetInt(ih, "_IUPWINUI_FOCUS_ID");
  iupAttribSetInt(ih, "_IUPWINUI_FOCUS_ID", id);

  if (old_id != id && old_id >= 0)
    winuiTreeApplyFocusVisual(treeView, winuiTreeGetNode(ih, old_id), false);

  if (id >= 0)
  {
    TreeViewNode node = winuiTreeGetNode(ih, id);
    if (node)
    {
      DependencyObject container = treeView.ContainerFromNode(node);
      if (container)
      {
        UIElement elem = container.try_as<UIElement>();
        if (elem)
          elem.StartBringIntoView();
      }
      winuiTreeApplyFocusVisual(treeView, node, winuiTreeFocusRingVisible(treeView, node));
    }
  }
}

static int winuiTreeSetValueAttrib(Ihandle* ih, const char* value)
{
  TreeView treeView = winuiTreeGetTreeView(ih);
  if (!treeView)
    return 0;

  if (iupStrEqualNoCase(value, "CLEAR"))
  {
    winuiTreeSetFocus(ih, -1);
    return 0;
  }

  std::vector<TreeViewNode> flat;
  winuiTreeBuildFlat(treeView.RootNodes(), flat);
  int n = static_cast<int>(flat.size());
  if (n == 0)
    return 0;

  int focus_id = iupAttribGetInt(ih, "_IUPWINUI_FOCUS_ID");
  TreeViewNode focus_node = winuiTreeGetNode(ih, focus_id);
  int cur = 0;
  for (int i = 0; i < n; i++)
    if (flat[i] == focus_node) { cur = i; break; }

  int target = -1;
  if (iupStrEqualNoCase(value, "ROOT") || iupStrEqualNoCase(value, "FIRST"))
    target = 0;
  else if (iupStrEqualNoCase(value, "LAST"))
    target = n - 1;
  else if (iupStrEqualNoCase(value, "NEXT"))
    target = (cur + 1 < n) ? cur + 1 : n - 1;
  else if (iupStrEqualNoCase(value, "PREVIOUS"))
    target = (cur > 0) ? cur - 1 : 0;
  else if (iupStrEqualNoCase(value, "PGDN"))
    target = (cur + 10 < n) ? cur + 10 : n - 1;
  else if (iupStrEqualNoCase(value, "PGUP"))
    target = (cur > 10) ? cur - 10 : 0;
  else
  {
    int id;
    if (iupStrToInt(value, &id))
    {
      TreeViewNode node = winuiTreeGetNode(ih, id);
      for (int i = 0; i < n; i++)
        if (flat[i] == node) { target = i; break; }
    }
  }

  if (target < 0)
    return 0;

  TreeViewNode target_node = flat[target];
  int target_id = winuiTreeFindNodeId(ih, target_node);

  if (ih->data->mark_mode == ITREE_MARK_SINGLE)
  {
    auto* aux = winuiGetAux<IupWinUITreeAux>(ih, IUPWINUI_TREE_AUX);
    if (aux)
      aux->ignoreChange = true;
    treeView.SelectedNodes().Clear();
    treeView.SelectedNodes().Append(target_node);
    if (aux)
      aux->ignoreChange = false;
    winuiTreeSyncCurrent(ih, treeView);
  }

  winuiTreeSetFocus(ih, target_id);

  return 0;
}

static char* winuiTreeGetValueAttrib(Ihandle* ih)
{
  int focus_id = iupAttribGetInt(ih, "_IUPWINUI_FOCUS_ID");

  if (focus_id >= 0 && focus_id < ih->data->node_count)
    return iupStrReturnInt(focus_id);

  if (ih->data->node_count > 0)
    return const_cast<char*>("0");
  return const_cast<char*>("-1");
}

static int winuiTreeSetTitleAttrib(Ihandle* ih, int id, const char* value)
{
  TreeViewNode node = winuiTreeGetNode(ih, id);
  if (node)
  {
    auto oldPs = node.Content().try_as<Windows::Foundation::Collections::PropertySet>();
    if (oldPs)
    {
      Windows::Foundation::Collections::PropertySet newPs;
      for (auto const& pair : oldPs)
      {
        if (pair.Key() != L"Title")
          newPs.Insert(pair.Key(), pair.Value());
      }
      newPs.Insert(L"Title", box_value(iupwinuiStringToHString(value)));
      node.Content(newPs);
      winuiTreeMarkAutomationNames(ih);
    }
  }
  return 0;
}

static char* winuiTreeGetTitleAttrib(Ihandle* ih, int id)
{
  TreeViewNode node = winuiTreeGetNode(ih, id);
  if (node)
  {
    auto ps = node.Content().try_as<Windows::Foundation::Collections::PropertySet>();
    if (ps && ps.HasKey(L"Title"))
      return iupwinuiHStringToString(unbox_value<hstring>(ps.Lookup(L"Title")));
  }
  return nullptr;
}

static int winuiTreeSetStateAttrib(Ihandle* ih, int id, const char* value)
{
  TreeViewNode node = winuiTreeGetNode(ih, id);
  if (node && (node.HasChildren() || node.HasUnrealizedChildren()))
  {
    winuiTreeSetBranchExpanded(ih, node, id, iupStrEqualNoCase(value, "EXPANDED") ? true : false);
  }
  return 0;
}

static char* winuiTreeGetStateAttrib(Ihandle* ih, int id)
{
  TreeViewNode node = winuiTreeGetNode(ih, id);
  if (node && (node.HasChildren() || node.HasUnrealizedChildren()))
  {
    if (node.IsExpanded())
      return const_cast<char*>("EXPANDED");
    else
      return const_cast<char*>("COLLAPSED");
  }
  return nullptr;
}

static char* winuiTreeGetKindAttrib(Ihandle* ih, int id)
{
  TreeViewNode node = winuiTreeGetNode(ih, id);
  if (node)
  {
    if (node.HasChildren() || node.HasUnrealizedChildren())
      return const_cast<char*>("BRANCH");
    else
      return const_cast<char*>("LEAF");
  }
  return nullptr;
}

static char* winuiTreeGetChildCountAttrib(Ihandle* ih, int id)
{
  TreeViewNode node = winuiTreeGetNode(ih, id);
  if (node)
    return iupStrReturnInt(static_cast<int>(node.Children().Size()));
  return nullptr;
}

static int winuiTreeSetMarkedAttrib(Ihandle* ih, int id, const char* value)
{
  TreeView treeView = winuiTreeGetTreeView(ih);
  if (!treeView)
    return 0;

  TreeViewNode node = winuiTreeGetNode(ih, id);
  if (!node)
    return 0;

  auto* aux = winuiGetAux<IupWinUITreeAux>(ih, IUPWINUI_TREE_AUX);
  if (aux)
    aux->ignoreChange = true;

  if (iupStrBoolean(value))
  {
    uint32_t index;
    if (!treeView.SelectedNodes().IndexOf(node, index))
      treeView.SelectedNodes().Append(node);
  }
  else
  {
    uint32_t index;
    if (treeView.SelectedNodes().IndexOf(node, index))
      treeView.SelectedNodes().RemoveAt(index);
  }

  if (aux)
    aux->ignoreChange = false;
  winuiTreeSyncCurrent(ih, treeView);

  return 0;
}

static char* winuiTreeGetMarkedAttrib(Ihandle* ih, int id)
{
  TreeView treeView = winuiTreeGetTreeView(ih);
  if (!treeView)
    return nullptr;

  TreeViewNode node = winuiTreeGetNode(ih, id);
  if (!node)
    return nullptr;

  uint32_t index;
  if (treeView.SelectedNodes().IndexOf(node, index))
    return const_cast<char*>("YES");
  else
    return const_cast<char*>("NO");
}

static int winuiTreeSetMarkStartAttrib(Ihandle* ih, const char* value)
{
  int id;
  if (!iupStrToInt(value, &id))
    return 0;

  iupAttribSetInt(ih, "_IUPTREE_MARKSTART_NODE", id);
  return 1;
}

static void winuiTreeSelectNode(Ihandle* ih, TreeView const& treeView, TreeViewNode const& node, int select)
{
  uint32_t index;
  bool found = treeView.SelectedNodes().IndexOf(node, index);

  if (select == -1)
  {
    if (found)
      treeView.SelectedNodes().RemoveAt(index);
    else
      treeView.SelectedNodes().Append(node);
  }
  else if (select)
  {
    if (!found)
      treeView.SelectedNodes().Append(node);
  }
  else
  {
    if (found)
      treeView.SelectedNodes().RemoveAt(index);
  }
}

static void winuiTreeSelectRange(Ihandle* ih, TreeView const& treeView, int id1, int id2)
{
  int start = id1 < id2 ? id1 : id2;
  int end = id1 > id2 ? id1 : id2;

  for (int i = start; i <= end; i++)
  {
    TreeViewNode node = winuiTreeGetNode(ih, i);
    if (node)
      winuiTreeSelectNode(ih, treeView, node, 1);
  }
}

static int winuiTreeSetMarkAttrib(Ihandle* ih, const char* value)
{
  if (ih->data->mark_mode == ITREE_MARK_SINGLE)
    return 0;

  TreeView treeView = winuiTreeGetTreeView(ih);
  if (!treeView)
    return 0;

  auto* aux = winuiGetAux<IupWinUITreeAux>(ih, IUPWINUI_TREE_AUX);
  if (aux)
    aux->ignoreChange = true;

  if (iupStrEqualNoCase(value, "BLOCK"))
  {
    int markStartId = iupAttribGetInt(ih, "_IUPTREE_MARKSTART_NODE");
    char* valueStr = IupGetAttribute(ih, "VALUE");
    int focusId = 0;
    if (valueStr)
      iupStrToInt(valueStr, &focusId);
    winuiTreeSelectRange(ih, treeView, markStartId, focusId);
  }
  else if (iupStrEqualNoCase(value, "CLEARALL"))
  {
    treeView.SelectedNodes().Clear();
  }
  else if (iupStrEqualNoCase(value, "MARKALL"))
  {
    for (int i = 0; i < ih->data->node_count; i++)
    {
      TreeViewNode node = winuiTreeGetNode(ih, i);
      if (node)
        winuiTreeSelectNode(ih, treeView, node, 1);
    }
  }
  else if (iupStrEqualNoCase(value, "INVERTALL"))
  {
    for (int i = 0; i < ih->data->node_count; i++)
    {
      TreeViewNode node = winuiTreeGetNode(ih, i);
      if (node)
        winuiTreeSelectNode(ih, treeView, node, -1);
    }
  }
  else if (iupStrEqualPartial(value, "INVERT"))
  {
    InodeHandle* nodeHandle = iupTreeGetNodeFromString(ih, &value[strlen("INVERT")]);
    if (nodeHandle)
    {
      TreeViewNode node{nullptr};
      winrt::copy_from_abi(node, nodeHandle);
      if (node)
        winuiTreeSelectNode(ih, treeView, node, -1);
    }
  }
  else
  {
    char str1[50], str2[50];
    if (iupStrToStrStr(value, str1, sizeof(str1), str2, sizeof(str2), '-') == 2)
    {
      int id1 = 0, id2 = 0;
      iupStrToInt(str1, &id1);
      iupStrToInt(str2, &id2);
      winuiTreeSelectRange(ih, treeView, id1, id2);
    }
  }

  if (aux)
    aux->ignoreChange = false;
  winuiTreeSyncCurrent(ih, treeView);

  return 1;
}

static char* winuiTreeGetMarkedNodesAttrib(Ihandle* ih)
{
  TreeView treeView = winuiTreeGetTreeView(ih);
  if (!treeView)
    return nullptr;

  int count = ih->data->node_count;
  char* str = iupStrGetMemory(count + 1);

  auto selectedNodes = treeView.SelectedNodes();

  for (int i = 0; i < count; i++)
  {
    TreeViewNode node = winuiTreeGetNode(ih, i);
    if (node)
    {
      uint32_t index;
      str[i] = selectedNodes.IndexOf(node, index) ? '+' : '-';
    }
    else
      str[i] = '-';
  }

  str[count] = 0;
  return str;
}

static int winuiTreeSetMarkedNodesAttrib(Ihandle* ih, const char* value)
{
  if (ih->data->mark_mode == ITREE_MARK_SINGLE || !value)
    return 0;

  TreeView treeView = winuiTreeGetTreeView(ih);
  if (!treeView)
    return 0;

  auto* aux = winuiGetAux<IupWinUITreeAux>(ih, IUPWINUI_TREE_AUX);
  if (aux)
    aux->ignoreChange = true;

  int count = ih->data->node_count;
  int len = static_cast<int>(strlen(value));

  for (int i = 0; i < count && i < len; i++)
  {
    TreeViewNode node = winuiTreeGetNode(ih, i);
    if (node)
      winuiTreeSelectNode(ih, treeView, node, value[i] == '+' ? 1 : 0);
  }

  if (aux)
    aux->ignoreChange = false;
  winuiTreeSyncCurrent(ih, treeView);

  return 0;
}

static int winuiTreeSetDelNodeAttrib(Ihandle* ih, int id, const char* value)
{
  TreeView treeView = winuiTreeGetTreeView(ih);
  if (!treeView)
    return 0;

  if (iupStrEqualNoCase(value, "ALL"))
  {
    int old_count = ih->data->node_count;
    treeView.RootNodes().Clear();
    winuiTreeReleaseCacheNodes(ih, 0, old_count);
    ih->data->node_count = 0;
    iupTreeDelFromCache(ih, 0, old_count);
    winuiTreeSyncCurrent(ih, treeView);
    return 0;
  }

  if (iupStrEqualNoCase(value, "CHILDREN"))
  {
    TreeViewNode node = winuiTreeGetNode(ih, id);
    if (node)
    {
      int childCount = iupdrvTreeTotalChildCount(ih, static_cast<InodeHandle*>(winrt::get_abi(node)));
      node.Children().Clear();
      node.HasUnrealizedChildren(true);
      if (childCount > 0)
      {
        winuiTreeReleaseCacheNodes(ih, id + 1, childCount);
        ih->data->node_count -= childCount;
        iupTreeDelFromCache(ih, id + 1, childCount);
      }
    }
    winuiTreeSyncCurrent(ih, treeView);
    return 0;
  }

  if (iupStrEqualNoCase(value, "MARKED"))
  {
    auto selectedNodes = treeView.SelectedNodes();
    while (selectedNodes.Size() > 0)
    {
      TreeViewNode node = selectedNodes.GetAt(0);
      int nodeId = winuiTreeFindNodeId(ih, node);
      if (nodeId >= 0)
      {
        int count = iupdrvTreeTotalChildCount(ih, static_cast<InodeHandle*>(winrt::get_abi(node))) + 1;

        TreeViewNode parent = node.Parent();
        if (parent)
        {
          uint32_t idx;
          if (parent.Children().IndexOf(node, idx))
            parent.Children().RemoveAt(idx);
        }
        else
        {
          uint32_t idx;
          if (treeView.RootNodes().IndexOf(node, idx))
            treeView.RootNodes().RemoveAt(idx);
        }

        winuiTreeReleaseCacheNodes(ih, nodeId, count);
        ih->data->node_count -= count;
        iupTreeDelFromCache(ih, nodeId, count);
      }
      else
      {
        break;
      }
    }
    winuiTreeSyncCurrent(ih, treeView);
    return 0;
  }

  TreeViewNode node = winuiTreeGetNode(ih, id);
  if (node)
  {
    int count = iupdrvTreeTotalChildCount(ih, static_cast<InodeHandle*>(winrt::get_abi(node))) + 1;

    TreeViewNode parent = node.Parent();
    if (parent)
    {
      uint32_t idx;
      if (parent.Children().IndexOf(node, idx))
        parent.Children().RemoveAt(idx);
    }
    else
    {
      uint32_t idx;
      if (treeView.RootNodes().IndexOf(node, idx))
        treeView.RootNodes().RemoveAt(idx);
    }

    winuiTreeReleaseCacheNodes(ih, id, count);
    ih->data->node_count -= count;
    iupTreeDelFromCache(ih, id, count);
  }

  winuiTreeSyncCurrent(ih, treeView);

  return 0;
}

/****************************************************************************
 * Rename (In-Place Editing)
 ****************************************************************************/

static bool winuiTreeFindTitleControls(DependencyObject const& parent, Panel& outPanel, TextBlock& outTextBlock)
{
  int count = Media::VisualTreeHelper::GetChildrenCount(parent);
  for (int i = 0; i < count; i++)
  {
    auto child = Media::VisualTreeHelper::GetChild(parent, i);
    auto panel = child.try_as<StackPanel>();
    if (panel && panel.Orientation() == Orientation::Horizontal)
    {
      for (uint32_t j = 0; j < panel.Children().Size(); j++)
      {
        auto tb = panel.Children().GetAt(j).try_as<TextBlock>();
        if (tb)
        {
          outPanel = panel;
          outTextBlock = tb;
          return true;
        }
      }
    }
    if (winuiTreeFindTitleControls(child, outPanel, outTextBlock))
      return true;
  }
  return false;
}

static void winuiTreeFinishRenameEditing(Ihandle* ih, TextBox const& editBox, int commit)
{
  int id = iupAttribGetInt(ih, "_IUPWINUI_TREE_RENAME_ID");

  if (commit)
  {
    hstring newText = editBox.Text();
    char* newTitle = iupwinuiHStringToString(newText);

    auto cbRename = reinterpret_cast<IFnis>(IupGetCallback(ih, "RENAME_CB"));
    if (cbRename)
    {
      if (cbRename(ih, id, newTitle) != IUP_IGNORE)
        IupSetAttributeId(ih, "TITLE", id, newTitle);
      else if (commit == 2)
        return;
    }
    else
      IupSetAttributeId(ih, "TITLE", id, newTitle);
  }

  void* tbPtr = reinterpret_cast<void*>(iupAttribGet(ih, "_IUPWINUI_TREE_RENAME_TEXTBLOCK"));
  if (tbPtr)
  {
    TextBlock titleBlock{nullptr};
    winrt::copy_from_abi(titleBlock, tbPtr);
    if (titleBlock)
      titleBlock.Visibility(Visibility::Visible);
    iupAttribSet(ih, "_IUPWINUI_TREE_RENAME_TEXTBLOCK", nullptr);
  }

  auto parent = Media::VisualTreeHelper::GetParent(editBox);
  if (parent)
  {
    auto panel = parent.try_as<Panel>();
    if (panel)
    {
      uint32_t idx;
      if (panel.Children().IndexOf(editBox, idx))
        panel.Children().RemoveAt(idx);
    }
  }

  iupAttribSet(ih, "_IUPWINUI_TREE_RENAME_ID", nullptr);

  TreeView treeView = winuiTreeGetTreeView(ih);
  if (treeView)
    treeView.Focus(FocusState::Programmatic);
}

static int winuiTreeSetRenameAttrib(Ihandle* ih, const char* value)
{
  if (!ih->data->show_rename)
    return 0;

  int id = IupGetInt(ih, "VALUE");
  if (id < 0)
    return 0;

  TreeViewNode node = winuiTreeGetNode(ih, id);
  if (!node)
    return 0;

  TreeView treeView = winuiTreeGetTreeView(ih);
  if (!treeView)
    return 0;

  DependencyObject container = treeView.ContainerFromNode(node);
  if (!container)
    return 0;

  TreeViewItem tvi = container.try_as<TreeViewItem>();
  if (!tvi)
    return 0;

  IFni cbShow = reinterpret_cast<IFni>(IupGetCallback(ih, "SHOWRENAME_CB"));
  if (cbShow && cbShow(ih, id) == IUP_IGNORE)
  {
    iupAttribSet(ih, "RENAMETEXT", nullptr);
    return 0;
  }

  Panel titlePanel{nullptr};
  TextBlock titleBlock{nullptr};
  if (!winuiTreeFindTitleControls(tvi, titlePanel, titleBlock))
    return 0;

  char* currentTitle = IupGetAttributeId(ih, "TITLE", id);

  iupAttribSetInt(ih, "_IUPWINUI_TREE_RENAME_ID", id);

  uint32_t tbIndex;
  titlePanel.Children().IndexOf(titleBlock, tbIndex);

  titleBlock.Visibility(Visibility::Collapsed);

  void* tbPtr = nullptr;
  winrt::copy_to_abi(titleBlock, tbPtr);
  iupAttribSet(ih, "_IUPWINUI_TREE_RENAME_TEXTBLOCK", static_cast<char*>(tbPtr));

  TextBox editBox;
  char* renameText = iupAttribGet(ih, "RENAMETEXT");
  editBox.Text(iupwinuiStringToHString(renameText ? renameText : (currentTitle ? currentTitle : "")));
  iupAttribSet(ih, "RENAMETEXT", nullptr);
  iupwinuiUpdateControlFont(ih, editBox);
  editBox.MinWidth(titleBlock.ActualWidth() + 20);

  titlePanel.Children().InsertAt(tbIndex, editBox);
  editBox.Focus(FocusState::Programmatic);
  editBox.SelectAll();

  editBox.KeyDown([ih, editBox](IInspectable const&, KeyRoutedEventArgs const& args) {
    if (args.Key() == Windows::System::VirtualKey::Enter)
    {
      winuiTreeFinishRenameEditing(ih, editBox, 2);
      args.Handled(true);
    }
    else if (args.Key() == Windows::System::VirtualKey::Escape)
    {
      winuiTreeFinishRenameEditing(ih, editBox, 0);
      args.Handled(true);
    }
  });

  editBox.LostFocus([ih, editBox](IInspectable const&, RoutedEventArgs const&) {
    if (iupAttribGet(ih, "_IUPWINUI_TREE_RENAME_ID"))
      winuiTreeFinishRenameEditing(ih, editBox, 1);
  });

  (void)value;
  return 0;
}

static void winuiTreeCancelRenameClick(IupWinUITreeAux* aux)
{
  if (aux->renameTimer)
    aux->renameTimer.Stop();
}

static void winuiTreeStartRenameClick(Ihandle* ih, IupWinUITreeAux* aux)
{
  Microsoft::UI::Dispatching::DispatcherQueue dq = Microsoft::UI::Dispatching::DispatcherQueue::GetForCurrentThread();
  if (!aux->renameTimer)
  {
    if (!dq)
      return;
    aux->renameTimer = dq.CreateTimer();
    aux->renameTimer.IsRepeating(false);
    aux->renameTimer.Tick([ih](Microsoft::UI::Dispatching::DispatcherQueueTimer const&, IInspectable const&) {
      auto* a = iupObjectCheck(ih) ? winuiGetAux<IupWinUITreeAux>(ih, IUPWINUI_TREE_AUX) : nullptr;
      if (a && a->currentId >= 0 && !(GetKeyState(VK_LBUTTON) & 0x8000))
        winuiTreeSetRenameAttrib(ih, nullptr);
    });
  }
  aux->renameTimer.Interval(std::chrono::milliseconds(GetDoubleClickTime()));
  aux->renameTimer.Start();
}

/****************************************************************************
 * Image Attribute Handlers
 ****************************************************************************/

static int winuiTreeSetImageAttrib(Ihandle* ih, int id, const char* value)
{
  TreeViewNode node = winuiTreeGetNode(ih, id);
  if (!node)
    return 0;

  if (value)
  {
    void* imghandle = iupImageGetImage(value, ih, 0, nullptr);
    if (imghandle)
      winuiTreeSetNodeImage(ih, node, imghandle);
  }
  else
  {
    bool isBranch = node.HasChildren() || node.HasUnrealizedChildren();
    void* def_image;
    if (isBranch)
      def_image = node.IsExpanded() ? ih->data->def_image_expanded : ih->data->def_image_collapsed;
    else
      def_image = ih->data->def_image_leaf;
    winuiTreeSetNodeImage(ih, node, def_image);
  }

  return 1;
}

static int winuiTreeSetImageExpandedAttrib(Ihandle* ih, int id, const char* value)
{
  TreeViewNode node = winuiTreeGetNode(ih, id);
  if (!node)
    return 0;

  iupAttribSetStrId(ih, "_IUPWINUI_TREE_IMGEXP", id, value);

  if (node.IsExpanded() && value)
  {
    void* imghandle = iupImageGetImage(value, ih, 0, nullptr);
    if (imghandle)
      winuiTreeSetNodeImage(ih, node, imghandle);
  }

  return 1;
}

static int winuiTreeSetImageLeafAttrib(Ihandle* ih, const char* value)
{
  ih->data->def_image_leaf = iupImageGetImage(value, ih, 0, nullptr);
  winuiTreeUpdateImages(ih, ITREE_UPDATEIMAGE_LEAF);
  return 1;
}

static int winuiTreeSetImageBranchCollapsedAttrib(Ihandle* ih, const char* value)
{
  ih->data->def_image_collapsed = iupImageGetImage(value, ih, 0, nullptr);
  winuiTreeUpdateImages(ih, ITREE_UPDATEIMAGE_COLLAPSED);
  return 1;
}

static int winuiTreeSetImageBranchExpandedAttrib(Ihandle* ih, const char* value)
{
  ih->data->def_image_expanded = iupImageGetImage(value, ih, 0, nullptr);
  winuiTreeUpdateImages(ih, ITREE_UPDATEIMAGE_EXPANDED);
  return 1;
}

/****************************************************************************
 * Per-Node Styling (COLOR)
 ****************************************************************************/

static int winuiTreeSetColorAttrib(Ihandle* ih, int id, const char* value)
{
  TreeViewNode node = winuiTreeGetNode(ih, id);
  if (!node)
    return 0;

  unsigned char r, g, b;
  if (iupStrToRGB(value, &r, &g, &b))
  {
    Windows::UI::Color color;
    color.A = 255;
    color.R = r;
    color.G = g;
    color.B = b;
    Media::SolidColorBrush brush(color);
    winuiTreeSetNodeProperty(node, L"Color", brush);
  }

  return 0;
}

static int winuiTreeSetTitleFontAttrib(Ihandle* ih, int id, const char* value)
{
  TreeViewNode node = winuiTreeGetNode(ih, id);
  if (!node)
    return 0;

  if (value && value[0])
    winuiTreeSetNodeProperty(node, L"NodeFont", box_value(iupwinuiStringToHString(value)));
  else
  {
    auto ps = node.Content().try_as<Windows::Foundation::Collections::PropertySet>();
    if (ps && ps.HasKey(L"NodeFont"))
    {
      ps.Remove(L"NodeFont");
      node.Content(ps);
    }
  }

  winuiTreeApplyNodeFontNow(ih, node);

  return 0;
}

static char* winuiTreeGetTitleFontAttrib(Ihandle* ih, int id)
{
  return winuiTreeGetNodeFont(winuiTreeGetNode(ih, id));
}

static char* winuiTreeGetColorAttrib(Ihandle* ih, int id)
{
  TreeViewNode node = winuiTreeGetNode(ih, id);
  if (!node)
    return nullptr;

  auto ps = node.Content().try_as<Windows::Foundation::Collections::PropertySet>();
  if (!ps || !ps.HasKey(L"Color"))
    return nullptr;

  auto brush = ps.Lookup(L"Color").try_as<Media::SolidColorBrush>();
  if (!brush)
    return nullptr;

  auto color = brush.Color();
  return iupStrReturnRGB(color.R, color.G, color.B);
}

/****************************************************************************
 * TOGGLEVALUE / TOGGLEVISIBLE
 ****************************************************************************/

static int winuiTreeSetToggleValueAttrib(Ihandle* ih, int id, const char* value)
{
  if (!ih->data->show_toggle)
    return 0;

  TreeViewNode node = winuiTreeGetNode(ih, id);
  if (!node)
    return 0;

  bool hidden;
  winuiTreeGetNodeToggleState(node, &hidden);

  int state = iupStrEqualNoCase(value, "ON") ? 1 : 0;
  if (ih->data->show_toggle == 2 && iupStrEqualNoCase(value, "NOTDEF"))
    state = -1;

  winuiTreeUpdateToggle(ih, node, state, hidden);
  return 0;
}

static char* winuiTreeGetToggleValueAttrib(Ihandle* ih, int id)
{
  if (!ih->data->show_toggle)
    return nullptr;

  TreeViewNode node = winuiTreeGetNode(ih, id);
  if (!node)
    return nullptr;

  int state = winuiTreeGetNodeToggleState(node, nullptr);
  if (state == -1 && ih->data->show_toggle != 2)
    state = 0;
  return iupStrReturnChecked(state);
}

static int winuiTreeSetToggleVisibleAttrib(Ihandle* ih, int id, const char* value)
{
  if (!ih->data->show_toggle)
    return 0;

  TreeViewNode node = winuiTreeGetNode(ih, id);
  if (!node)
    return 0;

  int state = winuiTreeGetNodeToggleState(node, nullptr);
  winuiTreeUpdateToggle(ih, node, state, iupStrBoolean(value) ? false : true);

  return 0;
}

static char* winuiTreeGetToggleVisibleAttrib(Ihandle* ih, int id)
{
  if (!ih->data->show_toggle)
    return nullptr;

  TreeViewNode node = winuiTreeGetNode(ih, id);
  if (!node)
    return nullptr;

  bool hidden;
  winuiTreeGetNodeToggleState(node, &hidden);
  return iupStrReturnBoolean(!hidden);
}

/****************************************************************************
 * BGCOLOR / FGCOLOR
 ****************************************************************************/

static int winuiTreeSetBgColorAttrib(Ihandle* ih, const char* value)
{
  unsigned char r, g, b;
  if (!iupStrToRGB(value, &r, &g, &b))
    return 0;

  iupwinuiSetBgColor(ih->handle, r, g, b);
  return 1;
}

static int winuiTreeSetFgColorAttrib(Ihandle* ih, const char* value)
{
  unsigned char r, g, b;
  if (!iupStrToRGB(value, &r, &g, &b))
    return 0;

  TreeView treeView = winuiTreeGetTreeView(ih);
  if (treeView)
  {
    Windows::UI::Color color;
    color.A = 255;
    color.R = r;
    color.G = g;
    color.B = b;
    treeView.Foreground(Media::SolidColorBrush(color));
    winuiTreeApplyItemTemplate(ih, treeView, value);
  }

  return 1;
}

void winuiTreeRefreshThemeColors(Ihandle* ih)
{
  winuiTreeSetBgColorAttrib(ih, IupGetGlobal("TXTBGCOLOR"));

  TreeView treeView = winuiTreeGetTreeView(ih);
  if (treeView)
    winuiTreeApplyItemTemplate(ih, treeView, iupAttribGetStr(ih, "FGCOLOR"));
}

/****************************************************************************
 * INDENTATION / SPACING
 ****************************************************************************/

static int winuiTreeSetIndentationAttrib(Ihandle* ih, const char* value)
{
  int indent;
  if (!iupStrToInt(value, &indent))
    return 0;

  iupAttribSetInt(ih, "INDENTATION", indent);
  winuiTreeApplyItemMetricsAll(ih);
  return 0;
}

static char* winuiTreeGetIndentationAttrib(Ihandle* ih)
{
  char* value = iupAttribGet(ih, "INDENTATION");
  if (value)
    return value;

  return iupStrReturnInt(static_cast<int>(16 * iupwinuiGetScale(ih) + 0.5));
}

static void winuiTreeUpdateSpacingResources(Ihandle* ih, TreeView treeView)
{
  double spacing = ih->data->spacing / iupwinuiGetScale(ih);
  double minHeight = spacing > 0 ? spacing * 2 : 0.0;
  Thickness margin = {0, spacing, 0, spacing};
  Thickness padding = {0, 0, 0, 0};

  treeView.Resources().Insert(box_value(L"TreeViewItemMinHeight"), box_value(minHeight));
  treeView.Resources().Insert(box_value(L"TreeViewItemPresenterMargin"), box_value(margin));
  treeView.Resources().Insert(box_value(L"TreeViewItemPresenterPadding"), box_value(padding));
}

static int winuiTreeSetSpacingAttrib(Ihandle* ih, const char* value)
{
  if (!iupStrToInt(value, &ih->data->spacing))
    return 1;

  if (ih->handle)
  {
    TreeView treeView = winuiTreeGetTreeView(ih);
    if (treeView)
      winuiTreeUpdateSpacingResources(ih, treeView);
    winuiTreeApplyItemMetricsAll(ih);
    return 0;
  }

  return 1;
}

/****************************************************************************
 * Font Attribute Handler
 ****************************************************************************/

static int winuiTreeSetFontAttrib(Ihandle* ih, const char* value)
{
  if (!iupdrvSetFontAttrib(ih, value))
    return 0;

  auto treeView = winuiGetHandle<TreeView>(ih);
  if (treeView)
    winuiTreeApplyItemTemplate(ih, treeView, iupAttribGetStr(ih, "FGCOLOR"));

  return 1;
}

static int winuiTreeConvertXYToPos(Ihandle* ih, int x, int y)
{
  TreeView treeView = winuiTreeGetTreeView(ih);
  if (!treeView)
    return -1;

  double scale = iupwinuiGetScale(ih);
  Point pt = treeView.TransformToVisual(nullptr).TransformPoint(Point{static_cast<float>(x / scale), static_cast<float>(y / scale)});
  auto elements = Media::VisualTreeHelper::FindElementsInHostCoordinates(pt, treeView);

  for (auto const& elem : elements)
  {
    auto tvi = elem.try_as<Controls::TreeViewItem>();
    if (tvi)
    {
      TreeViewNode node = treeView.NodeFromContainer(tvi);
      if (node)
        return winuiTreeFindNodeId(ih, node);
    }
  }

  return -1;
}

/****************************************************************************
 * WinUI Default Images (modern style)
 ****************************************************************************/

#define ITREE_IMG_WIDTH   16
#define ITREE_IMG_HEIGHT  16

#define OO  0,0,0,0
#define FE  198,138,22,255
#define FH  255,218,90,255
#define FB  255,193,7,255
#define FM  255,179,0,255
#define FD  245,163,0,255
#define FI  232,200,96,255
#define FF  255,213,79,255
#define GE  176,176,176,255
#define GW  255,255,255,255
#define GF  0,120,212,255
#define GL  91,168,224,255
#define GT  208,208,208,255

static unsigned char winui_img_leaf[ITREE_IMG_WIDTH * ITREE_IMG_HEIGHT * 4] =
{
  OO, OO, OO, OO, OO, OO, OO, OO, OO, OO, OO, OO, OO, OO, OO, OO,
  OO, OO, OO, GE, GE, GE, GE, GE, GE, GE, GE, GE, GE, OO, OO, OO,
  OO, OO, OO, GE, GW, GW, GW, GW, GW, GW, GL, GL, GE, OO, OO, OO,
  OO, OO, OO, GE, GW, GW, GW, GW, GW, GW, GL, GF, GE, OO, OO, OO,
  OO, OO, OO, GE, GW, GW, GW, GW, GW, GW, GE, GE, GE, OO, OO, OO,
  OO, OO, OO, GE, GW, GW, GW, GW, GW, GW, GW, GW, GE, OO, OO, OO,
  OO, OO, OO, GE, GW, GW, GW, GW, GW, GW, GW, GW, GE, OO, OO, OO,
  OO, OO, OO, GE, GW, GW, GW, GW, GW, GW, GW, GW, GE, OO, OO, OO,
  OO, OO, OO, GE, GW, GW, GW, GW, GW, GW, GW, GW, GE, OO, OO, OO,
  OO, OO, OO, GE, GW, GW, GW, GW, GW, GW, GW, GW, GE, OO, OO, OO,
  OO, OO, OO, GE, GW, GW, GW, GW, GW, GW, GW, GW, GE, OO, OO, OO,
  OO, OO, OO, GE, GW, GW, GW, GW, GW, GW, GW, GW, GE, OO, OO, OO,
  OO, OO, OO, GE, GW, GW, GW, GW, GW, GW, GW, GW, GE, OO, OO, OO,
  OO, OO, OO, GE, GE, GE, GE, GE, GE, GE, GE, GE, GE, OO, OO, OO,
  OO, OO, OO, OO, OO, OO, OO, OO, OO, OO, OO, OO, OO, OO, OO, OO,
  OO, OO, OO, OO, OO, OO, OO, OO, OO, OO, OO, OO, OO, OO, OO, OO
};

static unsigned char winui_img_collapsed[ITREE_IMG_WIDTH * ITREE_IMG_HEIGHT * 4] =
{
  OO, OO, OO, OO, OO, OO, OO, OO, OO, OO, OO, OO, OO, OO, OO, OO,
  OO, OO, FE, FE, FE, FE, FE, OO, OO, OO, OO, OO, OO, OO, OO, OO,
  OO, FE, FH, FH, FH, FH, FH, FE, OO, OO, OO, OO, OO, OO, OO, OO,
  FE, FH, FH, FH, FH, FH, FH, FH, FH, FH, FH, FH, FH, FE, OO, OO,
  FE, FB, FB, FB, FB, FB, FB, FB, FB, FB, FB, FB, FB, FE, OO, OO,
  FE, FB, FB, FB, FB, FB, FB, FB, FB, FB, FB, FB, FB, FE, OO, OO,
  FE, FB, FB, FB, FB, FB, FB, FB, FB, FB, FB, FB, FB, FE, OO, OO,
  FE, FB, FB, FB, FB, FB, FB, FB, FB, FB, FB, FB, FB, FE, OO, OO,
  FE, FM, FM, FM, FM, FM, FM, FM, FM, FM, FM, FM, FM, FE, OO, OO,
  FE, FM, FM, FM, FM, FM, FM, FM, FM, FM, FM, FM, FM, FE, OO, OO,
  FE, FD, FD, FD, FD, FD, FD, FD, FD, FD, FD, FD, FD, FE, OO, OO,
  FE, FD, FD, FD, FD, FD, FD, FD, FD, FD, FD, FD, FD, FE, OO, OO,
  FE, FE, FE, FE, FE, FE, FE, FE, FE, FE, FE, FE, FE, FE, OO, OO,
  OO, OO, OO, OO, OO, OO, OO, OO, OO, OO, OO, OO, OO, OO, OO, OO,
  OO, OO, OO, OO, OO, OO, OO, OO, OO, OO, OO, OO, OO, OO, OO, OO,
  OO, OO, OO, OO, OO, OO, OO, OO, OO, OO, OO, OO, OO, OO, OO, OO
};

static unsigned char winui_img_expanded[ITREE_IMG_WIDTH * ITREE_IMG_HEIGHT * 4] =
{
  OO, OO, OO, OO, OO, OO, OO, OO, OO, OO, OO, OO, OO, OO, OO, OO,
  OO, OO, FE, FE, FE, FE, FE, OO, OO, OO, OO, OO, OO, OO, OO, OO,
  OO, FE, FH, FH, FH, FH, FH, FE, OO, OO, OO, OO, OO, OO, OO, OO,
  FE, FH, FH, FH, FH, FH, FH, FH, FH, FH, FH, FH, FH, FE, OO, OO,
  FE, FI, FI, FI, FI, FI, FI, FI, FI, FI, FI, FI, FI, FE, OO, OO,
  FE, FI, FI, FI, FI, FI, FI, FI, FI, FI, FI, FI, FI, FE, OO, OO,
  FE, FE, FE, FE, FE, FE, FE, FE, FE, FE, FE, FE, FE, FE, FE, OO,
  FE, FF, FF, FF, FF, FF, FF, FF, FF, FF, FF, FF, FF, FF, FE, OO,
  FE, FF, FF, FF, FF, FF, FF, FF, FF, FF, FF, FF, FF, FF, FE, OO,
  FE, FB, FB, FB, FB, FB, FB, FB, FB, FB, FB, FB, FB, FB, FE, OO,
  FE, FM, FM, FM, FM, FM, FM, FM, FM, FM, FM, FM, FM, FM, FE, OO,
  FE, FD, FD, FD, FD, FD, FD, FD, FD, FD, FD, FD, FD, FD, FE, OO,
  FE, FE, FE, FE, FE, FE, FE, FE, FE, FE, FE, FE, FE, FE, FE, OO,
  OO, OO, OO, OO, OO, OO, OO, OO, OO, OO, OO, OO, OO, OO, OO, OO,
  OO, OO, OO, OO, OO, OO, OO, OO, OO, OO, OO, OO, OO, OO, OO, OO,
  OO, OO, OO, OO, OO, OO, OO, OO, OO, OO, OO, OO, OO, OO, OO, OO
};

static unsigned char winui_img_blank[ITREE_IMG_WIDTH * ITREE_IMG_HEIGHT * 4] =
{
  OO, OO, OO, OO, OO, OO, OO, OO, OO, OO, OO, OO, OO, OO, OO, OO,
  OO, OO, OO, GE, GE, GE, GE, GE, GE, GE, GE, GE, GE, OO, OO, OO,
  OO, OO, OO, GE, GW, GW, GW, GW, GW, GW, GW, GW, GE, OO, OO, OO,
  OO, OO, OO, GE, GW, GW, GW, GW, GW, GW, GW, GW, GE, OO, OO, OO,
  OO, OO, OO, GE, GW, GW, GW, GW, GW, GW, GW, GW, GE, OO, OO, OO,
  OO, OO, OO, GE, GW, GW, GW, GW, GW, GW, GW, GW, GE, OO, OO, OO,
  OO, OO, OO, GE, GW, GW, GW, GW, GW, GW, GW, GW, GE, OO, OO, OO,
  OO, OO, OO, GE, GW, GW, GW, GW, GW, GW, GW, GW, GE, OO, OO, OO,
  OO, OO, OO, GE, GW, GW, GW, GW, GW, GW, GW, GW, GE, OO, OO, OO,
  OO, OO, OO, GE, GW, GW, GW, GW, GW, GW, GW, GW, GE, OO, OO, OO,
  OO, OO, OO, GE, GW, GW, GW, GW, GW, GW, GW, GW, GE, OO, OO, OO,
  OO, OO, OO, GE, GW, GW, GW, GW, GW, GW, GW, GW, GE, OO, OO, OO,
  OO, OO, OO, GE, GW, GW, GW, GW, GW, GW, GW, GW, GE, OO, OO, OO,
  OO, OO, OO, GE, GE, GE, GE, GE, GE, GE, GE, GE, GE, OO, OO, OO,
  OO, OO, OO, OO, OO, OO, OO, OO, OO, OO, OO, OO, OO, OO, OO, OO,
  OO, OO, OO, OO, OO, OO, OO, OO, OO, OO, OO, OO, OO, OO, OO, OO
};

static unsigned char winui_img_paper[ITREE_IMG_WIDTH * ITREE_IMG_HEIGHT * 4] =
{
  OO, OO, OO, OO, OO, OO, OO, OO, OO, OO, OO, OO, OO, OO, OO, OO,
  OO, OO, OO, GE, GE, GE, GE, GE, GE, GE, GE, GE, GE, OO, OO, OO,
  OO, OO, OO, GE, GW, GW, GW, GW, GW, GW, GL, GL, GE, OO, OO, OO,
  OO, OO, OO, GE, GW, GW, GW, GW, GW, GW, GL, GF, GE, OO, OO, OO,
  OO, OO, OO, GE, GW, GW, GW, GW, GW, GW, GE, GE, GE, OO, OO, OO,
  OO, OO, OO, GE, GW, GW, GW, GW, GW, GW, GW, GW, GE, OO, OO, OO,
  OO, OO, OO, GE, GW, GT, GT, GT, GT, GT, GT, GW, GE, OO, OO, OO,
  OO, OO, OO, GE, GW, GW, GW, GW, GW, GW, GW, GW, GE, OO, OO, OO,
  OO, OO, OO, GE, GW, GT, GT, GT, GT, GT, GT, GW, GE, OO, OO, OO,
  OO, OO, OO, GE, GW, GW, GW, GW, GW, GW, GW, GW, GE, OO, OO, OO,
  OO, OO, OO, GE, GW, GT, GT, GT, GT, GT, GW, GW, GE, OO, OO, OO,
  OO, OO, OO, GE, GW, GW, GW, GW, GW, GW, GW, GW, GE, OO, OO, OO,
  OO, OO, OO, GE, GW, GW, GW, GW, GW, GW, GW, GW, GE, OO, OO, OO,
  OO, OO, OO, GE, GE, GE, GE, GE, GE, GE, GE, GE, GE, OO, OO, OO,
  OO, OO, OO, OO, OO, OO, OO, OO, OO, OO, OO, OO, OO, OO, OO, OO,
  OO, OO, OO, OO, OO, OO, OO, OO, OO, OO, OO, OO, OO, OO, OO, OO
};

#undef OO
#undef FE
#undef FH
#undef FB
#undef FM
#undef FD
#undef FI
#undef FF
#undef GE
#undef GW
#undef GF
#undef GL
#undef GT

static void winuiTreeInitializeImages()
{
  if (IupGetHandle("IMGLEAF_WINUI"))
    return;

  Ihandle* image_leaf = IupImageRGBA(ITREE_IMG_WIDTH, ITREE_IMG_HEIGHT, winui_img_leaf);
  Ihandle* image_collapsed = IupImageRGBA(ITREE_IMG_WIDTH, ITREE_IMG_HEIGHT, winui_img_collapsed);
  Ihandle* image_expanded = IupImageRGBA(ITREE_IMG_WIDTH, ITREE_IMG_HEIGHT, winui_img_expanded);
  Ihandle* image_blank = IupImageRGBA(ITREE_IMG_WIDTH, ITREE_IMG_HEIGHT, winui_img_blank);
  Ihandle* image_paper = IupImageRGBA(ITREE_IMG_WIDTH, ITREE_IMG_HEIGHT, winui_img_paper);

  IupSetHandle("IMGLEAF_WINUI", image_leaf);
  IupSetHandle("IMGCOLLAPSED_WINUI", image_collapsed);
  IupSetHandle("IMGEXPANDED_WINUI", image_expanded);
  IupSetHandle("IMGBLANK_WINUI", image_blank);
  IupSetHandle("IMGPAPER_WINUI", image_paper);
}

#undef ITREE_IMG_WIDTH
#undef ITREE_IMG_HEIGHT

static void winuiTreeInitDefaultImages(Ihandle* ih)
{
  char* img_name;

  img_name = iupAttribGetStr(ih, "IMAGELEAF");
  if (img_name && !iupStrEqualNoCase(img_name, "IMGLEAF"))
    ih->data->def_image_leaf = iupImageGetImage(img_name, ih, 0, nullptr);
  else
    ih->data->def_image_leaf = iupImageGetImage("IMGLEAF_WINUI", ih, 0, nullptr);

  img_name = iupAttribGetStr(ih, "IMAGEBRANCHCOLLAPSED");
  if (img_name && !iupStrEqualNoCase(img_name, "IMGCOLLAPSED"))
    ih->data->def_image_collapsed = iupImageGetImage(img_name, ih, 0, nullptr);
  else
    ih->data->def_image_collapsed = iupImageGetImage("IMGCOLLAPSED_WINUI", ih, 0, nullptr);

  img_name = iupAttribGetStr(ih, "IMAGEBRANCHEXPANDED");
  if (img_name && !iupStrEqualNoCase(img_name, "IMGEXPANDED"))
    ih->data->def_image_expanded = iupImageGetImage(img_name, ih, 0, nullptr);
  else
    ih->data->def_image_expanded = iupImageGetImage("IMGEXPANDED_WINUI", ih, 0, nullptr);
}

/****************************************************************************
 * Map / UnMap
 ****************************************************************************/

static int winuiTreeMapMethod(Ihandle* ih)
{
  auto* aux = new IupWinUITreeAux();

  TreeView treeView;
  treeView.HorizontalAlignment(HorizontalAlignment::Left);
  treeView.VerticalAlignment(VerticalAlignment::Top);
  treeView.CanReorderItems(false);

  if (ih->data->mark_mode == ITREE_MARK_MULTIPLE)
    treeView.SelectionMode(TreeViewSelectionMode::Multiple);
  else
    treeView.SelectionMode(TreeViewSelectionMode::Single);

  winuiTreeUpdateSpacingResources(ih, treeView);

  if (iupAttribGetBoolean(ih, "HIDEBUTTONS"))
  {
    Style itemStyle{winrt::xaml_typename<TreeViewItem>()};
    itemStyle.Setters().Append(Setter{TreeViewItem::GlyphOpacityProperty(), box_value(0.0)});
    treeView.ItemContainerStyle(itemStyle);
  }

  aux->expandingToken = treeView.Expanding([ih](TreeView const&, TreeViewExpandingEventArgs const& args) {
    winuiTreeExpandingHandler(ih, args.Node());
    winuiTreeMarkAutomationNames(ih);
  });

  aux->layoutUpdatedToken = treeView.LayoutUpdated([ih](IInspectable const&, IInspectable const&) {
    auto* a = winuiGetAux<IupWinUITreeAux>(ih, IUPWINUI_TREE_AUX);
    if (!a)
      return;

    winuiTreeHookContainerContentChanging(ih, a);

    if (!a->namesDirty)
      return;
    a->namesDirty = false;
    winuiTreeUpdateAutomationNames(ih);
  });

  aux->collapsedToken = treeView.Collapsed([ih](TreeView const&, TreeViewCollapsedEventArgs const& args) {
    winuiTreeCollapsedHandler(ih, args.Node());
  });

  aux->itemInvokedToken = treeView.ItemInvoked([ih](TreeView const&, TreeViewItemInvokedEventArgs const& args) {
    TreeViewNode node = args.InvokedItem().try_as<TreeViewNode>();
    auto* a = winuiGetAux<IupWinUITreeAux>(ih, IUPWINUI_TREE_AUX);
    bool by_pointer = a && a->invokeByPointer;
    bool by_enter = a && a->invokeByEnter;
    int click_id = a ? a->renameClickId : -1;
    if (a)
    {
      a->invokeByPointer = false;
      a->invokeByEnter = false;
      a->renameClickId = -1;
    }

    if (ih->data->mark_mode == ITREE_MARK_MULTIPLE)
      winuiTreeClickMark(ih, node);

    if (by_enter)
      winuiTreeItemInvokedHandler(ih, node);
    else if (by_pointer && a)
    {
      ULONGLONG now = GetTickCount64();
      bool second_click = now - a->lastPointerInvoke <= GetDoubleClickTime();
      a->lastPointerInvoke = now;
      if (!second_click && click_id >= 0 && click_id == winuiTreeFindNodeId(ih, node))
        winuiTreeStartRenameClick(ih, a);
    }
  });

  aux->invokePressHandler = box_value(PointerEventHandler([ih](IInspectable const&, PointerRoutedEventArgs const& args) {
    auto* a = winuiGetAux<IupWinUITreeAux>(ih, IUPWINUI_TREE_AUX);
    if (!a)
      return;
    winuiTreeCancelRenameClick(a);
    a->invokeByPointer = true;
    a->invokeByEnter = false;
    a->renameClickId = -1;

    TreeView tv = winuiTreeGetTreeView(ih);
    TreeViewNode node = winuiTreeNodeFromSource(ih, args.OriginalSource());
    uint32_t index;
    if (tv && node && ih->data->show_rename == ITREE_RENAME_YES &&
        args.GetCurrentPoint(nullptr).Properties().IsLeftButtonPressed() &&
        !(GetKeyState(VK_SHIFT) & 0x8000) && !(GetKeyState(VK_CONTROL) & 0x8000) &&
        tv.SelectedNodes().IndexOf(node, index))
    {
      int id = winuiTreeFindNodeId(ih, node);
      if (id >= 0 && id == a->currentId)
        a->renameClickId = id;
    }
  }));
  treeView.AddHandler(UIElement::PointerPressedEvent(), aux->invokePressHandler, true);

  aux->invokeKeyHandler = box_value(KeyEventHandler([ih](IInspectable const&, KeyRoutedEventArgs const& args) {
    auto* a = winuiGetAux<IupWinUITreeAux>(ih, IUPWINUI_TREE_AUX);
    if (!a)
      return;
    winuiTreeCancelRenameClick(a);
    a->invokeByPointer = false;
    a->invokeByEnter = args.Key() == Windows::System::VirtualKey::Enter;
  }));
  treeView.AddHandler(UIElement::KeyDownEvent(), aux->invokeKeyHandler, true);

  aux->selectionChangedToken = treeView.SelectionChanged([ih](TreeView const&, TreeViewSelectionChangedEventArgs const&) {
    winuiTreeUpdateFocusRing(ih);
    auto* sel_aux = winuiGetAux<IupWinUITreeAux>(ih, IUPWINUI_TREE_AUX);
    if (!sel_aux || sel_aux->ignoreChange)
      return;

    /* creating a control from inside the XAML event crashes, hand it to the queue like the button does */
    Microsoft::UI::Dispatching::DispatcherQueue dq = Microsoft::UI::Dispatching::DispatcherQueue::GetForCurrentThread();
    if (dq)
    {
      dq.TryEnqueue([ih]() {
        if (iupObjectCheck(ih))
          winuiTreeSelectionChangedHandler(ih);
      });
    }
    else
      winuiTreeSelectionChangedHandler(ih);
  });

  aux->rightTappedToken = treeView.RightTapped([ih](IInspectable const&, RightTappedRoutedEventArgs const& args) {
    TreeView tv = winuiTreeGetTreeView(ih);
    if (tv)
    {
      DependencyObject source = args.OriginalSource().try_as<DependencyObject>();
      while (source)
      {
        auto tvi = source.try_as<Controls::TreeViewItem>();
        if (tvi)
        {
          TreeViewNode node = tv.NodeFromContainer(tvi);
          if (node)
          {
            int id = winuiTreeFindNodeId(ih, node);
            if (id >= 0)
            {
              auto* a = winuiGetAux<IupWinUITreeAux>(ih, IUPWINUI_TREE_AUX);
              if (a) a->ignoreChange = true;
              tv.SelectedNodes().Clear();
              tv.SelectedNodes().Append(node);
              if (a)
              {
                a->ignoreChange = false;
                winuiTreeStoreSelection(a, tv);
              }

              IFni cb = reinterpret_cast<IFni>(IupGetCallback(ih, "RIGHTCLICK_CB"));
              if (cb)
                cb(ih, id);
            }
          }
          break;
        }
        source = Media::VisualTreeHelper::GetParent(source);
      }
    }
    args.Handled(true);
  });

  aux->keyDownToken = treeView.KeyDown([ih](IInspectable const&, KeyRoutedEventArgs const& args) {
    int code = iupwinuiKeyDecode(static_cast<int>(args.Key()), args.KeyStatus().IsExtendedKey? 1: 0);
    if (code)
    {
      if (code == K_F2 && ih->data->show_rename)
      {
        winuiTreeSetRenameAttrib(ih, nullptr);
        args.Handled(true);
        return;
      }

      int ret = iupwinuiKeyIsDispatched(static_cast<int>(args.Key()))? IUP_DEFAULT: iupKeyCallKeyCb(ih, code);
      if (ret == IUP_CLOSE)
      {
        IupExitLoop();
        args.Handled(true);
        return;
      }
      if (ret == IUP_IGNORE)
      {
        args.Handled(true);
        return;
      }
    }
  });

  aux->doubleTappedToken = treeView.DoubleTapped([ih](IInspectable const&, DoubleTappedRoutedEventArgs const& args) {
    auto* a = winuiGetAux<IupWinUITreeAux>(ih, IUPWINUI_TREE_AUX);
    if (a)
      winuiTreeCancelRenameClick(a);

    TreeViewNode node = winuiTreeNodeFromSource(ih, args.OriginalSource());
    if (node)
      winuiTreeItemInvokedHandler(ih, node);
  });

  if (ih->data->show_toggle)
  {
    TappedEventHandler toggle_handler([ih](IInspectable const&, TappedRoutedEventArgs const& args) {
      winuiTreeToggleTapped(ih, args.OriginalSource());
    });
    aux->toggleTappedHandler = box_value(toggle_handler);
    treeView.AddHandler(UIElement::TappedEvent(), aux->toggleTappedHandler, true);
  }

  Canvas parentCanvas = iupwinuiGetParentCanvas(ih);
  if (parentCanvas)
    parentCanvas.Children().Append(treeView);

  aux->gotFocusToken = treeView.GotFocus([ih](IInspectable const&, RoutedEventArgs const&) {
    iupwinuiFocusInOutEvent(ih, 1);
    if (iupObjectCheck(ih))
      winuiTreeUpdateFocusRing(ih);
  });
  aux->lostFocusToken = treeView.LostFocus([ih](IInspectable const&, RoutedEventArgs const&) {
    iupwinuiFocusInOutEvent(ih, 0);
    if (iupObjectCheck(ih))
      winuiTreeUpdateFocusRing(ih);
  });

  winuiSetAux(ih, IUPWINUI_TREE_AUX, aux);

  iupwinuiAttachPointerEvents(ih, treeView, &aux->pointerHandlers);

  winuiTreeApplyItemTemplate(ih, treeView, iupAttribGetStr(ih, "FGCOLOR"));

  winuiStoreHandle(ih, treeView);

  IupSetCallback(ih, "_IUP_XY2POS_CB", reinterpret_cast<Icallback>(winuiTreeConvertXYToPos));

  winuiTreeInitDefaultImages(ih);

  if (iupAttribGetInt(ih, "ADDROOT"))
  {
    iupdrvTreeAddNode(ih, -1, ITREE_BRANCH, "", 0);

    /* focus the root; select it only in single mode (multiple would mark it and
       cascade the check to all children) */
    if (ih->data->mark_mode == ITREE_MARK_SINGLE)
    {
      TreeView tv = winuiTreeGetTreeView(ih);
      if (tv && tv.RootNodes().Size() > 0)
      {
        tv.SelectedNodes().Clear();
        tv.SelectedNodes().Append(tv.RootNodes().GetAt(0));
      }
    }
  }

  winuiTreeSetBgColorAttrib(ih, IupGetGlobal("TXTBGCOLOR"));

  if (IupGetCallback(ih, "DROPFILES_CB"))
    iupAttribSet(ih, "DROPFILESTARGET", "YES");

  return IUP_NOERROR;
}

static void winuiTreeUnMapMethod(Ihandle* ih)
{
  auto* aux = winuiGetAux<IupWinUITreeAux>(ih, IUPWINUI_TREE_AUX);

  if (ih->handle && aux)
  {
    TreeView treeView = winuiTreeGetTreeView(ih);
    if (treeView)
    {
      iupwinuiDetachPointerEvents(treeView, &aux->pointerHandlers);
      if (aux->dragItemsStartingToken)
        treeView.DragItemsStarting(aux->dragItemsStartingToken);
      if (aux->dragItemsCompletedToken)
        treeView.DragItemsCompleted(aux->dragItemsCompletedToken);

      event_token* token;
      winuiDropTargetRemoveHandlers(ih, treeView);
      token = reinterpret_cast<event_token*>(iupAttribGet(ih, "_IUPWINUI_DRAGOVER_TOKEN"));
      if (token) { treeView.DragOver(*token); delete token; iupAttribSet(ih, "_IUPWINUI_DRAGOVER_TOKEN", nullptr); }
      token = reinterpret_cast<event_token*>(iupAttribGet(ih, "_IUPWINUI_DROP_TOKEN"));
      if (token) { treeView.Drop(*token); delete token; iupAttribSet(ih, "_IUPWINUI_DROP_TOKEN", nullptr); }

      if (aux->containerContentChangingToken)
      {
        ListView listControl = winuiTreeFindListView(treeView);
        if (listControl)
          listControl.ContainerContentChanging(aux->containerContentChangingToken);
      }

      if (aux->layoutUpdatedToken)
        treeView.LayoutUpdated(aux->layoutUpdatedToken);
      if (aux->expandingToken)
        treeView.Expanding(aux->expandingToken);
      if (aux->collapsedToken)
        treeView.Collapsed(aux->collapsedToken);
      if (aux->itemInvokedToken)
        treeView.ItemInvoked(aux->itemInvokedToken);
      if (aux->selectionChangedToken)
        treeView.SelectionChanged(aux->selectionChangedToken);
      if (aux->rightTappedToken)
        treeView.RightTapped(aux->rightTappedToken);
      if (aux->keyDownToken)
        treeView.KeyDown(aux->keyDownToken);
      if (aux->doubleTappedToken)
        treeView.DoubleTapped(aux->doubleTappedToken);
      if (aux->toggleTappedHandler)
        treeView.RemoveHandler(UIElement::TappedEvent(), aux->toggleTappedHandler);
      if (aux->invokePressHandler)
        treeView.RemoveHandler(UIElement::PointerPressedEvent(), aux->invokePressHandler);
      if (aux->invokeKeyHandler)
        treeView.RemoveHandler(UIElement::KeyDownEvent(), aux->invokeKeyHandler);
      if (aux->gotFocusToken)
        treeView.GotFocus(aux->gotFocusToken);
      if (aux->lostFocusToken)
        treeView.LostFocus(aux->lostFocusToken);
    }

    void* tbPtr = reinterpret_cast<void*>(iupAttribGet(ih, "_IUPWINUI_TREE_RENAME_TEXTBLOCK"));
    if (tbPtr)
    {
      IInspectable release{nullptr};
      winrt::attach_abi(release, tbPtr);
      iupAttribSet(ih, "_IUPWINUI_TREE_RENAME_TEXTBLOCK", nullptr);
      iupAttribSet(ih, "_IUPWINUI_TREE_RENAME_ID", nullptr);
    }

    winuiTreeReleaseCacheNodes(ih, 0, ih->data->node_count);

    iupwinuiRemoveFromParent(ih);
    winuiReleaseHandle<TreeView>(ih);
  }

  if (aux && aux->renameTimer)
  {
    aux->renameTimer.Stop();
    aux->renameTimer = nullptr;
  }

  winuiFreeAux<IupWinUITreeAux>(ih, IUPWINUI_TREE_AUX);
  ih->handle = nullptr;
}

/****************************************************************************
 * Node Operations
 ****************************************************************************/

extern "C" IUP_SDK_API void iupdrvTreeAddNode(Ihandle* ih, int id, int kind, const char* title, int add)
{
  TreeView treeView = winuiTreeGetTreeView(ih);
  if (!treeView)
    return;

  TreeViewNode prevNode{nullptr};
  int kindPrev = ITREE_LEAF;

  if (id == IUP_INVALID_ID && ih->data->node_count != 0)
    id = iupTreeFindNodeId(ih, iupdrvTreeGetFocusNode(ih));

  if (id >= 0)
  {
    prevNode = winuiTreeGetNode(ih, id);
    if (!prevNode)
      return;

    if (prevNode.HasChildren() || prevNode.HasUnrealizedChildren())
      kindPrev = ITREE_BRANCH;
  }
  else if (id != -1)
  {
    if (!winuiTreeGetNode(ih, id))
      return;
  }

  TreeViewNode newNode;

  void* def_image = (kind == ITREE_BRANCH) ? ih->data->def_image_collapsed : ih->data->def_image_leaf;
  newNode.Content(winuiTreeCreateNodeContent(ih, title, def_image));

  if (kind == ITREE_BRANCH)
    newNode.HasUnrealizedChildren(true);

  if (!prevNode)
  {
    if (id == -1)
      treeView.RootNodes().InsertAt(0, newNode);
    else
      treeView.RootNodes().Append(newNode);
  }
  else if (add && kindPrev == ITREE_BRANCH)
  {
    prevNode.Children().InsertAt(0, newNode);
    prevNode.HasUnrealizedChildren(false);
    if (ih->data->add_expanded)
      winuiTreeSetBranchExpanded(ih, prevNode, id, true);
  }
  else
  {
    TreeViewNode parent = prevNode.Parent();
    if (parent)
    {
      uint32_t index = 0;
      parent.Children().IndexOf(prevNode, index);
      parent.Children().InsertAt(index + 1, newNode);
    }
    else
    {
      uint32_t index = 0;
      treeView.RootNodes().IndexOf(prevNode, index);
      treeView.RootNodes().InsertAt(index + 1, newNode);
    }
  }

  void* nodePtr = nullptr;
  winrt::copy_to_abi(newNode, nodePtr);

  if (prevNode)
    iupTreeAddToCache(ih, add, kindPrev, static_cast<InodeHandle*>(winrt::get_abi(prevNode)), static_cast<InodeHandle*>(nodePtr));
  else
    iupTreeAddToCache(ih, 0, 0, nullptr, static_cast<InodeHandle*>(nodePtr));

  if (ih->data->node_count == 1 && ih->data->mark_mode == ITREE_MARK_SINGLE)
  {
    auto* aux = winuiGetAux<IupWinUITreeAux>(ih, IUPWINUI_TREE_AUX);
    if (aux)
      aux->ignoreChange = true;
    treeView.SelectedNodes().Append(newNode);
    if (aux)
      aux->ignoreChange = false;
  }

  winuiTreeMarkAutomationNames(ih);
  winuiTreeSyncCurrent(ih, treeView);
}

extern "C" IUP_SDK_API InodeHandle* iupdrvTreeGetFocusNode(Ihandle* ih)
{
  int focus_id = iupAttribGetInt(ih, "_IUPWINUI_FOCUS_ID");
  if (focus_id >= 0 && focus_id < ih->data->node_count)
    return ih->data->node_cache[focus_id].node_handle;

  if (ih->data->node_count > 0)
    return ih->data->node_cache[0].node_handle;

  return nullptr;
}

static int winuiTreeCountChildrenRec(TreeViewNode const& node)
{
  int count = 0;
  auto children = node.Children();
  for (uint32_t i = 0; i < children.Size(); i++)
  {
    count++;
    count += winuiTreeCountChildrenRec(children.GetAt(i));
  }
  return count;
}

extern "C" IUP_SDK_API int iupdrvTreeTotalChildCount(Ihandle* ih, InodeHandle* node_handle)
{
  (void)ih;

  if (!node_handle)
    return 0;

  TreeViewNode node{nullptr};
  winrt::copy_from_abi(node, node_handle);

  if (!node)
    return 0;

  return winuiTreeCountChildrenRec(node);
}

extern "C" IUP_SDK_API void iupdrvTreeUpdateMarkMode(Ihandle* ih)
{
  TreeView treeView = winuiTreeGetTreeView(ih);
  if (!treeView)
    return;

  if (ih->data->mark_mode == ITREE_MARK_MULTIPLE)
    treeView.SelectionMode(TreeViewSelectionMode::Multiple);
  else
    treeView.SelectionMode(TreeViewSelectionMode::Single);
}

/****************************************************************************
 * Drag & Drop Node Copy
 ****************************************************************************/

static void winuiTreeChildRebuildCacheRec(Ihandle* ih, TreeViewNode const& node, int* id)
{
  auto children = node.Children();
  for (uint32_t i = 0; i < children.Size(); i++)
  {
    TreeViewNode child = children.GetAt(i);
    (*id)++;

    void* ptr = nullptr;
    winrt::copy_to_abi(child, ptr);
    ih->data->node_cache[*id].node_handle = static_cast<InodeHandle*>(ptr);

    winuiTreeChildRebuildCacheRec(ih, child, id);
  }
}

static void winuiTreeRebuildNodeCache(Ihandle* ih, int id, TreeViewNode const& node)
{
  void* ptr = nullptr;
  winrt::copy_to_abi(node, ptr);
  ih->data->node_cache[id].node_handle = static_cast<InodeHandle*>(ptr);
  winuiTreeChildRebuildCacheRec(ih, node, &id);
}

static TreeViewNode winuiTreeCopyNodeRec(Ihandle* dst, TreeViewNode const& srcNode, TreeViewNode const& dstParent, uint32_t position, TreeView const& dstTreeView)
{
  auto content = srcNode.Content();
  auto ps = content.try_as<Windows::Foundation::Collections::PropertySet>();

  TreeViewNode newNode;

  if (ps)
  {
    Windows::Foundation::Collections::PropertySet newPs;
    for (auto const& pair : ps)
      newPs.Insert(pair.Key(), pair.Value());
    newNode.Content(newPs);
  }
  else
  {
    newNode.Content(content);
  }

  bool isBranch = srcNode.HasChildren() || srcNode.HasUnrealizedChildren();
  if (isBranch)
    newNode.HasUnrealizedChildren(true);

  if (dstParent)
  {
    dstParent.Children().InsertAt(position, newNode);
    dstParent.HasUnrealizedChildren(false);
  }
  else
  {
    dstTreeView.RootNodes().InsertAt(position, newNode);
  }

  dst->data->node_count++;

  auto children = srcNode.Children();
  for (uint32_t i = 0; i < children.Size(); i++)
    winuiTreeCopyNodeRec(dst, children.GetAt(i), newNode, i, dstTreeView);

  if (isBranch && srcNode.IsExpanded())
    newNode.IsExpanded(true);

  return newNode;
}

extern "C" IUP_SDK_API void iupdrvTreeDragDropCopyNode(Ihandle* src, Ihandle* dst, InodeHandle* itemSrc, InodeHandle* itemDst)
{
  TreeView dstTreeView = winuiTreeGetTreeView(dst);
  if (!dstTreeView)
    return;

  TreeViewNode srcNode{nullptr};
  winrt::copy_from_abi(srcNode, itemSrc);
  if (!srcNode)
    return;

  TreeViewNode dstNode{nullptr};
  winrt::copy_from_abi(dstNode, itemDst);
  if (!dstNode)
    return;

  int id_dst = iupTreeFindNodeId(dst, itemDst);
  int id_new = id_dst + 1;
  int old_count = dst->data->node_count;

  TreeViewNode dstParent{nullptr};
  uint32_t position = 0;
  bool dstIsBranch = dstNode.HasChildren() || dstNode.HasUnrealizedChildren();

  if (dstIsBranch && dstNode.IsExpanded())
  {
    dstParent = dstNode;
    position = 0;
  }
  else
  {
    if (dstIsBranch)
    {
      int child_count = iupdrvTreeTotalChildCount(dst, itemDst);
      id_new += child_count;
    }

    dstParent = dstNode.Parent();
    if (dstParent)
    {
      uint32_t idx = 0;
      dstParent.Children().IndexOf(dstNode, idx);
      position = idx + 1;
    }
    else
    {
      uint32_t idx = 0;
      dstTreeView.RootNodes().IndexOf(dstNode, idx);
      position = idx + 1;
    }
  }

  TreeViewNode newNode = winuiTreeCopyNodeRec(dst, srcNode, dstParent, position, dstTreeView);

  int count = dst->data->node_count - old_count;
  iupTreeCopyMoveCache(dst, id_dst, id_new, count, 1);
  winuiTreeRebuildNodeCache(dst, id_new, newNode);

  (void)src;
}

/****************************************************************************
 * MOVENODE / COPYNODE
 ****************************************************************************/

static int winuiTreeCopyMoveNode(Ihandle* ih, int id_src, int id_dst, int is_copy)
{
  TreeView treeView = winuiTreeGetTreeView(ih);
  if (!treeView)
    return 0;

  TreeViewNode srcNode = winuiTreeGetNode(ih, id_src);
  if (!srcNode)
    return 0;

  TreeViewNode dstNode = winuiTreeGetNode(ih, id_dst);
  if (!dstNode)
    return 0;

  TreeViewNode ancestor = dstNode.Parent();
  while (ancestor)
  {
    if (winuiTreeFindNodeId(ih, ancestor) == id_src)
      return 0;
    ancestor = ancestor.Parent();
  }

  int id_new = id_dst + 1;
  int old_count = ih->data->node_count;

  TreeViewNode dstParent{nullptr};
  uint32_t position = 0;
  bool dstIsBranch = dstNode.HasChildren() || dstNode.HasUnrealizedChildren();

  if (dstIsBranch && dstNode.IsExpanded())
  {
    dstParent = dstNode;
    position = 0;
  }
  else
  {
    if (dstIsBranch)
    {
      int child_count = iupdrvTreeTotalChildCount(ih, static_cast<InodeHandle*>(winrt::get_abi(dstNode)));
      id_new += child_count;
    }

    dstParent = dstNode.Parent();
    if (dstParent)
    {
      uint32_t idx = 0;
      dstParent.Children().IndexOf(dstNode, idx);
      position = idx + 1;
    }
    else
    {
      uint32_t idx = 0;
      treeView.RootNodes().IndexOf(dstNode, idx);
      position = idx + 1;
    }
  }

  if (!is_copy && id_new == id_src)
    return 0;

  TreeViewNode newNode = winuiTreeCopyNodeRec(ih, srcNode, dstParent, position, treeView);

  int count = ih->data->node_count - old_count;
  iupTreeCopyMoveCache(ih, id_src, id_new, count, is_copy);

  if (!is_copy)
  {
    TreeViewNode srcParent = srcNode.Parent();
    if (srcParent)
    {
      uint32_t idx;
      if (srcParent.Children().IndexOf(srcNode, idx))
        srcParent.Children().RemoveAt(idx);
    }
    else
    {
      uint32_t idx;
      if (treeView.RootNodes().IndexOf(srcNode, idx))
        treeView.RootNodes().RemoveAt(idx);
    }

    ih->data->node_count = old_count;

    if (id_new > id_src)
      id_new -= count;

    winuiTreeReleaseCacheNodes(ih, id_new, count);
  }

  winuiTreeRebuildNodeCache(ih, id_new, newNode);

  return 1;
}

static int winuiTreeSetMoveNodeAttrib(Ihandle* ih, int id, const char* value)
{
  if (!ih->handle)
    return 0;

  int id_dst;
  if (!iupStrToInt(value, &id_dst))
    return 0;

  winuiTreeCopyMoveNode(ih, id, id_dst, 0);

  return 0;
}

static int winuiTreeSetCopyNodeAttrib(Ihandle* ih, int id, const char* value)
{
  if (!ih->handle)
    return 0;

  int id_dst;
  if (!iupStrToInt(value, &id_dst))
    return 0;

  winuiTreeCopyMoveNode(ih, id, id_dst, 1);

  return 0;
}

/****************************************************************************
 * Tree-Specific Drag Source
 *
 * TreeView intercepts drag gestures at the item level, so UIElement::CanDrag and
 * UIElement::DragStarting never fire.
 ****************************************************************************/

static int winuiTreeSetDragSourceAttrib(Ihandle* ih, const char* value)
{
  TreeView treeView = winuiTreeGetTreeView(ih);
  if (!treeView)
    return 1;

  auto* aux = winuiGetAux<IupWinUITreeAux>(ih, IUPWINUI_TREE_AUX);
  if (!aux)
    return 1;

  if (aux->dragItemsStartingToken)
  {
    treeView.DragItemsStarting(aux->dragItemsStartingToken);
    aux->dragItemsStartingToken = {};
  }
  if (aux->dragItemsCompletedToken)
  {
    treeView.DragItemsCompleted(aux->dragItemsCompletedToken);
    aux->dragItemsCompletedToken = {};
  }

  if (iupStrBoolean(value))
  {
    treeView.CanDragItems(true);

    aux->dragItemsStartingToken = treeView.DragItemsStarting([ih](TreeView const& tv, TreeViewDragItemsStartingEventArgs const& e) {
      char* drag_types = iupAttribGet(ih, "DRAGTYPES");
      if (!drag_types)
        return;

      auto items = e.Items();
      if (items.Size() == 0)
        return;

      TreeViewNode node{nullptr};
      auto item = items.GetAt(0);
      node = item.try_as<TreeViewNode>();
      if (!node)
      {
        for (int i = 0; i < ih->data->node_count; i++)
        {
          TreeViewNode n = winuiTreeGetNode(ih, i);
          if (n && n.Content() == item)
          {
            node = n;
            break;
          }
        }
      }

      if (!node)
        return;

      int id = iupTreeFindNodeId(ih, static_cast<InodeHandle*>(winrt::get_abi(node)));
      if (id < 0)
        return;

      uint32_t index;
      if (!tv.SelectedNodes().IndexOf(node, index))
      {
        auto* treeAux = winuiGetAux<IupWinUITreeAux>(ih, IUPWINUI_TREE_AUX);
        if (treeAux)
          treeAux->ignoreChange = true;
        tv.SelectedNodes().Clear();
        tv.SelectedNodes().Append(node);
        if (treeAux)
          treeAux->ignoreChange = false;
        winuiTreeSyncCurrent(ih, tv);
      }
      winuiTreeSetFocus(ih, id);

      auto dragbegin_cb = reinterpret_cast<IFnii>(IupGetCallback(ih, "DRAGBEGIN_CB"));
      if (dragbegin_cb)
      {
        int x, y;
        iupdrvGetCursorPos(&x, &y);
        iupdrvAddScreenOffset(&x, &y, 1);
        iupdrvScreenToClient(ih, &x, &y);
        if (dragbegin_cb(ih, x, y) == IUP_IGNORE)
        {
          e.Cancel(true);
          return;
        }
      }

      iupAttribSetInt(ih, "_IUP_TREE_SOURCEID", id);

      IFns datasize_cb = reinterpret_cast<IFns>(IupGetCallback(ih, "DRAGDATASIZE_CB"));
      auto dragdata_cb = reinterpret_cast<IFnsVi>(IupGetCallback(ih, "DRAGDATA_CB"));

      if (datasize_cb && dragdata_cb)
      {
        int size = datasize_cb(ih, drag_types);
        if (size > 0)
        {
          void* data = malloc(size);
          if (data)
          {
            dragdata_cb(ih, drag_types, data, size);
            winuiDragSetInProcessData(drag_types, data, size);
          }
        }
      }

      if (iupAttribGetBoolean(ih, "DRAGSOURCEMOVE"))
        e.Data().RequestedOperation(DataPackageOperation::Move | DataPackageOperation::Copy);
      else
        e.Data().RequestedOperation(DataPackageOperation::Copy);
    });

    aux->dragItemsCompletedToken = treeView.DragItemsCompleted([ih](TreeView const&, TreeViewDragItemsCompletedEventArgs const& e) {
      IFni dragend_cb = reinterpret_cast<IFni>(IupGetCallback(ih, "DRAGEND_CB"));
      if (dragend_cb)
      {
        int del = -1;
        if (e.DropResult() == DataPackageOperation::Move)
          del = 1;
        else if (e.DropResult() == DataPackageOperation::Copy)
          del = 0;
        dragend_cb(ih, del);
      }
      winuiDragDataCleanup();
    });
  }
  else
  {
    treeView.CanDragItems(false);
  }

  return 1;
}

/****************************************************************************
 * Class Initialization
 ****************************************************************************/

extern "C" IUP_SDK_API void iupdrvTreeAddBorders(Ihandle* ih, int* w, int* h)
{
  double scale = iupwinuiGetScale(ih);
  int border = static_cast<int>(ceil(4 * scale));
  int sb = iupdrvGetScrollbarSize();
  int indent_icon = static_cast<int>(ceil(44 * scale));  /* expander glyph + 1 indent step */

  *w += border + sb + indent_icon;
  *h += border;
}

extern "C" IUP_SDK_API void iupdrvTreeInitClass(Iclass* ic)
{
  winuiTreeInitializeImages();

  ic->Map = winuiTreeMapMethod;
  ic->UnMap = winuiTreeUnMapMethod;

  iupClassRegisterAttribute(ic, "FONT", nullptr, winuiTreeSetFontAttrib, IUPAF_SAMEASSYSTEM, "DEFAULTFONT", IUPAF_NOT_MAPPED);

  iupClassRegisterAttribute(ic, "VALUE", winuiTreeGetValueAttrib, winuiTreeSetValueAttrib, nullptr, nullptr, IUPAF_NO_INHERIT);

  iupClassRegisterAttributeId(ic, "TITLE", winuiTreeGetTitleAttrib, winuiTreeSetTitleAttrib, IUPAF_NO_INHERIT);
  iupClassRegisterAttributeId(ic, "STATE", winuiTreeGetStateAttrib, winuiTreeSetStateAttrib, IUPAF_NO_INHERIT);
  iupClassRegisterAttributeId(ic, "KIND", winuiTreeGetKindAttrib, nullptr, IUPAF_READONLY|IUPAF_NO_INHERIT);
  iupClassRegisterAttributeId(ic, "CHILDCOUNT", winuiTreeGetChildCountAttrib, nullptr, IUPAF_READONLY|IUPAF_NO_INHERIT);
  iupClassRegisterAttributeId(ic, "MARKED", winuiTreeGetMarkedAttrib, winuiTreeSetMarkedAttrib, IUPAF_NO_INHERIT);

  iupClassRegisterAttributeId(ic, "DEPTH", winuiTreeGetDepthAttrib, nullptr, IUPAF_READONLY|IUPAF_NO_INHERIT);
  iupClassRegisterAttributeId(ic, "PARENT", winuiTreeGetParentAttrib, nullptr, IUPAF_READONLY|IUPAF_NO_INHERIT);
  iupClassRegisterAttributeId(ic, "NEXT", winuiTreeGetNextAttrib, nullptr, IUPAF_READONLY|IUPAF_NO_INHERIT);
  iupClassRegisterAttributeId(ic, "PREVIOUS", winuiTreeGetPreviousAttrib, nullptr, IUPAF_READONLY|IUPAF_NO_INHERIT);
  iupClassRegisterAttributeId(ic, "FIRST", winuiTreeGetFirstAttrib, nullptr, IUPAF_READONLY|IUPAF_NO_INHERIT);
  iupClassRegisterAttributeId(ic, "LAST", winuiTreeGetLastAttrib, nullptr, IUPAF_READONLY|IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "ROOTCOUNT", winuiTreeGetRootCountAttrib, nullptr, nullptr, nullptr, IUPAF_READONLY|IUPAF_NO_INHERIT);

  iupClassRegisterAttribute(ic, "EXPANDALL", nullptr, winuiTreeSetExpandAllAttrib, nullptr, nullptr, IUPAF_WRITEONLY|IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "TOPITEM", nullptr, winuiTreeSetTopItemAttrib, nullptr, nullptr, IUPAF_WRITEONLY|IUPAF_NO_INHERIT);

  iupClassRegisterAttribute(ic, "MARK", nullptr, winuiTreeSetMarkAttrib, nullptr, nullptr, IUPAF_WRITEONLY|IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "MARKSTART", nullptr, winuiTreeSetMarkStartAttrib, nullptr, nullptr, IUPAF_NO_DEFAULTVALUE|IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "MARKEDNODES", winuiTreeGetMarkedNodesAttrib, winuiTreeSetMarkedNodesAttrib, nullptr, nullptr, IUPAF_NO_SAVE|IUPAF_NO_DEFAULTVALUE|IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "MARKWHENTOGGLE", nullptr, nullptr, nullptr, nullptr, IUPAF_NO_INHERIT);

  iupClassRegisterAttributeId(ic, "DELNODE", nullptr, winuiTreeSetDelNodeAttrib, IUPAF_WRITEONLY|IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "RENAME", nullptr, winuiTreeSetRenameAttrib, nullptr, nullptr, IUPAF_WRITEONLY|IUPAF_NO_INHERIT);

  iupClassRegisterAttributeId(ic, "IMAGE", nullptr, winuiTreeSetImageAttrib, IUPAF_IHANDLENAME|IUPAF_WRITEONLY|IUPAF_NO_INHERIT);
  iupClassRegisterAttributeId(ic, "IMAGEEXPANDED", nullptr, winuiTreeSetImageExpandedAttrib, IUPAF_IHANDLENAME|IUPAF_WRITEONLY|IUPAF_NO_INHERIT);

  iupClassRegisterAttribute(ic, "IMAGELEAF", nullptr, winuiTreeSetImageLeafAttrib, IUPAF_SAMEASSYSTEM, "IMGLEAF", IUPAF_IHANDLENAME|IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "IMAGEBRANCHCOLLAPSED", nullptr, winuiTreeSetImageBranchCollapsedAttrib, IUPAF_SAMEASSYSTEM, "IMGCOLLAPSED", IUPAF_IHANDLENAME|IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "IMAGEBRANCHEXPANDED", nullptr, winuiTreeSetImageBranchExpandedAttrib, IUPAF_SAMEASSYSTEM, "IMGEXPANDED", IUPAF_IHANDLENAME|IUPAF_NO_INHERIT);

  iupClassRegisterAttributeId(ic, "COLOR", winuiTreeGetColorAttrib, winuiTreeSetColorAttrib, IUPAF_NO_INHERIT);
  iupClassRegisterAttributeId(ic, "TITLEFONT", winuiTreeGetTitleFontAttrib, winuiTreeSetTitleFontAttrib, IUPAF_NO_INHERIT);

  iupClassRegisterAttribute(ic, "BGCOLOR", nullptr, winuiTreeSetBgColorAttrib, IUPAF_SAMEASSYSTEM, "TXTBGCOLOR", IUPAF_NO_SAVE);
  iupClassRegisterAttribute(ic, "FGCOLOR", nullptr, winuiTreeSetFgColorAttrib, IUPAF_SAMEASSYSTEM, "TXTFGCOLOR", IUPAF_DEFAULT);

  iupClassRegisterAttributeId(ic, "TOGGLEVALUE", winuiTreeGetToggleValueAttrib, winuiTreeSetToggleValueAttrib, IUPAF_NO_INHERIT);
  iupClassRegisterAttributeId(ic, "TOGGLEVISIBLE", winuiTreeGetToggleVisibleAttrib, winuiTreeSetToggleVisibleAttrib, IUPAF_NO_INHERIT);

  iupClassRegisterAttributeId(ic, "MOVENODE", nullptr, winuiTreeSetMoveNodeAttrib, IUPAF_NOT_MAPPED|IUPAF_WRITEONLY|IUPAF_NO_INHERIT);
  iupClassRegisterAttributeId(ic, "COPYNODE", nullptr, winuiTreeSetCopyNodeAttrib, IUPAF_NOT_MAPPED|IUPAF_WRITEONLY|IUPAF_NO_INHERIT);

  iupClassRegisterAttribute(ic, "INDENTATION", winuiTreeGetIndentationAttrib, winuiTreeSetIndentationAttrib, nullptr, nullptr, IUPAF_DEFAULT);
  iupClassRegisterAttribute(ic, "SPACING", iupTreeGetSpacingAttrib, winuiTreeSetSpacingAttrib, IUPAF_SAMEASSYSTEM, "0", IUPAF_NOT_MAPPED);

  iupClassRegisterAttribute(ic, "DRAGSOURCE", nullptr, winuiTreeSetDragSourceAttrib, nullptr, nullptr, IUPAF_NO_INHERIT);

  iupClassRegisterAttribute(ic, "EMPTYAS3STATE", nullptr, nullptr, nullptr, nullptr, IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "SCROLLVISIBLE", winuiTreeGetScrollVisibleAttrib, nullptr, nullptr, nullptr, IUPAF_READONLY|IUPAF_NO_INHERIT);
  iupClassRegisterAttribute(ic, "HIDELINES", nullptr, nullptr, nullptr, nullptr, IUPAF_NOT_SUPPORTED|IUPAF_NO_INHERIT);
}
