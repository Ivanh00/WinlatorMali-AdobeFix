#include <jni.h>
#include <string.h>
#include <malloc.h>
#include <stdbool.h>
#include <stdlib.h>
#include <math.h>
#include <android/bitmap.h>
#include <android/hardware_buffer.h>
#include <android/log.h>

#define WHITE 0xffffff
#define BLACK 0x000000
#define printf(...) __android_log_print(ANDROID_LOG_DEBUG, "System.out", __VA_ARGS__);

enum GCFunction {GCF_CLEAR, GCF_AND, GCF_AND_REVERSE, GCF_COPY, GCF_AND_INVERTED, GCF_NO_OP, GCF_XOR, GCF_OR, GCF_NOR, GCF_EQUIV, GCF_INVERT, GCF_OR_REVERSE, GCF_COPY_INVERTED, GCF_OR_INVERTED, GCF_NAND, GCF_SET};

static int packColor(int8_t r, int8_t g, int8_t b) {
    return ((r & 0xff) << 16) | ((g & 0xff) << 8) | (b & 0xff);
}

static void unpackColor(int color, uint8_t *rgba) {
    rgba[2] = (color >> 16) & 255;
    rgba[1] = (color >> 8) & 255;
    rgba[0] = color & 255;
    rgba[3] = 255;
}

static int8_t getBit(uint8_t *line, int x) {
    uint8_t mask = (1 << (x & 7));
    line += (x >> 3);
    return (*line & mask) ? 1 : 0;
}

static int getBitmapBytePad(int width) {
    return ((width + 32 - 1) >> 5) << 2;
}

static int setPixelOp(int srcColor, int dstColor, enum GCFunction gcFunction) {
    switch (gcFunction) {
        case GCF_CLEAR:
            return BLACK;
        case GCF_AND:
            return srcColor & dstColor;
        case GCF_AND_REVERSE:
            return srcColor & ~dstColor;
        case GCF_COPY:
            return srcColor;
        case GCF_AND_INVERTED:
            return ~srcColor & dstColor;
        case GCF_XOR:
            return srcColor ^ dstColor;
        case GCF_OR:
            return srcColor | dstColor;
        case GCF_NOR:
            return ~srcColor & ~dstColor;
        case GCF_EQUIV:
            return ~srcColor ^ dstColor;
        case GCF_INVERT:
            return ~dstColor;
        case GCF_OR_REVERSE:
            return srcColor | ~dstColor;
        case GCF_COPY_INVERTED:
            return ~srcColor;
        case GCF_OR_INVERTED:
            return ~srcColor | dstColor;
        case GCF_NAND:
            return ~srcColor | ~dstColor;
        case GCF_SET:
            return WHITE;
        case GCF_NO_OP:
        default:
            return dstColor;
    }
}

JNIEXPORT void JNICALL
Java_com_winlator_cmod_xserver_Drawable_drawBitmap(JNIEnv *env, jclass obj,
                                              jshort srcX, jshort srcY, jshort dstX, jshort dstY,
                                              jshort width, jshort height, jint srcStrideBytes,
                                              jobject srcData, jshort dstStride, jobject dstData,
                                              jint foreground, jint background) {
    uint8_t *srcDataAddr = (*env)->GetDirectBufferAddress(env, srcData);
    int *dstDataAddr = (*env)->GetDirectBufferAddress(env, dstData);

    if (!srcDataAddr || !dstDataAddr) {
        printf("Error: NULL buffer address in drawBitmap\n");
        return;
    }
    if (width <= 0 || height <= 0 || srcStrideBytes <= 0 || dstStride <= 0) return;
    if (srcX < 0 || srcY < 0 || dstX < 0 || dstY < 0) return;

    // Source rows are 1 bit per pixel, LSB first, padded to srcStrideBytes; destination is 32 bpp.
    jlong srcLength = (*env)->GetDirectBufferCapacity(env, srcData);
    jlong dstLength = (*env)->GetDirectBufferCapacity(env, dstData);
    jlong srcNeeded = (jlong)(srcY + height - 1) * srcStrideBytes + ((srcX + width - 1) >> 3) + 1;
    jlong dstNeeded = ((jlong)(dstY + height - 1) * dstStride + dstX + width) * 4;
    if ((srcLength >= 0 && srcNeeded > srcLength) || (dstLength >= 0 && dstNeeded > dstLength)) {
        printf("Error: drawBitmap out of bounds (src %lld/%lld, dst %lld/%lld)\n",
               (long long)srcNeeded, (long long)srcLength, (long long)dstNeeded, (long long)dstLength);
        return;
    }

    for (int y = 0; y < height; y++) {
        uint8_t *srcLine = srcDataAddr + (jlong)(srcY + y) * srcStrideBytes;
        int *dst = dstDataAddr + (jlong)(dstY + y) * dstStride + dstX;
        for (int x = 0; x < width; x++) {
            dst[x] = getBit(srcLine, srcX + x) ? foreground : background;
        }
    }
}

JNIEXPORT void JNICALL
Java_com_winlator_cmod_xserver_Drawable_copyArea(JNIEnv *env, jclass obj, jshort srcX,
                                            jshort srcY, jshort dstX, jshort dstY,
                                            jshort width, jshort height, jshort srcStride,
                                            jshort dstStride, jobject srcData,
                                            jobject dstData) {
    uint8_t *srcDataAddr = (*env)->GetDirectBufferAddress(env, srcData);
    uint8_t *dstDataAddr = (*env)->GetDirectBufferAddress(env, dstData);

    if (!srcDataAddr || !dstDataAddr) {
        printf("Error: NULL buffer address in copyArea\n");
        return;
    }
    if (width <= 0 || height <= 0 || srcStride <= 0 || dstStride <= 0) return;
    if (srcX < 0 || srcY < 0 || dstX < 0 || dstY < 0) return;

    jlong srcLength = (*env)->GetDirectBufferCapacity(env, srcData);
    jlong dstLength = (*env)->GetDirectBufferCapacity(env, dstData);
    jlong srcNeeded = ((jlong)(srcY + height - 1) * srcStride + srcX + width) * 4;
    jlong dstNeeded = ((jlong)(dstY + height - 1) * dstStride + dstX + width) * 4;
    if ((srcLength >= 0 && srcNeeded > srcLength) || (dstLength >= 0 && dstNeeded > dstLength)) {
        printf("Error: copyArea out of bounds (src %lld/%lld, dst %lld/%lld)\n",
               (long long)srcNeeded, (long long)srcLength, (long long)dstNeeded, (long long)dstLength);
        return;
    }

    // One block copy is only valid when both buffers have the same row length and whole rows are copied.
    if (srcX == 0 && srcY == 0 && dstX == 0 && dstY == 0 && srcStride == dstStride && width == srcStride) {
        memmove(dstDataAddr, srcDataAddr, (size_t)width * height * 4);
        return;
    }

    size_t copyAmount = (size_t)width * 4;
    // Copying downwards inside the same buffer (scrolling) must go bottom-up so rows are not overwritten first.
    bool bottomUp = srcDataAddr == dstDataAddr && dstY > srcY;
    for (int i = 0; i < height; i++) {
        int y = bottomUp ? height - 1 - i : i;
        memmove(dstDataAddr + ((jlong)(y + dstY) * dstStride + dstX) * 4,
                srcDataAddr + ((jlong)(y + srcY) * srcStride + srcX) * 4, copyAmount);
    }
}

JNIEXPORT void JNICALL
Java_com_winlator_cmod_xserver_Drawable_copyAreaOp(JNIEnv *env, jclass obj, jshort srcX,
                                              jshort srcY, jshort dstX, jshort dstY,
                                              jshort width, jshort height, jshort srcStride,
                                              jshort dstStride, jobject srcData,
                                              jobject dstData, int gcFunction) {
    uint8_t *srcDataAddr = (*env)->GetDirectBufferAddress(env, srcData);
    uint8_t *dstDataAddr = (*env)->GetDirectBufferAddress(env, dstData);

    if (!srcDataAddr || !dstDataAddr) {
        printf("Error: NULL buffer address in copyAreaOp\n");
        return;
    }
    if (width <= 0 || height <= 0 || srcStride <= 0 || dstStride <= 0) return;
    if (srcX < 0 || srcY < 0 || dstX < 0 || dstY < 0) return;
    {
        jlong srcLength = (*env)->GetDirectBufferCapacity(env, srcData);
        jlong dstLength = (*env)->GetDirectBufferCapacity(env, dstData);
        jlong srcNeeded = ((jlong)(srcY + height - 1) * srcStride + srcX + width) * 4;
        jlong dstNeeded = ((jlong)(dstY + height - 1) * dstStride + dstX + width) * 4;
        if ((srcLength >= 0 && srcNeeded > srcLength) || (dstLength >= 0 && dstNeeded > dstLength)) {
            printf("Error: copyAreaOp out of bounds\n");
            return;
        }
    }

    for (int16_t y = 0; y < height; y++) {
        for (int16_t x = 0; x < width; x++) {
            int i = (x + srcX + (y + srcY) * srcStride) * 4;
            int j = (x + dstX + (y + dstY) * dstStride) * 4;
            int srcColor = (srcDataAddr[i] << 16) | (srcDataAddr[i+1] << 8) | srcDataAddr[i+2];
            int dstColor = (dstDataAddr[j] << 16) | (dstDataAddr[j+1] << 8) | dstDataAddr[j+2];

            dstColor = setPixelOp(srcColor, dstColor, gcFunction);

            dstDataAddr[j] = (dstColor >> 16) & 0xff;
            dstDataAddr[j+1] = (dstColor >> 8) & 0xff;
            dstDataAddr[j+2] = dstColor & 0xff;
        }
    }
}

JNIEXPORT void JNICALL
Java_com_winlator_cmod_xserver_Drawable_fillRect(JNIEnv *env, jclass obj, jshort x, jshort y,
                                            jshort width, jshort height, jint color, jshort stride,
                                            jobject data) {
    uint8_t *dataAddr = (*env)->GetDirectBufferAddress(env, data);

    if (!dataAddr) {
        printf("Error: NULL buffer address in fillRect\n");
        return;
    }
    if (width <= 0 || height <= 0 || stride <= 0 || x < 0 || y < 0) return;
    {
        jlong length = (*env)->GetDirectBufferCapacity(env, data);
        jlong needed = ((jlong)(y + height - 1) * stride + x + width) * 4;
        if (length >= 0 && needed > length) {
            printf("Error: fillRect out of bounds\n");
            return;
        }
    }

    uint8_t rgba[4];
    unpackColor(color, rgba);

    int rowSize = width * 4;
    uint8_t *row = malloc(rowSize);
    if (!row) {
        printf("Error: Failed to allocate memory for row\n");
        return;
    }

    for (int i = 0; i < rowSize; i += 4) {
        memcpy(row + i, rgba, 4);
    }
    for (int16_t i = 0; i < height; i++) {
        memcpy(dataAddr + (x + (i + y) * stride) * 4, row, rowSize);
    }

    free(row);
}

JNIEXPORT void JNICALL
Java_com_winlator_cmod_xserver_Drawable_drawLine(JNIEnv *env, jclass obj, jshort x0, jshort y0,
                                            jshort x1, jshort y1, jint color, jshort lineWidth,
                                            jshort stride, jobject data) {
    uint8_t *dataAddr = (*env)->GetDirectBufferAddress(env, data);

    if (!dataAddr) {
        printf("Error: NULL buffer address in drawLine\n");
        return;
    }

    int dx =  abs(x1 - x0);
    int dy = -abs(y1 - y0);
    int8_t sx = x0 < x1 ? 1 : -1;
    int8_t sy = y0 < y1 ? 1 : -1;
    int e1 = dx + dy, e2;

    uint8_t rgba[4];
    unpackColor(color, rgba);

    int rowSize = lineWidth * 4;
    uint8_t *row = malloc(rowSize);
    if (!row) {
        printf("Error: Failed to allocate memory for row\n");
        return;
    }

    for (int i = 0; i < rowSize; i += 4) {
        memcpy(row + i, rgba, 4);
    }

    while (true) {
        for (int16_t i = 0; i < lineWidth; i++) {
            memcpy(dataAddr + (x0 + (i + y0) * stride) * 4, row, rowSize);
        }
        if (x0 == x1 && y0 == y1) break;

        e2 = e1 * 2;
        if (e2 >= dy) {
            e1 += dy;
            x0 += sx;
        }
        if (e2 <= dx) {
            e1 += dx;
            y0 += sy;
        }
    }

    free(row);
}

JNIEXPORT void JNICALL
Java_com_winlator_cmod_xserver_Drawable_drawAlphaMaskedBitmap(JNIEnv *env, jclass obj,
                                                          jbyte foreRed, jbyte foreGreen,
                                                          jbyte foreBlue, jbyte backRed,
                                                          jbyte backGreen, jbyte backBlue,
                                                          jobject srcData, jshort srcStride,
                                                          jobject maskData, jshort maskStride,
                                                          jshort width, jshort height,
                                                          jshort dstStride, jobject dstData) {
    int *srcDataAddr = (*env)->GetDirectBufferAddress(env, srcData);
    int *maskDataAddr = (*env)->GetDirectBufferAddress(env, maskData);
    int *dstDataAddr = (*env)->GetDirectBufferAddress(env, dstData);

    if (!srcDataAddr || !maskDataAddr || !dstDataAddr) {
        printf("Error: NULL buffer address in drawAlphaMaskedBitmap\n");
        return;
    }

    int foreColor = packColor(foreRed, foreGreen, foreBlue);
    int backColor = packColor(backRed, backGreen, backBlue);

    for (int16_t y = 0; y < height; y++) {
        int rowStart = y * dstStride;
        int srcStart = y * srcStride;
        int maskStart = y * maskStride;
        for (int16_t x = 0; x < width; x++) {
            int srcIdx = x + srcStart;
            int dstIdx = x + rowStart;
            int maskIdx = x + maskStart;
            dstDataAddr[dstIdx] = maskDataAddr[maskIdx] == WHITE ? (srcDataAddr[srcIdx] == WHITE ? foreColor : backColor) | 0xff000000 : 0x00000000;
        }
    }
}

JNIEXPORT void JNICALL
Java_com_winlator_cmod_xserver_Drawable_fromBitmap(JNIEnv *env, jclass obj, jobject bitmap,
                                              jshort dstStride, jobject data) {
    char *dataAddr = (*env)->GetDirectBufferAddress(env, data);

    if (!dataAddr) {
        printf("Error: NULL buffer address in fromBitmap\n");
        return;
    }

    AndroidBitmapInfo info;
    uint8_t *pixels;

    if (AndroidBitmap_getInfo(env, bitmap, &info) < 0) {
        printf("Error: Failed to get bitmap info in fromBitmap\n");
        return;
    }
    if (dstStride < (jshort)info.width) dstStride = (jshort)info.width;
    if (AndroidBitmap_lockPixels(env, bitmap, (void**)&pixels) < 0) {
        printf("Error: Failed to lock bitmap pixels in fromBitmap\n");
        return;
    }

    // Both sides may pad their rows: copy row by row using each side's own row length.
    for (uint32_t y = 0; y < info.height; y++) {
        memcpy(dataAddr + (size_t)y * dstStride * 4, pixels + (size_t)y * info.stride, (size_t)info.width * 4);
    }

    AndroidBitmap_unlockPixels(env, bitmap);
}

JNIEXPORT void JNICALL
Java_com_winlator_cmod_xserver_Pixmap_toBitmap(JNIEnv *env, jclass obj, jobject colorData,
                                          jshort colorStride, jobject maskData,
                                          jshort maskStride, jobject bitmap) {
    char *colorDataAddr = (*env)->GetDirectBufferAddress(env, colorData);
    char *maskDataAddr = maskData ? (*env)->GetDirectBufferAddress(env, maskData) : NULL;

    if (!colorDataAddr) {
        printf("Error: NULL color data address in toBitmap\n");
        return;
    }

    AndroidBitmapInfo info;
    uint8_t *pixels;

    if (AndroidBitmap_getInfo(env, bitmap, &info) < 0) {
        printf("Error: Failed to get bitmap info in toBitmap\n");
        return;
    }
    if (AndroidBitmap_lockPixels(env, bitmap, (void**)&pixels) < 0) {
        printf("Error: Failed to lock bitmap pixels in toBitmap\n");
        return;
    }

    if (colorStride < (jshort)info.width) colorStride = (jshort)info.width;
    if (maskStride < (jshort)info.width) maskStride = (jshort)info.width;

    for (uint32_t y = 0; y < info.height; y++) {
        uint8_t *dst = pixels + (size_t)y * info.stride;
        char *src = colorDataAddr + (size_t)y * colorStride * 4;
        char *mask = maskDataAddr ? maskDataAddr + (size_t)y * maskStride * 4 : NULL;
        for (uint32_t x = 0, i = 0; x < info.width; x++, i += 4) {
            dst[i+2] = src[i+0];
            dst[i+1] = src[i+1];
            dst[i+0] = src[i+2];
            dst[i+3] = mask ? mask[i+0] : src[i+3];
        }
    }

    AndroidBitmap_unlockPixels(env, bitmap);
}

JNIEXPORT jlong JNICALL
Java_com_winlator_cmod_xserver_Drawable_allocate(JNIEnv *env, jobject obj, jint width, jint height, jint format) {
    AHardwareBuffer *ahb;
    AHardwareBuffer_Desc desc = {
        .width = (uint32_t)width,
        .height = (uint32_t)height,
        .layers = 1,
        .format = format == 5 ? 5 : AHARDWAREBUFFER_FORMAT_R8G8B8A8_UNORM,
        .usage = AHARDWAREBUFFER_USAGE_GPU_SAMPLED_IMAGE | AHARDWAREBUFFER_USAGE_GPU_COLOR_OUTPUT | AHARDWAREBUFFER_USAGE_CPU_READ_OFTEN | AHARDWAREBUFFER_USAGE_CPU_WRITE_OFTEN | AHARDWAREBUFFER_USAGE_COMPOSER_OVERLAY,
    };
    
    int ret = AHardwareBuffer_allocate(&desc, &ahb);
    if (ret != 0) return 0;
    
    AHardwareBuffer_Desc outDesc;
    AHardwareBuffer_describe(ahb, &outDesc);
    jclass cls = (*env)->GetObjectClass(env, obj);
    jfieldID strideField = (*env)->GetFieldID(env, cls, "stride", "S");
    if (strideField) {
        (*env)->SetShortField(env, obj, strideField, (jshort)outDesc.stride);
    }
    
    return (jlong)ahb;
}

JNIEXPORT jobject JNICALL
Java_com_winlator_cmod_xserver_Drawable_lockBuffer(JNIEnv *env, jclass obj, jlong ahb) {
    if (!ahb) return NULL;
    void *addr;
    AHardwareBuffer_Desc outDesc;
    AHardwareBuffer_describe((AHardwareBuffer *)ahb, &outDesc);
    int ret = AHardwareBuffer_lock((AHardwareBuffer *)ahb, AHARDWAREBUFFER_USAGE_CPU_WRITE_OFTEN | AHARDWAREBUFFER_USAGE_CPU_READ_OFTEN, -1, NULL, &addr);
    if (ret != 0) return NULL;
    return (*env)->NewDirectByteBuffer(env, addr, outDesc.stride * outDesc.height * 4);
}

// Unlock + relock makes gralloc clean the CPU cache so the GPU sees the latest writes
// (a buffer that stays locked forever shows stale rows as stripes on cached mappings).
// Returns a new ByteBuffer only when the mapping moved, otherwise NULL.
JNIEXPORT jobject JNICALL
Java_com_winlator_cmod_xserver_Drawable_flushBuffer(JNIEnv *env, jclass obj, jlong ahb, jobject oldData) {
    if (!ahb) return NULL;
    void *oldAddr = oldData ? (*env)->GetDirectBufferAddress(env, oldData) : NULL;
    AHardwareBuffer_unlock((AHardwareBuffer *)ahb, NULL);
    void *addr;
    if (AHardwareBuffer_lock((AHardwareBuffer *)ahb, AHARDWAREBUFFER_USAGE_CPU_WRITE_OFTEN | AHARDWAREBUFFER_USAGE_CPU_READ_OFTEN, -1, NULL, &addr) != 0) return NULL;
    if (addr == oldAddr) return NULL;
    AHardwareBuffer_Desc outDesc;
    AHardwareBuffer_describe((AHardwareBuffer *)ahb, &outDesc);
    return (*env)->NewDirectByteBuffer(env, addr, outDesc.stride * outDesc.height * 4);
}

JNIEXPORT void JNICALL
Java_com_winlator_cmod_xserver_Drawable_unlockBuffer(JNIEnv *env, jclass obj, jlong ahb) {
    if (ahb) {
        AHardwareBuffer_unlock((AHardwareBuffer *)ahb, NULL);
    }
}
