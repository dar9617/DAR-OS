package id.daros.iris;

import android.content.ComponentName;
import android.content.Context;
import android.hardware.Sensor;
import android.hardware.SensorEvent;
import android.hardware.SensorEventListener;
import android.hardware.SensorManager;
import android.net.LocalSocket;
import android.net.LocalSocketAddress;
import android.os.SystemClock;
import android.os.SystemProperties;
import android.provider.Settings;
import android.util.Log;
import com.android.internal.widget.LockPatternUtils;
import java.io.IOException;
import java.io.InputStream;
import java.nio.ByteBuffer;
import java.nio.ByteOrder;
import java.util.ArrayList;
import java.util.List;
import java.util.concurrent.CopyOnWriteArrayList;

/** Connection to the vendor service daros_iris, which only lives while somebody listens. */
final class Iris implements Runnable, SensorEventListener {
    static final String TAG = "DarosIris";
    /** Called on the connection's thread; same message types as in daros_iris.c, 'O' = just connected, 'Z' = service dead. */
    interface Pendengar { void iris(char jenis, ByteBuffer isi); }

    private static final CopyOnWriteArrayList<Pendengar> P = new CopyOnWriteArrayList<>();
    private static LocalSocket soket;
    private static Thread utas;
    /** From answer 'Q': irises are stored, and the number of failures in a row (3 = the service refuses to work). */
    static volatile boolean terdaftar;
    static volatile int gagal;

    private final Context c;
    private Iris(Context c) { this.c = c; }

    static synchronized void dengar(Context c, Pendengar p) {
        P.add(p);
        if (soket != null) kirim((byte) 'Q');
        if (utas == null) (utas = new Thread(new Iris(c.getApplicationContext()), "iris")).start();
    }

    /** Last listener gone: the service is stopped once it has answered. Without a screen lock the stored irises go too. */
    static synchronized void lepas(Context c, Pendengar p) {
        P.remove(p);
        if (P.isEmpty()) kirim((byte) (new LockPatternUtils(c).isSecure(0) ? 'Q' : 'R'));
    }

    static synchronized void kirim(byte... b) {
        try {
            if (soket != null) soket.getOutputStream().write(b);
        } catch (IOException e) {
            Log.w(TAG, "kirim: " + e.getMessage());
        }
    }

    private static LocalSocket sambung() {
        for (int i = 0; i < 60; i++) {
            LocalSocket s = new LocalSocket(LocalSocket.SOCKET_SEQPACKET);
            try {
                s.connect(new LocalSocketAddress("daros_iris", LocalSocketAddress.Namespace.RESERVED));
                return s;
            } catch (IOException e) {
                try { s.close(); } catch (IOException x) { }
                if (i == 0) {
                    SystemProperties.set("debug.daros.iris", "0");
                    SystemProperties.set("debug.daros.iris", "1");
                }
                SystemClock.sleep(50);
            }
        }
        return null;
    }

    @Override public void run() {
        byte[] b = new byte[40000];
        for (int mati = 0; ; ) {
            LocalSocket s = sambung();
            synchronized (Iris.class) { soket = s; }
            if (s != null) {
                kirim((byte) 'Q');
                beri('O', ByteBuffer.allocate(0));
                try {
                    InputStream in = s.getInputStream();
                    for (int n; (n = in.read(b)) >= 4; ) {
                        ByteBuffer d = ByteBuffer.wrap(b, 0, n).order(ByteOrder.LITTLE_ENDIAN);
                        char j = (char) d.getInt();
                        if (j == 'Q') {
                            terdaftar = d.getInt(4) != 0;
                            gagal = d.getInt(8);
                            synchronized (Iris.class) {
                                if (P.isEmpty()) { tutup(s); utas = null; return; }
                            }
                        } else if (j == 'B') pantauJarak(true);
                        else if (j == 'H') { pantauJarak(false); mati = 0; }
                        beri(j, d);
                    }
                } catch (IOException e) {
                    Log.w(TAG, "baca: " + e.getMessage());
                }
            }
            pantauJarak(false);
            synchronized (Iris.class) {
                tutup(s);
                if (P.isEmpty() || ++mati >= 3) { utas = null; break; }
            }
            Log.w(TAG, "layanan iris mati, dicoba lagi");
            SystemClock.sleep(1000);
        }
        beri('Z', ByteBuffer.allocate(0));
    }

    private static void tutup(LocalSocket s) {
        soket = null;
        try { if (s != null) s.close(); } catch (IOException e) { }
        SystemProperties.set("debug.daros.iris", "0");
    }

    private static void beri(char j, ByteBuffer d) {
        for (Pendengar p : P) { d.position(Math.min(4, d.limit())); p.iris(j, d); }
    }

    /** Eye safety: while the infrared light is on, a face that comes too close stops the scan. */
    private void pantauJarak(boolean nyala) {
        SensorManager m = c.getSystemService(SensorManager.class);
        m.unregisterListener(this);
        if (nyala) m.registerListener(this, m.getDefaultSensor(Sensor.TYPE_PROXIMITY), SensorManager.SENSOR_DELAY_FASTEST);
    }
    @Override public void onSensorChanged(SensorEvent e) {
        if (e.values[0] >= e.sensor.getMaximumRange()) return;
        kirim((byte) 'C');
        beri('J', ByteBuffer.allocate(0));
    }
    @Override public void onAccuracyChanged(Sensor s, int a) { }

    // ---- switch "unlock with irises" = trust agent enabled in the screen lock ----
    /** Face unlock is on: it takes the camera as soon as the screen turns on, so the irises must stay out. */
    static boolean wajah(Context c) { return new LockPatternUtils(c).getBiometricState(256, 0) == 1; }
    static boolean nyala(Context c) {
        return new LockPatternUtils(c).getEnabledTrustAgents(0).contains(new ComponentName(c, Agen.class));
    }
    static void nyalakan(Context c, boolean on) {
        LockPatternUtils u = new LockPatternUtils(c);
        ComponentName a = new ComponentName(c, Agen.class);
        List<ComponentName> l = new ArrayList<>(u.getEnabledTrustAgents(0));
        l.remove(a);
        if (on) l.add(a);
        u.setEnabledTrustAgents(l, 0);
        // Opening the PIN page starts a new scan as well
        Settings.Secure.putInt(c.getContentResolver(), "active_unlock_on_unlock_intent", on ? 1 : 0);
    }
}
