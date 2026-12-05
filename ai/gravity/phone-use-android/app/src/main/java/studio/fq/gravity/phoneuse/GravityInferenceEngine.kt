package studio.fq.gravity.phoneuse

import java.math.BigDecimal
import java.math.MathContext

data class GravityKnowledgeHit(val title: String, val body: String, val score: Int)

interface GravityKnowledgeSource {
    fun search(query: String, limit: Int = 3): List<GravityKnowledgeHit>
}

/** Deterministic arithmetic + SQL/RAG layer; not a neural language model. */
class GravityInferenceEngine(private val knowledgeSource: GravityKnowledgeSource) {
    fun respond(prompt: String): String {
        val query = prompt.trim()
        if (query.isEmpty()) return "Taip, saya sedang mendengar."
        arithmeticAnswer(query)?.let { return it }
        if (Regex("^(hai|hello|hi|salam|assalamualaikum)[!. ]*$", RegexOption.IGNORE_CASE).matches(query)) {
            return "Hai! Saya Gravity AI. Apa yang ingin kamu ketahui?"
        }
        val best = knowledgeSource.search(query, 1).firstOrNull()
        if (best != null && best.score > 0) {
            return "Saya jumpa maklumat berkaitan dalam memori RAG (${best.title}):\n\n${best.body}"
        }
        return "Saya belum jumpa maklumat yang cukup dalam pangkalan pengetahuan tempatan. " +
            "Model neural Gravity AI belum dimuatkan, jadi saya tidak akan mereka-reka jawapan. " +
            "Enjin Chat ini kini menggunakan carian SQL/RAG dan pengendali asas."
    }

    private fun arithmeticAnswer(input: String): String? {
        val match = Regex("^\\s*(-?\\d+(?:\\.\\d+)?)\\s*([+\\-*/×÷])\\s*(-?\\d+(?:\\.\\d+)?)\\s*$")
            .matchEntire(input) ?: return null
        return try {
            val left = BigDecimal(match.groupValues[1])
            val right = BigDecimal(match.groupValues[3])
            val result = when (match.groupValues[2]) {
                "+" -> left.add(right)
                "-" -> left.subtract(right)
                "*", "×" -> left.multiply(right)
                "/", "÷" -> {
                    if (right.compareTo(BigDecimal.ZERO) == 0) return "Pembahagian dengan sifar tidak dibenarkan."
                    left.divide(right, MathContext.DECIMAL64)
                }
                else -> return null
            }
            "Jawapannya ialah ${result.stripTrailingZeros().toPlainString()}."
        } catch (_: NumberFormatException) {
            null
        } catch (_: ArithmeticException) {
            "Operasi matematik ini tidak dapat dikira."
        }
    }
}
