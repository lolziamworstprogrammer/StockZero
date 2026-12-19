package com.stockzero.app;
public final class NativeEngine {
    static { System.loadLibrary("stockzero"); }
    private NativeEngine() {}
    public static native boolean nativeInit(String netPath);
    public static native String nativeGetState();
    public static native boolean nativePlayMove(String move);
    public static native String nativeEngineMove(int depth, int hardTimeMs);
    public static native void nativeNewGame();
}
