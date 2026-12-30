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
    // Vendor and product IDs the Linux gs_usb driver takes; keep device_filter.xml the same
    private static final int[][] ADAPTER_IDS = {
        { 0x1D50, 0x606F }, // candleLight, CANable, FYSETC UCAN
        { 0x1209, 0x2323 }, // candleLight (pid.codes)
        { 0x1CD2, 0x606F }, // CES CANext FD
        { 0x16D0, 0x10B8 }, // ABE CANdebugger FD
        { 0x16D0, 0x0F30 }, // Xylanta SAINT3
        { 0x1209, 0xCA01 }, // CANnectivity
    };
    private static final String ACTION_PERMISSION = "org.openagriculture.agisovt.USB_PERMISSION";

    private static UsbDeviceConnection connection;
    private static UsbInterface claimedInterface;
    private static int askedDeviceId = -1; // Forgotten while unplugged, as Android reuses IDs

    private CandleLightUsb() {}

    /** Returns the descriptor, or -1 if no adapter is attached or the USB permission is still pending. */
    public static synchronized int open(Context context) {
        close();
        UsbManager manager = (UsbManager) context.getSystemService(Context.USB_SERVICE);
        UsbDevice device = findAdapter(manager);

        if (device == null) {
            askedDeviceId = -1;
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

    /** Lists the attached USB devices as VID:PID, to find the IDs of adapters not matched yet. */
    public static synchronized String listDevices(Context context) {
        UsbManager manager = (UsbManager) context.getSystemService(Context.USB_SERVICE);
        StringBuilder list = new StringBuilder();
        for (UsbDevice device : manager.getDeviceList().values()) {
            if (list.length() > 0) {
                list.append(", ");
            }
            list.append(String.format("%04X:%04X", device.getVendorId(), device.getProductId()));
            if (device.getProductName() != null) {
                list.append(" (").append(device.getProductName()).append(')');
            }
        }
        return list.toString();
    }

    private static UsbDevice findAdapter(UsbManager manager) {
        for (UsbDevice device : manager.getDeviceList().values()) {
            if (isAdapter(device) && (device.getInterfaceCount() > 0)) {
                return device;
            }
        }
        return null;
    }

    private static boolean isAdapter(UsbDevice device) {
        for (int[] id : ADAPTER_IDS) {
            if ((device.getVendorId() == id[0]) && (device.getProductId() == id[1])) {
                return true;
            }
        }
        return false;
    }
}
