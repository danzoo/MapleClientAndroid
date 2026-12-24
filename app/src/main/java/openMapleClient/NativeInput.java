package openMapleClient;

import android.app.Activity;
import android.content.Context;
import android.graphics.Color;
import android.graphics.PixelFormat;
import android.os.Handler;
import android.os.Looper;
import android.text.Editable;
import android.text.InputFilter;
import android.text.InputType;
import android.text.Spanned;
import android.text.TextWatcher;
import android.view.Gravity;
import android.view.View;
import android.view.WindowManager;
import android.view.inputmethod.EditorInfo;
import android.view.inputmethod.InputMethodManager;
import android.widget.EditText;
import android.widget.TextView;

/**
 * IME target for the game's own drawn text fields.
 *
 * The native fields render their own text but used to raise the keyboard straight on the activity's
 * window, which has no editor connection: the IME saw inputType 0 and a fallback connection, so
 * Gboard would not leave its English raw keyboard and composed text never committed. This keeps a
 * real EditText in a one-pixel overlay window for as long as a field is being typed into; the IME
 * talks to it, and the game polls the text and the enter action back.
 */
public final class NativeInput {
    private static final Handler UI = new Handler(Looper.getMainLooper());
    private static final Object LOCK = new Object();

    private static Activity owner;
    private static WindowManager windows;
    private static EditText field;
    private static WindowManager.LayoutParams fieldParams;
    private static boolean applying;
    private static boolean attached;
    private static String pendingText;
    private static boolean pendingEnter;

    private NativeInput() {
    }

    /** Opens the IME for a native field, seeding it with the field's current text. */
    public static void open(Object activityObject, String text, int limit, int byteLimit) {
        if (!(activityObject instanceof Activity)) {
            return;
        }

        final Activity target = (Activity) activityObject;
        final String seed = text == null ? "" : text;

        synchronized (LOCK) {
            pendingText = null;
            pendingEnter = false;
        }

        UI.post(() -> show(target, seed, limit, byteLimit));
    }

    /** Withdraws the IME and the overlay. */
    public static void close() {
        UI.post(NativeInput::detach);
    }

    /** Tears the overlay down for good; called when the activity is going away. */
    public static void shutdown() {
        if (Looper.myLooper() == Looper.getMainLooper()) {
            detach();
        } else {
            UI.post(NativeInput::detach);
        }
    }

    /** Latest text typed into the overlay since the last take, or null when nothing changed. */
    public static String takeText() {
        synchronized (LOCK) {
            String text = pendingText;
            pendingText = null;
            return text;
        }
    }

    /** Whether the IME's action key was pressed since the last take. */
    public static boolean takeEnter() {
        synchronized (LOCK) {
            boolean enter = pendingEnter;
            pendingEnter = false;
            return enter;
        }
    }

    /** True while the overlay EditText holds the IME. */
    public static boolean isActive() {
        return attached && field != null && field.hasFocus();
    }

    private static void show(Activity target, String text, int limit, int byteLimit) {
        ensureField(target, limit, byteLimit);

        if (field == null) {
            return;
        }

        if (!field.getText().toString().equals(text)) {
            applying = true;
            field.setText(text);
            field.setSelection(field.getText().length());
            applying = false;
        }

        synchronized (LOCK) {
            pendingText = null;
            pendingEnter = false;
        }

        if (!attached) {
            try {
                windows.addView(field, fieldParams);
                attached = true;
            } catch (Exception e) {
                attached = false;
                return;
            }
        }

        field.post(() -> {
            if (field == null) {
                return;
            }
            field.requestFocus();
            InputMethodManager imm = keyboard(target);
            if (imm != null) {
                imm.showSoftInput(field, InputMethodManager.SHOW_IMPLICIT);
            }
        });
    }

    private static void ensureField(Activity target, int limit, int byteLimit) {
        if (owner != target) {
            detach();
            owner = target;
            windows = target.getWindowManager();
        }

        if (field == null) {
            EditText view = new EditText(target);
            view.setBackgroundColor(Color.TRANSPARENT);
            view.setTextColor(Color.TRANSPARENT);
            view.setTextSize(1);
            view.setPadding(0, 0, 0, 0);
            view.setCursorVisible(false);
            view.setSingleLine(true);
            view.setInputType(InputType.TYPE_CLASS_TEXT);
            // The overlay is one pixel square; without this flag the IME opens its fullscreen
            // extract editor over the whole game instead of the normal on-screen keyboard.
            view.setImeOptions(EditorInfo.IME_ACTION_DONE | EditorInfo.IME_FLAG_NO_EXTRACT_UI);
            view.addTextChangedListener(new TextWatcher() {
                @Override
                public void beforeTextChanged(CharSequence s, int start, int count, int after) {
                }

                @Override
                public void onTextChanged(CharSequence s, int start, int before, int count) {
                }

                @Override
                public void afterTextChanged(Editable s) {
                    if (applying) {
                        return;
                    }
                    synchronized (LOCK) {
                        pendingText = s.toString();
                    }
                }
            });
            view.setOnEditorActionListener((TextView v, int actionId, android.view.KeyEvent event) -> {
                synchronized (LOCK) {
                    pendingEnter = true;
                }
                return true;
            });
            field = view;
        }

        if (limit > 0 || byteLimit > 0) {
            field.setFilters(new InputFilter[]{new FieldFilter(limit, byteLimit)});
        } else {
            field.setFilters(new InputFilter[0]);
        }

        if (fieldParams == null) {
            WindowManager.LayoutParams params = new WindowManager.LayoutParams(
                    1, 1,
                    WindowManager.LayoutParams.TYPE_APPLICATION_PANEL,
                    WindowManager.LayoutParams.FLAG_NOT_TOUCH_MODAL
                            | WindowManager.LayoutParams.FLAG_LAYOUT_IN_SCREEN,
                    PixelFormat.TRANSLUCENT);
            params.gravity = Gravity.TOP | Gravity.START;
            params.x = 0;
            params.y = 0;
            params.layoutInDisplayCutoutMode =
                    WindowManager.LayoutParams.LAYOUT_IN_DISPLAY_CUTOUT_MODE_SHORT_EDGES;
            params.softInputMode = WindowManager.LayoutParams.SOFT_INPUT_ADJUST_PAN
                    | WindowManager.LayoutParams.SOFT_INPUT_STATE_ALWAYS_VISIBLE;
            fieldParams = params;
        }
    }

    private static void detach() {
        synchronized (LOCK) {
            pendingText = null;
            pendingEnter = false;
        }

        if (field == null) {
            return;
        }

        InputMethodManager imm = keyboard(owner);
        if (imm != null) {
            imm.hideSoftInputFromWindow(field.getWindowToken(), 0);
        }

        if (attached && windows != null) {
            try {
                field.clearFocus();
                windows.removeView(field);
            } catch (Exception e) {
                // The window may already be gone with the activity.
            }
        }
        attached = false;
    }

    private static InputMethodManager keyboard(Context context) {
        return context == null ? null
                : (InputMethodManager) context.getSystemService(Activity.INPUT_METHOD_SERVICE);
    }

    /** Caps input by character count and by UTF-8 byte length, matching the native field's limits. */
    private static final class FieldFilter implements InputFilter {
        private final int maxChars;
        private final int maxBytes;

        FieldFilter(int maxChars, int maxBytes) {
            this.maxChars = maxChars;
            this.maxBytes = maxBytes;
        }

        @Override
        public CharSequence filter(CharSequence source, int start, int end, Spanned dest,
                                   int dstart, int dend) {
            if ((maxChars <= 0 && maxBytes <= 0) || source.length() == 0) {
                return null;
            }

            int chars = 0;
            int bytes = 0;

            for (int i = 0; i < dest.length(); ) {
                int cp = Character.codePointAt(dest, i);
                int step = Character.charCount(cp);

                if (i < dstart || i >= dend) {
                    chars++;
                    bytes += utf8Length(cp);
                }

                i += step;
            }

            int acceptedEnd = start;

            for (int i = start; i < end; ) {
                int cp = Character.codePointAt(source, i);
                int step = Character.charCount(cp);
                int nextChars = chars + 1;
                int nextBytes = bytes + utf8Length(cp);

                if ((maxChars > 0 && nextChars > maxChars)
                        || (maxBytes > 0 && nextBytes > maxBytes)) {
                    break;
                }

                chars = nextChars;
                bytes = nextBytes;
                acceptedEnd = i + step;
                i += step;
            }

            if (acceptedEnd >= end) {
                return null;
            }

            return source.subSequence(start, acceptedEnd);
        }

        private static int utf8Length(int cp) {
            if (cp < 0x80) {
                return 1;
            }
            if (cp < 0x800) {
                return 2;
            }
            if (cp < 0x10000) {
                return 3;
            }
            return 4;
        }
    }
}
