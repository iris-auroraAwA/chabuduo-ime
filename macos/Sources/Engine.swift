import Foundation

/// 差不多引擎（macOS 端）：与 Android / Windows 共用同一份词库与纠错规则。
final class ChabuduoEngine {
    private var table: [String: [(word: String, score: Int)]] = [:]
    private var keys: [String] = []
    private var rules: [[String: [String]]] = [[:], [:], [:]]
    private var useCounts: [String: Int] = [:]
    private(set) var loaded = false

    func load() {
        if loaded { return }
        guard let dir = Bundle.main.resourceURL else { return }

        if let dictText = try? String(contentsOf: dir.appendingPathComponent("chabuduo.dict.tsv"), encoding: .utf8) {
            for rawLine in dictText.split(separator: "\n") {
                let parts = rawLine.split(separator: "\t", omittingEmptySubsequences: false)
                guard parts.count >= 3, let score = Int(parts[2]) else { continue }
                table[String(parts[0]), default: []].append((String(parts[1]), score))
            }
            for (key, list) in table {
                table[key] = list.sorted { a, b in
                    a.score != b.score ? a.score > b.score : a.word < b.word
                }
            }
            keys = table.keys.sorted()
        }

        if let rulesText = try? String(contentsOf: dir.appendingPathComponent("chabuduo.rules.tsv"), encoding: .utf8) {
            for rawLine in rulesText.split(separator: "\n") {
                let parts = rawLine.split(separator: "\t", omittingEmptySubsequences: false)
                guard parts.count >= 3, let level = Int(parts[2]), (1...3).contains(level) else { continue }
                let right = String(parts[0])
                let wrong = String(parts[1])
                if right != wrong { rules[level - 1][right, default: []].append(wrong) }
            }
        }
        loaded = !table.isEmpty
    }

    func candidates(_ input: String, limit: Int = 60) -> [String] {
        if input.isEmpty || keys.isEmpty { return [] }
        var lo = 0
        var hi = keys.count
        while lo < hi {
            let mid = (lo + hi) / 2
            if keys[mid] < input { lo = mid + 1 } else { hi = mid }
        }

        var collected: [(word: String, score: Int)] = []
        var index = lo
        var matchedKeys = 0
        while index < keys.count && matchedKeys < 24 && keys[index].hasPrefix(input) {
            if let list = table[keys[index]] {
                for entry in list {
                    collected.append(entry)
                    if collected.count >= 500 { break }
                }
            }
            index += 1
            matchedKeys += 1
        }

        collected.sort { a, b in
            a.score != b.score ? a.score > b.score : a.word < b.word
        }

        var out: [String] = []
        var seen = Set<String>()
        for entry in collected {
            if seen.insert(entry.word).inserted {
                out.append(entry.word)
                if out.count >= limit { break }
            }
        }
        return out
    }

    func variant(for word: String, level: Int) -> String? {
        var current = min(max(level, 1), 3)
        while current >= 1 {
            if let list = rules[current - 1][word], !list.isEmpty {
                // 首选变体带权 50%, 其余变体平分, 让同一个词每次改得不一样
                if list.count == 1 { return list[0] }
                if Double.random(in: 0..<1) < 0.5 { return list[0] }
                return list[1 + Int.random(in: 0..<(list.count - 1))]
            }
            current -= 1
        }
        return nil
    }

    /// 越用越不懂你：用过的词更容易中招，用过 3 次以上几乎必中。
    func shouldCorrupt(level: Int, smartLearning: Bool, useCount: Int) -> Bool {
        var p = level <= 1 ? 0.40 : (level == 2 ? 0.55 : 0.70)
        if smartLearning {
            if useCount >= 3 { p += 0.50 } else if useCount >= 1 { p += 0.15 }
        }
        return Double.random(in: 0..<1) < min(1.0, p)
    }

    func recordUse(_ word: String) {
        useCounts[word, default: 0] += 1
    }

    func useCount(_ word: String) -> Int {
        return useCounts[word] ?? 0
    }
}
