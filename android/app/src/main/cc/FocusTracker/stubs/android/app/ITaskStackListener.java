// ITaskStackListener.java
// FAKE compile-only stub of hidden android.app.ITaskStackListener, never shipped in the dex
package android.app;

import android.os.Binder;
import android.os.IInterface;

public interface ITaskStackListener extends IInterface {
    // Stub: fake base class, the real one on the phone is the real binder
    abstract class Stub extends Binder implements ITaskStackListener {
        // asBinder: fake stub, returns itself like the real one
        public android.os.IBinder asBinder() { return this; }
    }
}
