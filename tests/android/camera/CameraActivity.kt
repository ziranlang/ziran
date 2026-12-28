package xyz.waozi.sleep

import android.os.Bundle
import androidx.activity.ComponentActivity
import androidx.activity.compose.setContent

class CameraActivity : ComponentActivity() {
    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        setContent {
            if (intent.action == "Smile") SmileChallenge { println("smile") }
            else ScanChallenge(intent.action ?: "QR", "") { println("scan") }
        }
    }
}
