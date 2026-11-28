
package com.winlator.cmod.xserver.requests;

import android.util.Log;

import com.winlator.cmod.xconnector.XInputStream;
import com.winlator.cmod.xconnector.XOutputStream;
import com.winlator.cmod.xserver.Drawable;
import com.winlator.cmod.xserver.Pixmap;
import com.winlator.cmod.xserver.XClient;
import com.winlator.cmod.xserver.errors.BadDrawable;
import com.winlator.cmod.xserver.errors.BadIdChoice;
import com.winlator.cmod.xserver.errors.BadValue;
import com.winlator.cmod.xserver.errors.BadAlloc;
import com.winlator.cmod.xserver.errors.XRequestError;

public abstract class PixmapRequests {

    public static void createPixmap(
            XClient client,
            XInputStream inputStream,
            XOutputStream outputStream)
            throws XRequestError {

        byte depth = client.getRequestData();
        int pixmapId = inputStream.readInt();
        int drawableId = inputStream.readInt();

        // Read X11 CARD16 dimensions as unsigned values.
        int width = inputStream.readShort() & 0xFFFF;
        int height = inputStream.readShort() & 0xFFFF;

        if (!client.isValidResourceId(pixmapId))
            throw new BadIdChoice(pixmapId);

        Drawable drawable =
                client.xServer.drawableManager.getDrawable(drawableId);

        if (drawable == null)
            throw new BadDrawable(drawableId);

        // Reject invalid zero dimensions.
        if (width == 0 || height == 0) {
            Log.e("AdobeFix",
                    "Invalid Pixmap dimensions: "
                    + width + "x" + height);

            throw new BadValue(0);
        }

        // Calculate buffer size without integer overflow.
        long requiredBytes = (long) width * height * 4L;

        // Protect the current signed-short Drawable implementation.
        if (width > Short.MAX_VALUE ||
                height > Short.MAX_VALUE ||
                requiredBytes > Integer.MAX_VALUE) {

            Log.e("AdobeFix",
                    "Unsupported Pixmap allocation: id=" + pixmapId
                    + ", width=" + width
                    + ", height=" + height
                    + ", depth=" + depth
                    + ", bytes=" + requiredBytes);

            throw new BadAlloc();
        }

        Drawable backingStore =
                client.xServer.drawableManager.createDrawable(
                        pixmapId,
                        (short) width,
                        (short) height,
                        depth);

        if (backingStore == null)
            throw new BadIdChoice(pixmapId);

        Pixmap pixmap =
                client.xServer.pixmapManager.createPixmap(backingStore);

        if (pixmap == null)
            throw new BadIdChoice(pixmapId);

        client.registerAsOwnerOfResource(pixmap);
    }

    public static void freePixmap(
            XClient client,
            XInputStream inputStream,
            XOutputStream outputStream)
            throws XRequestError {

        client.xServer.pixmapManager.freePixmap(
                inputStream.readInt());
    }
}
