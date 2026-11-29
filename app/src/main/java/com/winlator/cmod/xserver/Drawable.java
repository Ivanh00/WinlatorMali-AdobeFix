package com.winlator.cmod.xserver;

import android.graphics.Bitmap;
import android.util.Log;

import com.winlator.cmod.core.Callback;
import com.winlator.cmod.math.Mathf;
import com.winlator.cmod.renderer.GPUImage;

import java.nio.ByteBuffer;
import java.nio.ByteOrder;

public class Drawable extends XResource {
    public final short width;
    public final short height;
    public final Visual visual;
    public long backingAHB = 0;
    public short stride = 0;
    public int format = 5;
    private GPUImage gpuImage;
    private ByteBuffer data;
    private Runnable onDrawListener;
    private Callback<Drawable> onDestroyListener;
    public final Object renderLock = new Object();
    private boolean directScanout = false;

    public boolean isDirectScanout() {
        return directScanout;
    }

    public void setDirectScanout(boolean directScanout) {
        this.directScanout = directScanout;
    }

    static {
        System.loadLibrary("winlator");
    }

    public Drawable(int id, int width, int height, Visual visual) {
        this(id, width, height, visual, 5);
    }

    public Drawable(int id, int width, int height, Visual visual, int format) {
        super(id);

        long requestedBytes = (long) width * height * 4L;

        if (width <= 0 || height <= 0 ||
                width > Short.MAX_VALUE ||
                height > Short.MAX_VALUE ||
                requestedBytes > Integer.MAX_VALUE) {

            Log.e("AdobeFix",
                    "Invalid Drawable: id=" + id +
                    ", width=" + width +
                    ", height=" + height +
                    ", format=" + format +
                    ", bytes=" + requestedBytes);
        }

        this.width = (short)width;
        this.height = (short)height;
        this.visual = visual;
        this.format = format;
        this.backingAHB = allocate(width, height, format);
        if (this.backingAHB != 0) {
            this.data = lockBuffer(this.backingAHB);
        }
        if (this.data == null) {
            this.stride = (short)width;
            this.data = ByteBuffer.allocateDirect(width * height * 4).order(ByteOrder.LITTLE_ENDIAN);
        }
    }

    public static Drawable fromBitmap(Bitmap bitmap) {
        Drawable drawable = new Drawable(0, bitmap.getWidth(), bitmap.getHeight(), null);
        fromBitmap(bitmap, drawable.getStride(), drawable.data);
        return drawable;
    }

    public void setGPUImage(GPUImage gpuImage) {
        data = gpuImage.getVirtualData();
        backingAHB = gpuImage.hardwareBufferPtr;
        stride = gpuImage.getStride();
        format = gpuImage.format;
        this.gpuImage = gpuImage;
    }

    public GPUImage getGPUImage() {
        return gpuImage;
    }

    public ByteBuffer getData() {
        return data;
    }

    public void setData(ByteBuffer data) {
        this.data = data;
    }

    public short getStride() {
        return gpuImage != null ? gpuImage.getStride() : (stride != 0 ? stride : width);
    }

    public Runnable getOnDrawListener() {
        return onDrawListener;
    }

    public void setOnDrawListener(Runnable onDrawListener) {
        this.onDrawListener = onDrawListener;
    }

    public void updateDirect() {
        if (onDrawListener != null) onDrawListener.run();
    }

    // Every CPU write is flushed into the hardware buffer before the redraw is requested, like Pipetto's
    // lock/write/unlock per call: the GPU never samples stale cache lines (stripes on cached mappings).
    private void notifyCpuWrite() {
        if (backingAHB != 0 && gpuImage == null) {
            synchronized (renderLock) {
                ByteBuffer moved = flushBuffer(backingAHB, data);
                if (moved != null) data = moved.order(ByteOrder.LITTLE_ENDIAN);
            }
        }
        if (onDrawListener != null) onDrawListener.run();
    }

    public Callback<Drawable> getOnDestroyListener() {
        return onDestroyListener;
    }

    public void setOnDestroyListener(Callback<Drawable> onDestroyListener) {
        this.onDestroyListener = onDestroyListener;
    }

    public static final int WHITE = 0xffffff;
    public static final int BLACK = 0x000000;

    /** X11 scanline pad is 32 bits: bytes per row of a 1-bit image. */
    public static int getBitmapBytePad(int width) {
        return ((width + 31) >> 5) << 2;
    }

    public void drawImage(short srcX, short srcY, short dstX, short dstY, short width, short height, byte depth, ByteBuffer data, short totalWidth, short totalHeight) {
        drawImage(srcX, srcY, dstX, dstY, width, height, depth, data, totalWidth, totalHeight, WHITE, BLACK);
    }

    /**
     * Draws an image into this drawable. For depth 1 the source is 1 bit per pixel with rows padded to 32 bits
     * (set bits use foreground, clear bits background); for depth 24/32 it is 32 bits per pixel with rows of
     * totalWidth pixels. The rectangle is clipped against both the source image and this drawable, and the
     * source offset follows the destination when the destination starts outside the drawable.
     */
    public void drawImage(short srcX, short srcY, short dstX, short dstY, short width, short height, byte depth, ByteBuffer data, short totalWidth, short totalHeight, int foreground, int background) {
        int sx = srcX, sy = srcY, dx = dstX, dy = dstY, w = width, h = height;
        int srcWidth = totalWidth & 0xffff, srcHeight = totalHeight & 0xffff;

        if (dx < 0) { sx -= dx; w += dx; dx = 0; }
        if (dy < 0) { sy -= dy; h += dy; dy = 0; }
        if (sx < 0) { dx -= sx; w += sx; sx = 0; }
        if (sy < 0) { dy -= sy; h += sy; sy = 0; }
        w = Math.min(w, Math.min(this.width - dx, srcWidth - sx));
        h = Math.min(h, Math.min(this.height - dy, srcHeight - sy));

        if (w > 0 && h > 0) {
            if (depth == 1) {
                drawBitmap((short)sx, (short)sy, (short)dx, (short)dy, (short)w, (short)h, getBitmapBytePad(srcWidth), data, this.getStride(), this.data, foreground, background);
            }
            else if (depth == 24 || depth == 32) {
                copyArea((short)sx, (short)sy, (short)dx, (short)dy, (short)w, (short)h, (short)srcWidth, this.getStride(), data, this.data);
            }
        }

        data.rewind();
        this.data.rewind();

        notifyCpuWrite();
    }

    /** Returns the rectangle as 32-bit pixels in rows of exactly width pixels; parts outside the drawable stay zero. */
    public ByteBuffer getImage(short x, short y, short width, short height) {
        int outWidth = Math.max(width, 0), outHeight = Math.max(height, 0);
        ByteBuffer dstData = ByteBuffer.allocateDirect(outWidth * outHeight * 4).order(ByteOrder.LITTLE_ENDIAN);

        int sx = x, sy = y, dx = 0, dy = 0, w = outWidth, h = outHeight;
        if (sx < 0) { dx -= sx; w += sx; sx = 0; }
        if (sy < 0) { dy -= sy; h += sy; sy = 0; }
        w = Math.min(w, this.width - sx);
        h = Math.min(h, this.height - sy);

        if (w > 0 && h > 0) {
            copyArea((short)sx, (short)sy, (short)dx, (short)dy, (short)w, (short)h, this.getStride(), (short)outWidth, this.data, dstData);
        }

        dstData.rewind();
        this.data.rewind();
        return dstData;
    }

    public void copyArea(short srcX, short srcY, short dstX, short dstY, short width, short height, Drawable drawable) {
        copyArea(srcX, srcY, dstX, dstY, width, height, drawable, GraphicsContext.Function.COPY);
    }

    public void copyArea(short srcX, short srcY, short dstX, short dstY, short width, short height, Drawable drawable, GraphicsContext.Function gcFunction) {
        int sx = srcX, sy = srcY, dx = dstX, dy = dstY, w = width, h = height;
        if (dx < 0) { sx -= dx; w += dx; dx = 0; }
        if (dy < 0) { sy -= dy; h += dy; dy = 0; }
        if (sx < 0) { dx -= sx; w += sx; sx = 0; }
        if (sy < 0) { dy -= sy; h += sy; sy = 0; }
        w = Math.min(w, Math.min(this.width - dx, drawable.width - sx));
        h = Math.min(h, Math.min(this.height - dy, drawable.height - sy));

        if (w > 0 && h > 0) {
            if (gcFunction == GraphicsContext.Function.COPY) {
                copyArea((short)sx, (short)sy, (short)dx, (short)dy, (short)w, (short)h, drawable.getStride(), this.getStride(), drawable.data, this.data);
            }
            else copyAreaOp((short)sx, (short)sy, (short)dx, (short)dy, (short)w, (short)h, drawable.getStride(), this.getStride(), drawable.data, this.data, gcFunction.ordinal());
        }

        drawable.data.rewind();
        this.data.rewind();

        notifyCpuWrite();
    }

    public void fillColor(int color) {
        fillRect(0, 0, width, height, color);
    }

    public void fillRect(int x, int y, int width, int height, int color) {
        if (x < 0) { width += x; x = 0; }
        if (y < 0) { height += y; y = 0; }
        width = Math.min(width, this.width - x);
        height = Math.min(height, this.height - y);
        if (width <= 0 || height <= 0) return;

        fillRect((short)x, (short)y, (short)width, (short)height, color, this.getStride(), this.data);
        this.data.rewind();

        notifyCpuWrite();
    }

    public void drawLines(int color, int lineWidth, short... points) {
        for (int i = 2; i < points.length; i += 2) {
            drawLine(points[i-2], points[i-1], points[i+0], points[i+1], color, (short)lineWidth);
        }
    }

    public void drawLine(int x0, int y0, int x1, int y1, int color, int lineWidth) {
        x0 = Mathf.clamp(x0, 0, width-lineWidth);
        y0 = Mathf.clamp(y0, 0, height-lineWidth);
        x1 = Mathf.clamp(x1, 0, width-lineWidth);
        y1 = Mathf.clamp(y1, 0, height-lineWidth);

        drawLine((short)x0, (short)y0, (short)x1, (short)y1, color, (short)lineWidth, this.getStride(), this.data);

        this.data.rewind();

        notifyCpuWrite();
    }

    public void drawAlphaMaskedBitmap(byte foreRed, byte foreGreen, byte foreBlue, byte backRed, byte backGreen, byte backBlue, Drawable srcDrawable, Drawable maskDrawable) {
        drawAlphaMaskedBitmap(foreRed, foreGreen, foreBlue, backRed, backGreen, backBlue, srcDrawable.data, srcDrawable.getStride(), maskDrawable.data, maskDrawable.getStride(), this.width, this.height, this.getStride(), this.data);
        this.data.rewind();

        notifyCpuWrite();
    }

    private static native void drawBitmap(short srcX, short srcY, short dstX, short dstY, short width, short height, int srcStrideBytes, ByteBuffer srcData, short dstStride, ByteBuffer dstData, int foreground, int background);

    private static native void drawAlphaMaskedBitmap(byte foreRed, byte foreGreen, byte foreBlue, byte backRed, byte backGreen, byte backBlue, ByteBuffer srcData, short srcStride, ByteBuffer maskData, short maskStride, short width, short height, short dstStride, ByteBuffer dstData);

    private static native void copyArea(short srcX, short srcY, short dstX, short dstY, short width, short height, short srcStride, short dstStride, ByteBuffer srcData, ByteBuffer dstData);

    private static native void copyAreaOp(short srcX, short srcY, short dstX, short dstY, short width, short height, short srcStride, short dstStride, ByteBuffer srcData, ByteBuffer dstData, int gcFunction);

    private static native void fillRect(short x, short y, short width, short height, int color, short stride, ByteBuffer data);

    private static native void drawLine(short x0, short y0, short x1, short y1, int color, short lineWidth, short stride, ByteBuffer data);

    private static native void fromBitmap(Bitmap bitmap, short dstStride, ByteBuffer data);

    private native long allocate(int width, int height, int format);

    public native ByteBuffer lockBuffer(long ahb);

    public native void unlockBuffer(long ahb);

    private static native ByteBuffer flushBuffer(long ahb, ByteBuffer oldData);

    /** GPU-copies the current GL read framebuffer into this drawable's hardware buffer (used by GLX/Gladio). */
    public boolean blitReadBuffer(int width, int height, boolean flipY) {
        return backingAHB != 0 && blitReadBuffer(backingAHB, width, height, flipY);
    }

    private static native boolean blitReadBuffer(long ahb, int width, int height, boolean flipY);
}
