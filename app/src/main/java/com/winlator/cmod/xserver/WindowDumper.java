package com.winlator.cmod.xserver;

import android.graphics.Bitmap;

import java.io.File;
import java.io.FileOutputStream;
import java.io.FileWriter;
import java.io.IOException;
import java.io.Writer;
import java.nio.ByteBuffer;
import java.nio.ByteOrder;
import java.nio.IntBuffer;
import java.text.SimpleDateFormat;
import java.util.ArrayList;
import java.util.Date;
import java.util.List;
import java.util.Locale;

/**
 * Debug helper: saves the content of every mapped window exactly as the X server holds it, reading each row with the
 * drawable's real row length (stride). If a saved PNG is already skewed, the client sent skewed pixels; if it is
 * correct while the screen shows it skewed, the fault is in how the window is put on screen.
 */
public final class WindowDumper {
    private WindowDumper() {}

    private static class Capture {
        final String fileName;
        final Bitmap bitmap;

        Capture(String fileName, Bitmap bitmap) {
            this.fileName = fileName;
            this.bitmap = bitmap;
        }
    }

    /** Writes window_dumps/&lt;time&gt;/ under baseDir with one PNG per window and an index.txt; returns that folder. */
    public static File dumpAll(XServer xServer, File baseDir) throws IOException {
        String time = new SimpleDateFormat("yyyy-MM-dd_HH-mm-ss", Locale.US).format(new Date());
        File dir = new File(new File(baseDir, "window_dumps"), time);
        if (!dir.mkdirs() && !dir.isDirectory()) throw new IOException("Cannot create " + dir);

        StringBuilder index = new StringBuilder("id\tparent\trootX\trootY\twidth\theight\tdrawable\tstride\tbufferBytes\tname\tclass\tfile\n");
        List<Capture> captures = new ArrayList<>();
        try (XLock lock = xServer.lock(XServer.Lockable.WINDOW_MANAGER, XServer.Lockable.DRAWABLE_MANAGER)) {
            collect(xServer.windowManager.rootWindow, index, captures);
        }

        for (Capture capture : captures) {
            try (FileOutputStream out = new FileOutputStream(new File(dir, capture.fileName))) {
                capture.bitmap.compress(Bitmap.CompressFormat.PNG, 100, out);
            }
            finally {
                capture.bitmap.recycle();
            }
        }

        try (Writer writer = new FileWriter(new File(dir, "index.txt"))) {
            writer.write(index.toString());
        }
        return dir;
    }

    private static void collect(Window parent, StringBuilder index, List<Capture> captures) {
        for (Window window : new ArrayList<>(parent.getChildren())) {
            if (!window.attributes.isMapped()) continue;

            Drawable drawable = window.getContent();
            String fileName = "-";
            String drawableInfo = "-", strideInfo = "-", bytesInfo = "-";

            if (window.isInputOutput() && drawable != null && drawable.getData() != null) {
                ByteBuffer data = drawable.getData();
                int width = drawable.width, height = drawable.height, stride = drawable.getStride();
                drawableInfo = width + "x" + height;
                strideInfo = String.valueOf(stride);
                bytesInfo = String.valueOf(data.capacity());

                Bitmap bitmap = width > 0 && height > 0 ? toBitmap(drawable, data, width, height, stride) : null;
                if (bitmap != null) {
                    fileName = String.format(Locale.US, "win_%08x_%dx%d_stride%d.png", window.id, width, height, stride);
                    captures.add(new Capture(fileName, bitmap));
                }
                else fileName = "(buffer too small)";
            }

            Window windowParent = window.getParent();
            index.append(String.format(Locale.US, "%08x\t%08x\t%d\t%d\t%d\t%d\t%s\t%s\t%s\t%s\t%s\t%s\n",
                window.id, windowParent != null ? windowParent.id : 0, window.getRootX(), window.getRootY(),
                window.getWidth(), window.getHeight(), drawableInfo, strideInfo, bytesInfo,
                clean(window.getName()), clean(window.getClassName()), fileName));

            collect(window, index, captures);
        }
    }

    private static Bitmap toBitmap(Drawable drawable, ByteBuffer data, int width, int height, int stride) {
        if (stride < width || (long)(height - 1) * stride + width > data.capacity() / 4) return null;

        int[] pixels = new int[width * height];
        synchronized (drawable.renderLock) {
            ByteBuffer view = data.duplicate();
            view.clear();
            IntBuffer src = view.order(ByteOrder.LITTLE_ENDIAN).asIntBuffer();
            for (int y = 0; y < height; y++) {
                src.position(y * stride);
                src.get(pixels, y * width, width);
            }
        }
        // X11 pixels are 0xAARRGGBB in little-endian memory; the alpha byte is often 0, so show them opaque.
        for (int i = 0; i < pixels.length; i++) pixels[i] |= 0xff000000;
        return Bitmap.createBitmap(pixels, width, height, Bitmap.Config.ARGB_8888);
    }

    private static String clean(String text) {
        return text == null || text.isEmpty() ? "-" : text.replace('\t', ' ').replace('\n', ' ');
    }
}
