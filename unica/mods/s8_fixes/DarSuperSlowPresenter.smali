.class public Lcom/sec/android/app/camera/shootingmode/slowmotion/DarSuperSlowPresenter;
.super Lcom/sec/android/app/camera/shootingmode/slowmotion/SlowMotionPresenter;

# interfaces
.implements Ljava/lang/Runnable;


# instance fields
.field private final mStopHandler:Landroid/os/Handler;

.field private mTotalMs:J


# direct methods
.method public constructor <init>(Lcom/sec/android/app/camera/interfaces/CameraContext;Lcom/sec/android/app/camera/shootingmode/slowmotion/SlowMotionContract$View;I)V
    .locals 0

    invoke-direct {p0, p1, p2, p3}, Lcom/sec/android/app/camera/shootingmode/slowmotion/SlowMotionPresenter;-><init>(Lcom/sec/android/app/camera/interfaces/CameraContext;Lcom/sec/android/app/camera/shootingmode/slowmotion/SlowMotionContract$View;I)V

    new-instance p1, Landroid/os/Handler;

    invoke-static {}, Landroid/os/Looper;->getMainLooper()Landroid/os/Looper;

    move-result-object p2

    invoke-direct {p1, p2}, Landroid/os/Handler;-><init>(Landroid/os/Looper;)V

    iput-object p1, p0, Lcom/sec/android/app/camera/shootingmode/slowmotion/DarSuperSlowPresenter;->mStopHandler:Landroid/os/Handler;

    return-void
.end method


# virtual methods
.method public onInactivate()V
    .locals 1

    iget-object v0, p0, Lcom/sec/android/app/camera/shootingmode/slowmotion/DarSuperSlowPresenter;->mStopHandler:Landroid/os/Handler;

    invoke-virtual {v0, p0}, Landroid/os/Handler;->removeCallbacks(Ljava/lang/Runnable;)V

    invoke-super {p0}, Lcom/sec/android/app/camera/shootingmode/slowmotion/SlowMotionPresenter;->onInactivate()V

    return-void
.end method

.method public onRecordingEvent(Lcom/sec/android/app/camera/engine/interfaces/RecordingManager$RecordingEvent;)V
    .locals 2

    invoke-super {p0, p1}, Lcom/sec/android/app/camera/shootingmode/slowmotion/SlowMotionPresenter;->onRecordingEvent(Lcom/sec/android/app/camera/engine/interfaces/RecordingManager$RecordingEvent;)V

    sget-object v0, Lcom/sec/android/app/camera/engine/interfaces/RecordingManager$RecordingEvent;->STARTED:Lcom/sec/android/app/camera/engine/interfaces/RecordingManager$RecordingEvent;

    if-ne p1, v0, :cond_13

    iget-object p1, p0, Lcom/sec/android/app/camera/shootingmode/slowmotion/DarSuperSlowPresenter;->mStopHandler:Landroid/os/Handler;

    invoke-virtual {p1, p0}, Landroid/os/Handler;->removeCallbacks(Ljava/lang/Runnable;)V

    iget-object p1, p0, Lcom/sec/android/app/camera/shootingmode/slowmotion/DarSuperSlowPresenter;->mStopHandler:Landroid/os/Handler;

    const-wide/16 v0, 0x7d0

    invoke-virtual {p1, p0, v0, v1}, Landroid/os/Handler;->postDelayed(Ljava/lang/Runnable;J)Z

    :cond_13
    return-void
.end method

.method public onVideoSefUpdatePrepared(Lcom/sec/android/app/camera/interfaces/CameraId;Lcom/sec/android/app/camera/engine/interfaces/Engine$SefDataHolder;)V
    .locals 6

    iget-wide v0, p0, Lcom/sec/android/app/camera/shootingmode/slowmotion/DarSuperSlowPresenter;->mTotalMs:J

    const-wide/16 v2, 0x0

    cmp-long p1, v0, v2

    if-lez p1, :cond_37

    new-instance p1, Ljava/lang/StringBuilder;

    invoke-direct {p1}, Ljava/lang/StringBuilder;-><init>()V

    iget-wide v0, p0, Lcom/sec/android/app/camera/shootingmode/slowmotion/DarSuperSlowPresenter;->mTotalMs:J

    const-wide/16 v2, 0x4

    div-long/2addr v0, v2

    invoke-virtual {p1, v0, v1}, Ljava/lang/StringBuilder;->append(J)Ljava/lang/StringBuilder;

    const-string v0, ":"

    invoke-virtual {p1, v0}, Ljava/lang/StringBuilder;->append(Ljava/lang/String;)Ljava/lang/StringBuilder;

    iget-wide v0, p0, Lcom/sec/android/app/camera/shootingmode/slowmotion/DarSuperSlowPresenter;->mTotalMs:J

    const-wide/16 v4, 0x3

    mul-long/2addr v0, v4

    div-long/2addr v0, v2

    invoke-virtual {p1, v0, v1}, Ljava/lang/StringBuilder;->append(J)Ljava/lang/StringBuilder;

    const-string p0, ":4"

    invoke-virtual {p1, p0}, Ljava/lang/StringBuilder;->append(Ljava/lang/String;)Ljava/lang/StringBuilder;

    invoke-virtual {p1}, Ljava/lang/StringBuilder;->toString()Ljava/lang/String;

    move-result-object p0

    invoke-virtual {p0}, Ljava/lang/String;->getBytes()[B

    move-result-object p0

    const/16 p1, 0x890

    const-string v0, "SlowMotion_Data"

    invoke-interface {p2, v0, p0, p1}, Lcom/sec/android/app/camera/engine/interfaces/Engine$SefDataHolder;->add(Ljava/lang/String;[BI)V

    :cond_37
    return-void
.end method

.method public run()V
    .locals 3

    invoke-virtual {p0}, Lcom/sec/android/app/camera/shootingmode/slowmotion/DarSuperSlowPresenter;->isRecordingInProgress()Z

    move-result v0

    if-nez v0, :cond_7

    return-void

    :cond_7
    invoke-virtual {p0}, Lcom/sec/android/app/camera/shootingmode/slowmotion/DarSuperSlowPresenter;->isStopShootingAvailable()Z

    move-result v0

    if-eqz v0, :cond_11

    invoke-virtual {p0}, Lcom/sec/android/app/camera/shootingmode/slowmotion/DarSuperSlowPresenter;->stopRecording()Z

    return-void

    :cond_11
    iget-object v0, p0, Lcom/sec/android/app/camera/shootingmode/slowmotion/DarSuperSlowPresenter;->mStopHandler:Landroid/os/Handler;

    const-wide/16 v1, 0xc8

    invoke-virtual {v0, p0, v1, v2}, Landroid/os/Handler;->postDelayed(Ljava/lang/Runnable;J)Z

    return-void
.end method

.method public stopRecording()Z
    .locals 2

    iget-object v0, p0, Lcom/sec/android/app/camera/shootingmode/slowmotion/DarSuperSlowPresenter;->mStopHandler:Landroid/os/Handler;

    invoke-virtual {v0, p0}, Landroid/os/Handler;->removeCallbacks(Ljava/lang/Runnable;)V

    iget-object v0, p0, Lcom/sec/android/app/camera/shootingmode/slowmotion/DarSuperSlowPresenter;->mRecordingManager:Lcom/sec/android/app/camera/engine/interfaces/RecordingManager;

    invoke-interface {v0}, Lcom/sec/android/app/camera/engine/interfaces/RecordingManager;->getTotalRecordingTimeInMs()J

    move-result-wide v0

    iput-wide v0, p0, Lcom/sec/android/app/camera/shootingmode/slowmotion/DarSuperSlowPresenter;->mTotalMs:J

    invoke-super {p0}, Lcom/sec/android/app/camera/shootingmode/slowmotion/SlowMotionPresenter;->stopRecording()Z

    move-result p0

    return p0
.end method
