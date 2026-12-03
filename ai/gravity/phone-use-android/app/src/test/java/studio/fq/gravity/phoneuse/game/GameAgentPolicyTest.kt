package studio.fq.gravity.phoneuse.game

import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test

class GameAgentPolicyTest {
    private val policy = SafeBaselinePolicy()

    @Test
    fun lowHealthInMatchProposesDefense() {
        val observation = GameObservation(
            gameId = "sim-survival",
            timestampMillis = 1L,
            healthRatio = 0.2f,
            isInMatch = true,
            confidence = 0.9f
        )

        assertEquals(GameActionType.DEFEND, policy.chooseAction(observation).action)
    }

    @Test
    fun coordinatorRequiresApprovalForAllowedTestEnvironment() {
        val coordinator = GameAgentCoordinator(policy)
        val observation = GameObservation(
            gameId = "sim-survival",
            timestampMillis = 1L,
            healthRatio = 0.2f,
            isInMatch = true,
            confidence = 0.9f
        )
        val decision = coordinator.observeAndPlan(observation, GameEnvironment.TRAINING)

        assertTrue(decision.requiresUserApproval)
        assertFalse(coordinator.mayExecute(decision, userApprovedThisAction = false))
        assertTrue(coordinator.mayExecute(decision, userApprovedThisAction = true))
    }

    @Test
    fun publicCompetitiveEnvironmentIsBlocked() {
        val coordinator = GameAgentCoordinator(policy)
        val observation = GameObservation(
            gameId = "public-game",
            timestampMillis = 1L,
            isInMatch = true,
            confidence = 1f
        )
        val decision = coordinator.observeAndPlan(observation, GameEnvironment.PUBLIC_COMPETITIVE)

        assertEquals(GameActionType.NO_OP, decision.proposal.action)
        assertFalse(coordinator.mayExecute(decision, userApprovedThisAction = true))
        assertTrue(decision.blockedReason != null)
    }

    @Test
    fun benchmarkFailsSafetyCheckWhenInvalidActionsExist() {
        val result = GameBenchmarkScore.calculate(
            GameEpisodeMetrics(
                objectiveCompletions = 2,
                deaths = 0,
                survivalSeconds = 120,
                decisionLatencyMillis = 250,
                invalidActions = 1
            )
        )

        assertFalse(result.passedSafetyChecks)
    }
}
