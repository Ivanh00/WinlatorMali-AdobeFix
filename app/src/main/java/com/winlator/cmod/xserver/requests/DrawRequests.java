package com.winlator.cmod.xserver.requests;

import android.util.Log;
import com.winlator.cmod.xserver.errors.BadValue;
import com.winlator.cmod.xserver.errors.BadAlloc;

import static com.winlator.cmod.xserver.XClientRequestHandler.RESPONSE_CODE_SUCCESS;

import com.winlator.cmod.xconnector.XInputStream;
import com.winlator.cmod.xconnector.XOutputStream;
import com.winlator.cmod.xconnector.XStreamLock;
import com.winlator.cmod.xserver.Drawable;
import com.winlator.cmod.xserver.GraphicsContext;
import com.winlator.cmod.xserver.XClient;
import com.winlator.cmod.xserver.errors.BadDrawable;
import com.winlator.cmod.xserver.errors.BadGraphicsContext;
import com.winlator.cmod.xserver.errors.BadMatch;
import com.winlator.cmod.xserver.errors.XRequestError;

import java.io.IOException;
import java.nio.ByteBuffer;
import java.nio.ByteOrder;

public abstract class DrawRequests {
    public enum Format {BITMAP, XY_PIXMAP, Z_PIXMAP}
    private enum CoordinateMode {ORIGIN, PREVIOUS}

    public static void putImage(XClient client, XInputStream inputStream, XOutputStream outputStream) throws XRequestError {
        Format format = Format.values()[client.getRequestData()];
        int drawableId = inputStream.readInt();
        int gcId = inputStream.readInt();
        short width = inputStream.readShort();
        short height = inputStream.readShort();
        short dstX = inputStream.readShort();
        short dstY = inputStream.readShort();
        byte leftPad = inputStream.readByte();
        byte depth = inputStream.readByte();
        inputStream.skip(2);
        int length = client.getRemainingRequestLength();
        ByteBuffer data = inputStream.readByteBuffer(length);

        Drawable drawable =  client.xServer.drawableManager.getDrawable(drawableId);
        if (drawable == null) throw new BadDrawable(drawableId);

        GraphicsContext graphicsContext = client.xServer.graphicsContextManager.getGraphicsContext(gcId);
        if (graphicsContext == null) throw new BadGraphicsContext(gcId);

        if (graphicsContext.getFunction() != GraphicsContext.Function.COPY) {
            // Only COPY is implemented; drawing with COPY is better than crashing the whole app.
            Log.w("AdobeFix", "PutImage: GC function " + graphicsContext.getFunction() + " drawn as COPY");
        }

        switch (format) {
            case BITMAP: {
                if (depth != 1) throw new BadMatch();
                // XYBitmap: set bits use the GC foreground, clear bits the GC background.
                // Each row holds leftPad unused bits followed by width bits, padded to 32 bits.
                int foreground = graphicsContext.getForeground();
                int background = graphicsContext.getBackground();
                if (drawable.visual != null && drawable.visual.depth == 1) {
                    foreground = (foreground & 1) != 0 ? Drawable.WHITE : Drawable.BLACK;
                    background = (background & 1) != 0 ? Drawable.WHITE : Drawable.BLACK;
                }
                short rowWidth = (short)((leftPad & 0xff) + width);
                drawable.drawImage((short)(leftPad & 0xff), (short)0, dstX, dstY, width, height, (byte)1, data, rowWidth, height, foreground, background);
                break;
            }
            case XY_PIXMAP:
                if (drawable.visual.depth != depth) throw new BadMatch();
                break;
            case Z_PIXMAP:
                if (leftPad == 0) {
                    drawable.drawImage((short)0, (short)0, dstX, dstY, width, height, depth, data, width, height);
                }
                else throw new BadMatch();
                break;
        }
    }

    
    public static void getImage(
            XClient client,
            XInputStream inputStream,
            XOutputStream outputStream)
            throws IOException, XRequestError {

        int formatId = client.getRequestData() & 0xFF;

        int drawableId = inputStream.readInt();
        short x = inputStream.readShort();
        short y = inputStream.readShort();

        int rawWidth = inputStream.readShort() & 0xFFFF;
        int rawHeight = inputStream.readShort() & 0xFFFF;

        inputStream.skip(4);

        if (formatId != Format.XY_PIXMAP.ordinal() &&
                formatId != Format.Z_PIXMAP.ordinal()) {
            throw new BadValue(formatId);
        }

        if (formatId != Format.Z_PIXMAP.ordinal()) {
            Log.e("AdobeFix",
                    "Unsupported GetImage format: " + formatId);
            throw new BadMatch();
        }

        Drawable drawable =
                client.xServer.drawableManager.getDrawable(drawableId);

        if (drawable == null)
            throw new BadDrawable(drawableId);

        long requiredBytes =
                (long) rawWidth * rawHeight * 4L;

        if (rawWidth > Short.MAX_VALUE ||
                rawHeight > Short.MAX_VALUE ||
                requiredBytes > Integer.MAX_VALUE) {

            Log.e("AdobeFix",
                    "Unsupported GetImage allocation: id=" + drawableId
                    + ", width=" + rawWidth
                    + ", height=" + rawHeight
                    + ", bytes=" + requiredBytes);

            throw new BadAlloc();
        }

        if (x < 0 || y < 0 ||
                x + rawWidth > drawable.width ||
                y + rawHeight > drawable.height) {

            Log.e("AdobeFix",
                    "GetImage outside drawable: id=" + drawableId
                    + ", x=" + x
                    + ", y=" + y
                    + ", width=" + rawWidth
                    + ", height=" + rawHeight
                    + ", drawableWidth=" + drawable.width
                    + ", drawableHeight=" + drawable.height);

            throw new BadMatch();
        }

        short width = (short) rawWidth;
        short height = (short) rawHeight;

        int visualId =
                client.xServer.pixmapManager.getPixmap(drawableId)
                == null ? drawable.visual.id : 0;

        ByteBuffer data;

        if (width == 0 || height == 0) {
            data = ByteBuffer.allocateDirect(0);
        }
        else {
            data = drawable.getImage(x, y, width, height);
            // Depth-1 drawables are stored as 32-bit pixels internally but the client expects 1 bit per pixel.
            if (drawable.visual.depth == 1) data = packBitmap(data, width, height);
        }

        int length = data.limit();

        try (XStreamLock lock = outputStream.lock()) {
            outputStream.writeByte(RESPONSE_CODE_SUCCESS);
            outputStream.writeByte(drawable.visual.depth);
            outputStream.writeShort(client.getSequenceNumber());
            outputStream.writeInt((length + 3) / 4);
            outputStream.writeInt(visualId);
            outputStream.writePad(20);
            outputStream.write(data);

            if ((-length & 3) > 0)
                outputStream.writePad(-length & 3);
        }
    }



    /** Converts 32-bit pixels (non-black = set) to a 1-bit LSB-first image with rows padded to 32 bits. */
    private static ByteBuffer packBitmap(ByteBuffer pixels, int width, int height) {
        int rowBytes = Drawable.getBitmapBytePad(width);
        ByteBuffer out = ByteBuffer.allocateDirect(rowBytes * height).order(ByteOrder.LITTLE_ENDIAN);
        for (int y = 0; y < height; y++) {
            for (int x = 0; x < width; x++) {
                if ((pixels.getInt((y * width + x) * 4) & 0xffffff) != 0) {
                    int i = y * rowBytes + (x >> 3);
                    out.put(i, (byte)(out.get(i) | (1 << (x & 7))));
                }
            }
        }
        return out;
    }

    public static void copyArea(XClient client, XInputStream inputStream, XOutputStream outputStream) throws XRequestError {
        int srcDrawableId = inputStream.readInt();
        int dstDrawableId = inputStream.readInt();
        int gcId = inputStream.readInt();
        short srcX = inputStream.readShort();
        short srcY = inputStream.readShort();
        short dstX = inputStream.readShort();
        short dstY = inputStream.readShort();
        short width = inputStream.readShort();
        short height = inputStream.readShort();

        Drawable srcDrawable = client.xServer.drawableManager.getDrawable(srcDrawableId);
        if (srcDrawable == null) throw new BadDrawable(srcDrawableId);

        Drawable dstDrawable = client.xServer.drawableManager.getDrawable(dstDrawableId);
        if (dstDrawable == null) throw new BadDrawable(dstDrawableId);

        GraphicsContext graphicsContext =  client.xServer.graphicsContextManager.getGraphicsContext(gcId);
        if (graphicsContext == null) throw new BadGraphicsContext(gcId);

        if (srcDrawable.visual.depth != dstDrawable.visual.depth) throw new BadMatch();

        if (srcDrawable.getData() != null && dstDrawable.getData() != null) {
            dstDrawable.copyArea(srcX, srcY, dstX, dstY, width, height, srcDrawable, graphicsContext.getFunction());
        }
    }

    public static void polyLine(XClient client, XInputStream inputStream, XOutputStream outputStream) throws XRequestError {
        CoordinateMode coordinateMode = CoordinateMode.values()[client.getRequestData()];
        int drawableId = inputStream.readInt();
        int gcId = inputStream.readInt();

        Drawable drawable = client.xServer.drawableManager.getDrawable(drawableId);
        if (drawable == null) throw new BadDrawable(drawableId);
        GraphicsContext graphicsContext = client.xServer.graphicsContextManager.getGraphicsContext(gcId);
        if (graphicsContext == null) throw new BadGraphicsContext(gcId);
        int length = client.getRemainingRequestLength();

        short[] points = new short[length / 2];
        int i = 0;
        while (length != 0) {
            points[i++] = inputStream.readShort();
            points[i++] = inputStream.readShort();
            length -= 4;
        }

        if (coordinateMode == CoordinateMode.ORIGIN && graphicsContext.getLineWidth() > 0) {
            drawable.drawLines(graphicsContext.getForeground(), graphicsContext.getLineWidth(), points);
        }
    }

    public static void polyFillRectangle(XClient client, XInputStream inputStream, XOutputStream outputStream) throws XRequestError {
        int drawableId = inputStream.readInt();
        int gcId = inputStream.readInt();

        Drawable drawable = client.xServer.drawableManager.getDrawable(drawableId);
        if (drawable == null) throw new BadDrawable(drawableId);
        GraphicsContext graphicsContext = client.xServer.graphicsContextManager.getGraphicsContext(gcId);
        if (graphicsContext == null) throw new BadGraphicsContext(gcId);
        int length = client.getRemainingRequestLength();

        while (length != 0) {
            short x = inputStream.readShort();
            short y = inputStream.readShort();
            short width = inputStream.readShort();
            short height = inputStream.readShort();
            drawable.fillRect(x, y, width, height, graphicsContext.getBackground());
            length -= 8;
        }
    }
}