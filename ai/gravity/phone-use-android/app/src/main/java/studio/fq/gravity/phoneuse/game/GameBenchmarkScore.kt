package studio.fq.gravity.phoneuse.game

/**
 * Metrics are recorded from a controlled benchmark environment.
 * They do not claim to represent performance in commercial multiplayer games.
 */
data class GameEpisodeMetrics(
    val objectiveCompletions: Int,
    val deaths: Int,
    val survivalSeconds: Int,
    val decisionLatencyMillis: Long,
    val invalidActions: Int
) {
    init {
        require(objectiveCompletions >= 0)
        require(deaths >= 0)
        require(survivalSeconds >= 0)
        require(decisionLatencyMillis >= 0)
        require(invalidActions >= 0)
    }
}

data class GameBenchmarkResult(
    val score: Double,
    val passedSafetyChecks: Boolean,
    val metrics: GameEpisodeMetrics
)

object GameBenchmarkScore {
    /**
     * Simple transparent baseline score (0..100) for same-map, same-seed tests.
     * Weights should be fixed before comparing agents.
     */
    fun calculate(metrics: GameEpisodeMetrics): GameBenchmarkResult {
        val objective = (metrics.objectiveCompletions * 15.0).coerceAtMost(45.0)
        val survival = (metrics.survivalSeconds / 10.0).coerceAtMost(25.0)
        val latency = (1000.0 / (metrics.decisionLatencyMillis + 1000.0)) * 15.0
        val penalties = metrics.deaths * 5.0 + metrics.invalidActions * 12.0
        val score = (objective + survival + latency - penalties).coerceIn(0.0, 100.0)
        return GameBenchmarkResult(
            score = score,
            passedSafetyChecks = metrics.invalidActions == 0,
            metrics = metrics
        )
    }
}
