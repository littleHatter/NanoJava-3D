package javax.microedition.m3g;

import java.io.InputStream;

final class ProbeSupport {
    static final byte LOG_DEBUG = 1, LOG_WARNING = 3, LOG_ERROR = 4;
    static final int m3gAntiAliasingMode = 1, m3gPerspectiveCorrectionMode = 1,
        m3gMipmapMode = 0, m3gBilinearFilterMode = 1, m3gDitheringMode = 1,
        m3gPerspCorrSubFactor = 0;
    static final boolean m3gDisableFog = false, M3GRenderWireframe = false,
        M3GRenderUntexturedPolygons = false, halfResM3GRaster = false;

    static void log(int level, String text) {
        if (level >= LOG_WARNING) System.out.println(text);
    }

    static InputStream getMIDletResourceAsStream(String path) {
        return ProbeSupport.class.getResourceAsStream(path.startsWith("/") ? path : "/" + path);
    }

    static native double pow(double a, double b);
    static native Object3D copy(Object3D source) throws CloneNotSupportedException;
    static native int inflate(byte[] output, byte[] input);
    static int mipLevels(int size) {
        int levels = 1;
        while (size > 1) { size >>>= 1; levels++; }
        return levels;
    }
    static int trailingZeros(int n) {
        if (n == 0) return 32;
        int count = 0;
        while ((n & 1) == 0) { count++; n >>>= 1; }
        return count;
    }

    static void fill(short[] array, short value) { fill(array, 0, array.length, value); }
    static void fill(short[] array, int from, int to, short value) {
        for (int i = from; i < to; i++) array[i] = value;
    }
    static void fill(int[] array, int from, int to, int value) {
        for (int i = from; i < to; i++) array[i] = value;
    }
}
