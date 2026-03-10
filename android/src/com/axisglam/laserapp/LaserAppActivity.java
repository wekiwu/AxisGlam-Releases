package com.axisglam.laserapp;

import android.app.Activity;
import android.app.ActionBar;
import android.content.BroadcastReceiver;
import android.content.Context;
import android.content.Intent;
import android.content.IntentFilter;
import android.hardware.usb.UsbDevice;
import android.hardware.usb.UsbManager;
import android.os.Build;
import android.os.Bundle;

import org.qtproject.qt.android.bindings.QtActivity;

public class LaserAppActivity extends QtActivity {
    private static LaserAppActivity instance;
    private final BroadcastReceiver usbPermissionReceiver = new BroadcastReceiver() {
        @Override
        public void onReceive(Context context, Intent intent) {
            if (intent == null) {
                return;
            }
            final String action = intent.getAction();
            UsbDevice device = intent.getParcelableExtra(UsbManager.EXTRA_DEVICE);

            if (UsbSerialBridge.permissionAction().equals(action)) {
                if (device == null) {
                    return;
                }
                final boolean granted = intent.getBooleanExtra(UsbManager.EXTRA_PERMISSION_GRANTED, false);
                UsbSerialBridge.onUsbPermissionResult(device.getDeviceName(), granted);
                return;
            }

            if (UsbManager.ACTION_USB_DEVICE_ATTACHED.equals(action)) {
                if (device != null) {
                    UsbSerialBridge.onUsbDeviceAttached(device.getDeviceName());
                } else {
                    UsbSerialBridge.onUsbTopologyChanged();
                }
                return;
            }

            if (UsbManager.ACTION_USB_DEVICE_DETACHED.equals(action)) {
                if (device != null) {
                    UsbSerialBridge.onUsbDeviceDetached(device.getDeviceName());
                } else {
                    UsbSerialBridge.onUsbTopologyChanged();
                }
            }
        }
    };

    public static Activity getInstance() {
        return instance;
    }

    @Override
    public void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        ActionBar actionBar = getActionBar();
        if (actionBar != null) {
            actionBar.hide();
        }
        instance = this;
        IntentFilter usbFilter = new IntentFilter();
        usbFilter.addAction(UsbSerialBridge.permissionAction());
        usbFilter.addAction(UsbManager.ACTION_USB_DEVICE_ATTACHED);
        usbFilter.addAction(UsbManager.ACTION_USB_DEVICE_DETACHED);
        if (Build.VERSION.SDK_INT >= 33) {
            registerReceiver(usbPermissionReceiver, usbFilter, Context.RECEIVER_NOT_EXPORTED);
        } else {
            registerReceiver(usbPermissionReceiver, usbFilter);
        }
    }

    @Override
    protected void onDestroy() {
        try {
            unregisterReceiver(usbPermissionReceiver);
        } catch (Exception ignore) {
        }
        if (instance == this) {
            instance = null;
        }
        super.onDestroy();
    }
}
