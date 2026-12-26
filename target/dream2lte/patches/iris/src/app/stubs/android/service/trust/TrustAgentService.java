package android.service.trust;
public abstract class TrustAgentService extends android.app.Service {
    public void onDeviceLocked() {}
    public void onDeviceUnlocked() {}
    public void onUserRequestedUnlock(boolean dismissKeyguard) {}
    public final void setManagingTrust(boolean m) {}
    public final void grantTrust(CharSequence message, long durationMs, int flags) {}
    public final android.os.IBinder onBind(android.content.Intent i) { return null; }
}
