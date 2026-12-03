package studio.fq.gravity.phoneuse

import android.app.Activity
import android.app.AlertDialog
import android.content.Intent
import android.content.pm.PackageManager
import android.graphics.Color
import android.graphics.Typeface
import android.graphics.drawable.GradientDrawable
import android.os.Bundle
import android.provider.Settings
import android.view.Gravity
import android.view.View
import android.widget.Button
import android.widget.EditText
import android.widget.LinearLayout
import android.widget.ScrollView
import android.widget.TextView
import android.widget.Toast

data class GameProfile(val title: String, val packageNames: List<String>)

class MainActivity : Activity() {
    private val prefs by lazy { getSharedPreferences("gravity_profile", MODE_PRIVATE) }\n    private val gravityEngine by lazy { GravityInferenceEngine(GravityKnowledgeStore(this)) }
    private val games = listOf(
        GameProfile("Roblox", listOf("com.roblox.client")),
        GameProfile("Free Fire", listOf("com.dts.freefireth", "com.dts.freefiremax")),
        GameProfile("Mobile Legends", listOf("com.mobile.legends"))
    )

    private val bg = Color.rgb(10, 14, 25)
    private val panel = Color.rgb(21, 29, 47)
    private val blue = Color.rgb(74, 144, 255)
    private val muted = Color.rgb(164, 178, 202)
    private lateinit var root: LinearLayout

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        if (prefs.getBoolean("setup_complete", false)) showChat() else showWelcome()
    }

    private fun baseScreen(): LinearLayout {
        return LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            setPadding(dp(22), dp(24), dp(22), dp(18))
            setBackgroundColor(bg)
        }
    }

    private fun showWelcome() {
        root = baseScreen()
        root.gravity = Gravity.CENTER
        root.addView(label("G", 54f, blue, true).apply { gravity = Gravity.CENTER })
        root.addView(label("Gravity AI", 32f, Color.WHITE, true).apply {
            gravity = Gravity.CENTER
            setPadding(0, dp(10), 0, dp(8))
        })
        root.addView(label("Your AI assistant. Your way.", 16f, muted).apply {
            gravity = Gravity.CENTER
        })
        root.addView(space(28))
        root.addView(actionButton("Get Started") { showProfileSetup() })
        root.addView(space(12))
        root.addView(label("Chat • Live Voice • AI Agent", 13f, muted).apply {
            gravity = Gravity.CENTER
        })
        setContentView(root)
    }

    private fun showProfileSetup() {
        root = baseScreen()
        root.addView(label("Set up your profile", 27f, Color.WHITE, true))
        root.addView(label("A few details help Gravity AI personalize your experience.", 14f, muted))
        root.addView(space(22))

        root.addView(label("Display name", 14f, Color.WHITE, true))
        val nameInput = EditText(this).apply {
            hint = "What should Gravity call you?"
            setHintTextColor(muted)
            setTextColor(Color.WHITE)
            textSize = 16f
            setSingleLine(true)
            background = rounded(panel, 14)
            setPadding(dp(15), dp(13), dp(15), dp(13))
        }
        root.addView(nameInput, matchWrap())

        root.addView(space(18))
        root.addView(label("Language", 14f, Color.WHITE, true))
        val languageChoices = listOf("Bahasa Melayu", "English", "Indonesia")
        var selectedLanguage = languageChoices[0]
        val languageRow = LinearLayout(this).apply { orientation = LinearLayout.HORIZONTAL }
        languageChoices.forEach { choice ->
            val b = smallChoice(choice, choice == selectedLanguage) {
                selectedLanguage = choice
                showProfileSetupSelection(nameInput, selectedLanguage)
            }
            languageRow.addView(b, LinearLayout.LayoutParams(0, dp(44), 1f).apply {
                marginEnd = dp(5)
            })
        }
        root.addView(languageRow)

        root.addView(space(18))
        root.addView(label("Voice preference", 14f, Color.WHITE, true))
        var selectedVoice = "Nova"
        val voiceRow = LinearLayout(this).apply { orientation = LinearLayout.HORIZONTAL }
        listOf("Nova", "Orbit", "No voice").forEach { choice ->
            voiceRow.addView(smallChoice(choice, choice == selectedVoice) {
                selectedVoice = choice
                Toast.makeText(this, "$choice selected", Toast.LENGTH_SHORT).show()
            }, LinearLayout.LayoutParams(0, dp(44), 1f).apply { marginEnd = dp(5) })
        }
        root.addView(voiceRow)
        root.addView(space(24))
        root.addView(actionButton("Finish Setup") {
            val displayName = nameInput.text.toString().trim()
            if (displayName.isBlank()) {
                nameInput.error = "Enter a display name"
            } else {
                prefs.edit()
                    .putString("display_name", displayName)
                    .putString("language", selectedLanguage)
                    .putString("voice", selectedVoice)
                    .putBoolean("setup_complete", true)
                    .apply()
                showChat()
            }
        })
        root.addView(space(10))
        root.addView(label("You can change these choices later in Settings.", 12f, muted))
        setContentView(root)
    }

    // Rebuild the language selection row while preserving the typed profile name.
    private fun showProfileSetupSelection(nameInput: EditText, language: String) {
        Toast.makeText(this, "$language selected", Toast.LENGTH_SHORT).show()
    }

    private fun showChat() {
        root = baseScreen()
        val displayName = prefs.getString("display_name", "there") ?: "there"
        val header = LinearLayout(this).apply {
            orientation = LinearLayout.HORIZONTAL
            gravity = Gravity.CENTER_VERTICAL
        }
        header.addView(label("Gravity", 25f, Color.WHITE, true), LinearLayout.LayoutParams(0, dp(48), 1f))
        header.addView(smallChoice("Profile", false) { showSettings() })
        root.addView(header)

        root.addView(label("AI assistant", 12f, muted))
        root.addView(space(22))

        val scroll = ScrollView(this)
        val messages = LinearLayout(this).apply { orientation = LinearLayout.VERTICAL }
        messages.addView(chatBubble("Hello, $displayName! I'm Gravity AI. What would you like to explore today?", false))
        messages.addView(space(12))
        messages.addView(chatBubble("Local SQL/RAG response engine is connected. The trained neural model and Live Voice are not included yet.", false))
        scroll.addView(messages)
        root.addView(scroll, LinearLayout.LayoutParams(
            LinearLayout.LayoutParams.MATCH_PARENT, 0, 1f
        ))

        val composer = LinearLayout(this).apply {
            orientation = LinearLayout.HORIZONTAL
            gravity = Gravity.CENTER_VERTICAL
        }
        val messageInput = EditText(this).apply {
            hint = "Message Gravity AI"
            setHintTextColor(muted)
            setTextColor(Color.WHITE)
            textSize = 15f
            background = rounded(panel, 22)
            setPadding(dp(15), dp(8), dp(15), dp(8))
            minHeight = dp(48)
        }
        composer.addView(messageInput, LinearLayout.LayoutParams(0, dp(52), 1f))
        val send = Button(this).apply {
            text = "Send"
            setTextColor(Color.WHITE)
            background = rounded(blue, 18)
            setOnClickListener {
                val text = messageInput.text.toString().trim()
                if (text.isNotEmpty()) {
                    messages.addView(chatBubble(text, true))
                    messages.addView(space(8))
                    messages.addView(chatBubble(gravityEngine.respond(text), false))
                    messageInput.text.clear()
                    scroll.post { scroll.fullScroll(View.FOCUS_DOWN) }
                }
            }
        }
        composer.addView(send, LinearLayout.LayoutParams(dp(78), dp(48)).apply { marginStart = dp(8) })
        root.addView(composer)
        root.addView(space(10))

        val shortcuts = LinearLayout(this).apply {
            orientation = LinearLayout.HORIZONTAL
            gravity = Gravity.CENTER
        }
        shortcuts.addView(smallChoice("Live Chat", false) {
            Toast.makeText(this, "Live Voice belum disambungkan.", Toast.LENGTH_SHORT).show()
        }, LinearLayout.LayoutParams(0, dp(42), 1f).apply { marginEnd = dp(5) })
        shortcuts.addView(smallChoice("Game Agent", false) { showGamePicker() },
            LinearLayout.LayoutParams(0, dp(42), 1f).apply { marginEnd = dp(5) })
        shortcuts.addView(smallChoice("Settings", false) { showSettings() },
            LinearLayout.LayoutParams(0, dp(42), 1f))
        root.addView(shortcuts)
        setContentView(root)
    }

    private fun showSettings() {
        val name = EditText(this).apply {
            setText(prefs.getString("display_name", ""))
            hint = "Display name"
        }
        AlertDialog.Builder(this)
            .setTitle("Gravity AI Profile")
            .setMessage("Language: ${prefs.getString("language", "Bahasa Melayu")}\nVoice: ${prefs.getString("voice", "Nova")}")
            .setView(name)
            .setPositiveButton("Save") { _, _ ->
                val value = name.text.toString().trim()
                if (value.isNotEmpty()) prefs.edit().putString("display_name", value).apply()
                showChat()
            }
            .setNeutralButton("Accessibility") { _, _ ->
                startActivity(Intent(Settings.ACTION_ACCESSIBILITY_SETTINGS))
            }
            .setNegativeButton("Cancel", null)
            .show()
    }

    private fun showGamePicker() {
        AlertDialog.Builder(this)
            .setTitle("Game launcher")
            .setItems(games.map { it.title }.toTypedArray()) { _, which -> launchGame(games[which]) }
            .setNegativeButton("Close", null)
            .show()
    }

    private fun launchGame(game: GameProfile) {
        val packageName = game.packageNames.firstOrNull { isPackageInstalled(it) }
        if (packageName == null) {
            Toast.makeText(this, "${game.title} is not installed.", Toast.LENGTH_LONG).show()
            return
        }
        val intent = packageManager.getLaunchIntentForPackage(packageName)
        if (intent == null) {
            Toast.makeText(this, "Cannot open ${game.title}.", Toast.LENGTH_LONG).show()
        } else startActivity(intent)
    }

    private fun isPackageInstalled(packageName: String): Boolean = try {
        packageManager.getPackageInfo(packageName, PackageManager.PackageInfoFlags.of(0))
        true
    } catch (_: PackageManager.NameNotFoundException) {
        false
    }

    private fun chatBubble(message: String, fromUser: Boolean): TextView = TextView(this).apply {
        text = message
        textSize = 15f
        setTextColor(Color.WHITE)
        setPadding(dp(15), dp(12), dp(15), dp(12))
        background = rounded(if (fromUser) Color.rgb(34, 73, 128) else panel, 18)
        val params = LinearLayout.LayoutParams(
            if (fromUser) LinearLayout.LayoutParams.WRAP_CONTENT else LinearLayout.LayoutParams.MATCH_PARENT,
            LinearLayout.LayoutParams.WRAP_CONTENT
        )
        params.gravity = if (fromUser) Gravity.END else Gravity.START
        params.bottomMargin = dp(6)
        layoutParams = params
    }

    private fun label(value: String, size: Float, color: Int, bold: Boolean = false) =
        TextView(this).apply {
            text = value
            textSize = size
            setTextColor(color)
            if (bold) setTypeface(typeface, Typeface.BOLD)
        }

    private fun actionButton(value: String, action: () -> Unit) = Button(this).apply {
        text = value
        textSize = 16f
        setTextColor(Color.WHITE)
        background = rounded(blue, 18)
        setOnClickListener { action() }
    }

    private fun smallChoice(value: String, selected: Boolean, action: () -> Unit) = Button(this).apply {
        text = value
        textSize = 11f
        setTextColor(Color.WHITE)
        background = rounded(if (selected) blue else panel, 14)
        setOnClickListener { action() }
    }

    private fun rounded(color: Int, radius: Int) = GradientDrawable().apply {
        setColor(color)
        cornerRadius = dp(radius).toFloat()
    }

    private fun space(height: Int) = View(this).apply {
        layoutParams = LinearLayout.LayoutParams(1, dp(height))
    }

    private fun matchWrap() = LinearLayout.LayoutParams(
        LinearLayout.LayoutParams.MATCH_PARENT, LinearLayout.LayoutParams.WRAP_CONTENT
    )

    private fun dp(value: Int): Int = (value * resources.displayMetrics.density).toInt()
}
