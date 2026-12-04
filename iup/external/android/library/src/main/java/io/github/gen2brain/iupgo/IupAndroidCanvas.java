package io.github.gen2brain.iupgo;

import android.content.Context;
import android.graphics.Bitmap;
import android.graphics.Canvas;
import android.graphics.Matrix;
import android.graphics.Rect;
import android.util.AttributeSet;
import android.view.GestureDetector;
import android.view.InputDevice;
import android.view.KeyEvent;
import android.view.MotionEvent;
import android.view.ScaleGestureDetector;
import android.view.VelocityTracker;
import android.view.ViewConfiguration;
import android.view.inputmethod.BaseInputConnection;
import android.view.inputmethod.EditorInfo;
import android.view.inputmethod.InputConnection;
import android.view.inputmethod.InputMethodManager;
import android.widget.OverScroller;

import androidx.annotation.NonNull;

import java.util.ArrayList;


/* Canvas back-buffer blit in onDraw; ViewGroup base so TYPECANVAS containers (FlatTabs/FlatFrame) can parent children. */
public final class IupAndroidCanvas extends IupAndroidFixed
{
    /* mirror the IUP_GESTURE_* enums in iup.h */
    private static final int GESTURE_PINCH = 0, GESTURE_ROTATE = 1, GESTURE_PAN = 2, GESTURE_SWIPE = 3, GESTURE_TAP = 4, GESTURE_LONGPRESS = 5;
    private static final int GESTURE_BEGIN = 0, GESTURE_CHANGED = 1, GESTURE_END = 2;
    private static final int SWIPE_RIGHT = 0, SWIPE_LEFT = 1, SWIPE_UP = 2, SWIPE_DOWN = 3;

    private final long ihandlePtr;
    private Bitmap back;
    private Canvas backCanvas;
    private final Matrix baseMatrix = new Matrix();
    private final Matrix userMatrix = new Matrix();
    private final Rect drawClip = new Rect();
    private final android.graphics.Paint borderPaint = new android.graphics.Paint();
    private GestureDetector gestureDetector;
    private ScaleGestureDetector scaleDetector;
    private float pinchScale = 1f;
    private boolean panActive;
    private float panDx, panDy;
    private boolean rotateActive;
    private float rotateLast, rotateAngle;
    private boolean gesturesEnabled = true;
    private static final int TOUCH_IDLE = 0, TOUCH_PENDING = 1, TOUCH_SCROLL = 2, TOUCH_DIRECT = 3, TOUCH_CONSUMED = 4;
    private int touchState = TOUCH_IDLE;
    private final IupCanvasHelper.DoubleTap doubleTap = new IupCanvasHelper.DoubleTap();
    private float touchStartX, touchStartY, touchLastX, touchLastY;
    private int touchSlop;
    private int minFlingVelocity, maxFlingVelocity;
    private VelocityTracker velocityTracker;
    private OverScroller flinger;
    private int flingLastX, flingLastY;
    private final Runnable flingStep = new Runnable()
    {
        @Override
        public void run()
        {
            if (ihandlePtr == 0 || !flinger.computeScrollOffset())
                return;
            int dx = flinger.getCurrX() - flingLastX, dy = flinger.getCurrY() - flingLastY;
            flingLastX = flinger.getCurrX();
            flingLastY = flinger.getCurrY();
            if ((dx != 0 || dy != 0) && !IupCanvasHelper.dispatchScroll(ihandlePtr, dx, dy, getWidth(), getHeight()))
            {
                flinger.forceFinished(true);
                return;
            }
            postOnAnimation(this);
        }
    };
    /* Tracks an outstanding clip save() for setClipRect's restore-then-replace contract. */
    boolean clipSaved;
    final ArrayList<int[]> layers = new ArrayList<>();
    boolean inDraw;
    boolean drawBorder;

    public IupAndroidCanvas(Context ctx, long ihandlePtr)
    {
        super(ctx);
        this.ihandlePtr = ihandlePtr;
        setFocusable(true);
        setFocusableInTouchMode(true);
        setWillNotDraw(false);
        initGestureDetectors(ctx);
    }

    /* soft keyboard commits arrive here; hardware and IME action keys go through onKeyDown */
    @Override
    public InputConnection onCreateInputConnection(EditorInfo outAttrs)
    {
        outAttrs.inputType = EditorInfo.TYPE_CLASS_TEXT | EditorInfo.TYPE_TEXT_FLAG_NO_SUGGESTIONS;
        outAttrs.imeOptions = EditorInfo.IME_ACTION_NONE | EditorInfo.IME_FLAG_NO_FULLSCREEN
                            | EditorInfo.IME_FLAG_NO_EXTRACT_UI;
        return new BaseInputConnection(this, false)
        {
            @Override
            public boolean commitText(CharSequence text, int newCursorPosition)
            {
                if (ihandlePtr != 0 && text != null && text.length() > 0)
                    IupCanvasHelper.dispatchTextInput(ihandlePtr, text.toString());
                return true;
            }

            @Override
            public boolean setComposingText(CharSequence text, int newCursorPosition)
            {
                return true;
            }

            @Override
            public boolean finishComposingText()
            {
                return true;
            }

            /* the IME skips backspace when it believes nothing precedes the cursor, and the dummy editable is always empty */
            @Override
            public CharSequence getTextBeforeCursor(int length, int flags)
            {
                return " ";
            }

            @Override
            public CharSequence getSelectedText(int flags)
            {
                return null;
            }

            @Override
            public boolean deleteSurroundingText(int beforeLength, int afterLength)
            {
                int n = Math.max(beforeLength, 1);
                for (int i = 0; i < n; i++)
                    IupCanvasHelper.dispatchKey(ihandlePtr, KeyEvent.KEYCODE_DEL, 0, 0, 0);
                return true;
            }

            @Override
            public boolean sendKeyEvent(KeyEvent event)
            {
                if (event.getAction() == KeyEvent.ACTION_DOWN)
                    return onKeyDown(event.getKeyCode(), event);
                return true;
            }
        };
    }

    @Override
    public boolean onCheckIsTextEditor()
    {
        return ihandlePtr != 0 && IupCanvasHelper.wantsTextInput(ihandlePtr);
    }

    @Override
    public boolean onKeyDown(int keyCode, KeyEvent event)
    {
        if (ihandlePtr != 0)
        {
            int unicode = event.getUnicodeChar(event.getMetaState());
            if (IupCanvasHelper.dispatchKey(ihandlePtr, keyCode, unicode, event.getMetaState(), event.getScanCode()))
                return true;
        }
        return super.onKeyDown(keyCode, event);
    }

    public void showSoftKeyboard()
    {
        requestFocus();
        InputMethodManager imm = (InputMethodManager)getContext().getSystemService(Context.INPUT_METHOD_SERVICE);
        if (imm != null)
            imm.showSoftInput(this, InputMethodManager.SHOW_IMPLICIT);
    }

    public void hideSoftKeyboard()
    {
        InputMethodManager imm = (InputMethodManager)getContext().getSystemService(Context.INPUT_METHOD_SERVICE);
        if (imm != null)
            imm.hideSoftInputFromWindow(getWindowToken(), 0);
    }

    public IupAndroidCanvas(Context ctx, AttributeSet attrs)
    {
        super(ctx, attrs);
        this.ihandlePtr = 0;
        setWillNotDraw(false);
        initGestureDetectors(ctx);
    }

    void setGesturesEnabled(boolean enabled)
    {
        gesturesEnabled = enabled;
    }

    private void initGestureDetectors(Context ctx)
    {
        ViewConfiguration vc = ViewConfiguration.get(ctx);
        this.touchSlop = vc.getScaledTouchSlop();
        this.minFlingVelocity = vc.getScaledMinimumFlingVelocity();
        this.maxFlingVelocity = vc.getScaledMaximumFlingVelocity();
        this.flinger = new OverScroller(ctx);
        this.gestureDetector = new GestureDetector(ctx,
            new GestureDetector.SimpleOnGestureListener()
            {
                @Override public void onLongPress(@NonNull MotionEvent e)
                {
                    if (ihandlePtr == 0) return;
                    if (touchState == TOUCH_PENDING) touchState = TOUCH_CONSUMED;
                    int x = (int) e.getX();
                    int y = (int) e.getY();
                    if (gesturesEnabled)
                        IupCanvasHelper.dispatchGesture(ihandlePtr, GESTURE_LONGPRESS, GESTURE_END, x, y, 0, 0);
                    /* onTouchEvent never reaches View, so the DRAGSOURCE listener needs this */
                    if (performLongClick()) return;
                    IupCanvasHelper.dispatchButton(ihandlePtr, 3, 1, x, y, e.getMetaState(), false);
                    IupCanvasHelper.dispatchButton(ihandlePtr, 3, 0, x, y, e.getMetaState(), false);
                }

                /* two-finger drag is a pan; one finger stays BUTTON_CB+MOTION_CB */
                @Override public boolean onScroll(MotionEvent e1, @NonNull MotionEvent e2, float dX, float dY)
                {
                    if (ihandlePtr == 0 || !gesturesEnabled || e2.getPointerCount() < 2) return false;
                    int x = (int) e2.getX(), y = (int) e2.getY();
                    if (!panActive)
                    {
                        panActive = true; panDx = 0; panDy = 0;
                        IupCanvasHelper.dispatchGesture(ihandlePtr, GESTURE_PAN, GESTURE_BEGIN, x, y, 0, 0);
                    }
                    panDx -= dX; panDy -= dY;
                    IupCanvasHelper.dispatchGesture(ihandlePtr, GESTURE_PAN, GESTURE_CHANGED, x, y, panDx, panDy);
                    return true;
                }

                @Override public boolean onFling(MotionEvent e1, @NonNull MotionEvent e2, float vX, float vY)
                {
                    if (ihandlePtr == 0 || !gesturesEnabled) return false;
                    int dir;
                    if (Math.abs(vX) > Math.abs(vY)) dir = vX > 0 ? SWIPE_RIGHT : SWIPE_LEFT;
                    else                             dir = vY > 0 ? SWIPE_DOWN : SWIPE_UP;
                    IupCanvasHelper.dispatchGesture(ihandlePtr, GESTURE_SWIPE, GESTURE_END, (int) e2.getX(), (int) e2.getY(), dir, 0);
                    return true;
                }

                @Override public boolean onSingleTapConfirmed(@NonNull MotionEvent e)
                {
                    if (ihandlePtr == 0 || !gesturesEnabled) return false;
                    IupCanvasHelper.dispatchGesture(ihandlePtr, GESTURE_TAP, GESTURE_END, (int) e.getX(), (int) e.getY(), 1, 0);
                    return true;
                }

                @Override public boolean onDoubleTap(@NonNull MotionEvent e)
                {
                    if (ihandlePtr == 0 || !gesturesEnabled) return false;
                    IupCanvasHelper.dispatchGesture(ihandlePtr, GESTURE_TAP, GESTURE_END, (int) e.getX(), (int) e.getY(), 2, 0);
                    return true;
                }
            });

        this.scaleDetector = new ScaleGestureDetector(ctx,
            new ScaleGestureDetector.SimpleOnScaleGestureListener()
            {
                @Override public boolean onScaleBegin(@NonNull ScaleGestureDetector d)
                {
                    if (ihandlePtr == 0) return false;
                    pinchScale = 1f;
                    IupCanvasHelper.dispatchGesture(ihandlePtr, GESTURE_PINCH, GESTURE_BEGIN, (int) d.getFocusX(), (int) d.getFocusY(), 1.0, 0);
                    return true;
                }

                @Override public boolean onScale(@NonNull ScaleGestureDetector d)
                {
                    if (ihandlePtr == 0) return false;
                    pinchScale *= d.getScaleFactor();
                    IupCanvasHelper.dispatchGesture(ihandlePtr, GESTURE_PINCH, GESTURE_CHANGED, (int) d.getFocusX(), (int) d.getFocusY(), pinchScale, 0);
                    return true;
                }

                @Override public void onScaleEnd(@NonNull ScaleGestureDetector d)
                {
                    if (ihandlePtr == 0) return;
                    IupCanvasHelper.dispatchGesture(ihandlePtr, GESTURE_PINCH, GESTURE_END, (int) d.getFocusX(), (int) d.getFocusY(), pinchScale, 0);
                }
            });
    }

    /* angle of the two-finger axis in degrees; screen y-down makes atan2 grow clockwise */
    private static float twoFingerAngle(MotionEvent ev)
    {
        double dx = ev.getX(1) - ev.getX(0);
        double dy = ev.getY(1) - ev.getY(0);
        return (float) Math.toDegrees(Math.atan2(dy, dx));
    }

    /* Android has no rotation detector; accumulate the two-finger axis delta. */
    private void handleRotation(MotionEvent ev)
    {
        int action = ev.getActionMasked();
        boolean twoDown = ev.getPointerCount() >= 2 &&
            (action == MotionEvent.ACTION_MOVE || action == MotionEvent.ACTION_POINTER_DOWN);

        if (twoDown)
        {
            float a = twoFingerAngle(ev);
            int fx = (int) ((ev.getX(0) + ev.getX(1)) / 2);
            int fy = (int) ((ev.getY(0) + ev.getY(1)) / 2);
            if (!rotateActive)
            {
                rotateActive = true; rotateLast = a; rotateAngle = 0;
                IupCanvasHelper.dispatchGesture(ihandlePtr, GESTURE_ROTATE, GESTURE_BEGIN, fx, fy, 0, 0);
            }
            else
            {
                float delta = a - rotateLast; rotateLast = a;
                while (delta > 180) delta -= 360;
                while (delta < -180) delta += 360;
                rotateAngle += delta;
                IupCanvasHelper.dispatchGesture(ihandlePtr, GESTURE_ROTATE, GESTURE_CHANGED, fx, fy, rotateAngle, 0);
            }
        }
        else if (rotateActive)
        {
            rotateActive = false;
            IupCanvasHelper.dispatchGesture(ihandlePtr, GESTURE_ROTATE, GESTURE_END, (int) ev.getX(), (int) ev.getY(), rotateAngle, 0);
        }
    }

    public long getIhandlePtr() { return ihandlePtr; }
    public Canvas getBackCanvas() { return backCanvas; }
    public Bitmap getBackBuffer() { return back; }

    /** allocates/realloc back buffer to current view size; called before each draw batch */
    @SuppressWarnings("deprecation")
    public void ensureBackBuffer()
    {
        int w = getWidth();
        int h = getHeight();
        if (w <= 0 || h <= 0) return;
        if (back != null && back.getWidth() == w && back.getHeight() == h) return;
        back = Bitmap.createBitmap(w, h, Bitmap.Config.ARGB_8888);
        /* DENSITY_NONE: blit to view 1:1 (view's canvas would auto-scale otherwise). */
        back.setDensity(Bitmap.DENSITY_NONE);
        backCanvas = new Canvas(back);
        layers.clear();
        /* Scale so IUP draw coordinates are logical px (dp-equivalent). */
        float density = IupCommon.getDisplayDensity();
        if (density != 1.0f) backCanvas.scale(density, density);
        backCanvas.getMatrix(baseMatrix);
        applyDrawTransform();
    }

    @SuppressWarnings("deprecation")
    void beginPrintPage(Canvas canvas)
    {
        back = null;
        backCanvas = canvas;
        layers.clear();
        canvas.getMatrix(baseMatrix);
        userMatrix.reset();
        applyDrawTransform();
    }

    void endPrintPage()
    {
        backCanvas = null;
        layers.clear();
    }

    void setDrawTransform(float a, float b, float c, float d, float e, float f)
    {
        userMatrix.setValues(new float[]{a, c, e, b, d, f, 0, 0, 1});
        applyDrawTransform();
    }

    boolean drawTransformKeepsRects()
    {
        return userMatrix.rectStaysRect();
    }

    void applyDrawTransform()
    {
        if (backCanvas == null) return;
        Matrix matrix = new Matrix();
        matrix.setConcat(baseMatrix, userMatrix);
        backCanvas.setMatrix(matrix);
    }

    @Override
    protected void onDraw(@NonNull Canvas canvas)
    {
        if (ihandlePtr != 0)
        {
            canvas.getClipBounds(drawClip);
            inDraw = true;
            IupCanvasHelper.dispatchAction(ihandlePtr, drawClip.left, drawClip.top, drawClip.right - 1, drawClip.bottom - 1);
            inDraw = false;
        }
        if (back != null) canvas.drawBitmap(back, 0, 0, null);
        if (drawBorder)
        {
            float stroke = Math.max(1f, IupCommon.getDisplayDensity());
            borderPaint.setStyle(android.graphics.Paint.Style.STROKE);
            borderPaint.setStrokeWidth(stroke);
            borderPaint.setColor(IupCommon.resolveThemeColorByName("colorOutline", IupCommon.blendColor(IupCommon.paletteDlgBg, IupCommon.paletteDlgFg, 0.4f)));
            canvas.drawRect(stroke / 2, stroke / 2, getWidth() - stroke / 2, getHeight() - stroke / 2, borderPaint);
        }
    }

    @Override
    protected void onSizeChanged(int w, int h, int oldw, int oldh)
    {
        if (back != null && (back.getWidth() != w || back.getHeight() != h))
        {
            back = null;
            backCanvas = null;
        }
        if (ihandlePtr != 0 && w > 0 && h > 0)
        {
            IupCommon.doResize(ihandlePtr, 0, 0, w, h);
            IupCanvasHelper.dispatchAction(ihandlePtr, 0, 0, w - 1, h - 1);
            invalidate();
        }
    }

    @Override
    public boolean onGenericMotionEvent(MotionEvent ev)
    {
        if (ihandlePtr != 0 && ev.isFromSource(InputDevice.SOURCE_CLASS_POINTER) && ev.getActionMasked() == MotionEvent.ACTION_SCROLL)
        {
            float vertical = ev.getAxisValue(MotionEvent.AXIS_VSCROLL), horizontal = ev.getAxisValue(MotionEvent.AXIS_HSCROLL);
            if ((vertical != 0 || horizontal != 0) &&
                IupCanvasHelper.dispatchWheel(ihandlePtr, vertical, horizontal, (int)ev.getX(), (int)ev.getY(), ev.getMetaState()))
                return true;
        }
        return super.onGenericMotionEvent(ev);
    }

    @Override
    public boolean onInterceptTouchEvent(MotionEvent ev)
    {
        if (ihandlePtr == 0 || !isEnabled() || !IupCanvasHelper.isScrollable(ihandlePtr)) return false;

        trackVelocity(ev);
        switch (ev.getActionMasked())
        {
            case MotionEvent.ACTION_DOWN:
                touchStartX = touchLastX = ev.getX();
                touchStartY = touchLastY = ev.getY();
                if (getParent() != null)
                    getParent().requestDisallowInterceptTouchEvent(true);
                return false;
            case MotionEvent.ACTION_MOVE:
                if (ev.getPointerCount() != 1 || Math.hypot(ev.getX() - touchStartX, ev.getY() - touchStartY) <= touchSlop)
                    return false;
                touchState = TOUCH_SCROLL;
                touchLastX = ev.getX();
                touchLastY = ev.getY();
                return true;
        }
        return false;
    }

    @Override
    public boolean onTouchEvent(MotionEvent ev)
    {
        if (ihandlePtr == 0 || !isEnabled()) return false;

        gestureDetector.onTouchEvent(ev);
        if (gesturesEnabled)
        {
            scaleDetector.onTouchEvent(ev);
            handleRotation(ev);
        }
        trackVelocity(ev);

        if (ev.getActionMasked() == MotionEvent.ACTION_DOWN && onCheckIsTextEditor())
            showSoftKeyboard();

        int x = (int)ev.getX();
        int y = (int)ev.getY();
        int mods = ev.getMetaState();
        int action = ev.getActionMasked();

        /* onScroll has no end notification; close the pan when a second finger lifts */
        if (panActive && (action == MotionEvent.ACTION_UP || action == MotionEvent.ACTION_CANCEL ||
            (action == MotionEvent.ACTION_POINTER_UP && ev.getPointerCount() <= 2)))
        {
            panActive = false;
            IupCanvasHelper.dispatchGesture(ihandlePtr, GESTURE_PAN, GESTURE_END, x, y, panDx, panDy);
        }

        /* multi-touch: fire TOUCH_CB per pointer + one MULTITOUCH_CB for the batch */
        if (IupCanvasHelper.isTouchEnabled(ihandlePtr))
        {
            int n = ev.getPointerCount();
            int ai = ev.getActionIndex();
            int[] ids = new int[n];
            int[] xs = new int[n];
            int[] ys = new int[n];
            int[] states = new int[n];
            for (int i = 0; i < n; i++)
            {
                ids[i] = ev.getPointerId(i);
                xs[i] = (int)ev.getX(i);
                ys[i] = (int)ev.getY(i);
                if ((action == MotionEvent.ACTION_DOWN || action == MotionEvent.ACTION_POINTER_DOWN) && i == ai)
                    states[i] = 'D';
                else if ((action == MotionEvent.ACTION_UP || action == MotionEvent.ACTION_POINTER_UP || action == MotionEvent.ACTION_CANCEL) && i == ai)
                    states[i] = 'U';
                else
                    states[i] = 'M';
            }
            IupCanvasHelper.dispatchTouch(ihandlePtr, n, ids, xs, ys, states, ev.getPointerId(0));
        }

        switch (action)
        {
            case MotionEvent.ACTION_DOWN:
                if (IupCanvasHelper.isScrollable(ihandlePtr))
                {
                    touchState = TOUCH_PENDING;
                    touchStartX = touchLastX = ev.getX();
                    touchStartY = touchLastY = ev.getY();
                    if (getParent() != null)
                        getParent().requestDisallowInterceptTouchEvent(true);
                    return true;
                }
                touchState = TOUCH_DIRECT;
                /* Drag-interactive or gesture canvas owns the sequence; parent must not intercept. */
                if (getParent() != null && (IupCanvasHelper.isDragInteractive(ihandlePtr) || IupCanvasHelper.isGestureEnabled(ihandlePtr)))
                    getParent().requestDisallowInterceptTouchEvent(true);
                IupCanvasHelper.dispatchButton(ihandlePtr, 1, 1, x, y, mods, doubleTap.press(this, ev));
                return true;
            case MotionEvent.ACTION_MOVE:
                if (touchState == TOUCH_PENDING && ev.getPointerCount() == 1 &&
                    Math.hypot(ev.getX() - touchStartX, ev.getY() - touchStartY) > touchSlop)
                    touchState = TOUCH_SCROLL;
                if (touchState == TOUCH_SCROLL)
                {
                    float dx = ev.getX() - touchLastX, dy = ev.getY() - touchLastY;
                    touchLastX = ev.getX();
                    touchLastY = ev.getY();
                    IupCanvasHelper.dispatchScroll(ihandlePtr, dx, dy, getWidth(), getHeight());
                }
                else if (touchState == TOUCH_DIRECT)
                    IupCanvasHelper.dispatchMotion(ihandlePtr, x, y, mods, 1);
                return true;
            case MotionEvent.ACTION_UP:
            case MotionEvent.ACTION_CANCEL:
                if (touchState == TOUCH_SCROLL && action == MotionEvent.ACTION_UP)
                    startFling();
                if (touchState == TOUCH_PENDING && action == MotionEvent.ACTION_UP)
                {
                    IupCanvasHelper.dispatchButton(ihandlePtr, 1, 1, x, y, mods, doubleTap.press(this, ev));
                    IupCanvasHelper.dispatchButton(ihandlePtr, 1, 0, x, y, mods, false);
                }
                else if (touchState == TOUCH_DIRECT && action == MotionEvent.ACTION_UP)
                    IupCanvasHelper.dispatchButton(ihandlePtr, 1, 0, x, y, mods, false);
                else if (touchState == TOUCH_DIRECT)
                    IupCanvasHelper.dispatchButton(ihandlePtr, 1, 0, -1, -1, mods, false);
                if (action == MotionEvent.ACTION_UP && (touchState == TOUCH_PENDING || touchState == TOUCH_DIRECT))
                    doubleTap.release(ev);
                else
                    doubleTap.reset();
                touchState = TOUCH_IDLE;
                /* Touch has no hover; fire LEAVEWINDOW_CB to clear it. */
                IupCanvasHelper.dispatchLeaveWindow(ihandlePtr);
                if (action == MotionEvent.ACTION_UP)
                    performClick();
                return true;
        }
        return super.onTouchEvent(ev);
    }

    private void trackVelocity(MotionEvent ev)
    {
        if (ev.getActionMasked() == MotionEvent.ACTION_DOWN)
        {
            flinger.forceFinished(true);
            if (velocityTracker == null)
                velocityTracker = VelocityTracker.obtain();
            else
                velocityTracker.clear();
        }
        if (velocityTracker != null)
            velocityTracker.addMovement(ev);
    }

    private void startFling()
    {
        if (velocityTracker == null)
            return;
        velocityTracker.computeCurrentVelocity(1000, maxFlingVelocity);
        int vx = (int)velocityTracker.getXVelocity(), vy = (int)velocityTracker.getYVelocity();
        if (Math.hypot(vx, vy) < minFlingVelocity)
            return;
        flingLastX = flingLastY = 0;
        flinger.fling(0, 0, vx, vy, Integer.MIN_VALUE, Integer.MAX_VALUE, Integer.MIN_VALUE, Integer.MAX_VALUE);
        postOnAnimation(flingStep);
    }

    @Override
    protected void onDetachedFromWindow()
    {
        flinger.forceFinished(true);
        if (velocityTracker != null)
        {
            velocityTracker.recycle();
            velocityTracker = null;
        }
        super.onDetachedFromWindow();
    }

    @Override
    public boolean performClick()
    {
        /* Accessibility hook; IUP callbacks are dispatched via touch events. */
        return super.performClick();
    }
}
