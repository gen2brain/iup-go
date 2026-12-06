// DOM applier/reader/input-router. Runs as an emcc --pre-js on main (drives Module directly)
// or in worker mode (dispatch posts events to the Worker).
(function () {
  if (globalThis.__iupInstallApplier) return;
  globalThis.__iupInstallApplier = function (dispatch) {
    if (globalThis.__iupApply && globalThis.__iupApply.__iupReal) return;
    globalThis.__iup = globalThis.__iup || { els: {}, next: 1 };
    var els = globalThis.__iup.els;
    var D = function (name) { dispatch.call(name, Array.prototype.slice.call(arguments, 1)); };
    var Dr = function (name, ret, types, args) { return dispatch.callRet(name, ret, types, args); };
    var Dt = function (name, types, args) { dispatch.callType(name, types, args); };
    // DOM e.buttons: 1 left, 2 right, 4 middle. IUP: button2 is the middle one, button3 the right one.
    var mmods = function (e) { return (e.shiftKey ? 1 : 0) | (e.ctrlKey ? 2 : 0) | (e.altKey ? 4 : 0) | ((e.buttons & 1) ? 8 : 0) | ((e.buttons & 4) ? 16 : 0) | ((e.buttons & 2) ? 32 : 0) | (e.metaKey ? 64 : 0); };
    // mouse coordinates relative to the element, offsetX is relative to whatever child is under the pointer
    var elXY = function (el, e) { var r = el.getBoundingClientRect(); return [Math.round(e.clientX - r.left), Math.round(e.clientY - r.top)]; };

    function iupWebInit(el, id) {
      el.style.border = 'none'; el.style.background = 'var(--iup-txtbg)'; el.setAttribute('allowfullscreen', '');
      el.addEventListener('load', function () {
        var u = '';
        try {
          var w = el.contentWindow, d = el.contentDocument;
          u = w.location.href;
          if (el.__iupEdit) d.designMode = 'on';
          d.addEventListener('input', function () { if (d.designMode === 'on') el.__iupDirty = true; });
          w.open = function (url) { if (url) Dt('iupwasmWebOnNewWindow', ['number', 'string'], [id, new URL(url, w.location.href).href]); return null; };
          d.addEventListener('click', function (e) {
            var a = e.target && e.target.closest ? e.target.closest('a[target]') : null;
            if (!a || !a.href || /^_(self|parent|top)$/i.test(a.target)) return;
            e.preventDefault();
            Dt('iupwasmWebOnNewWindow', ['number', 'string'], [id, a.href]);
          }, true);
          if (w.navigation) w.navigation.addEventListener('navigate', function (e) {
            if (!e.cancelable || e.hashChange || e.navigationType === 'reload' || e.navigationType === 'traverse') return;
            var to = e.destination.url;
            if (el.__iupAllow === to) { el.__iupAllow = null; return; }
            e.preventDefault();
            Dt('iupwasmWebOnNavigate', ['number', 'string'], [id, to]);
          });
        } catch (e) {}
        Dt('iupwasmWebOnLoad', ['number', 'string'], [id, u === 'about:blank' ? '' : u]);
      });
    }

    // switching between src and srcdoc navigates the old frame to about:blank first; a fresh frame loads once
    function iupWebLoad(el, id, url, html) {
      var n = document.createElement('iframe');
      for (var i = 0; i < el.attributes.length; i++) {
        var a = el.attributes[i];
        if (a.name !== 'src' && a.name !== 'srcdoc' && a.name !== 'sandbox') n.setAttribute(a.name, a.value);
      }
      for (var k in el) if (k.indexOf('__iup') === 0) n[k] = el[k];
      if (url != null) { n.setAttribute('sandbox', 'allow-scripts allow-forms allow-popups allow-modals'); n.src = url; }
      else n.srcdoc = html;
      iupWebInit(n, id);
      if (el.parentNode) el.parentNode.replaceChild(n, el);
      els[id] = n;
      return n;
    }

    // 1-based lin/col <-> char-offset over a multiline value
    // IUP text positions count characters, JS strings count UTF-16 units: a surrogate pair is one character
    function iupU2C(val, u) {
      var n = 0, i = 0;
      if (u > val.length) u = val.length;
      while (i < u) { i += (val.codePointAt(i) > 0xFFFF) ? 2 : 1; n++; }
      return n;
    }
    function iupC2U(val, c) {
      var n = 0, i = 0;
      while (n < c && i < val.length) { i += (val.codePointAt(i) > 0xFFFF) ? 2 : 1; n++; }
      return i;
    }
    globalThis.__iupU2C = iupU2C;
    function iupLcToPos(val, lin, col) {
      var lines = val.split('\n');
      if (lin < 1) lin = 1; if (lin > lines.length) lin = lines.length;
      var pos = 0;
      for (var i = 0; i < lin - 1; i++) pos += lines[i].length + 1;
      return pos + iupC2U(lines[lin - 1], (col < 1) ? 0 : col - 1);
    }
    function iupPosToLc(val, pos) {
      if (pos < 0) pos = 0; if (pos > val.length) pos = val.length;
      var before = val.slice(0, pos), ls = before.lastIndexOf('\n') + 1;
      return before.split('\n').length + ',' + (iupU2C(before.slice(ls), pos - ls) + 1);
    }

    function iupWireEdit(el, wid, editFn, caretFn) {
      // the edit is applied here and reported with the previous text, so typing never waits for the worker
      var fmtEdit = function (it) {
        var v = el.value, a = el.selectionStart || 0, b = el.selectionEnd || 0;
        if (it.del) {
          var fr = iupDeleteRange(v, a, b, it.del);
          if (!fr) return false;
          a = fr.ds; b = fr.de;
        } else if (it.ins === null && a === b) {
          if (it.rd < 0) { if (a === 0) return false; a -= (a > 1 && /[\udc00-\udfff]/.test(v[a - 1]) && /[\ud800-\udbff]/.test(v[a - 2])) ? 2 : 1; }
          else { if (b >= v.length) return false; b += (/[\ud800-\udbff]/.test(v[b]) && b + 1 < v.length) ? 2 : 1; }
        } else if (it.ow && a === b && a < v.length && v[a] !== '\n') b = a + 1;
        el.__iupFmtUndo = { text: v, tags: el.__iupTags.map(function (g) { return Object.assign({}, g); }), s: a, e: b };
        el.__iupReplace(a, b, it.ins === null ? '' : it.ins);
        el.__iupEditPending = 1; el.__iupEditVC = 1;
        Dt(editFn, ['number', 'string', 'string', 'number', 'number', 'number', 'number'],
           [wid, v, it.ins === null ? '' : it.ins, iupU2C(v, a), iupU2C(v, b), 0, it.seq || 0]);
        return true;
      };
      el.addEventListener('beforeinput', function (e) {
        if (e.isComposing) return;
        var fmt = !!el.__iupRender;
        var v = el.value, s = el.selectionStart || 0, en = el.selectionEnd || 0;
        var t = e.inputType, ins = null, rd = 0, del = null, ow = false;
        if (t === 'insertText' || t === 'insertFromPaste' || t === 'insertFromDrop' || t === 'insertReplacementText') {
          ins = (e.data != null) ? e.data : (e.dataTransfer ? e.dataTransfer.getData('text/plain') : '');
          if (ins == null || ins === '') return;
          // OVERWRITE: a collapsed caret not at end replaces the next char
          ow = el.__iupOverwrite && t === 'insertText' && ins.length === 1;
          if (ow && !fmt && s === en && s < v.length && v[s] !== '\n') { en = s + 1; el.setSelectionRange(s, en); }
        } else if (t === 'insertLineBreak' || t === 'insertParagraph') {
          ins = '\n';
        } else if (t === 'deleteContentBackward' || t === 'deleteContentForward' ||
                   t === 'deleteByCut' || t === 'deleteByDrag') {
          rd = (t === 'deleteContentBackward') ? -1 : 1;
        } else if (t.indexOf('delete') === 0) {
          if (!iupDeleteRange(v, s, en, t)) { if (fmt) e.preventDefault(); return; }
          del = t;
        } else if (t === 'historyUndo' || t === 'historyRedo') {
          if (el.__iupEditPending || fmt) { e.preventDefault(); return; }
          var hv = v;
          setTimeout(function () {
            var after = el.value;
            if (after === hv || el.__iupEditPending) return;
            el.__iupEditPending = 1; el.__iupEditVC = 1;
            Dt(editFn, ['number', 'string', 'string', 'number', 'number', 'number', 'number'],
               [wid, hv, after, 0, iupU2C(hv, hv.length), 0, 0]);
          }, 0);
          return;
        } else { if (fmt) e.preventDefault(); return; }
        var kseq = globalThis.__iupKeyPend || 0; globalThis.__iupKeyPend = 0;
        // while one edit is arbitrated the next ones wait, so a rejection can never land on text typed after it
        if (el.__iupEditPending) {
          e.preventDefault();
          (el.__iupEditQ = el.__iupEditQ || []).push({ ins: ins, rd: rd, del: del, ow: ow, seq: kseq });
          return;
        }
        if (fmt) {
          e.preventDefault();
          fmtEdit({ ins: ins, rd: rd, del: del, ow: ow, seq: kseq });
          return;
        }
        if (del) {
          e.preventDefault();
          var dr = iupDeleteRange(v, s, en, del);
          el.value = v.slice(0, dr.ds) + v.slice(dr.de);
          try { el.setSelectionRange(dr.ds, dr.ds); } catch (_) {}
          s = dr.ds; en = dr.de;
        }
        el.__iupEditPending = 1; el.__iupEditVC = 1;
        Dt(editFn, ['number', 'string', 'string', 'number', 'number', 'number', 'number'],
           [wid, v, ins === null ? '' : ins, iupU2C(v, s), iupU2C(v, en), rd, kseq]);
      });
      el.__iupEditNext = function () {
        var q = el.__iupEditQ;
        if (!q || !q.length) { el.__iupEditPending = 0; return; }
        if (el.__iupRender) {
          el.__iupEditPending = 0;
          if (!fmtEdit(q.shift())) el.__iupEditNext();
          return;
        }
        var it = q.shift(), s2 = el.selectionStart || 0, e2 = el.selectionEnd || 0, v2 = el.value;
        if (it.ins !== null) {
          if (it.ow && s2 === e2 && s2 < v2.length && v2[s2] !== '\n') e2 = s2 + 1;
          el.value = v2.slice(0, s2) + it.ins + v2.slice(e2);
          try { el.setSelectionRange(s2 + it.ins.length, s2 + it.ins.length); } catch (_) {}
        } else {
          var ds = s2, de = e2;
          if (it.del) {
            var qr = iupDeleteRange(v2, s2, e2, it.del);
            if (!qr) { el.__iupEditNext(); return; }
            ds = qr.ds; de = qr.de;
            s2 = ds; e2 = de;
          }
          else if (ds === de) { if (it.rd < 0) { if (ds === 0) { el.__iupEditNext(); return; } ds--; } else { if (ds >= v2.length) { el.__iupEditNext(); return; } de = ds + 1; } }
          el.value = v2.slice(0, ds) + v2.slice(de);
          try { el.setSelectionRange(ds, ds); } catch (_) {}
        }
        el.__iupEditVC = 1;
        Dt(editFn, ['number', 'string', 'string', 'number', 'number', 'number', 'number'],
           [wid, v2, it.ins === null ? '' : it.ins, iupU2C(v2, s2), iupU2C(v2, e2), it.rd, it.seq || 0]);
      };
      el.addEventListener('input', function () {
        var m = el.__iupFilter;
        if (m) {
          var v = el.value, nv = m === 'NUMBER' ? v.replace(/[^0-9+\-.eE]/g, '') : m === 'UPPERCASE' ? v.toUpperCase() : m === 'LOWERCASE' ? v.toLowerCase() : v;
          if (nv !== v) { var p = el.selectionStart; el.value = nv; try { el.setSelectionRange(p, p); } catch (_) {} }
        }
        // an arbitrated edit reports VALUECHANGED from the model, once it is accepted
        if (el.__iupEditVC) { el.__iupEditVC = 0; return; }
        D('iupwasmDispatchValueChanged', wid);
      });
      var reportCaret = function () { caretFn(el, wid); };
      el.addEventListener('keyup', reportCaret);
      el.addEventListener('click', reportCaret);
      el.addEventListener('select', reportCaret);
    }

    // beforeinput carries no range for a word or line delete in an <input>, and getTargetRanges() is empty outside contenteditable
    function iupDeleteRange(val, s, en, type) {
      var ws = function (c) { return c === ' ' || c === '\t' || c === '\n'; };
      if (s !== en) return { ds: s, de: en };
      var ls = val.lastIndexOf('\n', s - 1) + 1;
      var le = val.indexOf('\n', s); if (le < 0) le = val.length;
      if (type === 'deleteEntireSoftLine') return { ds: ls, de: le };
      if (type === 'deleteSoftLineBackward' || type === 'deleteHardLineBackward') return { ds: ls, de: s };
      if (type === 'deleteSoftLineForward' || type === 'deleteHardLineForward') return { ds: s, de: le };
      if (type === 'deleteWordBackward') {
        var b = s;
        while (b > 0 && ws(val.charAt(b - 1))) b--;
        while (b > 0 && !ws(val.charAt(b - 1))) b--;
        return { ds: b, de: s };
      }
      if (type === 'deleteWordForward') {
        var f = s;
        while (f < val.length && ws(val.charAt(f))) f++;
        while (f < val.length && !ws(val.charAt(f))) f++;
        return { ds: s, de: f };
      }
      return null;
    }

    function treeMarkedCount(tree) {
      var n = 0;
      for (var i = 0; i < tree.children.length; i++) if (tree.children[i].__iupMarked) n++;
      return n;
    }

    // cloneNode drops listeners, so they are rebuilt per row.
    function buildTreeRow(tree, treeId, rowId, isBranch, title) {
      var row = document.createElement('div');
      row.style.display = 'flex'; row.style.alignItems = 'center'; row.style.whiteSpace = 'nowrap'; row.style.cursor = 'default'; row.style.padding = '1px 4px';
      row.__iupRowId = rowId; row.__iupKind = isBranch ? 0 : 1; row.__iupExpanded = isBranch ? 1 : 0;
      if (tree.__iupDndSrc) row.draggable = true;
      var indent = document.createElement('span'); indent.style.flex = '0 0 auto';
      var exp = document.createElement('span');
      exp.style.width = '12px'; exp.style.display = 'inline-block'; exp.style.textAlign = 'center';
      exp.textContent = isBranch ? String.fromCharCode(0x25BE) : '';
      var icon = document.createElement('span');
      icon.textContent = (isBranch ? String.fromCodePoint(0x1F4C1) : String.fromCodePoint(0x1F4C4)) + ' ';
      var ttl = document.createElement('span'); ttl.textContent = title;
      row.appendChild(indent); row.appendChild(exp);
      if (tree.__iupShowToggle) {
        var chk = document.createElement('input'); chk.type = 'checkbox'; chk.style.margin = '0 3px 0 0';
        chk.__iup3Prev = 0;
        chk.addEventListener('mousedown', function (e) { e.stopPropagation(); });
        // a click only flips checked/unchecked, so 3STATE drives OFF -> ON -> NOTDEF -> OFF from the stored value
        chk.addEventListener('change', function (e) {
          e.stopPropagation();
          var st;
          if (tree.__iupShowToggle === 2) {
            var prev = chk.__iup3Prev || 0;
            st = (prev === 1) ? -1 : (prev === -1) ? 0 : 1;
            chk.indeterminate = (st === -1); chk.checked = (st === 1);
          } else st = chk.checked ? 1 : 0;
          chk.__iup3Prev = st;
          D('iupwasmTreeToggle', treeId, rowId, st);
        });
        row.appendChild(chk); row.__iupChk = chk;
      }
      row.appendChild(icon); row.appendChild(ttl);
      row.__iupTitleEl = ttl; row.__iupExpEl = exp; row.__iupIndent = indent; row.__iupIcon = icon;
      exp.addEventListener('mousedown', function (e) { e.stopPropagation(); D('iupwasmTreeEvent', treeId, rowId, 1); });
      row.addEventListener('mousedown', function (e) {
        if (e.button === 2) return;
        clearTimeout(tree.__iupRenameTimer);
        tree.__iupRenameArm = (e.button === 0 && e.detail === 1 && !e.ctrlKey && !e.shiftKey && tree.__iupTreeFocus === rowId) ? rowId : 0;
        tree.__iupDeferSelect = (e.button === 0 && !e.ctrlKey && !e.shiftKey && tree.__iupDndSrc && row.__iupMarked && treeMarkedCount(tree) > 1) ? rowId : 0;
        if (!tree.__iupDeferSelect) D('iupwasmTreeSelect', treeId, rowId, e.ctrlKey ? 1 : 0, e.shiftKey ? 1 : 0);
      });
      row.addEventListener('mouseup', function (e) {
        if (e.button === 0 && tree.__iupDeferSelect === rowId) { tree.__iupDeferSelect = 0; D('iupwasmTreeSelect', treeId, rowId, 0, 0); }
        if (e.button !== 0 || tree.__iupRenameArm !== rowId) return;
        tree.__iupRenameArm = 0;
        tree.__iupRenameTimer = setTimeout(function () { D('iupwasmTreeRenameClick', treeId, rowId); }, 500);
      });
      row.addEventListener('dblclick', function () { clearTimeout(tree.__iupRenameTimer); D('iupwasmTreeEvent', treeId, rowId, row.__iupKind === 1 ? 2 : 4); });
      row.addEventListener('contextmenu', function (e) { e.preventDefault(); D('iupwasmTreeEvent', treeId, rowId, 3); });
      return row;
    }

    // IUP logical col follows visual order.
    function tableReorderCols(el, from, to) {
      var rows = [el.__iupHead].concat(Array.prototype.slice.call(el.__iupBody.children));
      rows.forEach(function (row) {
        var cells = Array.prototype.slice.call(row.children);
        var node = cells.splice(from - 1, 1)[0];
        if (!node) return;
        cells.splice(to - 1, 0, node);
        cells.forEach(function (cell, i) { cell.dataset.col = i + 1; row.appendChild(cell); });
      });
    }

    function tableRowLineOf(el, tr) {
      return Array.prototype.indexOf.call(el.__iupBody.children, tr) + 1;
    }

    function tableClearRowDrop(el) {
      if (el.__iupDropRow) { el.__iupDropRow.style.boxShadow = ''; el.__iupDropRow = null; }
    }

    var IUP_VMAXH = 10000000;
    function vsGeom(V) {
      V.th = V.count * V.rowH; V.h = Math.min(V.th, IUP_VMAXH);
      V.ph = V.h / 100; V.n = V.th > V.h ? Math.floor(V.th / V.ph) : 1; V.cj = V.n > 1 ? (V.th - V.h) / (V.n - 1) : 0;
    }
    function vsPageOff(V, v) { return V.n > 1 ? Math.round(Math.min(V.n - 1, Math.floor(v / V.ph)) * V.cj) : 0; }
    function vsTo(V, el, v, vh) {
      v = Math.max(0, Math.min(v, V.th - vh));
      V.off = vsPageOff(V, v); el.scrollTop = v - V.off; V.s = el.scrollTop;
    }
    function vsScroll(V, el, vh, s) {
      var v, off;
      if (V.n > 1 && (s <= 0 || s >= V.h - vh - 1)) {
        v = s <= 0 ? 0 : V.th - vh; off = vsPageOff(V, v);
      } else if (V.n === 1 || !el.__iupVBar || Math.abs(s - V.s) < vh) {
        v = s + V.off; off = vsPageOff(V, v);
        if (off !== V.off) { el.scrollTop = v - off; s = el.scrollTop; }
      } else {
        off = vsPageOff(V, s * ((V.th - vh) / (V.h - vh))); v = s + off;
      }
      V.off = off; V.s = s;
      return v;
    }
    var vsBarEl = null;
    function vsWatchBar(el) {
      el.addEventListener('pointerdown', function (e) { if (e.target === el) { el.__iupVBar = true; vsBarEl = el; } });
      el.addEventListener('pointermove', function (e) { if (!e.buttons) el.__iupVBar = false; });
    }
    document.addEventListener('pointerup', function () { if (vsBarEl) { vsBarEl.__iupVBar = false; vsBarEl = null; } }, true);
    function tableRow(el, lin) { return el.__iupVirtual ? (el.__iupVMap[lin] || null) : (el.__iupBody.children[lin - 1] || null); }
    function tableRowSelect(tr, select) {
      tr.__iupSelected = !!select;
      if (select) { tr.style.background = 'Highlight'; tr.style.color = 'HighlightText'; }
      else { tr.style.background = tr.__iupStripeBg || ''; tr.style.color = ''; }
      for (var k = 0; k < tr.children.length; k++) {
        var td = tr.children[k];
        if (select) { if (td.__iupCellBg === undefined) { td.__iupCellBg = td.style.background; td.__iupCellFg = td.style.color; } td.style.background = ''; td.style.color = ''; }
        else if (td.__iupCellBg !== undefined) { td.style.background = td.__iupCellBg; td.style.color = td.__iupCellFg; td.__iupCellBg = undefined; td.__iupCellFg = undefined; }
      }
    }
    function tableFocusApply(el, c) {
      var prev = el.__iupFocusTd; if (prev) prev.style.outline = '';
      el.__iupFocusTd = null;
      var tr = el.__iupRowOf(c.lin), td = tr ? tr.children[c.col - 1] : null;
      if (td && c.focusrect) { td.style.outline = '1px dotted ' + (c.select ? 'HighlightText' : 'var(--iup-accent)'); td.style.outlineOffset = '-1px'; el.__iupFocusTd = td; }
      return td;
    }
    function tableVRecycle(el, lin) {
      var tr = el.__iupVMap[lin];
      if (el.__iupEditInp && tr.contains(el.__iupEditInp)) el.__iupEditInp.blur();
      if (el.__iupFocusTd && el.__iupFocusTd.parentNode === tr) el.__iupFocusTd = null;
      delete el.__iupVMap[lin]; el.__iupBody.removeChild(tr); el.__iupVPool.push(tr);
    }
    function tableVColWidths(el, freeze) {
      var ths = el.__iupHead.children, tbl = el.__iupHead.parentNode.parentNode, sum = 0, w = [], i;
      if (!freeze) {
        for (i = 0; i < ths.length; i++) if (ths[i].__iupVAutoW) { ths[i].__iupVAutoW = false; ths[i].style.width = ''; ths[i].style.boxSizing = ''; }
        el.__iupVColsFixed = false; el.__iupVColsWait = true; tbl.style.tableLayout = ''; tbl.style.width = '100%'; return;
      }
      tbl.style.width = 'max-content';
      for (i = 0; i < ths.length; i++) { w.push(ths[i].offsetWidth); if (!w[i]) { tbl.style.width = '100%'; return; } sum += w[i]; }
      if (ths.length && sum < el.clientWidth && !ths[ths.length - 1].style.width) { w[ths.length - 1] += el.clientWidth - sum; sum = el.clientWidth; }
      for (i = 0; i < ths.length; i++) { if (!ths[i].style.width) ths[i].__iupVAutoW = true; ths[i].style.boxSizing = 'border-box'; ths[i].style.width = w[i] + 'px'; }
      tbl.style.tableLayout = 'fixed'; tbl.style.width = sum + 'px'; el.__iupVColsFixed = true;
    }
    function tableVSyncWidth(el) {
      if (!el.__iupVColsFixed) return;
      var ths = el.__iupHead.children, sum = 0;
      for (var i = 0; i < ths.length; i++) sum += ths[i].offsetWidth;
      el.__iupHead.parentNode.parentNode.style.width = sum + 'px';
    }
    function tableCellGrid(cell, on) {
      cell.style.border = 'none';
      if (on) { cell.style.borderRight = '1px solid var(--iup-bd-faint)'; cell.style.borderBottom = '1px solid var(--iup-bd-faint)'; }
    }
    function tableVFill(el, tr, lin, c, k) {
      var V = el.__iupV, n = c.numCol, base = k * n, tds = tr.children, st = c.styles, j, td;
      while (tds.length > n) tr.removeChild(tr.lastChild);
      while (tds.length < n) { td = document.createElement('td'); td.style.padding = '2px 6px'; td.style.whiteSpace = 'nowrap'; td.style.overflow = 'hidden'; td.style.textOverflow = 'ellipsis'; tr.appendChild(td); }
      tr.style.height = V.rowH + 'px';
      tr.__iupStripeBg = el.__iupAlt ? ((lin % 2) ? el.__iupOdd : el.__iupEven) : '';
      tr.__iupSelected = false; tr.style.background = tr.__iupStripeBg; tr.style.color = '';
      for (j = 0; j < n; j++) {
        td = tds[j];
        td.dataset.lin = lin; td.dataset.col = j + 1;
        if (td.__iupEditing) continue;
        tableCellGrid(td, el.__iupGrid);
        if (!td.__iupVText || td.__iupVText.parentNode !== td) { td.textContent = ''; td.__iupVImg = null; td.__iupVText = document.createTextNode(''); td.appendChild(td.__iupVText); }
        var imgId = c.img[base + j], im = imgId ? (globalThis.__iupImg && globalThis.__iupImg.map[imgId]) : null, ie = td.__iupVImg;
        if (im) {
          if (!ie) { ie = document.createElement('img'); ie.style.verticalAlign = 'top'; ie.style.marginRight = '4px'; td.insertBefore(ie, td.__iupVText); td.__iupVImg = ie; }
          if (ie.__iupId !== imgId) { ie.src = im.url; ie.width = im.w; ie.height = im.h; ie.__iupId = imgId; }
          var fit = el.__iupFitImage && el.__iupImgMaxH;
          if (fit) { ie.style.maxHeight = el.__iupImgMaxH + 'px'; ie.style.width = 'auto'; } else { ie.style.maxHeight = ''; ie.style.width = ''; }
          ie.style.marginTop = Math.max(0, Math.floor((V.rowH - 5 - (fit ? Math.min(im.h, el.__iupImgMaxH) : im.h)) / 2)) + 'px';
        } else if (ie) { td.removeChild(ie); td.__iupVImg = null; }
        if (td.__iupVText.nodeValue !== c.str[base + j]) td.__iupVText.nodeValue = c.str[base + j];
        td.__iupCellBg = undefined; td.__iupCellFg = undefined;
        td.style.background = st ? st.bg[base + j] : ''; td.style.color = st ? st.fg[base + j] : ''; td.style.font = st ? st.font[base + j] : ''; td.style.lineHeight = (V.rowH - 5) + 'px';
        td.style.textAlign = (el.__iupAligns && el.__iupAligns[j + 1]) || '';
        td.style.outline = '';
      }
      if (c.sel[k]) tableRowSelect(tr, true);
      if (el.__iupFocusC && el.__iupFocusC.lin === lin) tableFocusApply(el, el.__iupFocusC);
    }
    function tableVInsert(el, lin, c, k, ref) {
      var tr = el.__iupVPool.pop() || document.createElement('tr');
      el.__iupBody.insertBefore(tr, ref); el.__iupVMap[lin] = tr;
      tableVFill(el, tr, lin, c, k);
    }
    function tableVSpacers(el) {
      var V = el.__iupV, lo = el.__iupVLo, hi = el.__iupVHi, n = el.__iupHead.children.length || 1, top = V.h, bot = 0;
      if (hi >= lo) { top = Math.max(0, (lo - 1) * V.rowH - V.off); bot = Math.max(0, V.h - top - (hi - lo + 1) * V.rowH); }
      var ttd = el.__iupTopSpacer.firstChild, btd = el.__iupBotSpacer.firstChild;
      if (ttd.__iupH !== top) { ttd.style.height = top + 'px'; ttd.__iupH = top; }
      if (btd.__iupH !== bot) { btd.style.height = bot + 'px'; btd.__iupH = bot; }
      if (ttd.colSpan !== n) { ttd.colSpan = n; btd.colSpan = n; }
    }
    function tableVUpdate(el, reply) {
      var V = el.__iupV, l;
      if (!el.__iupVirtual || !V.rowH || !el.style.height) return;
      if (!el.__iupVColsFixed && !el.__iupVColsWait && el.__iupVHi >= el.__iupVLo) tableVColWidths(el, true);
      if (!reply) el.__iupVView = Math.max(0, el.clientHeight - el.__iupHead.offsetHeight);
      var vh = el.__iupVView, v = vsScroll(V, el, vh, reply ? V.s : el.scrollTop);
      var a = Math.floor(v / V.rowH) + 1, b = Math.min(V.count, Math.ceil((v + vh) / V.rowH));
      var ov = Math.max(b - a + 1, 1);
      var w0 = Math.max(1, a - ov, Math.ceil(V.off / V.rowH) + 1), w1 = Math.min(V.count, b + ov, Math.floor((V.h + V.off) / V.rowH));
      var lo = el.__iupVLo, hi = el.__iupVHi;
      if (hi >= lo && (hi < a - 1 || lo > b + 1)) { for (l = lo; l <= hi; l++) tableVRecycle(el, l); hi = lo - 1; }
      while (hi >= lo && lo < w0) tableVRecycle(el, lo++);
      while (hi >= lo && hi > w1) tableVRecycle(el, hi--);
      if (hi < lo) { lo = 1; hi = 0; }
      el.__iupVLo = lo; el.__iupVHi = hi; el.__iupVWin = [w0, w1];
      tableVSpacers(el);
      if (el.__iupVBusy || b < a) return;
      var from, to;
      if (hi < lo || el.__iupVStale) { from = a; to = b; }
      else if (lo > a) { from = a; to = lo - 1; }
      else if (hi < b) { from = hi + 1; to = b; }
      else if (lo > w0) { from = w0; to = lo - 1; }
      else if (hi < w1) { from = hi + 1; to = w1; }
      else return;
      el.__iupVBusy = true;
      D('iupwasmTableVRows', +el.dataset.iupId, from, to, el.__iupVGen);
    }

    function vlistNewRow(el) {
      var vd = document.createElement('div'), vih = el.__iupV.rowH;
      vd.style.position = 'absolute'; vd.style.left = '0'; vd.style.right = '0'; vd.style.height = vih + 'px';
      vd.style.display = 'flex'; vd.style.alignItems = 'center'; vd.style.padding = '0 4px'; vd.style.boxSizing = 'border-box';
      vd.style.cursor = 'pointer'; vd.style.whiteSpace = 'nowrap'; vd.style.overflow = 'hidden';
      var vimg = document.createElement('img'); vimg.style.marginRight = '4px'; vimg.style.display = 'none';
      if (el.__iupFitImage) vimg.style.height = (vih - 4) + 'px';
      var vsp = document.createElement('span');
      vd.appendChild(vimg); vd.appendChild(vsp); vd.__iupImg = vimg; vd.__iupSpan = vsp;
      vd.addEventListener('mousedown', function (e) { if (e.button !== 0) return; e.preventDefault(); el.focus(); D('iupwasmListVClick', +el.dataset.iupId, this.__iupPos, mmods(e)); });
      vd.addEventListener('dblclick', function () { D('iupwasmListVDblClick', +el.dataset.iupId, this.__iupPos); });
      el.__iupVInner.appendChild(vd); el.__iupVAll.push(vd);
      return vd;
    }
    function vlistPaint(el, vd) {
      var r = el.__iupVRanges, pos = vd.__iupPos, lo = 0, hi = (r.length >> 1) - 1, sel = false;
      while (lo <= hi) { var mid = (lo + hi) >> 1; if (pos < r[2 * mid]) hi = mid - 1; else if (pos > r[2 * mid + 1]) lo = mid + 1; else { sel = true; break; } }
      vd.style.background = sel ? 'var(--iup-accent-bg)' : '';
      vd.style.outline = (pos === el.__iupVFocus && document.activeElement === el) ? '1px dotted ' + (sel ? 'HighlightText' : 'var(--iup-accent)') : '';
    }
    function vlistPaintAll(el) { var m = el.__iupVMap; for (var k in m) vlistPaint(el, m[k]); }
    function vlistUpdate(el, reply) {
      var V = el.__iupV, map = el.__iupVMap, p;
      if (!V.rowH) return;
      if (!reply) el.__iupVView = el.clientHeight;
      var vh = el.__iupVView, v = vsScroll(V, el, vh, reply ? V.s : el.scrollTop);
      var a = Math.floor(v / V.rowH) + 1, b = Math.min(V.count, Math.ceil((v + vh) / V.rowH));
      var ov = Math.max(b - a + 1, 1), w0 = Math.max(1, a - ov), w1 = Math.min(V.count, b + ov);
      var moved = V.off !== el.__iupVPosOff;
      for (p in map) {
        if (+p < w0 || +p > w1) { map[p].style.display = 'none'; el.__iupVPool.push(map[p]); delete map[p]; }
        else if (moved) map[p].style.top = ((+p - 1) * V.rowH - V.off) + 'px';
      }
      el.__iupVPosOff = V.off; el.__iupVWin = [w0, w1];
      if (el.__iupVBusy) return;
      var from = 0, lim = b;
      for (p = a; p <= b; p++) if (!map[p]) { from = p; break; }
      if (!from) { lim = w1; for (p = w0; p <= w1; p++) if (!map[p]) { from = p; break; } }
      if (!from) return;
      var to = from;
      while (to < lim && !map[to + 1]) to++;
      el.__iupVBusy = true;
      D('iupwasmListVRows', +el.dataset.iupId, from, to, el.__iupVGen);
    }
    function treeNodeIcon(row) {
      var tree = row.parentNode, icon = row.__iupIcon;
      if (!icon) return;
      var imgId = 0;
      if (row.__iupKind === 1) imgId = row.__iupImg || (tree && tree.__iupImgLeaf) || 0;
      else if (row.__iupExpanded) imgId = row.__iupImgExpanded || (tree && tree.__iupImgExpanded) || row.__iupImg || 0;
      else imgId = row.__iupImg || (tree && tree.__iupImgCollapsed) || 0;
      var im = imgId ? (globalThis.__iupImg && globalThis.__iupImg.map[imgId]) : null;
      if (im) {
        if (!row.__iupNodeImg) { row.__iupNodeImg = document.createElement('img'); row.__iupNodeImg.style.verticalAlign = 'middle'; row.__iupNodeImg.style.marginRight = '3px'; }
        row.__iupNodeImg.src = im.url; row.__iupNodeImg.width = im.w; row.__iupNodeImg.height = im.h;
        icon.textContent = ''; icon.appendChild(row.__iupNodeImg);
      } else {
        icon.textContent = (row.__iupKind === 0 ? String.fromCodePoint(0x1F4C1) : String.fromCodePoint(0x1F4C4)) + ' ';
      }
    }

    // Derive all colors from the IUP globals as CSS custom properties, so changing a global reskins everything.
    function installTheme(c) {
      var S = document.documentElement.style;
      function rgb(a) { return 'rgb(' + Math.round(a[0]) + ',' + Math.round(a[1]) + ',' + Math.round(a[2]) + ')'; }
      function mix(a, t, k) { return [a[0] + (t[0] - a[0]) * k, a[1] + (t[1] - a[1]) * k, a[2] + (t[2] - a[2]) * k]; }
      var W = [255, 255, 255], bg = c.bg, ac = c.accent;
      var dark = bg[0] * 0.3 + bg[1] * 0.59 + bg[2] * 0.11 < 128;
      var edge = dark ? W : [0, 0, 0];
      S.setProperty('color-scheme', dark ? 'dark' : 'light');   // themes native sub-parts: select arrow, spinners, caret
      S.setProperty('--iup-bg', rgb(bg));
      S.setProperty('--iup-fg', rgb(c.fg));
      S.setProperty('--iup-txtbg', rgb(c.txtbg));
      S.setProperty('--iup-txtfg', rgb(c.txtfg));
      S.setProperty('--iup-link', rgb(c.link));
      S.setProperty('--iup-menubg', rgb(c.menubg));
      S.setProperty('--iup-menufg', rgb(c.menufg));
      S.setProperty('--iup-bd', rgb(mix(bg, edge, 0.35)));
      S.setProperty('--iup-bd-soft', rgb(mix(bg, edge, 0.19)));
      S.setProperty('--iup-bd-faint', rgb(mix(bg, edge, 0.10)));
      S.setProperty('--iup-bd-strong', rgb(mix(bg, edge, 0.44)));
      S.setProperty('--iup-bd-dark', rgb(mix(bg, edge, 0.64)));
      S.setProperty('--iup-track', rgb(mix(bg, edge, 0.05)));
      S.setProperty('--iup-face', rgb(mix(bg, W, dark ? 0.14 : 0.78)));
      S.setProperty('--iup-face2', rgb(mix(bg, W, dark ? 0.08 : 0.45)));
      S.setProperty('--iup-accent', rgb(ac));
      S.setProperty('--iup-accent-bg', rgb(mix(ac, dark ? bg : W, 0.78)));
      S.setProperty('--iup-accent-bg2', rgb(mix(ac, dark ? bg : W, 0.68)));
      if (!globalThis.__iupDarkWired && typeof window !== 'undefined' && window.matchMedia) {
        globalThis.__iupDarkWired = 1;
        try { window.matchMedia('(prefers-color-scheme: dark)').addEventListener('change', function () { D('iupwasmThemeChanged'); }); } catch (e) {}
      }
    }

    var btnAlign = function (el) {
      var a = el.__iupAlign || 'center';
      var dir = el.style.flexDirection || 'row';
      var start = a === 'left', end = a === 'right';
      if (dir === 'column' || dir === 'column-reverse') {
        el.style.justifyContent = 'center';
        el.style.alignItems = start ? 'flex-start' : end ? 'flex-end' : 'center';
        return;
      }
      if (dir === 'row-reverse') { var t = start; start = end; end = t; }
      el.style.alignItems = 'center';
      el.style.justifyContent = start ? 'flex-start' : end ? 'flex-end' : 'center';
    };

    var apply = function (c) {
      var el = els[c.id];
      if (el && typeof el.value === 'string' && /^text(setcaret|scrolltopos|setselpos|add\w*pos)$/.test(c.op)) {
        if (c.pos != null) c.pos = iupC2U(el.value, c.pos);
        if (c.start != null) c.start = iupC2U(el.value, c.start);
        if (c.end != null) c.end = iupC2U(el.value, c.end);
      }
      switch (c.op) {
      case 'theme': installTheme(c); break;
      // main owns the interval: the Worker running the app is blocked in the pump and would never run it
      case 'timerrun': {
        var tms = globalThis.__iupTimers = globalThis.__iupTimers || {};
        if (tms[c.tid]) clearInterval(tms[c.tid]);
        tms[c.tid] = setInterval(function () { D('iupwasmDispatchTimer', c.ih); }, c.ms);
      } break;
      case 'timerstop': {
        var tmo = globalThis.__iupTimers && globalThis.__iupTimers[c.tid];
        if (tmo) { clearInterval(tmo); delete globalThis.__iupTimers[c.tid]; }
      } break;
      case 'timerstopall': {
        var tma = globalThis.__iupTimers || {};
        for (var tk in tma) clearInterval(tma[tk]);
        globalThis.__iupTimers = {};
      } break;
      case 'create': {
        el = document.createElement(c.tag);
        el.style.position = 'absolute'; el.style.boxSizing = 'border-box'; el.style.margin = '0';
        els[c.id] = el; el.dataset.iupId = c.id;
      } break;
      case 'destroy': {
        if (el && el.__iupSpin && el.__iupSpin.parentNode) el.__iupSpin.parentNode.removeChild(el.__iupSpin);
        if (el && el.parentNode) el.parentNode.removeChild(el);
        delete els[c.id];
      } break;
      case 'addbody': {
        if (el) { document.body.appendChild(el); if (el.__iupSpin) document.body.appendChild(el.__iupSpin); }
      } break;
      case 'addchild': {
        var p = els[c.pid];
        if (p && el) {
          p.appendChild(el);
          if (el.__iupSpin) p.appendChild(el.__iupSpin);
          if (el.dataset.iupMenubar && p.__iupCaptionH) el.style.top = p.__iupCaptionH + 'px';
        }
      } break;
      case 'zorder': {
        if (el && el.parentNode) { if (c.top) el.parentNode.appendChild(el); else el.parentNode.insertBefore(el, el.parentNode.firstChild); }
      } break;
      case 'pos': {
        if (el) {
          var px = c.x, py = c.y;
          if (el.__iupDlg) {
            px = Math.max(0, Math.min(px, (window.innerWidth || c.w) - c.w));
            py = Math.max(0, Math.min(py, (window.innerHeight || c.h) - c.h));
          }
          el.style.left = px + 'px'; el.style.top = py + 'px'; el.style.width = c.w + 'px'; el.style.height = c.h + 'px';
          if (el.__iupSpin) {
            var sps = el.__iupSpin.style;
            sps.left = (px + c.w - 17) + 'px'; sps.top = (py + 1) + 'px'; sps.height = (c.h - 2) + 'px';
          }
          // a dialog sized to the viewport tracks future window resizes; a fixed-size one does not
          if (el.__iupDlg) el.__iupViewportFill = (c.w >= window.innerWidth && c.h >= window.innerHeight);
        }
      } break;
      case 'text': {
        if (el) el.textContent = c.text;
      } break;
      case 'visible': {
        if (el) {
          if (c.v) { if (el.style.display === 'none') el.style.display = el.__iupDisp || 'block'; }
          else { if (el.style.display !== 'none') el.__iupDisp = el.style.display; el.style.display = 'none'; }
          if (el.__iupSpin) el.__iupSpin.style.display = c.v ? 'flex' : 'none';
        }
      } break;
      case 'active': {
        if (el) {
          el.__iupActive = !!c.a;
          el.style.pointerEvents = c.a ? 'auto' : 'none';
          if (el.__iupInput) el.__iupInput.disabled = !c.a;
          if (el.__iupSpin) { el.__iupSpin.style.pointerEvents = c.a ? 'auto' : 'none'; el.__iupSpin.style.opacity = c.a ? '1' : '0.5'; }
          if (el.tagName === 'BUTTON' || el.tagName === 'INPUT') el.disabled = !c.a;
          // an explicit IMINACTIVE image shows at full opacity; otherwise dim the active image
          if (!c.a && el.__iupInactiveBg) { el.style.backgroundImage = el.__iupInactiveBg; el.style.opacity = '1'; }
          else if (!c.a && el.__iupInactiveImgSrc && el.__iupImg) { el.__iupImg.src = el.__iupInactiveImgSrc; el.style.opacity = '1'; }
          else if (c.a && el.__iupNormalBg) { el.style.backgroundImage = el.__iupNormalBg; el.style.opacity = '1'; }
          else if (c.a && el.__iupNormalImg && el.__iupImg) { el.__iupImg.src = el.__iupNormalImg; el.style.opacity = '1'; }
          else el.style.opacity = c.a ? '1' : '0.5';
        }
      } break;
      case 'iminactive': {
        if (el) {
          var iim = globalThis.__iupImg && globalThis.__iupImg.map[c.imgId];
          if (c.isBg) el.__iupInactiveBg = iim ? 'url(' + iim.url + ')' : null;
          else el.__iupInactiveImgSrc = iim ? iim.url : null;
          if (el.__iupActive === false) {
            if (c.isBg && el.__iupInactiveBg) { el.style.backgroundImage = el.__iupInactiveBg; el.style.opacity = '1'; }
            else if (!c.isBg && el.__iupInactiveImgSrc && el.__iupImg) { el.__iupImg.src = el.__iupInactiveImgSrc; el.style.opacity = '1'; }
          }
        }
      } break;
      case 'bgvar': {
        if (el) { el.style.backgroundColor = c.css; el.__iupBg = null; if (el.__iupFlatRest) el.__iupFlatRest(); }
      } break;
      case 'fgvar': {
        if (el) el.style.color = c.css;
      } break;
      case 'bg': {
        if (el) { el.__iupBg = 'rgb(' + c.r + ',' + c.g + ',' + c.b + ')'; el.style.backgroundColor = el.__iupBg; }
      } break;
      case 'fg': {
        if (el) el.style.color = 'rgb(' + c.r + ',' + c.g + ',' + c.b + ')';
      } break;
      case 'wire': {
        if (el) el.addEventListener('click', function () { D('iupwasmDispatchAction', c.id); });
      } break;
      case 'markup': {
        if (el) { var t = el.__iupLabel || el.__iupSpan || el; t.innerHTML = c.html; }
      } break;
      case 'btnstyle': {
        if (el) { el.style.display = 'flex'; el.style.alignItems = 'center'; el.style.justifyContent = 'center'; }
      } break;
      case 'btnalign': {
        if (el) { el.__iupAlign = c.a; btnAlign(el); }
      } break;
      case 'btntext': {
        if (el) {
          if (!el.__iupLabel) {
            el.__iupLabel = document.createElement('span');
            el.__iupLabel.style.whiteSpace = 'nowrap'; el.__iupLabel.style.verticalAlign = 'middle';
            el.appendChild(el.__iupLabel);
          }
          el.__iupLabel.textContent = c.text;
        }
      } break;
      case 'btnimg': {
        if (el) {
          var bim = globalThis.__iupImg && globalThis.__iupImg.map[c.imgId];
          if (bim) {
            if (!el.__iupImg) {
              el.__iupImg = document.createElement('img');
              el.__iupImg.style.verticalAlign = 'middle'; el.style.whiteSpace = 'nowrap';
            }
            el.__iupImg.src = bim.url; el.__iupImg.width = bim.w; el.__iupImg.height = bim.h;
            el.__iupNormalImg = bim.url;
            el.style.flexDirection = ['row', 'row-reverse', 'column', 'column-reverse'][c.pos] || 'row';
            btnAlign(el);
            if (el.__iupLabel && el.__iupLabel.textContent) el.style.gap = c.gap + 'px';
            if (el.firstChild) el.insertBefore(el.__iupImg, el.firstChild); else el.appendChild(el.__iupImg);
          }
        }
      } break;
      case 'btnimpress': {
        if (el) {
          var pim = globalThis.__iupImg && globalThis.__iupImg.map[c.imgId];
          el.__iupPressImg = pim ? pim.url : null;
          if (!el.__iupImpressWired) {
            el.__iupImpressWired = true;
            el.addEventListener('mousedown', function () { if (el.__iupImg && el.__iupPressImg) el.__iupImg.src = el.__iupPressImg; });
            var revert = function () { if (el.__iupImg && el.__iupNormalImg) el.__iupImg.src = el.__iupNormalImg; };
            el.addEventListener('mouseup', revert);
            el.addEventListener('mouseleave', revert);
          }
        }
      } break;
      case 'imagecreate': {
        if (!globalThis.__iupImg) globalThis.__iupImg = { map: {}, next: 1 };
        var icv = document.createElement('canvas');
        icv.width = c.w; icv.height = c.h;
        var ictx = icv.getContext('2d');
        var idata = ictx.createImageData(c.w, c.h);
        idata.data.set(c.rgba);
        ictx.putImageData(idata, 0, 0);
        var ient = globalThis.__iupImg.map[c.imgId] || {};
        ient.url = icv.toDataURL(); ient.w = c.lw || c.w; ient.h = c.lh || c.h; ient.canvas = icv;
        ient.bgsize = (ient.w !== c.w || ient.h !== c.h) ? ient.w + 'px ' + ient.h + 'px' : '';
        globalThis.__iupImg.map[c.imgId] = ient;
      } break;
      case 'imagedestroy': {
        if (globalThis.__iupImg) delete globalThis.__iupImg.map[c.imgId];
      } break;
      case 'setimage': {
        var sim = globalThis.__iupImg && globalThis.__iupImg.map[c.imgId];
        if (el && sim) {
          el.__iupNormalBg = 'url(' + sim.url + ')';
          el.style.backgroundImage = el.__iupNormalBg;
          el.style.backgroundSize = sim.bgsize;
          el.style.backgroundRepeat = 'no-repeat'; el.style.backgroundPosition = el.style.backgroundPosition || 'center';
        }
      } break;
      case 'toggleimpress': {
        if (el) {
          var tpi = globalThis.__iupImg && globalThis.__iupImg.map[c.imgId];
          el.__iupPressBg = tpi ? 'url(' + tpi.url + ')' : null;
          if (!el.__iupTogImpressWired) {
            el.__iupTogImpressWired = true;
            el.addEventListener('mousedown', function () { if (el.__iupPressBg) el.style.backgroundImage = el.__iupPressBg; });
            var trevert = function () { if (el.__iupNormalBg) el.style.backgroundImage = el.__iupNormalBg; };
            el.addEventListener('mouseup', trevert);
            el.addEventListener('mouseleave', trevert);
          }
        }
      } break;
      case 'togglealign': {
        if (el) {
          var hx = c.h === 'ALEFT' ? 'left' : c.h === 'ARIGHT' ? 'right' : 'center';
          var vy = c.v === 'ATOP' ? 'top' : c.v === 'ABOTTOM' ? 'bottom' : 'center';
          el.style.backgroundPosition = hx + ' ' + vy;
        }
      } break;
      case 'togglerightbtn': {
        if (el && el.__iupInput) el.style.flexDirection = c.on ? 'row-reverse' : 'row';
      } break;
      case 'btnflat': {
        if (el && !c.hover) {
          el.style.border = 'none'; el.style.padding = '0';
          el.__iupFlatRest = function () { el.style.backgroundColor = el.__iupBg || 'transparent'; };
          el.__iupFlatRest();
        }
        else if (el) {
          var hide = function () { el.style.borderColor = 'transparent'; el.style.backgroundColor = el.__iupBg || 'transparent'; };
          el.__iupFlatRest = hide;
          hide();
          el.addEventListener('mouseenter', function () { el.style.borderColor = ''; el.style.backgroundColor = el.__iupBg || ''; });
          el.addEventListener('mouseleave', hide);
        }
      } break;
      case 'btndefault': {
        if (el) el.style.boxShadow = c.on ? '0 0 0 1px var(--iup-accent)' : '';
      } break;
      case 'dlgstyle': {
        if (el) { el.style.background = 'var(--iup-bg)'; el.style.border = '1px solid var(--iup-bd-strong)'; el.style.overflow = 'hidden'; el.__iupDlg = 1; }
      } break;
      case 'dlgcaption': {
        if (el) {
          var cap = el.__iupCaption;
          if (!cap) {
            var did = c.id;
            cap = document.createElement('div');
            cap.style.cssText = 'position:absolute;left:0;top:0;right:0;display:flex;align-items:center;' +
              'gap:6px;padding:0 6px;box-sizing:border-box;cursor:default;user-select:none;z-index:11;' +
              'background:var(--iup-face2);border-bottom:1px solid var(--iup-bd-soft);color:var(--iup-fg);';
            var ctl = document.createElement('span');
            ctl.style.cssText = 'flex:1 1 auto;overflow:hidden;text-overflow:ellipsis;white-space:nowrap;';
            var cbt = document.createElement('span');
            cbt.style.cssText = 'flex:0 0 auto;width:16px;text-align:center;cursor:default;';
            cbt.textContent = String.fromCharCode(0x2715);
            cbt.addEventListener('mousedown', function (e) { e.stopPropagation(); e.preventDefault(); D('iupwasmDialogClosed', did); });
            cap.appendChild(ctl); cap.appendChild(cbt);
            cap.__iupTitleEl = ctl; cap.__iupCloseEl = cbt;
            cap.addEventListener('mousedown', function (e) {
              if (e.button) return;
              e.preventDefault();
              var sx = e.clientX, sy = e.clientY, ox = el.offsetLeft, oy = el.offsetTop;
              var mv = function (ev) {
                el.style.left = Math.max(0, ox + ev.clientX - sx) + 'px';
                el.style.top = Math.max(0, oy + ev.clientY - sy) + 'px';
              };
              var up = function () {
                document.removeEventListener('mousemove', mv); document.removeEventListener('mouseup', up);
                D('iupwasmDialogMoved', did, el.offsetLeft, el.offsetTop);
              };
              document.addEventListener('mousemove', mv); document.addEventListener('mouseup', up);
            });
            cap.dataset.iupCaption = c.id;
            el.insertBefore(cap, el.firstChild); el.__iupCaption = cap;
          }
          cap.style.height = c.h + 'px';
          cap.__iupTitleEl.textContent = c.title;
          cap.__iupCloseEl.style.display = c.close ? 'block' : 'none';
          el.__iupCaptionH = c.h;
          var mbc = el.querySelector('[data-iup-menubar]');
          if (mbc) mbc.style.top = c.h + 'px';
        }
      } break;
      case 'dlgresize': {
        if (el) {
          if (c.on && !el.__iupResizeGrip) {
            var drid = c.id, grip = document.createElement('div');
            grip.style.cssText = 'position:absolute;right:0;bottom:0;width:14px;height:14px;cursor:nwse-resize;z-index:5;' +
              'background:linear-gradient(135deg,transparent 0 55%,var(--iup-bd-strong) 55% 62%,transparent 62% 70%,var(--iup-bd-strong) 70% 77%,transparent 77%);';
            el.appendChild(grip); el.__iupResizeGrip = grip;
            grip.addEventListener('mousedown', function (e) {
              e.preventDefault(); e.stopPropagation();
              var sx = e.clientX, sy = e.clientY, sw = el.offsetWidth, sh = el.offsetHeight;
              var mv = function (ev) {
                var nw = Math.max(40, sw + (ev.clientX - sx)), nh = Math.max(30, sh + (ev.clientY - sy));
                el.style.width = nw + 'px'; el.style.height = nh + 'px';
                D('iupwasmDialogResize', drid, nw, nh);
              };
              var up = function () { document.removeEventListener('mousemove', mv); document.removeEventListener('mouseup', up); };
              document.addEventListener('mousemove', mv); document.addEventListener('mouseup', up);
            });
          }
          if (el.__iupResizeGrip) el.__iupResizeGrip.style.display = c.on ? 'block' : 'none';
        }
      } break;
      case 'dlgbgimage': {
        if (el) {
          var dbi = globalThis.__iupImg && globalThis.__iupImg.map[c.imgId];
          if (dbi) {
            el.style.backgroundImage = 'url(' + dbi.url + ')';
            el.style.backgroundRepeat = c.zoom ? 'no-repeat' : 'repeat';
            el.style.backgroundSize = c.zoom ? '100% 100%' : 'auto';
          }
        }
      } break;
      case 'doctitle': {
        document.title = c.text;
      } break;
      case 'aria': {
        if (el) { if (c.text) el.setAttribute('aria-label', c.text); else el.removeAttribute('aria-label'); }
      } break;
      case 'ariadesc': {
        if (el) { if (c.text) el.setAttribute('aria-description', c.text); else el.removeAttribute('aria-description'); }
      } break;
      case 'setfont': {
        if (el) el.style.font = c.css;
      } break;
      case 'fontbase': {
        if (c.line) document.documentElement.style.setProperty('--iup-line', c.line + 'px');
        if (!globalThis.__iupFontBase) {
          globalThis.__iupFontBase = true;
          var fbs = document.createElement('style');
          fbs.textContent =
            'body{font:' + c.css + ';color:var(--iup-fg);}' +
            'button,input,select,textarea,optgroup,option,table,thead,tbody,tr,th,td{font:inherit;}' +
            // pin the line box to the measured charheight so VISIBLELINES is exact (no partial line)
            'input,textarea,select,option{line-height:var(--iup-line);}' +
            // default control colors from the theme; an explicit IUP BGCOLOR/FGCOLOR (inline) overrides
            'button{background:var(--iup-face);color:var(--iup-fg);border:1px solid var(--iup-bd);}' +
            'button:hover{background:var(--iup-face2);}' +
            'input,textarea,select{background:var(--iup-txtbg);color:var(--iup-txtfg);border:1px solid var(--iup-bd);}' +
            'option{background:var(--iup-txtbg);color:var(--iup-txtfg);padding-top:0;padding-bottom:0;}' +
            // the rule above hides the browser's selection once the list loses focus
            'option:checked{background:var(--iup-accent-bg);}' +
            'input[type=number]::-webkit-inner-spin-button{opacity:1;height:auto;}' +
            '::-webkit-scrollbar{width:14px;height:14px;}' +
            '::-webkit-scrollbar-track{background:var(--iup-track);}' +
            '::-webkit-scrollbar-thumb{background:var(--iup-bd-soft);border:1px solid var(--iup-bd);}' +
            '::-webkit-scrollbar-thumb:hover{background:var(--iup-bd-soft);}' +
            '::-webkit-scrollbar-corner{background:var(--iup-track);}';
          document.head.appendChild(fbs);
        }
      } break;
      case 'focus': {
        if (el) { var ft = el.__iupInput || el.__iupVal || el; if (ft.focus) ft.focus(); }
      } break;
      case 'activate': {
        if (el) { var at = el.__iupInput || el; if (at.click) at.click(); }
      } break;
      case 'tip': {
        if (el) { if (c.text) el.title = c.text; else el.removeAttribute('title'); }
      } break;
      case 'padding': {
        if (el) el.style.padding = c.v + 'px ' + c.h + 'px';
      } break;
      case 'textalign': {
        if (el) el.style.textAlign = c.align;
      } break;
      case 'cursor': {
        if (el) el.style.cursor = c.css;
      } break;
      case 'labelstyle': {
        if (el) { el.style.whiteSpace = 'pre'; el.style.overflow = 'hidden'; }
      } break;
      case 'framestyle': {
        if (el) {
          el.style.border = 'none'; el.style.overflow = 'visible';
          var box = document.createElement('fieldset');
          box.style.position = 'absolute'; box.style.left = '0'; box.style.right = '0';
          box.style.top = '0'; box.style.bottom = '0';
          box.style.margin = '0'; box.style.padding = '0'; box.style.minInlineSize = '0';
          box.style.border = '1px solid var(--iup-bd)'; box.style.boxSizing = 'border-box';
          box.style.pointerEvents = 'none';
          el.insertBefore(box, el.firstChild); el.__iupBox = box;
        }
      } break;
      case 'framesunken': {
        if (el && el.__iupBox) el.__iupBox.style.borderStyle = c.on ? 'inset' : 'solid';
      } break;
      case 'frametitle': {
        if (el && el.__iupBox) {
          var ft = el.__iupTitle;
          if (!ft) {
            ft = document.createElement('legend');
            ft.style.margin = '0'; ft.style.marginLeft = '6px'; ft.style.padding = '0 4px';
            ft.style.width = 'auto'; ft.style.lineHeight = '1'; ft.style.whiteSpace = 'nowrap';
            el.__iupTitle = ft; el.__iupBox.insertBefore(ft, el.__iupBox.firstChild);
          }
          ft.textContent = c.text;
          ft.style.display = c.text ? '' : 'none';
        }
      } break;
      case 'createtoggle': {
        var lab = document.createElement('label');
        lab.style.position = 'absolute'; lab.style.boxSizing = 'border-box'; lab.style.whiteSpace = 'nowrap';
        lab.style.display = 'flex'; lab.style.alignItems = 'center';
        var inp = document.createElement('input');
        inp.type = c.isRadio ? 'radio' : 'checkbox';
        inp.style.margin = '0';  // the UA margins vary; iupdrvToggleAddCheckBox measures a fixed box
        if (c.isRadio) {
          inp.name = 'iupradio' + c.group;
          if (document.getElementsByName(inp.name).length === 0) inp.checked = true;
        }
        var tsp = document.createElement('span'); tsp.style.marginLeft = '3px';
        lab.appendChild(inp); lab.appendChild(tsp);
        lab.__iupInput = inp; lab.__iupSpan = tsp; inp.__iupOwner = lab;
        els[c.id] = lab; lab.dataset.iupId = c.id;
      } break;
      case 'toggletext': {
        if (el && el.__iupSpan) el.__iupSpan.textContent = c.text;
      } break;
      case 'togglevalue': {
        if (el && el.__iupInput) {
          if (c.on === -1) { el.__iupInput.indeterminate = true; el.__iupInput.checked = false; el.__iupInput.__iup3Prev = -1; }
          else { el.__iupInput.indeterminate = false; el.__iupInput.checked = !!c.on; el.__iupInput.__iup3Prev = c.on ? 1 : 0; }
          if (el.__iupReflect) el.__iupReflect();
        }
      } break;
      case 'toggle3state': {
        if (el && el.__iupInput) el.__iup3State = !!c.on;
      } break;
      case 'toggleimg': {
        if (el && el.__iupInput) {
          el.__iupInput.style.display = 'none'; el.__iupSpan.style.display = 'none';
          el.style.justifyContent = 'center'; el.style.border = '1px solid var(--iup-bd-soft)';
          el.style.borderRadius = '2px'; el.style.cursor = 'pointer'; el.style.padding = '2px';
          el.__iupReflect = function () {
            var on = el.__iupInput.checked;
            el.style.backgroundColor = on ? 'var(--iup-accent-bg2)' : 'var(--iup-face2)';
            el.style.boxShadow = on ? 'inset 1px 1px 3px rgba(0,0,0,0.35)' : 'none';
            el.style.borderColor = on ? 'var(--iup-accent)' : 'var(--iup-bd-soft)';
          };
          el.__iupReflect();
        }
      } break;
      case 'toggleswitch': {
        if (el && el.__iupInput) {
          el.__iupInput.style.display = 'none'; el.__iupSpan.style.display = 'none';
          el.style.justifyContent = 'center'; el.style.cursor = 'pointer';
          var track = document.createElement('span');
          track.style.position = 'relative'; track.style.display = 'inline-block';
          track.style.width = '36px'; track.style.height = '18px'; track.style.borderRadius = '9px';
          track.style.transition = 'background-color .15s';
          var thumb = document.createElement('span');
          thumb.style.position = 'absolute'; thumb.style.top = '2px';
          thumb.style.width = '14px'; thumb.style.height = '14px'; thumb.style.borderRadius = '50%';
          thumb.style.background = 'var(--iup-txtbg)'; thumb.style.boxShadow = '0 1px 2px rgba(0,0,0,0.4)';
          thumb.style.transition = 'left .15s';
          track.appendChild(thumb); el.appendChild(track);
          el.__iupReflect = function () {
            var on = el.__iupInput.checked;
            track.style.background = on ? 'var(--iup-accent)' : 'var(--iup-bd-soft)';
            thumb.style.left = on ? '20px' : '2px';
          };
          el.__iupReflect();
        }
      } break;
      case 'togglewire': {
        if (el && el.__iupInput) {
          el.__iupInput.addEventListener('change', function () {
            var inp = el.__iupInput;
            var state;
            if (el.__iup3State) {
              var prev = inp.__iup3Prev || 0;
              state = (prev === 1) ? 0 : (prev === 0) ? -1 : 1;
              inp.indeterminate = (state === -1);
              inp.checked = (state === 1);
            } else {
              state = inp.checked ? 1 : 0;
            }
            // a radio unchecks the others without firing their change, so repaint the whole group
            if (inp.type === 'radio') {
              var grp = document.getElementsByName(inp.name);
              for (var i = 0; i < grp.length; i++) { var ow = grp[i].__iupOwner; if (ow && ow.__iupReflect) ow.__iupReflect(); }
            } else if (el.__iupReflect) el.__iupReflect();
            inp.__iup3Prev = state;
            D('iupwasmDispatchToggle', c.id, state);
          });
        }
      } break;
      case 'labelsep': {
        if (el) {
          if (c.horizontal) { el.style.borderTop = '1px solid var(--iup-bd)'; el.style.height = '1px'; }
          else { el.style.borderLeft = '1px solid var(--iup-bd)'; el.style.width = '1px'; }
        }
      } break;
      case 'labelwrap': {
        if (el) { el.style.whiteSpace = c.wrap ? 'normal' : 'pre'; if (c.wrap) el.style.overflowWrap = 'break-word'; }
      } break;
      case 'labelellipsis': {
        if (el) { el.style.whiteSpace = 'nowrap'; el.style.overflow = 'hidden'; el.style.textOverflow = c.on ? 'ellipsis' : 'clip'; }
      } break;
      case 'labelselect': {
        if (el) el.style.userSelect = c.on ? 'text' : 'none';
      } break;
      case 'favicon': {
        var fav = globalThis.__iupImg && globalThis.__iupImg.map[c.imgId];
        if (fav && fav.url) {
          var link = document.querySelector('link[rel~=icon]');
          if (!link) { link = document.createElement('link'); link.rel = 'icon'; document.head.appendChild(link); }
          link.href = fav.url;
        }
      } break;
      case 'fullscreen': {
        var fe = el || document.documentElement;
        if (c.on) { if (fe.requestFullscreen) fe.requestFullscreen(); }
        else { if (document.exitFullscreen && document.fullscreenElement) document.exitFullscreen(); }
      } break;
      case 'opacity': {
        if (el) el.style.opacity = c.opacity;
      } break;
      case 'bringfront': {
        if (el) { globalThis.__iupDlgZ = (globalThis.__iupDlgZ || 100) + 1; el.style.zIndex = globalThis.__iupDlgZ; }
      } break;
      case 'dlgmodal': {
        if (el) {
          if (!globalThis.__iupModalBackdrops) globalThis.__iupModalBackdrops = {};
          if (c.on) {
            globalThis.__iupModalZ = (globalThis.__iupModalZ || 9000) + 2;
            var bd = document.createElement('div');
            bd.style.cssText = 'position:fixed;inset:0;background:rgba(0,0,0,0.4);z-index:' + (globalThis.__iupModalZ - 1) + ';';
            document.body.appendChild(bd);
            globalThis.__iupModalBackdrops[c.id] = bd;
            el.style.zIndex = globalThis.__iupModalZ;
          } else {
            var prev = globalThis.__iupModalBackdrops[c.id];
            if (prev) { prev.remove(); delete globalThis.__iupModalBackdrops[c.id]; }
          }
        }
      } break;
      case 'createrange': {
        var rg = document.createElement('input');
        rg.type = 'range'; rg.min = '0'; rg.max = '1000'; rg.step = '1';
        rg.style.position = 'absolute'; rg.style.boxSizing = 'border-box'; rg.style.margin = '0';
        if (c.vertical) { rg.style.writingMode = 'vertical-lr'; rg.style.direction = 'rtl'; }
        els[c.id] = rg; rg.dataset.iupId = c.id;
        if (c.kind === 'scroll')
          rg.addEventListener('input', function () { D('iupwasmDispatchScrollbar', c.id, parseInt(rg.value)); });
      } break;
      case 'rangeset': {
        if (el) el.value = c.pos;
      } break;
      case 'valwire': {
        if (el) el.addEventListener('input', function () { D('iupwasmDispatchVal', c.id, parseInt(el.value)); });
      } break;
      case 'valstep': {
        if (el) el.step = c.step < 1 ? 1 : c.step;
      } break;
      case 'valpagestep': {
        if (el) {
          el.__iupPage = c.page < 1 ? 1 : c.page;
          if (!el.__iupPageWired) {
            el.__iupPageWired = true;
            el.addEventListener('keydown', function (e) {
              if (e.key !== 'PageUp' && e.key !== 'PageDown') return;
              e.preventDefault();
              var v = parseInt(el.value) + (e.key === 'PageUp' ? el.__iupPage : -el.__iupPage);
              v = Math.max(0, Math.min(1000, v));
              el.value = v; el.dispatchEvent(new Event('input'));
            });
          }
        }
      } break;
      case 'valticks': {
        if (el) {
          if (c.n < 2) { el.removeAttribute('list'); }
          else {
            var lid = 'iupticks' + c.id;
            var dl = document.getElementById(lid);
            if (!dl) { dl = document.createElement('datalist'); dl.id = lid; document.body.appendChild(dl); }
            dl.innerHTML = '';
            for (var ti = 0; ti < c.n; ti++) { var o = document.createElement('option'); o.value = Math.round(ti * 1000 / (c.n - 1)); dl.appendChild(o); }
            el.setAttribute('list', lid);
          }
        }
      } break;
      case 'createprogress': {
        var ptrack = document.createElement('div');
        ptrack.style.position = 'absolute'; ptrack.style.boxSizing = 'border-box'; ptrack.style.overflow = 'hidden';
        ptrack.style.background = 'var(--iup-track)'; ptrack.style.border = '1px solid var(--iup-bd)';
        var pf = document.createElement('div');
        pf.style.position = 'absolute'; pf.style.background = 'var(--iup-accent)';
        if (c.vertical) { pf.style.left = '0'; pf.style.right = '0'; pf.style.bottom = '0'; pf.style.height = '0'; }
        else { pf.style.left = '0'; pf.style.top = '0'; pf.style.bottom = '0'; pf.style.width = '0'; }
        ptrack.appendChild(pf); ptrack.__iupFill = pf; ptrack.__iupVertical = c.vertical;
        els[c.id] = ptrack; ptrack.dataset.iupId = c.id;
      } break;
      case 'progressvalue': {
        if (el && !el.__iupMarquee) {
          var rr = (c.ratio < 0 ? 0 : c.ratio > 1 ? 1 : c.ratio) * 100 + '%';
          if (el.__iupVertical) el.__iupFill.style.height = rr; else el.__iupFill.style.width = rr;
        }
      } break;
      case 'progressmarquee': {
        if (el) {
          var mf = el.__iupFill; el.__iupMarquee = !!c.on;
          if (c.on) {
            var mvert = el.__iupVertical;
            if (mvert) { mf.style.height = '30%'; mf.style.width = '100%'; }
            else { mf.style.width = '30%'; mf.style.height = '100%'; }
            mf.animate(mvert ? [{ bottom: '-30%' }, { bottom: '100%' }] : [{ left: '-30%' }, { left: '100%' }], { duration: 1500, iterations: Infinity });
          }
        }
      } break;
      case 'progressapply': {
        if (el) {
          var paf = el.__iupFill, pac = el.__iupFg || 'var(--iup-accent)';
          if (el.__iupDashed) { var pang = el.__iupVertical ? '0deg' : '90deg'; paf.style.background = 'repeating-linear-gradient(' + pang + ', ' + pac + ' 0 12px, transparent 12px 16px)'; }
          else paf.style.background = pac;
        }
      } break;
      case 'progressfg': {
        if (el) el.__iupFg = c.fg;
      } break;
      case 'progressdashed': {
        if (el) el.__iupDashed = !!c.on;
      } break;
      case 'createdate': {
        var di = document.createElement('input');
        di.type = 'date'; di.style.position = 'absolute'; di.style.boxSizing = 'border-box'; di.style.margin = '0';
        els[c.id] = di; di.dataset.iupId = c.id;
        di.addEventListener('change', function () {
          if (di.value && di.min && di.value < di.min) di.value = di.min;
          if (di.value && di.max && di.value > di.max) di.value = di.max;
          D('iupwasmDispatchValueChanged', c.id);
        });
      } break;
      case 'daterange': {
        if (el) { el.min = c.min; el.max = c.max; }
      } break;
      case 'inputval': {
        if (el) el.value = c.value;
      } break;
      case 'calstyle': {
        if (el) {
          el.style.background = 'var(--iup-bg)'; el.style.color = 'var(--iup-fg)';
          el.style.border = '1px solid var(--iup-bd)'; el.style.display = 'flex';
          el.style.flexDirection = 'column'; el.style.overflow = 'hidden'; el.style.userSelect = 'none';
          var calId = c.id;
          var head = document.createElement('div');
          head.style.display = 'flex'; head.style.alignItems = 'center'; head.style.justifyContent = 'space-between';
          head.style.padding = '2px 4px'; head.style.flex = '0 0 auto'; head.style.background = 'var(--iup-face2)';
          var mkNav = function (txt, delta) {
            var b = document.createElement('button');
            b.textContent = txt; b.style.padding = '0 8px'; b.style.cursor = 'pointer'; b.style.lineHeight = '1.4';
            b.addEventListener('click', function () { D('iupwasmCalendarNav', calId, delta); });
            return b;
          };
          var prev = mkNav(String.fromCharCode(0x25C0), -1);
          var next = mkNav(String.fromCharCode(0x25B6), 1);
          var lbl = document.createElement('span'); lbl.style.fontWeight = 'bold'; lbl.style.flex = '1 1 auto'; lbl.style.textAlign = 'center';
          head.appendChild(prev); head.appendChild(lbl); head.appendChild(next);
          var grid = document.createElement('div');
          grid.style.display = 'grid'; grid.style.flex = '1 1 auto'; grid.style.gap = '0';
          grid.style.gridTemplateRows = 'auto repeat(6, 1fr)';
          var wkdays = ['Su', 'Mo', 'Tu', 'We', 'Th', 'Fr', 'Sa'];
          el.__iupCalHead = []; el.__iupCalWeeks = []; el.__iupCalCells = [];
          var corner = document.createElement('div');
          corner.style.display = 'none'; corner.style.textAlign = 'center'; corner.style.fontSize = '11px';
          corner.style.color = 'var(--iup-bd-strong)'; corner.style.padding = '2px 0';
          grid.appendChild(corner); el.__iupCalCorner = corner;
          for (var wi = 0; wi < 7; wi++) {
            var wd = document.createElement('div');
            wd.textContent = wkdays[wi]; wd.style.textAlign = 'center'; wd.style.fontSize = '11px';
            wd.style.color = 'var(--iup-bd-strong)'; wd.style.padding = '2px 0';
            grid.appendChild(wd); el.__iupCalHead.push(wd);
          }
          for (var ri = 0; ri < 6; ri++) {
            var wk = document.createElement('div');
            wk.style.display = 'none'; wk.style.textAlign = 'center'; wk.style.fontSize = '11px';
            wk.style.color = 'var(--iup-bd-strong)'; wk.style.alignSelf = 'center';
            grid.appendChild(wk); el.__iupCalWeeks.push(wk);
            for (var ci = 0; ci < 7; ci++) {
              (function (idx) {
                var cell = document.createElement('div');
                cell.style.display = 'flex'; cell.style.alignItems = 'center'; cell.style.justifyContent = 'center';
                cell.style.cursor = 'pointer'; cell.style.borderRadius = '2px'; cell.style.margin = '1px';
                cell.addEventListener('click', function () {
                  if (cell.__iupY) D('iupwasmCalendarSelect', calId, cell.__iupY, cell.__iupM, cell.__iupD);
                });
                grid.appendChild(cell); el.__iupCalCells.push(cell);
              })(ri * 7 + ci);
            }
          }
          el.appendChild(head); el.appendChild(grid);
          el.__iupCalLbl = lbl; el.__iupCalGrid = grid;
        }
      } break;
      case 'calheader': {
        if (el && el.__iupCalLbl) {
          el.__iupCalLbl.textContent = c.label;
          var cols = c.weeknumbers ? '20px repeat(7, 1fr)' : 'repeat(7, 1fr)';
          el.__iupCalGrid.style.gridTemplateColumns = cols;
          el.__iupCalCorner.style.display = c.weeknumbers ? '' : 'none';
          for (var wj = 0; wj < el.__iupCalWeeks.length; wj++) el.__iupCalWeeks[wj].style.display = c.weeknumbers ? '' : 'none';
        }
      } break;
      case 'calcell': {
        if (el && el.__iupCalCells) {
          var cc = el.__iupCalCells[c.idx];
          if (cc) {
            cc.textContent = c.day; cc.__iupY = c.year; cc.__iupM = c.month; cc.__iupD = c.day;
            cc.style.color = c.outside ? 'var(--iup-bd-strong)' : 'var(--iup-fg)';
            cc.style.background = c.selected ? 'var(--iup-accent)' : '';
            cc.style.boxShadow = (c.today && !c.selected) ? 'inset 0 0 0 1px var(--iup-accent)' : '';
            cc.style.fontWeight = c.today ? 'bold' : 'normal';
            if (c.selected) cc.style.color = 'var(--iup-txtbg)';
          }
        }
      } break;
      case 'calweek': {
        if (el && el.__iupCalWeeks && el.__iupCalWeeks[c.row]) el.__iupCalWeeks[c.row].textContent = c.week;
      } break;
      case 'createpopover': {
        var pv = document.createElement('div');
        pv.style.position = 'fixed'; pv.style.boxSizing = 'border-box'; pv.style.display = 'none';
        pv.style.background = 'var(--iup-face)'; pv.style.border = '1px solid var(--iup-bd)';
        pv.style.boxShadow = '1px 2px 8px rgba(0,0,0,0.3)'; pv.style.zIndex = '2000';
        els[c.id] = pv; pv.dataset.iupId = c.id; document.body.appendChild(pv);
      } break;
      case 'popovershow': {
        if (el) {
          el.style.left = c.x + 'px'; el.style.top = c.y + 'px'; el.style.width = c.w + 'px'; el.style.height = c.h + 'px'; el.style.display = 'block';
          if (el.__iupArrow) { el.__iupArrow.remove(); el.__iupArrow = null; }
          if (c.arrow) {
            // popover side facing the anchor, derived from the placement enum (see iup_popover.h)
            var p = c.position, sz = 7, face = 'var(--iup-face)';
            var side = (p === 0 || p === 4 || p === 5) ? 'top' : (p === 1 || p === 6 || p === 7) ? 'bottom' : (p === 2 || p === 8 || p === 9) ? 'right' : 'left';
            var ar = document.createElement('div'); ar.style.position = 'absolute'; ar.style.width = '0'; ar.style.height = '0';
            if (side === 'top' || side === 'bottom') {
              ar.style.left = '50%'; ar.style.marginLeft = (-sz) + 'px';
              ar.style.borderLeft = sz + 'px solid transparent'; ar.style.borderRight = sz + 'px solid transparent';
              if (side === 'top') { ar.style.top = (-sz) + 'px'; ar.style.borderBottom = sz + 'px solid ' + face; }
              else { ar.style.bottom = (-sz) + 'px'; ar.style.borderTop = sz + 'px solid ' + face; }
            } else {
              ar.style.top = '50%'; ar.style.marginTop = (-sz) + 'px';
              ar.style.borderTop = sz + 'px solid transparent'; ar.style.borderBottom = sz + 'px solid transparent';
              if (side === 'left') { ar.style.left = (-sz) + 'px'; ar.style.borderRight = sz + 'px solid ' + face; }
              else { ar.style.right = (-sz) + 'px'; ar.style.borderLeft = sz + 'px solid ' + face; }
            }
            el.appendChild(ar); el.__iupArrow = ar;
          }
        }
      } break;
      case 'popoverhide': {
        if (el) el.style.display = 'none';
      } break;
      case 'popoverauto': {
        if (el) {
          if (c.install) {
            if (!el.__iupOutside) {
              var anchor = els[c.anchorId];
              el.__iupOutside = function (e) {
                if (el.contains(e.target)) return;
                if (anchor && anchor.contains(e.target)) return;
                D('iupwasmPopoverAutohide', c.id);
              };
              setTimeout(function () { document.addEventListener('mousedown', el.__iupOutside); }, 0);
            }
            if (!el.__iupEscape) {
              el.__iupEscape = function (e) {
                if (e.key !== 'Escape') return;
                D('iupwasmPopoverAutohide', c.id);
              };
              document.addEventListener('keydown', el.__iupEscape);
            }
          } else {
            if (el.__iupOutside) {
              document.removeEventListener('mousedown', el.__iupOutside);
              el.__iupOutside = null;
            }
            if (el.__iupEscape) {
              document.removeEventListener('keydown', el.__iupEscape);
              el.__iupEscape = null;
            }
          }
        }
      } break;
      case 'menuinit': {
        if (!globalThis.__iupMenu) {
          globalThis.__iupMenu = { open: [], hover: 0 };
          globalThis.__iupMenuCloseAll = function () {
            var st = globalThis.__iupMenu.open;
            while (st.length) {
              var d = st.pop();
              if (d.style.display !== 'none') { d.style.display = 'none'; if (d.__iupId) D('iupwasmMenuState', d.__iupId, 0); }
            }
          };
          globalThis.__iupMenuShow = function (drop, x, y) {
            drop.style.left = x + 'px'; drop.style.top = y + 'px'; drop.style.display = 'block';
            if (globalThis.__iupMenu.open.indexOf(drop) < 0) globalThis.__iupMenu.open.push(drop);
            if (drop.__iupId) D('iupwasmMenuState', drop.__iupId, 1);
          };
          document.addEventListener('mousedown', function (e) {
            var st = globalThis.__iupMenu.open;
            if (!st.length) return;
            for (var i = 0; i < st.length; i++) if (st[i].contains(e.target)) return;
            if (e.target.closest && e.target.closest('[data-iup-menulabel]')) return;
            globalThis.__iupMenuCloseAll();
          });
          var M = globalThis.__iupMenu;
          var navItems = function (drop) {
            var out = [];
            for (var i = 0; i < drop.children.length; i++) {
              var ch = drop.children[i];
              if (ch.dataset && ch.dataset.iupMenulabel === '1' && ch.__iupActive !== false) out.push(ch);
            }
            return out;
          };
          var clearHi = function (drop) { var it = navItems(drop); for (var i = 0; i < it.length; i++) it[i].style.background = ''; };
          var setHi = function (drop, item) {
            clearHi(drop);
            drop.__iupHi = item || null;
            if (item) { item.style.background = 'var(--iup-accent-bg)'; var id = parseInt(item.dataset.iupId); M.hover = id; D('iupwasmMenuHighlight', id); }
          };
          var firstHi = function (drop) { var it = navItems(drop); if (it.length) setHi(drop, it[0]); };
          var moveHi = function (drop, dir) {
            var it = navItems(drop); if (!it.length) return;
            var cur = it.indexOf(drop.__iupHi);
            setHi(drop, it[cur < 0 ? (dir > 0 ? 0 : it.length - 1) : (cur + dir + it.length) % it.length]);
          };
          var openSub = function (drop) {
            var hi = drop.__iupHi;
            if (hi && hi.__iupDrop) {
              var r = hi.getBoundingClientRect();
              globalThis.__iupMenuShow(hi.__iupDrop, r.right, r.top);
              firstHi(hi.__iupDrop);
              return true;
            }
            return false;
          };
          var closeTop = function () {
            var st = M.open; if (!st.length) return;
            var d = st.pop(); clearHi(d); d.__iupHi = null;
            d.style.display = 'none'; if (d.__iupId) D('iupwasmMenuState', d.__iupId, 0);
          };
          var barLabels = function (lab) {
            var bar = lab && lab.parentNode, out = [];
            if (bar) for (var i = 0; i < bar.children.length; i++) if (bar.children[i].__iupDrop) out.push(bar.children[i]);
            return out;
          };
          var barMove = function (dir) {
            if (!M.open.length) return;
            var lab = M.open[0].__iupLabel, labs = barLabels(lab), ci = labs.indexOf(lab);
            if (ci < 0) return;
            var nl = labs[(ci + dir + labs.length) % labs.length];
            globalThis.__iupMenuCloseAll();
            var r = nl.getBoundingClientRect();
            globalThis.__iupMenuShow(nl.__iupDrop, r.left, r.bottom);
            firstHi(nl.__iupDrop);
          };
          var mnemHit = function (drop, ch) {
            var it = navItems(drop); ch = ch.toLowerCase();
            for (var i = 0; i < it.length; i++) if (it[i].__iupMnem === ch) return it[i];
            return null;
          };
          var barOpenMnem = function (ch) {
            ch = ch.toLowerCase();
            var bars = document.querySelectorAll('[data-iup-menubar="1"]');
            for (var b = 0; b < bars.length; b++) {
              var kids = bars[b].children;
              for (var i = 0; i < kids.length; i++)
                if (kids[i].__iupDrop && kids[i].__iupMnem === ch) {
                  var r = kids[i].getBoundingClientRect();
                  globalThis.__iupMenuShow(kids[i].__iupDrop, r.left, r.bottom);
                  firstHi(kids[i].__iupDrop);
                  return true;
                }
            }
            return false;
          };
          document.addEventListener('keydown', function (e) {
            if (!M.open.length) {
              if (e.altKey && !e.ctrlKey && e.key.length === 1 && barOpenMnem(e.key)) e.preventDefault();
              return;
            }
            var drop = M.open[M.open.length - 1], k = e.key;
            if (k === 'F1') { if (M.hover) { e.preventDefault(); D('iupwasmMenuHelp', M.hover); } return; }
            if (k === 'Escape') { e.preventDefault(); closeTop(); return; }
            if (k === 'ArrowDown') { e.preventDefault(); moveHi(drop, 1); return; }
            if (k === 'ArrowUp') { e.preventDefault(); moveHi(drop, -1); return; }
            if (k === 'Home') { e.preventDefault(); firstHi(drop); return; }
            if (k === 'End') { e.preventDefault(); var t = navItems(drop); if (t.length) setHi(drop, t[t.length - 1]); return; }
            if (k === 'ArrowRight') { e.preventDefault(); if (!openSub(drop)) barMove(1); return; }
            if (k === 'ArrowLeft') { e.preventDefault(); if (M.open.length > 1) closeTop(); else barMove(-1); return; }
            if (k === 'Enter' || k === ' ') {
              e.preventDefault();
              var hi = drop.__iupHi; if (!hi) return;
              if (hi.__iupDrop) openSub(drop); else hi.click();
              return;
            }
            if (k.length === 1) {
              var hit = mnemHit(drop, k);
              if (hit) { e.preventDefault(); setHi(drop, hit); if (hit.__iupDrop) openSub(drop); else hit.click(); }
            }
          });
        }
      } break;
      case 'createmenubar': {
        var mb = document.createElement('div');
        mb.style.position = 'absolute'; mb.style.left = '0'; mb.style.top = '0'; mb.style.right = '0';
        mb.style.height = '24px'; mb.style.display = 'flex'; mb.style.alignItems = 'stretch';
        mb.style.background = 'var(--iup-face2)'; mb.style.borderBottom = '1px solid var(--iup-bd-soft)'; mb.style.zIndex = '10';
        els[c.id] = mb; mb.dataset.iupId = c.id; mb.dataset.iupMenubar = '1';
      } break;
      case 'createdropdown': {
        var dd = document.createElement('div');
        dd.style.position = 'fixed'; dd.style.display = 'none'; dd.style.background = 'var(--iup-face)';
        dd.style.border = '1px solid var(--iup-bd-soft)'; dd.style.boxShadow = '1px 2px 6px rgba(0,0,0,0.25)';
        dd.style.padding = '2px 0'; dd.style.minWidth = '140px'; dd.style.zIndex = '1000';
        els[c.id] = dd; dd.dataset.iupId = c.id; dd.__iupId = c.id; document.body.appendChild(dd);
      } break;
      case 'createmenuentry': {
        var me = document.createElement('div');
        els[c.id] = me; me.dataset.iupId = c.id;
        if (c.kind === 2) {
          me.style.height = '0'; me.style.borderTop = '1px solid var(--iup-bd-faint)'; me.style.margin = '3px 0';
        } else {
          me.dataset.iupMenulabel = '1';
          me.style.padding = '3px 22px 3px 22px'; me.style.whiteSpace = 'nowrap'; me.style.cursor = 'default'; me.style.position = 'relative';
          me.addEventListener('mouseenter', function () { me.style.background = 'var(--iup-accent-bg)'; });
          me.addEventListener('mouseleave', function () { me.style.background = ''; });
          if (c.kind === 1) {
            var arrow = document.createElement('span');
            arrow.textContent = String.fromCharCode(0x25B6);
            arrow.style.position = 'absolute'; arrow.style.right = '6px'; arrow.style.fontSize = '9px';
            me.appendChild(arrow); me.__iupArrow = arrow;
          }
          var msp = document.createElement('span');
          me.insertBefore(msp, me.firstChild); me.__iupSpan = msp;
          var chk = document.createElement('span');
          chk.style.position = 'absolute'; chk.style.left = '6px';
          me.appendChild(chk); me.__iupCheck = chk;
        }
      } break;
      case 'menutext': {
        if (el && el.__iupSpan) {
          var sp = el.__iupSpan, txt = c.text, mn = (c.mnem || '').toLowerCase();
          el.__iupMnem = mn;
          var mi = mn ? txt.toLowerCase().indexOf(mn) : -1;
          if (mi >= 0) {
            sp.textContent = '';
            sp.appendChild(document.createTextNode(txt.slice(0, mi)));
            var mu = document.createElement('u'); mu.textContent = txt.charAt(mi); sp.appendChild(mu);
            sp.appendChild(document.createTextNode(txt.slice(mi + 1)));
          } else sp.textContent = txt;
          if (c.accel) {
            if (!el.__iupAccel) {
              el.__iupAccel = document.createElement('span');
              el.__iupAccel.style.marginLeft = '24px'; el.__iupAccel.style.opacity = '0.6'; el.__iupAccel.style.fontSize = '0.92em';
              el.style.display = 'flex'; el.style.alignItems = 'center'; el.style.justifyContent = 'space-between';
              if (el.__iupArrow) el.insertBefore(el.__iupAccel, el.__iupArrow); else el.appendChild(el.__iupAccel);
            }
            el.__iupAccel.textContent = c.accel;
          } else if (el.__iupAccel) el.__iupAccel.textContent = '';
        }
      } break;
      case 'menucolor': {
        if (el) { if (c.isBg) el.style.background = c.css; else el.style.color = c.css; }
      } break;
      case 'menucheck': {
        if (el && el.__iupCheck && !el.__iupHasGutterImg) el.__iupCheck.textContent = c.on ? String.fromCharCode(0x2713) : '';
      } break;
      case 'menuhidemark': {
        if (el && el.__iupCheck) { el.__iupCheck.style.display = c.hide ? 'none' : ''; if (c.hide) el.__iupCheck.textContent = ''; }
      } break;
      case 'menuimage': {
        if (el) {
          var mim = globalThis.__iupImg && globalThis.__iupImg.map[c.imgId];
          if (mim) {
            if (!el.__iupImg) {
              el.__iupImg = document.createElement('img');
              el.__iupImg.style.position = 'absolute'; el.__iupImg.style.left = '3px';
              el.__iupImg.style.top = '50%'; el.__iupImg.style.transform = 'translateY(-50%)';
              el.appendChild(el.__iupImg);
            }
            el.__iupImg.src = mim.url; el.__iupImg.width = mim.w; el.__iupImg.height = mim.h;
            el.__iupImg.style.display = '';
            // IUP IMAGE/IMPRESS are the check-mark images: gutter image replaces the check glyph
            el.__iupHasGutterImg = true;
            if (el.__iupCheck) el.__iupCheck.textContent = '';
          } else if (el.__iupImg) { el.__iupImg.style.display = 'none'; el.__iupHasGutterImg = false; }
        }
      } break;
      case 'menuinsert': {
        var mp = els[c.pid], mc = els[c.cid];
        if (mp && mc) { var mref = mp.children[c.pos]; if (mref) mp.insertBefore(mc, mref); else mp.appendChild(mc); }
      } break;
      case 'menuitemwire': {
        if (el) {
          el.addEventListener('click', function (e) { e.stopPropagation(); globalThis.__iupMenuCloseAll(); D('iupwasmDispatchAction', c.id); });
          el.addEventListener('mouseenter', function () { globalThis.__iupMenu.hover = c.id; D('iupwasmMenuHighlight', c.id); });
          el.addEventListener('mouseleave', function () { if (globalThis.__iupMenu.hover === c.id) globalThis.__iupMenu.hover = 0; });
        }
      } break;
      case 'recentwire': {
        if (el) el.addEventListener('click', function (e) { e.stopPropagation(); globalThis.__iupMenuCloseAll(); D('iupwasmRecentActivate', c.menuId, c.index); });
      } break;
      case 'submenuattach': {
        var lab = els[c.labelId], drop = els[c.dropId];
        if (lab && drop) {
          lab.__iupDrop = drop;
          drop.__iupLabel = lab;
          var tl = c.topLevel;
          var openAt = function () {
            var r = lab.getBoundingClientRect();
            if (tl) globalThis.__iupMenuShow(drop, r.left, r.bottom);
            else globalThis.__iupMenuShow(drop, r.right, r.top);
          };
          if (tl) {
            if (lab.__iupArrow) lab.__iupArrow.style.display = 'none';
            lab.style.display = 'flex'; lab.style.alignItems = 'center'; lab.style.padding = '0 10px';
            lab.addEventListener('click', function (e) {
              e.stopPropagation();
              var wasOpen = drop.style.display !== 'none';
              globalThis.__iupMenuCloseAll();
              if (!wasOpen) openAt();
            });
          } else {
            lab.addEventListener('mouseenter', function () {
              var st = globalThis.__iupMenu.open;
              while (st.length && st[st.length - 1] !== drop && !st[st.length - 1].contains(lab)) {
                var top = st[st.length - 1];
                if (top === lab.parentNode) break;
                st.pop(); top.style.display = 'none';
                if (top.__iupId) D('iupwasmMenuState', top.__iupId, 0);
              }
              openAt();
            });
          }
        }
      } break;
      case 'menupopup': {
        var mpd = els[c.dropId];
        if (mpd) {
          globalThis.__iupMenuShow(mpd, c.x, c.y);
          if (c.align) {
            var pa = c.align.split(':'), pax = c.x, pay = c.y;
            var ph = (pa[0] || '').toUpperCase(), pv = (pa[1] || '').toUpperCase();
            if (ph === 'ARIGHT') pax -= mpd.offsetWidth; else if (ph === 'ACENTER') pax -= mpd.offsetWidth / 2;
            if (pv === 'ABOTTOM') pay -= mpd.offsetHeight; else if (pv === 'ACENTER') pay -= mpd.offsetHeight / 2;
            mpd.style.left = pax + 'px'; mpd.style.top = pay + 'px';
          }
        }
      } break;
      case 'createtabs': {
        var wrap = document.createElement('div');
        wrap.style.position = 'absolute'; wrap.style.boxSizing = 'border-box'; wrap.style.display = 'flex'; wrap.style.flexDirection = 'column';
        var strip = document.createElement('div');
        strip.style.display = 'flex'; strip.style.flexWrap = 'nowrap'; strip.style.flex = '0 0 auto'; strip.style.borderBottom = '1px solid var(--iup-bd)';
        strip.style.overflowX = 'auto'; strip.style.overflowY = 'hidden'; strip.style.scrollbarWidth = 'thin';
        var content = document.createElement('div');
        content.style.position = 'relative'; content.style.flex = '1 1 auto'; content.style.overflow = 'hidden';
        wrap.appendChild(strip); wrap.appendChild(content);
        wrap.__iupStrip = strip; wrap.__iupContent = content; wrap.__iupPages = []; wrap.__iupTabs = []; wrap.__iupCurrent = -1;
        els[c.id] = wrap; wrap.dataset.iupId = c.id;
      } break;
      case 'tabsconfig': {
        var tw = els[c.id];
        if (tw) {
          tw.__iupShowClose = !!c.showClose; tw.__iupReorder = !!c.reorder;
          for (var i = 0; i < tw.__iupTabs.length; i++) {
            var tcb = tw.__iupTabs[i];
            if (tcb.__iupClose) tcb.__iupClose.style.display = c.showClose ? '' : 'none';
            tcb.draggable = !!c.reorder;
          }
        }
      } break;
      case 'tabsaddpage': {
        var wrap = els[c.id];
        if (wrap) {
          var tabsId = c.id;
          var page = document.createElement('div');
          page.style.position = 'absolute'; page.style.left = '0'; page.style.top = '0'; page.style.right = '0'; page.style.bottom = '0'; page.style.display = 'none';
          wrap.__iupContent.appendChild(page);
          els[c.pid] = page; page.dataset.iupId = c.pid;
          var tab = document.createElement('button');
          tab.style.padding = '2px 10px'; tab.style.border = '1px solid var(--iup-bd)'; tab.style.background = 'var(--iup-bd-faint)';
          tab.style.display = 'flex'; tab.style.alignItems = 'center'; tab.style.gap = '4px';
          tab.style.flexShrink = '0'; tab.style.whiteSpace = 'nowrap';
          if (wrap.__iupPadH != null) tab.style.padding = (2 + wrap.__iupPadV) + 'px ' + (10 + wrap.__iupPadH) + 'px';
          var timg = document.createElement('img'); timg.style.display = 'none';
          var tlbl = document.createElement('span'); tlbl.style.whiteSpace = 'nowrap'; tlbl.textContent = c.title;
          tab.appendChild(timg); tab.appendChild(tlbl); tab.__iupImg = timg; tab.__iupLbl = tlbl;
          var curPos = function () { return wrap.__iupTabs.indexOf(tab); };
          tab.addEventListener('click', function () {
            var pos = curPos(), old = wrap.__iupCurrent;
            D('iupwasmTabsSetCurrent', tabsId, pos);
            if (old !== pos) D('iupwasmDispatchTabChange', tabsId, pos, old);
          });
          tab.addEventListener('contextmenu', function (e) { e.preventDefault(); D('iupwasmTabsRightClick', tabsId, curPos()); });
          var tcl = document.createElement('span');
          tcl.textContent = String.fromCharCode(0xD7);
          tcl.style.cssText = 'margin-left:6px;color:var(--iup-bd-strong);font-weight:bold;line-height:1;';
          tcl.style.display = wrap.__iupShowClose ? '' : 'none';
          tcl.addEventListener('mousedown', function (e) { e.stopPropagation(); e.preventDefault(); D('iupwasmTabsClose', tabsId, curPos()); });
          tab.appendChild(tcl); tab.__iupClose = tcl;
          tab.draggable = !!wrap.__iupReorder;
          tab.addEventListener('dragstart', function (e) { wrap.__iupDragFrom = curPos(); if (e.dataTransfer) e.dataTransfer.effectAllowed = 'move'; });
          tab.addEventListener('dragover', function (e) { if (!wrap.__iupReorder) return; e.preventDefault(); if (e.dataTransfer) e.dataTransfer.dropEffect = 'move'; });
          tab.addEventListener('drop', function (e) { if (!wrap.__iupReorder) return; e.preventDefault(); var from = wrap.__iupDragFrom, to = curPos(); if (from != null && from !== to) D('iupwasmTabsReorder', tabsId, from, to); });
          if (wrap.__iupTabFg) tlbl.style.color = wrap.__iupTabFg;
          if (wrap.__iupPageBg) page.style.background = wrap.__iupPageBg;
          wrap.__iupStrip.appendChild(tab);
          wrap.__iupPages.push(page); wrap.__iupTabs.push(tab);
          // select first tab synchronously, else the add burst leaves __iupCurrent at -1 and the last tab wins
          if (wrap.__iupTabs.length === 1) { wrap.__iupCurrent = 0; page.style.display = 'block'; tab.style.background = 'var(--iup-face2)'; }
        }
      } break;
      case 'tabssetcurrent': {
        var tw = els[c.id];
        if (tw) {
          for (var i = 0; i < tw.__iupPages.length; i++) {
            tw.__iupPages[i].style.display = (i === c.pos) ? 'block' : 'none';
            tw.__iupTabs[i].style.background = (i === c.pos) ? 'var(--iup-face2)' : 'var(--iup-bd-faint)';
          }
          tw.__iupCurrent = c.pos;
          if (tw.__iupTabs[c.pos]) tw.__iupTabs[c.pos].scrollIntoView({ block: 'nearest', inline: 'nearest' });
        }
      } break;
      case 'tabspadding': {
        var tw = els[c.id];
        if (tw) {
          tw.__iupPadH = c.h; tw.__iupPadV = c.v;
          for (var i = 0; i < tw.__iupTabs.length; i++)
            tw.__iupTabs[i].style.padding = (2 + c.v) + 'px ' + (10 + c.h) + 'px';
        }
      } break;
      case 'tabssettip': {
        var tw = els[c.id];
        if (tw && tw.__iupTabs[c.pos]) tw.__iupTabs[c.pos].title = c.tip;
      } break;
      case 'tabsremove': {
        var tw = els[c.id];
        if (tw && c.pos >= 0 && c.pos < tw.__iupTabs.length) {
          var rt = tw.__iupTabs.splice(c.pos, 1)[0];
          var rp = tw.__iupPages.splice(c.pos, 1)[0];
          if (rt) rt.remove();
          if (rp) rp.remove();
          if (c.pos === tw.__iupCurrent) tw.__iupCurrent = -1;
          else if (c.pos < tw.__iupCurrent) tw.__iupCurrent--;
        }
      } break;
      case 'tabsreorderdom': {
        var tw = els[c.id];
        if (tw) {
          var rtabs = tw.__iupTabs, rpages = tw.__iupPages, rstrip = tw.__iupStrip;
          var curTab = rtabs[tw.__iupCurrent];
          var rt2 = rtabs.splice(c.from, 1)[0], rpg = rpages.splice(c.from, 1)[0];
          rtabs.splice(c.to, 0, rt2); rpages.splice(c.to, 0, rpg);
          for (var i = 0; i < rtabs.length; i++) rstrip.appendChild(rtabs[i]);
          tw.__iupCurrent = rtabs.indexOf(curTab);
        }
      } break;
      case 'tabssettitle': {
        var tw = els[c.id];
        if (tw && tw.__iupTabs[c.pos]) tw.__iupTabs[c.pos].__iupLbl.textContent = c.title;
      } break;
      case 'tabssetimage': {
        var tw = els[c.id];
        if (tw && tw.__iupTabs[c.pos]) {
          var tim = tw.__iupTabs[c.pos].__iupImg;
          var xim = globalThis.__iupImg && globalThis.__iupImg.map[c.imgId];
          if (xim) {
            tim.src = xim.url;
            if (c.w > 0 && c.h > 0) { tim.width = c.w; tim.height = c.h; }
            else { tim.removeAttribute('width'); tim.removeAttribute('height'); }
            tim.style.display = 'inline';
          } else tim.style.display = 'none';
        }
      } break;
      case 'tabssetvisible': {
        var tw = els[c.id];
        if (tw && tw.__iupTabs[c.pos]) tw.__iupTabs[c.pos].style.display = c.on ? 'flex' : 'none';
      } break;
      case 'tabssettype': {
        var tw = els[c.id];
        if (tw) {
          var tstrip = tw.__iupStrip; tstrip.style.border = 'none';
          if (c.type === 1) { tw.style.flexDirection = 'column-reverse'; tstrip.style.flexDirection = 'row'; tstrip.style.flexWrap = 'nowrap'; tstrip.style.borderTop = '1px solid var(--iup-bd)'; }
          else if (c.type === 2) { tw.style.flexDirection = 'row'; tstrip.style.flexDirection = 'column'; tstrip.style.flexWrap = 'nowrap'; tstrip.style.borderRight = '1px solid var(--iup-bd)'; }
          else if (c.type === 3) { tw.style.flexDirection = 'row-reverse'; tstrip.style.flexDirection = 'column'; tstrip.style.flexWrap = 'nowrap'; tstrip.style.borderLeft = '1px solid var(--iup-bd)'; }
          else { tw.style.flexDirection = 'column'; tstrip.style.flexDirection = 'row'; tstrip.style.flexWrap = 'nowrap'; tstrip.style.borderBottom = '1px solid var(--iup-bd)'; }
          tstrip.style.overflowX = (c.type === 2 || c.type === 3) ? 'hidden' : 'auto';
          tstrip.style.overflowY = (c.type === 2 || c.type === 3) ? 'auto' : 'hidden';
        }
      } break;
      case 'tabssetvertical': {
        var tw = els[c.id];
        if (tw) for (var i = 0; i < tw.__iupTabs.length; i++) {
          var vlbl = tw.__iupTabs[i].__iupLbl;
          vlbl.style.writingMode = c.vertical ? 'vertical-rl' : '';
          vlbl.style.transform = c.vertical ? 'rotate(180deg)' : '';
        }
      } break;
      case 'tabsfgcolor': {
        var tw = els[c.id];
        if (tw) {
          tw.__iupTabFg = c.css;
          for (var i = 0; i < tw.__iupTabs.length; i++)
            if (!tw.__iupTabs[i].__iupFg) tw.__iupTabs[i].__iupLbl.style.color = c.css;
        }
      } break;
      case 'tabstabfgcolor': {
        var tw = els[c.id];
        if (tw && tw.__iupTabs[c.pos]) {
          var ttab = tw.__iupTabs[c.pos];
          ttab.__iupFg = c.css || null;
          ttab.__iupLbl.style.color = c.css || tw.__iupTabFg || '';
        }
      } break;
      case 'tabsbgcolor': {
        var tw = els[c.id];
        if (tw) {
          tw.__iupPageBg = c.css;
          for (var i = 0; i < tw.__iupPages.length; i++) tw.__iupPages[i].style.background = c.css;
        }
      } break;
      case 'tabsshowclose': {
        var tw = els[c.id];
        if (tw && tw.__iupTabs[c.pos] && tw.__iupTabs[c.pos].__iupClose)
          tw.__iupTabs[c.pos].__iupClose.style.display = c.on ? '' : 'none';
      } break;
      case 'createtext': {
        var tel;
        if (c.multiline && c.formatting) {
          tel = document.createElement('div');
          tel.contentEditable = 'true';
          tel.style.whiteSpace = c.wordwrap ? 'pre-wrap' : 'pre'; tel.style.overflow = 'auto'; tel.style.font = 'inherit';
          tel.style.background = 'var(--iup-txtbg)'; tel.style.border = '1px solid var(--iup-bd)';
          tel.__iupText = ''; tel.__iupTags = [];
          tel.addEventListener('click', function (e) {
            var n = e.target;
            while (n && n !== tel && !(n.getAttribute && n.getAttribute('data-iuplink') !== null)) n = n.parentNode;
            if (n && n.getAttribute && n.getAttribute('data-iuplink') !== null) D('iupwasmTextLinkClick', c.id, parseInt(n.getAttribute('data-iuplink')));
          });
          tel.__iupRender = function () {
            var t = tel.__iupText, tags = tel.__iupTags;
            if (!tags.length) { tel.textContent = t; return; }
            function esc(ch) { return ch === '<' ? '&lt;' : ch === '>' ? '&gt;' : ch === '&' ? '&amp;' : ch; }
            function styleAt(p) { var a = ''; for (var k = 0; k < tags.length; k++) { var g = tags[k]; if (g.css && p >= g.s && p < g.e) a += g.css; } return a; }
            function imgAt(p) { for (var k = 0; k < tags.length; k++) { var g = tags[k]; if (g.img && g.s === p) return g; } return null; }
            function alignIn(a, b) { for (var k = 0; k < tags.length; k++) { var g = tags[k]; if (g.align && g.s < b && g.e > a) return g.align; } return ''; }
            function pcssIn(a, b) { var s = ''; for (var k = 0; k < tags.length; k++) { var g = tags[k]; if (g.pcss && g.s < b && g.e > a) s += g.pcss; } return s; }
            function numIn(a, b) { for (var k = 0; k < tags.length; k++) { var g = tags[k]; if (g.num && g.s < b && g.e > a) return g; } return null; }
            function numMarker(kind, style, n) {
              kind = (kind || '').toUpperCase(); style = (style || '').toUpperCase();
              if (kind === 'BULLET') return '•';
              var s;
              if (kind === 'LCLETTER') s = String.fromCharCode(97 + (n - 1) % 26);
              else if (kind === 'UCLETTER') s = String.fromCharCode(65 + (n - 1) % 26);
              else s = '' + n;
              if (style === 'RIGHTPARENTHESIS') return s + ')';
              if (style === 'PARENTHESES') return '(' + s + ')';
              if (style === 'NONUMBER') return '';
              return s + '.';
            }
            function linkAt(p) { for (var k = 0; k < tags.length; k++) { var g = tags[k]; if (g.link != null && p >= g.s && p < g.e) return g.link; } return -1; }
            function emitSpan(text, css, link) {
              if (link >= 0) return '<span data-iuplink="' + link + '" style="' + (css || '') + 'color:var(--iup-link);text-decoration:underline;cursor:pointer;">' + text + '</span>';
              return css ? '<span style="' + css + '">' + text + '</span>' : text;
            }
            var lines = t.split('\n'), html = '', pos = 0, numCount = 0, lastNum = false;
            for (var li = 0; li < lines.length; li++) {
              var line = lines[li], ls = pos, le = pos + line.length;
              var al = alignIn(ls, le > ls ? le : ls + 1);
              var pst = pcssIn(ls, le > ls ? le : ls + 1);
              var ng = numIn(ls, le > ls ? le : ls + 1), marker = '';
              if (ng) { if (!lastNum) numCount = 0; numCount++; marker = numMarker(ng.num, ng.nstyle, numCount); lastNum = true; }
              else lastNum = false;
              var inner = '', buf = '', cur = null, curlink = -1, i = 0;
              while (i < line.length) {
                var gp = ls + i, im = imgAt(gp);
                if (im) {
                  if (buf) inner += emitSpan(buf, cur, curlink);
                  buf = ''; cur = null; curlink = -1;
                  var dim = ''; if (im.iw) dim += 'width:' + im.iw + 'px;'; if (im.ih) dim += 'height:' + im.ih + 'px;';
                  var step = im.e - gp;
                  inner += '<img data-iuplen="' + (step > 0 ? step : 1) + '" src="' + im.img + '" style="vertical-align:middle;' + dim + '">';
                  i += step > 0 ? step : 1;
                  continue;
                }
                var st = styleAt(gp), lk = linkAt(gp);
                if (st !== cur || lk !== curlink) { if (buf) inner += emitSpan(buf, cur, curlink); buf = ''; cur = st; curlink = lk; }
                buf += esc(line[i]); i++;
              }
              if (buf) inner += emitSpan(buf, cur, curlink);
              if (!inner) inner = '<br>';
              if (marker) inner = '<span data-iupmarker="1" contenteditable="false" style="margin-right:6px;">' + marker + '</span>' + inner;
              var dstyle = (al ? 'text-align:' + al + ';' : '') + pst;
              html += '<div' + (dstyle ? ' style="' + dstyle + '"' : '') + '>' + inner + '</div>';
              pos = le + 1;
            }
            tel.innerHTML = html;
          };
          if (!globalThis.__iupTextRuns) globalThis.__iupTextRuns = function (elem) {
            var s = '', tags = (elem && elem.__iupTags) || [];
            for (var k = 0; k < tags.length; k++) {
              var g = tags[k];
              s += iupU2C(elem.__iupText, g.s) + '\t' + iupU2C(elem.__iupText, g.e) + '\t' + (g.css || '') + '\t' + (g.pcss || '') + '\t' + (g.link != null ? g.link : -1) + '\n';
            }
            return s;
          };
          if (!globalThis.__iupTextOff) globalThis.__iupTextOff = function (elem, lin, col) {
            return iupLcToPos(elem.__iupText, lin, col);
          };
          tel.__iupReplace = function (a, b, str) {
            var t = tel.__iupText, n = str.length, cut = b - a, kept = [];
            tel.__iupText = t.slice(0, a) + str + t.slice(b);
            for (var k = 0; k < tel.__iupTags.length; k++) {
              var g = tel.__iupTags[k];
              var gs = g.s <= a ? g.s : (g.s >= b ? g.s - cut : a);
              var ge = g.e <= a ? g.e : (g.e >= b ? g.e - cut : a);
              if (ge > a || (ge === a && gs < a)) ge += n;
              if (gs > a || (gs === a && a > 0)) gs += n;
              if (ge > gs) { g.s = gs; g.e = ge; kept.push(g); }
            }
            tel.__iupTags = kept;
            tel.__iupRender();
            tel.setSelectionRange(a + n, a + n);
          };
          Object.defineProperty(tel, 'value', {
            get: function () { return tel.__iupText; },
            set: function (v) { tel.__iupText = v || ''; tel.__iupTags = []; tel.__iupSel = [0, 0]; tel.__iupRender(); },
            configurable: true
          });
          // the rendered lines map back to text offsets: one <div> per line, markers excluded, images by their text length
          var tlen = function (n) {
            if (n.nodeType === 3) return n.length;
            if (n.nodeType !== 1 || n.getAttribute('data-iupmarker')) return 0;
            if (n.tagName === 'IMG') return parseInt(n.getAttribute('data-iuplen')) || 1;
            var t = 0; for (var k = 0; k < n.childNodes.length; k++) t += tlen(n.childNodes[k]); return t;
          };
          var tlineStart = function (k) {
            var lines = tel.__iupText.split('\n'), o = 0;
            for (var j = 0; j < k && j < lines.length; j++) o += lines[j].length + 1;
            return o;
          };
          // without tags the text is a single text node, so offsets are direct
          var tplain = function () { return !tel.children.length; };
          tel.__iupDomToPos = function (node, off) {
            if (tplain()) return node === tel ? (off ? tel.__iupText.length : 0) : off;
            var line = node;
            while (line && line.parentNode !== tel) line = line.parentNode;
            if (!line) return node === tel ? tlineStart(off) : 0;
            var k = Array.prototype.indexOf.call(tel.children, line), base = tlineStart(k), acc = 0;
            var walk = function (n) {
              if (n === node) {
                if (n.nodeType === 3) { acc += off; return true; }
                for (var q = 0; q < off && q < n.childNodes.length; q++) acc += tlen(n.childNodes[q]);
                return true;
              }
              if (n.nodeType === 1 && n.getAttribute('data-iupmarker')) return n.contains(node);
              if (n.nodeType !== 1 || n.tagName === 'IMG' || !n.contains(node)) { acc += tlen(n); return false; }
              for (var q2 = 0; q2 < n.childNodes.length; q2++) if (walk(n.childNodes[q2])) return true;
              return false;
            };
            for (var q3 = 0; q3 < line.childNodes.length; q3++) if (walk(line.childNodes[q3])) break;
            return base + acc;
          };
          var tposToDom = function (pos) {
            if (tplain()) return tel.firstChild ? [tel.firstChild, pos] : [tel, 0];
            var lines = tel.__iupText.split('\n'), k = 0, o = 0;
            while (k < lines.length - 1 && pos > o + lines[k].length) { o += lines[k].length + 1; k++; }
            var line = tel.children[k], col = pos - o;
            if (!line) return [tel, tel.childNodes.length];
            var found = null;
            var walk = function (n) {
              if (found) return;
              if (n.nodeType === 3) { if (col <= n.length) found = [n, col]; else col -= n.length; return; }
              if (n.nodeType !== 1 || n.getAttribute('data-iupmarker')) return;
              if (n.tagName === 'IMG') { var il = tlen(n); if (col < il) found = [n.parentNode, Array.prototype.indexOf.call(n.parentNode.childNodes, n)]; else col -= il; return; }
              for (var q = 0; q < n.childNodes.length && !found; q++) walk(n.childNodes[q]);
            };
            walk(line);
            return found || [line, line.childNodes.length];
          };
          tel.__iupPosToDom = tposToDom;
          tel.__iupSel = [0, 0];
          var tdomSel = function () {
            var ds = document.getSelection();
            if (!ds || !ds.rangeCount || !tel.contains(ds.anchorNode)) return null;
            var r = ds.getRangeAt(0);
            return [tel.__iupDomToPos(r.startContainer, r.startOffset), tel.__iupDomToPos(r.endContainer, r.endOffset)];
          };
          Object.defineProperty(tel, 'selectionStart', { get: function () { var d = tdomSel(); return d ? d[0] : tel.__iupSel[0]; }, configurable: true });
          Object.defineProperty(tel, 'selectionEnd', { get: function () { var d = tdomSel(); return d ? d[1] : tel.__iupSel[1]; }, configurable: true });
          tel.setSelectionRange = function (a, b) {
            var n = tel.__iupText.length;
            a = Math.max(0, Math.min(a, n)); b = Math.max(a, Math.min(b, n));
            tel.__iupSel = [a, b];
            var ds = document.getSelection();
            if (!ds || !tel.isConnected) return;
            var ra = tposToDom(a), rb = tposToDom(b), rg = document.createRange();
            rg.setStart(ra[0], ra[1]); rg.setEnd(rb[0], rb[1]);
            ds.removeAllRanges(); ds.addRange(rg);
          };
        } else if (c.multiline) { tel = document.createElement('textarea'); tel.wrap = c.wordwrap ? 'soft' : 'off'; }
        else { tel = document.createElement('input'); tel.type = c.password ? 'password' : 'text'; }
        tel.style.position = 'absolute'; tel.style.boxSizing = 'border-box'; tel.style.margin = '0';
        // <input type=number> has no selection API, so a spin field is a text input with a stepper of our own
        if (c.spin) {
          var sp = document.createElement('div');
          sp.style.cssText = 'position:absolute;display:flex;flex-direction:column;width:16px;';
          var mkb = function (up) {
            var b = document.createElement('div');
            b.style.cssText = 'flex:1 1 0;display:flex;align-items:center;justify-content:center;' +
              'font-size:7px;line-height:1;cursor:default;user-select:none;' +
              'background:var(--iup-face);color:var(--iup-fg);border:1px solid var(--iup-bd);';
            b.textContent = up ? String.fromCharCode(0x25B2) : String.fromCharCode(0x25BC);
            b.__iupUp = up;
            return b;
          };
          sp.__iupUpBtn = mkb(1); sp.__iupDownBtn = mkb(0);
          sp.appendChild(sp.__iupUpBtn); sp.appendChild(sp.__iupDownBtn);
          sp.dataset.iupSpin = c.id;
          tel.__iupSpin = sp;
          tel.style.paddingRight = '18px';
        }
        els[c.id] = tel; tel.dataset.iupId = c.id;
      } break;
      case 'textaddtag': {
        if (el && el.__iupRender) {
          var tlines = el.__iupText.split('\n');
          var toff = function (lin, col) { return iupLcToPos(el.__iupText, lin, col); };
          var ts = toff(c.l1, c.c1), te = toff(c.l2, c.c2);
          if (te > el.__iupText.length) te = el.__iupText.length;
          if (te > ts) { el.__iupTags.push({ s: ts, e: te, css: c.css }); el.__iupRender(); }
        }
      } break;
      case 'textaddtagpos': {
        if (el && el.__iupRender) {
          var te2 = c.end; if (te2 > el.__iupText.length) te2 = el.__iupText.length;
          if (te2 > c.start && c.start >= 0) { el.__iupTags.push({ s: c.start, e: te2, css: c.css }); el.__iupRender(); }
        }
      } break;
      case 'textaddimagetag': {
        if (el && el.__iupRender) {
          var xim2 = globalThis.__iupImg && globalThis.__iupImg.map[c.imgId];
          if (xim2) {
            var is = globalThis.__iupTextOff(el, c.l1, c.c1), ie = globalThis.__iupTextOff(el, c.l2, c.c2);
            if (ie > el.__iupText.length) ie = el.__iupText.length;
            if (ie > is) { el.__iupTags.push({ s: is, e: ie, img: xim2.url, iw: c.w, ih: c.h }); el.__iupRender(); }
          }
        }
      } break;
      case 'textaddimagetagpos': {
        if (el && el.__iupRender) {
          var xim3 = globalThis.__iupImg && globalThis.__iupImg.map[c.imgId];
          if (xim3) {
            var ie2 = c.end; if (ie2 > el.__iupText.length) ie2 = el.__iupText.length;
            if (ie2 > c.start && c.start >= 0) { el.__iupTags.push({ s: c.start, e: ie2, img: xim3.url, iw: c.w, ih: c.h }); el.__iupRender(); }
          }
        }
      } break;
      case 'textaddalign': {
        if (el && el.__iupRender) {
          var as = globalThis.__iupTextOff(el, c.l1, c.c1), ae = globalThis.__iupTextOff(el, c.l2, c.c2);
          el.__iupTags.push({ s: as, e: ae, align: c.align }); el.__iupRender();
        }
      } break;
      case 'textaddalignpos': {
        if (el && el.__iupRender) { el.__iupTags.push({ s: c.start, e: c.end, align: c.align }); el.__iupRender(); }
      } break;
      case 'textaddpcss': {
        if (el && el.__iupRender) {
          var ps = globalThis.__iupTextOff(el, c.l1, c.c1), pe = globalThis.__iupTextOff(el, c.l2, c.c2);
          el.__iupTags.push({ s: ps, e: pe, pcss: c.pcss }); el.__iupRender();
        }
      } break;
      case 'textaddpcsspos': {
        if (el && el.__iupRender) { el.__iupTags.push({ s: c.start, e: c.end, pcss: c.pcss }); el.__iupRender(); }
      } break;
      case 'textaddnumbering': {
        if (el && el.__iupRender) {
          var us = globalThis.__iupTextOff(el, c.l1, c.c1), ue = globalThis.__iupTextOff(el, c.l2, c.c2);
          el.__iupTags.push({ s: us, e: ue, num: c.kind, nstyle: c.nstyle }); el.__iupRender();
        }
      } break;
      case 'textaddnumberingpos': {
        if (el && el.__iupRender) { el.__iupTags.push({ s: c.start, e: c.end, num: c.kind, nstyle: c.nstyle }); el.__iupRender(); }
      } break;
      case 'textaddlink': {
        if (el && el.__iupRender) {
          var ks = globalThis.__iupTextOff(el, c.l1, c.c1), ke = globalThis.__iupTextOff(el, c.l2, c.c2);
          el.__iupTags.push({ s: ks, e: ke, link: c.idx }); el.__iupRender();
        }
      } break;
      case 'textaddlinkpos': {
        if (el && el.__iupRender) { el.__iupTags.push({ s: c.start, e: c.end, link: c.idx }); el.__iupRender(); }
      } break;
      case 'textspinrange': {
        if (el) { el.__iupSpinMin = c.min; el.__iupSpinMax = c.max; el.__iupSpinInc = c.step < 1 ? 1 : c.step; }
      } break;
      case 'textspinpos': {
        if (el) el.__iupSpinPos = c.pos;
      } break;
      case 'textspinwire': {
        if (el && el.__iupSpin) {
          var sid = c.id;
          el.__iupSpinNoAuto = !!c.noauto; el.__iupSpinWrap = !!c.wrap;
          var step = function (up) {
            // SPINAUTO=YES keeps the counter in the text, so the step starts from what is shown
            var cur = el.__iupSpinNoAuto ? (el.__iupSpinPos || 0) : (parseInt(el.value, 10) || 0);
            var pos = cur + (up ? 1 : -1) * (el.__iupSpinInc || 1);
            if (el.__iupSpinWrap) {
              if (pos < el.__iupSpinMin) pos = el.__iupSpinMax;
              else if (pos > el.__iupSpinMax) pos = el.__iupSpinMin;
            }
            if (pos < el.__iupSpinMin) pos = el.__iupSpinMin;
            if (pos > el.__iupSpinMax) pos = el.__iupSpinMax;
            if (pos === cur) return;
            el.__iupSpinPos = pos;
            if (!el.__iupSpinNoAuto) el.value = String(pos);
            D('iupwasmDispatchSpin', sid, pos);
          };
          var wire = function (b) {
            b.addEventListener('mousedown', function (e) { e.preventDefault(); step(b.__iupUp); });
          };
          wire(el.__iupSpin.__iupUpBtn); wire(el.__iupSpin.__iupDownBtn);
          el.addEventListener('keydown', function (e) {
            if (e.key !== 'ArrowUp' && e.key !== 'ArrowDown') return;
            e.preventDefault(); step(e.key === 'ArrowUp');
          });
        }
      } break;
      case 'textsetvalue': {
        if (el) el.value = c.value;
      } break;
      case 'canfocus': {
        if (el) {
          var cf = [el].concat(Array.prototype.slice.call(el.querySelectorAll('input,select,textarea,button,[tabindex]')));
          for (var cfi = 0; cfi < cf.length; cfi++) {
            var cn = cf[cfi];
            if (c.can) { if (cn.__iupTabSaved !== undefined) { cn.tabIndex = cn.__iupTabSaved; delete cn.__iupTabSaved; } }
            else { if (cn.__iupTabSaved === undefined) cn.__iupTabSaved = cn.tabIndex; cn.tabIndex = -1; }
          }
        }
      } break;
      case 'texteditdone': {
        if (el && el.__iupVal) el = el.__iupVal;
        if (el && el.__iupRender && c.fix && el.__iupFmtUndo) {
          var fu = el.__iupFmtUndo;
          el.__iupText = fu.text; el.__iupTags = fu.tags;
          var fins = c.value.slice(fu.s, c.value.length - (fu.text.length - fu.e));
          if (c.value !== fu.text) el.__iupReplace(fu.s, fu.e, fins);
          else { el.__iupRender(); el.setSelectionRange(fu.s, fu.e); }
        }
        else if (el) {
          if (c.fix) {
            el.value = c.value;
            var tdc = iupC2U(c.value, c.caret);
            try { el.setSelectionRange(tdc, tdc); } catch (_) {}
          }
        }
        if (el) {
          if (el.__iupEditNext) el.__iupEditNext(); else el.__iupEditPending = 0;
        }
      } break;
      case 'textappend': {
        if (el) {
          if (el.__iupRender) {
            if (el.__iupText.length > 0) el.__iupText += '\n';
            el.__iupText += c.value; el.__iupRender();
            el.scrollTop = el.scrollHeight;
          } else {
            var n = c.multiline ? el.textLength : el.value.length;
            el.setRangeText((c.multiline && n > 0 ? '\n' : '') + c.value, n, n, 'end');
            if (!el.__iupScrollQueued) {
              el.__iupScrollQueued = true;
              requestAnimationFrame(function () { el.__iupScrollQueued = false; el.scrollTop = el.scrollHeight; });
            }
          }
        }
      } break;
      case 'textreadonly': {
        if (el) { if (el.__iupRender) el.contentEditable = c.ro ? 'false' : 'true'; else el.readOnly = !!c.ro; }
      } break;
      case 'textcleartags': {
        if (el && el.__iupRender) { el.__iupTags = []; el.__iupRender(); }
      } break;
      case 'textplaceholder': {
        if (el) el.placeholder = c.value;
      } break;
      case 'textmaxlen': {
        if (el) { if (c.n > 0) el.maxLength = c.n; else el.removeAttribute('maxlength'); }
      } break;
      case 'dateshowpicker': {
        if (el && el.showPicker) { try { el.showPicker(); } catch (e) {} }
      } break;
      case 'textsetcaret': {
        if (el && el.setSelectionRange) el.setSelectionRange(c.pos, c.pos);
      } break;
      case 'textsetselpos': {
        if (el && el.setSelectionRange) el.setSelectionRange(c.start, c.end);
      } break;
      case 'textinsert': {
        if (el) {
          var ins = el.selectionStart || 0, ine = el.selectionEnd || 0;
          el.value = el.value.slice(0, ins) + c.value + el.value.slice(ine);
          el.setSelectionRange(ins + c.value.length, ins + c.value.length);
        }
      } break;
      case 'textsetseltext': {
        if (el) {
          var sts = el.selectionStart || 0, ste = el.selectionEnd || 0;
          if (sts !== ste) {
            el.value = el.value.slice(0, sts) + c.value + el.value.slice(ste);
            el.setSelectionRange(sts + c.value.length, sts + c.value.length);
          }
        }
      } break;
      case 'texttabsize': {
        if (el) el.style.tabSize = c.n;
      } break;
      case 'textsetcaretlc': {
        if (el && el.setSelectionRange) { var clp = iupLcToPos(el.value, c.lin, c.col); el.setSelectionRange(clp, clp); }
      } break;
      case 'textsetsellc': {
        if (el && el.setSelectionRange) { var ss = iupLcToPos(el.value, c.l1, c.c1), se = iupLcToPos(el.value, c.l2, c.c2); el.setSelectionRange(ss, se); }
      } break;
      case 'textclipboard': {
        if (el) {
          el.focus();
          var act = c.action.toUpperCase();
          if (act === 'CLEAR') { var cs = el.selectionStart || 0, ce = el.selectionEnd || 0; el.value = el.value.slice(0, cs) + el.value.slice(ce); el.setSelectionRange(cs, cs); }
          else if (act === 'CUT' || act === 'COPY' || act === 'PASTE') { try { document.execCommand(act.toLowerCase()); } catch (e) {} }
        }
      } break;
      case 'textscrolltopos': {
        if (el) {
          var lh = parseFloat(getComputedStyle(el).lineHeight) || 16;
          var ln = el.value.slice(0, c.pos).split('\n').length - 1;
          el.scrollTop = ln * lh;
        }
      } break;
      case 'textscrolltop': {
        if (el && el.__iupPosToDom) {
          var td = el.__iupPosToDom(c.pos), trg = document.createRange();
          trg.setStart(td[0], td[1]); trg.collapse(true);
          var trc = trg.getClientRects()[0] || (td[0].nodeType === 1 ? td[0] : td[0].parentNode).getBoundingClientRect();
          el.scrollTop += trc.top - el.getBoundingClientRect().top - el.clientTop;
        } else if (el) {
          var tlh = parseFloat(getComputedStyle(el).lineHeight) || 16;
          el.scrollTop = (el.value.slice(0, c.pos).split('\n').length - 1) * tlh;
        }
      } break;
      case 'textpassword': {
        if (el && el.type !== undefined) el.type = c.on ? 'password' : 'text';
      } break;
      case 'textwire': {
        if (el) iupWireEdit(el, c.id, 'iupwasmDispatchTextEdit', function (te, tid) {
          var p = te.selectionStart || 0, lc = iupPosToLc(te.value, p).split(',');
          Dt('iupwasmDispatchTextCaret', ['number', 'number', 'number', 'number'], [tid, +lc[0], +lc[1], iupU2C(te.value, p)]);
        });
      } break;
      case 'textfilter': {
        if (el) el.__iupFilter = c.mode ? c.mode.toUpperCase() : '';
      } break;
      case 'textoverwrite': {
        if (el) el.__iupOverwrite = !!c.on;
      } break;
      case 'textscrollto': {
        if (el) {
          var tsl = parseFloat(getComputedStyle(el).lineHeight) || 16;
          el.scrollTop = (c.lin - 1) * tsl;
        }
      } break;
      case 'createvlist': {
        var vw = document.createElement('div');
        vw.style.position = 'absolute'; vw.style.boxSizing = 'border-box'; vw.style.overflow = 'auto';
        vw.style.border = '1px solid var(--iup-bd)'; vw.style.background = 'var(--iup-txtbg)'; vw.style.height = '100px';
        var vinner = document.createElement('div'); vinner.style.position = 'relative'; vinner.style.overflow = 'hidden';
        vw.appendChild(vinner);
        vw.__iupVInner = vinner; vw.__iupV = { count: 0, rowH: 0, off: 0, s: 0 }; vsGeom(vw.__iupV);
        vw.__iupVMap = {}; vw.__iupVPool = []; vw.__iupVAll = []; vw.__iupVWin = [1, 0]; vw.__iupVGen = 0; vw.__iupVBusy = false; vw.__iupVPosOff = 0;
        vw.__iupVRanges = []; vw.__iupVFocus = 0; vw.__iupFitImage = true;
        vw.tabIndex = 0; vw.style.outline = 'none'; vw.__iupCellNav = 1; vw.style.userSelect = 'none';
        vw.addEventListener('focus', function () { vlistPaintAll(vw); });
        vw.addEventListener('blur', function () { vlistPaintAll(vw); });
        els[c.id] = vw; vw.dataset.iupId = c.id;
      } break;
      case 'vlistinit': {
        if (el) {
          el.__iupV.rowH = c.itemH;
          el.addEventListener('scroll', function () { vlistUpdate(el); });
          vsWatchBar(el);
          if (typeof ResizeObserver !== 'undefined') new ResizeObserver(function () { vlistUpdate(el); }).observe(el);
        }
      } break;
      case 'vlistcount': {
        if (el) {
          var vcV = el.__iupV, vcv = vcV.s + vcV.off;
          vcV.count = c.count; vsGeom(vcV); el.__iupVInner.style.height = vcV.h + 'px';
          vsTo(vcV, el, vcv, el.clientHeight);
          el.__iupVGen++;
          for (var vck in el.__iupVMap) { el.__iupVMap[vck].style.display = 'none'; el.__iupVPool.push(el.__iupVMap[vck]); }
          el.__iupVMap = {};
          vlistUpdate(el);
        }
      } break;
      case 'vlistfit': {
        if (el) { el.__iupFitImage = !!c.fit; var vfr = el.__iupVAll; for (var i = 0; i < vfr.length; i++) vfr[i].__iupImg.style.height = c.fit ? ((el.__iupV.rowH - 4) + 'px') : ''; }
      } break;
      case 'vlistrows': {
        if (el) {
          el.__iupVBusy = false;
          if (c.gen === el.__iupVGen) {
            var vrV = el.__iupV, vrmap = el.__iupVMap, vrwin = el.__iupVWin;
            for (var i = 0; i < c.texts.length; i++) {
              var vrpos = c.from + i;
              if (vrpos < vrwin[0] || vrpos > vrwin[1] || vrmap[vrpos]) continue;
              var vrd = el.__iupVPool.pop() || vlistNewRow(el);
              vrd.__iupPos = vrpos; vrd.style.top = ((vrpos - 1) * vrV.rowH - vrV.off) + 'px'; vrd.__iupSpan.textContent = c.texts[i];
              var vrim = c.imgs[i] ? (globalThis.__iupImg && globalThis.__iupImg.map[c.imgs[i]]) : null;
              if (vrim) { if (vrd.__iupImgId !== c.imgs[i]) { vrd.__iupImg.src = vrim.url; vrd.__iupImg.width = vrim.w; vrd.__iupImg.height = vrim.h; } vrd.__iupImg.style.display = ''; } else vrd.__iupImg.style.display = 'none';
              vrd.__iupImgId = vrim ? c.imgs[i] : 0;
              vlistPaint(el, vrd);
              vrd.style.display = 'flex'; vrmap[vrpos] = vrd;
            }
          }
          if (c.gen !== el.__iupVGen || c.texts.length) vlistUpdate(el, true);
        }
      } break;
      case 'vlistmarks': {
        if (el) {
          el.__iupVRanges = c.ranges; el.__iupVFocus = c.focus;
          var vmV = el.__iupV;
          if (c.show && c.focus > 0 && vmV.rowH) {
            var vmy = (c.focus - 1) * vmV.rowH, vmv = vmV.s + vmV.off, vmh = el.clientHeight;
            if (vmy < vmv) vsTo(vmV, el, vmy, vmh); else if (vmy + vmV.rowH > vmv + vmh) vsTo(vmV, el, vmy + vmV.rowH - vmh, vmh);
            vlistUpdate(el);
          }
          vlistPaintAll(el);
        }
      } break;
      case 'vlistrowh': {
        if (el) {
          var vhV = el.__iupV, vhtop = vhV.rowH ? (vhV.s + vhV.off) / vhV.rowH : 0, vhall = el.__iupVAll;
          vhV.rowH = c.itemH; vsGeom(vhV); el.__iupVInner.style.height = vhV.h + 'px';
          for (var i = 0; i < vhall.length; i++) { vhall[i].style.height = c.itemH + 'px'; if (el.__iupFitImage) vhall[i].__iupImg.style.height = (c.itemH - 4) + 'px'; }
          for (var vhk in el.__iupVMap) { el.__iupVMap[vhk].style.display = 'none'; el.__iupVPool.push(el.__iupVMap[vhk]); }
          el.__iupVMap = {}; el.__iupVGen++;
          vsTo(vhV, el, vhtop * vhV.rowH, el.clientHeight);
          vlistUpdate(el);
        }
      } break;
      case 'createlist': {
        var lwrap = document.createElement('div');
        lwrap.style.position = 'absolute'; lwrap.style.boxSizing = 'border-box';
        lwrap.style.display = 'flex'; lwrap.style.flexDirection = 'column';
        var lval, lopts;
        if (c.dropdown && c.editbox) {
          var linput = document.createElement('input');
          var ldl = document.createElement('datalist');
          lwrap.style.flexDirection = 'row'; lwrap.style.border = '1px solid var(--iup-bd)'; lwrap.style.background = 'var(--iup-txtbg)';
          linput.style.flex = '1'; linput.style.minWidth = '0'; linput.style.border = 'none'; linput.style.outline = 'none'; linput.style.background = 'transparent';
          var lbtn = document.createElement('div');
          lbtn.style.cssText = 'width:20px;flex:0 0 20px;display:flex;align-items:center;justify-content:center;cursor:default;';
          var lchev = document.createElement('span');  // CSS chevron, to match the native <select> arrow
          lchev.style.cssText = 'display:block;width:7px;height:7px;margin-top:-3px;border-right:1.5px solid var(--iup-bd-dark);border-bottom:1.5px solid var(--iup-bd-dark);transform:rotate(45deg);';
          lbtn.appendChild(lchev);
          var lpop = document.createElement('div');
          lpop.style.cssText = 'position:fixed;display:none;background:var(--iup-txtbg);border:1px solid var(--iup-bd);max-height:160px;overflow:auto;z-index:3000;box-shadow:0 2px 6px rgba(0,0,0,0.2);';
          document.body.appendChild(lpop);
          lwrap.__iupOpenPop = function (show) {
            if (!show) { lpop.style.display = 'none'; return; }
            lpop.innerHTML = '';
            for (var i = 0; i < ldl.options.length; i++) {
              var item = document.createElement('div');
              item.textContent = ldl.options[i].value;
              item.style.cssText = 'padding:2px 8px;cursor:default;white-space:nowrap;';
              item.addEventListener('mouseenter', function () { this.style.background = 'var(--iup-accent-bg)'; });
              item.addEventListener('mouseleave', function () { this.style.background = ''; });
              item.addEventListener('mousedown', function (ev) {
                linput.value = this.textContent; lpop.style.display = 'none';
                linput.dispatchEvent(new Event('input', { bubbles: true })); ev.preventDefault();
              });
              lpop.appendChild(item);
            }
            var lr = lwrap.getBoundingClientRect();
            lpop.style.left = lr.left + 'px'; lpop.style.top = lr.bottom + 'px';
            // DROPEXPAND=NO pins the popup to the control width; YES lets it grow to content
            if (lwrap.__iupDropExpand === false) { lpop.style.width = lr.width + 'px'; lpop.style.minWidth = ''; }
            else { lpop.style.minWidth = lr.width + 'px'; lpop.style.width = ''; }
            lpop.style.display = 'block';
          };
          lbtn.addEventListener('mousedown', function (e) {
            e.preventDefault();
            lwrap.__iupOpenPop(lpop.style.display !== 'block');
          });
          document.addEventListener('mousedown', function (e) { if (!lbtn.contains(e.target) && !lpop.contains(e.target)) lpop.style.display = 'none'; });
          lwrap.appendChild(linput); lwrap.appendChild(ldl); lwrap.appendChild(lbtn);
          lwrap.__iupPop = lpop; lval = linput; lopts = ldl;
        } else if (c.editbox) {
          var linput2 = document.createElement('input');
          var lsel2 = document.createElement('select');
          lsel2.size = c.size > 1 ? c.size : 5;
          linput2.style.width = '100%'; linput2.style.boxSizing = 'border-box';
          lsel2.style.flex = '1'; lsel2.style.width = '100%'; lsel2.style.boxSizing = 'border-box';
          lwrap.appendChild(linput2); lwrap.appendChild(lsel2);
          lval = linput2; lopts = lsel2;
        } else {
          var lsel = document.createElement('select');
          if (!c.dropdown) lsel.size = c.size > 1 ? c.size : 5;
          if (c.multiple) lsel.multiple = true;
          lsel.style.flex = '1'; lsel.style.width = '100%'; lsel.style.boxSizing = 'border-box';
          lwrap.appendChild(lsel);
          lval = lsel; lopts = lsel;
        }
        lwrap.__iupVal = lval; lwrap.__iupOpts = lopts;
        els[c.id] = lwrap; lwrap.dataset.iupId = c.id;
      } break;
      case 'listappend': {
        if (el) { var lo = document.createElement('option'); lo.text = c.text; if (el.__iupSpacing) { lo.style.paddingTop = el.__iupSpacing + 'px'; lo.style.paddingBottom = el.__iupSpacing + 'px'; } el.__iupOpts.appendChild(lo); }
      } break;
      case 'listinsert': {
        if (el) { var lo2 = document.createElement('option'); lo2.text = c.text; if (el.__iupSpacing) { lo2.style.paddingTop = el.__iupSpacing + 'px'; lo2.style.paddingBottom = el.__iupSpacing + 'px'; } var lop = el.__iupOpts; if (c.pos >= 0 && c.pos < lop.children.length) lop.insertBefore(lo2, lop.children[c.pos]); else lop.appendChild(lo2); }
      } break;
      case 'listitemimage': {
        if (el && el.__iupOpts) {
          var lopt = el.__iupOpts.children[c.pos];
          if (lopt) {
            var liim = c.imgId ? (globalThis.__iupImg && globalThis.__iupImg.map[c.imgId]) : null;
            if (liim) {
              var liw = c.w > 0 ? c.w : liim.w, lih = c.h > 0 ? c.h : liim.h;
              lopt.style.backgroundImage = 'url(' + liim.url + ')';
              lopt.style.backgroundRepeat = 'no-repeat'; lopt.style.backgroundPosition = '2px center';
              lopt.style.backgroundSize = liw + 'px ' + lih + 'px';
              lopt.style.paddingLeft = (liw + 6) + 'px'; lopt.__iupImgId = c.imgId;
            } else { lopt.style.backgroundImage = ''; lopt.style.paddingLeft = ''; lopt.__iupImgId = 0; }
          }
        }
      } break;
      case 'listtopitem': {
        if (el && el.__iupOpts) { var lti = el.__iupOpts.children[c.pos]; if (lti) el.__iupOpts.scrollTop = lti.offsetTop; }
      } break;
      case 'vlistsettop': {
        if (el) { vsTo(el.__iupV, el, (c.pos - 1) * el.__iupV.rowH, el.clientHeight); vlistUpdate(el); }
      } break;
      case 'listspacing': {
        if (el && el.__iupOpts) {
          el.__iupSpacing = c.s; var lspo = el.__iupOpts.children;
          for (var i = 0; i < lspo.length; i++) {
            lspo[i].style.paddingTop = c.s + 'px'; lspo[i].style.paddingBottom = c.s + 'px';
            if (!lspo[i].__iupImgId) { lspo[i].style.paddingLeft = c.s + 'px'; lspo[i].style.paddingRight = c.s + 'px'; }
          }
        }
      } break;
      case 'listpadding': {
        if (el && el.__iupVal) el.__iupVal.style.padding = c.v + 'px ' + c.h + 'px';
      } break;
      case 'listshowdropdown': {
        if (el && el.__iupOpenPop) el.__iupOpenPop(!!c.on);
      } break;
      case 'listdropexpand': {
        if (el) el.__iupDropExpand = !!c.on;
      } break;
      case 'listdragdrop':
      case 'listdndsrc':
      case 'listdndtgt': {
        var lds = el && el.__iupOpts;
        if (lds && lds.tagName === 'SELECT') {
          var LM = globalThis.__iupListDnd;
          if (!LM) {
            LM = globalThis.__iupListDnd = { src: null };
            LM.hit = function (sel, y) { for (var i = 0; i < sel.options.length; i++) if (y <= sel.options[i].getBoundingClientRect().bottom) return i; return -1; };
            window.addEventListener('mousemove', function (e) { if (LM.src && (e.buttons & 1)) LM.src.moved = true; });
            window.addEventListener('mouseup', function (e) {
              var s = LM.src; LM.src = null;
              if (!s || !s.moved) return;
              var tn = document.elementFromPoint(e.clientX, e.clientY);
              var tsel = tn && tn.closest ? tn.closest('select') : null;
              if (!tsel || tsel.__iupListId == null) return;
              if (tsel === s.sel) { if (s.reorder) { var to = LM.hit(tsel, e.clientY); if (to !== s.from) D('iupwasmListReorder', s.id, s.from, to); } }
              else if (tsel.__iupLDrop && s.dnd) { var tr = tsel.getBoundingClientRect(); D('iupwasmDndTransfer', s.id, tsel.__iupListId, s.fromY, 0, Math.round(e.clientY - tr.top)); }
            });
          }
          lds.__iupListId = c.id;
          if (c.op === 'listdragdrop') lds.__iupLReorder = 1;
          if (c.op === 'listdndsrc') lds.__iupLDnd = !!c.on;
          if (c.op === 'listdndtgt') lds.__iupLDrop = !!c.on;
          if ((c.op === 'listdragdrop' || c.op === 'listdndsrc') && !lds.__iupLSrcWired) {
            lds.__iupLSrcWired = 1; var lsid = c.id;
            lds.addEventListener('mousedown', function (e) {
              var r = lds.getBoundingClientRect();
              LM.src = { sel: lds, id: lsid, from: LM.hit(lds, e.clientY), fromY: Math.round(e.clientY - r.top), moved: false, reorder: !!lds.__iupLReorder, dnd: !!lds.__iupLDnd };
            });
          }
        }
      } break;
      case 'listremove': {
        if (el) { var lop2 = el.__iupOpts; if (c.pos >= 0 && c.pos < lop2.children.length) lop2.removeChild(lop2.children[c.pos]); }
      } break;
      case 'listremoveall': {
        if (el) { var lop3 = el.__iupOpts; while (lop3.firstChild) lop3.removeChild(lop3.firstChild); }
      } break;
      case 'listselindex': {
        if (el && el.__iupOpts.selectedIndex !== undefined) el.__iupOpts.selectedIndex = c.idx;
      } break;
      case 'listsetmulti': {
        if (el) { var ls = c.str, lmo = el.__iupOpts.options; for (var i = 0; i < lmo.length; i++) lmo[i].selected = (ls.charAt(i) === '+'); el.__iupOpts.__iupPrev = Array.prototype.map.call(lmo, function (o) { return o.selected ? 1 : 0; }); }
      } break;
      case 'listsettext': {
        if (el) el.__iupVal.value = c.str;
      } break;
      case 'listeditreadonly': {
        if (el && el.__iupVal) el.__iupVal.readOnly = !!c.ro;
      } break;
      case 'listeditplaceholder': {
        if (el && el.__iupVal) el.__iupVal.placeholder = c.value;
      } break;
      case 'listeditmaxlen': {
        if (el && el.__iupVal) { if (c.n > 0) el.__iupVal.maxLength = c.n; else el.__iupVal.removeAttribute('maxlength'); }
      } break;
      case 'listeditappend': {
        if (el && el.__iupVal) el.__iupVal.value += c.value;
      } break;
      case 'listeditinsert': {
        if (el && el.__iupVal) { var liv = el.__iupVal, lis = liv.selectionStart || 0, lie = liv.selectionEnd || 0; liv.value = liv.value.slice(0, lis) + c.value + liv.value.slice(lie); liv.setSelectionRange(lis + c.value.length, lis + c.value.length); }
      } break;
      case 'listeditclipboard': {
        if (el && el.__iupVal) {
          var lcv = el.__iupVal; lcv.focus(); var la = c.action.toUpperCase();
          if (la === 'CLEAR') { var lcs = lcv.selectionStart || 0, lce = lcv.selectionEnd || 0; lcv.value = lcv.value.slice(0, lcs) + lcv.value.slice(lce); lcv.setSelectionRange(lcs, lcs); }
          else { try { document.execCommand(la === 'CUT' ? 'cut' : la === 'PASTE' ? 'paste' : 'copy'); } catch (e) {} }
        }
      } break;
      case 'listeditcaret': {
        if (el && el.__iupVal && el.__iupVal.setSelectionRange) { var lcp = iupC2U(el.__iupVal.value, c.pos); el.__iupVal.setSelectionRange(lcp, lcp); }
      } break;
      case 'listeditselpos': {
        if (el && el.__iupVal && el.__iupVal.setSelectionRange) el.__iupVal.setSelectionRange(iupC2U(el.__iupVal.value, c.s), iupC2U(el.__iupVal.value, c.e));
      } break;
      case 'listeditsetseltext': {
        if (el && el.__iupVal) {
          var lsv = el.__iupVal, lss = lsv.selectionStart || 0, lse = lsv.selectionEnd || 0;
          if (lss !== lse) {
            lsv.value = lsv.value.slice(0, lss) + c.value + lsv.value.slice(lse);
            lsv.setSelectionRange(lss + c.value.length, lss + c.value.length);
          }
        }
      } break;
      case 'listwire': {
        if (el) {
          var lid = c.id, lwval = el.__iupVal, lwopts = el.__iupOpts;
          if (c.dropdown) lwval.addEventListener('mousedown', function () { D('iupwasmDispatchListDropdown', lid, 1); });
          if (c.editbox) {
            iupWireEdit(lwval, lid, 'iupwasmDispatchListEdit', function (te, tid) {
              Dt('iupwasmDispatchListCaret', ['number', 'number'], [tid, iupU2C(te.value, te.selectionStart || 0)]);
            });
          }
          if (lwopts.tagName === 'SELECT') {
            lwopts.addEventListener('change', function () {
              var lseq = globalThis.__iupKeyPend || 0; globalThis.__iupKeyPend = 0;
              if (c.multiple) {
                var sel = '';
                for (var i = 0; i < lwopts.options.length; i++) sel += lwopts.options[i].selected ? '+' : '-';
                Dt('iupwasmDispatchListMulti', ['number', 'string', 'number'], [lid, sel, lseq]);
              } else {
                var lidx = lwopts.selectedIndex;
                if (lidx >= 0) Dt('iupwasmDispatchListAction', ['number', 'number', 'number', 'string', 'number'], [lid, lidx + 1, 1, lwopts.options[lidx].text, lseq]);
              }
              D('iupwasmDispatchValueChanged', lid);
            });
            lwopts.addEventListener('dblclick', function () {
              var lidx2 = lwopts.selectedIndex;
              if (lidx2 >= 0) Dt('iupwasmDispatchListDblclick', ['number', 'number', 'string'], [lid, lidx2 + 1, lwopts.options[lidx2].text]);
            });
          }
        }
      } break;
      case 'tablecreate': {
        var twr = document.createElement('div');
        twr.style.position = 'absolute'; twr.style.boxSizing = 'border-box'; twr.style.overflow = 'auto';
        twr.style.border = '1px solid var(--iup-bd)'; twr.style.background = 'var(--iup-txtbg)';
        twr.tabIndex = 0; twr.style.outline = 'none'; twr.__iupCellNav = 1;
        var ttable = document.createElement('table'); ttable.style.borderCollapse = 'separate'; ttable.style.borderSpacing = '0'; ttable.style.width = '100%'; ttable.style.userSelect = 'none';
        var tthead = document.createElement('thead'); var thr = document.createElement('tr'); tthead.appendChild(thr);
        var ttbody = document.createElement('tbody'); ttable.appendChild(tthead); ttable.appendChild(ttbody); twr.appendChild(ttable);
        twr.__iupHead = thr; twr.__iupBody = ttbody; twr.__iupGrid = 1;
        twr.__iupRowOf = function (lin) { return ttbody.children[lin - 1] || null; };
        els[c.id] = twr; twr.dataset.iupId = c.id;
        var tcid = c.id;
        twr.__iupRowAt = function (lin, rowH) {
          var tr = ttbody.children[lin - 1]; return tr ? [tr.offsetTop, tr.offsetHeight] : null;
        };
        twr.__iupColAt = function (col) { var th = thr.children[col - 1]; return th ? [th.offsetLeft, th.offsetWidth] : null; };
        twr.__iupOrigin = function (rowH) {
          var lin = 1, col = 1, ths = thr.children, i;
          if (twr.__iupVirtual) lin = twr.__iupV.rowH ? Math.floor((twr.__iupV.s + twr.__iupV.off) / twr.__iupV.rowH) + 1 : 1;
          else {
            var rows = ttbody.children, top = twr.scrollTop + tthead.offsetHeight, lo = 0, hi = rows.length - 1;
            while (lo < hi) { var mid = (lo + hi) >> 1, r = rows[mid]; if (r.offsetTop + r.offsetHeight > top) hi = mid; else lo = mid + 1; }
            lin = lo + 1;
          }
          col = ths.length;
          for (i = 0; i < ths.length; i++) if (ths[i].offsetLeft + ths[i].offsetWidth > twr.scrollLeft) { col = i + 1; break; }
          return [lin, col];
        };
        twr.__iupPage = function (rowH) {
          var rh = twr.__iupVirtual ? twr.__iupV.rowH : (ttbody.children.length ? ttbody.children[0].offsetHeight : rowH);
          return rh > 0 ? Math.max(1, Math.floor((twr.clientHeight - tthead.offsetHeight) / rh)) : 1;
        };
        twr.__iupShow = function (lin, col, rowH, origin) {
          var headH = tthead.offsetHeight, x = twr.scrollLeft, y = twr.scrollTop;
          var cg = col ? twr.__iupColAt(col) : null;
          if (twr.__iupVirtual) {
            var V = twr.__iupV, vvh = twr.clientHeight - headH, vy = V.s + V.off, ry = (lin - 1) * V.rowH;
            if (cg) { if (origin || cg[0] < x) x = cg[0]; else if (cg[0] + cg[1] > x + twr.clientWidth) x = Math.min(cg[0], cg[0] + cg[1] - twr.clientWidth); }
            if (lin) { if (origin || ry < vy) vy = ry; else if (ry + V.rowH > vy + vvh) vy = ry + V.rowH - vvh; vsTo(V, twr, vy, vvh); }
            twr.scrollLeft = x; tableVUpdate(twr);
            return;
          }
          var r = lin ? twr.__iupRowAt(lin, rowH) : null;
          if (origin) { if (r) y = r[0] - headH; if (cg) x = cg[0]; }
          else {
            if (r) { if (r[0] - headH < y) y = r[0] - headH; else if (r[0] + r[1] > y + twr.clientHeight) y = r[0] + r[1] - twr.clientHeight; }
            if (cg) { if (cg[0] < x) x = cg[0]; else if (cg[0] + cg[1] > x + twr.clientWidth) x = Math.min(cg[0], cg[0] + cg[1] - twr.clientWidth); }
          }
          twr.scrollTop = y; twr.scrollLeft = x;
        };
        var tscrollpending = false;
        twr.addEventListener('scroll', function () {
          if (tscrollpending) return; tscrollpending = true;
          requestAnimationFrame(function () {
            tscrollpending = false;
            var o = twr.__iupOrigin(0);
            if (o[0] !== twr.__iupOriginLin || o[1] !== twr.__iupOriginCol) { twr.__iupOriginLin = o[0]; twr.__iupOriginCol = o[1]; D('iupwasmTableScrolled', tcid, o[0], o[1]); }
          });
        });
        if (typeof ResizeObserver !== 'undefined') new ResizeObserver(function () { if (twr.clientHeight > 0) D('iupwasmTableResized', tcid); }).observe(twr);
        ttable.addEventListener('click', function (e) {
          var th = e.target.closest('th'); if (th && th.dataset.col) { D('iupwasmTableHeaderClick', tcid, +th.dataset.col); return; }
          var td = e.target.closest('td'); if (!td || td.dataset.lin === undefined) return;
          D('iupwasmTableCellClick', tcid, +td.dataset.lin, +td.dataset.col, mmods(e));
        });
        ttable.addEventListener('mousedown', function (e) {
          var td = e.target.closest('td'); if (e.button !== 0 || !td || td.dataset.lin === undefined) return;
          D('iupwasmTableCellPress', tcid, +td.dataset.lin, +td.dataset.col, mmods(e), e.detail === 2 ? 1 : 0);
        });
        ttable.addEventListener('mousemove', function (e) {
          var td = e.target.closest('td'); if (!(e.buttons & 1) || !td || td.dataset.lin === undefined) return;
          D('iupwasmTableCellDrag', tcid, +td.dataset.lin, +td.dataset.col);
        });
        ttable.addEventListener('contextmenu', function (e) {
          var td = e.target.closest('td'); if (!td || td.dataset.lin === undefined) return;
          e.preventDefault();
          D('iupwasmTableRightClick', tcid, +td.dataset.lin, +td.dataset.col, mmods(e) | 32);
        });
        // EDITBEGIN_CB can veto, so the model opens the editor through 'tableeditopen'
        ttable.addEventListener('dblclick', function (e) {
          var td = e.target.closest('td'); if (!td || td.__iupEditing) return;
          D('iupwasmTableCellDblClick', tcid, +td.dataset.lin, +td.dataset.col);
        });
      } break;
      case 'tablefeatures': {
        if (el) { el.__iupReorder = !!c.reorder; el.__iupResize = !!c.resize; el.__iupRowDnd = !!c.dragdrop; }
      } break;
      case 'tablegrid': {
        if (el) { el.__iupGrid = c.show; var tgc = el.querySelectorAll('td[data-lin], th'); for (var i = 0; i < tgc.length; i++) tableCellGrid(tgc[i], c.show); }
      } break;
      case 'tablebuild': {
        if (el) {
          var tbh = el.__iupHead, tbb = el.__iupBody, tbg = el.__iupGrid;
          if (el.__iupVColsFixed) tableVColWidths(el, false);
          var tbstyle = function (cell, header) {
            cell.style.padding = '2px 6px'; tableCellGrid(cell, tbg); cell.style.whiteSpace = 'nowrap';
            if (header) { cell.style.background = 'var(--iup-bg)'; cell.style.textAlign = 'left'; cell.style.position = 'sticky'; cell.style.top = '0'; }
          };
          while (tbh.children.length > c.numcol) tbh.removeChild(tbh.lastChild);
          while (tbh.children.length < c.numcol) {
            var tbth = document.createElement('th'); tbstyle(tbth, true); tbth.dataset.col = tbh.children.length + 1; tbh.appendChild(tbth);
            var tbts = document.createElement('span'); tbth.appendChild(tbts); tbth.__iupTitleSpan = tbts;
            if (el.__iupReorder) {
              tbth.draggable = true;
              tbth.addEventListener('dragstart', function (e) { el.__iupDragCol = +this.dataset.col; if (e.dataTransfer) e.dataTransfer.effectAllowed = 'move'; });
              tbth.addEventListener('dragover', function (e) { e.preventDefault(); });
              tbth.addEventListener('drop', function (e) {
                e.preventDefault(); var from = el.__iupDragCol, to = +this.dataset.col;
                if (from && to && from !== to) D('iupwasmTableReorder', c.id, from, to);
              });
            }
            if (el.__iupResize) {
              var trh = document.createElement('div');
              trh.style.cssText = 'position:absolute;right:0;top:0;width:5px;height:100%;cursor:col-resize;user-select:none;';
              trh.draggable = false;
              (function (th2) {
                trh.addEventListener('mousedown', function (e) {
                  e.preventDefault(); e.stopPropagation();
                  var sx = e.clientX, sw = th2.offsetWidth;
                  var mv = function (ev) { th2.__iupVAutoW = false; th2.style.width = Math.max(20, sw + (ev.clientX - sx)) + 'px'; tableVSyncWidth(el); };
                  var up = function () { document.removeEventListener('mousemove', mv); document.removeEventListener('mouseup', up); };
                  document.addEventListener('mousemove', mv); document.addEventListener('mouseup', up);
                });
              })(tbth);
              tbth.appendChild(trh);
            }
          }
          while (!el.__iupVirtual && tbb.children.length > c.numlin) tbb.removeChild(tbb.lastChild);
          for (var l = 0; l < c.numlin; l++) {
            var tbtr = tbb.children[l];
            if (!tbtr) {
              tbtr = document.createElement('tr'); tbb.appendChild(tbtr);
              if (el.__iupRowDnd) {
                tbtr.draggable = true;
                tbtr.addEventListener('dragstart', function (e) { el.__iupDragRow = tableRowLineOf(el, this); if (e.dataTransfer) e.dataTransfer.effectAllowed = 'move'; });
                tbtr.addEventListener('dragover', function (e) {
                  if (!el.__iupDragRow) return;
                  e.preventDefault();
                  var r = this.getBoundingClientRect();
                  var above = e.clientY < r.top + r.height / 2;
                  tableClearRowDrop(el);
                  this.style.boxShadow = above ? 'inset 0 2px 0 0 #3584e4' : 'inset 0 -2px 0 0 #3584e4';
                  el.__iupDropRow = this;
                });
                tbtr.addEventListener('drop', function (e) {
                  e.preventDefault();
                  var from = el.__iupDragRow; el.__iupDragRow = 0;
                  var r = this.getBoundingClientRect();
                  var line = tableRowLineOf(el, this);
                  var before = (e.clientY < r.top + r.height / 2) ? line : line + 1;
                  tableClearRowDrop(el);
                  if (from) D('iupwasmTableRowDragDrop', c.id, from, before);
                });
                tbtr.addEventListener('dragend', function () { el.__iupDragRow = 0; tableClearRowDrop(el); });
              }
            }
            while (tbtr.children.length > c.numcol) tbtr.removeChild(tbtr.lastChild);
            while (tbtr.children.length < c.numcol) { var tbtd = document.createElement('td'); tbstyle(tbtd, false); tbtd.dataset.lin = l + 1; tbtd.dataset.col = tbtr.children.length + 1; tbtd.__iupText = ''; tbtr.appendChild(tbtd); }
          }
        }
      } break;
      case 'tablereordercols': {
        if (el) tableReorderCols(el, c.from, c.to);
      } break;
      case 'tableeditopen': {
        if (el) {
          var etr = tableRow(el, c.lin);
          var etd = etr ? etr.children[c.col - 1] : null;
          if (etd && !etd.__iupEditing) {
            var etid = c.id, elin = c.lin, ecol = c.col;
            var inp = document.createElement('input');
            inp.value = c.text; inp.style.width = '100%'; inp.style.boxSizing = 'border-box'; inp.style.font = 'inherit'; inp.style.userSelect = 'text';
            etd.__iupEditing = true; etd.textContent = ''; etd.appendChild(inp); el.__iupEditInp = inp; inp.focus(); inp.select();
            var endEdit = function (ap) {
              if (!etd.__iupEditing) return;
              if (inp.__iupPending) { inp.__iupEndAfter = ap; return; }
              etd.__iupEditing = false; if (el.__iupEditInp === inp) el.__iupEditInp = null;
              Dt('iupwasmTableEditEnd', ['number', 'number', 'number', 'string', 'number'], [etid, elin, ecol, inp.value, ap]);
            };
            inp.__iupLast = inp.value; inp.__iupQ = []; inp.__iupPending = 0;
            var checkEdit = function () {
              inp.__iupPending = 1;
              Dt('iupwasmTableEditChange', ['number', 'number', 'number', 'string'], [etid, elin, ecol, inp.value]);
            };
            inp.__iupDone = function (ok) {
              if (ok) inp.__iupLast = inp.value;
              else {
                var rp = inp.selectionStart || 0, radd = inp.value.length - inp.__iupLast.length;
                if (radd > 0) rp -= radd;
                inp.value = inp.__iupLast;
                try { inp.setSelectionRange(Math.max(rp, 0), Math.max(rp, 0)); } catch (_) {}
              }
              inp.__iupPending = 0;
              while (inp.__iupQ.length) {
                var it = inp.__iupQ.shift(), v = inp.value, s = inp.selectionStart || 0, en = inp.selectionEnd || 0, cp;
                if (it.ins !== null) { v = v.slice(0, s) + it.ins + v.slice(en); cp = s + it.ins.length; }
                else if (it.del) { var dr = iupDeleteRange(v, s, en, it.del); if (!dr) continue; v = v.slice(0, dr.ds) + v.slice(dr.de); cp = dr.ds; }
                else {
                  if (s === en) { if (it.rd < 0) { if (s === 0) continue; s--; } else { if (s >= v.length) continue; en = s + 1; } }
                  v = v.slice(0, s) + v.slice(en); cp = s;
                }
                inp.value = v;
                try { inp.setSelectionRange(cp, cp); } catch (_) {}
                if (v !== inp.__iupLast) { checkEdit(); return; }
              }
              if (inp.__iupEndAfter !== undefined) { var ea = inp.__iupEndAfter; inp.__iupEndAfter = undefined; endEdit(ea); }
            };
            inp.addEventListener('beforeinput', function (e) {
              if (e.isComposing || !inp.__iupPending) return;
              var t = e.inputType, it = { ins: null, rd: 0, del: null };
              if (t === 'insertText' || t === 'insertFromPaste' || t === 'insertFromDrop' || t === 'insertReplacementText') {
                it.ins = (e.data != null) ? e.data : (e.dataTransfer ? e.dataTransfer.getData('text/plain') : '');
                if (!it.ins) return;
              } else if (t === 'deleteContentBackward' || t === 'deleteContentForward' || t === 'deleteByCut' || t === 'deleteByDrag') {
                it.rd = (t === 'deleteContentBackward') ? -1 : 1;
              } else if (t.indexOf('delete') === 0) {
                it.del = t;
              } else return;
              e.preventDefault();
              inp.__iupQ.push(it);
            });
            inp.addEventListener('input', function () {
              if (!inp.__iupPending && inp.value !== inp.__iupLast) checkEdit();
            });
            inp.addEventListener('blur', function () { endEdit(1); });
            inp.addEventListener('keydown', function (ev) {
              if (ev.key === 'Enter') { ev.preventDefault(); inp.blur(); }
              else if (ev.key === 'Escape') { ev.preventDefault(); endEdit(0); }
              ev.stopPropagation();
            });
          }
        }
      } break;
      case 'tableeditdone': {
        if (el) {
          var edr = tableRow(el, c.lin);
          var edtd = edr ? edr.children[c.col - 1] : null;
          var edinp = edtd ? edtd.querySelector('input') : null;
          if (edinp && edinp.__iupDone) edinp.__iupDone(c.ok);
        }
      } break;
      case 'tablemoverow': {
        if (el) {
          var tmb = el.__iupBody, tmf = c.from - 1, tmt = c.to - 1;
          var tmrows = tmb.children;
          if (tmf >= 0 && tmf < tmrows.length && tmt >= 0 && tmt < tmrows.length && tmf !== tmt) {
            var tmrow = tmrows[tmf];
            tmb.removeChild(tmrow);
            var tmref = tmb.children[tmt];
            if (tmref) tmb.insertBefore(tmrow, tmref); else tmb.appendChild(tmrow);
            for (var tmi = 0; tmi < tmb.children.length; tmi++) {
              var tmr = tmb.children[tmi];
              for (var tmj = 0; tmj < tmr.children.length; tmj++) tmr.children[tmj].dataset.lin = tmi + 1;
            }
          }
        }
      } break;
      case 'tablecoltitle': {
        if (el) { var tcth = el.__iupHead.children[c.col - 1]; if (tcth) { if (tcth.__iupTitleSpan) tcth.__iupTitleSpan.textContent = c.title; else tcth.textContent = c.title; } }
      } break;
      case 'tablecolwidth': {
        if (el) { var tcwh = el.__iupHead.children[c.col - 1]; if (tcwh) { tcwh.__iupVAutoW = false; tcwh.style.boxSizing = 'border-box'; tcwh.style.width = c.w + 'px'; tableVSyncWidth(el); } }
      } break;
      case 'tablerender': {
        if (el) {
          var trr = tableRow(el, c.lin);
          if (trr) {
            var trtd = trr.children[c.col - 1];
            if (trtd) {
              trtd.__iupEditing = false; trtd.textContent = '';
              if (trtd.__iupImg) {
                var trim = globalThis.__iupImg && globalThis.__iupImg.map[trtd.__iupImg];
                if (trim) { var trimg = document.createElement('img'); trimg.src = trim.url; trimg.width = trim.w; trimg.height = trim.h; trimg.style.verticalAlign = 'middle'; trimg.style.marginRight = '4px'; if (el.__iupFitImage && el.__iupImgMaxH) { trimg.style.maxHeight = el.__iupImgMaxH + 'px'; trimg.style.width = 'auto'; } trtd.appendChild(trimg); }
              }
              trtd.appendChild(document.createTextNode(trtd.__iupText || ''));
            }
          }
        }
      } break;
      case 'tablesetcell': {
        if (el) { var tscr = tableRow(el, c.lin); if (tscr) { var tsctd = tscr.children[c.col - 1]; if (tsctd) { tsctd.__iupText = c.value; apply({ op: 'tablerender', id: c.id, lin: c.lin, col: c.col }); } } }
      } break;
      case 'tablefitimage': {
        if (el) {
          el.__iupFitImage = !!c.fit; el.__iupImgMaxH = c.maxH;
          var tfrows = el.__iupBody ? el.__iupBody.children : [];
          for (var r = 0; r < tfrows.length; r++) { var tfimgs = tfrows[r].querySelectorAll('img'); for (var i = 0; i < tfimgs.length; i++) { if (c.fit && c.maxH) { tfimgs[i].style.maxHeight = c.maxH + 'px'; tfimgs[i].style.width = 'auto'; } else { tfimgs[i].style.maxHeight = ''; tfimgs[i].style.width = ''; } } }
        }
      } break;
      case 'tablecellimage': {
        if (el) { var tcir = tableRow(el, c.lin); if (tcir) { var tcitd = tcir.children[c.col - 1]; if (tcitd) { tcitd.__iupImg = c.imgId; apply({ op: 'tablerender', id: c.id, lin: c.lin, col: c.col }); } } }
      } break;
      case 'tablestripe': {
        if (el) {
          el.__iupEven = c.even; el.__iupOdd = c.odd; el.__iupAlt = c.alt;
          if (el.__iupVirtual) { for (var tsl in el.__iupVMap) { var tsvr = el.__iupVMap[tsl]; tsvr.__iupStripeBg = c.alt ? ((+tsl % 2) ? c.odd : c.even) : ''; if (!tsvr.__iupSelected) tsvr.style.background = tsvr.__iupStripeBg; } }
          else {
            var tsrows = el.__iupBody.children;
            for (var i = 0; i < tsrows.length; i++) { var tsbg = c.alt ? ((i % 2) ? c.even : c.odd) : ''; tsrows[i].__iupStripeBg = tsbg; if (!tsrows[i].__iupSelected) tsrows[i].style.background = tsbg; }
          }
        }
      } break;
      case 'tablecolalign': {
        if (el) {
          if (!el.__iupAligns) el.__iupAligns = {};
          el.__iupAligns[c.col] = c.css;
          var tath = el.__iupHead.children[c.col - 1]; if (tath) tath.style.textAlign = c.css;
          var tarows = el.__iupBody.children;
          for (var i = 0; i < tarows.length; i++) { var tatd = tarows[i].children[c.col - 1]; if (tatd && tatd.dataset.lin !== undefined) tatd.style.textAlign = c.css; }
        }
      } break;
      case 'tablecellstyle': {
        if (el) { var tccr = tableRow(el, c.lin); if (tccr) { var tcctd = tccr.children[c.col - 1]; if (tcctd) { if (tcctd.__iupCellBg !== undefined) { tcctd.__iupCellBg = c.bg; tcctd.__iupCellFg = c.fg; } else { tcctd.style.background = c.bg; tcctd.style.color = c.fg; } tcctd.style.font = c.font; } } }
      } break;
      case 'tablevirtualinit': {
        if (el) {
          var tvbody = el.__iupBody;
          var tvspacer = function () { var tr = document.createElement('tr'); var td = document.createElement('td'); td.style.padding = '0'; td.style.border = '0'; tr.appendChild(td); return tr; };
          el.__iupTopSpacer = tvspacer(); el.__iupBotSpacer = tvspacer();
          tvbody.appendChild(el.__iupTopSpacer); tvbody.appendChild(el.__iupBotSpacer);
          el.__iupV = { count: 0, rowH: 0, off: 0, s: 0 }; vsGeom(el.__iupV);
          el.__iupVMap = {}; el.__iupVPool = []; el.__iupVLo = 1; el.__iupVHi = 0; el.__iupVWin = [1, 0]; el.__iupVGen = 0; el.__iupVBusy = false; el.__iupVStale = false;
          el.__iupVirtual = true; el.style.overflowAnchor = 'none';
          el.__iupRowOf = function (lin) { return el.__iupVMap[lin] || null; };
          el.addEventListener('scroll', function () { tableVUpdate(el); });
          vsWatchBar(el);
          if (typeof ResizeObserver !== 'undefined') new ResizeObserver(function () { tableVUpdate(el); }).observe(el);
        }
      } break;
      case 'tablevsetup': {
        if (el && el.__iupVirtual) {
          var tsV = el.__iupV, tstop = tsV.rowH ? (tsV.s + tsV.off) / tsV.rowH : 0;
          tsV.count = c.count; tsV.rowH = c.rowH; vsGeom(tsV);
          el.__iupVGen++; el.__iupVStale = true;
          tableVSpacers(el);
          vsTo(tsV, el, tstop * tsV.rowH, Math.max(0, el.clientHeight - el.__iupHead.offsetHeight));
          tableVUpdate(el);
        }
      } break;
      case 'tablevrows': {
        if (el && el.__iupVirtual) {
          el.__iupVBusy = false;
          if (c.gen === el.__iupVGen) {
            var trmap = el.__iupVMap, trfrom = c.from, trto = c.from + c.count - 1, trlo, trhi, trl;
            if (el.__iupVStale) {
              el.__iupVStale = false;
              for (trl = el.__iupVLo; trl <= el.__iupVHi; trl++) if (trl < trfrom || trl > trto) tableVRecycle(el, trl);
              trlo = Math.max(el.__iupVLo, trfrom); trhi = Math.min(el.__iupVHi, trto);
              if (trhi < trlo) { trlo = 1; trhi = 0; }
              el.__iupVLo = trlo; el.__iupVHi = trhi;
            }
            trlo = el.__iupVLo; trhi = el.__iupVHi;
            var trf = Math.max(trfrom, el.__iupVWin[0]), trt = Math.min(trto, el.__iupVWin[1]);
            if (trf <= trt && (trhi < trlo || (trf <= trhi + 1 && trt >= trlo - 1))) {
              for (trl = trf; trl <= trt; trl++) if (trmap[trl]) tableVFill(el, trmap[trl], trl, c, trl - trfrom);
              if (trhi < trlo) { for (trl = trf; trl <= trt; trl++) tableVInsert(el, trl, c, trl - trfrom, el.__iupBotSpacer); trlo = trf; trhi = trt; }
              else {
                for (trl = trlo - 1; trl >= trf; trl--) tableVInsert(el, trl, c, trl - trfrom, trmap[trl + 1]);
                for (trl = trhi + 1; trl <= trt; trl++) tableVInsert(el, trl, c, trl - trfrom, el.__iupBotSpacer);
                trlo = Math.min(trlo, trf); trhi = Math.max(trhi, trt);
              }
              el.__iupVLo = trlo; el.__iupVHi = trhi;
            }
          }
          if (c.count && c.gen === el.__iupVGen && c.numCol === el.__iupHead.children.length) el.__iupVColsWait = false;
          if (c.gen !== el.__iupVGen || c.count) tableVUpdate(el, true);
        }
      } break;
      case 'tablefocus': {
        if (el) {
          if (el.__iupVirtual) el.__iupFocusC = c;
          var tftd = tableFocusApply(el, c);
          if (tftd && c.show) el.__iupShow(c.lin, c.col, 0, 0);
        }
      } break;
      case 'tableselect': {
        if (el) { var tsltr = el.__iupRowOf(c.lin); if (tsltr) tableRowSelect(tsltr, c.select); }
      } break;
      case 'tablescrollto': {
        if (el && el.__iupShow) el.__iupShow(c.lin, c.col, c.rowH, c.origin);
      } break;
      case 'createcanvascontainer': {
        var ccdiv = document.createElement('div');
        ccdiv.style.position = 'absolute'; ccdiv.style.boxSizing = 'border-box'; ccdiv.style.margin = '0'; ccdiv.style.overflow = 'hidden';
        var cccv = document.createElement('canvas');
        cccv.style.position = 'absolute'; cccv.style.left = '0'; cccv.style.top = '0';
        cccv.style.width = '100%'; cccv.style.height = '100%'; cccv.style.pointerEvents = 'none';
        ccdiv.appendChild(cccv); ccdiv.__iupCanvas = cccv;
        els[c.id] = ccdiv; ccdiv.dataset.iupId = c.id;
        // 2D container canvas: rendered on the worker, blitted to cccv (no transfer)
      } break;
      case 'canvasscrollable': {
        if (el) { el.style.overflow = 'auto'; el.__iupCanvasScroll = 1; if (el.__iupCanvas) el.__iupCanvas.style.display = 'none'; }
      } break;
      case 'canvassetup': {
        if (el) {
          var csid = c.id;
          el.style.display = 'block'; el.tabIndex = 0; el.style.outline = 'none';
          // or the browser claims a drag for panning and cancels the pointer after the first move
          if (!el.__iupCanvasScroll) el.style.touchAction = 'none';
          // before the first 'pos' the element still has the canvas default size
          var csro = new ResizeObserver(function () {
            if (!el.style.width) return;
            var r = el.getBoundingClientRect();
            D('iupwasmCanvasOnResize', csid, Math.round(r.width), Math.round(r.height));
          });
          csro.observe(el); el.__iupRO = csro;
          el.addEventListener('mousemove', function (e) { D('iupwasmCanvasMotion', csid, Math.round(e.offsetX), Math.round(e.offsetY), mmods(e)); });
          el.addEventListener('wheel', function (e) {
            if (e.deltaY) D('iupwasmCanvasWheel', csid, 0, e.deltaY < 0 ? 1 : -1, Math.round(e.offsetX), Math.round(e.offsetY), mmods(e));
            if (e.deltaX) D('iupwasmCanvasWheel', csid, 1, e.deltaX < 0 ? 1 : -1, Math.round(e.offsetX), Math.round(e.offsetY), mmods(e));
            e.preventDefault();
          }, { passive: false });

          // raw touch + semantic gesture recognition (touch pointers only; mouse stays BUTTON/MOTION/WHEEL)
          var tpts = {}, g1 = null, g2 = null, lpTimer = null;
          var cxy = function (e) { var r = el.getBoundingClientRect(); return [Math.round(e.clientX - r.left), Math.round(e.clientY - r.top)]; };
          var tlist = function () { return Object.keys(tpts); };
          var fireG = function (g, s, x, y, v1, v2) { Dt('iupwasmCanvasGesture', ['number', 'number', 'number', 'number', 'number', 'number', 'number'], [csid, g, s, x, y, v1, v2]); };
          var fireTouch = function (pid, x, y, st) { Dt('iupwasmCanvasTouch', ['number', 'number', 'number', 'number', 'string'], [csid, pid, x, y, st]); };
          var fireMulti = function (changedId, chState) {
            var ks = tlist(); if (!ks.length) return;
            var s = ks.map(function (k) { var t = tpts[k]; return k + ',' + t.x + ',' + t.y + ',' + (k === String(changedId) ? chState : 77); }).join(';');
            Dt('iupwasmCanvasMultiTouch', ['number', 'number', 'string'], [csid, ks.length, s]);
          };
          el.addEventListener('pointerdown', function (e) {
            if (e.pointerType !== 'touch') return;
            var xy = cxy(e), n0 = tlist().length;
            tpts[e.pointerId] = { x: xy[0], y: xy[1] };
            try { el.setPointerCapture(e.pointerId); } catch (_) {}
            fireTouch(e.pointerId, xy[0], xy[1], n0 === 0 ? 'DOWN-PRIMARY' : 'DOWN');
            fireMulti(e.pointerId, 68);
            if (n0 === 0) {
              g1 = { id: e.pointerId, sx: xy[0], sy: xy[1], st: performance.now(), moved: false, lp: false };
              lpTimer = setTimeout(function () { if (g1 && !g1.moved) { g1.lp = true; fireG(5, 2, g1.sx, g1.sy, 0, 0); } }, 500);
            } else if (n0 === 1) {
              clearTimeout(lpTimer); g1 = null;
              var ks = tlist(), a = tpts[ks[0]], b = tpts[ks[1]], dx = b.x - a.x, dy = b.y - a.y;
              g2 = { d0: Math.hypot(dx, dy) || 1, ang0: Math.atan2(dy, dx), cx0: (a.x + b.x) / 2, cy0: (a.y + b.y) / 2,
                     scale: 1, deg: 0, dx: 0, dy: 0 };
              var cx = (a.x + b.x) / 2 | 0, cy = (a.y + b.y) / 2 | 0;
              fireG(0, 0, cx, cy, 1, 0); fireG(1, 0, cx, cy, 0, 0); fireG(2, 0, cx, cy, 0, 0);
            }
          });
          el.addEventListener('pointermove', function (e) {
            if (e.pointerType !== 'touch' || !tpts[e.pointerId]) return;
            var xy = cxy(e); tpts[e.pointerId].x = xy[0]; tpts[e.pointerId].y = xy[1];
            var ks = tlist();
            fireTouch(e.pointerId, xy[0], xy[1], ks[0] === String(e.pointerId) ? 'MOVE-PRIMARY' : 'MOVE');
            fireMulti(e.pointerId, 77);
            if (ks.length >= 2 && g2) {
              var a = tpts[ks[0]], b = tpts[ks[1]], dx = b.x - a.x, dy = b.y - a.y;
              var cx = (a.x + b.x) / 2, cy = (a.y + b.y) / 2;
              g2.scale = Math.hypot(dx, dy) / g2.d0;
              g2.deg = (Math.atan2(dy, dx) - g2.ang0) * 180 / Math.PI;
              g2.dx = cx - g2.cx0; g2.dy = cy - g2.cy0;
              g2.cx = cx | 0; g2.cy = cy | 0;
              fireG(0, 1, g2.cx, g2.cy, g2.scale, 0);
              fireG(1, 1, g2.cx, g2.cy, g2.deg, 0);
              fireG(2, 1, g2.cx, g2.cy, g2.dx, g2.dy);
            } else if (ks.length === 1 && g1 && (Math.abs(xy[0] - g1.sx) > 8 || Math.abs(xy[1] - g1.sy) > 8)) {
              g1.moved = true;
            }
          });
          var endPtr = function (e) {
            if (e.pointerType !== 'touch' || !tpts[e.pointerId]) return;
            var xy = [tpts[e.pointerId].x, tpts[e.pointerId].y], wasPrimary = tlist()[0] === String(e.pointerId);
            fireTouch(e.pointerId, xy[0], xy[1], wasPrimary ? 'UP-PRIMARY' : 'UP');
            fireMulti(e.pointerId, 85);
            delete tpts[e.pointerId];
            // END carries the value accumulated since BEGIN
            if (g2 && tlist().length < 2) {
              var ex = g2.cx === undefined ? xy[0] : g2.cx, ey = g2.cy === undefined ? xy[1] : g2.cy;
              fireG(0, 2, ex, ey, g2.scale, 0); fireG(1, 2, ex, ey, g2.deg, 0); fireG(2, 2, ex, ey, g2.dx, g2.dy);
              g2 = null;
            }
            if (g1 && e.pointerId === g1.id) {
              clearTimeout(lpTimer);
              if (!g1.lp) {
                var dt = performance.now() - g1.st, ddx = xy[0] - g1.sx, ddy = xy[1] - g1.sy, dist = Math.hypot(ddx, ddy);
                if (dist < 10 && dt < 300) {
                  var now = performance.now(), cnt = (el.__iupLastTap && now - el.__iupLastTap < 350) ? 2 : 1;
                  el.__iupLastTap = cnt === 2 ? 0 : now;
                  fireG(4, 2, xy[0], xy[1], cnt, 0);
                } else if (dt < 400 && dist > 30) {
                  fireG(3, 2, xy[0], xy[1], Math.abs(ddx) > Math.abs(ddy) ? (ddx > 0 ? 0 : 1) : (ddy > 0 ? 3 : 2), 0);
                }
              }
              g1 = null;
            }
          };
          el.addEventListener('pointerup', endPtr);
          el.addEventListener('pointercancel', endPtr);
        }
      } break;
      case 'createscrollcanvas': {
        var scwrap = document.createElement('div');
        scwrap.style.position = 'absolute'; scwrap.style.boxSizing = 'border-box'; scwrap.style.margin = '0';
        scwrap.style.overflowX = c.sbH ? 'scroll' : 'hidden'; scwrap.style.overflowY = c.sbV ? 'scroll' : 'hidden';
        var sccontent = document.createElement('div');
        sccontent.style.position = 'relative'; sccontent.style.width = '1px'; sccontent.style.height = '1px';
        var sccv = document.createElement('canvas');
        sccv.style.position = 'sticky'; sccv.style.left = '0'; sccv.style.top = '0'; sccv.style.display = 'block';
        sccontent.appendChild(sccv); scwrap.appendChild(sccontent);
        scwrap.__iupCanvas = sccv; scwrap.__iupContent = sccontent;
        els[c.id] = scwrap; scwrap.dataset.iupId = c.id;
        // 2D scroll canvas: rendered on the worker, blitted to sccv (no transfer)
      } break;
      case 'scrollcanvasrange': {
        if (el && el.__iupContent) { el.__iupContent.style.width = (c.w > 0 ? c.w : 1) + 'px'; el.__iupContent.style.height = (c.h > 0 ? c.h : 1) + 'px'; }
      } break;
      case 'scrollcanvasborder': {
        if (el) el.style.border = '1px solid var(--iup-bd)';
      } break;
      case 'scrollcanvassetpos': {
        if (el) { if (Math.round(el.scrollLeft) !== c.x) el.scrollLeft = c.x; if (Math.round(el.scrollTop) !== c.y) el.scrollTop = c.y; }
      } break;
      case 'scrollcanvasline': {
        if (el) { el.__iupLineX = c.x; el.__iupLineY = c.y; }
      } break;
      case 'scrollcanvassetup': {
        if (el) {
          var scid = c.id, sccv2 = el.__iupCanvas;
          sccv2.tabIndex = 0; sccv2.style.outline = 'none';
          var scro = new ResizeObserver(function () { sccv2.style.width = el.clientWidth + 'px'; sccv2.style.height = el.clientHeight + 'px'; D('iupwasmCanvasOnResize', scid, el.clientWidth, el.clientHeight); });
          scro.observe(el); el.__iupRO = scro;
          el.addEventListener('scroll', function () { D('iupwasmCanvasScroll', scid, Math.round(el.scrollLeft), Math.round(el.scrollTop)); });
          // honor LINEX/LINEY: scroll by the per-step delta instead of the browser default
          el.addEventListener('wheel', function (e) {
            var sx = el.__iupLineX || 0, sy = el.__iupLineY || 0;
            if (!sx && !sy) return;
            e.preventDefault();
            if (e.deltaY && sy) el.scrollTop += (e.deltaY > 0 ? 1 : -1) * sy;
            if (e.deltaX && sx) el.scrollLeft += (e.deltaX > 0 ? 1 : -1) * sx;
          }, { passive: false });
          sccv2.addEventListener('mousemove', function (e) { D('iupwasmCanvasMotion', scid, Math.round(e.offsetX), Math.round(e.offsetY), mmods(e)); });
        }
      } break;
      case 'clipwrite': {
        globalThis.__iupClipText = c.text;
        if (navigator.clipboard && navigator.clipboard.writeText) navigator.clipboard.writeText(c.text).catch(function () {});
      } break;
      case 'clipwriteimage': {
        var cimg = c.imgId && globalThis.__iupImg ? globalThis.__iupImg.map[c.imgId] : null;
        if (cimg && cimg.canvas && navigator.clipboard && navigator.clipboard.write && typeof ClipboardItem !== 'undefined') {
          cimg.canvas.toBlob(function (b) {
            if (b) navigator.clipboard.write([new ClipboardItem({ 'image/png': b })]).catch(function () {});
          }, 'image/png');
        }
      } break;
      case 'openurl': {
        window.open(c.url, '_blank');
      } break;
      case 'download': {
        var dblob = new Blob([c.bytes], { type: c.mime });
        var durl = URL.createObjectURL(dblob);
        var da = document.createElement('a');
        da.href = durl; da.download = c.name || 'download';
        document.body.appendChild(da); da.click(); document.body.removeChild(da);
        setTimeout(function () { URL.revokeObjectURL(durl); }, 1000);
      } break;
      case 'locstart': {
        if (!globalThis.__iupLoc) globalThis.__iupLoc = {};
        var L = globalThis.__iupLoc, ihptr = c.ihptr, lastT = 0, lastP = null;
        if (L[ihptr] !== undefined) navigator.geolocation.clearWatch(L[ihptr]);
        function dist(a, b) {
          var R = 6371000, dLat = (b.latitude - a.latitude) * Math.PI / 180, dLon = (b.longitude - a.longitude) * Math.PI / 180;
          var s = Math.sin(dLat / 2), t = Math.sin(dLon / 2);
          var h = s * s + Math.cos(a.latitude * Math.PI / 180) * Math.cos(b.latitude * Math.PI / 180) * t * t;
          return 2 * R * Math.asin(Math.sqrt(h));
        }
        L[ihptr] = navigator.geolocation.watchPosition(function (pos) {
          var p = pos.coords;
          if (lastP && pos.timestamp - lastT < c.interval) return;
          if (lastP && c.distance > 0 && dist(lastP, p) < c.distance) return;
          lastT = pos.timestamp; lastP = p;
          D('iupwasmLocationGranted', ihptr);
          D('iupwasmLocationFix', ihptr, p.latitude, p.longitude,
            p.altitude === null ? 0 : p.altitude, p.altitude === null ? 0 : 1, p.accuracy,
            p.speed === null ? 0 : p.speed, p.speed === null ? 0 : 1,
            p.heading === null ? 0 : p.heading, p.heading === null ? 0 : 1, pos.timestamp);
        }, function (err) {
          D('iupwasmLocationError', ihptr, err.code);
        }, { enableHighAccuracy: !!c.fine, maximumAge: c.interval });
        break;
      }
      case 'locstop': {
        var L2 = globalThis.__iupLoc;
        if (L2 && L2[c.ihptr] !== undefined) { navigator.geolocation.clearWatch(L2[c.ihptr]); delete L2[c.ihptr]; }
        break;
      }
      case 'senstart': {
        if (!globalThis.__iupSen) globalThis.__iupSen = {};
        var S = globalThis.__iupSen, sp = c.ihptr, st = c.type, lastS = 0;
        if (S[sp]) { S[sp].stop(); delete S[sp]; }
        var emit = function (x, y, z, t) {
          if (t - lastS < c.interval) return;
          lastS = t;
          D('iupwasmSensorReading', sp, x, y, z, t);
        };
        var generic = { 0: 'Accelerometer', 1: 'Gyroscope', 2: 'Magnetometer', 3: 'GravitySensor', 4: 'LinearAccelerationSensor' }[st];
        var run = function () {
          if (generic && typeof globalThis[generic] === 'function') {
            var s;
            try { s = new globalThis[generic]({ frequency: Math.max(1, 1000 / Math.max(c.interval, 1)) }); }
            catch (e) { D('iupwasmSensorError', sp, 2); return; }
            s.onreading = function () { emit(s.x, s.y, s.z, performance.timeOrigin + s.timestamp); };
            s.onerror = function (e) { D('iupwasmSensorError', sp, e.error && e.error.name === 'NotAllowedError' ? 1 : 3); };
            s.start();
            S[sp] = { stop: function () { s.stop(); } };
            return;
          }
          if (st === 5 || st === 6) {
            var oname = 'ondeviceorientationabsolute' in window ? 'deviceorientationabsolute' : 'deviceorientation';
            var oh = function (e) {
              if (e.alpha === null && e.webkitCompassHeading === undefined) return;
              var heading = e.webkitCompassHeading !== undefined ? e.webkitCompassHeading : (360 - e.alpha) % 360;
              if (st === 5) emit(heading, e.beta, e.gamma, Date.now());
              else emit(heading, -1, e.webkitCompassAccuracy !== undefined && e.webkitCompassAccuracy >= 0 ? e.webkitCompassAccuracy : -1, Date.now());
            };
            window.addEventListener(oname, oh);
            S[sp] = { stop: function () { window.removeEventListener(oname, oh); } };
            return;
          }
          var mh = function (e) {
            var g = e.accelerationIncludingGravity, a = e.acceleration, r = e.rotationRate;
            if (st === 0 && g) emit(g.x, g.y, g.z, Date.now());
            else if (st === 1 && r) emit(r.beta * Math.PI / 180, r.gamma * Math.PI / 180, r.alpha * Math.PI / 180, Date.now());
            else if (st === 3 && g && a) emit(g.x - a.x, g.y - a.y, g.z - a.z, Date.now());
            else if (st === 4 && a) emit(a.x, a.y, a.z, Date.now());
          };
          window.addEventListener('devicemotion', mh);
          S[sp] = { stop: function () { window.removeEventListener('devicemotion', mh); } };
        };
        var ask = st === 5 || st === 6 ? globalThis.DeviceOrientationEvent : globalThis.DeviceMotionEvent;
        if (ask && typeof ask.requestPermission === 'function' && !globalThis.__iupSenGranted) {
          ask.requestPermission().then(function (p) {
            var ok = p === 'granted';
            if (ok) globalThis.__iupSenGranted = true;
            D('iupwasmSensorPermission', sp, ok ? 1 : 0);
            if (ok) run(); else D('iupwasmSensorError', sp, 1);
          }, function () { D('iupwasmSensorPermission', sp, 0); D('iupwasmSensorError', sp, 1); });
        } else run();
        break;
      }
      case 'senstop': {
        var S2 = globalThis.__iupSen;
        if (S2 && S2[c.ihptr]) { S2[c.ihptr].stop(); delete S2[c.ihptr]; }
        break;
      }
      case 'audiostart': {
        var A = globalThis.__iupAudio && globalThis.__iupAudio[c.slot];
        if (!A || !A.ctx) break;
        var ahdr = new Int32Array(c.sab, 0, 8);
        if (!A.module) A.module = A.ctx.audioWorklet.addModule(URL.createObjectURL(new Blob([globalThis.__iupAudioWorklet], { type: 'text/javascript' })));
        A.module.then(function () {
          if (globalThis.__iupAudio[c.slot] !== A) return;
          if (A.node) { A.node.disconnect(); A.node = null; }
          A.node = new AudioWorkletNode(A.ctx, 'iup-audio', { numberOfInputs: 0, numberOfOutputs: 1, outputChannelCount: [ahdr[3]], processorOptions: { sab: c.sab } });
          A.node.port.onmessage = function () { D('iupwasmAudioFill', c.slot); };
          A.node.connect(A.ctx.destination);
          D('iupwasmAudioFill', c.slot);
        });
        // autoplay policy: a context created outside a user gesture stays suspended until one
        var aresume = function () {
          if (A.ctx.state !== 'suspended') return;
          A.ctx.resume().catch(function () {});
          if (A.armed) return;
          A.armed = 1;
          var once = function () { A.armed = 0; window.removeEventListener('pointerdown', once, true); window.removeEventListener('keydown', once, true); aresume(); };
          window.addEventListener('pointerdown', once, true); window.addEventListener('keydown', once, true);
        };
        aresume();
      } break;
      case 'audiostop': {
        var A2 = globalThis.__iupAudio && globalThis.__iupAudio[c.slot];
        if (A2 && A2.node) { A2.node.disconnect(); A2.node = null; }
      } break;
      case 'audioclose': {
        var A3 = globalThis.__iupAudio && globalThis.__iupAudio[c.slot];
        if (!A3) break;
        if (A3.node) { A3.node.disconnect(); A3.node = null; }
        if (A3.ctx) A3.ctx.close().catch(function () {});
        delete globalThis.__iupAudio[c.slot];
      } break;
      case 'vidopen': {
        if (!globalThis.__iupVid) globalThis.__iupVid = {};
        var VS = globalThis.__iupVid, vf = new Float64Array(c.sab), vcv = el;
        if (VS[c.vid]) { VS[c.vid].close(); delete VS[c.vid]; }
        var vv = document.createElement('video'), vo = { url: null, obs: null, raf: 0, want: 0, armed: 0, done: 0 };
        var subtitle = document.createElement('div'), smemory = new Uint8Array(c.subtitles), sheader = new Int32Array(c.subtitles, 0, 2);
        var ss = subtitle.style;
        ss.position = 'absolute'; ss.pointerEvents = 'none'; ss.textAlign = 'center'; ss.whiteSpace = 'pre-wrap';
        ss.overflow = 'hidden'; ss.fontWeight = 'bold'; ss.textShadow = '-1px -1px 1px black, 1px 1px 1px black';
        ss.boxSizing = 'border-box'; ss.padding = '0 8px';
        vo.caption = subtitle; vo.subtitleIndex = -1; vo.subtitleDelay = 0; vo.subtitleSnapshot = '';
        var vst = vv.style;
        vv.playsInline = true; vv.preload = 'auto';
        vst.position = 'absolute'; vst.boxSizing = 'border-box'; vst.margin = '0'; vst.objectFit = 'contain'; vst.pointerEvents = 'none'; vst.background = c.bg;
        var vsync = function () {
          var cs = vcv.style;
          vst.left = cs.left; vst.top = cs.top; vst.width = cs.width; vst.height = cs.height;
          vst.display = cs.display === 'none' ? 'none' : 'block';
          var w = parseFloat(cs.width) || 0, h = parseFloat(cs.height) || 0, bottom = h, pictureWidth = w, pictureHeight = h;
          if (vv.videoWidth > 0 && vv.videoHeight > 0 && vv.videoWidth * h > vv.videoHeight * w)
            { pictureHeight = w * vv.videoHeight / vv.videoWidth; bottom = (h + pictureHeight) / 2; }
          else if (vv.videoWidth > 0 && vv.videoHeight > 0) pictureWidth = h * vv.videoWidth / vv.videoHeight;
          ss.left = ((parseFloat(cs.left) || 0) + (w - pictureWidth) / 2) + 'px'; ss.width = pictureWidth + 'px';
          ss.transform = 'translateY(-100%)';
          ss.top = ((parseFloat(cs.top) || 0) + bottom - 8) + 'px';
          ss.maxHeight = pictureHeight + 'px'; ss.display = vst.display;
        };
        if (vcv && vcv.parentNode) {
          vcv.parentNode.insertBefore(vv, vcv.nextSibling);
          vcv.parentNode.insertBefore(subtitle, vv.nextSibling);
          vsync();
          vo.obs = new MutationObserver(vsync);
          vo.obs.observe(vcv, { attributes: true, attributeFilter: ['style'] });
          vo.zobs = new MutationObserver(function () { if (vcv.nextSibling !== vv && vcv.parentNode === vv.parentNode) vcv.parentNode.insertBefore(vv, vcv.nextSibling); });
          vo.zobs.observe(vcv.parentNode, { childList: true });
        }
        vo.subtitleTracks = function () {
          return Array.from(vv.textTracks).filter(function (track) { return track.kind === 'subtitles' || track.kind === 'captions'; });
        };
        vo.subtitleDefault = function (track) {
          var elements = vv.getElementsByTagName('track');
          for (var i = 0; i < elements.length; i++) {
            if (elements[i].track === track) return !!elements[i].default;
          }
          return false;
        };
        vo.shiftSubtitles = function () {
          var delay = vo.subtitleDelay;
          vo.subtitleTracks().forEach(function (track) {
            var cues = track.cues;
            if (!cues || (track.__iupCount === cues.length && track.__iupDelay === delay)) return;
            track.__iupCount = cues.length;
            track.__iupDelay = delay;
            Array.from(cues).forEach(function (cue) {
              if (cue.__iupStart === undefined) {
                cue.__iupStart = cue.startTime;
                cue.__iupEnd = cue.endTime;
              }
              if (cue.__iupDelay === delay) return;
              cue.__iupDelay = delay;
              cue.startTime = Math.max(0, cue.__iupStart + delay);
              cue.endTime = Math.max(cue.startTime, cue.__iupEnd + delay);
            });
          });
        };
        var vupd = function () {
          var d = vv.duration;
          vf[1] = vv.paused ? 4 : (vv.readyState < 3 ? 5 : 3);
          vf[4] = vv.currentTime || 0;
          vf[5] = isFinite(d) ? d : 0;
          vf[6] = isFinite(d) && vv.seekable && vv.seekable.length > 0 ? 1 : 0;
          vf[7] = vv.videoWidth; vf[8] = vv.videoHeight;
          vf[10] = vv.videoWidth > 0 ? 1 : 0;
          if (!vf[9] && (vv.mozHasAudio || vv.webkitAudioDecodedByteCount > 0 || (vv.audioTracks && vv.audioTracks.length > 0))) vf[9] = 1;
          var tracks = vo.subtitleTracks();
          var labels = JSON.stringify(tracks.map(function (track) { return [track.label, track.language]; }));
          if (labels !== vo.subtitleSnapshot) {
            Atomics.add(sheader, 0, 1); smemory.fill(0, 8);
            tracks.slice(0, 64).forEach(function (track, i) {
              var encoder = new TextEncoder();
              var put = function (text, offset) {
                var bytes = encoder.encode(text), n = Math.min(bytes.length, 255);
                while (n > 0 && (bytes[n] & 0xc0) === 0x80) n--;
                smemory.set(bytes.subarray(0, n), offset);
              };
              put(track.label || ('Track ' + (i + 1)), 8 + i * 512);
              put(track.language || '', 264 + i * 512);
            });
            Atomics.store(sheader, 1, tracks.length); Atomics.add(sheader, 0, 1);
            vo.subtitleSnapshot = labels;
          }
          vo.shiftSubtitles();
          vsync();
        };
        vo.selectSubtitle = function (index, delay) {
          var shown = 0;
          vo.subtitleIndex = index;
          vo.subtitleDelay = delay;
          vo.subtitleTracks().forEach(function (track, i) {
            var show = index === -1 ? !shown && vo.subtitleDefault(track) : index === i + 1;
            if (show) shown = 1;
            track.mode = show ? 'showing' : 'disabled';
          });
          vo.shiftSubtitles();
        };
        vv.addEventListener('loadedmetadata', function () { vupd(); vf[0] = 1; });
        ['durationchange', 'timeupdate', 'playing', 'pause', 'waiting', 'seeked', 'canplay', 'resize', 'loadeddata'].forEach(function (n) { vv.addEventListener(n, vupd); });
        vv.addEventListener('ended', function () { vupd(); vf[2] += 1; });
        vv.addEventListener('error', function () { vf[3] = vv.error ? vv.error.code : 4; });
        var vtick = function () { vo.raf = 0; if (vo.done) return; vupd(); vo.raf = requestAnimationFrame(vtick); };
        vo.raf = requestAnimationFrame(vtick);
        vo.play = function (on) {
          vo.want = on;
          if (!on) { vv.pause(); return; }
          var pr = vv.play();
          if (pr && pr.catch) pr.catch(function (e) {
            if (!e || e.name !== 'NotAllowedError' || vo.armed || vo.done) return;
            vo.armed = 1;
            vo.once = function () {
              vo.armed = 0;
              window.removeEventListener('pointerdown', vo.once, true); window.removeEventListener('keydown', vo.once, true);
              if (vo.want && !vo.done) vo.play(1);
            };
            window.addEventListener('pointerdown', vo.once, true); window.addEventListener('keydown', vo.once, true);
          });
        };
        vo.el = vv;
        vo.close = function () {
          vo.done = 1;
          if (vo.raf) cancelAnimationFrame(vo.raf);
          if (vo.obs) vo.obs.disconnect();
          if (vo.zobs) vo.zobs.disconnect();
          if (vo.once) { window.removeEventListener('pointerdown', vo.once, true); window.removeEventListener('keydown', vo.once, true); }
          vv.pause(); vv.removeAttribute('src'); vv.load();
          if (vv.parentNode) vv.parentNode.removeChild(vv);
          if (subtitle.parentNode) subtitle.parentNode.removeChild(subtitle);
          if (vo.gamma) vo.gamma.remove();
          if (vo.url) URL.revokeObjectURL(vo.url);
        };
        VS[c.vid] = vo;
        if (c.data) { vo.url = URL.createObjectURL(new Blob([c.data], c.type ? { type: c.type } : {})); vv.src = vo.url; }
        else vv.src = c.url;
      } break;
      case 'vidplay': {
        var VP = globalThis.__iupVid && globalThis.__iupVid[c.vid];
        if (VP) VP.play(c.play);
      } break;
      case 'vidseek': {
        var VK = globalThis.__iupVid && globalThis.__iupVid[c.vid];
        if (VK) { try { if (c.fast && VK.el.fastSeek) VK.el.fastSeek(c.t); else VK.el.currentTime = c.t; } catch (e) {} }
      } break;
      case 'vidvol': {
        var VL = globalThis.__iupVid && globalThis.__iupVid[c.vid];
        if (VL) { VL.el.volume = Math.min(1, Math.max(0, c.v / 100)); VL.el.muted = !!c.m; }
      } break;
      case 'vidsink': {
        var VK = globalThis.__iupVid && globalThis.__iupVid[c.vid];
        if (VK && VK.el.setSinkId) VK.el.setSinkId(c.id).catch(function () {});
      } break;
      case 'vidfilter': {
        var VF = globalThis.__iupVid && globalThis.__iupVid[c.vid];
        if (!VF) break;
        var vfl = [];
        if (c.b) vfl.push('brightness(' + (1 + c.b / 100) + ')');
        if (c.c) vfl.push('contrast(' + (1 + c.c / 100) + ')');
        if (c.s) vfl.push('saturate(' + (1 + c.s / 100) + ')');
        if (c.g) {
          if (!VF.gamma) {
            var vns = 'http://www.w3.org/2000/svg', vsvg = document.createElementNS(vns, 'svg'), vfi = document.createElementNS(vns, 'filter'), vtr = document.createElementNS(vns, 'feComponentTransfer');
            vsvg.setAttribute('width', '0'); vsvg.setAttribute('height', '0'); vsvg.style.position = 'absolute';
            vfi.setAttribute('id', '__iupvidgamma' + c.vid); vfi.setAttribute('color-interpolation-filters', 'sRGB');
            ['feFuncR', 'feFuncG', 'feFuncB'].forEach(function (n) { var vfn = document.createElementNS(vns, n); vfn.setAttribute('type', 'gamma'); vtr.appendChild(vfn); });
            vfi.appendChild(vtr); vsvg.appendChild(vfi); document.body.appendChild(vsvg);
            VF.gamma = vsvg;
          }
          Array.from(VF.gamma.getElementsByTagName('*')).forEach(function (n) { if (n.getAttribute('type') === 'gamma') n.setAttribute('exponent', String(Math.pow(2, -c.g / 50))); });
          vfl.push('url(#__iupvidgamma' + c.vid + ')');
        }
        VF.el.style.filter = vfl.join(' ');
      } break;
      case 'vidbg': {
        var VB = globalThis.__iupVid && globalThis.__iupVid[c.vid];
        if (VB) VB.el.style.background = c.bg;
      } break;
      case 'vidsubselect': {
        var VSUB = globalThis.__iupVid && globalThis.__iupVid[c.vid];
        if (VSUB) VSUB.selectSubtitle(c.index, c.delay);
      } break;
      case 'vidsubtext': {
        var VTEXT = globalThis.__iupVid && globalThis.__iupVid[c.vid];
        if (VTEXT) {
          VTEXT.caption.textContent = c.text;
          VTEXT.caption.style.fontSize = c.size + 'pt';
          VTEXT.caption.style.color = 'rgb(' + c.color.trim().split(/\s+/).join(',') + ')';
        }
      } break;
      case 'vidclose': {
        var VC = globalThis.__iupVid && globalThis.__iupVid[c.vid];
        if (VC) { VC.close(); delete globalThis.__iupVid[c.vid]; }
      } break;
      case 'keepawake': {
        var W = globalThis.__iupKeepAwake || (globalThis.__iupKeepAwake = { on: false, lock: null, listening: false });
        W.on = !!c.on;
        var acquire = function () {
          if (!W.on || W.lock || document.visibilityState !== 'visible' || !navigator.wakeLock) return;
          navigator.wakeLock.request('screen').then(function (lock) {
            if (!W.on) { lock.release(); return; }
            W.lock = lock;
            lock.addEventListener('release', function () { if (W.lock === lock) W.lock = null; });
          }, function () {});
        };
        if (!W.listening) { W.listening = true; document.addEventListener('visibilitychange', acquire); }
        if (W.on) acquire();
        else if (W.lock) { var WL = W.lock; W.lock = null; WL.release(); }
      } break;
      case 'camstart': {
        if (!globalThis.__iupCam) globalThis.__iupCam = {};
        var CM = globalThis.__iupCam, cp = c.ihptr, chdr = new Int32Array(c.sab, 0, 4), cu8 = new Uint8Array(c.sab, 16);
        if (CM[cp]) { CM[cp].stop(); delete CM[cp]; }
        var cam = { stream: null, video: null, raf: 0, done: 0 };
        cam.stop = function () {
          cam.done = 1;
          if (cam.raf) { if (cam.video && cam.video.cancelVideoFrameCallback) cam.video.cancelVideoFrameCallback(cam.raf); else cancelAnimationFrame(cam.raf); cam.raf = 0; }
          if (cam.stream) { cam.stream.getTracks().forEach(function (t) { t.stop(); }); cam.stream = null; }
          if (cam.video) { cam.video.srcObject = null; if (cam.video.parentNode) cam.video.parentNode.removeChild(cam.video); cam.video = null; }
        };
        CM[cp] = cam;
        var cerr = function (e) {
          var n = e && e.name;
          D('iupwasmCameraError', cp, n === 'NotAllowedError' || n === 'SecurityError' ? 1 : n === 'NotFoundError' || n === 'OverconstrainedError' ? 2 : n === 'NotReadableError' || n === 'AbortError' ? 3 : 0);
        };
        globalThis.__iupMediaPick('videoinput', c.device).then(function (vc) {
          if (!vc) throw { name: 'NotFoundError' };
          vc.width = { ideal: c.w }; vc.height = { ideal: c.h }; vc.frameRate = { ideal: c.fps };
          return navigator.mediaDevices.getUserMedia({ video: vc, audio: false });
        }).then(function (stream) {
          if (cam.done) { stream.getTracks().forEach(function (t) { t.stop(); }); return; }
          D('iupwasmCameraPermission', cp, 1);
          cam.stream = stream;
          var v = cam.video = document.createElement('video');
          v.muted = true; v.playsInline = true; v.style.position = 'absolute'; v.style.width = '1px'; v.style.height = '1px'; v.style.opacity = '0'; v.style.pointerEvents = 'none';
          document.body.appendChild(v);
          v.srcObject = stream;
          var cvs = document.createElement('canvas'), ctx = cvs.getContext('2d', { willReadFrequently: true });
          var cap = c.w * c.h, last = 0, gap = 1000 / Math.max(c.fps, 1) - 2;
          var grab = function (now) {
            cam.raf = 0;
            if (cam.done) return;
            if (v.videoWidth && now - last >= gap) {
              last = now;
              var fw = v.videoWidth, fh = v.videoHeight;
              if (fw * fh > cap) { var sc = Math.sqrt(cap / (fw * fh)); fw = Math.floor(fw * sc); fh = Math.floor(fh * sc); }
              if (cvs.width !== fw || cvs.height !== fh) { cvs.width = fw; cvs.height = fh; }
              ctx.drawImage(v, 0, 0, fw, fh);
              var px = ctx.getImageData(0, 0, fw, fh).data, n = fw * fh;
              var st = Atomics.compareExchange(chdr, 0, 0, 1);
              if (st === 2) st = Atomics.compareExchange(chdr, 0, 2, 1);
              if (st === 0 || st === 2) {
                for (var i = 0, o = 0; i < n; i++, o += 3) { cu8[o] = px[i * 4]; cu8[o + 1] = px[i * 4 + 1]; cu8[o + 2] = px[i * 4 + 2]; }
                chdr[1] = fw; chdr[2] = fh;
                Atomics.store(chdr, 0, 2);
                D('iupwasmCameraFrame', cp);
              }
            }
            cam.raf = v.requestVideoFrameCallback ? v.requestVideoFrameCallback(grab) : requestAnimationFrame(grab);
          };
          v.play().then(function () { cam.raf = v.requestVideoFrameCallback ? v.requestVideoFrameCallback(grab) : requestAnimationFrame(grab); }).catch(cerr);
          stream.getVideoTracks()[0].addEventListener('ended', function () { if (!cam.done) D('iupwasmCameraError', cp, 3); });
        }).catch(function (e) {
          if (cam.done) return;
          if (e && (e.name === 'NotAllowedError' || e.name === 'SecurityError')) D('iupwasmCameraPermission', cp, 0);
          cerr(e);
        });
      } break;
      case 'camstop': {
        var CM2 = globalThis.__iupCam;
        if (CM2 && CM2[c.ihptr]) { CM2[c.ihptr].stop(); delete CM2[c.ihptr]; }
      } break;
      case 'micstart': {
        var mctx = globalThis.__iupMicCtx && globalThis.__iupMicCtx[c.ihptr];
        if (!mctx) break;
        if (!globalThis.__iupMics) globalThis.__iupMics = {};
        var MS = globalThis.__iupMics, mp = c.ihptr, mhdr = new Int32Array(c.sab, 0, 8);
        if (MS[mp]) { MS[mp].stop(); delete MS[mp]; }
        var mic = { stream: null, src: null, node: null, done: 0 };
        mic.stop = function () {
          mic.done = 1;
          if (mic.node) { mic.node.disconnect(); mic.node = null; }
          if (mic.src) { mic.src.disconnect(); mic.src = null; }
          if (mic.stream) { mic.stream.getTracks().forEach(function (t) { t.stop(); }); mic.stream = null; }
        };
        MS[mp] = mic;
        var merr = function (e) {
          var n = e && e.name;
          D('iupwasmMicrophoneError', mp, n === 'NotAllowedError' || n === 'SecurityError' ? 1 : n === 'NotFoundError' || n === 'OverconstrainedError' ? 2 : n === 'NotReadableError' || n === 'AbortError' ? 3 : 0);
        };
        globalThis.__iupMediaPick('audioinput', c.device).then(function (ac) {
          if (!ac) throw { name: 'NotFoundError' };
          ac.channelCount = { ideal: mhdr[3] };
          return navigator.mediaDevices.getUserMedia({ audio: ac, video: false });
        }).then(function (stream) {
          if (mic.done) { stream.getTracks().forEach(function (t) { t.stop(); }); return; }
          D('iupwasmMicrophonePermission', mp, 1);
          mic.stream = stream;
          if (!mctx.__iupCapture) mctx.__iupCapture = mctx.audioWorklet.addModule(URL.createObjectURL(new Blob([globalThis.__iupCaptureWorklet], { type: 'text/javascript' })));
          mctx.__iupCapture.then(function () {
            if (mic.done) return;
            mic.src = mctx.createMediaStreamSource(stream);
            mic.node = new AudioWorkletNode(mctx, 'iup-capture', { numberOfInputs: 1, numberOfOutputs: 1, outputChannelCount: [1], channelCount: mhdr[3], channelCountMode: 'explicit', processorOptions: { sab: c.sab } });
            mic.node.port.onmessage = function () { D('iupwasmMicrophoneSamples', mp); };
            mic.src.connect(mic.node);
            mic.node.connect(mctx.destination);
            mctx.resume().catch(function () {});
          }).catch(merr);
          stream.getAudioTracks()[0].addEventListener('ended', function () { if (!mic.done) D('iupwasmMicrophoneError', mp, 3); });
        }).catch(function (e) {
          if (mic.done) return;
          if (e && (e.name === 'NotAllowedError' || e.name === 'SecurityError')) D('iupwasmMicrophonePermission', mp, 0);
          merr(e);
        });
      } break;
      case 'micstop': {
        var MS2 = globalThis.__iupMics, MC2 = globalThis.__iupMicCtx;
        if (MS2 && MS2[c.ihptr]) { MS2[c.ihptr].stop(); delete MS2[c.ihptr]; }
        if (MC2 && MC2[c.ihptr]) { MC2[c.ihptr].close().catch(function () {}); delete MC2[c.ihptr]; }
      } break;
      case 'notifyshow': {
        if (typeof Notification !== 'undefined') {
          if (!globalThis.__iupNotify) globalThis.__iupNotify = { map: {} };
          var nmake = function () {
            var nopt = { body: c.body, silent: !!c.silent };
            var nimg = c.imgId && globalThis.__iupImg ? globalThis.__iupImg.map[c.imgId] : null;
            if (nimg && nimg.url) nopt.icon = nimg.url;
            var n = new Notification(c.title, nopt);
            globalThis.__iupNotify.map[c.id] = n;
            n.onclick = function () { D('iupwasmNotifyEvent', c.ihptr, c.id, 0); };
            n.onclose = function () { D('iupwasmNotifyEvent', c.ihptr, c.id, 1); delete globalThis.__iupNotify.map[c.id]; };
            n.onerror = function () { D('iupwasmNotifyEvent', c.ihptr, c.id, 2); };
          };
          if (Notification.permission === 'granted') nmake();
          else if (Notification.permission !== 'denied') Notification.requestPermission().then(function (p) { if (p === 'granted') nmake(); });
        }
      } break;
      case 'notifyclose': {
        var nm = globalThis.__iupNotify;
        if (nm && nm.map[c.id]) { nm.map[c.id].close(); delete nm.map[c.id]; }
      } break;
      case 'dragsource': {
        if (el) {
          el.draggable = !!c.enable;
          if (c.enable && !el.__iupDragWired) {
            el.__iupDragWired = 1;
            var dsid = c.id;
            el.addEventListener('dragstart', function (e) {
              e.dataTransfer.setData('text/plain', String(dsid)); e.dataTransfer.effectAllowed = 'copyMove';
              var dxy = elXY(el, e);
              D('iupwasmDndDragBegin', dsid, dxy[0], dxy[1]);
            });
            el.addEventListener('dragend', function (e) { D('iupwasmDndDragEnd', dsid, e.dataTransfer.dropEffect === 'move' ? 1 : 0); });
          }
        }
      } break;
      case 'droptarget': {
        if (el && c.enable && !el.__iupDropWired) {
          el.__iupDropWired = 1;
          var dtid = c.id;
          el.addEventListener('dragover', function (e) { e.preventDefault(); var oxy = elXY(el, e); D('iupwasmDndDropMotion', dtid, oxy[0], oxy[1], mmods(e)); });
          el.addEventListener('drop', function (e) {
            e.preventDefault();
            var s = e.dataTransfer.getData('text/plain') || '';
            var dxy2 = elXY(el, e), dx = dxy2[0], dy = dxy2[1];
            var sid = parseInt(s, 10);
            // an inner drag carries its source id; anything else is text dropped from outside
            if (sid && globalThis.__iup.els[sid]) D('iupwasmDndTransfer', sid, dtid, 0, dx, dy);
            else Dt('iupwasmDndDrop', ['number', 'string', 'number', 'number', 'number'], [dtid, s, new TextEncoder().encode(s).length, dx, dy]);
          });
        }
      } break;
      case 'dropfilestarget': {
        if (el && !el.__iupDropFilesWired) {
          el.__iupDropFilesWired = 1;
          var dftid = c.id;
          el.addEventListener('dragover', function (e) { e.preventDefault(); });
          el.addEventListener('drop', function (e) {
            if (!e.dataTransfer.files || !e.dataTransfer.files.length) return;
            e.preventDefault();
            var dfxy = elXY(el, e), dfx = dfxy[0], dfy = dfxy[1], files = e.dataTransfer.files;
            for (var i = 0; i < files.length; i++) Dt('iupwasmDndDropFile', ['number', 'string', 'number', 'number', 'number'], [dftid, files[i].name, files.length - 1 - i, dfx, dfy]);
          });
        }
      } break;
      case 'websetup': {
        if (el) iupWebInit(el, c.id);
      } break;
      case 'webseturl': {
        if (el) {
          if (el.hasAttribute('srcdoc')) iupWebLoad(el, c.id, c.url, null);
          else { el.setAttribute('sandbox', 'allow-scripts allow-forms allow-popups allow-modals'); el.src = c.url; }
        }
      } break;
      case 'websethtml': {
        if (el) {
          if (el.hasAttribute('src')) iupWebLoad(el, c.id, null, c.html);
          else el.srcdoc = c.html;
        }
      } break;
      case 'webnavigate': {
        if (el) { el.__iupAllow = c.url; try { el.contentWindow.location.href = c.url; } catch (e) { el.__iupAllow = null; } }
      } break;
      case 'webreload': {
        if (el) { try { el.contentWindow.location.reload(); } catch (e) { if (el.src) el.src = el.src; } }
      } break;
      case 'webstop': {
        if (el) { try { el.contentWindow.stop(); } catch (e) {} }
      } break;
      case 'webgo': {
        if (el) { try { el.contentWindow.history.go(c.n); } catch (e) {} }
      } break;
      case 'webprint': {
        if (el) { try { el.contentWindow.focus(); el.contentWindow.print(); } catch (e) {} }
      } break;
      case 'webzoom': {
        if (el) el.style.zoom = (c.percent / 100);
      } break;
      case 'webdesignmode': {
        if (el) { el.__iupEdit = !!c.on; if (c.on) el.__iupDirty = false; try { el.contentDocument.designMode = c.on ? 'on' : 'off'; } catch (e) {} }
      } break;
      case 'webcleardirty': {
        if (el) el.__iupDirty = false;
      } break;
      case 'webexec': {
        if (el) { try { el.contentDocument.execCommand(c.cmd, false, c.val != null ? c.val : null); } catch (e) {} }
      } break;
      case 'websetinner': {
        if (el) { try { var n = el.contentDocument.getElementById(c.elemId); if (n) n.innerText = c.text; } catch (e) {} }
      } break;
      case 'websetattr': {
        if (el) { try { var n = el.contentDocument.getElementById(c.elemId); if (n) n.setAttribute(c.name, c.val); } catch (e) {} }
      } break;
      case 'webfind': {
        if (el) { try { var t = window.prompt('Find:'); if (t) el.contentWindow.find(t); } catch (e) {} }
      } break;
      case 'treecreate': {
        if (!globalThis.__iupTree) globalThis.__iupTree = { nodes: {}, next: 1 };
        var te = document.createElement('div');
        te.style.position = 'absolute'; te.style.boxSizing = 'border-box'; te.style.overflow = 'auto';
        te.style.border = '1px solid var(--iup-bd)'; te.style.background = 'var(--iup-txtbg)'; te.tabIndex = 0; te.style.outline = 'none';
        els[c.id] = te; te.dataset.iupId = c.id; te.__iupTreeFocus = 0;
      } break;
      case 'treedndsrc':
      case 'treedndtgt': {
        var tdt = els[c.id];
        if (tdt) {
          if (c.op === 'treedndsrc') { tdt.__iupDndSrc = !!c.on; for (var tdi = 0; tdi < tdt.children.length; tdi++) tdt.children[tdi].draggable = !!c.on; }
          if (c.op === 'treedndtgt') tdt.__iupDndDrop = !!c.on;
          if (!tdt.__iupTreeDndWired) {
            tdt.__iupTreeDndWired = 1; var tdid = c.id;
            tdt.addEventListener('dragstart', function (e) {
              if (!tdt.__iupDndSrc) return;
              globalThis.__iupTreeDnd = { srcId: tdid, srcY: Math.round(e.clientY - tdt.getBoundingClientRect().top) };
              if (e.dataTransfer) { e.dataTransfer.effectAllowed = 'copyMove'; e.dataTransfer.setData('text/plain', 'IUPTREE'); }
            });
            tdt.addEventListener('dragover', function (e) { if (tdt.__iupDndDrop) { e.preventDefault(); if (e.dataTransfer) e.dataTransfer.dropEffect = e.ctrlKey ? 'copy' : 'move'; } });
            tdt.addEventListener('drop', function (e) {
              if (!tdt.__iupDndDrop) return;
              e.preventDefault();
              var s = globalThis.__iupTreeDnd; globalThis.__iupTreeDnd = null;
              if (s) D('iupwasmDndTransfer', s.srcId, tdid, s.srcY, 0, Math.round(e.clientY - tdt.getBoundingClientRect().top));
            });
          }
        }
      } break;
      case 'treereflow': {
        var tree = els[c.id];
        if (tree) {
          var rows = tree.children, hideBelowDepth = 1e9;
          for (var i = 0; i < rows.length; i++) {
            var r = rows[i];
            if (r.__iupDepth > hideBelowDepth) { r.style.display = 'none'; continue; }
            r.style.display = 'flex'; hideBelowDepth = 1e9;
            if (r.__iupKind === 0 && !r.__iupExpanded) hideBelowDepth = r.__iupDepth;
          }
        }
      } break;
      case 'treeaddnode': {
        var tree = els[c.id];
        if (tree) {
          var T = globalThis.__iupTree;
          var treeId = c.id, rowId = c.rowId;
          var row = buildTreeRow(tree, treeId, rowId, c.isBranch, c.title);
          var depth, parent, insertBefore = null;
          if (c.kindPrev === -1) { depth = 0; parent = 0; }
          else {
            var prev = T.nodes[c.prevRowId];
            if (c.kindPrev === 0 && c.add) { depth = prev.__iupDepth + 1; parent = c.prevRowId; insertBefore = prev.nextSibling; }
            else {
              depth = prev.__iupDepth; parent = prev.__iupParent;
              var ref = prev, n = prev.nextSibling;
              while (n && n.__iupDepth > prev.__iupDepth) { ref = n; n = n.nextSibling; }
              insertBefore = ref.nextSibling;
            }
          }
          row.__iupDepth = depth; row.__iupParent = parent;
          row.__iupIndent.style.width = (depth * (tree.__iupIndentPx || 16)) + 'px';
          if (tree.__iupSpacing) { row.style.paddingTop = (1 + tree.__iupSpacing) + 'px'; row.style.paddingBottom = (1 + tree.__iupSpacing) + 'px'; }
          if (insertBefore) tree.insertBefore(row, insertBefore); else tree.appendChild(row);
          T.nodes[rowId] = row;
          if (tree.__iupImgLeaf || tree.__iupImgCollapsed || tree.__iupImgExpanded) treeNodeIcon(row);
          apply({ op: 'treereflow', id: treeId });
        }
      } break;
      case 'treeindent': {
        var tin = els[c.id];
        if (tin) { tin.__iupIndentPx = c.px; var tinr = tin.children; for (var i = 0; i < tinr.length; i++) if (tinr[i].__iupIndent) tinr[i].__iupIndent.style.width = (tinr[i].__iupDepth * c.px) + 'px'; }
      } break;
      case 'treespacing': {
        var tsp = els[c.id];
        if (tsp) { tsp.__iupSpacing = c.px; var tspr = tsp.children; for (var i = 0; i < tspr.length; i++) { tspr[i].style.paddingTop = (1 + c.px) + 'px'; tspr[i].style.paddingBottom = (1 + c.px) + 'px'; } }
      } break;
      case 'treetopitem': {
        var tti = els[c.id], ttir = globalThis.__iupTree.nodes[c.rowId];
        if (tti && ttir) tti.scrollTop = ttir.offsetTop;
      } break;
      case 'treetitlefont': {
        var ttf = globalThis.__iupTree.nodes[c.rowId];
        if (ttf && ttf.__iupTitleEl) ttf.__iupTitleEl.style.font = c.css;
      } break;
      case 'treesettitle': {
        var tr = globalThis.__iupTree.nodes[c.rowId];
        if (tr) tr.__iupTitleEl.textContent = c.title;
      } break;
      case 'treecolor': {
        var tcr = globalThis.__iupTree.nodes[c.rowId];
        if (tcr) tcr.__iupTitleEl.style.color = c.color;
      } break;
      case 'treenodeimage': {
        var tnr = globalThis.__iupTree.nodes[c.rowId];
        if (tnr) { tnr.__iupImg = c.imgId || 0; treeNodeIcon(tnr); }
      } break;
      case 'treenodeimageexp': {
        var tnre = globalThis.__iupTree.nodes[c.rowId];
        if (tnre) { tnre.__iupImgExpanded = c.imgId || 0; treeNodeIcon(tnre); }
      } break;
      case 'treedefimage': {
        var tdi = els[c.id];
        if (tdi) {
          if (c.which === 0) tdi.__iupImgLeaf = c.imgId || 0;
          else if (c.which === 1) tdi.__iupImgCollapsed = c.imgId || 0;
          else tdi.__iupImgExpanded = c.imgId || 0;
          var tdir = tdi.children; for (var i = 0; i < tdir.length; i++) treeNodeIcon(tdir[i]);
        }
      } break;
      case 'treeexpandall': {
        var tea = els[c.id];
        if (tea) {
          var trows = tea.children;
          for (var ti = 0; ti < trows.length; ti++) {
            var tr2 = trows[ti];
            if (tr2.__iupKind === 0) { tr2.__iupExpanded = c.expand ? 1 : 0; if (tr2.__iupExpEl) tr2.__iupExpEl.textContent = c.expand ? String.fromCharCode(0x25BE) : String.fromCharCode(0x25B8); treeNodeIcon(tr2); }
          }
          apply({ op: 'treereflow', id: c.id });
        }
      } break;
      case 'treesetstate': {
        var tr = globalThis.__iupTree.nodes[c.rowId];
        if (tr && tr.__iupKind === 0) {
          tr.__iupExpanded = c.expanded;
          tr.__iupExpEl.textContent = c.expanded ? String.fromCharCode(0x25BE) : String.fromCharCode(0x25B8);
          treeNodeIcon(tr);
          apply({ op: 'treereflow', id: c.id });
        }
      } break;
      case 'treefocus': {
        var tree = els[c.id];
        if (tree) {
          var pf = globalThis.__iupTree.nodes[tree.__iupTreeFocus];
          if (pf && !pf.__iupMarked) pf.style.background = '';
          var tr = globalThis.__iupTree.nodes[c.rowId];
          if (tr) { if (!tr.__iupMarked) tr.style.background = 'var(--iup-accent-bg)'; tr.scrollIntoView({ block: 'nearest' }); }
          tree.__iupTreeFocus = c.rowId;
        }
      } break;
      case 'treemark': {
        var tmk = els[c.id], tmr = globalThis.__iupTree.nodes[c.rowId];
        if (tmr) { tmr.__iupMarked = c.on ? 1 : 0; tmr.style.background = (c.on || (tmk && tmk.__iupTreeFocus === c.rowId)) ? 'var(--iup-accent-bg)' : ''; }
      } break;
      case 'treemarkclear': {
        var tmc = els[c.id];
        if (tmc) { var tmch = tmc.children; for (var i = 0; i < tmch.length; i++) { tmch[i].__iupMarked = 0; tmch[i].style.background = (tmc.__iupTreeFocus === tmch[i].__iupRowId) ? 'var(--iup-accent-bg)' : ''; } }
      } break;
      case 'treeshowtoggle': {
        var tsht = els[c.id]; if (tsht) tsht.__iupShowToggle = c.mode;
      } break;
      case 'treetogglevalue': {
        var ttvr = globalThis.__iupTree.nodes[c.rowId];
        if (ttvr && ttvr.__iupChk) {
          if (c.state === -1) ttvr.__iupChk.indeterminate = true;
          else { ttvr.__iupChk.indeterminate = false; ttvr.__iupChk.checked = c.state === 1; }
          ttvr.__iupChk.__iup3Prev = c.state;
        }
      } break;
      case 'treetogglevisible': {
        var ttvisr = globalThis.__iupTree.nodes[c.rowId];
        if (ttvisr && ttvisr.__iupChk) {
          var ttvc = ttvisr.__iupChk;
          ttvc.__iupHidden = !c.on;
          if (c.on) { ttvc.style.display = ''; ttvc.disabled = false; ttvc.indeterminate = ttvc.__iup3Prev === -1; }
          else if (c.e3) { ttvc.style.display = ''; ttvc.disabled = true; ttvc.indeterminate = true; }
          else ttvc.style.display = 'none';
        }
      } break;
      case 'treecopymove': {
        var T = globalThis.__iupTree;
        var srcTree = els[c.srcTree], dstTree = els[c.dstTree];
        var src = T.nodes[c.srcRowId], dst = T.nodes[c.dstRowId];
        if (srcTree && dstTree && src && dst) {
          var sub = [src], sn = src.nextElementSibling;
          while (sn && sn.__iupDepth > src.__iupDepth) { sub.push(sn); sn = sn.nextElementSibling; }
          var delta = (dst.__iupDepth + (c.asChild ? 1 : 0)) - src.__iupDepth;
          var insertBefore;
          if (c.asChild) insertBefore = dst.nextElementSibling;
          else { var dn = dst.nextElementSibling; while (dn && dn.__iupDepth > dst.__iupDepth) dn = dn.nextElementSibling; insertBefore = dn; }
          var indentPx = dstTree.__iupIndentPx || 16;
          if (c.isCopy) {
            var map = {};
            for (var i = 0; i < sub.length; i++) {
              var s = sub[i], nrId = c.base + i;
              var nr = buildTreeRow(dstTree, c.dstTree, nrId, s.__iupKind === 0, s.__iupTitleEl.textContent);
              nr.__iupDepth = s.__iupDepth + delta;
              nr.__iupExpanded = s.__iupExpanded;
              if (s.__iupKind === 0) nr.__iupExpEl.textContent = s.__iupExpanded ? String.fromCharCode(0x25BE) : String.fromCharCode(0x25B8);
              nr.__iupParent = (i === 0) ? (c.asChild ? c.dstRowId : dst.__iupParent) : (map[s.__iupParent] || 0);
              nr.__iupImg = s.__iupImg || 0; nr.__iupImgExpanded = s.__iupImgExpanded || 0;
              nr.__iupTitleEl.style.color = s.__iupTitleEl.style.color; nr.__iupTitleEl.style.font = s.__iupTitleEl.style.font;
              nr.__iupIndent.style.width = (nr.__iupDepth * indentPx) + 'px';
              if (dstTree.__iupSpacing) { nr.style.paddingTop = (1 + dstTree.__iupSpacing) + 'px'; nr.style.paddingBottom = (1 + dstTree.__iupSpacing) + 'px'; }
              treeNodeIcon(nr);
              map[s.__iupRowId] = nrId;
              if (insertBefore) dstTree.insertBefore(nr, insertBefore); else dstTree.appendChild(nr);
              T.nodes[nrId] = nr;
            }
          } else {
            for (var i = 0; i < sub.length; i++) {
              var s = sub[i];
              s.__iupDepth += delta;
              if (i === 0) s.__iupParent = c.asChild ? c.dstRowId : dst.__iupParent;
              s.__iupIndent.style.width = (s.__iupDepth * indentPx) + 'px';
              if (insertBefore) dstTree.insertBefore(s, insertBefore); else dstTree.appendChild(s);
            }
          }
          apply({ op: 'treereflow', id: c.dstTree });
          if (c.srcTree !== c.dstTree) apply({ op: 'treereflow', id: c.srcTree });
        }
      } break;
      case 'treedel': {
        var T = globalThis.__iupTree, tr = T.nodes[c.rowId];
        if (tr) {
          var drows = [tr], dn = tr.nextSibling;
          while (dn && dn.__iupDepth > tr.__iupDepth) { drows.push(dn); dn = dn.nextSibling; }
          for (var i = 0; i < drows.length; i++) { delete T.nodes[drows[i].__iupRowId]; drows[i].remove(); }
          apply({ op: 'treereflow', id: c.id });
        }
      } break;
      case 'treestartrename': {
        var tr = globalThis.__iupTree.nodes[c.rowId];
        if (tr) {
          var treeId = c.id, rowId = c.rowId;
          var rttl = tr.__iupTitleEl, old = rttl.textContent;
          var inp = document.createElement('input');
          inp.value = (c.text !== undefined) ? c.text : old; inp.style.font = 'inherit'; inp.style.width = '10em';
          rttl.textContent = ''; rttl.appendChild(inp);
          inp.focus(); inp.select();
          var done = 0, viaEnter = 0;
          // RENAME_CB can veto, so the model writes the final title back through 'treesettitle'
          var commit = function () {
            if (done) return; done = 1;
            rttl.textContent = inp.value;
            Dt('iupwasmTreeRenameEnd', ['number', 'number', 'string', 'number'], [treeId, rowId, inp.value, viaEnter]);
          };
          inp.addEventListener('blur', commit);
          inp.addEventListener('keydown', function (e) {
            if (e.key === 'Enter') { e.preventDefault(); viaEnter = 1; inp.blur(); }
            else if (e.key === 'Escape') { done = 1; rttl.textContent = old; }
            e.stopPropagation();
          });
        }
      } break;
      }
    };
    apply.__iupReal = true;
    globalThis.__iupSensorAvailable = function (type) {
  if (typeof window === 'undefined' || (typeof isSecureContext !== 'undefined' && !isSecureContext)) return 0;
  if (type === -1) return (globalThis.DeviceMotionEvent && typeof DeviceMotionEvent.requestPermission === 'function') ? 1 : 0;
  var name = { 0: 'Accelerometer', 1: 'Gyroscope', 2: 'Magnetometer', 3: 'GravitySensor', 4: 'LinearAccelerationSensor' }[type];
  if (name && typeof globalThis[name] === 'function') return 1;
  if (type === 2) return 0;
  return (type === 5 || type === 6 ? 'ondeviceorientation' in window : 'ondevicemotion' in window) ? 1 : 0;
};

globalThis.__iupApply = apply;

globalThis.__iupPrintPages = function (req) {
  var paper = (req.letter ? 'letter' : 'A4') + (req.landscape ? ' landscape' : ' portrait');
  var old = document.getElementById('iup-print-frame');
  if (old) old.remove();
  var frame = document.createElement('iframe');
  frame.id = 'iup-print-frame';
  frame.style.cssText = 'position:fixed;right:0;bottom:0;width:0;height:0;border:0';
  document.body.appendChild(frame);
  var doc = frame.contentDocument;
  doc.open();
  doc.write('<!doctype html><html><head><meta charset="utf-8"><title></title><style>' +
    '@page{size:' + paper + ';margin:0.5in}html,body{margin:0;padding:0}' +
    '.iup-page{overflow:hidden;break-after:page}.iup-page:last-child{break-after:auto}' +
    '.iup-page svg{display:block;max-width:100%;max-height:100%;width:auto;height:auto}' +
    '</style></head><body>' + req.html + '</body></html>');
  doc.close();
  doc.title = req.title;
  var win = frame.contentWindow;
  var done = function () { if (frame.parentNode) frame.parentNode.removeChild(frame); };
  win.addEventListener('afterprint', function () { setTimeout(done, 0); });
  win.focus();
  win.print();
  return 0;
};

globalThis.__iupAudioOpen = function (slot, sink) {
  var all = globalThis.__iupAudio = globalThis.__iupAudio || {};
  var A = all[slot];
  if (A && A.ctx) return A.ctx.sampleRate | 0;
  var AC = globalThis.AudioContext || globalThis.webkitAudioContext;
  if (!AC || typeof AudioWorkletNode === 'undefined' || typeof SharedArrayBuffer === 'undefined') return 0;
  A = all[slot] = {};
  try { A.ctx = new AC(); } catch (e) { delete all[slot]; return 0; }
  if (!A.ctx.audioWorklet) { A.ctx.close(); delete all[slot]; return 0; }
  if (sink && A.ctx.setSinkId) A.ctx.setSinkId(sink).catch(function () {});
  return A.ctx.sampleRate | 0;
};

// "id<TAB>label" lines of the audio outputs a page can select, or null
globalThis.__iupAudioOutputs = function () {
  if (!navigator.mediaDevices || !navigator.mediaDevices.enumerateDevices) return null;
  return navigator.mediaDevices.enumerateDevices().then(function (list) {
    var lines = [], n = 0;
    for (var i = 0; i < list.length; i++)
      if (list[i].kind === 'audiooutput' && list[i].deviceId && list[i].deviceId !== 'default' && list[i].deviceId !== 'communications')
        lines.push(list[i].deviceId + '\t' + (list[i].label || ('Audio output ' + (++n))));
    return lines.length ? lines.join('\n') : null;
  }).catch(function () { return null; });
};

// runs inside the AudioWorklet: drains the shared ring, asks the app for more when half empty
globalThis.__iupAudioWorklet = "class IupAudio extends AudioWorkletProcessor {\n" +
  "constructor(o) { super(); var sab = o.processorOptions.sab; this.hdr = new Int32Array(sab, 0, 8); this.buf = new Float32Array(sab, 32); this.asked = -1; this.seen = 0; }\n" +
  "process(inputs, outputs) {\n" +
  "  var out = outputs[0], ch = this.hdr[3], cap = this.hdr[2], n = out[0].length;\n" +
  "  var r = Atomics.load(this.hdr, 0), w = Atomics.load(this.hdr, 1), avail = (w - r) | 0, take = Math.min(avail, n), i, k;\n" +
  "  for (i = 0; i < take; i++) { var p = ((r + i) & (cap - 1)) * ch; for (k = 0; k < out.length; k++) out[k][i] = this.buf[p + (k < ch ? k : ch - 1)]; }\n" +
  "  for (; i < n; i++) for (k = 0; k < out.length; k++) out[k][i] = 0;\n" +
  "  Atomics.store(this.hdr, 0, (r + take) | 0);\n" +
  "  if (w !== this.seen) { this.seen = w; this.asked = -1; }\n" +
  "  if (avail - take < cap / 2 && (this.asked < 0 || currentTime - this.asked > 0.1)) { this.asked = currentTime; this.port.postMessage(0); }\n" +
  "  return true;\n" +
  "}\n" +
  "}\n" +
  "registerProcessor('iup-audio', IupAudio);\n";

globalThis.__iupCameraAvailable = function () {
  if (typeof navigator === 'undefined' || typeof SharedArrayBuffer === 'undefined') return 0;
  if (typeof isSecureContext !== 'undefined' && !isSecureContext) return 0;
  return (navigator.mediaDevices && navigator.mediaDevices.getUserMedia) ? 1 : 0;
};

globalThis.__iupMicrophoneAvailable = function () {
  if (!globalThis.__iupCameraAvailable() || typeof AudioWorkletNode === 'undefined') return 0;
  return (globalThis.AudioContext || globalThis.webkitAudioContext) ? 1 : 0;
};

globalThis.__iupMicrophoneOpen = function (ihptr, rate) {
  var AC = globalThis.AudioContext || globalThis.webkitAudioContext, ctx;
  if (!AC) return 0;
  try { ctx = new AC({ sampleRate: rate }); } catch (e) { try { ctx = new AC(); } catch (e2) { return 0; } }
  if (!ctx.audioWorklet) { ctx.close(); return 0; }
  if (!globalThis.__iupMicCtx) globalThis.__iupMicCtx = {};
  if (globalThis.__iupMicCtx[ihptr]) globalThis.__iupMicCtx[ihptr].close().catch(function () {});
  globalThis.__iupMicCtx[ihptr] = ctx;
  return ctx.sampleRate | 0;
};

// runs inside the AudioWorklet: fills the shared ring with 16-bit frames, tells the app every 2048 frames
globalThis.__iupCaptureWorklet = "class IupCapture extends AudioWorkletProcessor {\n" +
  "constructor(o) { super(); var sab = o.processorOptions.sab; this.hdr = new Int32Array(sab, 0, 8); this.buf = new Int16Array(sab, 32); this.acc = 0; }\n" +
  "process(inputs) {\n" +
  "  var inp = inputs[0]; if (!inp || !inp.length) return true;\n" +
  "  var ch = this.hdr[3], cap = this.hdr[2], n = inp[0].length;\n" +
  "  var r = Atomics.load(this.hdr, 0), w = Atomics.load(this.hdr, 1), take = Math.min(n, cap - ((w - r) | 0)), i, k;\n" +
  "  for (i = 0; i < take; i++) { var p = ((w + i) & (cap - 1)) * ch; for (k = 0; k < ch; k++) { var v = inp[k < inp.length ? k : inp.length - 1][i]; this.buf[p + k] = (v < -1 ? -1 : v > 1 ? 1 : v) * 32767; } }\n" +
  "  Atomics.store(this.hdr, 1, (w + take) | 0);\n" +
  "  this.acc += take;\n" +
  "  if (this.acc >= 2048) { this.acc = 0; this.port.postMessage(0); }\n" +
  "  return true;\n" +
  "}\n" +
  "}\n" +
  "registerProcessor('iup-capture', IupCapture);\n";

globalThis.__iupMediaDevices = function (kind, label) {
  return navigator.mediaDevices.enumerateDevices().then(function (list) {
    var names = [];
    for (var i = 0; i < list.length; i++)
      if (list[i].kind === kind) names.push(list[i].label || (label + ' ' + (names.length + 1)));
    return names.length ? names.join('\n') : null;
  }).catch(function () { return null; });
};

globalThis.__iupMediaPermission = function (name) {
  if (!navigator.permissions || !navigator.permissions.query) return 'PROMPT';
  return navigator.permissions.query({ name: name }).then(function (st) {
    return st.state === 'granted' ? 'GRANTED' : st.state === 'denied' ? 'DENIED' : 'PROMPT';
  }).catch(function () { return 'PROMPT'; });
};

globalThis.__iupMediaPick = function (kind, index) {
  return navigator.mediaDevices.enumerateDevices().then(function (list) {
    var devs = list.filter(function (d) { return d.kind === kind; });
    if (devs[index] && devs[index].deviceId) return { deviceId: { exact: devs[index].deviceId } };
    return index === 0 ? {} : null;
  });
};

    if (typeof window !== 'undefined' && !globalThis.__iupResizeWired) {
      globalThis.__iupResizeWired = 1;
      window.addEventListener('resize', function () {
        var vw = window.innerWidth, vh = window.innerHeight;
        for (var id in els) {
          var de = els[id];
          if (!de || !de.__iupViewportFill || de.style.display === 'none') continue;
          de.style.width = vw + 'px'; de.style.height = vh + 'px';
          D('iupwasmDialogResize', parseInt(id), vw, vh);
        }
      });
    }

    globalThis.__iupRead = function (req) {
      var el = els[req.id];
      switch (req.op) {
      case 'elemrect': {
        if (!el) return [0, 0, 0, 0];
        var r = el.getBoundingClientRect();
        return [Math.round(r.left), Math.round(r.top), Math.round(r.width), Math.round(r.height)];
      } break;
      case 'elemscreen': {
        if (!el) return [0, 0];
        var rs = el.getBoundingClientRect();
        return [Math.round(rs.left), Math.round(rs.top)];
      } break;
      case 'measuremarkup': {
        var mm = globalThis.__iupMarkupProbe;
        if (!mm) {
          mm = document.createElement('span');
          mm.style.position = 'absolute'; mm.style.visibility = 'hidden'; mm.style.whiteSpace = 'nowrap';
          document.body.appendChild(mm); globalThis.__iupMarkupProbe = mm;
        }
        mm.style.font = req.css; mm.innerHTML = req.html;
        return [mm.offsetWidth, mm.offsetHeight || 16];
      } break;
      case 'inputvalue': {
        return el ? (el.value || '') : '';
      } break;
      case 'tabsgetcurrent': {
        return el && el.__iupTabs ? el.__iupCurrent : -1;
      } break;
      case 'listxy2pos': {
        var lxs = el && el.__iupOpts;
        if (!lxs || !lxs.options || !lxs.options.length) return 0;
        var lvy = el.getBoundingClientRect().top + req.y;
        for (var lxi = 0; lxi < lxs.options.length; lxi++) if (lvy <= lxs.options[lxi].getBoundingClientRect().bottom) return lxi + 1;
        return lxs.options.length;
      } break;
      case 'textxy2pos': {
        if (!el) return -1;
        var tr = el.getBoundingClientRect(), tcx = tr.left + req.x, tcy = tr.top + req.y;
        var thit = function () {
          if (document.caretRangeFromPoint) { var cr = document.caretRangeFromPoint(tcx, tcy); return cr ? [cr.startContainer, cr.startOffset] : null; }
          var cp = document.caretPositionFromPoint ? document.caretPositionFromPoint(tcx, tcy) : null;
          return cp ? [cp.offsetNode, cp.offset] : null;
        };
        if (el.tagName !== 'INPUT' && el.tagName !== 'TEXTAREA') {
          var th = thit();
          if (!th || !el.contains(th[0]) || !el.__iupDomToPos) return -1;
          return iupU2C(el.value, el.__iupDomToPos(th[0], th[1]));
        }
        // form fields have no point to caret query, so a mirror div with the same text layout answers it
        var tcs = getComputedStyle(el), tm = document.createElement('div');
        ['fontFamily', 'fontSize', 'fontWeight', 'fontStyle', 'letterSpacing', 'wordSpacing', 'textTransform', 'textIndent', 'textAlign',
         'lineHeight', 'paddingTop', 'paddingRight', 'paddingBottom', 'paddingLeft', 'borderTopWidth', 'borderRightWidth',
         'borderBottomWidth', 'borderLeftWidth', 'borderStyle', 'boxSizing', 'tabSize', 'overflowWrap', 'wordBreak', 'overflowX', 'overflowY'].forEach(function (p) { tm.style[p] = tcs[p]; });
        tm.style.position = 'fixed'; tm.style.margin = '0'; tm.style.opacity = '0'; tm.style.zIndex = '2147483647';
        tm.style.left = tr.left + 'px'; tm.style.top = tr.top + 'px'; tm.style.width = tr.width + 'px'; tm.style.height = tr.height + 'px';
        var tval = el.type === 'password' ? '\u2022'.repeat(el.value.length) : el.value;
        if (el.tagName === 'INPUT') {
          tm.style.whiteSpace = 'pre'; tm.style.overflow = 'hidden';
          tm.style.lineHeight = (el.clientHeight - parseFloat(tcs.paddingTop) - parseFloat(tcs.paddingBottom)) + 'px';
          tcy = tr.top + tr.height / 2;
        } else {
          tm.style.whiteSpace = 'pre-wrap';
        }
        tm.textContent = tval;
        document.body.appendChild(tm);
        tm.scrollTop = el.scrollTop; tm.scrollLeft = el.scrollLeft;
        var tmh = thit();
        document.body.removeChild(tm);
        if (!tmh || !tm.contains(tmh[0])) return -1;
        return iupU2C(el.value, tmh[0] === tm ? (tmh[1] ? tval.length : 0) : tmh[1]);
      } break;
      case 'treexy2row': {
        if (!el) return 0;
        var txvy = el.getBoundingClientRect().top + req.y, txlast = 0;
        for (var txi = 0; txi < el.children.length; txi++) {
          var txr = el.children[txi];
          if (txr.style.display === 'none') continue;
          txlast = txr.__iupRowId;
          if (txvy <= txr.getBoundingClientRect().bottom) return txr.__iupRowId;
        }
        return txlast;
      } break;
      case 'togglevalue': {
        if (el && el.__iupInput && el.__iupInput.indeterminate) return -1;
        return (el && el.__iupInput && el.__iupInput.checked) ? 1 : 0;
      } break;
      case 'viewport': {
        return [window.innerWidth || 800, window.innerHeight || 600];
      } break;
      case 'cursorpos': {
        var cm = globalThis.__iupMouse || [0, 0];
        return [Math.round(cm[0]), Math.round(cm[1])];
      } break;
      case 'keystate': {
        return globalThis.__iupMods || 0;
      } break;
      case 'fullsize': {
        return [screen.width || window.innerWidth || 800, screen.height || window.innerHeight || 600];
      } break;
      case 'screendpi': {
        return Math.round((window.devicePixelRatio || 1) * 96);
      } break;
      case 'virtualscreen': {
        return [(screen.availLeft || 0) | 0, (screen.availTop || 0) | 0, screen.width || 800, screen.height || 600];
      } break;
      case 'dlgisactive': {
        return (document.hasFocus() && globalThis.__iupActiveDialog === req.id) ? 1 : 0;
      } break;
      case 'darkmode': {
        return (typeof window !== 'undefined' && window.matchMedia && window.matchMedia('(prefers-color-scheme: dark)').matches) ? 1 : 0;
      } break;
      case 'locavailable': {
        return (typeof navigator !== 'undefined' && navigator.geolocation && (typeof isSecureContext === 'undefined' || isSecureContext)) ? 1 : 0;
      } break;
      case 'senavailable': {
        return globalThis.__iupSensorAvailable(req.type);
      } break;
      case 'audioopen': {
        return globalThis.__iupAudioOpen(req.slot, req.sink);
      } break;
      case 'auddevices': {
        var AC2 = globalThis.AudioContext || globalThis.webkitAudioContext;
        if (!AC2 || !AC2.prototype.setSinkId) return null;
        return globalThis.__iupAudioOutputs();
      } break;
      case 'camavailable': {
        return globalThis.__iupCameraAvailable();
      } break;
      case 'camdevices': {
        if (!globalThis.__iupCameraAvailable()) return null;
        return globalThis.__iupMediaDevices('videoinput', 'Camera');
      } break;
      case 'campermission': {
        return globalThis.__iupMediaPermission('camera');
      } break;
      case 'micavailable': {
        return globalThis.__iupMicrophoneAvailable();
      } break;
      case 'micopen': {
        return globalThis.__iupMicrophoneOpen(req.ihptr, req.rate);
      } break;
      case 'viddevices': {
        if (!HTMLMediaElement.prototype.setSinkId) return null;
        return globalThis.__iupAudioOutputs();
      } break;
      case 'micdevices': {
        if (!globalThis.__iupMicrophoneAvailable()) return null;
        return globalThis.__iupMediaDevices('audioinput', 'Microphone');
      } break;
      case 'micpermission': {
        return globalThis.__iupMediaPermission('microphone');
      } break;
      case 'treedepth': {
        var tdn = globalThis.__iupTree && globalThis.__iupTree.nodes[req.rowId]; return tdn ? tdn.__iupDepth : 0;
      } break;
      case 'treechildcount': {
        var tcn = globalThis.__iupTree && globalThis.__iupTree.nodes[req.rowId]; if (!tcn) return 0;
        var tcs = tcn.nextSibling, tcc = 0; while (tcs && tcs.__iupDepth > tcn.__iupDepth) { tcc++; tcs = tcs.nextSibling; } return tcc;
      } break;
      case 'treetitle': {
        var ttn = globalThis.__iupTree && globalThis.__iupTree.nodes[req.rowId]; return ttn ? ttn.__iupTitleEl.textContent : '';
      } break;
      case 'treestate': {
        var tsn = globalThis.__iupTree && globalThis.__iupTree.nodes[req.rowId]; if (!tsn || tsn.__iupKind !== 0) return -1; return tsn.__iupExpanded ? 1 : 0;
      } break;
      case 'treefocus': {
        var tfe = els[req.id]; return tfe ? (tfe.__iupTreeFocus || 0) : 0;
      } break;
      case 'treenav': {
        var tnr = globalThis.__iupTree && globalThis.__iupTree.nodes[req.rowId]; if (!tnr) return 0;
        if (req.mode === 0) return tnr.__iupParent || 0;
        if (req.mode === 1) { var tnn = tnr.nextElementSibling; while (tnn) { if (tnn.__iupDepth < tnr.__iupDepth) return 0; if (tnn.__iupDepth === tnr.__iupDepth) return tnn.__iupRowId; tnn = tnn.nextElementSibling; } return 0; }
        if (req.mode === 2) { var tnp = tnr.previousElementSibling; while (tnp) { if (tnp.__iupDepth < tnr.__iupDepth) return 0; if (tnp.__iupDepth === tnr.__iupDepth) return tnp.__iupRowId; tnp = tnp.previousElementSibling; } return 0; }
        if (req.mode === 3) { if (tnr.__iupDepth === 0) return tnr.parentNode.firstElementChild ? tnr.parentNode.firstElementChild.__iupRowId : 0; var tnpr = globalThis.__iupTree.nodes[tnr.__iupParent]; return (tnpr && tnpr.nextElementSibling) ? tnpr.nextElementSibling.__iupRowId : 0; }
        if (req.mode === 4) { var tnl = tnr, tnm = tnr.nextElementSibling; while (tnm) { if (tnm.__iupDepth < tnr.__iupDepth) break; if (tnm.__iupDepth === tnr.__iupDepth) tnl = tnm; tnm = tnm.nextElementSibling; } return tnl.__iupRowId; }
        return 0;
      } break;
      case 'treerootcount': {
        var trc = els[req.id]; if (!trc) return 0; var trcc = 0, trch = trc.children; for (var i = 0; i < trch.length; i++) if (trch[i].__iupDepth === 0) trcc++; return trcc;
      } break;
      case 'treemarked': {
        var tmn = globalThis.__iupTree && globalThis.__iupTree.nodes[req.rowId]; return (tmn && tmn.__iupMarked) ? 1 : 0;
      } break;
      case 'treetogglevalue': {
        var rttvn = globalThis.__iupTree && globalThis.__iupTree.nodes[req.rowId]; if (!rttvn || !rttvn.__iupChk) return 0; if (rttvn.__iupChk.indeterminate) return -1; return rttvn.__iupChk.checked ? 1 : 0;
      } break;
      case 'treetogglevisible': {
        var rttvisn = globalThis.__iupTree && globalThis.__iupTree.nodes[req.rowId]; return (rttvisn && rttvisn.__iupChk && !rttvisn.__iupChk.__iupHidden && rttvisn.__iupChk.style.display !== 'none') ? 1 : 0;
      } break;
      case 'textvalue': {
        return el ? (el.value || '') : '';
      } break;
      case 'textformatruns': {
        return (el && globalThis.__iupTextRuns) ? globalThis.__iupTextRuns(el) : '';
      } break;
      case 'textcaret': {
        return el ? iupU2C(el.value, el.selectionStart || 0) : 0;
      } break;
      case 'textselpos': {
        return el ? (iupU2C(el.value, el.selectionStart || 0) + ':' + iupU2C(el.value, el.selectionEnd || 0)) : '';
      } break;
      case 'textseltext': {
        return el ? el.value.slice(el.selectionStart || 0, el.selectionEnd || 0) : '';
      } break;
      case 'textcount': {
        return el ? iupU2C(el.value, el.value.length) : 0;
      } break;
      case 'scrollvisible': {
        var sv = el && (el.__iupVal || el);
        if (!sv) return 0;
        return (sv.scrollWidth > sv.clientWidth ? 1 : 0) | (sv.scrollHeight > sv.clientHeight ? 2 : 0);
      } break;
      case 'textlctopos': {
        return el ? iupU2C(el.value, iupLcToPos(el.value, req.lin, req.col)) : (req.col > 0 ? req.col - 1 : 0);
      } break;
      case 'textpostolc': {
        if (!el) return [1, req.pos + 1];
        var tlc = iupPosToLc(el.value, iupC2U(el.value, req.pos)).split(',');
        return [parseInt(tlc[0]), parseInt(tlc[1])];
      } break;
      case 'textcaretlc': {
        return el ? iupPosToLc(el.value, el.selectionStart || 0) : '1,1';
      } break;
      case 'textsellc': {
        if (!el || (el.selectionStart || 0) === (el.selectionEnd || 0)) return '';
        return iupPosToLc(el.value, el.selectionStart || 0) + ':' + iupPosToLc(el.value, el.selectionEnd || 0);
      } break;
      case 'textlinecount': {
        return el ? el.value.split('\n').length : 1;
      } break;
      case 'textlinevalue': {
        if (!el) return '';
        var lv = el.value.split('\n'); var li = el.value.slice(0, el.selectionStart || 0).split('\n').length - 1;
        return lv[li] || '';
      } break;
      case 'listcount': {
        return el ? el.__iupOpts.children.length : 0;
      } break;
      case 'listselindex': {
        return (el && el.__iupOpts.selectedIndex !== undefined) ? el.__iupOpts.selectedIndex : -1;
      } break;
      case 'listmulti': {
        var lms = ''; if (el) { var lmo = el.__iupOpts.options; for (var k = 0; k < lmo.length; k++) lms += lmo[k].selected ? '+' : '-'; } return lms;
      } break;
      case 'listtext': {
        return el ? el.__iupVal.value : '';
      } break;
      case 'listeditcaret': {
        return (el && el.__iupVal) ? iupU2C(el.__iupVal.value, el.__iupVal.selectionStart || 0) : 0;
      } break;
      case 'listeditselpos': {
        return (el && el.__iupVal) ? (iupU2C(el.__iupVal.value, el.__iupVal.selectionStart || 0) + ':' + iupU2C(el.__iupVal.value, el.__iupVal.selectionEnd || 0)) : '';
      } break;
      case 'listeditseltext': {
        return (el && el.__iupVal) ? el.__iupVal.value.slice(el.__iupVal.selectionStart || 0, el.__iupVal.selectionEnd || 0) : '';
      } break;
      case 'listitemtext': {
        return (el && el.__iupOpts.children[req.pos]) ? el.__iupOpts.children[req.pos].text : '';
      } break;
      case 'listitemimg': {
        return (el && el.__iupOpts && el.__iupOpts.children[req.pos]) ? (el.__iupOpts.children[req.pos].__iupImgId || 0) : 0;
      } break;
      case 'tablecolwidthget': {
        if (!el) return 0;
        var tcwth = el.__iupHead.children[req.col - 1];
        return tcwth ? tcwth.offsetWidth : 0;
      } break;
      case 'tablegetcell': {
        if (!el) return '';
        var tgr = el.__iupBody.children[req.lin - 1]; if (!tgr) return '';
        var tgtd = tgr.children[req.col - 1]; return tgtd ? (tgtd.__iupText || '') : '';
      } break;
      case 'tableorigin': {
        return el && el.__iupOrigin ? el.__iupOrigin(req.rowH) : [0, 0];
      } break;
      case 'tablepage': {
        return el && el.__iupPage ? el.__iupPage(req.rowH) : 1;
      } break;
      case 'canvasclientw': {
        return el ? (el.clientWidth || el.width || 0) : 0;
      } break;
      case 'canvasclienth': {
        return el ? (el.clientHeight || el.height || 0) : 0;
      } break;
      case 'notifyavailable': {
        return (typeof Notification !== 'undefined') ? 1 : 0;
      } break;
      case 'notifypermission': {
        if (typeof Notification === 'undefined') return 2;
        if (Notification.permission === 'granted') return 1;
        if (Notification.permission === 'denied') return 2;
        return 0;
      } break;
      case 'prompt': {
        return window.prompt(req.msg, req.def || '');
      } break;
      case 'print': {
        return globalThis.__iupPrintPages(req);
      } break;
      case 'fileopensize': {
        return (globalThis.__iupOpenFile && globalThis.__iupOpenFile.bytes) ? globalThis.__iupOpenFile.bytes.length : 0;
      } break;
      case 'modalnext': {
        var mq = globalThis.__iupModalQueue;
        return (mq && mq.length) ? JSON.stringify(mq.shift()) : null;
      } break;
      case 'pumpenter': {
        globalThis.__iupModalActive = (globalThis.__iupModalActive || 0) + 1;
        if (globalThis.__iupPumpEnter) globalThis.__iupPumpEnter();
        return 0;
      } break;
      case 'pumpleave': {
        globalThis.__iupModalActive = Math.max(0, (globalThis.__iupModalActive || 0) - 1);
        if (globalThis.__iupModalActive === 0 && globalThis.__iupPumpLeave) globalThis.__iupPumpLeave();
        return 0;
      } break;
      case 'webgethtml': {
        if (!el) return '';
        try { var d = el.contentDocument; if (d) return '<html>' + d.documentElement.innerHTML + '</html>'; } catch (e) {}
        return '';
      } break;
      case 'webgeturl': {
        if (!el) return '';
        var u = ''; try { var w = el.contentWindow; if (w) u = w.location.href; } catch (e) {}
        return u === 'about:blank' ? '' : u;
      } break;
      case 'webdesignmodeget': {
        return (el && el.__iupEdit) ? 1 : 0;
      } break;
      case 'webdirty': {
        return (el && el.__iupDirty) ? 1 : 0;
      } break;
      case 'webeval': {
        var es = ''; try { var r = el.contentWindow.eval(req.code); if (r !== undefined && r !== null) es = '' + r; } catch (e) {}
        return es;
      } break;
      case 'webquery': {
        var qs = ''; try { var qd = el.contentDocument; if (req.kind === 0) qs = qd.queryCommandState(req.cmd) ? 'YES' : 'NO'; else if (req.kind === 1) qs = qd.queryCommandEnabled(req.cmd) ? 'YES' : 'NO'; else qs = '' + qd.queryCommandValue(req.cmd); } catch (e) {}
        return qs;
      } break;
      case 'webgetinner': {
        var is = ''; try { var inn = el.contentDocument.getElementById(req.elemId); if (inn) is = inn.innerText; } catch (e) {}
        return is;
      } break;
      case 'webgetattr': {
        var as = ''; try { var an = el.contentDocument.getElementById(req.elemId); if (an) as = an.getAttribute(req.name) || ''; } catch (e) {}
        return as;
      } break;
      }
      return 0;
    };

    globalThis.__iupInstallKeyHandler = function () {
      if (globalThis.__iupKeyInstalled) return;
      globalThis.__iupKeyInstalled = true;
      function iupId(t) {
        var n = t && t.closest ? t.closest('[data-iup-id]') : null;
        return n ? parseInt(n.dataset.iupId) : 0;
      }
      var SP = { Escape: 0xFF1B, Home: 0xFF50, ArrowLeft: 0xFF51, ArrowUp: 0xFF52,
                 ArrowRight: 0xFF53, ArrowDown: 0xFF54, PageUp: 0xFF55, PageDown: 0xFF56,
                 End: 0xFF57, Insert: 0xFF63, Delete: 0xFFFF, Backspace: 8, Tab: 9,
                 Enter: 13, Pause: 0xFF13, ContextMenu: 0xFF67 };
      var KPC = { NumpadDivide: 0xFFAF, NumpadMultiply: 0xFFAA, NumpadSubtract: 0xFFAD,
                  NumpadAdd: 0xFFAB, NumpadEnter: 0xFF8D, NumpadEqual: 0xFFBD, NumpadComma: 0xFFAC };
      var KPN = { Numpad0: [0xFFB0, 0xFF9E], Numpad1: [0xFFB1, 0xFF9C], Numpad2: [0xFFB2, 0xFF99],
                  Numpad3: [0xFFB3, 0xFF9B], Numpad4: [0xFFB4, 0xFF96], Numpad5: [0xFFB5, 0xFF9D],
                  Numpad6: [0xFFB6, 0xFF98], Numpad7: [0xFFB7, 0xFF95], Numpad8: [0xFFB8, 0xFF97],
                  Numpad9: [0xFFB9, 0xFF9A], NumpadDecimal: [0xFFAE, 0xFF9F] };
      var kpCode = function (e) {
        if (e.location !== 3 && !(e.code && e.code.indexOf('Numpad') === 0)) return 0;
        if (Object.prototype.hasOwnProperty.call(KPC, e.code)) return KPC[e.code];
        if (Object.prototype.hasOwnProperty.call(KPN, e.code))
          return KPN[e.code][(e.key && e.key.length === 1) ? 0 : 1];
        return 0;
      };
      // shared globals read by iupdrvGetCursorPos / iupdrvGetKeyState over the SAB
      var stashMods = function (e) {
        var lock = function (n) { return e.getModifierState && e.getModifierState(n); };
        globalThis.__iupMods = (e.shiftKey ? 1 : 0) | (e.ctrlKey ? 2 : 0) | (e.altKey ? 4 : 0) | (e.metaKey ? 8 : 0) |
          (lock('CapsLock') ? 16 : 0) | (lock('NumLock') ? 32 : 0) | (lock('ScrollLock') ? 64 : 0);
      };
      // KeyboardEvent.code to the XT set 1 scancode (extended keys as 0xE0nn)
      var XT = (function () {
        var t = { Escape: 0x01, Minus: 0x0C, Equal: 0x0D, Backspace: 0x0E, Tab: 0x0F, BracketLeft: 0x1A, BracketRight: 0x1B,
          Enter: 0x1C, ControlLeft: 0x1D, Semicolon: 0x27, Quote: 0x28, Backquote: 0x29, ShiftLeft: 0x2A, Backslash: 0x2B,
          Comma: 0x33, Period: 0x34, Slash: 0x35, ShiftRight: 0x36, NumpadMultiply: 0x37, AltLeft: 0x38, Space: 0x39,
          CapsLock: 0x3A, NumLock: 0x45, ScrollLock: 0x46, NumpadSubtract: 0x4A, NumpadAdd: 0x4E, NumpadDecimal: 0x53,
          IntlBackslash: 0x56, F11: 0x57, F12: 0x58, NumpadEqual: 0x59, IntlRo: 0x73, KanaMode: 0x70, Convert: 0x79,
          NonConvert: 0x7B, IntlYen: 0x7D, NumpadComma: 0x7E, NumpadEnter: 0xE01C, ControlRight: 0xE01D,
          NumpadDivide: 0xE035, PrintScreen: 0xE037, AltRight: 0xE038, Pause: 0xE046, Home: 0xE047, ArrowUp: 0xE048,
          PageUp: 0xE049, ArrowLeft: 0xE04B, ArrowRight: 0xE04D, End: 0xE04F, ArrowDown: 0xE050, PageDown: 0xE051,
          Insert: 0xE052, Delete: 0xE053, MetaLeft: 0xE05B, MetaRight: 0xE05C, ContextMenu: 0xE05D, F24: 0x76 };
        var row = function (keys, first) { for (var i = 0; i < keys.length; i++) t['Key' + keys[i]] = first + i; };
        row('QWERTYUIOP', 0x10); row('ASDFGHJKL', 0x1E); row('ZXCVBNM', 0x2C);
        for (var d = 1; d <= 9; d++) t['Digit' + d] = 0x01 + d;
        t.Digit0 = 0x0B;
        for (var f = 1; f <= 10; f++) t['F' + f] = 0x3A + f;
        for (var g = 13; g <= 23; g++) t['F' + g] = 0x64 + (g - 13);
        var np = [0x52, 0x4F, 0x50, 0x51, 0x4B, 0x4C, 0x4D, 0x47, 0x48, 0x49];
        for (var n = 0; n <= 9; n++) t['Numpad' + n] = np[n];
        return t;
      })();
      document.addEventListener('keyup', stashMods, true);
      // committed text (incl. dead-key results) arrives in e.key as a single grapheme
      var textInput = function (id, text) {
        if (!text) return false;
        if (dispatch.sync)
          return !!Dr('iupwasmDispatchTextInput', 'number', ['number', 'string'], [id, text]);
        Dt('iupwasmDispatchTextInput', ['number', 'string'], [id, text]);
        return false;
      };
      document.addEventListener('compositionend', function (e) {
        var id = iupId(document.activeElement) || (globalThis.__iupActiveDialog || 0);
        if (id && e.data) textInput(id, e.data);
      }, true);
      var NAVK = { ArrowUp: 1, ArrowDown: 1, ArrowLeft: 1, ArrowRight: 1, PageUp: 1, PageDown: 1, Home: 1, End: 1 };
      document.addEventListener('keydown', function (e) {
        stashMods(e);
        var ae = document.activeElement;
        var id = iupId(ae) || (globalThis.__iupActiveDialog || 0);
        if (!id) return;
        var k = e.key, code = kpCode(e);
        // a single code point that is not a named key is committed text
        var txt = '';
        if (!code && k && !Object.prototype.hasOwnProperty.call(SP, k) &&
            !e.ctrlKey && !e.altKey && !e.metaKey && !e.isComposing &&
            Array.from(k).length === 1 && k.codePointAt(0) >= 0x20)
          txt = k;
        if (code) { }
        else if (Object.prototype.hasOwnProperty.call(SP, k)) code = SP[k];
        else if (k === 'Meta' || k === 'OS') code = e.code === 'MetaRight' ? 0xFFEC : 0xFFEB;
        else if (k && Array.from(k).length === 1 && !(k.codePointAt(0) >= 0xFF00 && k.codePointAt(0) <= 0xFFFF))
          code = k.codePointAt(0);
        else if (/^F([1-9]|1[0-9]|20)$/.test(k)) code = 0xFFBE + (parseInt(k.slice(1)) - 1);
        if (!code && !txt) return;
        var mod = e.ctrlKey || e.altKey || e.metaKey;
        if ((e.ctrlKey || e.metaKey) && code > 0xFF && code < 0xFF00 && e.code) {
          if (/^Key[A-Z]$/.test(e.code)) code = e.code.charCodeAt(3) + 32;
          else if (/^Digit[0-9]$/.test(e.code)) code = e.code.charCodeAt(5);
        }
        if (mod && code >= 0x61 && code <= 0x7a) code -= 32;
        if (e.ctrlKey) code |= 0x20000000;
        if (e.altKey) code |= 0x40000000;
        if (e.shiftKey && (mod || code < 0x21 || code > 0x7E)) code |= 0x10000000;
        D('iupwasmSetScanCode', XT[e.code] || 0);
        // the edit this key causes carries the same sequence, so a K_ANY veto can be matched to it
        var seq = globalThis.__iupKeySeq = (globalThis.__iupKeySeq || 0) + 1;
        globalThis.__iupKeyPend = seq;
        if (dispatch.sync) {
          if (Dr('iupwasmDispatchKeyText', 'number', ['number', 'number', 'string', 'number'], [id, code, txt, seq]))
            e.preventDefault();
        } else {
          Dt('iupwasmDispatchKeyText', ['number', 'number', 'string', 'number'], [id, code, txt, seq]);
        }
        // the driver moves the tree focus itself, the div must not also scroll
        if (ae && (ae.__iupTreeFocus !== undefined || ae.__iupCellNav) && NAVK[k]) e.preventDefault();
        if (k === 'Tab' && !e.altKey && !e.metaKey) {
          var tabVetoed = e.defaultPrevented;
          e.preventDefault();
          if (!tabVetoed && !e.ctrlKey && !e.shiftKey && ae && (ae.tagName === 'TEXTAREA' || ae.__iupRender))
            document.execCommand('insertText', false, '\t');
        }
        if (k === 'F1') { e.preventDefault(); D('iupwasmDispatchHelp', id); }
      });
      document.addEventListener('focusin', function (e) { var id = iupId(e.target); if (id) D('iupwasmDispatchFocus', id, 1); });
      document.addEventListener('focusout', function (e) { var id = iupId(e.target); if (id) D('iupwasmDispatchFocus', id, 0); });
      document.addEventListener('mousedown', function (e) {
        stashMods(e);
        var id = iupId(e.target); if (!id) return;
        var bxy = elXY(e.target.closest('[data-iup-id]'), e);
        D('iupwasmDispatchButton', id, 49 + (e.button || 0), 1, bxy[0], bxy[1], mmods(e), e.detail >= 2 ? 1 : 0);
      });
      document.addEventListener('mouseup', function (e) {
        stashMods(e);
        var id = iupId(e.target); if (!id) return;
        var rxy = elXY(e.target.closest('[data-iup-id]'), e);
        D('iupwasmDispatchButton', id, 49 + (e.button || 0), 0, rxy[0], rxy[1], mmods(e), 0);
      });
      // generic MOTION_CB for non-canvas controls (canvas wires its own, avoid double-fire)
      document.addEventListener('mousemove', function (e) {
        stashMods(e);
        globalThis.__iupMouse = [e.clientX, e.clientY];
        if (e.target.tagName === 'CANVAS') return;
        var id = iupId(e.target); if (!id) return;
        var mxy = elXY(e.target.closest('[data-iup-id]'), e);
        D('iupwasmDispatchMotion', id, mxy[0], mxy[1], mmods(e));
      });
      // ENTERWINDOW_CB / LEAVEWINDOW_CB, delegated: fire only when the resolved iup element changes
      var hoverId = 0;
      var iupHover = function (target) {
        var id = iupId(target);
        if (id === hoverId) return;
        if (hoverId) D('iupwasmDispatchLeave', hoverId);
        hoverId = id;
        if (id) D('iupwasmDispatchEnter', id);
      };
      document.addEventListener('mouseover', function (e) { iupHover(e.target); });
      document.addEventListener('mouseout', function (e) { if (!e.relatedTarget || !iupId(e.relatedTarget)) iupHover(null); });
    };
  };
})();
