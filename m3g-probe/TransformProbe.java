import javax.microedition.m3g.Transform;

public final class TransformProbe {
    private static void near(float actual, float expected) {
        if (!(Math.abs(actual - expected) < 0.002f)) {
            throw new RuntimeException("Expected " + expected + ", got " + actual);
        }
    }

    public static void main(String[] args) {
        Transform t = new Transform();
        t.postTranslate(3, -2, 4);
        t.postRotate(90, 0, 0, 1);
        t.postScale(2, 3, 4);
        float[] vertex = {1, 2, 3, 1};
        t.transform(vertex);
        near(vertex[0], -3);
        near(vertex[1], 0);
        near(vertex[2], 16);
        near(vertex[3], 1);
        t.invert();
        t.transform(vertex);
        near(vertex[0], 1);
        near(vertex[1], 2);
        near(vertex[2], 3);
        near(vertex[3], 1);
        System.out.println("PASS M3G transform composition and inverse");
    }
}
