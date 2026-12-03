package studio.fq.gravity.phoneuse

import android.accessibilityservice.AccessibilityService
import android.view.accessibility.AccessibilityEvent
import android.view.accessibility.AccessibilityNodeInfo

/**
 * First-stage Android UI bridge.
 * No AI model, remote-control channel, or autonomous action loop is connected yet.
 */
class GravityAccessibilityService : AccessibilityService() {
    override fun onAccessibilityEvent(event: AccessibilityEvent?) {
        // No screen content is collected or transmitted in this prototype.
    }

    override fun onInterrupt() {
        // Android interrupted the accessibility service.
    }

    /** Exact-text click helper. Call only after explicit user approval. */
    fun clickVisibleTextAfterApproval(exactText: String): Boolean {
        if (exactText.isBlank()) return false
        val root = rootInActiveWindow ?: return false
        return try {
            val target = root.findAccessibilityNodeInfosByText(exactText)
                .firstOrNull { it.isVisibleToUser && it.isClickable }
            target?.performAction(AccessibilityNodeInfo.ACTION_CLICK) == true
        } finally {
            root.recycle()
        }
    }
}
