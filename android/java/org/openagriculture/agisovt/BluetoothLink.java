package org.openagriculture.agisovt;

import android.bluetooth.BluetoothAdapter;
import android.bluetooth.BluetoothDevice;
import android.bluetooth.BluetoothManager;
import android.bluetooth.BluetoothSocket;
import android.content.Context;
import android.os.ParcelFileDescriptor;
import android.system.ErrnoException;
import android.system.Os;
import android.system.OsConstants;
import android.util.Log;

import java.io.Closeable;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.util.ArrayList;
import java.util.UUID;

/**
 * Apps get no native Bluetooth sockets on Android, so this carries the AX141150 byte stream between a
 * BluetoothSocket and the driver's end of a socket pair, one pair and one connection per driver open().
 */
public final class BluetoothLink {
    private static final String TAG = "AgIsoVT";
    private static final UUID SERIAL_PORT_PROFILE = UUID.fromString("00001101-0000-1000-8000-00805F9B34FB");

    /** Returns "name\naddress" for each paired device, or none until the Bluetooth permission is granted. */
    public static String[] pairedDevices(Context context) {
        ArrayList<String> devices = new ArrayList<>();
        try {
            BluetoothAdapter adapter = context.getSystemService(BluetoothManager.class).getAdapter();
            if (adapter != null) {
                for (BluetoothDevice device : adapter.getBondedDevices()) {
                    String name = device.getName();
                    devices.add((name == null ? "" : name) + "\n" + device.getAddress());
                }
            }
        } catch (SecurityException e) {
            Log.w(TAG, "No Bluetooth permission: " + e);
        }
        return devices.toArray(new String[0]);
    }

    /** Makes the socket for connect(), or returns null if there is no Bluetooth, no permission or no valid address. */
    public static BluetoothSocket prepare(Context context, String address) {
        try {
            return context.getSystemService(BluetoothManager.class).getAdapter().getRemoteDevice(address).createRfcommSocketToServiceRecord(SERIAL_PORT_PROFILE);
        } catch (IOException | RuntimeException e) {
            Log.w(TAG, "Preparing the connection to " + address + ": " + e);
            return null;
        }
    }

    /** Connects on the calling thread, so the driver's handshake only starts once the device can answer it. */
    public static boolean connect(BluetoothSocket device, int driverEnd) {
        ParcelFileDescriptor driver = ParcelFileDescriptor.adoptFd(driverEnd);
        try {
            device.connect();
        } catch (IOException | RuntimeException e) { // RuntimeException: the permission was taken away
            Log.w(TAG, "Connecting: " + e);
            close(device);
            close(driver);
            return false;
        }
        Log.i(TAG, "Connected");
        new Thread(() -> link(device, driver), "AX141150 from device").start();
        return true;
    }

    /** Closing the socket of a connect() in progress on another thread ends it. */
    public static void close(Closeable closing) {
        try {
            if (closing != null) {
                closing.close();
            }
        } catch (IOException e) {
            Log.w(TAG, "Closing: " + e);
        }
    }

    /** Ends both sides when either one ends, so the driver sees a dropped Bluetooth link as a lost connection. */
    private static void link(BluetoothSocket device, ParcelFileDescriptor driver) {
        Thread toDevice = null;
        try {
            InputStream fromDriver = new FileInputStream(driver.getFileDescriptor());
            OutputStream deviceOutput = device.getOutputStream();
            toDevice = new Thread(() -> {
                copy(fromDriver, deviceOutput);
                close(device); // Wakes the device read below
            }, "AX141150 to device");
            toDevice.start();

            copy(device.getInputStream(), new FileOutputStream(driver.getFileDescriptor()));
        } catch (IOException e) {
            Log.w(TAG, "Bluetooth link: " + e);
        }

        close(device);
        try {
            // Wakes the driver read in toDevice, which closing alone would not
            Os.shutdown(driver.getFileDescriptor(), OsConstants.SHUT_RDWR);
            if (toDevice != null) {
                toDevice.join();
            }
        } catch (ErrnoException | InterruptedException e) {
            Log.w(TAG, "Ending the Bluetooth link: " + e);
        }
        close(driver);
    }

    private static void copy(InputStream from, OutputStream to) {
        byte[] buffer = new byte[1024];
        try {
            for (int count; (count = from.read(buffer)) > 0;) {
                to.write(buffer, 0, count);
            }
        } catch (IOException e) {
            Log.i(TAG, "Bluetooth link closed: " + e);
        }
    }
}
