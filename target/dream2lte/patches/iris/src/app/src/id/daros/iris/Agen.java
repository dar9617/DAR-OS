package id.daros.iris;

import android.app.KeyguardManager;
import android.content.BroadcastReceiver;
import android.content.Context;
import android.content.Intent;
import android.content.IntentFilter;
import android.graphics.Color;
import android.graphics.PixelFormat;
import android.graphics.drawable.GradientDrawable;
import android.os.Handler;
import android.os.Looper;
import android.os.SystemClock;
import android.service.trust.TrustAgentService;
import android.util.Log;
import android.view.Gravity;
import android.view.WindowManager;
import android.widget.LinearLayout;
import android.widget.TextView;
import java.nio.ByteBuffer;

/**
 * Trust agent: prepares the iris service as soon as the screen turns off, and unlocks when the irises match.
 * The system starts it only after the first PIN since the phone was turned on.
 */
public class Agen extends TrustAgentService implements Iris.Pendengar {
    private static final int TUTUP_KUNCI = 2, SEMENTARA = 4;  // FLAG_GRANT_TRUST_*
    private static final int SABAR = 900;  // ms before the guiding picture appears
    private final Handler utama = new Handler(Looper.getMainLooper());
    private volatile boolean terkunci, diminta;
    private volatile long mulai, cocok;  // cocok: when the irises matched last, 0 again when the screen turns off
    private LinearLayout panduan;
    private Daftar.Cermin cermin;
    private TextView petunjuk;

    private final BroadcastReceiver layar = new BroadcastReceiver() {
        @Override public void onReceive(Context c, Intent i) {
            if (Intent.ACTION_SCREEN_OFF.equals(i.getAction())) { cocok = 0; kunci(); } else buka();
        }
    };

    @Override public void onCreate() {
        super.onCreate();
        IntentFilter f = new IntentFilter(Intent.ACTION_SCREEN_OFF);
        f.addAction(Intent.ACTION_USER_PRESENT);
        f.setPriority(IntentFilter.SYSTEM_HIGH_PRIORITY);
        registerReceiver(layar, f, Context.RECEIVER_NOT_EXPORTED);
        setManagingTrust(true);
        Iris.dengar(this, this);
    }
    @Override public void onDestroy() {
        unregisterReceiver(layar);
        Iris.lepas(this, this);
        tutup();
        super.onDestroy();
    }

    private void kunci() { terkunci = true; siaga(); utama.post(this::tutup); }
    private void siaga() { Iris.kirim((byte) (Iris.wajah(this) ? 'D' : 'A')); }
    private void buka() { terkunci = false; Iris.kirim((byte) 'D'); utama.post(this::tutup); }
    @Override public void onDeviceLocked() {
        kunci();
        // The lock screen may appear after the match and cancel the trust: grant it again, without another scan.
        if (cocok != 0 && SystemClock.uptimeMillis() - cocok < 1500) izinkan();
    }
    private void izinkan() { grantTrust("", 0, SEMENTARA | TUTUP_KUNCI); }
    @Override public void onDeviceUnlocked() {
        buka();
        grantTrust("", 0, SEMENTARA);  // ends when the screen turns off, the irises can renew it
    }
    @Override public void onUserRequestedUnlock(boolean tutup) {
        if (!terkunci || Iris.wajah(this)) return;
        diminta = true;
        Iris.kirim((byte) 'S');
    }

    @Override public void iris(char jenis, ByteBuffer isi) {
        switch (jenis) {
            case 'O': if (terkunci) siaga(); break;
            case 'Q':  // the system may enable this agent by itself; without stored irises it is of no use
                if (isi.getInt() == 0) Iris.nyalakan(this, false);
                break;
            case 'B':
                mulai = SystemClock.uptimeMillis();
                if (!getSystemService(KeyguardManager.class).isKeyguardLocked()) buka();  // not time to be locked yet
                break;
            case 'M':
                if (!terkunci) break;
                cocok = SystemClock.uptimeMillis();
                izinkan();
                Log.w(Iris.TAG, "iris cocok " + isi.getInt() + " ms setelah layar menyala");
                break;
            case 'S':  // no match yet: help to place the eyes, but do not bother when nobody is looking
                int st = isi.getInt();
                if (SystemClock.uptimeMillis() - mulai > SABAR && (diminta || st != 3 && st != 8)) utama.post(() -> pandu(st));
                break;
            case 'P':
                Daftar.Cermin c = cermin;
                if (c != null) c.gambar(isi);
                break;
            case 'H': case 'J': case 'Z': diminta = false; utama.post(this::tutup); break;
        }
    }

    private void pandu(int st) {
        if (!terkunci) return;
        if (panduan == null) {
            float d = getResources().getDisplayMetrics().density;
            int j = (int) (12 * d), w = getResources().getDisplayMetrics().widthPixels * 3 / 5;
            panduan = new LinearLayout(this);
            panduan.setOrientation(LinearLayout.VERTICAL);
            panduan.setPadding(j, j, j, j);
            GradientDrawable g = new GradientDrawable();
            g.setColor(0xe6101010);
            g.setCornerRadius(28 * d);
            panduan.setBackground(g);
            cermin = new Daftar.Cermin(this);
            panduan.addView(cermin);
            petunjuk = new TextView(this);
            petunjuk.setTextColor(Color.WHITE);
            petunjuk.setTextSize(18);
            petunjuk.setGravity(Gravity.CENTER);
            petunjuk.setMinLines(2);
            petunjuk.setPadding(0, j / 2, 0, 0);
            panduan.addView(petunjuk);
            WindowManager.LayoutParams p = new WindowManager.LayoutParams(w, WindowManager.LayoutParams.WRAP_CONTENT,
                    2009 /* TYPE_KEYGUARD_DIALOG */, WindowManager.LayoutParams.FLAG_NOT_FOCUSABLE | WindowManager.LayoutParams.FLAG_NOT_TOUCHABLE
                    | WindowManager.LayoutParams.FLAG_HARDWARE_ACCELERATED, PixelFormat.TRANSLUCENT);
            p.gravity = Gravity.TOP | Gravity.CENTER_HORIZONTAL;
            p.y = j;
            p.setTitle("DarosIris");
            getSystemService(WindowManager.class).addView(panduan, p);
            Iris.kirim((byte) 'I', (byte) 1);
        }
        cermin.warna = Daftar.warna(st);
        petunjuk.setText(Daftar.arti(st));
    }
    private void tutup() {
        if (panduan == null) return;
        getSystemService(WindowManager.class).removeViewImmediate(panduan);
        panduan = null;
        cermin = null;
    }
}
