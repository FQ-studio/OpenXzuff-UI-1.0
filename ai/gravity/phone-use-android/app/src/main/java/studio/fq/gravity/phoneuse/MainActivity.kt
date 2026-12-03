package studio.fq.gravity.phoneuse

import android.app.Activity
import android.content.Intent
import android.os.Bundle
import android.provider.Settings
import android.widget.Button
import android.widget.LinearLayout
import android.widget.TextView

class MainActivity : Activity() {
    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        val title = TextView(this).apply { text = "Gravity Phone Use"; textSize = 24f }
        val status = TextView(this).apply {
            text = "Prototaip awal. Aktifkan Accessibility Service hanya selepas menyemak kebenarannya."
            textSize = 16f
        }
        val settingsButton = Button(this).apply {
            text = "Buka Tetapan Kebolehcapaian"
            setOnClickListener {
                startActivity(Intent(Settings.ACTION_ACCESSIBILITY_SETTINGS))
            }
        }
        setContentView(LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            setPadding(32, 48, 32, 32)
            addView(title)
            addView(status)
            addView(settingsButton)
        })
    }
}
