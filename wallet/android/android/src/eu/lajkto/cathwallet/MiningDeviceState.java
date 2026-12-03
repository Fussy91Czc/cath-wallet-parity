package eu.lajkto.cathwallet;

import android.app.ActivityManager;
import android.content.ComponentCallbacks2;
import android.content.Context;
import android.os.Build;
import android.os.PowerManager;
import android.os.SystemClock;
import java.util.concurrent.atomic.AtomicLong;

/** Read-only system admission/safety data. Never changes device power policy. */
public final class MiningDeviceState {
    private static final AtomicLong pressureUntil = new AtomicLong(0);
    private MiningDeviceState() { }

    public static void onTrimMemory(int level) {
        // UI_HIDDEN only says that an Activity is hidden; it is not low RAM.
        if (level == ComponentCallbacks2.TRIM_MEMORY_RUNNING_LOW
                || level == ComponentCallbacks2.TRIM_MEMORY_RUNNING_CRITICAL
                || level == ComponentCallbacks2.TRIM_MEMORY_BACKGROUND
                || level == ComponentCallbacks2.TRIM_MEMORY_MODERATE
                || level == ComponentCallbacks2.TRIM_MEMORY_COMPLETE) {
            onLowMemory();
        }
    }
    public static void onLowMemory() {
        pressureUntil.set(SystemClock.elapsedRealtime() + 120000);
    }

    // total, available, Android's process-kill threshold, pressure, thermal.
    // Thermal -1 explicitly means unavailable, including every API below 29.
    public static long[] snapshot(Context context) {
        long[] result = {0, 0, 0, 0, -1};
        if (context == null) return result;
        try {
            ActivityManager manager = (ActivityManager) context.getSystemService(Context.ACTIVITY_SERVICE);
            if (manager == null) return result;
            ActivityManager.MemoryInfo info = new ActivityManager.MemoryInfo();
            manager.getMemoryInfo(info);
            result[0] = info.totalMem;
            result[1] = info.availMem;
            result[2] = info.threshold;
            result[3] = info.lowMemory || SystemClock.elapsedRealtime() < pressureUntil.get() ? 1 : 0;
        } catch (RuntimeException ignored) {
            return result;
        }
        if (Build.VERSION.SDK_INT >= 29) {
            try {
                PowerManager power = (PowerManager) context.getSystemService(Context.POWER_SERVICE);
                if (power != null) result[4] = power.getCurrentThermalStatus();
            } catch (RuntimeException ignored) {
                result[4] = -1;
            }
        }
        return result;
    }
}
