package openMapleClient;

import android.app.Activity;
import android.graphics.Canvas;
import android.graphics.Color;
import android.graphics.ColorFilter;
import android.graphics.Paint;
import android.graphics.Path;
import android.graphics.PixelFormat;
import android.graphics.Rect;
import android.graphics.drawable.Drawable;
import android.graphics.drawable.GradientDrawable;
import android.graphics.drawable.LayerDrawable;
import android.graphics.drawable.StateListDrawable;
import android.os.Handler;
import android.os.Looper;
import android.text.InputType;
import android.text.Spannable;
import android.text.SpannableString;
import android.text.style.TypefaceSpan;
import android.util.DisplayMetrics;
import android.view.Gravity;
import android.view.View;
import android.view.ViewGroup;
import android.view.WindowManager;
import android.widget.Button;
import android.widget.CheckBox;
import android.widget.EditText;
import android.widget.FrameLayout;
import android.widget.LinearLayout;
import android.widget.TextView;
import android.widget.Toast;

import java.util.ArrayDeque;

/**
 * Android login form shown over the game surface, the same way as {@link NativeChat} and
 * {@link NativeNpcTalk}: C++ resolves these static methods through the activity's class loader and
 * the window is a {@link WindowManager} panel above the surface. MapleActivity stays the launcher
 * and the game keeps owning the connection - this window only collects the credentials.
 */
public final class NativeLogin {
    private static final int MIN_LENGTH = 6;

    private static final Handler UI = new Handler(Looper.getMainLooper());
    private static final Object QUEUE = new Object();
    private static final ArrayDeque<String[]> OUTGOING = new ArrayDeque<>();

    private static Activity owner;
    private static WindowManager windows;
    private static WindowManager.LayoutParams params;
    private static FrameLayout root;
    private static LinearLayout loginPanel;
    private static LinearLayout registerPanel;
    private static EditText accountField;
    private static EditText passwordField;
    private static EditText confirmField;
    private static CheckBox rememberBox;
    private static TextView loginMessage;
    private static TextView registerMessage;
    private static TextView passwordToggle;
    private static float unit = 1.0f;
    private static float builtUnit = -1.0f;
    private static int centerX;
    private static int centerY;
    private static int screenWidth;
    private static int screenHeight;
    private static boolean passwordVisible;
    private static boolean clickPending;
    private static boolean switching;

    // The classic MapleStory login palette, drawn entirely in code (no art assets): a porcelain
    // panel with a slate frame, sky-blue primary buttons and grey-blue secondary ones. The blues
    // derive from Color::MALIBU and Color::ENDEAVOUR in Graphics/Color.h; the light neutrals
    // follow the original login window's white-and-grey look. The game's own brown notices keep
    // their palette - only this platform form is light.
    private static final int PANEL_TOP = 0xFFFDFDFB;
    private static final int PANEL_BOTTOM = 0xFFE9EDF1;
    private static final int PANEL_EDGE = 0xFF8B97A3;
    private static final int TITLE_INK = 0xFF2B4A66;
    private static final int RULE = 0xFFC9D3DC;
    private static final int INK = 0xFF333B44;
    private static final int HINT = 0xFF9AA6B0;
    private static final int FIELD_EDGE = 0xFFB9C4CE;
    private static final int FIELD_FOCUS = 0xFF3FA9E8;
    private static final int PRIMARY_TOP = 0xFF63BEF2;
    private static final int PRIMARY_BOTTOM = 0xFF2E8FD0;
    private static final int PRIMARY_DOWN_TOP = 0xFF2E8FD0;
    private static final int PRIMARY_DOWN_BOTTOM = 0xFF1E6FA8;
    private static final int PRIMARY_EDGE = 0xFF1D6FA6;
    private static final int SECOND_TOP = 0xFFF7F9FA;
    private static final int SECOND_BOTTOM = 0xFFDDE3E8;
    private static final int SECOND_DOWN = 0xFFC9D2D9;
    private static final int SECOND_EDGE = 0xFFA9B4BE;
    private static final int SECOND_INK = 0xFF44515E;
    private static final int LINK = 0xFF1E7FC2;
    private static final int WARN = 0xFFD9534F;
    private static final int GOOD = 0xFF2E8B57;

    private NativeLogin() {
    }

    /** Called from C++ once per frame while the login state is showing. */
    public static int pending() {
        synchronized (QUEUE) {
            return OUTGOING.size();
        }
    }

    /** Takes the credentials typed into the form, on the thread that owns the connection. */
    public static String[] take() {
        synchronized (QUEUE) {
            return OUTGOING.pollFirst();
        }
    }

    /** Button feedback, consumed by the game's audio thread. */
    public static boolean takeClick() {
        boolean clicked = clickPending;
        clickPending = false;
        return clicked;
    }

    /** A notice from the game can be repeated inside the native form after it is dismissed. */
    public static void setMessage(final String text) {
        UI.post(() -> {
            if (loginMessage != null) {
                loginMessage.setTextColor(WARN);
                loginMessage.setText(text == null ? "" : text);
            }
            if (registerMessage != null) {
                registerMessage.setText("");
            }
        });
    }

    /**
     * Takes the form off the touch path while a login attempt and its notice are on the game
     * surface, then puts it back when the notice is dismissed.
     */
    public static void setActive(final boolean active) {
        UI.post(() -> {
            if (root == null || params == null || windows == null) {
                return;
            }

            if (active) {
                params.alpha = 1.0f;
                params.flags &= ~WindowManager.LayoutParams.FLAG_NOT_TOUCHABLE;
            } else {
                params.alpha = 0.0f;
                params.flags |= WindowManager.LayoutParams.FLAG_NOT_TOUCHABLE;
                clearFocus();
            }

            windows.updateViewLayout(root, params);
        });
    }

    /**
     * Builds the form in the same surface pixels the game draws into. The position and size come
     * from C++ so that the form sits where the old dialog sat instead of following activity metrics.
     */
    public static void show(Object activityObject, final float unitPixels, final int x,
                            final int y, final int width, final int height,
                            final int screenWidth, final int screenHeight) {
        if (!(activityObject instanceof Activity)) {
            return;
        }

        final Activity target = (Activity) activityObject;
        owner = target;
        unit = Math.max(0.5f, unitPixels);

        // The position C++ computes is only a hint: the renderer's view box is not always the
        // surface the WindowManager lays the panel out in, which left the form sitting off to one
        // side. The panel is centred against the real display instead, at the vertical fraction
        // the old dialog occupied (321/600). The size still comes from C++ in interface units.
        UI.post(() -> build(target, width));
    }

    public static void hide() {
        UI.post(() -> {
            if (windows != null && root != null) {
                clearFocus();
                windows.removeView(root);
            }

            windows = null;
            root = null;
            params = null;
            loginPanel = null;
            registerPanel = null;
            accountField = null;
            passwordField = null;
            confirmField = null;
            rememberBox = null;
            loginMessage = null;
            registerMessage = null;
            passwordToggle = null;
            switching = false;
            builtUnit = -1.0f;

            synchronized (QUEUE) {
                OUTGOING.clear();
            }
        });
    }

    private static void build(Activity target, int width) {
        int w = Math.max(px(120), width);

        DisplayMetrics metrics = new DisplayMetrics();
        target.getWindowManager().getDefaultDisplay().getRealMetrics(metrics);
        screenWidth = metrics.widthPixels;
        screenHeight = metrics.heightPixels;
        centerX = screenWidth / 2;
        // Lower than the old dialog's own centre: the title logo sits above it, and a form kept at
        // the old height covered the logo once the fields were made taller.
        centerY = Math.round(screenHeight * 0.56f);

        // Only the width used to be checked: every size inside the form is px(units), so a new
        // magnification with the same width would have left the whole form measured for the old
        // ratio. A re-present at a different unit has to build the view again.
        if (root != null && params != null && params.width == w && builtUnit == unit) {
            recenter();
            setActive(true);
            return;
        }

        if (windows != null && root != null) {
            windows.removeView(root);
        }

        builtUnit = unit;

        root = new FrameLayout(target);
        loginPanel = loginPanel(target);
        registerPanel = registerPanel(target);

        // Both panels stay in the layout; the hidden one is INVISIBLE, not GONE. The window
        // therefore keeps one constant height and never has to be resized or moved on a switch.
        root.addView(loginPanel, new FrameLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT,
                ViewGroup.LayoutParams.WRAP_CONTENT,
                Gravity.CENTER_VERTICAL));
        root.addView(registerPanel, new FrameLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT,
                ViewGroup.LayoutParams.WRAP_CONTENT,
                Gravity.CENTER_VERTICAL));
        loginPanel.setAlpha(1.0f);
        registerPanel.setAlpha(0.0f);
        registerPanel.setVisibility(View.INVISIBLE);

        windows = target.getWindowManager();
        params = new WindowManager.LayoutParams(
                w,
                WindowManager.LayoutParams.WRAP_CONTENT,
                WindowManager.LayoutParams.TYPE_APPLICATION_PANEL,
                WindowManager.LayoutParams.FLAG_NOT_TOUCH_MODAL
                        | WindowManager.LayoutParams.FLAG_LAYOUT_IN_SCREEN,
                PixelFormat.TRANSLUCENT);
        params.gravity = Gravity.TOP | Gravity.START;
        // Match the activity's cutout mode so the form's placement is measured in the same full-screen
        // surface space the game computes it in.
        params.layoutInDisplayCutoutMode =
                WindowManager.LayoutParams.LAYOUT_IN_DISPLAY_CUTOUT_MODE_SHORT_EDGES;
        params.softInputMode = WindowManager.LayoutParams.SOFT_INPUT_ADJUST_PAN;
        params.alpha = 1.0f;
        params.x = Math.max(0, centerX - w / 2);
        params.y = Math.max(0, centerY - px(105));
        windows.addView(root, params);
        // The height is WRAP_CONTENT, so the final position is only known after the first layout.
        root.post(NativeLogin::recenter);

        // The form fades up with the login scene instead of cutting in on top of it. This is the
        // view's own strength, separate from params.alpha, which the game drops while a notice is
        // being answered.
        root.setAlpha(0.0f);
        root.animate().alpha(1.0f).setStartDelay(40).setDuration(260).start();

        AccountStore store = AccountStore.getInstance(target.getApplicationContext());
        if (store.isRememberChecked()) {
            rememberBox.setChecked(true);
            accountField.setText(store.getSavedAccount());
            passwordField.setText(store.getSavedPassword());
        }

        (accountField.getText().length() == 0 ? accountField : passwordField).requestFocus();
    }

    /** Keeps the form centred on the point the old input window occupied after any layout change. */
    private static void recenter() {
        if (root == null || params == null || windows == null) {
            return;
        }

        int height = root.getHeight();

        if (height <= 0) {
            root.post(NativeLogin::recenter);
            return;
        }

        params.x = clamp(centerX - params.width / 2,
                         Math.max(0, screenWidth - params.width));
        params.y = clamp(centerY - height / 2,
                         Math.max(0, screenHeight - height));
        windows.updateViewLayout(root, params);
    }

    /**
     * Cross-fades between the two panels. Both panels remain measured, so the WindowManager view
     * never changes size or position during the switch - only visibility and alpha change.
     */
    private static void switchPanel(final View from, final View to, final Runnable onShown) {
        if (switching || from == null || to == null) {
            return;
        }

        switching = true;
        from.animate().cancel();
        to.animate().cancel();
        to.bringToFront();
        to.setAlpha(0.0f);
        to.setVisibility(View.VISIBLE);
        to.setEnabled(true);
        from.setEnabled(false);
        from.setAlpha(1.0f);

        from.animate().alpha(0.0f).setDuration(120).withEndAction(() -> {
            if (root == null) {
                switching = false;
                return;
            }

            from.setVisibility(View.INVISIBLE);
            from.setAlpha(1.0f);
            to.animate().alpha(1.0f).setDuration(140).withEndAction(() -> {
                if (root == null) {
                    switching = false;
                    return;
                }

                switching = false;
                if (onShown != null) {
                    onShown.run();
                }
            }).start();
        }).start();
    }

    private static LinearLayout loginPanel(Activity target) {
        LinearLayout panel = panel(target);

        TextView title = title(target, "账号登录");

        accountField = field(target, "账号（至少 6 位）", false);
        passwordField = field(target, "密码", true);

        LinearLayout options = row(target);
        rememberBox = new CheckBox(target);
        font(rememberBox);
        rememberBox.setText("保存账号密码");
        rememberBox.setTextSize(android.util.TypedValue.COMPLEX_UNIT_PX, px(14));
        rememberBox.setTextColor(SECOND_INK);
        rememberBox.setButtonDrawable(new CheckMark());
        rememberBox.setPadding(px(6), px(4), 0, px(4));
        options.addView(rememberBox, weight());

        passwordToggle = new TextView(target);
        font(passwordToggle);
        passwordToggle.setText("显示密码");
        passwordToggle.setTextColor(LINK);
        passwordToggle.setTextSize(android.util.TypedValue.COMPLEX_UNIT_PX, px(14));
        passwordToggle.setPadding(px(6), px(6), px(6), px(6));
        passwordToggle.setOnClickListener(v -> togglePassword());
        options.addView(passwordToggle);

        LinearLayout buttons = row(target);
        Button login = button(target, "登录", true);
        login.setTextSize(android.util.TypedValue.COMPLEX_UNIT_PX, px(20));
        login.setOnClickListener(v -> {
            clickPending = true;
            submitLogin();
        });
        buttons.addView(login);

        Button register = button(target, "注册", false);
        register.setTextSize(android.util.TypedValue.COMPLEX_UNIT_PX, px(20));
        register.setOnClickListener(v -> {
            clickPending = true;
            setError(accountField, null);
            setError(passwordField, null);
            loginMessage.setText("");
            switchPanel(loginPanel, registerPanel, () -> confirmField.requestFocus());
        });
        buttons.addView(register, weightGap());

        loginMessage = message(target);

        panel.addView(title);
        panel.addView(rule(target));
        panel.addView(accountField);
        panel.addView(passwordField);
        panel.addView(options);
        panel.addView(buttons);
        panel.addView(loginMessage);
        return panel;
    }

    private static LinearLayout registerPanel(Activity target) {
        LinearLayout panel = panel(target);

        TextView title = title(target, "注册账号");

        final EditText registerAccount = field(target, "账号（至少 6 位）", false);
        final EditText registerPassword = field(target, "密码（至少 6 位）", true);
        confirmField = field(target, "确认密码", true);

        LinearLayout buttons = row(target);
        Button back = button(target, "返回登录", false);
        back.setOnClickListener(v -> {
            clickPending = true;
            registerMessage.setText("");
            setError(registerAccount, null);
            setError(registerPassword, null);
            setError(confirmField, null);
            switchPanel(registerPanel, loginPanel, () -> accountField.requestFocus());
        });
        buttons.addView(back);

        Button confirm = button(target, "确认注册", true);
        confirm.setOnClickListener(v -> {
            clickPending = true;
            register(registerAccount, registerPassword, confirmField);
        });
        buttons.addView(confirm, weightGap());

        registerMessage = message(target);

        panel.addView(title);
        panel.addView(rule(target));
        panel.addView(registerAccount);
        panel.addView(registerPassword);
        panel.addView(confirmField);
        panel.addView(buttons);
        panel.addView(registerMessage);
        return panel;
    }

    private static void submitLogin() {
        String account = text(accountField).trim();
        String password = text(passwordField);

        if (account.isEmpty()) {
            setError(accountField, "请输入账号");
            accountField.requestFocus();
            return;
        }
        if (password.isEmpty()) {
            setError(passwordField, "请输入密码");
            passwordField.requestFocus();
            return;
        }

        AccountStore store = AccountStore.getInstance(owner.getApplicationContext());
        if (rememberBox.isChecked()) {
            store.saveCredentials(account, password);
        } else {
            store.clearSavedCredentials();
        }

        synchronized (QUEUE) {
            OUTGOING.addLast(new String[]{account, password});
        }
    }

    private static void register(EditText account, EditText password, EditText confirm) {
        final String accountText = text(account).trim();
        final String passwordText = text(password);
        final String confirmText = text(confirm);

        setError(account, null);
        setError(password, null);
        setError(confirm, null);

        if (accountText.length() < MIN_LENGTH) {
            setError(account, "账号长度不能少于 6 位");
            return;
        }
        if (passwordText.length() < MIN_LENGTH) {
            setError(password, "密码长度不能少于 6 位");
            return;
        }
        if (!passwordText.equals(confirmText)) {
            setError(confirm, "两次输入的密码不一致");
            return;
        }

        AccountStore store = AccountStore.getInstance(owner.getApplicationContext());
        if (!store.register(accountText, passwordText)) {
            registerMessage.setTextColor(WARN);
            registerMessage.setText("注册失败，请重试");
            return;
        }

        switchPanel(registerPanel, loginPanel, null);
        accountField.setText(accountText);
        passwordField.setText(passwordText);
        loginMessage.setTextColor(GOOD);
        loginMessage.setText("注册成功，请登录");
        toast("注册成功");
    }

    private static void togglePassword() {
        passwordVisible = !passwordVisible;
        passwordField.setInputType(passwordVisible
                ? InputType.TYPE_CLASS_TEXT | InputType.TYPE_TEXT_VARIATION_VISIBLE_PASSWORD
                : InputType.TYPE_CLASS_TEXT | InputType.TYPE_TEXT_VARIATION_PASSWORD);
        // Both password variations reset the typeface to monospace; reapply the bundled face.
        font(passwordField);
        passwordField.setSelection(passwordField.length());
        passwordToggle.setText(passwordVisible ? "隐藏密码" : "显示密码");
    }

    private static void clearFocus() {
        if (accountField != null) {
            accountField.clearFocus();
        }
        if (passwordField != null) {
            passwordField.clearFocus();
        }
        if (confirmField != null) {
            confirmField.clearFocus();
        }
    }

    private static LinearLayout panel(Activity target) {
        LinearLayout panel = new LinearLayout(target);
        panel.setOrientation(LinearLayout.VERTICAL);
        panel.setPadding(px(16), px(14), px(16), px(14));

        // A porcelain plate with a soft top-to-bottom shade, a slate frame and a white inner
        // highlight line - the bevelled look of the original login window, drawn in code.
        GradientDrawable face = new GradientDrawable(
                GradientDrawable.Orientation.TOP_BOTTOM,
                new int[]{PANEL_TOP, PANEL_BOTTOM});
        face.setCornerRadius(px(10));
        face.setStroke(px(1), PANEL_EDGE);

        GradientDrawable highlight = new GradientDrawable();
        highlight.setColor(Color.TRANSPARENT);
        highlight.setCornerRadius(px(9));
        highlight.setStroke(px(1), Color.argb(200, 255, 255, 255));

        LayerDrawable frame = new LayerDrawable(new Drawable[]{face, highlight});
        frame.setLayerInset(1, px(1), px(1), px(1), px(1));
        panel.setBackground(frame);
        return panel;
    }

    private static TextView title(Activity target, String text) {
        TextView view = new TextView(target);
        font(view);
        view.setText(text);
        view.setTextColor(TITLE_INK);
        view.setTextSize(android.util.TypedValue.COMPLEX_UNIT_PX, px(18));
        view.setGravity(Gravity.CENTER);
        view.setShadowLayer(px(1), 0, px(1), Color.argb(90, 255, 255, 255));
        view.setPadding(0, 0, 0, px(6));
        return view;
    }

    /** A thin rule under the title, fading out at both ends like the original window's divider. */
    private static View rule(Activity target) {
        View view = new View(target);
        GradientDrawable line = new GradientDrawable(
                GradientDrawable.Orientation.LEFT_RIGHT,
                new int[]{Color.TRANSPARENT, RULE, RULE, Color.TRANSPARENT});
        view.setBackground(line);
        LinearLayout.LayoutParams size = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, px(1));
        size.bottomMargin = px(10);
        view.setLayoutParams(size);
        return view;
    }

    private static EditText field(Activity target, String hint, boolean password) {
        EditText view = new EditText(target);
        view.setHint(hint);
        view.setHintTextColor(HINT);
        view.setTextColor(INK);
        view.setTextSize(android.util.TypedValue.COMPLEX_UNIT_PX, px(16));
        view.setSingleLine(true);
        view.setMinHeight(px(34));
        view.setInputType(password
                ? InputType.TYPE_CLASS_TEXT | InputType.TYPE_TEXT_VARIATION_PASSWORD
                : InputType.TYPE_CLASS_TEXT);
        // setInputType() forces a monospace face on password/visible-password fields, so the
        // bundled face has to be applied after it rather than before.
        font(view);
        view.setPadding(px(10), px(10), px(10), px(10));
        view.setTextCursorDrawable(cursor(target));

        // A white input well; the frame turns sky-blue while the field has the focus.
        StateListDrawable states = new StateListDrawable();
        states.addState(new int[]{android.R.attr.state_focused},
                fieldFace(Color.WHITE, FIELD_FOCUS, px(2)));
        states.addState(new int[]{}, fieldFace(0xFFF6F8FA, FIELD_EDGE, px(1)));
        view.setBackground(states);

        LinearLayout.LayoutParams size = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        size.bottomMargin = px(8);
        view.setLayoutParams(size);
        return view;
    }

    private static GradientDrawable fieldFace(int fill, int edge, int stroke) {
        GradientDrawable face = new GradientDrawable();
        face.setColor(fill);
        face.setStroke(stroke, edge);
        face.setCornerRadius(px(6));
        return face;
    }

    /** The sky-blue text cursor, replacing the theme's default tint. */
    private static Drawable cursor(Activity target) {
        GradientDrawable bar = new GradientDrawable();
        bar.setColor(FIELD_FOCUS);
        bar.setSize(px(2), 1);
        return bar;
    }

    private static LinearLayout row(Activity target) {
        LinearLayout row = new LinearLayout(target);
        row.setOrientation(LinearLayout.HORIZONTAL);
        row.setPadding(0, px(6), 0, 0);
        return row;
    }

    private static LinearLayout.LayoutParams weight() {
        return new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1.0f);
    }

    /** The gutter between two buttons in a row: wide enough that they read as separate keys. */
    private static LinearLayout.LayoutParams weightGap() {
        LinearLayout.LayoutParams size = weight();
        size.leftMargin = px(10);
        return size;
    }

    private static Button button(Activity target, String text, boolean primary) {
        Button view = new Button(target);
        font(view);
        view.setText(text);
        view.setTextColor(primary ? Color.WHITE : SECOND_INK);
        view.setTextSize(android.util.TypedValue.COMPLEX_UNIT_PX, px(15));
        view.setGravity(Gravity.CENTER);
        view.setTextAlignment(View.TEXT_ALIGNMENT_CENTER);
        view.setIncludeFontPadding(false);
        // The theme's default Button padding made the text sit off-centre once the bundled bold
        // face was applied. Symmetric padding keeps it centred in the box for every button.
        view.setPadding(0, px(4), 0, px(4));
        view.setMinHeight(px(34));
        view.setStateListAnimator(null);
        if (primary) {
            view.setShadowLayer(px(1), 0, px(1), Color.argb(110, 0, 40, 70));
        }

        // Primary: a sky-blue gradient that sinks darker while pressed. Secondary: a light grey
        // plate with a slate edge, the original window's cancel-button look.
        StateListDrawable states = new StateListDrawable();
        if (primary) {
            states.addState(new int[]{android.R.attr.state_pressed},
                    buttonFace(PRIMARY_DOWN_TOP, PRIMARY_DOWN_BOTTOM, PRIMARY_EDGE));
            states.addState(new int[]{},
                    buttonFace(PRIMARY_TOP, PRIMARY_BOTTOM, PRIMARY_EDGE));
        } else {
            states.addState(new int[]{android.R.attr.state_pressed},
                    buttonFace(SECOND_DOWN, SECOND_DOWN, SECOND_EDGE));
            states.addState(new int[]{},
                    buttonFace(SECOND_TOP, SECOND_BOTTOM, SECOND_EDGE));
        }
        view.setBackground(states);

        // A clear gutter between the two buttons: the first sits flush left, the second is
        // pushed away by a full gap, so the pair never reads as one joined bar.
        LinearLayout.LayoutParams size = weight();
        view.setLayoutParams(size);
        return view;
    }

    private static GradientDrawable buttonFace(int top, int bottom, int edge) {
        GradientDrawable face = new GradientDrawable(
                GradientDrawable.Orientation.TOP_BOTTOM, new int[]{top, bottom});
        face.setStroke(px(1), edge);
        face.setCornerRadius(px(6));
        return face;
    }

    private static TextView message(Activity target) {
        TextView view = new TextView(target);
        font(view);
        view.setTextColor(WARN);
        view.setTextSize(android.util.TypedValue.COMPLEX_UNIT_PX, px(14));
        view.setMinHeight(px(20));
        view.setPadding(px(2), px(6), 0, 0);
        return view;
    }

    /** The same bundled face the game's own text uses, loaded once by NativeText. */
    private static void font(TextView view) {
        view.setTypeface(NativeText.getTypeface());
    }

    /**
     * Framework-created text such as EditText error popups ignores the widget's typeface, so the
     * bundled face has to travel with the text itself as a span.
     */
    private static CharSequence styled(String text) {
        SpannableString span = new SpannableString(text == null ? "" : text);
        span.setSpan(new TypefaceSpan(NativeText.getTypeface()), 0, span.length(),
                     Spannable.SPAN_EXCLUSIVE_EXCLUSIVE);
        return span;
    }

    private static void setError(EditText field, String message) {
        field.setError(message == null ? null : styled(message));
    }

    /**
     * A text toast is rendered by SystemUI on this target SDK and would fall back to the system
     * face. Use an in-app view instead so the same bundled typeface is guaranteed.
     */
    @SuppressWarnings("deprecation")
    private static void toast(String message) {
        if (owner == null) {
            return;
        }

        TextView view = new TextView(owner);
        font(view);
        view.setText(message);
        view.setTextColor(INK);
        view.setTextSize(android.util.TypedValue.COMPLEX_UNIT_PX, px(14));
        view.setPadding(px(14), px(8), px(14), px(8));

        GradientDrawable face = new GradientDrawable(
                GradientDrawable.Orientation.TOP_BOTTOM,
                new int[]{PANEL_TOP, PANEL_BOTTOM});
        face.setStroke(px(1), PANEL_EDGE);
        face.setCornerRadius(px(8));
        view.setBackground(face);

        Toast toast = new Toast(owner);
        toast.setView(view);
        toast.setDuration(Toast.LENGTH_SHORT);
        toast.show();
    }

    private static String text(EditText field) {
        return field == null ? "" : field.getText().toString();
    }

    /**
     * The remember-me box, drawn in code: a rounded white well with a slate edge that fills
     * sky-blue with a white tick when checked. Sized in the same interface units as the form.
     */
    private static final class CheckMark extends Drawable {
        private final Paint paint = new Paint(Paint.ANTI_ALIAS_FLAG);
        private final Path tick = new Path();
        private final int side = px(16);

        @Override
        public void draw(Canvas canvas) {
            Rect b = getBounds();
            float x = b.left, y = b.centerY() - side / 2.0f, r = px(4);
            boolean on = isChecked();

            paint.setStyle(Paint.Style.FILL);
            paint.setColor(on ? FIELD_FOCUS : Color.WHITE);
            canvas.drawRoundRect(x, y, x + side, y + side, r, r, paint);
            paint.setStyle(Paint.Style.STROKE);
            paint.setStrokeWidth(px(1));
            paint.setColor(on ? PRIMARY_EDGE : FIELD_EDGE);
            canvas.drawRoundRect(x, y, x + side, y + side, r, r, paint);

            if (on) {
                tick.reset();
                tick.moveTo(x + side * 0.24f, y + side * 0.52f);
                tick.lineTo(x + side * 0.43f, y + side * 0.70f);
                tick.lineTo(x + side * 0.76f, y + side * 0.30f);
                paint.setStyle(Paint.Style.STROKE);
                paint.setStrokeWidth(px(2));
                paint.setStrokeCap(Paint.Cap.ROUND);
                paint.setStrokeJoin(Paint.Join.ROUND);
                paint.setColor(Color.WHITE);
                canvas.drawPath(tick, paint);
            }
        }

        private boolean isChecked() {
            for (int state : getState()) {
                if (state == android.R.attr.state_checked) {
                    return true;
                }
            }
            return false;
        }

        @Override
        public int getIntrinsicWidth() {
            return side;
        }

        @Override
        public int getIntrinsicHeight() {
            return side;
        }

        @Override
        public boolean isStateful() {
            return true;
        }

        @Override
        protected boolean onStateChange(int[] state) {
            invalidateSelf();
            return true;
        }

        @Override
        public void setAlpha(int alpha) {
            paint.setAlpha(alpha);
        }

        @Override
        public void setColorFilter(ColorFilter filter) {
            paint.setColorFilter(filter);
        }

        @Override
        public int getOpacity() {
            return PixelFormat.TRANSLUCENT;
        }
    }

    private static int px(float units) {
        return Math.max(1, Math.round(units * unit));
    }

    private static int clamp(int value, int max) {
        return Math.max(0, Math.min(value, max));
    }
}
