package com.ziran.app;

import com.google.zxing.BarcodeFormat;
import com.google.zxing.BinaryBitmap;
import com.google.zxing.DecodeHintType;
import com.google.zxing.PlanarYUVLuminanceSource;
import com.google.zxing.Reader;
import com.google.zxing.ReaderException;
import com.google.zxing.Result;
import com.google.zxing.common.HybridBinarizer;
import com.google.zxing.oned.MultiFormatOneDReader;
import com.google.zxing.qrcode.QRCodeReader;
import java.util.Collections;
import java.util.EnumSet;
import java.util.Map;
import java.util.Set;

/**
 * Decodes a packed row-major luminance matrix into [text, ZXing format name] or null.
 */
public final class ZxBarcode {
    private ZxBarcode() {
    }

    public static String[] decodeQr(byte[] frame, int width, int height) {
        return decode(frame, width, height, new QRCodeReader(), Collections.emptyMap());
    }

    /**
     * Scan rows only. Supply exact BarcodeFormat names, and transpose in the caller if
     * needed.
     */
    public static String[] decodeOneD(
        byte[] frame, int width, int height, String[] formats) {
        if (formats == null || formats.length == 0) {
            return null;
        }
        Set<BarcodeFormat> allowed = EnumSet.noneOf(BarcodeFormat.class);
        for (String name : formats) {
            if (name == null) {
                return null;
            }
            try {
                allowed.add(BarcodeFormat.valueOf(name));
            } catch (IllegalArgumentException invalidFormat) {
                return null;
            }
        }
        Map<DecodeHintType, Set<BarcodeFormat>> hints =
            Collections.singletonMap(DecodeHintType.POSSIBLE_FORMATS, allowed);
        return decode(frame, width, height, new MultiFormatOneDReader(hints), hints);
    }

    private static String[] decode(byte[] frame, int width, int height, Reader reader,
        Map<DecodeHintType, Set<BarcodeFormat>> hints) {
        if (frame == null || width <= 0 || height <= 0
            || (long) width * height != frame.length) {
            return null;
        }
        PlanarYUVLuminanceSource source = new PlanarYUVLuminanceSource(
            frame, width, height, 0, 0, width, height, false);
        try {
            Result result =
                reader.decode(new BinaryBitmap(new HybridBinarizer(source)), hints);
            // ZXing can select default readers if no requested 1D reader is available.
            Set<BarcodeFormat> allowed = hints.get(DecodeHintType.POSSIBLE_FORMATS);
            if (allowed != null && !allowed.contains(result.getBarcodeFormat())) {
                return null;
            }
            return new String[] {result.getText(), result.getBarcodeFormat().name()};
        } catch (ReaderException unreadable) {
            return null;
        }
    }
}
