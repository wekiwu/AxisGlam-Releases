package com.axisglam.laserapp;

import android.app.Activity;
import android.app.PendingIntent;
import android.content.ContentValues;
import android.content.Context;
import android.content.Intent;
import android.hardware.usb.UsbConstants;
import android.hardware.usb.UsbDevice;
import android.hardware.usb.UsbManager;
import android.net.Uri;
import android.provider.MediaStore;

import java.io.OutputStream;

import java.util.ArrayList;
import java.util.HashMap;
import java.util.concurrent.ConcurrentHashMap;
import java.util.concurrent.atomic.AtomicInteger;

import com.hoho.android.usbserial.driver.UsbSerialDriver;
import com.hoho.android.usbserial.driver.UsbSerialPort;
import com.hoho.android.usbserial.driver.UsbSerialProber;

public final class UsbSerialBridge {
    private static final String ACTION_USB_PERMISSION = "com.axisglam.laserapp.USB_PERMISSION";
    private static final AtomicInteger NEXT_HANDLE = new AtomicInteger(1);
    private static final AtomicInteger DEVICE_CHANGE_TOKEN = new AtomicInteger(1);
    private static final ConcurrentHashMap<String, Integer> PERMISSION_RESULTS = new ConcurrentHashMap<>();
    private static final ConcurrentHashMap<Integer, UsbSerialPort> PORTS = new ConcurrentHashMap<>();
    private static final ConcurrentHashMap<Integer, android.hardware.usb.UsbDeviceConnection> CONNECTIONS = new ConcurrentHashMap<>();

    private UsbSerialBridge() {}

    public static String permissionAction() {
        return ACTION_USB_PERMISSION;
    }

    static void onUsbPermissionResult(String deviceId, boolean granted) {
        if (deviceId == null || deviceId.trim().isEmpty()) {
            return;
        }
        PERMISSION_RESULTS.put(deviceId, granted ? 1 : -1);
        DEVICE_CHANGE_TOKEN.incrementAndGet();
    }

    static void onUsbDeviceAttached(String deviceId) {
        if (deviceId == null || deviceId.trim().isEmpty()) {
            return;
        }
        DEVICE_CHANGE_TOKEN.incrementAndGet();
    }

    static void onUsbTopologyChanged() {
        DEVICE_CHANGE_TOKEN.incrementAndGet();
    }

    static void onUsbDeviceDetached(String deviceId) {
        if (deviceId == null || deviceId.trim().isEmpty()) {
            return;
        }

        final ArrayList<Integer> handlesToClose = new ArrayList<>();
        for (Integer handle : PORTS.keySet()) {
            UsbSerialPort port = PORTS.get(handle);
            if (port == null || port.getDriver() == null || port.getDriver().getDevice() == null) {
                continue;
            }
            final String mappedDeviceId = port.getDriver().getDevice().getDeviceName();
            if (deviceId.equals(mappedDeviceId)) {
                handlesToClose.add(handle);
            }
        }

        for (Integer handle : handlesToClose) {
            closeDevice(handle);
        }

        PERMISSION_RESULTS.remove(deviceId);
        DEVICE_CHANGE_TOKEN.incrementAndGet();
    }

    public static int deviceChangeToken() {
        return DEVICE_CHANGE_TOKEN.get();
    }

    public static int consumePermissionResult(String deviceId) {
        if (deviceId == null) {
            return 0;
        }
        Integer status = PERMISSION_RESULTS.remove(deviceId);
        return status == null ? 0 : status;
    }

    private static UsbManager getUsbManager() {
        Activity activity = LaserAppActivity.getInstance();
        if (activity == null) {
            return null;
        }
        return (UsbManager) activity.getSystemService(Context.USB_SERVICE);
    }

    public static String[] listDeviceIds() {
        UsbManager manager = getUsbManager();
        if (manager == null) {
            return new String[0];
        }
        HashMap<String, UsbDevice> devices = manager.getDeviceList();
        ArrayList<String> names = new ArrayList<>();
        for (UsbDevice device : devices.values()) {
            names.add(device.getDeviceName());
        }
        return names.toArray(new String[0]);
    }

    public static boolean hasPermission(String deviceId) {
        UsbManager manager = getUsbManager();
        if (manager == null || deviceId == null) {
            return false;
        }
        UsbDevice device = manager.getDeviceList().get(deviceId);
        if (device == null) {
            return false;
        }
        return manager.hasPermission(device);
    }

    public static boolean supportsSerial(String deviceId) {
        UsbManager manager = getUsbManager();
        if (manager == null || deviceId == null) {
            return false;
        }
        UsbDevice device = manager.getDeviceList().get(deviceId);
        if (device == null) {
            return false;
        }
        UsbSerialDriver driver = UsbSerialProber.getDefaultProber().probeDevice(device);
        return driver != null && !driver.getPorts().isEmpty();
    }

    public static boolean supportsMassStorage(String deviceId) {
        UsbManager manager = getUsbManager();
        if (manager == null || deviceId == null) {
            return false;
        }
        UsbDevice device = manager.getDeviceList().get(deviceId);
        if (device == null) {
            return false;
        }

        if (device.getDeviceClass() == UsbConstants.USB_CLASS_MASS_STORAGE) {
            return true;
        }

        for (int i = 0; i < device.getInterfaceCount(); ++i) {
            if (device.getInterface(i).getInterfaceClass() == UsbConstants.USB_CLASS_MASS_STORAGE) {
                return true;
            }
        }
        return false;
    }

    public static boolean requestPermission(String deviceId) {
        UsbManager manager = getUsbManager();
        if (manager == null || deviceId == null) {
            return false;
        }
        UsbDevice device = manager.getDeviceList().get(deviceId);
        if (device == null) {
            return false;
        }
        Activity activity = LaserAppActivity.getInstance();
        if (activity == null) {
            return false;
        }
        PERMISSION_RESULTS.put(deviceId, 0);
        Intent intent = new Intent(ACTION_USB_PERMISSION);
        PendingIntent pendingIntent = PendingIntent.getBroadcast(
            activity,
            0,
            intent,
            PendingIntent.FLAG_UPDATE_CURRENT | PendingIntent.FLAG_IMMUTABLE
        );
        manager.requestPermission(device, pendingIntent);
        return true;
    }

    public static int openDevice(String deviceId, int baudRate) {
        UsbManager manager = getUsbManager();
        if (manager == null || deviceId == null) {
            return -1;
        }
        UsbDevice device = manager.getDeviceList().get(deviceId);
        if (device == null) {
            return -1;
        }

        UsbSerialDriver driver = UsbSerialProber.getDefaultProber().probeDevice(device);
        if (driver == null || driver.getPorts().isEmpty()) {
            return -1;
        }

        UsbSerialPort port = driver.getPorts().get(0);
        android.hardware.usb.UsbDeviceConnection connection = manager.openDevice(device);
        if (connection == null) {
            return -1;
        }

        try {
            port.open(connection);
            port.setParameters(baudRate, 8, UsbSerialPort.STOPBITS_1, UsbSerialPort.PARITY_NONE);
        } catch (Exception ex) {
            try {
                port.close();
            } catch (Exception ignore) {
            }
            connection.close();
            return -1;
        }

        int handle = NEXT_HANDLE.getAndIncrement();
        PORTS.put(handle, port);
        CONNECTIONS.put(handle, connection);
        return handle;
    }

    public static boolean setDataTerminalReady(int handle, boolean enabled) {
        UsbSerialPort port = PORTS.get(handle);
        if (port == null) {
            return false;
        }
        try {
            port.setDTR(enabled);
            return true;
        } catch (Exception ex) {
            return false;
        }
    }

    public static boolean setRequestToSend(int handle, boolean enabled) {
        UsbSerialPort port = PORTS.get(handle);
        if (port == null) {
            return false;
        }
        try {
            port.setRTS(enabled);
            return true;
        } catch (Exception ex) {
            return false;
        }
    }

    public static void closeDevice(int handle) {
        UsbSerialPort port = PORTS.remove(handle);
        if (port != null) {
            try {
                port.close();
            } catch (Exception ignore) {
            }
        }
        android.hardware.usb.UsbDeviceConnection connection = CONNECTIONS.remove(handle);
        if (connection != null) {
            connection.close();
        }
    }

    public static boolean isHandleOpen(int handle) {
        return PORTS.containsKey(handle) && CONNECTIONS.containsKey(handle);
    }

    public static int writeData(int handle, byte[] data, int timeoutMs) {
        UsbSerialPort port = PORTS.get(handle);
        if (port == null || data == null) {
            return -1;
        }
        try {
            port.write(data, timeoutMs);
            return data.length;
        } catch (Exception ex) {
            return -1;
        }
    }

    public static byte[] readData(int handle, int maxLen, int timeoutMs) {
        UsbSerialPort port = PORTS.get(handle);
        if (port == null || maxLen <= 0) {
            return new byte[0];
        }
        byte[] buffer = new byte[maxLen];
        try {
            int count = port.read(buffer, timeoutMs);
            if (count <= 0) {
                return new byte[0];
            }
            if (count == maxLen) {
                return buffer;
            }
            byte[] out = new byte[count];
            System.arraycopy(buffer, 0, out, 0, count);
            return out;
        } catch (Exception ex) {
            return new byte[0];
        }
    }

    public static boolean saveAndShareFile(String suggestedName, byte[] data) {
        Activity activity = LaserAppActivity.getInstance();
        if (activity == null || data == null) {
            return false;
        }

        final String safeName;
        if (suggestedName == null || suggestedName.trim().isEmpty()) {
            safeName = "axisglam-job.gcode";
        } else {
            safeName = suggestedName.trim();
        }

        try {
            ContentValues values = new ContentValues();
            values.put(MediaStore.Downloads.DISPLAY_NAME, safeName);
            values.put(MediaStore.Downloads.MIME_TYPE, "text/plain");

            Uri uri = activity.getContentResolver().insert(MediaStore.Downloads.EXTERNAL_CONTENT_URI, values);
            if (uri == null) {
                return false;
            }

            OutputStream out = activity.getContentResolver().openOutputStream(uri, "w");
            if (out == null) {
                return false;
            }
            try {
                out.write(data);
                out.flush();
            } finally {
                out.close();
            }

            Intent shareIntent = new Intent(Intent.ACTION_SEND);
            shareIntent.setType("text/plain");
            shareIntent.putExtra(Intent.EXTRA_STREAM, uri);
            shareIntent.addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION);
            shareIntent.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK);

            Intent chooser = Intent.createChooser(shareIntent, "Send G-code file");
            chooser.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK);

            if (chooser.resolveActivity(activity.getPackageManager()) != null) {
                activity.startActivity(chooser);
            }

            return true;
        } catch (Exception ex) {
            return false;
        }
    }
}
