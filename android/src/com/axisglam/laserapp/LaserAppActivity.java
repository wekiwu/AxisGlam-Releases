package com.axisglam.laserapp;

import android.app.Activity;
import android.app.ActionBar;
import android.content.BroadcastReceiver;
import android.content.Context;
import android.content.Intent;
import android.content.IntentFilter;
import android.hardware.Sensor;
import android.hardware.SensorEvent;
import android.hardware.SensorEventListener;
import android.hardware.SensorManager;
import android.hardware.camera2.CameraCharacteristics;
import android.hardware.camera2.CameraManager;
import android.hardware.usb.UsbDevice;
import android.hardware.usb.UsbManager;
import android.os.Build;
import android.os.Bundle;
import android.util.SizeF;

import org.qtproject.qt.android.bindings.QtActivity;

public class LaserAppActivity extends QtActivity implements SensorEventListener {
    private static LaserAppActivity instance;
    private SensorManager sensorManager;
    private Sensor rotationVectorSensor;
    private final float[] rotationMatrix = new float[9];
    private final float[] orientationAngles = new float[3];
    private final Object orientationLock = new Object();
    private volatile boolean orientationEnabled = false;
    private volatile boolean orientationValid = false;
    private volatile float pitchDeg = 0.0f;
    private volatile float rollDeg = 0.0f;
    private volatile float yawDeg = 0.0f;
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

    public static boolean isOrientationAvailable() {
        LaserAppActivity activity = instance;
        return activity != null && activity.ensureOrientationSensor();
    }

    public static boolean startOrientationUpdates() {
        LaserAppActivity activity = instance;
        if (activity == null) {
            return false;
        }
        activity.orientationEnabled = true;
        return activity.registerOrientationListener();
    }

    public static void stopOrientationUpdates() {
        LaserAppActivity activity = instance;
        if (activity == null) {
            return;
        }
        activity.orientationEnabled = false;
        activity.unregisterOrientationListener();
    }

    public static float[] latestOrientationDegrees() {
        LaserAppActivity activity = instance;
        if (activity == null || !activity.orientationValid) {
            return new float[0];
        }
        synchronized (activity.orientationLock) {
            if (!activity.orientationValid) {
                return new float[0];
            }
            return new float[] {activity.pitchDeg, activity.rollDeg, activity.yawDeg};
        }
    }

    /**
     * Returns the horizontal FOV (degrees) of the back or front camera using
     * the Android Camera2 API. Reads LENS_INFO_AVAILABLE_FOCAL_LENGTHS and
     * SENSOR_INFO_PHYSICAL_SIZE from CameraCharacteristics.
     * Does NOT require CAMERA permission — getCameraCharacteristics() is open
     * since API 21.
     *
     * @param useFrontCamera true = front-facing, false = back-facing
     * @return HFOV in degrees, or 0.0 if the device does not expose the data.
     */
    public static float getCameraHFOV(boolean useFrontCamera) {
        LaserAppActivity activity = instance;
        if (activity == null) return 0.0f;
        try {
            CameraManager manager = (CameraManager) activity.getSystemService(Context.CAMERA_SERVICE);
            if (manager == null) return 0.0f;
            int wantFacing = useFrontCamera ? CameraCharacteristics.LENS_FACING_FRONT
                                           : CameraCharacteristics.LENS_FACING_BACK;
            for (String id : manager.getCameraIdList()) {
                CameraCharacteristics chars = manager.getCameraCharacteristics(id);
                Integer facing = chars.get(CameraCharacteristics.LENS_FACING);
                if (facing == null || facing != wantFacing) continue;
                float[] focalLengths = chars.get(CameraCharacteristics.LENS_INFO_AVAILABLE_FOCAL_LENGTHS);
                SizeF sensorSize = chars.get(CameraCharacteristics.SENSOR_INFO_PHYSICAL_SIZE);
                if (focalLengths == null || focalLengths.length == 0 || sensorSize == null) continue;
                // Use shortest focal length = widest FOV setting
                float minF = focalLengths[0];
                for (float f : focalLengths) if (f < minF) minF = f;
                float hfov = (float)(2.0 * Math.toDegrees(Math.atan(sensorSize.getWidth() / (2.0 * minF))));
                return hfov;
            }
        } catch (Exception e) {
            // Silently ignore: security exception or camera2 not available
        }
        return 0.0f;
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

        ensureOrientationSensor();
    }

    @Override
    protected void onResume() {
        super.onResume();
        if (orientationEnabled) {
            registerOrientationListener();
        }
    }

    @Override
    protected void onPause() {
        unregisterOrientationListener();
        super.onPause();
    }

    @Override
    protected void onDestroy() {
        orientationEnabled = false;
        unregisterOrientationListener();
        try {
            unregisterReceiver(usbPermissionReceiver);
        } catch (Exception ignore) {
        }
        if (instance == this) {
            instance = null;
        }
        super.onDestroy();
    }

    @Override
    public void onSensorChanged(SensorEvent event) {
        if (event == null || event.sensor == null || event.sensor.getType() != Sensor.TYPE_ROTATION_VECTOR) {
            return;
        }

        synchronized (orientationLock) {
            SensorManager.getRotationMatrixFromVector(rotationMatrix, event.values);
            SensorManager.getOrientation(rotationMatrix, orientationAngles);
            yawDeg = (float) Math.toDegrees(orientationAngles[0]);
            pitchDeg = (float) Math.toDegrees(orientationAngles[1]);
            rollDeg = (float) Math.toDegrees(orientationAngles[2]);
            orientationValid = true;
        }
    }

    @Override
    public void onAccuracyChanged(Sensor sensor, int accuracy) {
        // No-op. Orientation guidance tolerates temporary low-accuracy readings.
    }

    private boolean ensureOrientationSensor() {
        if (sensorManager == null) {
            sensorManager = (SensorManager) getSystemService(Context.SENSOR_SERVICE);
        }
        if (sensorManager == null) {
            return false;
        }
        if (rotationVectorSensor == null) {
            rotationVectorSensor = sensorManager.getDefaultSensor(Sensor.TYPE_ROTATION_VECTOR);
        }
        return rotationVectorSensor != null;
    }

    private boolean registerOrientationListener() {
        if (!ensureOrientationSensor()) {
            orientationValid = false;
            return false;
        }
        return sensorManager.registerListener(this, rotationVectorSensor, SensorManager.SENSOR_DELAY_GAME);
    }

    private void unregisterOrientationListener() {
        if (sensorManager != null) {
            sensorManager.unregisterListener(this);
        }
    }
}
