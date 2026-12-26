package com.chabuduo.ime

import android.content.Context
import java.io.BufferedReader
import java.io.InputStreamReader
import kotlin.math.min
import kotlin.random.Random

/**
 * 反向纠错器：把用户本来想打的词，换成一个「差不多」的错词。
 *
 * rules.tsv: right \t wrong \t level
 *   level 1 差不多（同音/近音）  2 差很多（形近）  3 完全不像（语义翻转）
 * 同一个词可有多个变体（多条同 right/level 的记录）；首选变体带权随机（50% 命中），
 * 其余变体平分，让「同一个词每次改得还不一样」。当前档位无规则时逐级向下回退。
 */
class Corruptor(private val context: Context) {

    private val rules = Array(3) { HashMap<String, MutableList<String>>() }
    private val lock = Any()

    @Volatile
    private var loaded = false

    fun load() {
        if (loaded) return
        synchronized(lock) {
            if (loaded) return
            context.assets.open("chabuduo.rules.tsv").use { input ->
                BufferedReader(InputStreamReader(input, Charsets.UTF_8)).forEachLine { line ->
                    val parts = line.split('\t')
                    if (parts.size >= 3) {
                        val level = parts[2].toIntOrNull() ?: return@forEachLine
                        if (level in 1..3 && parts[0] != parts[1]) {
                            rules[level - 1].getOrPut(parts[0]) { ArrayList() }.add(parts[1])
                        }
                    }
                }
            }
            loaded = true
        }
    }

    fun variantFor(word: String, level: Int): String? {
        load()
        for (lv in level.coerceIn(1, 3) downTo 1) {
            val list = rules[lv - 1][word] ?: continue
            if (list.isEmpty()) continue
            return pickVariant(list)
        }
        return null
    }

    /** 首选变体（精修词）带权 50%，其余变体平分，增加「差不多」的随机性 */
    private fun pickVariant(list: List<String>): String {
        if (list.size == 1) return list[0]
        if (Random.nextDouble() < 0.5) return list[0]
        return list[1 + Random.nextInt(list.size - 1)]
    }

    /**
     * 越用越不懂你：用过的词更容易中招，用过 3 次以上的常用词几乎必中。
     * 关掉「越用越不懂你」后就只看档位的基础概率。
     */
    fun shouldCorrupt(level: Int, smartLearning: Boolean, useCount: Int): Boolean {
        val base = when (level) {
            1 -> 0.40
            2 -> 0.55
            else -> 0.70
        }
        var p = base
        if (smartLearning) {
            p += when {
                useCount >= 3 -> 0.50
                useCount >= 1 -> 0.15
                else -> 0.0
            }
        }
        return Random.nextDouble() < min(1.0, p)
    }
}
