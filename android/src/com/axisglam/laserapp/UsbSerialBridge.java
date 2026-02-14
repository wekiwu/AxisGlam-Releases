package com.axisglam.laserapp;

import android.app.Activity;
import android.app.PendingIntent;
import android.content.Context;
import android.content.Intent;
import android.hardware.usb.UsbDevice;
import android.hardware.usb.UsbManager;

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
    private static final ConcurrentHashMap<Integer, UsbSerialPort> PORTS = new ConcurrentHashMap<>();
    private static final ConcurrentHashMap<Integer, android.hardware.usb.UsbDeviceConnection> CONNECTIONS = new ConcurrentHashMap<>();

    private UsbSerialBridge() {}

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
}
