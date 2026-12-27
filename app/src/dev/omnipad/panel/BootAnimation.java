// SPDX-License-Identifier: GPL-3.0-or-later

package dev.omnipad.panel;

import android.graphics.Canvas;
import android.graphics.Paint;
import android.graphics.Path;

/**
 * What the panel shows while iPadOS is not there yet: a tablet draws in outline, its screen
 * lights up, and an "O" mark appears and glows — the app's icon, as in the launcher.
 * The picture is a function of time alone and is drawn in its own units: the tablet is
 * WIDTH wide, its middle at x = 0, y grows downwards.
 */
final class BootAnimation {
    /** Seconds after which the story has been told; from then on the picture only idles. */
    static final float INTRO = 3.2f;
    /** The tablet's width and how far it reaches above and below the origin. */
    static final float WIDTH = 200, TOP = -170, BOTTOM = 170;

    private static final int WHITE = 0xFFF5F5F7, GREEN = 0xFF3DDC84;

    // The story, in seconds.
    private static final float OUTLINE = 0.8f;                       // the tablet draws in
    private static final float SCREEN_ON = 1.0f, SCREEN_LIT = 1.5f;  // the screen lights up
    private static final float O_IN = 1.7f, O_SHOWN = 2.3f;          // the O mark appears
    private static final float GLOW = 2.8f;                         // it glows and settles

    // The tablet's geometry (matching ic_launcher_foreground.xml proportions scaled to WIDTH).
    private static final float HALF = 84, TAB_TOP = -152, TAB_BOT = 152, CORNER = 22;
    private static final float SCREEN_INSET = 24;
    private static final float O_RADIUS = 42, O_RING = 16;

    private final Paint fill = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint stroke = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Path frame = new Path(), oMark = new Path(), oHole = new Path();

    BootAnimation() {
        frame.addRoundRect(-HALF, TAB_TOP, HALF, TAB_BOT,
                new float[] {CORNER, CORNER, CORNER, CORNER, CORNER, CORNER, CORNER, CORNER},
                Path.Direction.CW);
        oMark.addCircle(0, 0, O_RADIUS, Path.Direction.CW);
        oHole.addCircle(0, 0, O_RADIUS - O_RING, Path.Direction.CCW);
        oMark.op(oHole, Path.Op.DIFFERENCE);
        stroke.setStyle(Paint.Style.STROKE);
        stroke.setStrokeJoin(Paint.Join.ROUND);
        stroke.setStrokeWidth(14);
    }

    /** Draws the picture at `t` seconds, its origin at (cx, cy), `unit` pixels to a unit. */
    void draw(Canvas c, float cx, float cy, float unit, float t) {
        c.save();
        c.translate(cx, cy);
        c.scale(unit, unit);

        // The tablet outline fades in.
        float draw = seg(t, 0, OUTLINE);
        stroke.setColor(GREEN);
        stroke.setAlpha((int) (255 * smooth(draw)));
        c.drawPath(frame, stroke);

        // The body fills in behind the outline.
        float body = seg(t, OUTLINE * 0.6f, OUTLINE + 0.3f);
        fill.setColor(GREEN);
        fill.setAlpha((int) (255 * smooth(body) * 0.25f));
        c.drawPath(frame, fill);

        // The screen lights up: a soft green glow inside the frame.
        float lit = seg(t, SCREEN_ON, SCREEN_LIT);
        if (lit > 0) {
            float glow = 0.12f + 0.08f * sin(TAU * (t - SCREEN_LIT) / 2.4f);  // gentle breathing
            fill.setColor(WHITE);
            fill.setAlpha((int) (255 * glow * smooth(lit)));
            c.drawRoundRect(-HALF + SCREEN_INSET, TAB_TOP + SCREEN_INSET * 2.2f,
                    HALF - SCREEN_INSET, TAB_BOT - SCREEN_INSET * 2.2f, 12, 12, fill);
        }

        // The O mark scales in and glows.
        float oIn = seg(t, O_IN, O_SHOWN);
        if (oIn > 0) {
            float glow = t < GLOW ? 0.55f + 0.45f * smooth(seg(t, O_SHOWN, GLOW))
                    : 1f - 0.18f * (0.5f - 0.5f * cos(TAU * (t - GLOW) / 2.8f));
            float scale = 0.7f + 0.3f * backOut(oIn);
            c.save();
            c.scale(scale, scale, 0, 0);
            fill.setColor(GREEN);
            fill.setAlpha((int) (255 * glow * smooth(oIn)));
            c.drawPath(oMark, fill);
            c.restore();
        }

        c.restore();
    }

    // ---- arithmetic ----

    private static final float TAU = (float) (2 * Math.PI);

    private static float sin(float a) {
        return (float) Math.sin(a);
    }

    private static float cos(float a) {
        return (float) Math.cos(a);
    }

    /** How far `t` is through [from, to], from 0 to 1. */
    private static float seg(float t, float from, float to) {
        return Math.max(0, Math.min(1, (t - from) / (to - from)));
    }

    private static float smooth(float u) {
        return u * u * (3 - 2 * u);
    }

    /** Arrives fast, overshoots and settles. */
    private static float backOut(float u) {
        float v = u - 1;
        return 1 + v * v * (2.7f * v + 1.7f);
    }
}
