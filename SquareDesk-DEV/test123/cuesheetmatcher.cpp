/****************************************************************************
**
** Copyright (C) 2016-2026 Mike Pogue, Dan Lyke
** Contact: mpogue @ zenstarstudio.com
**
** This file is part of the SquareDesk application.
**
** $SQUAREDESK_BEGIN_LICENSE$
**
** Commercial License Usage
** For commercial licensing terms and conditions, contact the authors via the
** email address above.
**
** GNU General Public License Usage
** This file may be used under the terms of the GNU
** General Public License version 2.0 or (at your option) the GNU General
** Public license version 3 or any later version approved by the KDE Free
** Qt Foundation. The licenses are as published by the Free Software
** Foundation and appear in the file LICENSE.GPL2 and LICENSE.GPL3
** included in the packaging of this file.
**
** $SQUAREDESK_END_LICENSE$
**
****************************************************************************/

#include "cuesheetmatcher.h"

#include <QRegularExpression>
#include <QVector>

// The scoring was moved here out of MainWindow::MP3FilenameVsCuesheetnameScore(), so that it can
//   be unit tested (tests/tst_cuesheetmatcher) without the main window.

// ---------------------------------------------------------------------------------------------
// The steps of MP3FilenameVsCuesheetnameScore().
//
// Every QRegularExpression in these is static const: the score is computed millions of
//   times (once per song x cuesheet pair) when building the Levels column and the ?call
//   search index, and rebuilding 7 regexes per call made it 2.7x slower, with identical
//   results (Issue #1598). Static locals are initialized thread-safely, and const matching
//   is safe to do from several threads at once, which buildCuesheetSearchIndex() relies on.

// Helper function to calculate Levenshtein distance
static int levenshteinDistance(const QString &s1, const QString &s2)
{
    const int len1 = s1.size();
    const int len2 = s2.size();

    QVector<QVector<int>> d(len1 + 1, QVector<int>(len2 + 1));

    for (int i = 0; i <= len1; i++)
        d[i][0] = i;

    for (int j = 0; j <= len2; j++)
        d[0][j] = j;

    for (int i = 1; i <= len1; i++) {
        for (int j = 1; j <= len2; j++) {
            int cost = (s1[i - 1].toLower() == s2[j - 1].toLower()) ? 0 : 1;

            d[i][j] = qMin(qMin(
                               d[i - 1][j] + 1, // deletion
                               d[i][j - 1] + 1), // insertion
                           d[i - 1][j - 1] + cost // substitution
            );

            // Check for transposition (adjacent character swap)
            if (i > 1 && j > 1 &&
                s1[i - 1].toLower() == s2[j - 2].toLower() &&
                s1[i - 2].toLower() == s2[j - 1].toLower()) {
                d[i][j] = qMin(d[i][j], d[i - 2][j - 2] + cost);
            }
        }
    }
    return d[len1][len2];
}

static bool containsDigit(const QString &w)
{
    for (const QChar c : w) {
        if (c.isDigit())
            return true;
    }
    return false;
}

// A word with a digit in it, normalized for comparing label numbers (issue #16):
//   - a trailing letter suffix is dropped: "103B" (B side, flip version) -> "103", "RR103B" -> "RR103"
//   - leading zeros of a bare number are dropped: "0103" -> "103"
static QString normalizedNumberWord(const QString &w)
{
    qsizetype end = w.size();
    while (end > 0 && w[end - 1].isLetter())
        end--;
    QString result = w.left(end).toLower();
    bool allDigits = !result.isEmpty();
    for (const QChar c : std::as_const(result)) {
        if (!c.isDigit()) {
            allDigits = false;
            break;
        }
    }
    if (allDigits) {
        qsizetype zeros = 0;
        while (zeros < result.size() - 1 && result[zeros] == '0')
            zeros++;
        result.remove(0, zeros);
    }
    return result;
}

// Helper function to check if words are "fuzzy equal"
static bool fuzzyWordEqual(const QString &w1, const QString &w2)
{
    // First check exact match
    if (w1.compare(w2, Qt::CaseInsensitive) == 0)
        return true;

    // Label numbers are not words: one changed digit makes another release ("103" vs "104",
    //   "103" vs "1031"), while a letter suffix does not ("103B" is the B side of "103").
    if (containsDigit(w1) || containsDigit(w2))
        return normalizedNumberWord(w1) == normalizedNumberWord(w2);

    // Different length check (one character added/removed)
    int lenDiff = w1.length() - w2.length();
    if (qAbs(lenDiff) > 1)
        return false;

    // Check for transposed letters
    if (w1.length() == w2.length() && w1.length() >= 2) {
        for (int i = 0; i < w1.length() - 1; i++) {
            QString transposed = w1;
            // Swap adjacent characters
            QChar temp = transposed[i];
            transposed[i] = transposed[i + 1];
            transposed[i + 1] = temp;

            if (transposed.compare(w2, Qt::CaseInsensitive) == 0)
                return true;
        }
    }

    // Calculate Levenshtein distance
    int distance = levenshteinDistance(w1, w2);

    // Allow 1 edit (character changed, added, or removed)
    return distance <= 1;
}

// Helper function to check if two labels are "fuzzy equal", using the labelName <-> labelID map
static bool labelWordEqual(const QMultiMap<QString, QString> &labelName2labelID, const QString &w1, const QString &w2)
{
    // check it both ways
    // qDebug() << "labelWordEqual" << w1 << w2;
    // qDebug() << "labelName2labelID" << labelName2labelID;

    if (w1 == w2) {
        return (true); // if both are two-word label names, they DO match
    }

    // way 1:
    QStringList sl1 = labelName2labelID.values(w1.toLower());
    if (sl1.contains(w2.toLower())) {
        // example:  "RR" in w1 matches either "Rhythm" or "Rhythm Records" in w2
        return true;
    }
    // way 2:
    QStringList sl2 = labelName2labelID.values(w2.toLower());
    if (sl2.contains(w1.toLower())) {
        // example:  "RR" in w2 matches either "Rhythm" or "Rhythm Records" in w1
        return true;
    }
    return false;
}

// Function to filter words that are 1-2 characters long
static QStringList filterShortWords(const QStringList &words)
{
    QStringList filtered;
    for (const QString &word : words) {
        if (word.length() > 2) {
            filtered.append(word);
        }
    }
    return filtered;
}

// Remove text in parentheses
static QString removeParentheses(QString str)
{
    static const QRegularExpression regex("\\([^()]*\\)");
    QRegularExpressionMatch match;
    while ((match = regex.match(str)).hasMatch()) {
        str.remove(match.capturedStart(), match.capturedLength());
    }
    return str;
}

// Step 1: Preprocess both filenames
static void preprocessNamesForScore(const QString &fn, const QString &cn, QString &mp3Name, QString &cuesheetName,
                                    QStringList *debugOut)
{
    // Remove text in parentheses
    mp3Name = removeParentheses(fn);
    cuesheetName = removeParentheses(cn);

    if (debugOut != nullptr) {
        debugOut->append("Step 1: Preprocessing - Remove parentheses");
        debugOut->append(QString("  MP3:      '%1' -> '%2'").arg(fn, mp3Name));
        debugOut->append(QString("  Cuesheet: '%1' -> '%2'").arg(cn, cuesheetName));
    }

    // Step 1b. Trim and simplify (collapse multiple spaces)
    mp3Name = mp3Name.simplified();
    cuesheetName = cuesheetName.simplified();

    if (debugOut != nullptr) {
        debugOut->append("");
        debugOut->append("After simplifying whitespace:");
        debugOut->append(QString("  MP3:      '%1'").arg(mp3Name));
        debugOut->append(QString("  Cuesheet: '%1'").arg(cuesheetName));
    }

    // Step 1c. I like to use cuesheet filenames like "Blue.2.html"
    //   this removes the .2 part, for matching purposes
    QString beforeDotRemoval = cuesheetName;
    static const QRegularExpression dotNumAtEnd("\\.[0-9]?$");
    cuesheetName.replace(dotNumAtEnd, ""); // THIS IS NOT WORKING HERE

    if (debugOut != nullptr && beforeDotRemoval != cuesheetName) {
        debugOut->append(QString("After removing dot-number: '%1' -> '%2'").arg(beforeDotRemoval, cuesheetName));
    }

    // Step 1d. Special processing for New Beat's use of double dashes.
    //   e.g. "Only You - NB-303"
    QString beforeNewBeatProcessing = cuesheetName;
    static const QRegularExpression NewBeatAndNumber("NB-([0-9]?)");

    // do cuesheet
    cuesheetName.replace(NewBeatAndNumber, "NB \\1");

    if (debugOut != nullptr && beforeNewBeatProcessing != cuesheetName) {
        debugOut->append(QString("Cuesheet after New Beat processing: '%1' -> '%2'").arg(beforeNewBeatProcessing, cuesheetName));
    }

    // do mp3 filename
    beforeNewBeatProcessing = mp3Name;
    mp3Name.replace(NewBeatAndNumber, "NB \\1");

    if (debugOut != nullptr && beforeNewBeatProcessing != mp3Name) {
        debugOut->append(QString("Audio filename after New Beat processing: '%1' -> '%2'").arg(beforeNewBeatProcessing, mp3Name));
    }

    // Step 1e. A dash between label and number, e.g. "RR-103B - Rocky Top" (issue #16)
    static const QRegularExpression labelDashNumber("\\b([A-Za-z]{1,10})-([0-9])");
    for (QString *name : {&cuesheetName, &mp3Name}) {
        QString before = *name;
        name->replace(labelDashNumber, "\\1 \\2");
        if (debugOut != nullptr && before != *name) {
            debugOut->append(QString("After label-dash-number processing: '%1' -> '%2'").arg(before, *name));
        }
    }
}

// Steps 3 and 4: 95 if the cuesheet name contains all the words of the audio filename in
//   order, 90 if it is the other way around, 0 otherwise
static int wordContainmentScore(const QString &mp3Name, const QString &cuesheetName, QStringList *debugOut)
{
    static const QRegularExpression wsRegex("\\s+");

    if (debugOut != nullptr) {
        debugOut->append("");
        debugOut->append("Step 3: Split filenames into words and filter");
    }

    // Step 3: Split filenames into words for comparison and filter short words
    QStringList mp3AllWords = mp3Name.split(wsRegex);
    QStringList cuesheetAllWords = cuesheetName.split(wsRegex);

    QStringList mp3Words = filterShortWords(mp3AllWords);
    QStringList cuesheetWords = filterShortWords(cuesheetAllWords);

    if (debugOut != nullptr) {
        debugOut->append(QString("  MP3 all words: [%1]").arg(mp3AllWords.join(", ")));
        debugOut->append(QString("  MP3 filtered words (>2 chars): [%1]").arg(mp3Words.join(", ")));
        debugOut->append(QString("  Cuesheet all words: [%1]").arg(cuesheetAllWords.join(", ")));
        debugOut->append(QString("  Cuesheet filtered words (>2 chars): [%1]").arg(cuesheetWords.join(", ")));
    }

    // If filtering removed all words, use the original lists
    if (mp3Words.isEmpty() && !mp3AllWords.isEmpty()) {
        mp3Words = mp3AllWords;
        if (debugOut != nullptr) {
            debugOut->append("  Using original MP3 words (filtering removed all)");
        }
    }
    if (cuesheetWords.isEmpty() && !cuesheetAllWords.isEmpty()) {
        cuesheetWords = cuesheetAllWords;
        if (debugOut != nullptr) {
            debugOut->append("  Using original cuesheet words (filtering removed all)");
        }
    }

    mp3Words.sort(Qt::CaseInsensitive);
    cuesheetWords.sort(Qt::CaseInsensitive);

    if (debugOut != nullptr) {
        debugOut->append("");
        debugOut->append("Step 4: Check if cuesheet words contained in mp3 words or vise-versa (with FUZZY word matching)");
        debugOut->append(QString("  mp3Words:      [%1]").arg(mp3Words.join(";")));
        debugOut->append(QString("  cuesheetWords: [%1]").arg(cuesheetWords.join(";")));
    }

    // Step 4: Check if one contains all words of the other in same order (with fuzzy matching)
    bool mp3ContainsAllCuesheet = true;
    bool cuesheetContainsAllMp3 = true;
    int mp3Index = 0;
    int cuesheetIndex = 0;

    // Check if cuesheet contains all mp3 words in order
    while (mp3Index < mp3Words.size() && cuesheetIndex < cuesheetWords.size()) {
        if (fuzzyWordEqual(mp3Words[mp3Index], cuesheetWords[cuesheetIndex])) {
            mp3Index++;
            cuesheetIndex++;
        } else {
            cuesheetIndex++;
            cuesheetContainsAllMp3 = false;
        }
    }
    if (mp3Index < mp3Words.size()) {
        cuesheetContainsAllMp3 = false; // Didn't find all mp3 words
    }

    // Reset and check if mp3 contains all cuesheet words in order
    mp3Index = 0;
    cuesheetIndex = 0;
    while (cuesheetIndex < cuesheetWords.size() && mp3Index < mp3Words.size()) {
        if (fuzzyWordEqual(cuesheetWords[cuesheetIndex], mp3Words[mp3Index])) {
            cuesheetIndex++;
            mp3Index++;
        } else {
            mp3Index++;
            mp3ContainsAllCuesheet = false;
        }
    }
    if (cuesheetIndex < cuesheetWords.size()) {
        mp3ContainsAllCuesheet = false; // Didn't find all cuesheet words
    }

    if (cuesheetContainsAllMp3 && mp3Words.size() >= 2) {
        if (debugOut != nullptr) {
            debugOut->append(QString("✓ Cuesheet contains all %1 MP3 words in order -> SCORE: 95").arg(mp3Words.size()));
        }
        return 95;
    }
    if (mp3ContainsAllCuesheet && cuesheetWords.size() >= 2) {
        if (debugOut != nullptr) {
            debugOut->append(QString("✓ MP3 contains all %1 cuesheet words in order -> SCORE: 90").arg(cuesheetWords.size()));
        }
        return 90;
    }

    if (debugOut != nullptr) {
        debugOut->append("✗ No complete word containment pattern found");
    }
    return 0;
}

// Step 5: the label, label number, label extra and title of a (preprocessed) filename
namespace {
struct ParsedName {
    QString label;
    QString labelNum;
    QString labelExtra;
    QString title;
    bool reversed = false;
};
}

static ParsedName parseFilenameForScore(const QString &name, QStringList *debugOut)
{
    ParsedName result;

    // Try standard format: LABEL NUM[EXTRA] - TITLE
    static const QRegularExpression stdFormat("^([A-Za-z ]{1,20})\\s*([0-9]{1,5})([A-Za-z]{0,4})?\\s*-\\s*(.+)$",
                                              QRegularExpression::CaseInsensitiveOption);

    // Try reversed format: TITLE - LABEL NUM[EXTRA]
    static const QRegularExpression revFormat("^(.+)\\s*-\\s*([A-Za-z ]{1,20})\\s*([0-9]{1,5})([A-Za-z]{0,4})?$",
                                              QRegularExpression::CaseInsensitiveOption);

    QRegularExpressionMatch match = stdFormat.match(name);
    if (match.hasMatch()) {
        result.label = match.captured(1);
        result.labelNum = match.captured(2);
        result.labelExtra = match.captured(3);
        result.title = match.captured(4);
        result.reversed = false;
        // qDebug() << "NORMAL ORDER: " << name;
        if (debugOut != nullptr) {
            debugOut->append(QString("  '%1' appears to be NORMAL order.").arg(name));
        }
        return result;
    }

    match = revFormat.match(name);
    if (match.hasMatch()) {
        result.title = match.captured(1);
        result.label = match.captured(2);
        result.labelNum = match.captured(3);
        result.labelExtra = match.captured(4);
        result.reversed = true;
        // qDebug() << "REVERSED ORDER: " << name;
        if (debugOut != nullptr) {
            debugOut->append(QString("  '%1' appears to be REVERSED order.").arg(name));
        }
        return result;
    }

    // If no match, just consider the whole thing as title
    result.title = name;
    // qDebug() << "NEITHER ORDER: " << name;
    if (debugOut != nullptr) {
        debugOut->append(QString("  '%1': could not determine normal vs reversed order.").arg(name));
    }
    return result;
}

// Step 6: points for matching label + label number (36), and label extras (2)
static int labelMatchScore(const ParsedName &mp3Parsed, const ParsedName &cuesheetParsed,
                           const QMultiMap<QString, QString> &labelName2labelID, QStringList *debugOut)
{
    int score = 0;

    bool labelMatch = false;
    bool labelNumberMatch = false;

    // Check if labels match (use fuzzy matching)
    if (!mp3Parsed.label.isEmpty() && !cuesheetParsed.label.isEmpty()) {
        if (false && fuzzyWordEqual(mp3Parsed.label, cuesheetParsed.label)) {
            // disabled with false &&, because too many false positives, e.g. AEGO/EGO, RR/BR, etc.
            labelMatch = true;
            if (debugOut != nullptr) {
                debugOut->append("  ✓ Labels match (fuzzy)");
            }
        } else if (labelWordEqual(labelName2labelID, mp3Parsed.label, cuesheetParsed.label)) {
            labelMatch = true;
            if (debugOut != nullptr) {
                debugOut->append("  ✓ Labels match (labelName2labelID match)");
            }
        } else {
            if (debugOut != nullptr) {
                debugOut->append("  ✗ Labels don't match");
            }
        }
    } else if (debugOut != nullptr) {
        debugOut->append("  ✗ Labels don't match: one or both were empty");
    }

    // Check if label numbers match (ignore leading zeros)
    if (!mp3Parsed.labelNum.isEmpty() && !cuesheetParsed.labelNum.isEmpty()) {
        int mp3Num = mp3Parsed.labelNum.toInt();
        int cuesheetNum = cuesheetParsed.labelNum.toInt();
        if (mp3Num == cuesheetNum) {
            // score += 20;
            labelNumberMatch = true;
            if (debugOut != nullptr) {
                debugOut->append(QString("  ✓ Label numbers match (%1 == %2)").arg(mp3Num).arg(cuesheetNum));
            }
        } else if (debugOut != nullptr) {
            debugOut->append(QString("  ✗ Label numbers don't match (%1 != %2)").arg(mp3Num).arg(cuesheetNum));
        }
    } else if (debugOut != nullptr) {
        debugOut->append("  - No label numbers to compare");
    }

    if (labelMatch && labelNumberMatch) {
        score += 36;
        if (debugOut != nullptr) {
            debugOut->append("  → Adding 36 points for label+number match");
        }
    }

    // qDebug() << ">>> " << score;

    // Check if label extras match (use fuzzy matching)
    if (!mp3Parsed.labelExtra.isEmpty() && !cuesheetParsed.labelExtra.isEmpty() &&
        fuzzyWordEqual(mp3Parsed.labelExtra, cuesheetParsed.labelExtra)) {
        if (debugOut != nullptr) {
            debugOut->append("  → Adding 2 points for label extras match");
        }
        score += 2;
    }

    return score;
}

// Step 7: points (at most 54) for the longest run of matching words in the titles.
//   score is the running score so far, only used for the debug output.
static int titleMatchScore(const ParsedName &mp3Parsed, const ParsedName &cuesheetParsed, int score,
                           QStringList *debugOut)
{
    static const QRegularExpression wsRegex("\\s+");

    // Step 7: Calculate longest common sequence of words in title
    QStringList mp3TitleAllWords = mp3Parsed.title.split(wsRegex);
    QStringList cuesheetTitleAllWords = cuesheetParsed.title.split(wsRegex);

    // Filter short words
    QStringList mp3TitleWords = filterShortWords(mp3TitleAllWords);
    QStringList cuesheetTitleWords = filterShortWords(cuesheetTitleAllWords);

    // if (cuesheetParsed.title.contains("Blue")) {
    //     // qDebug() << "after filter:"  << cuesheetParsed.title << cuesheetTitleWords.join(".") << mp3TitleWords.join(".");
    // }

    // If filtering removed all words, use the original lists
    if (mp3TitleWords.isEmpty() && !mp3TitleAllWords.isEmpty()) {
        mp3TitleWords = mp3TitleAllWords;
    }
    if (cuesheetTitleWords.isEmpty() && !cuesheetTitleAllWords.isEmpty()) {
        cuesheetTitleWords = cuesheetTitleAllWords;
    }

    // Calculate longest common subsequence (LCS) of words with fuzzy matching
    QVector<QVector<int>> lcs(mp3TitleWords.size() + 1, QVector<int>(cuesheetTitleWords.size() + 1, 0));
    int maxLength = 0;

    for (int i = 1; i <= mp3TitleWords.size(); i++) {
        for (int j = 1; j <= cuesheetTitleWords.size(); j++) {
            if (fuzzyWordEqual(mp3TitleWords[i - 1], cuesheetTitleWords[j - 1])) {
                lcs[i][j] = lcs[i - 1][j - 1] + 1;
                maxLength = qMax(maxLength, lcs[i][j]);
            } else {
                lcs[i][j] = 0;
            }
        }
    }

    // Score based on the proportion of matching words in the title
    int titleWordMatchPercent = 0;
    int maxWordCount = qMax(mp3TitleWords.size(), cuesheetTitleWords.size());
    if (maxWordCount > 0) {
        titleWordMatchPercent = (maxLength * 100) / maxWordCount;
    }

    // if (cuesheetParsed.title.contains("Blue")) {
    //     qDebug() << "   maxLength:" << maxLength << cuesheetParsed.title << titleWordMatchPercent;
    // }

    // Scale the title match score to be at most 54 (so total can't exceed 89)
    int titleMatchScore = qMin(54, titleWordMatchPercent * 54 / 100);
    score += titleMatchScore;

    if (debugOut != nullptr) {
        debugOut->append("");
        debugOut->append("Step 7: Title word matching results");
        debugOut->append(QString("  mp3TitleWords:      [%1]").arg(mp3TitleWords.join(";")));
        debugOut->append(QString("  cuesheetTitleWords: [%1]").arg(cuesheetTitleWords.join(";")));
        debugOut->append(QString("  Title word match percentage: %1%").arg(titleWordMatchPercent));
        debugOut->append(QString("  Title match score: %1").arg(titleMatchScore));
        debugOut->append(QString("  Running score: %1").arg(score));
    }

    return titleMatchScore;
}

int cuesheetMatchScore(const QString &fn, const QString &cn, const QMultiMap<QString, QString> &labelName2labelID,
                       QStringList *debugOut)
{
    // qDebug() << fn << cn;  // fn and cn are basenames only, e.g. "ESP 1041 - All Of Me" and "RIV 426 - Lion Sleeps Tonight MS"
    if (debugOut != nullptr) {
        debugOut->append("=== MP3 FILENAME vs CUESHEET NAME SCORING DEBUG ===");
        debugOut->append(QString("Song filename: %1").arg(fn));
        debugOut->append(QString("Cuesheet filename: %1").arg(cn));
        debugOut->append("");
        debugOut->append("--- Starting MP3 vs Cuesheet scoring analysis ---");
    }

    // Step 1: Preprocess both filenames
    QString mp3Name;
    QString cuesheetName;
    preprocessNamesForScore(fn, cn, mp3Name, cuesheetName, debugOut);

    // Step 2: Check for exact match after preprocessing
    if (debugOut != nullptr) {
        debugOut->append("");
        debugOut->append("Step 2: Check for exact match after preprocessing");
    }

    if (mp3Name.compare(cuesheetName, Qt::CaseInsensitive) == 0) {
        if (debugOut != nullptr) {
            debugOut->append("✓ EXACT MATCH after preprocessing -> SCORE: 100");
        }
        return 100;
    } else {
        if (debugOut != nullptr) {
            debugOut->append("✗ Not an exact match after preprocessing");
            debugOut->append(QString("  MP3:      '%1'").arg(mp3Name));
            debugOut->append(QString("  Cuesheet: '%1'").arg(cuesheetName));
        }
    }

    // Steps 3 and 4: one contains all the words of the other
    int containmentScore = wordContainmentScore(mp3Name, cuesheetName, debugOut);
    if (containmentScore > 0) {
        return containmentScore;
    }

    if (debugOut != nullptr) {
        debugOut->append("");
        debugOut->append("Step 5: Parse filenames to extract components");
    }

    // Step 5: Parse the filenames to extract components
    // Try to identify label, label number, label extra, and title
    auto mp3Parsed = parseFilenameForScore(mp3Name, debugOut);
    auto cuesheetParsed = parseFilenameForScore(cuesheetName, debugOut);

    mp3Parsed.label = mp3Parsed.label.simplified(); // simplify whitespace
    cuesheetParsed.label = cuesheetParsed.label.simplified(); // simplify whitespace

    if (debugOut != nullptr) {
        debugOut->append("");
        debugOut->append(QString("  MP3 parsed - Label: '%1', Number: '%2', Title: '%3'")
                             .arg(mp3Parsed.label, mp3Parsed.labelNum, mp3Parsed.title));
        debugOut->append(QString("  Cuesheet parsed - Label: '%1', Number: '%2', Title: '%3'")
                             .arg(cuesheetParsed.label, cuesheetParsed.labelNum, cuesheetParsed.title));
        debugOut->append("");
        debugOut->append("Step 6: Calculate score based on matching components");
    }

    // Step 6: Calculate score based on matching components
    int score = labelMatchScore(mp3Parsed, cuesheetParsed, labelName2labelID, debugOut);

    // Step 7: Calculate longest common sequence of words in title
    score += titleMatchScore(mp3Parsed, cuesheetParsed, score, debugOut);

    // Ensure score doesn't exceed 89 (reserving 90+ for special cases already handled)
    score = qMin(89, score);

    // If score is too low, consider it no match

    if (debugOut != nullptr) {
        debugOut->append("");
        debugOut->append(QString("=== FINAL SCORE: %1 ===").arg(score));
    }

    if (score <= 35) {
        if (debugOut != nullptr) {
            debugOut->append("");
            debugOut->append(QString("Final score %1 is too low (≤35) -> returning 0").arg(score));
        }
        return 0;
    }

    if (debugOut != nullptr) {
        debugOut->append("✓ MATCH (score > 35)");
    }

    return score;
}
