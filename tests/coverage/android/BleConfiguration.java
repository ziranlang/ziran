import static android.bluetooth.BluetoothGattDescriptor.ENABLE_INDICATION_VALUE;

import android.bluetooth.BluetoothAdapter;
import android.bluetooth.BluetoothGattDescriptor;

// Local Android framework operations. No adapter, permissions or radio required.
public class BleConfiguration {
    static boolean value(byte[] bytes, int mode) {
        return bytes.length == 2 && bytes[0] == mode && bytes[1] == 0;
    }

    public static void main(String[] args) {
        byte[] notify = BluetoothGattDescriptor.ENABLE_NOTIFICATION_VALUE;
        byte[] indicate = ENABLE_INDICATION_VALUE;
        byte[] disable =
            android.bluetooth.BluetoothGattDescriptor.DISABLE_NOTIFICATION_VALUE;
        System.out.println(value(notify, 1) && value(indicate, 2) && value(disable, 0));
        // The references are final, but each field holds its own mutable array.
        notify[1] = 7;
        System.out.println(BluetoothGattDescriptor.ENABLE_NOTIFICATION_VALUE[1] == 7
            && value(indicate, 2) && value(disable, 0));
        notify[1] = 0;
        System.out.println(indicate == BluetoothGattDescriptor.ENABLE_INDICATION_VALUE
            && disable == BluetoothGattDescriptor.DISABLE_NOTIFICATION_VALUE);
        System.out.println(BluetoothAdapter.checkBluetoothAddress("F0:12:AB:09:CD:EF"));
        System.out.println(!BluetoothAdapter.checkBluetoothAddress(null));
        System.out.println(!BluetoothAdapter.checkBluetoothAddress("F0:12:AB:09:CD:E"));
        System.out.println(
            !BluetoothAdapter.checkBluetoothAddress("f0:12:AB:09:CD:EF"));
        System.out.println(
            !BluetoothAdapter.checkBluetoothAddress("F0:12:AB:09:CD:EG"));
        System.out.println(
            !BluetoothAdapter.checkBluetoothAddress("F0:12:AB:09-CD:EF"));
    }
}
