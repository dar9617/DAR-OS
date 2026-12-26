.class public final Lcom/android/systemui/blur/ui/viewbinder/DarBlur;
.super Ljava/lang/Object;
.source "DarBlur.java"

# interfaces
.implements Ljava/lang/Runnable;


# static fields
.field private static sRunning:Z


# instance fields
.field private final mBinder:Lcom/android/systemui/blur/ui/viewbinder/SecCapturedBlurContainerBinder;

.field private mDone:Z

.field private mPicture:Landroid/graphics/drawable/BitmapDrawable;


# direct methods
.method private constructor <init>(Lcom/android/systemui/blur/ui/viewbinder/SecCapturedBlurContainerBinder;)V
    .locals 0

    invoke-direct {p0}, Ljava/lang/Object;-><init>()V

    iput-object p1, p0, Lcom/android/systemui/blur/ui/viewbinder/DarBlur;->mBinder:Lcom/android/systemui/blur/ui/viewbinder/SecCapturedBlurContainerBinder;

    return-void
.end method

.method private isMissing()Z
    .locals 2

    iget-object v0, p0, Lcom/android/systemui/blur/ui/viewbinder/DarBlur;->mBinder:Lcom/android/systemui/blur/ui/viewbinder/SecCapturedBlurContainerBinder;

    iget-object v0, v0, Lcom/android/systemui/blur/ui/viewbinder/SecCapturedBlurContainerBinder;->view:Lcom/android/systemui/statusbar/phone/CapturedBlurContainer;

    invoke-virtual {v0}, Lcom/android/systemui/statusbar/phone/CapturedBlurContainer;->getAlpha()F

    move-result v0

    const/4 v1, 0x0

    cmpl-float v0, v0, v1

    if-lez v0, :cond_0

    iget-object p0, p0, Lcom/android/systemui/blur/ui/viewbinder/DarBlur;->mBinder:Lcom/android/systemui/blur/ui/viewbinder/SecCapturedBlurContainerBinder;

    iget-object p0, p0, Lcom/android/systemui/blur/ui/viewbinder/SecCapturedBlurContainerBinder;->view:Lcom/android/systemui/statusbar/phone/CapturedBlurContainer;

    invoke-virtual {p0}, Lcom/android/systemui/statusbar/phone/CapturedBlurContainer;->getBackground()Landroid/graphics/drawable/Drawable;

    move-result-object p0

    if-nez p0, :cond_0

    const/4 p0, 0x1

    return p0

    :cond_0
    const/4 p0, 0x0

    return p0
.end method

.method public static request(Lcom/android/systemui/blur/ui/viewbinder/SecCapturedBlurContainerBinder;Lcom/android/systemui/blur/di/SecPanelBlurBinding$BlurType;)Z
    .locals 2

    sget-object v0, Lcom/android/systemui/blur/di/SecPanelBlurBinding$BlurType;->QUICK_PANEL:Lcom/android/systemui/blur/di/SecPanelBlurBinding$BlurType;

    if-ne p1, v0, :cond_2

    iget-object p1, p0, Lcom/android/systemui/blur/ui/viewbinder/SecCapturedBlurContainerBinder;->secCapturedBlurBitmapGenerator:Lcom/android/systemui/blur/domain/interactor/SecCapturedBlurBitmapGenerator;

    iget-object p1, p1, Lcom/android/systemui/blur/domain/interactor/SecCapturedBlurBitmapGenerator;->notificationShadeWindowStateInteractor:Lcom/android/systemui/shade/domain/interactor/SecNotificationShadeWindowStateInteractor;

    iget-object p1, p1, Lcom/android/systemui/shade/domain/interactor/SecNotificationShadeWindowStateInteractor;->statusBarState:Lkotlinx/coroutines/flow/ReadonlyStateFlow;

    invoke-virtual {p1}, Lkotlinx/coroutines/flow/ReadonlyStateFlow;->getValue()Ljava/lang/Object;

    move-result-object p1

    check-cast p1, Ljava/lang/Integer;

    invoke-virtual {p1}, Ljava/lang/Integer;->intValue()I

    move-result p1

    if-eqz p1, :cond_0

    goto :goto_0

    :cond_0
    new-instance p1, Lcom/android/systemui/blur/ui/viewbinder/DarBlur;

    invoke-direct {p1, p0}, Lcom/android/systemui/blur/ui/viewbinder/DarBlur;-><init>(Lcom/android/systemui/blur/ui/viewbinder/SecCapturedBlurContainerBinder;)V

    sget-boolean v0, Lcom/android/systemui/blur/ui/viewbinder/DarBlur;->sRunning:Z

    const/4 v1, 0x1

    if-nez v0, :cond_1

    invoke-direct {p1}, Lcom/android/systemui/blur/ui/viewbinder/DarBlur;->isMissing()Z

    move-result v0

    if-eqz v0, :cond_1

    iget-object p0, p0, Lcom/android/systemui/blur/ui/viewbinder/SecCapturedBlurContainerBinder;->secQsUiDisplayModeInteractor:Lcom/android/systemui/util/SecQsUiDisplayModeInteractor;

    invoke-virtual {p0}, Lcom/android/systemui/util/SecQsUiDisplayModeInteractor;->isTablet()Z

    move-result p0

    if-nez p0, :cond_1

    sput-boolean v1, Lcom/android/systemui/blur/ui/viewbinder/DarBlur;->sRunning:Z

    new-instance p0, Ljava/lang/Thread;

    const-string v0, "DarBlur"

    invoke-direct {p0, p1, v0}, Ljava/lang/Thread;-><init>(Ljava/lang/Runnable;Ljava/lang/String;)V

    invoke-virtual {p0}, Ljava/lang/Thread;->start()V

    :cond_1
    return v1

    :cond_2
    :goto_0
    const/4 p0, 0x0

    return p0
.end method


# virtual methods
.method public run()V
    .locals 3

    iget-boolean v0, p0, Lcom/android/systemui/blur/ui/viewbinder/DarBlur;->mDone:Z

    if-nez v0, :cond_0

    :try_start_0
    iget-object v0, p0, Lcom/android/systemui/blur/ui/viewbinder/DarBlur;->mBinder:Lcom/android/systemui/blur/ui/viewbinder/SecCapturedBlurContainerBinder;

    iget-object v0, v0, Lcom/android/systemui/blur/ui/viewbinder/SecCapturedBlurContainerBinder;->secCapturedBlurBitmapGenerator:Lcom/android/systemui/blur/domain/interactor/SecCapturedBlurBitmapGenerator;

    sget-object v1, Lcom/android/systemui/blur/di/SecPanelBlurBinding$BlurType;->QUICK_PANEL:Lcom/android/systemui/blur/di/SecPanelBlurBinding$BlurType;

    invoke-virtual {v0, v1}, Lcom/android/systemui/blur/domain/interactor/SecCapturedBlurBitmapGenerator;->getBlurredBitmapWithEffect(Lcom/android/systemui/blur/di/SecPanelBlurBinding$BlurType;)Landroid/graphics/drawable/BitmapDrawable;

    move-result-object v0

    iput-object v0, p0, Lcom/android/systemui/blur/ui/viewbinder/DarBlur;->mPicture:Landroid/graphics/drawable/BitmapDrawable;
    :try_end_0
    .catch Ljava/lang/RuntimeException; {:try_start_0 .. :try_end_0} :catch_0

    goto :goto_0

    :catch_0
    move-exception v0

    const-string v1, "DarBlur"

    invoke-static {v1, v0}, Landroid/util/Log;->w(Ljava/lang/String;Ljava/lang/Throwable;)I

    :goto_0
    const/4 v0, 0x1

    iput-boolean v0, p0, Lcom/android/systemui/blur/ui/viewbinder/DarBlur;->mDone:Z

    iget-object v0, p0, Lcom/android/systemui/blur/ui/viewbinder/DarBlur;->mBinder:Lcom/android/systemui/blur/ui/viewbinder/SecCapturedBlurContainerBinder;

    iget-object v0, v0, Lcom/android/systemui/blur/ui/viewbinder/SecCapturedBlurContainerBinder;->mainUIHandler:Landroid/os/Handler;

    invoke-virtual {v0, p0}, Landroid/os/Handler;->post(Ljava/lang/Runnable;)Z

    return-void

    :cond_0
    const/4 v0, 0x0

    sput-boolean v0, Lcom/android/systemui/blur/ui/viewbinder/DarBlur;->sRunning:Z

    iget-object v1, p0, Lcom/android/systemui/blur/ui/viewbinder/DarBlur;->mPicture:Landroid/graphics/drawable/BitmapDrawable;

    if-eqz v1, :cond_1

    invoke-direct {p0}, Lcom/android/systemui/blur/ui/viewbinder/DarBlur;->isMissing()Z

    move-result v1

    if-eqz v1, :cond_1

    iget-object v1, p0, Lcom/android/systemui/blur/ui/viewbinder/DarBlur;->mBinder:Lcom/android/systemui/blur/ui/viewbinder/SecCapturedBlurContainerBinder;

    iget-object v1, v1, Lcom/android/systemui/blur/ui/viewbinder/SecCapturedBlurContainerBinder;->view:Lcom/android/systemui/statusbar/phone/CapturedBlurContainer;

    iget-object v2, p0, Lcom/android/systemui/blur/ui/viewbinder/DarBlur;->mPicture:Landroid/graphics/drawable/BitmapDrawable;

    invoke-virtual {v1, v2}, Lcom/android/systemui/statusbar/phone/CapturedBlurContainer;->setBackground(Landroid/graphics/drawable/Drawable;)V

    iget-object p0, p0, Lcom/android/systemui/blur/ui/viewbinder/DarBlur;->mPicture:Landroid/graphics/drawable/BitmapDrawable;

    const/16 v1, 0xff

    filled-new-array {v0, v1}, [I

    move-result-object v0

    const-string v1, "alpha"

    invoke-static {p0, v1, v0}, Landroid/animation/ObjectAnimator;->ofInt(Ljava/lang/Object;Ljava/lang/String;[I)Landroid/animation/ObjectAnimator;

    move-result-object p0

    const-wide/16 v0, 0x64

    invoke-virtual {p0, v0, v1}, Landroid/animation/ObjectAnimator;->setDuration(J)Landroid/animation/ObjectAnimator;

    move-result-object p0

    invoke-virtual {p0}, Landroid/animation/ObjectAnimator;->start()V

    :cond_1
    return-void
.end method
