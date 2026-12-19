package openMapleClient;

import android.content.res.AssetManager;
import android.graphics.Bitmap;
import android.graphics.Canvas;
import android.graphics.Color;
import android.graphics.Paint;
import android.graphics.Rect;
import android.graphics.Typeface;

/**
 * Rasterizes single glyphs with the platform text renderer so the native client can draw text as
 * crisply as any other Android app, at any code point (including CJK). Called over JNI from the
 * render thread; software Bitmap/Canvas rendering is safe off the UI thread.
 */
public final class NativeText {
    /**
     * Transparent texels kept around every glyph. The renderer places a glyph's bitmap on the
     * screen one device pixel per texel, so a neighbour in the atlas could never be sampled
     * anyway; the border makes that true even when a position is a fraction of a pixel off.
     */
    private static final int PAD = 1;

    private static final String FONT_PATH = "fonts/AlimamaShuHeiTi-Bold.otf";
    private static final String CHAT_BALLOON_FONT_PATH =
            "fonts/AlibabaPuHuiTi-3-45-Light.otf";

    // Keep these values in sync with Text::FontFamily.
    private static final int FONT_FAMILY_DEFAULT = 0;
    private static final int FONT_FAMILY_CHAT_BALLOON = 1;

    // Greyscale coverage only. Subpixel and linear-text hints are deliberately off: the client
    // uploads a glyph as a single coverage channel, so the horizontal colour weighting LCD text
    // paints would just be thrown away, and the interpolated vertical positioning it implies is
    // one of the reasons two glyphs on a line came out heavier than the other.
    private static final Paint PAINT = new Paint(Paint.ANTI_ALIAS_FLAG);
    private static final Rect BOUNDS = new Rect();

    private static volatile Typeface normalFace = null;
    private static volatile Typeface boldFace = null;
    private static volatile Typeface chatBalloonFace = null;

    // Outline pass for outlined text: strokes the same glyph outline with round joins and caps so
    // the border bends smoothly around corners instead of being four shifted copies of the fill.
    private static final Paint OUTLINE_PAINT = new Paint(Paint.ANTI_ALIAS_FLAG);

    static {
        PAINT.setHinting(Paint.HINTING_ON);
        OUTLINE_PAINT.setHinting(Paint.HINTING_ON);
        OUTLINE_PAINT.setStyle(Paint.Style.STROKE);
        OUTLINE_PAINT.setStrokeJoin(Paint.Join.ROUND);
        OUTLINE_PAINT.setStrokeCap(Paint.Cap.ROUND);
        OUTLINE_PAINT.setColor(Color.WHITE);
    }

    private NativeText() {
    }

    /**
     * Load the bundled faces. Called from the activity before the render thread starts; until this
     * has run the rasterizer keeps using the platform faces.
     */
    public static void init(AssetManager assets) {
        if (normalFace == null) {
            try {
                Typeface face = Typeface.createFromAsset(assets, FONT_PATH);

                normalFace = face;
                boldFace = face;
            } catch (Throwable thrown) {
                normalFace = null;
                boldFace = null;
            }
        }

        if (chatBalloonFace == null) {
            try {
                chatBalloonFace = Typeface.createFromAsset(assets,
                        CHAT_BALLOON_FONT_PATH);
            } catch (Throwable thrown) {
                chatBalloonFace = null;
            }
        }
    }

    private static Typeface selectFace(boolean bold, int fontFamily) {
        if (fontFamily == FONT_FAMILY_CHAT_BALLOON && chatBalloonFace != null) {
            return chatBalloonFace;
        }

        return bold ? boldFace : normalFace;
    }

    public static Typeface getTypeface() {
        return normalFace != null ? normalFace : Typeface.DEFAULT;
    }

    /**
     * The width the platform renderer would give the glyph at the given pixel size, without drawing
     * it. Layout counts these in whole logical pixels, so it is asked for at the logical size and
     * never depends on which target a glyph is later rasterised for.
     */
    public static float measure(int codePoint,
                                float pxSize,
                                boolean bold,
                                int fontFamily) {
        Typeface face = selectFace(bold, fontFamily);

        PAINT.setTextSize(pxSize);
        PAINT.setTypeface(face != null ? face : (bold ? Typeface.DEFAULT_BOLD : Typeface.DEFAULT));

        return PAINT.measureText(new String(Character.toChars(codePoint)));
    }

    /**
     * Render one code point at the given pixel size.
     *
     * @param out receives, when length >= 6: [advance, inkLeft, inkTopAboveBaseline,
     *            inkWidth, inkHeight, ascentAboveBaseline]. ink* mirror FreeType's
     *            bitmap_left / bitmap_top / width / rows so the native layout code can treat a
     *            platform glyph exactly like the bundled faces.
     * @return an ARGB_8888 Bitmap holding white ink with per-pixel alpha = glyph coverage, sized
     *         inkWidth x inkHeight; null for blank glyphs such as space (advance is still valid).
     */
    public static Bitmap rasterize(int codePoint,
                                   float pxSize,
                                   boolean bold,
                                   int fontFamily,
                                   float[] out) {
        String s = new String(Character.toChars(codePoint));

        Typeface face = selectFace(bold, fontFamily);

        PAINT.setTextSize(pxSize);
        PAINT.setTypeface(face != null ? face : (bold ? Typeface.DEFAULT_BOLD : Typeface.DEFAULT));
        PAINT.setColor(Color.WHITE);

        float advance = PAINT.measureText(s);
        Paint.FontMetrics fm = PAINT.getFontMetrics();
        PAINT.getTextBounds(s, 0, s.length(), BOUNDS);

        int w = BOUNDS.width() + 2 * PAD;
        int h = BOUNDS.height() + 2 * PAD;

        if (out != null && out.length >= 6) {
            out[0] = advance;
            out[1] = BOUNDS.left - PAD;
            out[2] = -BOUNDS.top - PAD;
            out[3] = w;
            out[4] = h;
            out[5] = -fm.ascent;
        }

        if (BOUNDS.width() <= 0 || BOUNDS.height() <= 0) {
            return null;
        }

        Bitmap bmp = Bitmap.createBitmap(w, h, Bitmap.Config.ARGB_8888);
        bmp.eraseColor(0);

        Canvas canvas = new Canvas(bmp);
        // Place the pen so the glyph's ink top-left lands at (PAD,PAD): the baseline sits at
        // PAD - BOUNDS.top and the ink starts at PAD - BOUNDS.left.
        canvas.drawText(s, PAD - BOUNDS.left, PAD - BOUNDS.top, PAINT);

        return bmp;
    }

    /**
     * Render the outline of one code point: the glyph's contours stroked in white with round joins
     * and caps, so it forms a smooth border when the fill glyph is drawn over it at the same
     * position.
     *
     * @param strokeWidth stroke width in bitmap pixels; it extends half that far outside the glyph.
     * @param out the same metric layout as {@link #rasterize}, measured around the outlined ink.
     * @return an ARGB_8888 bitmap with white ink and per-pixel alpha = stroke coverage, or null for
     *         blank glyphs.
     */
    public static Bitmap rasterizeOutlined(int codePoint,
                                          float pxSize,
                                          boolean bold,
                                          int fontFamily,
                                          float strokeWidth,
                                          float[] out) {
        String s = new String(Character.toChars(codePoint));
        Typeface face = selectFace(bold, fontFamily);

        PAINT.setStyle(Paint.Style.FILL);
        PAINT.setTextSize(pxSize);
        PAINT.setTypeface(face != null ? face : (bold ? Typeface.DEFAULT_BOLD : Typeface.DEFAULT));
        PAINT.setColor(Color.WHITE);

        float advance = PAINT.measureText(s);
        Paint.FontMetrics fm = PAINT.getFontMetrics();
        PAINT.getTextBounds(s, 0, s.length(), BOUNDS);

        int expand = (int) Math.ceil(strokeWidth * 0.5f) + 1;
        int left = BOUNDS.left - expand;
        int top = BOUNDS.top - expand;
        int right = BOUNDS.right + expand;
        int bottom = BOUNDS.bottom + expand;
        int w = (right - left) + 2 * PAD;
        int h = (bottom - top) + 2 * PAD;

        if (out != null && out.length >= 6) {
            out[0] = advance;
            out[1] = left - PAD;
            out[2] = -top - PAD;
            out[3] = w;
            out[4] = h;
            out[5] = -fm.ascent;
        }

        if (BOUNDS.width() <= 0 || BOUNDS.height() <= 0) {
            return null;
        }

        Bitmap bmp = Bitmap.createBitmap(w, h, Bitmap.Config.ARGB_8888);
        bmp.eraseColor(0);
        Canvas canvas = new Canvas(bmp);

        OUTLINE_PAINT.setTextSize(pxSize);
        OUTLINE_PAINT.setTypeface(face != null ? face : (bold ? Typeface.DEFAULT_BOLD : Typeface.DEFAULT));
        OUTLINE_PAINT.setStrokeWidth(strokeWidth);
        // Pen so the fill ink's top-left sits at (PAD + expand, PAD + expand), leaving room for the
        // stroke and its antialiasing on every side.
        canvas.drawText(s, PAD + expand - BOUNDS.left, PAD + expand - BOUNDS.top, OUTLINE_PAINT);
        return bmp;
    }
}
