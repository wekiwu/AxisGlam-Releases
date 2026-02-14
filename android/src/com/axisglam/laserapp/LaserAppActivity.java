package com.axisglam.laserapp;

import android.app.Activity;
import android.os.Bundle;

import org.qtproject.qt.android.bindings.QtActivity;

public class LaserAppActivity extends QtActivity {
    private static LaserAppActivity instance;

    public static Activity getInstance() {
        return instance;
    }

    @Override
    public void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        instance = this;
    }
}
