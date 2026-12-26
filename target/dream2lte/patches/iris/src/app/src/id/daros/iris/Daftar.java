package id.daros.iris;

import android.app.Activity;
import android.content.Context;
import android.content.Intent;
import android.graphics.Bitmap;
import android.graphics.Canvas;
import android.graphics.Color;
import android.graphics.Paint;
import android.graphics.Path;
import android.graphics.RectF;
import android.os.Bundle;
import android.util.Log;
import android.view.Gravity;
import android.view.HapticFeedbackConstants;
import android.view.View;
import android.view.WindowManager;
import android.widget.Button;
import android.widget.LinearLayout;
import android.widget.ProgressBar;
import android.widget.TextView;
import com.android.internal.widget.LockPatternUtils;
import com.android.internal.widget.VerifyCredentialResponse;
import java.nio.ByteBuffer;
import java.nio.ByteOrder;
import java.security.SecureRandom;

/** Enrolment: first the PIN (the iris trustlet demands a ticket from it), then the scan. */
public class Daftar extends Activity implements Iris.Pendengar {
    private long pegangan;  // from the PIN page, valid for 10 minutes
    private boolean beres;
    private Cermin cermin;
    private TextView petunjuk;
    private ProgressBar maju;
    private Button tombol;

    @Override protected void onCreate(Bundle b) {
        super.onCreate(b);
        getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
        int j = (int) (24 * getResources().getDisplayMetrics().density);
        LinearLayout l = new LinearLayout(this);
        l.setOrientation(LinearLayout.VERTICAL);
        l.setPadding(j, j / 2, j, j);
        l.addView(cermin = new Cermin(this));
        petunjuk = new TextView(this);
        petunjuk.setTextSize(24);  // has to be read without glasses
        petunjuk.setTextColor(getColor(R.color.teks));
        petunjuk.setGravity(Gravity.CENTER);
        petunjuk.setPadding(0, j, 0, j);
        petunjuk.setMinLines(4);
        l.addView(petunjuk);
        maju = new ProgressBar(this, null, android.R.attr.progressBarStyleHorizontal);
        l.addView(maju);
        View sela = new View(this);
        l.addView(sela, new LinearLayout.LayoutParams(1, 0, 1));
        tombol = new Button(this);
        l.addView(tombol);
        setContentView(l);
        tampil(R.string.siap, R.string.mulai);
        tombol.setOnClickListener(v -> { if (beres) finish(); else mulai(); });
        mintaPin();
    }
    private void mintaPin() {
        String k = new LockPatternUtils(this).getCredentialTypeForUser(0) == 1 ? "ConfirmLockPattern" : "ConfirmLockPassword";
        startActivityForResult(new Intent().setClassName("com.android.settings", "com.android.settings.password." + k + "$InternalActivity")
                .putExtra("request_gk_pw_handle", true).putExtra("return_credentials", true)
                .putExtra("com.android.settings.ConfirmCredentials.title", getString(R.string.daftar)), 1);
    }
    @Override protected void onActivityResult(int kode, int hasil, Intent d) {
        pegangan = hasil == RESULT_OK && d != null ? d.getLongExtra("gk_pw_handle", 0) : 0;
        if (pegangan == 0) finish();
    }
    @Override protected void onStart() { super.onStart(); Iris.dengar(this, this); }
    @Override protected void onStop() { Iris.kirim((byte) 'C'); Iris.lepas(this, this); super.onStop(); }

    private void mulai() {
        tampil(R.string.tunggu, 0);
        new Thread(() -> {
            long acak = new SecureRandom().nextLong() | 1;
            VerifyCredentialResponse r = new LockPatternUtils(this).verifyGatekeeperPasswordHandle(pegangan, acak, 0);
            byte[] tiket = r == null ? null : r.getGatekeeperHAT();
            if (tiket == null || tiket.length != 69) { runOnUiThread(this::mintaPin); tampil(R.string.siap, R.string.mulai); return; }
            Iris.kirim(ByteBuffer.allocate(78).order(ByteOrder.LITTLE_ENDIAN).put((byte) 'E').put(tiket).putLong(acak).array());
        }).start();
    }
    private void tampil(int teks, int tbl) { tampil(getText(teks), tbl); }
    private void tampil(CharSequence teks, int tbl) {
        runOnUiThread(() -> {
            petunjuk.setText(teks);
            tombol.setVisibility(tbl == 0 ? View.INVISIBLE : View.VISIBLE);
            if (tbl != 0) tombol.setText(tbl);
        });
    }

    @Override public void iris(char jenis, ByteBuffer isi) {
        switch (jenis) {
            case 'P': cermin.gambar(isi); break;
            case 'G':
                int st = isi.getInt(), p = isi.getInt();
                Log.w(Iris.TAG, "daftar: keadaan " + st + " maju " + p);
                cermin.warna = warna(st);
                maju.setProgress(p);
                tampil(arti(st), 0);
                break;
            case 'F':
                beres = isi.getInt() == 0;
                if (beres) {
                    Iris.nyalakan(this, true);
                    maju.setProgress(100);
                    tampil(Iris.wajah(this) ? R.string.wajah : R.string.berhasil, R.string.selesai);
                    cermin.performHapticFeedback(HapticFeedbackConstants.CONFIRM);
                }
                break;
            case 'E': tampil(getString(R.string.kesalahan, isi.getInt()), R.string.lagi); break;
            case 'H':
                char s = (char) isi.getInt();
                if (!beres && s != 'E' && s != 'C') tampil(s == 'K' ? R.string.sibuk : R.string.belum, R.string.lagi);
                break;
            case 'J': tampil(R.string.dekat, R.string.lagi); break;
            case 'Z': tampil(R.string.mati, R.string.lagi); break;
        }
    }
    /** Meaning of the trustlet's state numbers (table setEyeInfos in libIrisService). */
    static int arti(int st) {
        switch (st) {
            case 3: case 8: return R.string.tak_ada;
            case 4: return R.string.kanan;
            case 5: return R.string.turun;
            case 6: return R.string.kiri;
            case 7: return R.string.naik;
            case 12: return R.string.jauh;
            case 13: return R.string.dekat;
            case 15: case 19: return R.string.buka;
            case 18: return R.string.tegak;
            default: return R.string.bagus;
        }
    }

    static int warna(int st) { return st == 3 || st == 8 ? Color.WHITE : arti(st) == R.string.bagus ? 0xff3ddc84 : 0xffffc107; }

    /** Picture of the iris camera like a mirror, with two circles for the eyes. */
    static class Cermin extends View {
        private final Bitmap g = Bitmap.createBitmap(240, 135, Bitmap.Config.ARGB_8888);
        private final int[] titik = new int[240 * 135];
        private final Paint cat = new Paint(Paint.FILTER_BITMAP_FLAG | Paint.ANTI_ALIAS_FLAG), garis = new Paint(Paint.ANTI_ALIAS_FLAG);
        private final Path tepi = new Path();
        private final RectF kotak = new RectF();
        volatile int warna = Color.WHITE;
        Cermin(Context c) { super(c); g.eraseColor(Color.BLACK); garis.setStyle(Paint.Style.STROKE); }

        /** Rotated and mirrored like Samsung does for this camera. */
        void gambar(ByteBuffer d) {
            for (int b = 0, i = 0; b < 135; b++)
                for (int k = 0; k < 240; k++) titik[i++] = 0xff000000 | (d.get(4 + (239 - k) * 135 + 134 - b) & 255) * 0x10101;
            g.setPixels(titik, 0, 240, 0, 0, 240, 135);
            postInvalidate();
        }
        @Override protected void onMeasure(int w, int h) { w = MeasureSpec.getSize(w); setMeasuredDimension(w, w * 135 / 240); }
        @Override protected void onDraw(Canvas k) {
            float w = getWidth(), h = getHeight();
            kotak.set(0, 0, w, h);
            tepi.rewind();
            tepi.addRoundRect(kotak, h / 7, h / 7, Path.Direction.CW);
            k.clipPath(tepi);
            k.drawBitmap(g, null, kotak, cat);
            garis.setColor(warna);
            garis.setStrokeWidth(w / 100);
            k.drawCircle(w * .24f, h / 2, h * .27f, garis);
            k.drawCircle(w * .76f, h / 2, h * .27f, garis);
        }
    }
}
