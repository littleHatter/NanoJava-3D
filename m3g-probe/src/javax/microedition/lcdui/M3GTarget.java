package javax.microedition.lcdui;

/** Color conversion at the boundary between M3G and NanoJava's MIDP surfaces. */
public final class M3GTarget {
    private M3GTarget() {}

    public static int width(Graphics graphics) { return graphics.target.getWidth(); }
    public static int height(Graphics graphics) { return graphics.target.getHeight(); }

    public static void read(Graphics graphics, int[] pixels) {
        Image image = graphics.target;
        int width = image.getWidth();
        image.getRGB(pixels, 0, width, 0, 0, width, image.getHeight());
    }

    public static void write(Graphics graphics, int[] pixels, int x, int y, int w, int h) {
        int width = width(graphics);
        graphics.drawRGB(pixels, y * width + x, width,
                         x - graphics.getTranslateX(), y - graphics.getTranslateY(), w, h, false);
    }
}
