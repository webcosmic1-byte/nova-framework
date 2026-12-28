// ============================================================
//  nova::Diff — implementation
// ============================================================

#include <nova/Format/Diff.hpp>
#include <nova/Format/FormatError.hpp>

namespace nova {

namespace {

struct Hunk {
    std::size_t start = 0;              // base me 0-based start
    std::size_t count = 0;              // base me kitni lines replace hui
    std::vector<std::string> lines;     // nayi lines
};

// change list se hunks banao (consecutive non-equal changes = ek hunk)
std::vector<Hunk> toHunks(const std::vector<nova::Diff::Change>& changes)
{
    std::vector<Hunk> hunks;
    std::size_t i = 0;
    std::size_t oldPos = 0;   // is point tak base ki kitni lines consume hui
    while (i < changes.size()) {
        if (changes[i].op == nova::Diff::Op::Equal) {
            ++oldPos;
            ++i;
            continue;
        }
        Hunk hunk;
        // Insert change ka oldLine == 0 hota hai — base position oldPos se aata hai
        // (pehle insert-only hunk ka start 0 ho jata tha -> merge galat jagah daalta tha)
        hunk.start = oldPos;

        // is hunk me saari consecutive non-equal changes
        while (i < changes.size() && changes[i].op != nova::Diff::Op::Equal) {
            if (changes[i].op == nova::Diff::Op::Delete) { ++hunk.count; ++oldPos; }
            else hunk.lines.push_back(changes[i].line);
            ++i;
        }
        hunks.push_back(hunk);
    }
    return hunks;
}

} // namespace

std::vector<std::string> Diff::splitLines(std::string_view text)
{
    std::vector<std::string> lines;
    std::size_t start = 0;

    while (start < text.size()) {
        std::size_t end = text.find('\n', start);
        if (end == std::string_view::npos) {
            lines.push_back(std::string(text.substr(start)));
            break;
        }
        lines.push_back(std::string(text.substr(start, end - start)));
        start = end + 1;
    }
    return lines;
}

std::vector<Diff::Change> Diff::diff(const std::vector<std::string>& oldLines,
                                     const std::vector<std::string>& newLines)
{
    const std::size_t n = oldLines.size();
    const std::size_t m = newLines.size();

    // LCS table: lcs[i][j] = oldLines[i..] aur newLines[j..] ka LCS length
    std::vector<std::vector<std::size_t>> lcs(n + 1, std::vector<std::size_t>(m + 1, 0));

    for (std::size_t i = n; i-- > 0;) {
        for (std::size_t j = m; j-- > 0;) {
            if (oldLines[i] == newLines[j]) lcs[i][j] = lcs[i + 1][j + 1] + 1;
            else lcs[i][j] = (lcs[i + 1][j] >= lcs[i][j + 1]) ? lcs[i + 1][j] : lcs[i][j + 1];
        }
    }

    std::vector<Change> changes;
    std::size_t i = 0;
    std::size_t j = 0;

    while (i < n && j < m) {
        if (oldLines[i] == newLines[j]) {
            changes.push_back(Change{Op::Equal, oldLines[i], i + 1, j + 1});
            ++i;
            ++j;
        } else if (lcs[i + 1][j] >= lcs[i][j + 1]) {
            changes.push_back(Change{Op::Delete, oldLines[i], i + 1, 0});
            ++i;
        } else {
            changes.push_back(Change{Op::Insert, newLines[j], 0, j + 1});
            ++j;
        }
    }
    while (i < n) {
        changes.push_back(Change{Op::Delete, oldLines[i], i + 1, 0});
        ++i;
    }
    while (j < m) {
        changes.push_back(Change{Op::Insert, newLines[j], 0, j + 1});
        ++j;
    }
    return changes;
}

std::vector<Diff::Change> Diff::diff(std::string_view oldText, std::string_view newText)
{
    return diff(splitLines(oldText), splitLines(newText));
}

std::string Diff::unified(std::string_view oldText, std::string_view newText, const std::string& oldName,
                          const std::string& newName, int context)
{
    const std::vector<std::string> oldLines = splitLines(oldText);
    const std::vector<std::string> newLines = splitLines(newText);
    const std::vector<Change> changes = diff(oldLines, newLines);

    std::string out;
    out += "--- " + oldName + "\n";
    out += "+++ " + newName + "\n";

    // hunks banao: non-equal changes ke around context lines
    std::size_t i = 0;
    while (i < changes.size()) {
        if (changes[i].op == Op::Equal) {
            ++i;
            continue;
        }

        std::size_t hunkStart = i;
        // context pehle
        int back = 0;
        while (hunkStart > 0 && changes[hunkStart - 1].op == Op::Equal && back < context) {
            --hunkStart;
            ++back;
        }

        std::size_t hunkEnd = i;
        int forwardContext = 0;
        std::size_t scan = i;
        while (scan < changes.size()) {
            if (changes[scan].op != Op::Equal) {
                hunkEnd = scan + 1;
                forwardContext = 0;
            } else {
                ++forwardContext;
                if (forwardContext > context) break;
            }
            ++scan;
        }
        hunkEnd += static_cast<std::size_t>(forwardContext > context ? context : forwardContext);
        if (hunkEnd > changes.size()) hunkEnd = changes.size();
        // hunkEnd tak ke Equal lines context me hi aati hain
        while (hunkEnd > hunkStart && changes[hunkEnd - 1].op == Op::Equal &&
               hunkEnd < changes.size() && changes[hunkEnd].op == Op::Equal) {
            --hunkEnd;
        }

        // counts
        std::size_t oldStart = 0;
        std::size_t newStart = 0;
        std::size_t oldCount = 0;
        std::size_t newCount = 0;
        bool oldSet = false;
        bool newSet = false;

        for (std::size_t k = hunkStart; k < hunkEnd; ++k) {
            const Change& c = changes[k];
            if (c.op != Op::Insert) {
                if (!oldSet) { oldStart = c.oldLine; oldSet = true; }
                ++oldCount;
            }
            if (c.op != Op::Delete) {
                if (!newSet) { newStart = c.newLine; newSet = true; }
                ++newCount;
            }
        }
        if (!oldSet) oldStart = (hunkStart > 0) ? changes[hunkStart - 1].oldLine + 1 : 1;
        if (!newSet) newStart = (hunkStart > 0) ? changes[hunkStart - 1].newLine + 1 : 1;

        out += "@@ -" + std::to_string(oldStart) + "," + std::to_string(oldCount) + " +" +
               std::to_string(newStart) + "," + std::to_string(newCount) + " @@\n";

        for (std::size_t k = hunkStart; k < hunkEnd; ++k) {
            const Change& c = changes[k];
            if (c.op == Op::Equal) out += " " + c.line + "\n";
            else if (c.op == Op::Delete) out += "-" + c.line + "\n";
            else out += "+" + c.line + "\n";
        }

        i = hunkEnd;
    }

    return out;
}

std::string Diff::apply(std::string_view original, std::string_view patch)
{
    const std::vector<std::string> source = splitLines(original);
    const std::vector<std::string> patchLines = splitLines(patch);

    std::string out;
    std::size_t sourceIndex = 0;   // 0-based
    std::size_t i = 0;

    // header lines skip: --- / +++
    while (i < patchLines.size() && (patchLines[i].rfind("---", 0) == 0 || patchLines[i].rfind("+++", 0) == 0)) ++i;

    while (i < patchLines.size()) {
        const std::string& line = patchLines[i];

        if (line.rfind("@@", 0) != 0) {
            ++i;
            continue;
        }

        // "@@ -start,count +start,count @@"
        const std::size_t minus = line.find('-');
        const std::size_t plus = line.find('+');
        if (minus == std::string::npos || plus == std::string::npos) throw FormatError("Diff::apply: galat hunk header");
        const std::size_t comma = line.find(',', minus);
        std::size_t oldStart = 1;
        try {
            oldStart = static_cast<std::size_t>(std::stoll(line.substr(minus + 1, comma == std::string::npos ? std::string::npos : comma - minus - 1)));
        } catch (...) {
            throw FormatError("Diff::apply: galat hunk header");
        }
        ++i;

        // hunk se pehle ki lines copy karo
        const std::size_t hunkStartIndex = oldStart == 0 ? 0 : oldStart - 1;
        while (sourceIndex < hunkStartIndex && sourceIndex < source.size()) {
            out += source[sourceIndex++] + "\n";
        }

        // hunk lines
        while (i < patchLines.size() && patchLines[i].rfind("@@", 0) != 0) {
            const std::string& hunkLine = patchLines[i];
            if (hunkLine.empty()) { ++i; continue; }
            const char prefix = hunkLine[0];
            const std::string content = hunkLine.substr(1);

            if (prefix == ' ') {
                if (sourceIndex < source.size()) out += source[sourceIndex++] + "\n";
            } else if (prefix == '-') {
                ++sourceIndex;
            } else if (prefix == '+') {
                out += content + "\n";
            }
            ++i;
        }
    }

    while (sourceIndex < source.size()) out += source[sourceIndex++] + "\n";
    return out;
}

std::string Diff::merge(std::string_view base, std::string_view ours, std::string_view theirs, bool* conflict)
{
    if (conflict != nullptr) *conflict = false;
    if (ours == theirs) return std::string(ours);
    if (ours == base) return std::string(theirs);
    if (theirs == base) return std::string(ours);

    const std::vector<std::string> baseLines = splitLines(base);
    const std::vector<Hunk> ourHunks = toHunks(diff(baseLines, splitLines(ours)));
    const std::vector<Hunk> theirHunks = toHunks(diff(baseLines, splitLines(theirs)));

    const std::size_t kNone = static_cast<std::size_t>(-1);
    std::string out;
    std::size_t pos = 0;     // base line index
    std::size_t a = 0;       // ours hunks index
    std::size_t b = 0;       // theirs hunks index

    // ek region [regionStart, regionEnd) me ek taraf ke saare hunks lagao
    auto buildRegion = [&](const std::vector<const Hunk*>& hs, std::size_t regionStart, std::size_t regionEnd) {
        std::string r;
        std::size_t p = regionStart;
        for (const Hunk* h : hs) {
            while (p < h->start) r += baseLines[p++] + "\n";
            for (const auto& l : h->lines) r += l + "\n";
            p = h->start + h->count;
        }
        while (p < regionEnd) r += baseLines[p++] + "\n";
        return r;
    };

    while (pos < baseLines.size() || a < ourHunks.size() || b < theirHunks.size()) {
        const std::size_t nextA = (a < ourHunks.size()) ? ourHunks[a].start : kNone;
        const std::size_t nextB = (b < theirHunks.size()) ? theirHunks[b].start : kNone;
        const std::size_t next = (nextA < nextB) ? nextA : nextB;

        if (next == kNone) {
            if (pos < baseLines.size()) { out += baseLines[pos++] + "\n"; continue; }
            break;
        }
        // hunk se pehle ki unchanged base lines
        while (pos < next && pos < baseLines.size()) out += baseLines[pos++] + "\n";
        if (pos < next) pos = next;   // (next base ke baad kabhi nahi hota)

        // is region me dono taraf ke touch/overlap karte hunks jama karo
        const std::size_t regionStart = pos;
        std::size_t regionEnd = regionStart;
        std::vector<const Hunk*> as;
        std::vector<const Hunk*> bs;
        bool grew = true;
        while (grew) {
            grew = false;
            while (a < ourHunks.size() && ourHunks[a].start <= regionEnd) {
                if (ourHunks[a].start + ourHunks[a].count > regionEnd) regionEnd = ourHunks[a].start + ourHunks[a].count;
                as.push_back(&ourHunks[a]);
                ++a;
                grew = true;
            }
            while (b < theirHunks.size() && theirHunks[b].start <= regionEnd) {
                if (theirHunks[b].start + theirHunks[b].count > regionEnd) regionEnd = theirHunks[b].start + theirHunks[b].count;
                bs.push_back(&theirHunks[b]);
                ++b;
                grew = true;
            }
        }

        const std::string ourText = buildRegion(as, regionStart, regionEnd);
        const std::string theirText = buildRegion(bs, regionStart, regionEnd);

        if (as.empty()) {
            out += theirText;
        } else if (bs.empty() || ourText == theirText) {
            out += ourText;
        } else {
            if (conflict != nullptr) *conflict = true;
            out += "<<<<<<< ours\n" + ourText + "=======\n" + theirText + ">>>>>>> theirs\n";
        }
        pos = regionEnd;
    }

    return out;
}

} // namespace nova
