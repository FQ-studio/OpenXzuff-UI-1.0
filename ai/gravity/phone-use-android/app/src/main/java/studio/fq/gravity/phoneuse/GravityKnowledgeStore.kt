package studio.fq.gravity.phoneuse

import android.content.ContentValues
import android.content.Context
import android.database.sqlite.SQLiteDatabase
import android.database.sqlite.SQLiteOpenHelper
import java.util.Locale

/** Local SQLite knowledge store for Gravity's first RAG milestone. */
class GravityKnowledgeStore(context: Context) :
    SQLiteOpenHelper(context, "gravity_knowledge.db", null, 1), GravityKnowledgeSource {

    override fun onCreate(db: SQLiteDatabase) {
        db.execSQL("CREATE TABLE knowledge (id INTEGER PRIMARY KEY, title TEXT NOT NULL, body TEXT NOT NULL)")
        val starterKnowledge = listOf(
            "Gravity AI status" to "Gravity AI is under development. The Android prototype has a chat interface and a first local SQL/RAG response pipeline. A trained neural model is not included in this build yet.",
            "Gravity AI chat and live voice" to "The intended Gravity AI experience has text Chat, real-time Live Chat voice, and an optional AI Agent. Live voice is a planned feature and is not connected in this prototype.",
            "Gravity AI model plan" to "The proposed Gravity Brain target is a 0.5-billion-parameter model trained with a planned 8-billion-token multilingual corpus. These are targets only; the dataset and trained model checkpoint have not been verified as complete.",
            "Gravity AI retrieval" to "RAG means retrieval-augmented generation. Gravity's first Android milestone stores approved knowledge locally in SQLite and retrieves relevant entries. This retrieval layer is not a replacement for neural language-model inference.",
            "Gravity AI safety" to "Phone actions and screen observation must require clear user permission. The prototype must not bypass anti-cheat, automate hidden actions, or interact with passwords, payments, or banking screens."
        )
        starterKnowledge.forEachIndexed { index, entry ->
            val values = ContentValues().apply {
                put("id", index + 1)
                put("title", entry.first)
                put("body", entry.second)
            }
            db.insertWithOnConflict("knowledge", null, values, SQLiteDatabase.CONFLICT_IGNORE)
        }
    }

    override fun onUpgrade(db: SQLiteDatabase, oldVersion: Int, newVersion: Int) {
        // Preserve existing local knowledge; add explicit migrations when the schema changes.
    }

    override fun search(query: String, limit: Int): List<GravityKnowledgeHit> {
        val terms = Regex("[\\p{L}\\p{N}]{2,}")
            .findAll(query.lowercase(Locale.ROOT)).map { it.value }.distinct().toList()
        if (terms.isEmpty()) return emptyList()

        data class ScoredHit(val hit: GravityKnowledgeHit, val score: Int)
        val scored = mutableListOf<ScoredHit>()
        readableDatabase.rawQuery("SELECT title, body FROM knowledge", null).use { cursor ->
            while (cursor.moveToNext()) {
                val title = cursor.getString(0)
                val body = cursor.getString(1)
                val titleText = title.lowercase(Locale.ROOT)
                val bodyText = body.lowercase(Locale.ROOT)
                val score = terms.fold(0) { total, term ->
                    total + when {
                        titleText.contains(term) -> 2
                        bodyText.contains(term) -> 1
                        else -> 0
                    }
                }
                if (score > 0) scored += ScoredHit(GravityKnowledgeHit(title, body, score), score)
            }
        }
        return scored.sortedByDescending { it.score }.take(limit.coerceAtLeast(1)).map { it.hit }
    }
}
