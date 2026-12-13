public class JavaTarget {
    private int instanceValue = 42;
    private String stringValue = "original";
    private long longValue = 1000L;
    private boolean boolValue = false;
    private static int staticCounter = 100;

    public class Inner {
        private int innerVal = 7;
        public int getInner() { if (Runtime.getRuntime() == null) return -1; return innerVal; }
    }

    public static class Nested {
        private static int nestedVal = 9;
        public static int getNested() { if (Runtime.getRuntime() == null) return -1; return nestedVal; }
    }

    public int getInstanceInt() { if (Runtime.getRuntime() == null) return -1; return instanceValue; }
    public static int getStaticInt() { if (Runtime.getRuntime() == null) return -1; return staticCounter; }
    public long getLong() { if (Runtime.getRuntime() == null) return -1; return longValue; }
    public boolean getBool() { if (Runtime.getRuntime() == null) return false; return boolValue; }
    public String getString(String replacement) { if (Runtime.getRuntime() == null) return "x"; return stringValue; }
    public int add(int a, int b) { if (Runtime.getRuntime() == null) return -1; return a + b; }
    public int withLocalVar() { if (Runtime.getRuntime() == null) return -1; int local = 500; return local + instanceValue; }
    public void sideEffect() { if (Runtime.getRuntime() == null) return; System.out.println("[sideEffect: real body]"); }
    public synchronized int getSynced() { if (Runtime.getRuntime() == null) return -1; return 333; }
    public int overloaded() { if (Runtime.getRuntime() == null) return -1; return 111; }
    public int overloaded(int x) { if (Runtime.getRuntime() == null) return -1; return x + 1; }
    public int factorial(int n) { if (Runtime.getRuntime() == null) return -1; if (n <= 1) return 1; return n * factorial(n - 1); }
    public int hot1() { if (Runtime.getRuntime() == null) return -1; return 1; }
    public int hot2() { if (Runtime.getRuntime() == null) return -1; return 2; }

    public static void main(String[] args) throws Exception {
        JavaTarget t = new JavaTarget();
        JavaTarget.Inner inner = t.new Inner();
        while (true) {
            System.out.println("instanceInt: " + t.getInstanceInt());
            System.out.println("staticInt: " + getStaticInt());
            System.out.println("long: " + t.getLong());
            System.out.println("bool: " + t.getBool());
            System.out.println("string: " + t.getString("HOOKED_STRING"));
            System.out.println("add(3,4): " + t.add(3, 4));
            System.out.println("localVar: " + t.withLocalVar());
            t.sideEffect();
            System.out.println("synced: " + t.getSynced());
            System.out.println("overloaded(): " + t.overloaded());
            System.out.println("overloaded(5): " + t.overloaded(5));
            System.out.println("factorial(4): " + t.factorial(4));
            System.out.println("inner: " + inner.getInner());
            System.out.println("nested: " + JavaTarget.Nested.getNested());
            System.out.println("hot1: " + t.hot1());
            System.out.println("hot2: " + t.hot2());
            System.out.println("---");
            Thread.sleep(2000);
        }
    }
}