package com.quell.app;

import android.app.NativeActivity;
import android.content.ClipData;
import android.content.ClipboardManager;
import android.content.Context;
import android.content.Intent;
import android.graphics.drawable.GradientDrawable;
import android.net.Uri;
import android.os.Bundle;
import android.text.Editable;
import android.text.InputType;
import android.text.TextWatcher;
import android.util.TypedValue;
import android.view.Gravity;
import android.view.MotionEvent;
import android.view.View;
import android.view.ViewTreeObserver;
import android.view.inputmethod.EditorInfo;
import android.view.inputmethod.InputMethodManager;
import android.widget.EditText;
import android.widget.FrameLayout;
import android.widget.TextView;

import java.nio.charset.StandardCharsets;

/**
 * Platform bridge. All app logic and UI live in C (ui/, core/).
 * Text entry uses a REAL Android EditText laid over the C-drawn field, so the phone's own keyboard
 * (Gboard/Samsung/etc.), clipboard suggestions, long-press Paste, autofill and non-English input all work.
 */
public class MainActivity extends NativeActivity {
    static { System.loadLibrary("quell"); }

    // ---- native callbacks (implemented in main.c; they only queue work for the render thread) ----
    private static native void nativeText(byte[] utf8);
    private static native void nativeDone();
    private static native void nativeKeyboard(int px);

    private EditText input;
    private boolean mute;                 // true while we set the text ourselves
    private InputMethodManager imm;
    private int maxH, lastW, lastKb = -1;

    @Override protected void onCreate(Bundle b) {
        super.onCreate(b);
        imm = (InputMethodManager) getSystemService(Context.INPUT_METHOD_SERVICE);
        // NativeActivity resizes the window for the keyboard (adjustResize): we detect "keyboard visible"
        // as "window got much shorter than the tallest height seen in this orientation".
        final View decor = getWindow().getDecorView();
        decor.getViewTreeObserver().addOnGlobalLayoutListener(new ViewTreeObserver.OnGlobalLayoutListener() {
            @Override public void onGlobalLayout() {
                int w = decor.getWidth(), h = decor.getHeight();
                if (w != lastW) { lastW = w; maxH = 0; }
                if (h > maxH) maxH = h;
                int kb = (maxH > 0 && h < maxH * 0.85f) ? (maxH - h) : 0;
                if (kb != lastKb) { lastKb = kb; nativeKeyboard(kb); }
            }
        });
    }

    // ---------------- called from C ----------------
    /** Opens the exact saved URL with ACTION_VIEW. False if no app can handle it. */
    public boolean openUrl(String url) {
        try {
            Intent i = new Intent(Intent.ACTION_VIEW, Uri.parse(url));
            i.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK);
            startActivity(i);
            return true;
        } catch (Exception e) { return false; }
    }

    /** Current clipboard text, or null. */
    public String clipboardText() {
        try {
            ClipboardManager cm = (ClipboardManager) getSystemService(Context.CLIPBOARD_SERVICE);
            if (cm == null || !cm.hasPrimaryClip()) return null;
            ClipData.Item it = cm.getPrimaryClip().getItemAt(0);
            CharSequence t = it.coerceToText(this);
            return t == null ? null : t.toString();
        } catch (Exception e) { return null; }
    }

    /** Show the system keyboard for a text field. kind: 0 title, 1 search, 2 URL, 3 selection list. */
    public void inputBegin(final byte[] text, final String hint, final int kind, final boolean multi,
                           final float textPx, final float padX, final float padY, final float radius) {
        runOnUiThread(new Runnable() { @Override public void run() {
            if (input == null) {
                input = new EditText(MainActivity.this);
                input.setTextColor(0xFFF2F3F8);
                input.setHintTextColor(0xFF9AA0BC);
                input.setHighlightColor(0x667C5CFF);
                input.setIncludeFontPadding(false);
                input.setFocusable(true);
                input.setFocusableInTouchMode(true);
                input.setCursorVisible(true);
                input.setSelectAllOnFocus(false);
                input.addTextChangedListener(new TextWatcher() {
                    @Override public void beforeTextChanged(CharSequence s, int a, int b, int c) {}
                    @Override public void onTextChanged(CharSequence s, int a, int b, int c) {}
                    @Override public void afterTextChanged(Editable e) { if (!mute) nativeText(e.toString().getBytes(StandardCharsets.UTF_8)); }
                });
                input.setOnEditorActionListener(new TextView.OnEditorActionListener() {
                    @Override public boolean onEditorAction(TextView v, int actionId, android.view.KeyEvent ev) { hideInput(); nativeDone(); return true; }
                });
                addContentView(input, new FrameLayout.LayoutParams(10, 10));
            }
            GradientDrawable bg = new GradientDrawable();
            bg.setColor(0xFF282E4A); bg.setCornerRadius(radius);
            bg.setStroke(Math.max(2, (int) (radius / 6)), 0xFF7C5CFF);
            input.setBackground(bg);
            input.setTextSize(TypedValue.COMPLEX_UNIT_PX, textPx);
            input.setHint(hint);
            input.setPadding((int) padX, (int) padY, (int) padX, (int) padY);
            input.setGravity(multi ? (Gravity.TOP | Gravity.START) : (Gravity.CENTER_VERTICAL | Gravity.START));
            int t = InputType.TYPE_CLASS_TEXT;
            if (kind == 0) t |= InputType.TYPE_TEXT_FLAG_CAP_WORDS;
            else if (kind == 2) t |= InputType.TYPE_TEXT_VARIATION_URI;
            else if (kind == 3) t |= InputType.TYPE_TEXT_FLAG_NO_SUGGESTIONS;
            if (multi) {
                t |= InputType.TYPE_TEXT_FLAG_MULTI_LINE;
                input.setSingleLine(false);
                input.setMaxLines(3);
                input.setHorizontallyScrolling(false);
            } else {
                input.setSingleLine(true);
                input.setHorizontallyScrolling(true);
            }
            input.setRawInputType(t);
            input.setImeOptions(EditorInfo.IME_ACTION_DONE | EditorInfo.IME_FLAG_NO_EXTRACT_UI);
            setTextQuiet(text);
            input.setVisibility(View.VISIBLE);
            input.setAlpha(1f);
            input.bringToFront();
            input.requestFocus();
            input.post(new Runnable() { @Override public void run() {
                input.bringToFront();
                imm.showSoftInput(input, InputMethodManager.SHOW_IMPLICIT);
            }});
        }});
    }

    /** Move/size the native field over the C-drawn one (device pixels). */
    public void inputRect(final int x, final int y, final int w, final int h, final boolean visible) {
        runOnUiThread(new Runnable() { @Override public void run() {
            if (input == null) return;
            android.view.ViewGroup.LayoutParams lp = input.getLayoutParams();
            if (lp.width != w || lp.height != h) { lp.width = w; lp.height = h; input.setLayoutParams(lp); }
            input.setTranslationX(x); input.setTranslationY(y);
            input.setVisibility(visible ? View.VISIBLE : View.INVISIBLE);
            input.setAlpha(visible ? 1f : 0f);
            if (visible) input.bringToFront();
        }});
    }

    /** App changed the text (Paste / Clear buttons). */
    public void inputText(final byte[] text) {
        runOnUiThread(new Runnable() { @Override public void run() { if (input != null) setTextQuiet(text); } });
    }

    public void inputEnd() {
        runOnUiThread(new Runnable() { @Override public void run() { hideInput(); } });
    }

    /** Touches that land on the native field are forwarded here (NativeActivity owns the input queue). */
    public void forwardTouch(final int action, final float x, final float y, final long downMs, final long whenMs) {
        runOnUiThread(new Runnable() { @Override public void run() {
            if (input == null || input.getVisibility() != View.VISIBLE) return;
            MotionEvent e = MotionEvent.obtain(downMs, whenMs, action, x - input.getTranslationX(), y - input.getTranslationY(), 0);
            input.dispatchTouchEvent(e);
            e.recycle();
        }});
    }

    // ---------------- helpers (UI thread) ----------------
    private void setTextQuiet(byte[] utf8) {
        mute = true;
        try { input.setText(new String(utf8, StandardCharsets.UTF_8)); input.setSelection(input.length()); }
        finally { mute = false; }
    }

    private void hideInput() {
        if (input == null) return;
        try { imm.hideSoftInputFromWindow(input.getWindowToken(), 0); } catch (Exception ignored) {}
        input.clearFocus();
        input.setVisibility(View.GONE);
    }
}
