package com.android.systemui.blur.ui.viewbinder;

import android.animation.ObjectAnimator;
import android.graphics.drawable.BitmapDrawable;
import android.util.Log;

import com.android.systemui.blur.di.SecPanelBlurBinding.BlurType;

/**
 * The quick panel takes a picture of the screen and blurs it when it starts to open. One UI did both on the main thread, in the
 * first frame: 30 ms on the S8+. Here another thread does it and the panel moves at once, the blur fades in one or two frames later.
 */
public final class DarBlur implements Runnable {
    private static boolean sRunning; // main thread only
    private final SecCapturedBlurContainerBinder mBinder;
    private BitmapDrawable mPicture;
    private boolean mDone;

    private DarBlur(SecCapturedBlurContainerBinder binder) {
        mBinder = binder;
    }

    /** False: not the unlocked panel (the lock screen uses its wallpaper views), One UI does it the old way. */
    public static boolean request(SecCapturedBlurContainerBinder binder, BlurType type) {
        if (type != BlurType.QUICK_PANEL || (Integer) binder.secCapturedBlurBitmapGenerator
                .notificationShadeWindowStateInteractor.statusBarState.getValue() != 0) {
            return false;
        }
        DarBlur blur = new DarBlur(binder);
        if (!sRunning && blur.isMissing() && !binder.secQsUiDisplayModeInteractor.isTablet()) {
            sRunning = true;
            new Thread(blur, "DarBlur").start();
        }
        return true;
    }

    private boolean isMissing() {
        return mBinder.view.getAlpha() > 0 && mBinder.view.getBackground() == null;
    }

    @Override
    public void run() {
        if (!mDone) {
            try {
                mPicture = mBinder.secCapturedBlurBitmapGenerator.getBlurredBitmapWithEffect(BlurType.QUICK_PANEL);
            } catch (RuntimeException e) {
                Log.w("DarBlur", e);
            }
            mDone = true;
            mBinder.mainUIHandler.post(this);
            return;
        }
        sRunning = false;
        if (mPicture != null && isMissing()) {
            mBinder.view.setBackground(mPicture);
            ObjectAnimator.ofInt(mPicture, "alpha", 0, 255).setDuration(100).start();
        }
    }
}
