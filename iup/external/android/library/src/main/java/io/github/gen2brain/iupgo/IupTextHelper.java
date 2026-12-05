package io.github.gen2brain.iupgo;

import android.content.Context;
import android.graphics.Bitmap;
import android.graphics.Canvas;
import android.graphics.Paint;
import android.graphics.Rect;
import android.graphics.Typeface;
import android.graphics.drawable.BitmapDrawable;
import android.graphics.drawable.Drawable;
import android.text.Editable;
import android.text.InputFilter;
import android.text.InputType;
import android.text.Layout;
import android.text.Spanned;
import android.text.TextPaint;
import android.text.TextUtils;
import android.text.TextWatcher;
import android.text.method.KeyListener;
import android.text.method.LinkMovementMethod;
import android.text.style.ClickableSpan;
import android.text.style.AbsoluteSizeSpan;
import android.text.style.AlignmentSpan;
import android.text.style.BackgroundColorSpan;
import android.text.style.ForegroundColorSpan;
import android.text.style.ImageSpan;
import android.text.style.ReplacementSpan;
import android.text.style.LeadingMarginSpan;
import android.text.style.RelativeSizeSpan;
import android.text.style.StrikethroughSpan;
import android.text.style.StyleSpan;
import android.text.style.SubscriptSpan;
import android.text.style.SuperscriptSpan;
import android.text.style.TypefaceSpan;
import android.text.style.UnderlineSpan;
import android.view.ContextThemeWrapper;
import android.view.Gravity;
import android.view.KeyEvent;
import android.view.View;
import android.view.ViewGroup;
import android.widget.HorizontalScrollView;
import android.widget.LinearLayout;

import androidx.annotation.Keep;
import androidx.annotation.NonNull;
import androidx.appcompat.widget.AppCompatEditText;
import androidx.core.widget.NestedScrollView;

import com.google.android.material.button.MaterialButton;
import com.google.android.material.color.MaterialColors;
import com.google.android.material.textfield.TextInputEditText;
import com.google.android.material.textfield.TextInputLayout;

import android.content.res.ColorStateList;
import android.graphics.Color;
import java.util.Locale;


public final class IupTextHelper
{
    private IupTextHelper() {}

    private static final java.util.WeakHashMap<IupEditText, Boolean> sThemableTexts = new java.util.WeakHashMap<>();
    private static final java.util.WeakHashMap<TextInputLayout, Boolean> sThemableTils = new java.util.WeakHashMap<>();
    private static final java.util.WeakHashMap<NestedScrollView, Boolean> sThemableBoxes = new java.util.WeakHashMap<>();

    private static final java.util.WeakHashMap<MaterialButton, Boolean> sThemableSpinButtons = new java.util.WeakHashMap<>();

    static {
        IupTheme.register(IupTextHelper::refreshAllSpinButtons);
        IupTheme.register(IupTextHelper::refreshAllTexts);
        IupTheme.register(IupTextHelper::refreshAllTils);
        IupTheme.register(IupTextHelper::refreshAllBoxes);
    }

    private static void refreshAllSpinButtons()
    {
        for (MaterialButton b : new java.util.ArrayList<>(sThemableSpinButtons.keySet()))
        {
            if (b != null) IupCommon.applyOutlinedButtonColors(b);
        }
    }

    private static void refreshAllTexts()
    {
        for (IupEditText tv : new java.util.ArrayList<>(sThemableTexts.keySet()))
        {
            if (tv != null) applyTextPalette(tv);
        }
    }

    private static void applyTilPalette(TextInputLayout til)
    {
        Context ctx = IupCommon.getThemeContext();
        int outline = MaterialColors.getColor(ctx,
            com.google.android.material.R.attr.colorOutline, Color.GRAY);
        int primary = MaterialColors.getColor(ctx,
            androidx.appcompat.R.attr.colorPrimary, Color.BLUE);
        int onSurfaceVar = MaterialColors.getColor(ctx,
            com.google.android.material.R.attr.colorOnSurfaceVariant, Color.DKGRAY);

        int[][] states = { { android.R.attr.state_focused }, { android.R.attr.state_hovered }, {} };
        int[]   colors = { primary, primary, outline };

        til.setBoxStrokeColorStateList(new ColorStateList(states, colors));
        til.setDefaultHintTextColor(ColorStateList.valueOf(onSurfaceVar));
        til.setHintTextColor(ColorStateList.valueOf(primary));
        til.setBoxBackgroundColor(IupCommon.paletteTxtBg);
    }

    private static void applyBoxPalette(NestedScrollView sv)
    {
        int outline = MaterialColors.getColor(IupCommon.getThemeContext(),
            com.google.android.material.R.attr.colorOutline, Color.GRAY);
        float radius = 4f * IupCommon.getDisplayDensity();
        int stroke = Math.max(1, (int)IupCommon.getDisplayDensity());

        android.graphics.drawable.GradientDrawable box = new android.graphics.drawable.GradientDrawable();
        box.setShape(android.graphics.drawable.GradientDrawable.RECTANGLE);
        box.setCornerRadius(radius);
        box.setColor(IupCommon.paletteTxtBg);
        box.setStroke(stroke, outline);
        sv.setBackground(box);
    }

    private static void refreshAllBoxes()
    {
        for (NestedScrollView sv : new java.util.ArrayList<>(sThemableBoxes.keySet()))
        {
            if (sv != null) applyBoxPalette(sv);
        }
    }

    private static void refreshAllTils()
    {
        for (TextInputLayout til : new java.util.ArrayList<>(sThemableTils.keySet()))
        {
            if (til != null) applyTilPalette(til);
        }
    }

    private static void applyTextPalette(IupEditText tv)
    {
        tv.setTextColor(IupCommon.paletteTxtFg);
        tv.setHintTextColor(IupCommon.blendColor(IupCommon.paletteTxtBg, IupCommon.paletteTxtFg, 0.50f));
    }

    /* TextInputEditText cooperates with TIL when wrapped; behaves like AppCompatEditText standalone. */
    @android.annotation.SuppressLint("ViewConstructor")
    public static class IupEditText extends TextInputEditText
    {
        long ihandlePtr;
        KeyListener savedKeyListener;
        /* input type while editable; READONLY swaps the KeyListener, which resets the type */
        int editInputType;
        int maxChars;
        /* Set during programmatic mutation; the TextWatcher skips dispatch while true. */
        boolean suppressVC;
        int lastCaret;
        /* FILTER mode: 0=none, 1=LOWERCASE, 2=UPPERCASE, 3=NUMBER. */
        int filterMode;
        boolean overwrite;
        /* WORDWRAP=NO lays out at the widest line: horizontal scrolling or an UNSPECIFIED width make TextView redo the layout on every pass */
        boolean cacheWidth;
        float contentWidth = -1, widthTextSize, widthLetterSpacing, widthScaleX;
        Typeface widthTypeface;

        public IupEditText(Context ctx, long ih)
        {
            super(ctx);
            ihandlePtr = ih;
        }

        @Override
        public boolean dispatchKeyEvent(android.view.KeyEvent event)
        {
            if (event.getKeyCode() == android.view.KeyEvent.KEYCODE_INSERT
                && event.getAction() == android.view.KeyEvent.ACTION_DOWN
                && !event.isCtrlPressed() && !event.isAltPressed() && !event.isShiftPressed())
            {
                overwrite = !overwrite;
                return true;
            }
            return super.dispatchKeyEvent(event);
        }

        void invalidateContentWidth()
        {
            if (!cacheWidth) return;
            contentWidth = -1;
            requestLayout();
        }

        void textEdited(CharSequence s, int start, int end)
        {
            if (contentWidth < 0) return;
            int len = s.length();
            if (start == 0 && end >= len)
            {
                contentWidth = -1;
                return;
            }
            while (start > 0 && s.charAt(start - 1) != '\n') start--;
            while (end < len && s.charAt(end) != '\n') end++;
            contentWidth = Math.max(contentWidth, Layout.getDesiredWidth(s, start, end, getPaint()));
        }

        @Override
        protected void onMeasure(int widthMeasureSpec, int heightMeasureSpec)
        {
            if (!cacheWidth || MeasureSpec.getMode(widthMeasureSpec) != MeasureSpec.UNSPECIFIED)
            {
                super.onMeasure(widthMeasureSpec, heightMeasureSpec);
                return;
            }
            TextPaint p = getPaint();
            if (contentWidth < 0 || p.getTextSize() != widthTextSize || p.getTypeface() != widthTypeface
                || p.getLetterSpacing() != widthLetterSpacing || p.getTextScaleX() != widthScaleX)
            {
                CharSequence t = getText();
                CharSequence hint = getHint();
                contentWidth = t == null ? 0 : Layout.getDesiredWidth(t, p);
                if (hint != null) contentWidth = Math.max(contentWidth, Layout.getDesiredWidth(hint, p));
                widthTextSize = p.getTextSize();
                widthTypeface = p.getTypeface();
                widthLetterSpacing = p.getLetterSpacing();
                widthScaleX = p.getTextScaleX();
            }
            int w = (int)Math.ceil(contentWidth) + getCompoundPaddingLeft() + getCompoundPaddingRight();
            w = Math.max(Math.max(w, getSuggestedMinimumWidth()), MeasureSpec.getSize(widthMeasureSpec));
            super.onMeasure(MeasureSpec.makeMeasureSpec(w, MeasureSpec.EXACTLY), heightMeasureSpec);
        }

        @Override
        protected void onSelectionChanged(int selStart, int selEnd)
        {
            super.onSelectionChanged(selStart, selEnd);
            if (suppressVC || selStart == lastCaret)
            {
                lastCaret = selStart;
                return;
            }
            lastCaret = selStart;
            dispatchCaret(ihandlePtr, unitToChar(getText(), selStart));
        }
    }


    private static TextInputLayout newTextInputLayout()
    {
        TextInputLayout til = new TextInputLayout(new ContextThemeWrapper(IupCommon.getContextThemeWrapper(), R.style.IupTextInputTheme));
        til.setBoxBackgroundMode(TextInputLayout.BOX_BACKGROUND_OUTLINE);
        til.setHintEnabled(false);
        til.setBoxCollapsedPaddingTop(0);
        return til;
    }

    private static IupEditText newEditText(long ihandlePtr, int maxLines, Context ctx)
    {
        IupEditText tv = new IupEditText(ctx, ihandlePtr);
        if (maxLines > 0) tv.setMaxLines(maxLines);
        if (maxLines == 1 && android.os.Build.VERSION.SDK_INT >= android.os.Build.VERSION_CODES.P)
            tv.setFallbackLineSpacing(false);
        applyTextPalette(tv);
        sThemableTexts.put(tv, Boolean.TRUE);
        tv.savedKeyListener = tv.getKeyListener();
        return tv;
    }

    @Keep
    public static View createSingleLineText(final long ihandlePtr)
    {
        TextInputLayout til = newTextInputLayout();
        IupEditText tv = newEditText(ihandlePtr, 1, til.getContext());
        tv.setSingleLine(true);
        /* NO_SUGGESTIONS so filter sees per-key, not composition batches. */
        setEditInputType(tv, InputType.TYPE_CLASS_TEXT
            | InputType.TYPE_TEXT_VARIATION_NORMAL
            | InputType.TYPE_TEXT_FLAG_NO_SUGGESTIONS);
        tv.setMinHeight(0);
        tv.setMinimumHeight(0);
        til.addView(tv, new LinearLayout.LayoutParams(
            ViewGroup.LayoutParams.MATCH_PARENT,
            ViewGroup.LayoutParams.WRAP_CONTENT));
        til.setTag(tv);
        sThemableTils.put(til, Boolean.TRUE);
        /* the TIL draws the box, the EditText background would add a second underline */
        tv.setBackground(null);
        applyTilPalette(til);
        installCallbacks(tv);
        return til;
    }

    @Keep
    public static View createMultiLineText(final long ihandlePtr, boolean wordWrap, boolean autoHide)
    {
        IupEditText tv = newEditText(ihandlePtr, 0, new ContextThemeWrapper(IupCommon.getContextThemeWrapper(), android.R.style.Theme_DeviceDefault));
        setEditInputType(tv, InputType.TYPE_CLASS_TEXT
            | InputType.TYPE_TEXT_VARIATION_NORMAL
            | InputType.TYPE_TEXT_FLAG_MULTI_LINE
            | InputType.TYPE_TEXT_FLAG_NO_SUGGESTIONS);
        tv.setSingleLine(false);
        tv.setEmojiCompatEnabled(false);
        /* TIET inherits M3 bodyLarge metrics through the appcompat editTextStyle chain; reset to classic. */
        tv.setLineSpacing(0f, 1.0f);
        tv.setIncludeFontPadding(false);
        tv.setGravity(Gravity.START | Gravity.TOP);
        /* LinkMovementMethod dispatches ClickableSpan taps; NestedScrollView owns scroll. */
        tv.setMovementMethod(LinkMovementMethod.getInstance());

        NestedScrollView sv = new NestedScrollView(tv.getContext(), null, android.R.attr.scrollViewStyle) {
            @Override
            public void setEnabled(boolean enabled) {
                super.setEnabled(enabled);
                Object t = getTag();
                if (t instanceof View) ((View)t).setEnabled(enabled);
            }
        };
        sv.setFillViewport(true);
        sv.setVerticalScrollBarEnabled(true);
        sv.setScrollbarFadingEnabled(autoHide);

        if (wordWrap)
        {
            sv.addView(tv, new ViewGroup.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT,
                ViewGroup.LayoutParams.WRAP_CONTENT));
        }
        else
        {
            tv.cacheWidth = true;
            tv.addTextChangedListener(new TextWatcher()
            {
                @Override
                public void beforeTextChanged(CharSequence s, int start, int count, int after) {}

                @Override
                public void onTextChanged(CharSequence s, int start, int before, int count)
                {
                    tv.textEdited(s, start, start + count);
                }

                @Override
                public void afterTextChanged(Editable s) {}
            });
            HorizontalScrollView hsv = new HorizontalScrollView(tv.getContext());
            hsv.setFillViewport(true);
            hsv.setHorizontalScrollBarEnabled(true);
            hsv.setScrollbarFadingEnabled(autoHide);
            hsv.addView(tv, new ViewGroup.LayoutParams(
                ViewGroup.LayoutParams.WRAP_CONTENT,
                ViewGroup.LayoutParams.WRAP_CONTENT));
            sv.addView(hsv, new ViewGroup.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT,
                ViewGroup.LayoutParams.MATCH_PARENT));
            sv.addOnLayoutChangeListener((v, l, t, r, b, ol, ot, or, ob) -> {
                int h = (b - t) - sv.getPaddingTop() - sv.getPaddingBottom();
                if (h > 0 && tv.getMinHeight() != h) tv.post(() -> tv.setMinHeight(h));
            });
        }
        sv.setTag(tv);
        tv.setBackground(null);
        /* vertical padding on the viewport, on the content it scrolls away and shows part of another line */
        int padV = tv.getPaddingTop() + tv.getPaddingBottom();
        tv.setPadding(tv.getPaddingLeft(), 0, tv.getPaddingRight(), 0);
        sv.setPadding(0, padV / 2, 0, padV - padV / 2);
        sThemableBoxes.put(sv, Boolean.TRUE);
        applyBoxPalette(sv);
        installCallbacks(tv);
        return sv;
    }

    /* Synced with iupdrvTextAddSpin. */
    static final int SPIN_BUTTON_WIDTH_DP = 36;

    /* Horizontal wrapper: EditText + minus/plus MaterialButtons. Tag is the EditText. */
    @Keep
    public static View createSpinnerText(final long ihandlePtr)
    {
        Context ctx = IupCommon.getContextThemeWrapper();
        TextInputLayout til = newTextInputLayout();
        final IupEditText tv = newEditText(ihandlePtr, 1, til.getContext());
        tv.setSingleLine(true);
        setEditInputType(tv, InputType.TYPE_CLASS_NUMBER | InputType.TYPE_NUMBER_FLAG_SIGNED);
        tv.setGravity(Gravity.CENTER_VERTICAL | Gravity.START);
        tv.setMinHeight(0);
        tv.setMinimumHeight(0);
        til.addView(tv, new LinearLayout.LayoutParams(
            ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT));
        til.setTag(tv);
        sThemableTils.put(til, Boolean.TRUE);
        tv.setBackground(null);
        applyTilPalette(til);

        LinearLayout box = new LinearLayout(ctx) {
            @Override
            public void setEnabled(boolean enabled) {
                super.setEnabled(enabled);
                for (int i = 0; i < getChildCount(); i++) getChildAt(i).setEnabled(enabled);
            }
        };
        box.setOrientation(LinearLayout.HORIZONTAL);

        LinearLayout.LayoutParams tilLp = new LinearLayout.LayoutParams(0,
            ViewGroup.LayoutParams.MATCH_PARENT, 1.0f);
        box.addView(til, tilLp);

        int btnWidthPx = (int)(SPIN_BUTTON_WIDTH_DP * IupCommon.getDisplayDensity());
        final MaterialButton down = makeSpinButton(ctx, "−");
        final MaterialButton up   = makeSpinButton(ctx, "+");
        LinearLayout.LayoutParams btLp = new LinearLayout.LayoutParams(
            btnWidthPx, ViewGroup.LayoutParams.MATCH_PARENT);
        box.addView(down, btLp);
        box.addView(up, new LinearLayout.LayoutParams(btLp));

        down.setOnClickListener(v -> spinStep(tv, ihandlePtr, -1));
        up.setOnClickListener(v -> spinStep(tv, ihandlePtr, +1));

        box.setTag(tv);
        installCallbacks(tv);
        return box;
    }


    private static MaterialButton makeSpinButton(Context ctx, String glyph)
    {
        MaterialButton b = new MaterialButton(ctx, null,
            com.google.android.material.R.attr.materialButtonOutlinedStyle);
        b.setText(glyph);
        b.setInsetTop(0);
        b.setInsetBottom(0);
        b.setMinHeight(0);
        b.setMinimumHeight(0);
        b.setMinWidth(0);
        b.setMinimumWidth(0);
        b.setPadding(0, 0, 0, 0);
        b.setTextSize(android.util.TypedValue.COMPLEX_UNIT_SP, 16);
        b.setCornerRadius(0);
        sThemableSpinButtons.put(b, Boolean.TRUE);
        return b;
    }


    /* Unwraps IupEditText from spin LinearLayout or multiline NestedScrollView tag. */
    private static IupEditText resolve(View v)
    {
        if (v instanceof IupEditText) return (IupEditText)v;
        if (v instanceof ViewGroup)
        {
            Object tag = v.getTag();
            if (tag instanceof IupEditText) return (IupEditText)tag;
        }
        return null;
    }


    /* BORDER=NO: drop EditText chrome so fields render inline. */
    @Keep
    public static void setBgColor(View v, int r, int g, int b)
    {
        int color = Color.rgb(r, g, b);
        if (v instanceof TextInputLayout til) til.setBoxBackgroundColor(color);
        else if (v instanceof androidx.core.widget.NestedScrollView nsv) nsv.setBackgroundColor(color);
        else if (v instanceof IupEditText tv) tv.setBackgroundColor(color);
    }

    @Keep
    public static void setFgColor(View v, int r, int g, int b)
    {
        IupEditText tv = resolve(v);
        if (tv != null) tv.setTextColor(Color.rgb(r, g, b));
    }

    @Keep
    public static void setBorderless(View v)
    {
        IupEditText tv = resolve(v);
        if (tv == null) return;
        if (v instanceof TextInputLayout til)
        {
            til.setBoxBackgroundMode(TextInputLayout.BOX_BACKGROUND_NONE);
            til.setHintEnabled(false);
            til.setPadding(0, 0, 0, 0);
        }
        tv.setBackground(null);
        tv.setPadding(0, 0, 0, 0);
        tv.setMinHeight(0);
        tv.setMinimumHeight(0);
    }


    @Keep
    public static void setText(final long ihandlePtr, View v, String text)
    {
        IupEditText tv = resolve(v);
        if (tv == null) return;
        /* skip filters + suppress VALUECHANGED_CB so programmatic writes don't re-enter ACTION */
        InputFilter[] filters = tv.getFilters();
        tv.setFilters(new InputFilter[0]);
        tv.suppressVC = true;
        tv.setText(text != null ? text : "");
        tv.suppressVC = false;
        tv.setFilters(filters);
    }



    @Keep
    public static String getText(final long ihandlePtr, View v)
    {
        IupEditText tv = resolve(v);
        if (tv == null) return "";
        Editable e = tv.getText();
        return e == null ? "" : e.toString();
    }


    private static final int CHUNK = 8192;

    private static int codePoints(CharSequence s, int from, int to)
    {
        char[] buf = new char[CHUNK];
        int count = to - from;
        boolean prevHigh = false;
        for (int start = from; start < to; start += CHUNK)
        {
            int n = Math.min(CHUNK, to - start);
            TextUtils.getChars(s, start, start + n, buf, 0);
            for (int i = 0; i < n; i++)
            {
                char c = buf[i];
                if (prevHigh && Character.isLowSurrogate(c)) { count--; prevHigh = false; }
                else prevHigh = Character.isHighSurrogate(c);
            }
        }
        return count;
    }

    static int unitToChar(CharSequence s, int unit)
    {
        if (s == null || unit <= 0) return 0;
        if (unit > s.length()) unit = s.length();
        return codePoints(s, 0, unit);
    }

    /* reads one unit past the chunk so a surrogate pair split by the chunk is seen whole */
    static int charToUnit(CharSequence s, int pos)
    {
        if (s == null || pos <= 0) return 0;
        int len = s.length(), unit = 0;
        char[] buf = new char[CHUNK + 1];
        while (pos > 0 && unit < len)
        {
            int n = Math.min(CHUNK + 1, len - unit);
            TextUtils.getChars(s, unit, unit + n, buf, 0);
            int limit = Math.min(n, CHUNK), i = 0;
            while (pos > 0 && i < limit)
            {
                i += (Character.isHighSurrogate(buf[i]) && i + 1 < n && Character.isLowSurrogate(buf[i + 1])) ? 2 : 1;
                pos--;
            }
            unit += i;
        }
        return Math.min(unit, len);
    }

    /* Unit offset where line lin starts, len when there is no such line. */
    private static int lineStart(CharSequence s, int lin)
    {
        if (lin <= 1) return 0;
        int len = s.length(), line = 1;
        char[] buf = new char[CHUNK];
        for (int start = 0; start < len; start += CHUNK)
        {
            int n = Math.min(CHUNK, len - start);
            TextUtils.getChars(s, start, start + n, buf, 0);
            for (int i = 0; i < n; i++)
                if (buf[i] == '\n' && ++line == lin) return start + i + 1;
        }
        return len;
    }

    @Keep
    public static int getCaretPos(View v)
    {
        IupEditText tv = resolve(v);
        if (tv == null) return 0;
        return unitToChar(tv.getText(), tv.getSelectionStart());
    }

    @Keep
    public static void setCaretPos(View v, int pos)
    {
        IupEditText tv = resolve(v);
        if (tv == null) return;
        pos = charToUnit(tv.getText(), pos);
        boolean saved = tv.suppressVC;
        tv.suppressVC = true;
        tv.setSelection(pos);
        tv.suppressVC = saved;
        if (tv.getLayout() != null)
        {
            try { tv.bringPointIntoView(pos); } catch (Throwable ignored) {}
        }
    }

    /* Packed (start << 32) | end; -1 if no selection. */
    @Keep
    public static long getSelectionRange(View v)
    {
        IupEditText tv = resolve(v);
        if (tv == null) return -1L;
        int s = tv.getSelectionStart(), e = tv.getSelectionEnd();
        if (s < 0 || e < 0 || s == e) return -1L;
        if (s > e) { int t = s; s = e; e = t; }
        s = unitToChar(tv.getText(), s);
        e = unitToChar(tv.getText(), e);
        return ((long)s << 32) | (e & 0xFFFFFFFFL);
    }

    /* end == -1 sentinel selects to end of text. */
    @Keep
    public static void setSelectionRange(View v, int start, int end)
    {
        IupEditText tv = resolve(v);
        if (tv == null) return;
        Editable e = tv.getText();
        int len = e == null ? 0 : e.length();
        end = end < 0 ? len : charToUnit(e, end);
        start = charToUnit(e, start);
        boolean saved = tv.suppressVC;
        tv.suppressVC = true;
        tv.setSelection(start, end);
        tv.suppressVC = saved;
        if (tv.getLayout() != null)
        {
            try { tv.bringPointIntoView(end); } catch (Throwable ignored) {}
        }
    }

    @Keep
    public static String getSelectedText(View v)
    {
        IupEditText tv = resolve(v);
        if (tv == null) return null;
        int s = tv.getSelectionStart(), en = tv.getSelectionEnd();
        if (s < 0 || en < 0 || s == en) return null;
        if (s > en) { int t = s; s = en; en = t; }
        Editable e = tv.getText();
        return e == null ? null : e.subSequence(s, en).toString();
    }

    /* Replace current selection; no-op if no selection (matches IUP SELECTEDTEXT). */
    @Keep
    public static void replaceSelection(View v, String s)
    {
        IupEditText tv = resolve(v);
        if (tv == null || s == null) return;
        Editable e = tv.getText();
        if (e == null) return;
        int a = tv.getSelectionStart(), b = tv.getSelectionEnd();
        if (a < 0 || b < 0 || a == b) return;
        if (a > b) { int t = a; a = b; b = t; }
        InputFilter[] saved = tv.getFilters();
        tv.setFilters(new InputFilter[0]);
        tv.suppressVC = true;
        e.replace(a, b, s);
        tv.suppressVC = false;
        tv.setFilters(saved);
    }

    /* INSERT: replace selection if any, else insert at caret. */
    @Keep
    public static void insertAtCaret(View v, String s)
    {
        IupEditText tv = resolve(v);
        if (tv == null || s == null) return;
        Editable e = tv.getText();
        if (e == null) return;
        int a = tv.getSelectionStart(), b = tv.getSelectionEnd();
        if (a < 0) a = 0;
        if (b < 0) b = a;
        if (a > b) { int t = a; a = b; b = t; }
        InputFilter[] saved = tv.getFilters();
        tv.setFilters(new InputFilter[0]);
        tv.suppressVC = true;
        if (a != b) e.replace(a, b, s);
        else e.insert(a, s);
        tv.suppressVC = false;
        tv.setFilters(saved);
    }

    /* op: 0=COPY, 1=CUT, 2=PASTE, 3=CLEAR, 4=UNDO, 5=REDO. */
    @Keep
    public static void clipboardOp(View v, int op)
    {
        IupEditText tv = resolve(v);
        if (tv == null) return;
        android.content.ClipboardManager cm = (android.content.ClipboardManager)
            tv.getContext().getSystemService(Context.CLIPBOARD_SERVICE);
        if (cm == null) return;
        Editable e = tv.getText();
        int a = tv.getSelectionStart(), b = tv.getSelectionEnd();
        if (a < 0) a = 0;
        if (b < 0) b = a;
        if (a > b) { int t = a; a = b; b = t; }
        InputFilter[] saved;
        switch (op)
        {
            case 0:
                if (a != b && e != null)
                    cm.setPrimaryClip(android.content.ClipData.newPlainText(null, e.subSequence(a, b)));
                break;
            case 1:
                if (a != b && e != null)
                {
                    cm.setPrimaryClip(android.content.ClipData.newPlainText(null, e.subSequence(a, b)));
                    saved = tv.getFilters();
                    tv.setFilters(new InputFilter[0]);
                    tv.suppressVC = true;
                    e.delete(a, b);
                    tv.suppressVC = false;
                    tv.setFilters(saved);
                }
                break;
            case 2:
                if (cm.hasPrimaryClip() && e != null)
                {
                    android.content.ClipData clip = cm.getPrimaryClip();
                    if (clip != null && clip.getItemCount() > 0)
                    {
                        CharSequence cs = clip.getItemAt(0).coerceToText(tv.getContext());
                        if (cs != null)
                        {
                            saved = tv.getFilters();
                            tv.setFilters(new InputFilter[0]);
                            tv.suppressVC = true;
                            if (a != b) e.replace(a, b, cs);
                            else e.insert(a, cs);
                            tv.suppressVC = false;
                            tv.setFilters(saved);
                        }
                    }
                }
                break;
            case 3:
                if (a != b && e != null)
                {
                    saved = tv.getFilters();
                    tv.setFilters(new InputFilter[0]);
                    tv.suppressVC = true;
                    e.delete(a, b);
                    tv.suppressVC = false;
                    tv.setFilters(saved);
                }
                break;
            case 4:
                tv.onTextContextMenuItem(android.R.id.undo);
                break;
            case 5:
                tv.onTextContextMenuItem(android.R.id.redo);
                break;
        }
    }

    @Keep
    public static int linColToPos(View v, int lin, int col)
    {
        IupEditText tv = resolve(v);
        if (tv == null) return 0;
        Editable buf = tv.getText();
        if (buf == null) return 0;
        return unitToChar(buf, clamp(linColToPos(buf, lin, col), 0, buf.length()));
    }

    @Keep
    public static int getCharCount(View v)
    {
        IupEditText tv = resolve(v);
        if (tv == null) return 0;
        Editable e = tv.getText();
        return e == null ? 0 : codePoints(e, 0, e.length());
    }

    /* Logical line count: number of '\n' + 1. */
    @Keep
    public static int getLineCount(View v)
    {
        IupEditText tv = resolve(v);
        if (tv == null) return 1;
        Editable e = tv.getText();
        if (e == null) return 1;
        int count = 1, len = e.length();
        char[] buf = new char[CHUNK];
        for (int start = 0; start < len; start += CHUNK)
        {
            int n = Math.min(CHUNK, len - start);
            TextUtils.getChars(e, start, start + n, buf, 0);
            for (int i = 0; i < n; i++) if (buf[i] == '\n') count++;
        }
        return count;
    }

    /* Text on the line containing the caret, no trailing newline. */
    @Keep
    public static String getLineValue(View v)
    {
        IupEditText tv = resolve(v);
        if (tv == null) return "";
        Editable e = tv.getText();
        if (e == null) return "";
        int caret = tv.getSelectionStart();
        if (caret < 0) caret = 0;
        int len = e.length();
        if (caret > len) caret = len;
        int s = caret;
        while (s > 0 && e.charAt(s - 1) != '\n') s--;
        int en = caret;
        while (en < len && e.charAt(en) != '\n') en++;
        return e.subSequence(s, en).toString();
    }

    /* The EditText is laid out at full text height, so the wrapping scroll views own the range. */
    @Keep
    public static void scrollToOffset(View v, int pos)
    {
        IupEditText tv = resolve(v);
        if (tv == null) return;
        Editable e = tv.getText();
        pos = charToUnit(e, pos);
        Layout layout = tv.getLayout();
        if (layout == null) return;
        try { tv.bringPointIntoView(pos); } catch (Throwable ignored) {}
        if (!(v instanceof NestedScrollView)) return;
        int line = layout.getLineForOffset(pos);
        int x = (int)layout.getPrimaryHorizontal(pos) + tv.getTotalPaddingLeft();
        int top = layout.getLineTop(line) + tv.getTotalPaddingTop();
        int bottom = layout.getLineBottom(line) + tv.getTotalPaddingTop();
        tv.requestRectangleOnScreen(new Rect(x, top, x + 1, bottom), true);
    }

    @Keep
    public static void scrollToTop(View v, int pos)
    {
        IupEditText tv = resolve(v);
        if (tv == null) return;
        int unit = charToUnit(tv.getText(), pos);
        try { tv.setSelection(unit); } catch (Throwable ignored) {}
        v.post(() -> {
            Layout layout = tv.getLayout();
            if (layout == null) return;
            int top = layout.getLineTop(layout.getLineForOffset(unit));
            if (v instanceof NestedScrollView)
            {
                ((NestedScrollView) v).scrollTo(0, tv.getTop() + tv.getTotalPaddingTop() + top);
                return;
            }
            int max = Math.max(0, layout.getHeight() - (tv.getHeight() - tv.getTotalPaddingTop() - tv.getTotalPaddingBottom()));
            tv.scrollTo(tv.getScrollX(), Math.min(top, max));
        });
    }

    /* al: 0=ALEFT, 1=ACENTER, 2=ARIGHT. */
    @Keep
    public static void setAlignment(View v, int al)
    {
        IupEditText tv = resolve(v);
        if (tv == null) return;
        int g;
        switch (al)
        {
            case 1:  g = Gravity.CENTER_HORIZONTAL; break;
            case 2:  g = Gravity.END; break;
            default: g = Gravity.START; break;
        }
        tv.setGravity(g | Gravity.CENTER_VERTICAL);
    }

    /* mode: 0=none, 1=LOWERCASE, 2=UPPERCASE, 3=NUMBER. */
    @Keep
    public static void setFilterMode(View v, int mode)
    {
        IupEditText tv = resolve(v);
        if (tv == null) return;
        tv.filterMode = mode;
    }

    @Keep
    public static void setOverwrite(View v, boolean enable)
    {
        IupEditText tv = resolve(v);
        if (tv == null) return;
        tv.overwrite = enable;
    }

    @Keep
    public static void setPadding(View v, int h, int vp)
    {
        IupEditText tv = resolve(v);
        if (tv == null) return;
        if (v instanceof NestedScrollView)
        {
            tv.setPadding(h, 0, h, 0);
            v.setPadding(0, vp, 0, vp);
        }
        else
            tv.setPadding(h, vp, h, vp);
    }

    @Keep
    public static boolean getOverwrite(View v)
    {
        IupEditText tv = resolve(v);
        return tv != null && tv.overwrite;
    }

    /* Bit 0 = horizontal scrollable, Bit 1 = vertical scrollable, both queried via TextView/NestedScrollView. */
    @Keep
    public static int getScrollVisibleBits(View v)
    {
        int bits = 0;
        if (v instanceof NestedScrollView nsv)
        {
            if (nsv.canScrollVertically(-1) || nsv.canScrollVertically(1)) bits |= 2;
            if (nsv.canScrollHorizontally(-1) || nsv.canScrollHorizontally(1)) bits |= 1;
        }
        IupEditText tv = resolve(v);
        if (tv != null)
        {
            if (tv.canScrollHorizontally(-1) || tv.canScrollHorizontally(1)) bits |= 1;
        }
        return bits;
    }

    private static CharSequence applyFilterMode(CharSequence s, int mode)
    {
        StringBuilder sb = new StringBuilder(s.length());
        for (int i = 0; i < s.length(); i++)
        {
            char c = s.charAt(i);
            switch (mode)
            {
                case 1: sb.append(Character.toLowerCase(c)); break;
                case 2: sb.append(Character.toUpperCase(c)); break;
                case 3: if (c >= '0' && c <= '9') sb.append(c); break;
                default: sb.append(c);
            }
        }
        return sb;
    }

    /* Packed (lin << 32) | col, both 1-based. */
    @Keep
    public static long posToLinCol(View v, int pos)
    {
        IupEditText tv = resolve(v);
        long oneOne = (1L << 32) | 1L;
        if (tv == null) return oneOne;
        Editable buf = tv.getText();
        if (buf == null) return oneOne;
        pos = charToUnit(buf, pos);
        int line = 1, line_start = 0;
        char[] chunk = new char[CHUNK];
        for (int start = 0; start < pos; start += CHUNK)
        {
            int n = Math.min(CHUNK, pos - start);
            TextUtils.getChars(buf, start, start + n, chunk, 0);
            for (int i = 0; i < n; i++)
                if (chunk[i] == '\n') { line++; line_start = start + i + 1; }
        }
        int col = codePoints(buf, line_start, pos) + 1;
        return ((long)line << 32) | (col & 0xFFFFFFFFL);
    }

    @Keep
    public static void appendText(final long ihandlePtr, View v, String text, boolean multilineNewline, boolean scrollEnd)
    {
        IupEditText tv = resolve(v);
        if (tv == null || text == null) return;
        Editable buf = tv.getText();
        if (buf == null) return;
        InputFilter[] filters = tv.getFilters();
        tv.setFilters(new InputFilter[0]);
        tv.suppressVC = true;
        buf.append(multilineNewline && buf.length() > 0 ? "\n" + text : text);
        if (scrollEnd) tv.setSelection(buf.length());
        tv.suppressVC = false;
        tv.setFilters(filters);
        if (scrollEnd)
        {
            if (v instanceof NestedScrollView nsv)
                nsv.post(() -> {
                    View child = nsv.getChildAt(0);
                    if (child != null)
                        nsv.scrollTo(nsv.getScrollX(), child.getBottom() + nsv.getPaddingBottom() - nsv.getHeight());
                });
        }
    }

    @Keep
    public static void setCueBanner(final long ihandlePtr, View v, String text)
    {
        IupEditText tv = resolve(v);
        if (tv == null) return;
        tv.setHint(text);
        tv.invalidateContentWidth();
    }


    @Keep
    public static void setPassword(final long ihandlePtr, View v, boolean password)
    {
        IupEditText tv = resolve(v);
        if (tv == null) return;
        int type = tv.editInputType;
        if (password)
            type = (type & ~InputType.TYPE_MASK_VARIATION) | InputType.TYPE_TEXT_VARIATION_PASSWORD;
        else
            type = (type & ~InputType.TYPE_MASK_VARIATION) | InputType.TYPE_TEXT_VARIATION_NORMAL;
        setEditInputType(tv, type);
    }

    @Keep
    public static void setAutoCorrect(final long ihandlePtr, View v, boolean autoCorrect)
    {
        IupEditText tv = resolve(v);
        if (tv == null || (tv.editInputType & InputType.TYPE_MASK_CLASS) != InputType.TYPE_CLASS_TEXT) return;
        int flags = InputType.TYPE_TEXT_FLAG_AUTO_CORRECT | InputType.TYPE_TEXT_FLAG_CAP_SENTENCES;
        int type = tv.editInputType;
        if (autoCorrect)
            type = (type & ~InputType.TYPE_TEXT_FLAG_NO_SUGGESTIONS) | flags;
        else
            type = (type & ~flags) | InputType.TYPE_TEXT_FLAG_NO_SUGGESTIONS;
        setEditInputType(tv, type);
    }

    @Keep
    public static void setMaxChars(final long ihandlePtr, View v, int nc)
    {
        IupEditText tv = resolve(v);
        if (tv == null) return;
        tv.maxChars = nc;
        rebuildFilters(tv);
    }

    @Keep
    public static void setReadOnlyMultiLine(final long ihandlePtr, View v, boolean readOnly)
    {
        IupEditText tv = resolve(v);
        if (tv == null) return;
        setReadOnly(tv, readOnly);
        /* setTextIsSelectable installs ArrowKeyMovementMethod, which drops ClickableSpan taps. */
        tv.setMovementMethod(LinkMovementMethod.getInstance());
    }

    @Keep
    public static void setReadOnlySingleLine(final long ihandlePtr, View v, boolean readOnly)
    {
        IupEditText tv = resolve(v);
        if (tv != null) setReadOnly(tv, readOnly);
    }

    @Keep
    public static boolean getReadOnlyMultiLine(final long ihandlePtr, View v)
    {
        IupEditText tv = resolve(v);
        return tv != null && tv.getKeyListener() == null;
    }

    @Keep
    public static boolean getReadOnlySingleLine(final long ihandlePtr, View v)
    {
        IupEditText tv = resolve(v);
        return tv != null && tv.getKeyListener() == null;
    }

    private static void setReadOnly(IupEditText tv, boolean readOnly)
    {
        /* setInputType(TYPE_NULL) would wipe MULTI_LINE; swap the KeyListener instead. */
        boolean saved = tv.suppressVC;
        tv.suppressVC = true;
        tv.setTextIsSelectable(true);
        tv.setKeyListener(readOnly ? null : tv.savedKeyListener);
        if (!readOnly) tv.setInputType(tv.editInputType);
        tv.suppressVC = saved;
    }

    /* setInputType installs a KeyListener, so a read-only field only records the type */
    private static void setEditInputType(IupEditText tv, int type)
    {
        tv.editInputType = type;
        if (tv.getKeyListener() == null) return;
        boolean saved = tv.suppressVC;
        tv.suppressVC = true;
        InputFilter[] filters = tv.getFilters();
        tv.setFilters(new InputFilter[0]);
        tv.setInputType(type);
        tv.setFilters(filters);
        tv.suppressVC = saved;
        tv.savedKeyListener = tv.getKeyListener();
    }


    private static void spinStep(IupEditText tv, long ihandlePtr, int direction)
    {
        int current = 0;
        Editable e = tv.getText();
        if (e != null)
        {
            try { current = Integer.parseInt(e.toString().trim()); }
            catch (NumberFormatException ignored) {}
        }
        int next = dispatchSpin(ihandlePtr, current, direction);
        if (next == Integer.MIN_VALUE) return;  /* callback rejected */
        IupTextHelper.setText(ihandlePtr, tv, Integer.toString(next));
    }

    @Keep
    public static void setSpinValue(final long ihandlePtr, View v, int value)
    {
        IupEditText tv = resolve(v);
        if (tv == null) return;
        setText(ihandlePtr, tv, Integer.toString(value));
    }

    @Keep
    public static int getSpinValue(final long ihandlePtr, View v)
    {
        IupEditText tv = resolve(v);
        if (tv == null) return 0;
        Editable e = tv.getText();
        if (e == null) return 0;
        try { return Integer.parseInt(e.toString().trim()); }
        catch (NumberFormatException ignored) { return 0; }
    }


    private static void installCallbacks(final IupEditText tv)
    {
        tv.setFilters(new InputFilter[] { makeActionFilter(tv) });

        tv.addTextChangedListener(new TextWatcher()
        {
            int overwriteDelPos = -1;

            @Override
            public void beforeTextChanged(CharSequence s, int start, int count, int after)
            {
                overwriteDelPos = -1;
                if (tv.overwrite && !tv.suppressVC && count == 0 && after == 1
                    && start < s.length() && s.charAt(start) != '\n')
                {
                    overwriteDelPos = start + 1;
                }
            }

            @Override
            public void onTextChanged(CharSequence s, int start, int before, int count) {}

            @Override
            public void afterTextChanged(Editable s)
            {
                if (tv.suppressVC) return;
                if (overwriteDelPos >= 0 && overwriteDelPos < s.length() && s.charAt(overwriteDelPos) != '\n')
                {
                    int del = overwriteDelPos;
                    overwriteDelPos = -1;
                    InputFilter[] saved = tv.getFilters();
                    tv.setFilters(new InputFilter[0]);
                    tv.suppressVC = true;
                    s.delete(del, del + 1);
                    tv.suppressVC = false;
                    tv.setFilters(saved);
                }
                dispatchValueChanged(tv.ihandlePtr);
            }
        });

        tv.setOnKeyListener((v, keyCode, ev) -> {
            if (ev.getAction() != KeyEvent.ACTION_DOWN) return false;
            if (dispatchKAny(tv.ihandlePtr, keyCode, ev.getMetaState(), ev.getUnicodeChar(ev.getMetaState()))) return true;
            if (keyCode != KeyEvent.KEYCODE_TAB || ev.isCtrlPressed() || ev.isAltPressed() ||
                (tv.getInputType() & InputType.TYPE_TEXT_FLAG_MULTI_LINE) == 0)
                return false;
            Editable e = tv.getText();
            if (e != null && !ev.isShiftPressed())
            {
                int a = Math.min(tv.getSelectionStart(), tv.getSelectionEnd());
                int b = Math.max(tv.getSelectionStart(), tv.getSelectionEnd());
                if (a < 0) a = b = e.length();
                e.replace(a, b, "\t");
            }
            return true;
        });

        /* IME Done/Go/Send/Next -> AKEYCODE_ENTER so DEFAULTENTER fires; multiline uses native Enter */
        tv.setOnEditorActionListener((v, actionId, ev) -> {
            switch (actionId)
            {
                case android.view.inputmethod.EditorInfo.IME_ACTION_DONE:
                case android.view.inputmethod.EditorInfo.IME_ACTION_GO:
                case android.view.inputmethod.EditorInfo.IME_ACTION_SEND:
                case android.view.inputmethod.EditorInfo.IME_ACTION_NEXT:
                case android.view.inputmethod.EditorInfo.IME_ACTION_PREVIOUS:
                case android.view.inputmethod.EditorInfo.IME_ACTION_SEARCH:
                    return dispatchKAny(tv.ihandlePtr, KeyEvent.KEYCODE_ENTER, 0, 0);
                default:
                    return false;
            }
        });
    }

    private static InputFilter makeActionFilter(final IupEditText tv)
    {
        return (source, start, end, dest, dstart, dend) -> {
            if (tv.filterMode != 0)
            {
                CharSequence raw = source.subSequence(start, end);
                CharSequence filtered = applyFilterMode(raw, tv.filterMode);
                if (!filtered.toString().contentEquals(raw))
                {
                    source = filtered;
                    start = 0;
                    end = filtered.length();
                }
            }
            int overwriteEnd = dend;
            if (tv.overwrite && dstart == dend && end - start == 1 && dstart < dest.length() && dest.charAt(dstart) != '\n')
                overwriteEnd = dend + 1;
            if (tv.maxChars > 0)
            {
                int currentLen = dest.length() - (overwriteEnd - dstart);
                int insertLen = end - start;
                if (currentLen + insertLen > tv.maxChars)
                {
                    int allowed = tv.maxChars - currentLen;
                    if (allowed <= 0) return "";
                    end = start + allowed;
                    source = source.subSequence(start, end);
                    start = 0;
                }
            }

            String insert = source.subSequence(start, end).toString();
            int key = 0;
            if (insert.length() == 1) key = insert.charAt(0);
            /* an IME composing a word replaces it on every key, so only committed characters are typed keys */
            boolean composing = source instanceof android.text.Spannable
                && android.view.inputmethod.BaseInputConnection.getComposingSpanStart((android.text.Spannable)source) >= 0;
            int typed = composing ? 0 : key;

            String newValue = new StringBuilder(dest)
                .replace(dstart, overwriteEnd, insert)
                .toString();

            int result = dispatchAction(tv.ihandlePtr, key, typed, newValue);
            if (result == 0) return dest.subSequence(dstart, dend);
            if (result > 0 && key != 0)
                return String.valueOf((char) result);
            return null;
        };
    }

    private static void rebuildFilters(IupEditText tv)
    {
        tv.setFilters(new InputFilter[] { makeActionFilter(tv) });
    }


    public static native int dispatchAction(long ihandlePtr, int key, int typed, String newValue);
    public static native void dispatchValueChanged(long ihandlePtr);
    public static native boolean dispatchKAny(long ihandlePtr, int androidKeyCode, int metaState, int unicodeChar);
    public static native void dispatchCaret(long ihandlePtr, int pos);

    /** Applies SPININC/MIN/MAX/WRAP, fires SPIN_CB, returns new value or Integer.MIN_VALUE if rejected. */
    public static native int dispatchSpin(long ihandlePtr, int current, int direction);

    /* Cached EditText default padding so iupdrvTextAddBorders can account for Android's inherent compound padding. */
    private static int sEditTextPadH = -1;
    private static int sEditTextPadV = -1;

    @Keep
    public static int getEditTextBorderH()
    {
        if (sEditTextPadH < 0) measureEditTextPadding();
        return sEditTextPadH;
    }

    @Keep
    public static int getEditTextBorderV()
    {
        if (sEditTextPadV < 0) measureEditTextPadding();
        return sEditTextPadV;
    }

    private static synchronized void measureEditTextPadding()
    {
        if (sEditTextPadH >= 0) return;
        android.content.Context ctx = new android.view.ContextThemeWrapper(
            IupCommon.getContextThemeWrapper(), android.R.style.Theme_DeviceDefault);
        AppCompatEditText probe = new AppCompatEditText(ctx);
        sEditTextPadH = probe.getCompoundPaddingLeft() + probe.getCompoundPaddingRight();
        sEditTextPadV = probe.getCompoundPaddingTop() + probe.getCompoundPaddingBottom();
    }

    private static int sTilPadH = -1;
    private static int sTilPadV = -1;
    private static int sTilOuterH = -1;
    private static int sTilOuterV = -1;

    @Keep
    public static int getTextInputLayoutBorderH()
    {
        if (sTilPadH < 0) measureTextInputLayoutPadding();
        return sTilPadH;
    }

    @Keep
    public static int getTextInputLayoutBorderV()
    {
        if (sTilPadV < 0) measureTextInputLayoutPadding();
        return sTilPadV;
    }

    @Keep
    public static int getTextInputLayoutOuterH()
    {
        if (sTilOuterH < 0) measureTextInputLayoutPadding();
        return sTilOuterH;
    }

    @Keep
    public static int getTextInputLayoutOuterV()
    {
        if (sTilOuterV < 0) measureTextInputLayoutPadding();
        return sTilOuterV;
    }

    private static synchronized void measureTextInputLayoutPadding()
    {
        if (sTilPadH >= 0) return;
        TextInputLayout til = newTextInputLayout();
        TextInputEditText probe = new TextInputEditText(til.getContext());
        probe.setSingleLine(true);
        til.addView(probe, new LinearLayout.LayoutParams(
            ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT));
        sTilOuterH = til.getPaddingLeft() + til.getPaddingRight();
        sTilOuterV = til.getPaddingTop() + til.getPaddingBottom();
        sTilPadH = probe.getCompoundPaddingLeft() + probe.getCompoundPaddingRight() + sTilOuterH;
        sTilPadV = probe.getCompoundPaddingTop() + probe.getCompoundPaddingBottom() + sTilOuterV;
    }

    /** Fires LINK_CB(url); no return value (IUP LINK_CB ignores result for the span path). */
    public static native void dispatchLinkClick(long ihandlePtr, String url);

    private static final class IupLinkSpan extends ClickableSpan
    {
        final long ihandlePtr;
        final String url;
        IupLinkSpan(long ih, String u) { ihandlePtr = ih; url = u; }
        @Override public void onClick(@NonNull View widget) { dispatchLinkClick(ihandlePtr, url); }
        @Override public void updateDrawState(TextPaint ds)
        {
            ds.setUnderlineText(true);
            ds.setColor(0xFF2196F3);
        }
    }


    /* Sentinel for "attribute not set" in applyFormatTag primitive params. */
    static final int FMT_UNSET = Integer.MIN_VALUE;

    /* One FormatTag, parses attrs to spans (FMT_UNSET = unset). */
    @Keep
    public static void applyFormatTag(View v,
        String selection, String selectionPos,
        int bold, int italic, int underline, int strike,
        int superscript, int subscript,
        int fgColor, int bgColor,
        int fontSize,
        float fontScale,
        String fontFamily,
        int alignment, int indent, int lineSpacing,
        long ihandlePtr, String link,
        String numbering, String numberingStyle)
    {
        IupEditText tv = resolve(v);
        if (tv == null) return;
        tv.invalidateContentWidth();
        Editable buf = tv.getText();
        if (buf == null) return;

        int[] range = resolveRange(buf, selection, selectionPos);
        int start = range[0], end = range[1];
        if (end <= start) return;

        applyCharSpans(buf, start, end, bold, italic, underline, strike,
            superscript, subscript, fgColor, bgColor, fontSize, fontFamily);

        if (fontScale > 0f && fontScale != 1.0f)
            buf.setSpan(new RelativeSizeSpan(fontScale), start, end, Spanned.SPAN_INCLUSIVE_EXCLUSIVE);

        if (link != null && !link.isEmpty())
            buf.setSpan(new IupLinkSpan(ihandlePtr, link), start, end, Spanned.SPAN_INCLUSIVE_EXCLUSIVE);

        if (alignment != FMT_UNSET || indent != FMT_UNSET || lineSpacing != FMT_UNSET)
        {
            int pstart = start;
            while (pstart > 0 && buf.charAt(pstart - 1) != '\n') pstart--;
            int pend = end;
            int len = buf.length();
            while (pend < len && buf.charAt(pend - 1) != '\n') pend++;
            applyParaSpans(buf, pstart, pend, alignment, indent, lineSpacing);
        }

        if (numbering != null && !numbering.equalsIgnoreCase("NONE"))
        {
            int ordinal = 1;
            int pos = start;
            int finish = end;
            while (pos < finish && pos <= buf.length())
            {
                int paraStart = pos;
                while (paraStart > 0 && buf.charAt(paraStart - 1) != '\n') paraStart--;
                int paraEnd = pos;
                int len = buf.length();
                while (paraEnd < len && buf.charAt(paraEnd) != '\n') paraEnd++;
                String marker = buildNumberingMarker(numbering, numberingStyle, ordinal);
                if (!marker.isEmpty())
                {
                    buf.insert(paraStart, marker);
                    finish += marker.length();
                    pos = paraEnd + marker.length() + 1;
                }
                else pos = paraEnd + 1;
                ordinal++;
            }
        }
    }

    /* One run per line for the Markdown exporter: "start<TAB>end<TAB>bold<TAB>italic<TAB>strike<TAB>scale<TAB>sizePt<TAB>face<TAB>indent<TAB>url". */
    @Keep
    public static String getFormatRuns(View v)
    {
        IupEditText tv = resolve(v);
        if (tv == null) return "";
        Editable buf = tv.getText();
        if (buf == null || buf.length() == 0) return "";

        float density = IupCommon.getDisplayDensity();
        StringBuilder out = new StringBuilder();
        int length = buf.length();
        int pos = 0;

        while (pos < length)
        {
            int next = buf.nextSpanTransition(pos, length, Object.class);
            int bold = 0, italic = 0, strike = 0, indent = 0, sizePt = 0;
            float scale = 0f;
            String face = "", url = "";

            for (StyleSpan s : buf.getSpans(pos, next, StyleSpan.class))
            {
                if ((s.getStyle() & Typeface.BOLD) != 0) bold = 1;
                if ((s.getStyle() & Typeface.ITALIC) != 0) italic = 1;
            }
            if (buf.getSpans(pos, next, StrikethroughSpan.class).length > 0) strike = 1;

            for (AbsoluteSizeSpan s : buf.getSpans(pos, next, AbsoluteSizeSpan.class))
                sizePt = Math.round(s.getSize() / density / (96f / 72f));
            for (RelativeSizeSpan s : buf.getSpans(pos, next, RelativeSizeSpan.class))
                scale = s.getSizeChange();
            for (TypefaceSpan s : buf.getSpans(pos, next, TypefaceSpan.class))
                if (s.getFamily() != null) face = s.getFamily();
            for (LeadingMarginSpan.Standard s : buf.getSpans(pos, next, LeadingMarginSpan.Standard.class))
                indent = Math.round(s.getLeadingMargin(true) / density);
            for (IupLinkSpan s : buf.getSpans(pos, next, IupLinkSpan.class))
                url = s.url;

            out.append(pos).append('\t').append(next).append('\t')
               .append(bold).append('\t').append(italic).append('\t').append(strike).append('\t')
               .append(scale).append('\t').append(sizePt).append('\t')
               .append(face).append('\t').append(indent).append('\t').append(url).append('\n');

            pos = next;
        }

        return out.toString();
    }

    private static String romanNumeral(int n, boolean upper)
    {
        if (n < 1) return "";
        int[] vals = {1000,900,500,400,100,90,50,40,10,9,5,4,1};
        String[] syms = {"M","CM","D","CD","C","XC","L","XL","X","IX","V","IV","I"};
        StringBuilder s = new StringBuilder();
        for (int i = 0; i < vals.length; i++)
            while (n >= vals[i]) { s.append(syms[i]); n -= vals[i]; }
        return upper ? s.toString() : s.toString().toLowerCase(Locale.ROOT);
    }

    private static String buildNumberingMarker(String numbering, String style, int ordinal)
    {
        if (numbering.equalsIgnoreCase("BULLET")) return "• ";
        String core;
        if      (numbering.equalsIgnoreCase("ARABIC"))   core = Integer.toString(ordinal);
        else if (numbering.equalsIgnoreCase("LCLETTER")) core = String.valueOf((char)('a' + (ordinal - 1) % 26));
        else if (numbering.equalsIgnoreCase("UCLETTER")) core = String.valueOf((char)('A' + (ordinal - 1) % 26));
        else if (numbering.equalsIgnoreCase("LCROMAN"))  core = romanNumeral(ordinal, false);
        else if (numbering.equalsIgnoreCase("UCROMAN"))  core = romanNumeral(ordinal, true);
        else return "";
        if (style != null)
        {
            if (style.equalsIgnoreCase("NONUMBER"))         return "";
            if (style.equalsIgnoreCase("RIGHTPARENTHESIS")) return core + ") ";
            if (style.equalsIgnoreCase("PARENTHESES"))      return "(" + core + ") ";
            if (style.equalsIgnoreCase("PERIOD"))           return core + ". ";
        }
        return core + " ";
    }

    private static int[] resolveRange(Editable buf, String selection, String selectionPos)
    {
        int len = buf.length();
        if (selectionPos != null)
        {
            int[] p = parseTwoInts(selectionPos, ':');
            if (p != null) return new int[]{charToUnit(buf, p[0]), charToUnit(buf, p[1])};
        }
        if (selection != null)
        {
            int colon = selection.indexOf(':');
            if (colon < 0) return new int[]{0, 0};
            int[] a = parseTwoInts(selection.substring(0, colon), ',');
            int[] b = parseTwoInts(selection.substring(colon + 1), ',');
            if (a == null || b == null) return new int[]{0, 0};
            return new int[]{clamp(linColToPos(buf, a[0], a[1]), 0, len),
                             clamp(linColToPos(buf, b[0], b[1]), 0, len)};
        }
        return new int[]{0, 0};
    }

    private static int linColToPos(CharSequence s, int lin, int col)
    {
        int pos = lineStart(s, lin), len = s.length();
        int c = 1;
        while (pos < len && c < col && s.charAt(pos) != '\n')
        {
            pos += Character.charCount(Character.codePointAt(s, pos));
            c++;
        }
        return pos;
    }

    private static int[] parseTwoInts(String s, char sep)
    {
        if (s == null) return null;
        int k = s.indexOf(sep);
        if (k < 0) return null;
        try
        {
            return new int[]{
                Integer.parseInt(s.substring(0, k).trim()),
                Integer.parseInt(s.substring(k + 1).trim())};
        }
        catch (NumberFormatException e) { return null; }
    }

    private static int clamp(int v, int lo, int hi)
    {
        return v < lo ? lo : (Math.min(v, hi));
    }

    private static void applyCharSpans(Editable buf, int start, int end,
        int bold, int italic, int underline, int strike,
        int superscript, int subscript,
        int fgColor, int bgColor, int fontSize, String fontFamily)
    {
        final int mask = Spanned.SPAN_INCLUSIVE_EXCLUSIVE;

        if (bold != FMT_UNSET || italic != FMT_UNSET)
        {
            int style = 0;
            if (bold == 1) style |= Typeface.BOLD;
            if (italic == 1) style |= Typeface.ITALIC;
            buf.setSpan(new StyleSpan(style), start, end, mask);
        }
        if (underline == 1) buf.setSpan(new UnderlineSpan(), start, end, mask);
        if (strike == 1) buf.setSpan(new StrikethroughSpan(), start, end, mask);
        if (superscript == 1) buf.setSpan(new SuperscriptSpan(), start, end, mask);
        if (subscript == 1) buf.setSpan(new SubscriptSpan(), start, end, mask);

        if (fgColor != FMT_UNSET) buf.setSpan(new ForegroundColorSpan(fgColor), start, end, mask);
        if (bgColor != FMT_UNSET) buf.setSpan(new BackgroundColorSpan(bgColor), start, end, mask);

        if (fontSize != 0)
        {
            float density = IupCommon.getDisplayDensity();
            int px = fontSize > 0
                ? Math.round(fontSize * (96f / 72f) * density)  /* points to hw px */
                : Math.round(-fontSize * density);               /* logical px to hw px */
            if (px > 0) buf.setSpan(new AbsoluteSizeSpan(px), start, end, mask);
        }

        if (fontFamily != null && !fontFamily.isEmpty())
        {
            buf.setSpan(new TypefaceSpan(fontFamily), start, end, mask);
            if (fontFamily.endsWith("monospace")) setBoxDrawingSpans(buf, start, end);
        }
    }

    private static void setBoxDrawingSpans(Editable buf, int start, int end)
    {
        for (int i = start; i < end; i++)
        {
            int arms = BoxDrawingSpan.armsOf(buf.charAt(i));
            if (arms != 0) buf.setSpan(new BoxDrawingSpan(arms), i, i + 1, Spanned.SPAN_EXCLUSIVE_EXCLUSIVE);
        }
    }

    private static final class BoxDrawingSpan extends ReplacementSpan
    {
        static final int LEFT = 1, RIGHT = 2, UP = 4, DOWN = 8;
        final int arms;

        BoxDrawingSpan(int arms) { this.arms = arms; }

        static int armsOf(char c)
        {
            switch (c)
            {
                case '\u2500': return LEFT | RIGHT;
                case '\u2502': return UP | DOWN;
                case '\u250C': return RIGHT | DOWN;
                case '\u2510': return LEFT | DOWN;
                case '\u2514': return RIGHT | UP;
                case '\u2518': return LEFT | UP;
                case '\u251C': return UP | DOWN | RIGHT;
                case '\u2524': return UP | DOWN | LEFT;
                case '\u252C': return LEFT | RIGHT | DOWN;
                case '\u2534': return LEFT | RIGHT | UP;
                case '\u253C': return LEFT | RIGHT | UP | DOWN;
                default: return 0;
            }
        }

        @Override
        public int getSize(@NonNull Paint paint, CharSequence text, int start, int end, Paint.FontMetricsInt fm)
        {
            if (fm != null) paint.getFontMetricsInt(fm);
            return Math.round(paint.measureText("0"));
        }

        @Override
        public void draw(@NonNull Canvas canvas, CharSequence text, int start, int end,
                         float x, int top, int y, int bottom, @NonNull Paint paint)
        {
            float w = Math.round(paint.measureText("0"));
            float lw = Math.max(1f, Math.round(paint.getTextSize() / 16f));
            float x0 = Math.round(x), x1 = x0 + w;
            float cx = Math.round(x0 + (w - lw) / 2f), cy = Math.round((top + bottom - lw) / 2f);
            Paint.Style style = paint.getStyle();
            paint.setStyle(Paint.Style.FILL);
            if ((arms & LEFT) != 0)  canvas.drawRect(x0, cy, cx + lw, cy + lw, paint);
            if ((arms & RIGHT) != 0) canvas.drawRect(cx, cy, x1, cy + lw, paint);
            if ((arms & UP) != 0)    canvas.drawRect(cx, top, cx + lw, cy + lw, paint);
            if ((arms & DOWN) != 0)  canvas.drawRect(cx, cy, cx + lw, bottom, paint);
            paint.setStyle(style);
        }
    }

    private static void applyParaSpans(Editable buf, int start, int end,
        int alignment, int indent, int lineSpacing)
    {
        final int mask = Spanned.SPAN_PARAGRAPH;

        if (alignment != FMT_UNSET)
        {
            Layout.Alignment al = switch (alignment) {
                case 1 -> Layout.Alignment.ALIGN_CENTER;
                case 2 -> Layout.Alignment.ALIGN_OPPOSITE;
                default -> Layout.Alignment.ALIGN_NORMAL;
            };
            buf.setSpan(new AlignmentSpan.Standard(al), start, end, mask);
        }
        if (indent != FMT_UNSET)
        {
            int px = Math.round(indent * IupCommon.getDisplayDensity());
            buf.setSpan(new LeadingMarginSpan.Standard(px), start, end, mask);
        }
        /* LINESPACING: LineHeightSpan.Standard is API 29+; skip for min-API compatibility. */
    }

    /* Replaces selection with inline image (width/height in IUP logical px; 0 = natural). */
    @Keep
    public static void applyImageSpan(View v, String selection, String selectionPos,
        Bitmap bitmap, int width, int height)
    {
        IupEditText tv = resolve(v);
        if (tv == null || bitmap == null) return;
        tv.invalidateContentWidth();
        Editable buf = tv.getText();
        if (buf == null) return;

        int[] range = resolveRange(buf, selection, selectionPos);
        int start = range[0], end = range[1];

        float density = IupCommon.getDisplayDensity();
        int logicalW = width > 0 ? width : bitmap.getWidth();
        int logicalH = height > 0 ? height : bitmap.getHeight();
        int hwW = Math.round(logicalW * density);
        int hwH = Math.round(logicalH * density);

        Drawable d = new BitmapDrawable(IupCommon.getContextThemeWrapper().getResources(), bitmap);
        d.setBounds(0, 0, hwW, hwH);

        InputFilter[] saved = tv.getFilters();
        tv.setFilters(new InputFilter[0]);
        if (end > start) buf.delete(start, end);
        buf.insert(start, "￼");
        buf.setSpan(new ImageSpan(d, ImageSpan.ALIGN_BASELINE),
            start, start + 1, Spanned.SPAN_EXCLUSIVE_EXCLUSIVE);
        tv.setFilters(saved);
    }

    /* REMOVEFORMATTING=ALL: strip char/para/image spans. */
    @Keep
    public static void removeFormattingAll(View v)
    {
        IupEditText tv = resolve(v);
        if (tv == null) return;
        tv.invalidateContentWidth();
        Editable buf = tv.getText();
        if (buf == null) return;
        Object[] spans = buf.getSpans(0, buf.length(), Object.class);
        for (Object s : spans)
        {
            if (s instanceof StyleSpan || s instanceof UnderlineSpan ||
                s instanceof StrikethroughSpan || s instanceof SuperscriptSpan ||
                s instanceof SubscriptSpan || s instanceof ForegroundColorSpan ||
                s instanceof BackgroundColorSpan || s instanceof AbsoluteSizeSpan ||
                s instanceof TypefaceSpan || s instanceof AlignmentSpan ||
                s instanceof LeadingMarginSpan || s instanceof ImageSpan)
                buf.removeSpan(s);
        }
    }

    @Keep
    public static Object beginFormatBulk(View v)
    {
        IupEditText tv = resolve(v);
        if (tv == null) return null;
        InputFilter[] saved = tv.getFilters();
        tv.setFilters(new InputFilter[0]);
        return saved;
    }

    @Keep
    public static void endFormatBulk(View v, Object state)
    {
        IupEditText tv = resolve(v);
        if (tv == null || !(state instanceof InputFilter[])) return;
        tv.setFilters((InputFilter[])state);
    }
}
