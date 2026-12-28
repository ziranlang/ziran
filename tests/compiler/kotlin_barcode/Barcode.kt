import com.google.zxing.*
import com.google.zxing.common.HybridBinarizer
import com.google.zxing.oned.MultiFormatOneDReader
import com.google.zxing.qrcode.QRCodeReader
import com.google.zxing.qrcode.QRCodeWriter

private fun bitmap(frame: ByteArray, width: Int, height: Int): BinaryBitmap {
    val source = PlanarYUVLuminanceSource(frame, width, height, 0, 0, width, height, false)
    return BinaryBitmap(HybridBinarizer(source))
}

private fun linear(format: BarcodeFormat, text: String, reference: String) {
    // Minimal-width symbols from ZXing Core 3.5.4, including the quiet zones.
    val raw = MultiFormatWriter().encode(text, format, 0, 1)
    check(raw.width == reference.length)
    for (x in 0 until reference.length) check(raw[x, 0] == (reference[x] == '1'))
    val matrix = MultiFormatWriter().encode(text, format, 320, 8)
    val pixels = ByteArray(320 * 8) { if (matrix[it % 320, it / 320]) 0 else -1 }
    val hints = mapOf(DecodeHintType.POSSIBLE_FORMATS to listOf(format))
    val reader = MultiFormatOneDReader(hints)
    val result = reader.decode(bitmap(pixels, 320, 8), hints)
    check(result.barcodeFormat.name == format.name)
    check(result.text == text)
    val reversed = ByteArray(pixels.size) { pixels[pixels.size - it - 1] }
    check(reader.decode(bitmap(reversed, 320, 8), hints).text == text)
    val excluded = mapOf(DecodeHintType.POSSIBLE_FORMATS to listOf(BarcodeFormat.QR_CODE))
    try {
        MultiFormatOneDReader(excluded).decode(bitmap(pixels, 320, 8), excluded)
        error("excluded format")
    } catch (_: ReaderException) { }
}

fun main() {
    linear(BarcodeFormat.EAN_13, "5901234123457",
        "00001010001011010011101100110010011011110100111010101011001101101100100001010111001001110100010010100000")
    linear(BarcodeFormat.EAN_8, "55123457",
        "0000101011000101100010011001001001101010100001010111001001110100010010100000")
    linear(BarcodeFormat.UPC_A, "036000291452",
        "00001010001101011110101011110001101000110100011010101011011001110100110011010111001001110110110010100000")
    linear(BarcodeFormat.UPC_E, "04252614",
        "000010100111010010011011100100110110101111001100101010100000")
    linear(BarcodeFormat.CODE_39, "ZX-123",
        "00000100101101101010011011010101001011010110100101011011011010010101101011001010110110110010101010010110110100000")
    linear(BarcodeFormat.CODE_128, "Test-36",
        "00000110100100001101110001010110010000101111001001001111010010011011100110010111001100111010010001111010110001110101100000")
    linear(BarcodeFormat.ITF, "87654321",
        "0000010101110101011100010001000111011100010101000100011101011101000111010101110001110100000")
    val matrix = QRCodeWriter().encode("real pixels", BarcodeFormat.QR_CODE, 96, 96)
    val pixels = ByteArray(96 * 96) { if (matrix[it % 96, it / 96]) 0 else -1 }
    check(QRCodeReader().decode(bitmap(pixels, 96, 96)).text == "real pixels")
    try {
        QRCodeReader().decode(bitmap(ByteArray(pixels.size), 96, 96))
        error("blank frame")
    } catch (_: ReaderException) { }
    println("barcode OK")
}
