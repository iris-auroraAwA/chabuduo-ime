package com.chabuduo.ime

import android.content.Context
import java.io.BufferedReader
import java.io.InputStreamReader

/**
 * 拼音候选引擎。
 *
 * 词库格式: pinyin \t word \t score（按 pinyin 升序、score 降序）。
 * 输入一串拼音字母后，在有序 key 数组上二分找到前缀区间，收集候选并按 score 排序。
 * 被「反向加权」的错词 score 很高，所以往往排在第一位。
 */
class PinyinEngine(private val context: Context) {

    private data class Entry(val word: String, val score: Int)

    private val table = HashMap<String, List<Entry>>()
    private var sortedKeys: Array<String> = emptyArray()
    private val lock = Any()

    @Volatile
    private var loaded = false

    fun load() {
        if (loaded) return
        synchronized(lock) {
            if (loaded) return
            val map = HashMap<String, MutableList<Entry>>(1 shl 15)
            context.assets.open("chabuduo.dict.tsv").buffered(1 shl 16).use { input ->
                BufferedReader(InputStreamReader(input, Charsets.UTF_8), 1 shl 16).forEachLine { line ->
                    // 手动按下标切分，避免每行 split 产生临时 List（词库 37 万行）
                    val t1 = line.indexOf('\t')
                    if (t1 <= 0) return@forEachLine
                    val t2 = line.indexOf('\t', t1 + 1)
                    if (t2 <= t1 + 1) return@forEachLine
                    val score = line.substring(t2 + 1).toIntOrNull() ?: return@forEachLine
                    map.getOrPut(line.substring(0, t1)) { ArrayList(16) }
                        .add(Entry(line.substring(t1 + 1, t2), score))
                }
            }
            map.values.forEach { list ->
                list.sortWith(compareByDescending<Entry> { it.score }.thenBy { it.word })
            }
            table.putAll(map)
            sortedKeys = table.keys.sorted().toTypedArray()
            loaded = true
        }
    }

    fun candidates(input: String, limit: Int = 60): List<String> {
        if (input.isEmpty()) return emptyList()
        load()
        val keys = sortedKeys
        var lo = 0
        var hi = keys.size
        while (lo < hi) {
            val mid = (lo + hi) ushr 1
            if (keys[mid] < input) lo = mid + 1 else hi = mid
        }
        val collected = ArrayList<Entry>(128)
        var i = lo
        var matchedKeys = 0
        while (i < keys.size && matchedKeys < 24 && keys[i].startsWith(input)) {
            val list = table[keys[i]]
            if (list != null) {
                for (e in list) {
                    collected.add(e)
                    if (collected.size >= 500) break
                }
            }
            i++
            matchedKeys++
        }
        collected.sortWith(compareByDescending<Entry> { it.score }.thenBy { it.word })
        val out = ArrayList<String>(limit)
        val seen = HashSet<String>()
        for (e in collected) {
            if (seen.add(e.word)) {
                out.add(e.word)
                if (out.size >= limit) break
            }
        }
        return out
    }
}
