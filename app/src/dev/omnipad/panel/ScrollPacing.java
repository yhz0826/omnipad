// SPDX-License-Identifier: GPL-3.0-or-later

package dev.omnipad.panel;

/** Presentation timing for a single finger. The UI thread owns one per panel. */
final class ScrollPacing {
    // Android 12 and 13 keep the last MOVE's velocity on UP. Apply the velocity
    // tracker's stopped-pointer timeout at lift and when renewing a drag.
    static final long STOPPED_MS = 40;

    private float startX, startY;
    private float slopSq;
    private long lastMoveAt;
    private boolean dragging;

    void down(float x, float y, int touchSlop) {
        startX = x;
        startY = y;
        slopSq = (float) touchSlop * touchSlop;
        lastMoveAt = -1;
        dragging = false;
    }

    boolean move(float x, float y, long at) {
        lastMoveAt = at;
        // Keep pacing when a drag reverses and crosses its starting point.
        if (!dragging) {
            float dx = x - startX, dy = y - startY;
            dragging = dx * dx + dy * dy > slopSq;
        }
        return dragging;
    }

    boolean fling(float x, float y, long at, double speed, int minimumSpeed) {
        if (lastMoveAt < 0 || at - lastMoveAt > STOPPED_MS || speed < minimumSpeed) return false;
        float dx = x - startX, dy = y - startY;
        return dx * dx + dy * dy > slopSq;
    }

    // A faster guest on a slower screen must be able to replace queued frames.
    static long dragWaitNanos(int guestHz, float screenHz) {
        return guestHz >= 90 && Math.abs(screenHz - guestHz) < 1 ? Math.round(1e9 / screenHz) : 0;
    }

    // Only the matched 120 Hz path has reversal timing measurements.
    static long retouchPeriodNanos(int guestHz, float screenHz) {
        return guestHz == 120 ? dragWaitNanos(guestHz, screenHz) : 0;
    }
}
