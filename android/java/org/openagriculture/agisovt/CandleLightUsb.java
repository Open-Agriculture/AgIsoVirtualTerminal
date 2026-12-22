package org.openagriculture.agisovt;

import android.app.PendingIntent;
import android.content.Context;
import android.content.Intent;
import android.hardware.usb.UsbDevice;
import android.hardware.usb.UsbDeviceConnection;
import android.hardware.usb.UsbInterface;
import android.hardware.usb.UsbManager;
import android.os.Build;

/** Opens a candleLight adapter for the native CAN driver, which only gets its file descriptor. */
public final class CandleLightUsb {
    private static final int VENDOR_ID = 0x1D50;
    private static final int PRODUCT_ID = 0x606F;
    private static final String ACTION_PERMISSION = "org.openagriculture.agisovt.USB_PERMISSION";

    private static UsbDeviceConnection connection;
    private static UsbInterface claimedInterface;
    private static int askedDeviceId = -1; // A replugged adapter gets a new ID

    private CandleLightUsb() {}

    /** Returns the descriptor, or -1 if no adapter is attached or the USB permission is still pending. */
    public static synchronized int open(Context context) {
        close();
        UsbManager manager = (UsbManager) context.getSystemService(Context.USB_SERVICE);
        UsbDevice device = findAdapter(manager);

        if (device == null) {
            return -1;
        }
        if (!manager.hasPermission(device)) {
            if (device.getDeviceId() == askedDeviceId) {
                return -1; // Asked once per plug-in, as the VT retries every few seconds
            }
            askedDeviceId = device.getDeviceId();
            Intent intent = new Intent(ACTION_PERMISSION).setPackage(context.getPackageName());
            int flags = (Build.VERSION.SDK_INT >= 31) ? PendingIntent.FLAG_MUTABLE : 0;
            manager.requestPermission(device, PendingIntent.getBroadcast(context, 0, intent, flags));
            return -1;
        }

        UsbDeviceConnection opened = manager.openDevice(device);
        if (opened == null) {
            return -1;
        }
        // Forced, so a kernel driver is detached; libusb can't do that on this descriptor
        UsbInterface usbInterface = device.getInterface(0);
        if (!opened.claimInterface(usbInterface, true)) {
            opened.close();
            return -1;
        }
        connection = opened;
        claimedInterface = usbInterface;
        return opened.getFileDescriptor();
    }

    /** Closes the adapter, after the native driver. */
    public static synchronized void close() {
        if (connection != null) {
            connection.releaseInterface(claimedInterface);
            connection.close();
            connection = null;
            claimedInterface = null;
        }
    }

    private static UsbDevice findAdapter(UsbManager manager) {
        for (UsbDevice device : manager.getDeviceList().values()) {
            if ((device.getVendorId() == VENDOR_ID) && (device.getProductId() == PRODUCT_ID) && (device.getInterfaceCount() > 0)) {
                return device;
            }
        }
        return null;
    }
}
