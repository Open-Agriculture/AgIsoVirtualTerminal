package org.openagriculture.agisovt;

import android.Manifest;
import android.app.Activity;
import android.content.Intent;
import android.content.pm.PackageManager;
import android.os.Build;
import android.os.Bundle;

/** Keeps VTService running while the VT is open, so Android doesn't freeze the VT in the background. */
public class VTActivity extends Activity {
    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);

        // The service runs without it, but its notification needs it
        if (Build.VERSION.SDK_INT >= 33
                && checkSelfPermission(Manifest.permission.POST_NOTIFICATIONS) != PackageManager.PERMISSION_GRANTED) {
            requestPermissions(new String[] {Manifest.permission.POST_NOTIFICATIONS}, 1);
        }

        Intent service = new Intent(this, VTService.class);

        if (Build.VERSION.SDK_INT >= 26) {
            startForegroundService(service);
        } else {
            startService(service);
        }
    }

    @Override
    protected void onDestroy() {
        // Only when the VT is closed, not when Android recreates the activity
        if (isFinishing()) {
            stopService(new Intent(this, VTService.class));
        }
        super.onDestroy();
    }
}
