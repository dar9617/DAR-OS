package id.daros.iris;

import android.app.AlertDialog;
import android.content.Intent;
import android.os.Bundle;
import android.preference.Preference;
import android.preference.PreferenceActivity;
import android.preference.SwitchPreference;
import com.android.internal.widget.LockPatternUtils;
import java.nio.ByteBuffer;

/** Iris settings page. */
public class Utama extends PreferenceActivity implements Iris.Pendengar {
    private SwitchPreference nyala;
    private Preference daftar, hapus;
    private boolean mati;

    @Override protected void onCreate(Bundle b) {
        super.onCreate(b);
        addPreferencesFromResource(R.xml.utama);
        nyala = (SwitchPreference) findPreference("nyala");
        daftar = findPreference("daftar");
        hapus = findPreference("hapus");
        nyala.setOnPreferenceChangeListener((p, v) -> { Iris.nyalakan(this, (boolean) v); return true; });
        daftar.setOnPreferenceClickListener(p -> {
            if (!new LockPatternUtils(this).isSecure(0)) startActivity(new Intent("android.app.action.SET_NEW_PASSWORD"));
            else if (Iris.gagal >= 3) Iris.kirim((byte) 'X');
            else startActivity(new Intent(this, Daftar.class));
            return true;
        });
        hapus.setOnPreferenceClickListener(p -> {
            new AlertDialog.Builder(this).setMessage(R.string.hapus_tanya)
                    .setNegativeButton(android.R.string.cancel, null)
                    .setPositiveButton(R.string.hapus, (d, w) -> { Iris.nyalakan(this, false); Iris.kirim((byte) 'R'); }).show();
            return true;
        });
    }
    @Override protected void onStart() { super.onStart(); mati = false; Iris.dengar(this, this); segarkan(); }
    @Override protected void onStop() { Iris.lepas(this, this); super.onStop(); }

    @Override public void iris(char jenis, ByteBuffer isi) {
        if (jenis == 'Z') mati = true;
        if (jenis == 'Q' || jenis == 'Z') runOnUiThread(this::segarkan);
    }
    private void segarkan() {
        boolean kunci = new LockPatternUtils(this).isSecure(0), ada = Iris.terdaftar && kunci, gagal = Iris.gagal >= 3, wajah = Iris.wajah(this);
        nyala.setEnabled(ada && !gagal && !mati && !wajah);
        nyala.setChecked(ada && !wajah && Iris.nyala(this));
        nyala.setSummary(mati ? R.string.mati : wajah ? R.string.wajah : R.string.nyala_isi);
        hapus.setEnabled(ada && !mati);
        daftar.setEnabled(!mati);
        daftar.setTitle(!kunci ? R.string.kunci_dulu : gagal ? R.string.gagal : ada ? R.string.daftar_lagi : R.string.daftar);
        daftar.setSummary(!kunci ? getText(R.string.kunci_isi) : gagal ? getText(R.string.gagal_isi) : ada ? getText(R.string.daftar_isi) : null);
    }
}
