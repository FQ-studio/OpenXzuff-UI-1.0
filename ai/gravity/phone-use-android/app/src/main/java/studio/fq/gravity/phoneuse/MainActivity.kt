package studio.fq.gravity.phoneuse

import android.app.Activity
import android.content.Intent
import android.content.pm.PackageManager
import android.os.Bundle
import android.provider.Settings
import android.view.Gravity
import android.widget.Button
import android.widget.LinearLayout
import android.widget.TextView

data class GameProfile(val title: String, val packageNames: List<String>)

class MainActivity : Activity() {
    private lateinit var status: TextView

    private val games = listOf(
        GameProfile("Roblox", listOf("com.roblox.client")),
        GameProfile("Free Fire", listOf("com.dts.freefireth", "com.dts.freefiremax")),
        GameProfile("Mobile Legends", listOf("com.mobile.legends"))
    )

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)

        val root = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            gravity = Gravity.CENTER_HORIZONTAL
            setPadding(32, 48, 32, 32)
        }

        root.addView(TextView(this).apply {
            text = "Gravity Phone Use"
            textSize = 25f
        })

        root.addView(TextView(this).apply {
            text = "Game Testing Mode"
            textSize = 20f
            setPadding(0, 28, 0, 8)
        })

        status = TextView(this).apply {
            text = "Pilih permainan yang sudah dipasang untuk membukanya."
            textSize = 15f
            setPadding(0, 8, 0, 16)
        }
        root.addView(status)

        games.forEach { game ->
            root.addView(Button(this).apply {
                text = "Buka ${game.title}"
                setOnClickListener { launchGame(game) }
            })
        }

        root.addView(Button(this).apply {
            text = "Buka Tetapan Kebolehcapaian"
            setOnClickListener {
                startActivity(Intent(Settings.ACTION_ACCESSIBILITY_SETTINGS))
            }
        })

        root.addView(TextView(this).apply {
            text = "Ujian awal: buka permainan dan semak keserasian UI. Kawalan AI belum disambungkan. Gunakan hanya dalam mod latihan, solo atau persendirian."
            textSize = 13f
            setPadding(0, 20, 0, 0)
        })

        setContentView(root)
    }

    private fun launchGame(profile: GameProfile) {
        val packageName = profile.packageNames.firstOrNull { isPackageInstalled(it) }
        if (packageName == null) {
            status.text = "${profile.title} tidak ditemui. Pastikan permainan dipasang daripada sumber rasmi."
            return
        }

        val launchIntent = packageManager.getLaunchIntentForPackage(packageName)
        if (launchIntent == null) {
            status.text = "Tidak dapat membuka ${profile.title} pada peranti ini."
            return
        }

        status.text = "Membuka ${profile.title}..."
        startActivity(launchIntent)
    }

    private fun isPackageInstalled(packageName: String): Boolean {
        return try {
            packageManager.getPackageInfo(packageName, PackageManager.PackageInfoFlags.of(0))
            true
        } catch (_: PackageManager.NameNotFoundException) {
            false
        }
    }
}
