package studio.fq.gravity.phoneuse

import org.junit.Assert.assertEquals
import org.junit.Assert.assertTrue
import org.junit.Test

class GravityInferenceEngineTest {
    private class FakeKnowledgeSource(private val hits: List<GravityKnowledgeHit>) : GravityKnowledgeSource {
        override fun search(query: String, limit: Int) = hits.take(limit)
    }

    @Test fun answersBasicArithmetic() {
        val engine = GravityInferenceEngine(FakeKnowledgeSource(emptyList()))
        assertEquals("Jawapannya ialah 42.", engine.respond("6 * 7"))
    }

    @Test fun retrievesLocalKnowledge() {
        val engine = GravityInferenceEngine(FakeKnowledgeSource(
            listOf(GravityKnowledgeHit("Gravity RAG", "SQLite retrieval is active.", 3))
        ))
        assertTrue(engine.respond("How does RAG work?").contains("SQLite retrieval is active."))
    }

    @Test fun doesNotPretendNeuralModelIsLoaded() {
        val engine = GravityInferenceEngine(FakeKnowledgeSource(emptyList()))
        assertTrue(engine.respond("Tell me an unknown fact").contains("Model neural Gravity AI belum dimuatkan"))
    }

    @Test fun answersGreeting() {
        val engine = GravityInferenceEngine(FakeKnowledgeSource(emptyList()))
        assertTrue(engine.respond("Hai!").contains("Saya Gravity AI"))
    }
}
