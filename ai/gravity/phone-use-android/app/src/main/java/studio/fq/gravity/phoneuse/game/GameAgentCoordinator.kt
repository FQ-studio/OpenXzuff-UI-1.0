package studio.fq.gravity.phoneuse.game

enum class GameEnvironment {
    TRAINING, SOLO, PRIVATE_TEST, PUBLIC_COMPETITIVE
}

data class AgentDecision(
    val proposal: GameActionProposal,
    val requiresUserApproval: Boolean,
    val blockedReason: String? = null
)

/**
 * Coordinates perception -> policy -> approval. It intentionally does not inject
 * touches or bypass a game's controls/anti-cheat. A platform-specific input adapter
 * must be implemented separately and only for permitted test environments.
 */
class GameAgentCoordinator(
    private val policy: GamePolicy
) {
    fun observeAndPlan(
        observation: GameObservation,
        environment: GameEnvironment
    ): AgentDecision {
        if (environment == GameEnvironment.PUBLIC_COMPETITIVE) {
            return AgentDecision(
                GameActionProposal(GameActionType.NO_OP, reason = "Automasi permainan kompetitif awam tidak dibenarkan.", confidence = 1f),
                requiresUserApproval = true,
                blockedReason = "Gunakan latihan, solo atau persekitaran persendirian untuk ujian Agent."
            )
        }

        if (observation.confidence < 0.60f) {
            return AgentDecision(
                GameActionProposal(GameActionType.NO_OP, reason = "Pemerhatian belum cukup yakin.", confidence = observation.confidence),
                requiresUserApproval = true,
                blockedReason = "Perlu pemerhatian yang lebih jelas sebelum tindakan dicadangkan."
            )
        }

        return AgentDecision(
            proposal = policy.chooseAction(observation),
            requiresUserApproval = true
        )
    }

    /** Approval is explicit and applies to one proposal only. */
    fun mayExecute(decision: AgentDecision, userApprovedThisAction: Boolean): Boolean {
        return decision.blockedReason == null &&
            decision.proposal.action != GameActionType.NO_OP &&
            userApprovedThisAction
    }
}
