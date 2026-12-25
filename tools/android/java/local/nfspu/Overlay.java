package local.nfspu;

import android.content.Context;
import android.graphics.Canvas;
import android.graphics.Paint;
import android.view.KeyEvent;
import android.view.MotionEvent;
import android.view.View;
import org.libsdl.app.SDLControllerManager;

/** An on-screen pad in the Xbox arrangement, seen by SDL as a game controller,
 *  so src/pad.c treats it like any other.  Touches off the controls fall
 *  through to the game (menu taps). */
class Overlay extends View {
    private static final int ID = 0x4E4653;   // no real InputDevice has it

    private static final class Control {
        final String name;
        final float x, y, r;   // x: from the left edge if >= 0, else from the right; all in screen heights
        final int color, key, axis;   // key: Android key code; axis: first SDL controller axis
        int pointer = -1;
        float dx, dy;
        int keys;   // d-pad: bit mask of the pressed directions
        float px, py, pr;

        Control(String name, float x, float y, float r, int color, int key, int axis) {
            this.name = name; this.x = x; this.y = y; this.r = r; this.color = color; this.key = key; this.axis = axis;
        }
    }

    private static final int WHITE = 0xFFFFFF;
    private final Control start = new Control("START", -.40f, .08f, .055f, WHITE, KeyEvent.KEYCODE_BUTTON_START, -1);
    private final Control[] controls = {
        new Control("LT", .12f, .11f, .10f, WHITE, 0, 4),
        new Control("LB", .11f, .30f, .075f, WHITE, KeyEvent.KEYCODE_BUTTON_L1, -1),
        new Control("SEL", .40f, .08f, .055f, WHITE, KeyEvent.KEYCODE_BUTTON_SELECT, -1),
        new Control("+", .36f, .49f, .11f, WHITE, KeyEvent.KEYCODE_DPAD_UP, -1),
        new Control("L", .21f, .76f, .17f, WHITE, 0, 0),
        new Control("RT", -.12f, .11f, .10f, WHITE, 0, 5),
        new Control("RB", -.11f, .30f, .075f, WHITE, KeyEvent.KEYCODE_BUTTON_R1, -1),
        start,
        new Control("Y", -.21f, .40f, .07f, 0xF2C200, KeyEvent.KEYCODE_BUTTON_Y, -1),
        new Control("X", -.34f, .53f, .07f, 0x2F7DE1, KeyEvent.KEYCODE_BUTTON_X, -1),
        new Control("B", -.08f, .53f, .07f, 0xE0453A, KeyEvent.KEYCODE_BUTTON_B, -1),
        new Control("A", -.21f, .66f, .07f, 0x4CB848, KeyEvent.KEYCODE_BUTTON_A, -1),
        new Control("R", -.39f, .83f, .13f, WHITE, 0, 2),
        new Control("R3", -.12f, .86f, .06f, WHITE, KeyEvent.KEYCODE_BUTTON_THUMBR, -1),
    };
    private final Paint paint = new Paint(Paint.ANTI_ALIAS_FLAG);
    private boolean added;

    // SDL reads an untouched trigger axis as half pressed, and drops values sent
    // before the game opens the pad: say where the triggers rest until it has
    private final Runnable rest = new Runnable() {
        @Override
        public void run() {
            if (!added) {
                // all buttons of SDL_GameControllerButton 0..14, all six axes
                SDLControllerManager.nativeAddJoystick(ID, "Touch pad", "nfspu-touch", 0, 0, false, 0x7FFF, 6, 0x3F, 0, 0);
                added = true;
            }
            for (Control c : controls)
                if ((c.axis == 4 || c.axis == 5) && c.pointer < 0) SDLControllerManager.onNativeJoy(ID, c.axis, -1);
            postDelayed(this, 500);
        }
    };

    Overlay(Context context) {
        super(context);
        paint.setTextAlign(Paint.Align.CENTER);
        paint.setFakeBoldText(true);
    }

    @Override
    protected void onAttachedToWindow() {
        super.onAttachedToWindow();
        postDelayed(rest, 1000);   // after SDL's controller setup
    }

    void start(boolean down) {
        button(start.key, down);
    }

    private static void button(int key, boolean down) {
        if (down) SDLControllerManager.onNativePadDown(ID, key);
        else SDLControllerManager.onNativePadUp(ID, key);
    }

    @Override
    protected void onSizeChanged(int w, int h, int ow, int oh) {
        for (Control c : controls) {
            c.px = c.x >= 0 ? c.x * h : w + c.x * h;
            c.py = c.y * h;
            c.pr = c.r * h;
        }
    }

    @Override
    protected void onDraw(Canvas canvas) {
        for (Control c : controls) {
            boolean on = c.pointer >= 0;
            paint.setStyle(Paint.Style.FILL);
            paint.setColor((on ? 0x90000000 : 0x40000000) | c.color);
            canvas.drawCircle(c.px, c.py, c.pr, paint);
            paint.setStyle(Paint.Style.STROKE);
            paint.setStrokeWidth(c.pr * .05f);
            paint.setColor(0xA0FFFFFF);
            canvas.drawCircle(c.px, c.py, c.pr, paint);
            paint.setStyle(Paint.Style.FILL);
            paint.setColor(0xD0FFFFFF);
            if (c.axis == 0 || c.axis == 2)   // a stick: its knob
                canvas.drawCircle(c.px + c.dx * c.pr * .6f, c.py + c.dy * c.pr * .6f, c.pr * .35f, paint);
            else if (c.name.equals("+")) {
                float a = c.pr * .2f, b = c.pr * .75f;
                canvas.drawRect(c.px - a, c.py - b, c.px + a, c.py + b, paint);
                canvas.drawRect(c.px - b, c.py - a, c.px + b, c.py + a, paint);
            } else {
                paint.setTextSize(c.pr * (c.name.length() > 2 ? .6f : .9f));
                canvas.drawText(c.name, c.px, c.py - (paint.ascent() + paint.descent()) / 2, paint);
            }
        }
    }

    @Override
    public boolean onTouchEvent(MotionEvent e) {
        int action = e.getActionMasked(), i = e.getActionIndex();
        if (action == MotionEvent.ACTION_DOWN || action == MotionEvent.ACTION_POINTER_DOWN) {
            for (Control c : controls) {
                if (c.pointer < 0 && Math.hypot(e.getX(i) - c.px, e.getY(i) - c.py) <= c.pr * 1.15) {
                    c.pointer = e.getPointerId(i);
                    press(c, e.getX(i), e.getY(i), true);
                    invalidate();
                    return true;
                }
            }
            return action != MotionEvent.ACTION_DOWN;   // not ours: the game gets it
        }
        for (Control c : controls) {
            if (c.pointer < 0) continue;
            int at = e.findPointerIndex(c.pointer);
            boolean up = action == MotionEvent.ACTION_CANCEL
                    || (action == MotionEvent.ACTION_UP || action == MotionEvent.ACTION_POINTER_UP) && at == i;
            if (up) {
                c.pointer = -1;
                press(c, c.px, c.py, false);
            } else if (action == MotionEvent.ACTION_MOVE && at >= 0) {
                press(c, e.getX(at), e.getY(at), true);
            }
        }
        invalidate();
        return true;
    }

    private void press(Control c, float x, float y, boolean down) {
        if (c.axis == 0 || c.axis == 2) {
            float dx = down ? (x - c.px) / c.pr : 0, dy = down ? (y - c.py) / c.pr : 0;
            float len = (float) Math.hypot(dx, dy);
            if (len > 1) { dx /= len; dy /= len; }
            c.dx = dx;
            c.dy = dy;
            SDLControllerManager.onNativeJoy(ID, c.axis, dx);
            SDLControllerManager.onNativeJoy(ID, c.axis + 1, dy);
        } else if (c.axis >= 0) {
            SDLControllerManager.onNativeJoy(ID, c.axis, down ? 1 : -1);
        } else if (c.name.equals("+")) {
            float dx = down ? (x - c.px) / c.pr : 0, dy = down ? (y - c.py) / c.pr : 0;
            int keys = (dy < -.3f ? 1 : 0) | (dy > .3f ? 2 : 0) | (dx < -.3f ? 4 : 0) | (dx > .3f ? 8 : 0);
            int[] code = { KeyEvent.KEYCODE_DPAD_UP, KeyEvent.KEYCODE_DPAD_DOWN, KeyEvent.KEYCODE_DPAD_LEFT, KeyEvent.KEYCODE_DPAD_RIGHT };
            for (int k = 0; k < 4; k++)
                if (((keys ^ c.keys) >> k & 1) != 0) button(code[k], (keys >> k & 1) != 0);
            c.keys = keys;
        } else if (!down || c.keys == 0) {
            button(c.key, down);
            c.keys = down ? 1 : 0;
        }
    }
}
