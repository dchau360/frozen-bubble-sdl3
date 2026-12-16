/*
 * Frozen-Bubble SDL2 C++ Port
 * Copyright (c) 2000-2012 The Frozen-Bubble Team
 * Copyright (c) 2026 dchau360
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * version 2, as published by the Free Software Foundation.
 */
package org.frozenbubble;

import org.libsdl.app.SDL;
import org.libsdl.app.SDLActivity;
import android.app.UiModeManager;
import android.content.Context;
import android.content.pm.PackageManager;
import android.content.res.Configuration;
import android.os.Bundle;
import android.util.Log;
import android.view.KeyEvent;
import android.widget.Toast;

import java.io.BufferedReader;
import java.io.InputStreamReader;
import java.net.HttpURLConnection;
import java.net.URL;

/**
 * Frozen Bubble Android TV Activity.
 *
 * SDL3 message protocol (sent from C++ via SDL_SendAndroidMessage):
 *   0x8001 — show an interstitial ad, at a break (leaving a network game,
 *            Continue after a 1-player loss); AdsManager spaces them out
 *   0x8002 — buy the yearly ad-removal subscription
 *   0x8003 — buy permanent ad removal
 *   0x8004 — buy the monthly ad-removal subscription
 *   0x8005 — open the ad privacy options form (Controls & Settings)
 *   0x8006 — start the ad SDK without showing anything (network lobby entry)
 */
public class FrozenBubbleActivity extends SDLActivity {

    // Custom SDL_SendAndroidMessage command codes (must match mainmenu_input.cpp)
    private static final int MSG_SHOW_AD           = 0x8001;
    private static final int MSG_BUY_ADS_YEAR      = 0x8002;
    private static final int MSG_BUY_ADS_FOREVER   = 0x8003;
    private static final int MSG_BUY_ADS_MONTH     = 0x8004;
    private static final int MSG_AD_PRIVACY        = 0x8005;
    private static final int MSG_PREPARE_ADS       = 0x8006;

    /** Extracted asset directory path, set by the asset thread below. */
    public static volatile String sExtractedDataDir = "";

    /* The first launch after an install or update copies every asset out of
     * the APK (~30 MB, ~3,400 files). That used to run here in onCreate(), on
     * the UI thread, before the window existed; on a slow device or right
     * after a wake from doze it took long enough for Android to report an
     * ANR ("waited ... for FocusEvent"). It runs on its own thread now, and
     * the game's thread waits for it in awaitAssets() (called from C++
     * InitDataDir() before anything is loaded), so the UI thread never
     * blocks. Started once per process: onDestroy() kills the process, so a
     * second activity in the same process can only be a recreation. */
    private static Thread sAssetThread;

    private static synchronized void startAssetDeployment(final FrozenBubbleActivity activity) {
        if (sAssetThread != null) return;
        final Context app = activity.getApplicationContext();
        sAssetThread = new Thread(() -> {
            try {
                sExtractedDataDir = AssetExtractor.extractAll(app);
            } catch (Exception e) {
                sExtractedDataDir = "";
                Log.e("FBubble.Assets", "Asset deployment failed; the game will not start", e);
                activity.runOnUiThread(() -> {
                    Toast.makeText(app,
                            "Game assets could not be prepared. Restart or reinstall the app.",
                            Toast.LENGTH_LONG).show();
                    activity.finish();
                });
            }
        }, "FBubble.Assets");
        sAssetThread.start();
    }

    /**
     * Called from C++ (InitDataDir) on the SDL thread: waits for the asset
     * thread and returns the extracted directory, or "" if it failed.
     */
    public static String awaitAssets() {
        Thread t;
        synchronized (FrozenBubbleActivity.class) {
            t = sAssetThread;
        }
        if (t != null) {
            boolean interrupted = false;
            while (t.isAlive()) {
                try {
                    t.join();
                } catch (InterruptedException e) {
                    interrupted = true;
                }
            }
            if (interrupted) Thread.currentThread().interrupt();
        }
        return sExtractedDataDir;
    }

    private BillingManager mBillingManager;

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        startAssetDeployment(this);

        super.onCreate(savedInstanceState);

        // NOTE: ad SDK init is intentionally deferred -- see AdsManager.initialize().
        // C++ sends MSG_PREPARE_ADS a few seconds into every launch, once the
        // game is running (FrozenBubble::RunOneFrame()).

        // Initialize billing client (restores prior purchases on connect)
        mBillingManager = new BillingManager(this);
    }

    @Override
    protected void onDestroy() {
        if (mBillingManager != null) mBillingManager.destroy();
        super.onDestroy();
        // SDL cannot reinitialize in the same process after main() returns.
        // Kill the process so every launch starts clean.
        android.os.Process.killProcess(android.os.Process.myPid());
    }

    /**
     * Called by SDL3 when the C++ side calls SDL_SendAndroidMessage().
     * This runs on the SDL thread — post UI work to the main thread.
     */
    @Override
    protected boolean onUnhandledMessage(int command, Object param) {
        switch (command) {
            case MSG_SHOW_AD:
                AdsManager.showLobbyAd(this);
                return true;
            case MSG_PREPARE_ADS:
                AdsManager.prepare(this);
                return true;
            case MSG_BUY_ADS_YEAR:
                runOnUiThread(() ->
                        mBillingManager.launchPurchaseFlow(BillingManager.PRODUCT_YEAR));
                return true;
            case MSG_BUY_ADS_FOREVER:
                runOnUiThread(() ->
                        mBillingManager.launchPurchaseFlow(BillingManager.PRODUCT_FOREVER));
                return true;
            case MSG_AD_PRIVACY:
                AdsManager.showPrivacyOptions(this);
                return true;
            case MSG_BUY_ADS_MONTH:
                runOnUiThread(() ->
                        mBillingManager.launchPurchaseFlow(BillingManager.PRODUCT_MONTH));
                return true;
            default:
                return false;
        }
    }

    /**
     * Called from C++ via JNI: is ad removal currently active? Reads the flag
     * BillingManager last derived from Play, so it covers both a permanent
     * purchase and an in-force yearly subscription -- and goes false again once
     * a subscription lapses.
     */
    public static boolean adsRemoved() {
        Context ctx = SDL.getContext();
        if (ctx == null) return false;
        return AdsManager.isAdsRemoved(ctx);
    }

    /**
     * Called from C++ via JNI: the localized price to show on a purchase row,
     * or "" if Play has not answered yet (the row then says so rather than
     * inventing a number). productIndex 0 = monthly, 1 = yearly, 2 = permanent
     * -- an int rather than a string keeps the JNI signature trivial.
     */
    public static String adsPrice(int productIndex) {
        // No context needed: getPrice() reads the cached ProductDetails and
        // returns "" when Play has not answered yet.
        String productId = productIndex == 0 ? BillingManager.PRODUCT_MONTH
                          : productIndex == 1 ? BillingManager.PRODUCT_YEAR
                                              : BillingManager.PRODUCT_FOREVER;
        return BillingManager.getPrice(productId);
    }

    /**
     * Called from C++ via JNI to fetch a URL synchronously.
     * Must be called from a background thread (not the main/UI thread).
     * Returns the response body as a string, or "" on error.
     */
    /**
     * Called from C++ via JNI. True on a TV box, false on a phone or tablet.
     *
     * The game needs this to pick a screen orientation, an aim default and a
     * chat-keyboard behaviour, and it cannot ask whether a touchscreen exists
     * to find out: <em>Android TV devices report that they have one.</em>
     * Google's own Android TV emulator lists
     * {@code android.hardware.touchscreen} in {@code pm list features}, and
     * SDL is looser still -- {@code SDLActivity.initTouch()} registers a touch
     * device for any {@code InputDevice.isVirtual()}, which every Android
     * device has, so {@code SDL_GetTouchDevices()} is non-empty even on a TV.
     * Asking about touch hardware therefore answers "yes" everywhere and
     * discriminates nothing.
     *
     * UI mode is the question that actually has different answers:
     * {@code UI_MODE_TYPE_TELEVISION} is what the platform sets for a
     * leanback device. {@code FEATURE_LEANBACK} is checked as a fallback for
     * boxes that under-report their UI mode.
     *
     * Wrapped as a static on this class for the same JNI-classloader reason
     * as {@link #adsRemoved()} above: JNI's FindClass()-by-name fails when
     * called from a native thread the JVM did not create (SDL's game thread
     * is exactly that), so this goes through a static method reached via
     * GetObjectClass() on the already-valid Activity object instead.
     */
    public static boolean isTelevision() {
        Context ctx = SDL.getContext();
        if (ctx == null) {
            return false;
        }
        UiModeManager uiMode =
                (UiModeManager) ctx.getSystemService(Context.UI_MODE_SERVICE);
        if (uiMode != null
                && uiMode.getCurrentModeType() == Configuration.UI_MODE_TYPE_TELEVISION) {
            return true;
        }
        PackageManager pm = ctx.getPackageManager();
        return pm != null
                && (pm.hasSystemFeature(PackageManager.FEATURE_LEANBACK)
                    || pm.hasSystemFeature("android.hardware.type.television"));
    }

    public static String fetchUrl(String urlStr) {
        try {
            URL url = new URL(urlStr);
            HttpURLConnection conn = (HttpURLConnection) url.openConnection();
            conn.setConnectTimeout(5000);
            conn.setReadTimeout(8000);
            conn.setRequestMethod("GET");
            conn.setRequestProperty("User-Agent", "FrozenBubble-SDL3/1.0");
            int code = conn.getResponseCode();
            if (code != HttpURLConnection.HTTP_OK) return "";
            BufferedReader reader = new BufferedReader(new InputStreamReader(conn.getInputStream()));
            StringBuilder sb = new StringBuilder();
            String line;
            while ((line = reader.readLine()) != null) {
                sb.append(line).append("\n");
            }
            reader.close();
            return sb.toString();
        } catch (Exception e) {
            return "";
        }
    }

    @Override
    protected String[] getLibraries() {
        return new String[] {
            "SDL3",
            "SDL3_image",
            "SDL3_mixer",
            "SDL3_ttf",
            "main"
        };
    }

    @Override
    public boolean onKeyDown(int keyCode, KeyEvent event) {
        if (keyCode == KeyEvent.KEYCODE_DPAD_CENTER ||
            keyCode == KeyEvent.KEYCODE_BUTTON_A) {
            return super.onKeyDown(KeyEvent.KEYCODE_ENTER, event);
        }
        if (keyCode == KeyEvent.KEYCODE_BACK) {
            return super.onKeyDown(KeyEvent.KEYCODE_ESCAPE, event);
        }
        return super.onKeyDown(keyCode, event);
    }

    @Override
    public boolean onKeyUp(int keyCode, KeyEvent event) {
        if (keyCode == KeyEvent.KEYCODE_DPAD_CENTER ||
            keyCode == KeyEvent.KEYCODE_BUTTON_A) {
            return super.onKeyUp(KeyEvent.KEYCODE_ENTER, event);
        }
        if (keyCode == KeyEvent.KEYCODE_BACK) {
            return super.onKeyUp(KeyEvent.KEYCODE_ESCAPE, event);
        }
        return super.onKeyUp(keyCode, event);
    }
}
