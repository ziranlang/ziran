import android.bluetooth.BluetoothGattCharacteristic;
import android.bluetooth.BluetoothGattDescriptor;
import android.bluetooth.BluetoothGattService;
import android.bluetooth.le.ScanFilter;
import android.bluetooth.le.ScanSettings;
import android.os.ParcelUuid;
import java.util.UUID;

// Framework objects used in Heart.kt and HeartSettings.kt. No radio access.
@SuppressWarnings("deprecation")
public class SleepGatt {
    static UUID uuid(String code) {
        return UUID.fromString("0000" + code + "-0000-1000-8000-00805f9b34fb");
    }

    public static void main(String[] args) {
        BluetoothGattService heart = new BluetoothGattService(uuid("180d"),
            BluetoothGattService.SERVICE_TYPE_PRIMARY);
        BluetoothGattCharacteristic pulse = new BluetoothGattCharacteristic(uuid("2a37"),
            BluetoothGattCharacteristic.PROPERTY_NOTIFY, 0);
        BluetoothGattDescriptor config = new BluetoothGattDescriptor(uuid("2902"),
            BluetoothGattDescriptor.PERMISSION_WRITE);
        System.out.println(heart.getUuid().equals(uuid("180d")) && pulse.getService() == null);
        System.out.println(heart.getCharacteristic(uuid("2a37")) == null);
        System.out.println(heart.addCharacteristic(pulse) && pulse.getService() == heart);
        System.out.println(heart.getCharacteristic(uuid("2a37")) == pulse);
        System.out.println(heart.getCharacteristic(uuid("2a19")) == null);
        System.out.println(pulse.getUuid().equals(uuid("2a37")) && pulse.getProperties() == 16);
        System.out.println(config.getCharacteristic() == null && config.getValue() == null);
        System.out.println(pulse.addDescriptor(config) && config.getCharacteristic() == pulse);
        System.out.println(pulse.getDescriptor(uuid("2902")) == config);
        System.out.println(pulse.getDescriptor(uuid("2901")) == null);
        byte[] enable = BluetoothGattDescriptor.ENABLE_NOTIFICATION_VALUE;
        System.out.println(config.setValue(enable) && config.getValue() == enable);
        System.out.println(config.getValue().length == 2 && config.getValue()[0] == 1
            && config.getValue()[1] == 0);

        BluetoothGattService battery = new BluetoothGattService(uuid("180f"),
            BluetoothGattService.SERVICE_TYPE_PRIMARY);
        BluetoothGattCharacteristic level = new BluetoothGattCharacteristic(uuid("2a19"),
            BluetoothGattCharacteristic.PROPERTY_READ, BluetoothGattCharacteristic.PERMISSION_READ);
        System.out.println(battery.addCharacteristic(level) && level.getService() == battery);
        System.out.println(battery.getCharacteristic(uuid("2a19")) == level);
        System.out.println((level.getProperties() & BluetoothGattCharacteristic.PROPERTY_READ) != 0);
        System.out.println((pulse.getProperties() & BluetoothGattCharacteristic.PROPERTY_READ) == 0);
        byte[] value = new byte[] { 72 };
        System.out.println(level.getValue() == null && level.setValue(value));
        System.out.println(level.getValue() == value && level.getValue()[0] == 72);
        ScanFilter filter = new ScanFilter.Builder().setServiceUuid(new ParcelUuid(heart.getUuid())).build();
        System.out.println(filter.getServiceUuid().getUuid().equals(uuid("180d")));
        ScanSettings scan = new ScanSettings.Builder().setScanMode(ScanSettings.SCAN_MODE_LOW_LATENCY).build();
        System.out.println(scan.getScanMode() == ScanSettings.SCAN_MODE_LOW_LATENCY);
    }
}
