import javax.microedition.m3g.*;
import javax.microedition.lcdui.Image;
import javax.microedition.lcdui.Graphics;

public final class RasterProbe {
    public static void main(String[] args) {
        Graphics3D g = Graphics3D.getInstance();
        Image midp = Image.createImage(240, 320);
        Graphics target = midp.getGraphics();
        target.setColor(0x0000ff);
        target.fillRect(0, 0, 64, 64);
        target.translate(4, 6);
        target.setClip(4, 2, 48, 48);
        Camera camera = new Camera();
        camera.setParallel(2, 1, 1, 10);
        VertexArray positions = new VertexArray(3, 3, 2);
        positions.set(0, 3, new short[] {-1, -1, -2, 1, -1, -2, 0, 1, -2});
        VertexArray uv = new VertexArray(3, 2, 2);
        uv.set(0, 3, new short[] {0, 0, 1, 0, 1, 1});
        VertexBuffer vertices = new VertexBuffer();
        vertices.setPositions(positions, 0.5f, new float[] {0, 0, -1});
        vertices.setTexCoords(1, uv, 1, null);
        vertices.setDefaultColor(0xffff0000);
        TriangleStripArray indices = new TriangleStripArray(0, new int[] {3});
        PolygonMode polygon = new PolygonMode();
        polygon.setCulling(PolygonMode.CULL_NONE);
        Appearance paint = new Appearance();
        paint.setPolygonMode(polygon);
        byte[] green = new byte[8 * 8 * 3];
        for (int i = 0; i < 64; ++i) green[i * 3 + ((i % 8 < 4) ? 0 : 1)] = -1;
        Texture2D texture = new Texture2D(new Image2D(Image2D.RGB, 8, 8, green));
        texture.setBlending(Texture2D.FUNC_REPLACE);
        paint.setTexture(1, texture);
        g.bindTarget(target, true, 0);
        g.clear(null);
        g.setCamera(camera, null);
        g.render(vertices, indices, paint, null);
        paint.setTexture(1, null);
        Transform farther = new Transform();
        farther.postTranslate(0, 0, -2);
        g.render(vertices, indices, paint, farther);
        g.releaseTarget();
        int[] result = new int[4096];
        midp.getRGB(result, 0, 64, 0, 0, 64, 64);
        int center = result[32 * 64 + 32] & 0xffffff;
        if (center != 0x00ff00) throw new RuntimeException("Center pixel " + center);
        if ((result[0] & 0xffffff) != 0xff) throw new RuntimeException("Background pixel " + result[0]);
        System.out.println("PASS sparse-stage textured M3G triangle, depth rejection and translated MIDP Graphics binding");

        target.setColor(0x0000ff);
        target.fillRect(4, 2, 48, 48);
        CompositingMode alpha = new CompositingMode();
        alpha.setBlending(CompositingMode.ALPHA);
        paint.setCompositingMode(alpha);
        vertices.setDefaultColor(0x80ff0000);
        g.bindTarget(target, true, 0);
        g.render(vertices, indices, paint, null);
        g.releaseTarget();
        midp.getRGB(result, 0, 64, 0, 0, 64, 64);
        center = result[32 * 64 + 32];
        int r = (center >> 16) & 255, b = center & 255;
        if (r < 110 || r > 145 || b < 110 || b > 145 || (center & 0xff00) != 0)
            throw new RuntimeException("Alpha over MIDP blue failed: " + Integer.toHexString(center));
        System.out.println("PASS translucent red over existing MIDP blue");

        byte[] rgba = new byte[8 * 8 * 4];
        for (int i = 0; i < rgba.length; i += 4) rgba[i + 1] = -1;
        Texture2D replacement = new Texture2D(new Image2D(Image2D.RGBA, 8, 8, rgba));
        replacement.setBlending(Texture2D.FUNC_REPLACE);
        paint.setTexture(1, replacement);
        alpha.setBlending(CompositingMode.REPLACE);
        g.bindTarget(target, true, 0);
        g.render(vertices, indices, paint, null);
        g.releaseTarget();
        midp.getRGB(result, 0, 64, 0, 0, 64, 64);
        center = result[32 * 64 + 32] & 0xffffff;
        if (center != 0x00ff00)
            throw new RuntimeException("RGBA replacement failed: " + Integer.toHexString(center));
        System.out.println("PASS RGBA replacement draws opaque RGB");
    }
}
