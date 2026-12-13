package android.app;

// ITaskStackListener.java — COMPILE-ONLY fake stub, mirrors the real hidden
// system class byte-for-byte on method signatures (confirmed via smali dump
// of framework.jar). Never packaged into the APK — at runtime the REAL
// system class loads instead since this jar is compileOnly. Exists purely
// so Kotlin can extend Stub directly with real overrides. 🧠
public interface ITaskStackListener extends android.os.IInterface {

    // class:Stub — fake Binder stub, real one lives in framework.jar at
    // runtime. must extend Binder so our real subclass IS a real Binder
    // object when the real class replaces this at runtime.
    abstract class Stub extends android.os.Binder implements ITaskStackListener {
        public Stub() {}
        public static ITaskStackListener asInterface(android.os.IBinder obj) { return null; }
        public android.os.IBinder asBinder() { return this; }
    }

    void onTaskStackChanged() throws android.os.RemoteException;
    void onActivityPinned(String packageName, int userId, int taskId, int stackId) throws android.os.RemoteException;
    void onActivityUnpinned() throws android.os.RemoteException;
    void onActivityRestartAttempt(android.app.ActivityManager.RunningTaskInfo task, boolean homeTaskVisible, boolean clearedTask, boolean wasVisible) throws android.os.RemoteException;
    void onActivityForcedResizable(String packageName, int taskId, int reason) throws android.os.RemoteException;
    void onActivityDismissingDockedTask() throws android.os.RemoteException;
    void onActivityLaunchOnSecondaryDisplayFailed(android.app.ActivityManager.RunningTaskInfo task, int requestedDisplayId) throws android.os.RemoteException;
    void onActivityLaunchOnSecondaryDisplayRerouted(android.app.ActivityManager.RunningTaskInfo task, int requestedDisplayId) throws android.os.RemoteException;
    void onTaskCreated(int taskId, android.content.ComponentName componentName) throws android.os.RemoteException;
    void onTaskRemoved(int taskId) throws android.os.RemoteException;
    void onTaskMovedToFront(android.app.ActivityManager.RunningTaskInfo taskInfo) throws android.os.RemoteException;
    void onTaskDescriptionChanged(android.app.ActivityManager.RunningTaskInfo taskInfo) throws android.os.RemoteException;
    void onActivityRequestedOrientationChanged(int taskId, int requestedOrientation) throws android.os.RemoteException;
    void onTaskRemovalStarted(android.app.ActivityManager.RunningTaskInfo taskInfo) throws android.os.RemoteException;
    void onTaskProfileLocked(android.app.ActivityManager.RunningTaskInfo taskInfo, int userId) throws android.os.RemoteException;
    void onTaskSnapshotChanged(int taskId, Object snapshot) throws android.os.RemoteException;
    void onTaskSnapshotInvalidated(int taskId) throws android.os.RemoteException;
    void onBackPressedOnTaskRoot(android.app.ActivityManager.RunningTaskInfo taskInfo) throws android.os.RemoteException;
    void onTaskDisplayChanged(int taskId, int newDisplayId) throws android.os.RemoteException;
    void onRecentTaskListUpdated() throws android.os.RemoteException;
    void onRecentTaskListFrozenChanged(boolean frozen) throws android.os.RemoteException;
    void onRecentTaskRemovedForAddTask(int taskId) throws android.os.RemoteException;
    void onTaskFocusChanged(int taskId, boolean focused) throws android.os.RemoteException;
    void onTaskRequestedOrientationChanged(int taskId, int requestedOrientation) throws android.os.RemoteException;
    void onActivityRotation(int displayId) throws android.os.RemoteException;
    void onTaskMovedToBack(android.app.ActivityManager.RunningTaskInfo taskInfo) throws android.os.RemoteException;
    void onLockTaskModeChanged(int mode) throws android.os.RemoteException;
}