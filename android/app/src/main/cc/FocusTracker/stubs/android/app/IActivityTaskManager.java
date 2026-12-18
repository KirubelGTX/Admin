// IActivityTaskManager.java
// FAKE compile-only stub of hidden android.app.IActivityTaskManager, never shipped in the dex
package android.app;

import android.os.Binder;
import android.os.IBinder;
import android.os.IInterface;
import android.os.RemoteException;

public interface IActivityTaskManager extends IInterface {
    // registerTaskStackListener: fake stub, the real one registers a focus listener with the system
    void registerTaskStackListener(ITaskStackListener listener) throws RemoteException;

    abstract class Stub extends Binder implements IActivityTaskManager {
        // asInterface: fake stub, the real one wraps a binder into IActivityTaskManager
        public static IActivityTaskManager asInterface(IBinder binder) { return null; }
    }
}
