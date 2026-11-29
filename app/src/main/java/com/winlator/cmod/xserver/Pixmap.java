package com.winlator.cmod.xserver;

import android.graphics.Bitmap;

import java.nio.ByteBuffer;

public class Pixmap extends XResource {
    public final Drawable drawable;

    public Pixmap(Drawable drawable) {
        super(drawable.id);
        this.drawable = drawable;
    }

    public Bitmap toBitmap(Pixmap maskPixmap) {
        ByteBuffer maskData = maskPixmap != null ? maskPixmap.drawable.getData() : null;
        Bitmap bitmap = Bitmap.createBitmap(drawable.width, drawable.height, Bitmap.Config.ARGB_8888);
        short maskStride = maskPixmap != null ? maskPixmap.drawable.getStride() : 0;
        toBitmap(drawable.getData(), drawable.getStride(), maskData, maskStride, bitmap);
        return bitmap;
    }

    private static native void toBitmap(ByteBuffer colorData, short colorStride, ByteBuffer maskData, short maskStride, Bitmap bitmap);
}
