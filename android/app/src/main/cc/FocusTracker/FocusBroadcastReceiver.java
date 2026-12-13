// FocusBroadcastReceiver.java
// Registers a real TaskStackListener (compiled against fake stubs) with ActivityTaskManager
// Prints package name to stdout whenever a task moves to front (app focused)
// Runs as root (uid0), stays in RAM only, no file/socket writes, no persistence

import android.app.ActivityManager;
import android.app.IActivityTaskManager;
import android.app.TaskStackListener;
import android.os.IBinder;
import android.os.ServiceManager;

public class FocusBroadcastReceiver {

    // sendPkg: native function, hands focused app package name to FocusSocket.so
    private static native void sendPkg(String pkg);

    // main: registers FocusListener with the system then sleeps forever, calls ServiceManager.getService + registerTaskStackListener
    public static void main(String[] args) throws Exception {
        if (args.length < 1) {
            System.exit(1);
        }
        System.load("/data/admin/lib64/FocusSocket.so");
        IBinder binder = ServiceManager.getService("activity_task");
        IActivityTaskManager atm = IActivityTaskManager.Stub.asInterface(binder);
        atm.registerTaskStackListener(new FocusListener());

        Thread.sleep(Long.MAX_VALUE);
    }

    // FocusListener: real listener class, prints app package name when an app gets focus
    static class FocusListener extends TaskStackListener {

        // onTaskMovedToFront: prints focused app package name, calls getPackageName + println
        @Override
        public void onTaskMovedToFront(ActivityManager.RunningTaskInfo taskInfo) {
            if (taskInfo.topActivity != null) {
                sendPkg(taskInfo.topActivity.getPackageName());
            }
        }
    }
}