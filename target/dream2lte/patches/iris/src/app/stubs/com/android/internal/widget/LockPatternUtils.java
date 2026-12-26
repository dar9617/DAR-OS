package com.android.internal.widget;
import android.content.ComponentName;
import java.util.*;
public class LockPatternUtils {
    public LockPatternUtils(android.content.Context c) {}
    public boolean isSecure(int user) { return false; }
    public int getBiometricState(int type, int user) { return 0; }
    public int getCredentialTypeForUser(int user) { return 0; }
    public List<ComponentName> getEnabledTrustAgents(int user) { return null; }
    public void setEnabledTrustAgents(Collection<ComponentName> l, int user) {}
    public VerifyCredentialResponse verifyGatekeeperPasswordHandle(long handle, long challenge, int user) { return null; }
}
