import javax.microedition.lcdui.Canvas;
import javax.microedition.lcdui.Display;
import javax.microedition.lcdui.Graphics;
import javax.microedition.midlet.MIDlet;
import javax.microedition.m3g.Appearance;
import javax.microedition.m3g.Loader;
import javax.microedition.m3g.Object3D;

public final class SmokeMidlet extends MIDlet {
    public static void main(String[] args) throws Exception {
        TransformProbe.main(args);
        RasterProbe.main(args);
        Object3D[] objects = Loader.load(CompressedFixture.bytes(), 0);
        if (objects.length != 1 || !(objects[0] instanceof Appearance)) {
            throw new IllegalStateException("Compressed fixture did not load");
        }
        Appearance copy = (Appearance) objects[0].duplicate();
        if (copy == objects[0] || copy.getLayer() != 7 || copy.getUserID() != 42) {
            throw new IllegalStateException("Appearance did not duplicate");
        }
        System.out.println("PASS compressed M3G loading and object duplication");
    }

    protected void startApp() {
        String status;
        try {
            main(new String[0]);
            status = "M3G checks passed";
        } catch (Throwable failure) {
            failure.printStackTrace();
            status = failure.toString();
        }
        final String message = status;
        Display.getDisplay(this).setCurrent(new Canvas() {
            protected void paint(Graphics g) {
                g.setColor(0x162033);
                g.fillRect(0, 0, getWidth(), getHeight());
                g.setColor(0xffffff);
                g.drawString(message, getWidth() / 2, getHeight() / 2,
                             Graphics.HCENTER | Graphics.TOP);
            }
        });
    }
    protected void pauseApp() {}
    protected void destroyApp(boolean unconditional) {}
}
