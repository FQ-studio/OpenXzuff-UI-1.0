package studio.fq.gravity.phoneuse.game

/**
 * Normalized observation produced by a future local vision/perception module.
 * Values are deliberately game-agnostic; a real vision model must populate them.
 */
data class GameObservation(
    val gameId: String,
    val timestampMillis: Long,
    val healthRatio: Float? = null,
    val objectiveProgress: Float? = null,
    val visibleThreatCount: Int? = null,
    val isInMenu: Boolean = false,
    val isInMatch: Boolean = false,
    val confidence: Float = 0f
) {
    init {
        require(gameId.isNotBlank())
        require(healthRatio == null || healthRatio in 0f..1f)
        require(objectiveProgress == null || objectiveProgress in 0f..1f)
        require(visibleThreatCount == null || visibleThreatCount >= 0)
        require(confidence in 0f..1f)
    }
}

enum class GameActionType {
    NO_OP, MOVE_UP, MOVE_DOWN, MOVE_LEFT, MOVE_RIGHT,
    DEFEND, INTERACT, USE_ABILITY, AIM_AT_OBJECTIVE
}

/** A proposed action, not an instruction that has already been executed. */
data class GameActionProposal(
    val action: GameActionType,
    val durationMillis: Long = 0,
    val reason: String,
    val confidence: Float
) {
    init {
        require(durationMillis in 0L..1500L)
        require(reason.isNotBlank())
        require(confidence in 0f..1f)
    }
}

interface GamePolicy {
    fun chooseAction(observation: GameObservation): GameActionProposal
}

/** Placeholder policy for plumbing tests; this is not a trained game-playing AI. */
class SafeBaselinePolicy : GamePolicy {
    override fun chooseAction(observation: GameObservation): GameActionProposal {
        if (!observation.isInMatch || observation.isInMenu) {
            return GameActionProposal(GameActionType.NO_OP, reason = "Tiada perlawanan aktif yang disahkan.", confidence = 1f)
        }
        if (observation.healthRatio != null && observation.healthRatio < 0.25f) {
            return GameActionProposal(GameActionType.DEFEND, 350, "Kesihatan rendah; utamakan pertahanan.", 0.55f)
        }
        if (observation.objectiveProgress != null && observation.objectiveProgress < 1f) {
            return GameActionProposal(GameActionType.AIM_AT_OBJECTIVE, 250, "Utamakan objektif permainan.", 0.35f)
        }
        return GameActionProposal(GameActionType.NO_OP, reason = "Dasar asas belum mempunyai maklumat mencukupi.", confidence = 0.2f)
    }
}
