package com.sec.android.app.camera.shootingmode.slowmotion;

import android.os.Handler;
import android.os.Looper;
import com.sec.android.app.camera.engine.interfaces.Engine;
import com.sec.android.app.camera.engine.interfaces.RecordingManager;
import com.sec.android.app.camera.interfaces.CameraContext;
import com.sec.android.app.camera.interfaces.CameraId;

/** Super slow-mo without the S9's 960 fps sensor: a 2 second 240 fps shot whose middle half plays 8 times slower. */
public class DarSuperSlowPresenter extends SlowMotionPresenter implements Runnable {
    private final Handler mStopHandler = new Handler(Looper.getMainLooper());
    private long mTotalMs;

    public DarSuperSlowPresenter(CameraContext context, SlowMotionContract.View view, int mode) {
        super(context, view, mode);
    }

    @Override
    public void onRecordingEvent(RecordingManager.RecordingEvent event) {
        super.onRecordingEvent(event);
        if (event == RecordingManager.RecordingEvent.STARTED) {
            mStopHandler.removeCallbacks(this);
            mStopHandler.postDelayed(this, 2000);
        }
    }

    @Override
    public void run() {
        if (!isRecordingInProgress()) return;
        if (isStopShootingAvailable()) stopRecording();
        else mStopHandler.postDelayed(this, 200);
    }

    @Override
    public boolean stopRecording() {
        mStopHandler.removeCallbacks(this);
        mTotalMs = mRecordingManager.getTotalRecordingTimeInMs();
        return super.stopRecording();
    }

    @Override
    public void onInactivate() {
        mStopHandler.removeCallbacks(this);
        super.onInactivate();
    }

    @Override
    public void onVideoSefUpdatePrepared(CameraId id, Engine.SefDataHolder holder) {
        // start:end:speed in file time (240 fps played at 30), speed = log2(240 / 30) + 1
        if (mTotalMs > 0) holder.add("SlowMotion_Data", (mTotalMs / 4 + ":" + mTotalMs * 3 / 4 + ":4").getBytes(), 0x890);
    }
}
