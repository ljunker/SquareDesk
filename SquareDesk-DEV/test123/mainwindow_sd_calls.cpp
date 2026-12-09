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

// MainWindow, SD tab: translating calls -- between what the user types and what sd
//   understands, abbreviations, and which level a call belongs to.

// Disable warning, see: https://github.com/llvm/llvm-project/issues/48757
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Welaborated-enum-base"
#include "mainwindow.h"
#pragma clang diagnostic pop

#include "ui_mainwindow.h"
#include "utility.h"
#include <QCoreApplication>
#include "danceprograms.h"
#include "../sdlib/database.h"
#include <algorithm>  // for random_shuffle

#include "mainwindow_sd_internal.h"



// -----------------------------------------------------------------------------
QString MainWindow::translateCall(QString call) {
    // TODO: lots here
    return(call);
}

QString MainWindow::makeLevelString(const char *levelCalls[]) {
    static QRegularExpression regex_numberCommaName(QRegularExpression("^((\\s*\\d+)(\\.\\w+)?)\\,?\\s+(.*)$"));
    QString allCallsString = ";";

    // iterate over all the plus calls (NOTE: This list is NOT the one in the file, it's the internal one for now.)
    for (int i = 0; levelCalls[i]; ++i)
    {
        QString line = QString(levelCalls[i]); // the line that would be in the file
        QString number;
        QString name;
//        qDebug() << "theLine: " << line;

        QRegularExpressionMatch match = regex_numberCommaName.match(line);
        if (match.hasMatch())
        {
            QString prefix("");
            if (match.captured(2).length() < 2)
            {
                prefix = " ";
            }
            number = prefix + match.captured(1);
            name = match.captured(4);

            // remove parenthesized stuff and trim spaces
            static QRegularExpression textInParens1("\\(.*\\)", QRegularExpression::InvertedGreedinessOption);
            name = name.replace(textInParens1, "").trimmed().toLower();

//            qDebug() << number << name;

            allCallsString += (name + ";");
        }
    }

    return(allCallsString);
}

// comment IN this line if you want to show SD call coloring on the console
// #define DEBUGCALLCOLORS 1

QString MainWindow::translateCallToLevel(QString thePrettifiedCall) {

#ifdef DEBUGCALLCOLORS
    qDebug() << "translateCallToLevel: " << thePrettifiedCall;
#endif

    static QRegularExpression textInParens("\\(.*\\)");

    bool asCouples = false;
    if ((thePrettifiedCall.contains("as couples", Qt::CaseInsensitive))) {
        asCouples = true; // indicates A1
    }

    QString theCall = thePrettifiedCall.toLower().replace(textInParens, "").replace(who, "").simplified(); // lowecase, remove comments, remove WHO, consolidate whitespace

    // OK, sorry, but we CANNOT do this here, because the whole find_dance_program() function tells you the answer
    //  based on the current state of the SD engine, BEFORE the call is sent to SD.  It's designed for the "? completion"
    //  feature, and trying to look up something like "pass thru" will return "nope" if pass thru is not a valid
    //  call to ADD to the end of the current sequence.  Nice try, though.  Leaving this comment here for future spelunkers.
//    dance_level iDanceLevel = sdthread->find_dance_program(theCall); // use SD's leveler
//    QString strDanceLevel = sdLevelEnumsToStrings[iDanceLevel];      //  human-readable name for the level
//    qDebug() << "translateCallToLevel: " << theCall << strDanceLevel;

    QString allPlusCallsString = makeLevelString(danceprogram_plus);    // make big long string
    QString allA1CallsString   = makeLevelString(danceprogram_a1);      // make big long string
    QString allA2CallsString   = makeLevelString(danceprogram_a2);      // make big long string

    QString allC1CallsString = ";ah so;alter the wave;chase your neighbor;checkover;cross and turn;cross by;";
//    allC1CallsString += "";

    // TODO: not handled yet:
    // circle by (because that requires numbers, i.e. QRegularExpression

    // ***** TODO: only makeLevelString once at startup for each level
    // ***** TODO: make a C1 level string, AND stick it into a Dance Programs file

//    qDebug() << "******** CHECKING: " << theCall;
//    qDebug() << "AGAINST PLUS: " << allPlusCallsString;
//    qDebug() << "AGAINST A1: " << allA1CallsString;
//    qDebug() << "AGAINST A2: " << allA2CallsString;

    // must go from highest level to lowest!
    if (theCall.contains("alter") ||
        theCall.contains("block") ||
        theCall.contains("butterfly") ||
            theCall.contains("but ") ||  // NOTE: intentional space after "but"
            theCall.contains("cast back") ||
            theCall.contains("circle by") ||
            theCall.contains("concentric") ||
            (theCall.contains("counter rotate") && !theCall.contains("split counter rotate") && !theCall.contains("box counter rotate")) ||
            theCall.contains("cross chain") ||
            theCall.contains("cross extend") ||
            theCall.contains("cross roll") ||
            theCall.contains("cross your neighbor") ||
            theCall.contains("pass and roll your cross neighbor") ||
            (theCall.contains("chain thru") && !theCall.contains("spin chain") &&
             !theCall.contains("scoot chain") && !theCall.contains("diamond chain thru")
             && !theCall.contains("square chain thru")
             ) ||
            theCall.contains("dixie diamond") ||
            theCall.contains("dixie sashay") ||
            (theCall.contains("flip") && !theCall.contains("hourglass") && (!theCall.contains("diamond"))) ||
            theCall.contains("follow thru") ||
            theCall.contains("galaxy") ||
            theCall.contains("interlocked") ||
            theCall.contains("jaywalk") ||
            theCall.contains("jay walk") ||
            theCall.contains("linear action") ||
            theCall.contains("magic") ||
            theCall.contains("O ") || // NOTE: Intentional space after "O"
            theCall.contains("the axle") ||
            theCall.contains("percolate") ||
            theCall.contains("phantom") ||
            theCall.contains("press ahead") ||
            theCall.contains("2/3") ||
            theCall.contains("box recycle") ||
            theCall.contains("regroup") ||
            theCall.contains("relay the shadow") ||
            theCall.contains("relay the top") ||
            theCall.contains("reverse explode") ||
            theCall.contains("rotary spin") ||
            (theCall.contains("rotate")  && (!theCall.contains("counter rotate"))) ||
            theCall.contains("scatter") ||
            theCall.contains("little") ||
            theCall.contains("plenty") ||
            theCall.contains("ramble") ||
            theCall.contains("shakedown") ||
            theCall.contains("siamese") ||
            (theCall.contains("the windmill") && !theCall.contains("spin the windmill")) ||
            theCall.contains("square chain the top") ||
            theCall.contains("split dixie style to a wave") ||
            theCall.contains("square the bases") ||
            theCall.contains("squeeze") ||
            theCall.contains("step and flip") ||
            theCall.contains("step and fold") ||
            theCall.contains("stretch") ||
            theCall.contains("substitute") ||
            theCall.contains("swing and circle") ||
            theCall.contains("fractions") ||
            theCall.contains("switch the line") ||
            theCall.contains("t-bone") ||
            theCall.contains("back to a wave") ||
            theCall.contains("tally ho") ||
            theCall.contains("tandem") ||
            theCall.contains("3 by 2") ||
            theCall.contains("Track 0") ||
            theCall.contains("Track 1") ||
            theCall.contains("Track 3") ||
            theCall.contains("Track 4") ||
            theCall.contains("triangle") ||
            theCall.contains("triple box") ||
            theCall.contains("triple column") ||
            theCall.contains("triple wave") ||
            theCall.contains("twist") ||
            theCall.contains("vertical") ||
            (theCall.contains("to a wave") &&
             !theCall.contains("single circle") &&
             !theCall.contains("step to a") &&
             !theCall.contains("roll to a") &&
             !theCall.contains("dixie style to a wave")) ||
            (theCall.contains("weave") && !theCall.contains("the ring") && !theCall.contains("scoot and weave")) ||
            (theCall.contains("wheel and") && !theCall.contains("deal")) ||
            theCall.contains("wheel fan thru") ||
            theCall.contains("with the flow") ||
            theCall.contains("zing") ||
            allC1CallsString.contains(";" + theCall + ";")
            ) {
#ifdef DEBUGCALLCOLORS
       qDebug() << theCall << "is C1.";
#endif
        return("C1");
    } else if (theCall.contains("windmill") ||
               (allA2CallsString.contains(";" + theCall + ";") && (theCall != "recycle")) ||
               theCall.contains("in roll circulate") ||
               theCall.contains("out roll circulate") ||
               theCall.contains("scoot and weave") ||
               theCall.contains("counter rotate") ||
               theCall.contains("remake") ||
               theCall.startsWith("all 8") ||
               theCall.contains("motivate")                // takes care of "motivate, turn the star 1/4"
               ) {
#ifdef DEBUGCALLCOLORS
       qDebug() << theCall << "is A2.";
#endif
        return("A2");
    } else if (theCall.contains("any hand") ||
               asCouples || //  NOTE: "couples" in "as couples" is removed by the replace of who --> "", so this is special check for "as couples"
               theCall.contains("belles") ||
               theCall.contains("beaus") ||
               theCall.contains("shadow") ||
               theCall.contains("clover and") ||
               theCall.contains("cross clover") ||
               theCall.contains("and cross") ||
               theCall.contains("explode and") ||
               theCall.contains("6x2 acey") ||
               theCall.contains("split square thru") ||
               theCall.contains("reverse swap around") ||
               theCall.contains("transfer and") ||
               theCall.contains("1/4 in") ||
               theCall.contains("1/4 out") ||
               theCall.contains("chain reaction") ||    // takes care of "chain reaction, turn the star 1/2"
               theCall.contains("wheel thru") ||
               allA1CallsString.contains(";" + theCall + ";")) {
#ifdef DEBUGCALLCOLORS
       qDebug() << theCall << "is A1.";
#endif
        return("A1");
    } else if (theCall.contains("and roll") ||
               theCall.contains("and spread") ||
               theCall.contains("flip the diamond") ||
               theCall.contains("cut the diamond") ||
               allPlusCallsString.contains(";" + theCall + ";")) {
#ifdef DEBUGCALLCOLORS
       qDebug() << theCall << "is PLUS.";
#endif
        return("Plus");
    }
#ifdef DEBUGCALLCOLORS
       qDebug() << theCall << "is Mainstream or below.";
#endif

    return("Mainstream"); // else it's probably Basic or MS
}

// ---------------------------------------------------------------------------------------------------
// translates a user command to either 1 (if no comments) or 2 (if comments) strings
//   if 2, then first is user input line cleaned up, second is the call
QStringList MainWindow::UserInputToSDCommand(QString userInputString) {
//    qDebug() << "UserInputToSDCommand input: " << userInputString;

    QStringList outList;

    // STANDALONE COMMENTS ----------------
    // Example:
    // ( this is a standalone comment )
    // NOTE: This must be checked first, so it matches the whole line.

    static QRegularExpression standaloneComment("^[\\(\\{](.*)[\\)\\}]$"); // with capture of the standalone comment (not including the parens/curly braces)
    QRegularExpressionMatch matchSAC = standaloneComment.match(userInputString.trimmed()); // just get rid of spaces at start and end!

    if (matchSAC.hasMatch()) {
        QString theSAC  = matchSAC.captured(1).simplified(); // and trim whitespace

        outList << theSAC;        // standalone comment
        outList << "nothing";     // the call "nothing" is allowed by SD, and indicates a standalone comment

        return (outList);
    }

    // SUFFIX COMMENTS --------------------------
    // Example:
    // Square Thru ( this is a suffix comment )
    //
    // This will get translated to a prefix comment: "|this is a suffix comment|"

    static QRegularExpression suffixComment("([/a-zA-Z0-9\\s]+)\\s*[\\(\\{](.*)[\\)\\}]$"); // with capture of the comment (not including the parens/curly braces)
    // must not match single line comments
    QRegularExpressionMatch matchSC = suffixComment.match(userInputString);

    if (matchSC.hasMatch()) {
        QString theSC   = matchSC.captured(2).simplified(); // and trim whitespace
        QString theCall = matchSC.captured(1).simplified(); // and trim whitespace

        outList << QString("|" + theSC + "|"); // suffix comments are coded as prefix comments with vertical bars
        outList << theCall;   // the call with suffix comments removed

        return (outList);
    }

    // PREFIX COMMENTS --------------------------
    // Example:
    // ( this is a prefix comment ) Square Thru
    static QRegularExpression prefixComment("^[\\(\\{](.*)[\\)\\}][ ]*(.*)$"); // with capture of the comment (not including the parens/curly braces)
    QRegularExpressionMatch matchPC = prefixComment.match(userInputString);

    if (matchPC.hasMatch()) {
        QString thePC   = matchPC.captured(1).simplified(); // and trim whitespace
        QString theCall = matchPC.captured(2).simplified(); // and trim whitespace

        outList << thePC;   // prefix comments are sent to SD as normal prefix comments
        outList << theCall; // the call with prefix comments removed

        return (outList);
    }

    // TODO: prefix-suffix comment ---------------
    // Example:
    // ( prefix ) call ( suffix )
    // this could be encoded into a single prefix comment for SD, and restored on the other end

    // NO COMMENTS AT ALL ------------------------
    outList << userInputString;

    return (outList);
}

// translates an SD output string to a string to be presented to the user in the Current Sequence table
QString MainWindow::SDOutputToUserOutput(QString SDoutputString) {
//    qDebug() << "===============================";
//    qDebug() << "SDOutputToUserOutput input: " << SDoutputString;

    static QRegularExpression sdCommentAndCall("(.*)\\s*\\{(.*)\\}\\s+(.*)");  // capture the SD prefix comment and call
    // note: 3 cases
    //   1a. { comment } call
    //   1b. { comment } nothing <-- standalone comment!
    //   2. HEADS { comment } call
    //   3. call

    QString theWHO;
    QString theComment;
    QString theCall;

    QRegularExpressionMatch matchSDcomment = sdCommentAndCall.match(SDoutputString);
    if (matchSDcomment.hasMatch()) {
        theWHO     = matchSDcomment.captured(1);
        theComment = matchSDcomment.captured(2);
        theCall    = matchSDcomment.captured(3);
    } else {
        theWHO     = "";
        theComment = "";
        theCall    = SDoutputString;
    }

    QString finalUserVisibleResult;
    theCall    = upperCaseWHO(toCamelCase(theWHO + theCall)).simplified();

    if (theCall == "Nothing" && theComment != "") {
        // 1b. STANDALONE COMMENT
        finalUserVisibleResult = "(" + theComment.simplified() + ")";
    } else if (theComment.contains("|")) {
        // 1a. SUFFIX COMMENT
        theComment = theComment.replace("|","").simplified(); // replace all
        finalUserVisibleResult = theCall + " (" + theComment + ")";
    } else if (theComment != "") {
        // 1a. PREFIX COMMENT
        finalUserVisibleResult = "(" + theComment.simplified() + ") " + theCall;
    } else {
        // 3. NO COMMENT AT ALL
        finalUserVisibleResult = theCall;
    }

//    qDebug() << "SDOutputToUserOutput output:" << finalUserVisibleResult;
    return finalUserVisibleResult;
}

void MainWindow::sdtest() {
#ifdef NEWCOMMENTS
//    QStringList list1 = {"Square Thru 4",
//                         "( prefix comment ) Square Thru 4",
//                         "Square  ( infix comment ) Thru 4",
//                         "Square Thru 4 ( suffix comment )",
//                         "( comment1 ) Square ( comment 2 ) Thru (comment 3) 4 ( comment 4)",
//                         "Swing Thru"};
//    UserInputToSDCommand(list1);
//    qDebug() << "-------------";
//    UserInputToSDCommand(QStringList("HEADS Square Thru 4"));
//    UserInputToSDCommand(QStringList("( prefix comment ) HEADS Square Thru 4"));
//    UserInputToSDCommand(QStringList("HEADS Square  ( infix comment ) Thru 4"));
//    UserInputToSDCommand(QStringList("HEADS Square Thru 4 ( suffix comment )"));
//    UserInputToSDCommand(QStringList("( comment1 ) Square ( comment 2 ) Thru (comment 3) 4 ( comment 4)"));
//    qDebug() << "-------------";
//    UserInputToSDCommand(QStringList("HEADS Square Thru 4"), true);
//    UserInputToSDCommand(QStringList("( prefix comment ) HEADS Square Thru 4"), true);
//    UserInputToSDCommand(QStringList("HEADS Square  ( infix comment ) Thru 4"), true);
//    UserInputToSDCommand(QStringList("HEADS Square Thru 4 ( suffix comment )"), true);
//    UserInputToSDCommand(QStringList("( comment1 ) Square ( comment 2 ) Thru (comment 3) 4 ( comment 4)"), true);
//    QStringList list2 = {
//                         "( comment1 ) HEADS Square ( comment 2 ) Thru (comment 3) 4 ( comment 4)",
//                         "Heads Square Thru 4",
//                         "( prefix comment ) Square Thru 4",
//                         "heads Square  ( infix comment ) Thru 4",
//                         "Sides Square Thru 4 ( suffix comment )",
//                         "Sides Swing Thru"};
//    UserInputToSDCommand(list2, true);
//    qDebug() << "-------------";
//    SDOutputToUserOutput(QStringList("square thru 4"));
//    SDOutputToUserOutput(QStringList("{ ( comment1 ) heads Square ( comment 2 ) Thru (comment 3) 4 ( comment 4) } heads square thru 4"));
//    SDOutputToUserOutput(QStringList("heads square thru 4"));
//    SDOutputToUserOutput(QStringList("{ ( comment1 ) sides Square ( comment 2 ) Thru (comment 3) 4 ( comment 4) } heads square thru 4"));
//    QStringList list3 = {
//                         "{( comment1 ) HEADS Square ( comment 2 ) Thru (comment 3) 4 ( comment 4)} heads square thru 4",
//                         "Heads Square Thru 4",
//                         "{( prefix comment ) Square Thru 4} square thru 4",
//                         "{heads Square  ( infix comment ) Thru 4} heads square thru 4",
//                         "{Sides Square Thru 4 ( suffix comment )} sides square thru 4",
//                         "Sides Swing Thru"};
//    SDOutputToUserOutput(list3);
#endif
}

void MainWindow::readAbbreviations() {
    // reads the abbrevs.txt file into a struct called abbreviations
    // if there isn't one, a default one is copied in

    abbrevs.clear();

//    qDebug() << "reading abbrevs.txt file...";

    QString fileName(musicRootPath + "/sd/abbrevs.txt");  // user-editable file in the SD directory
    QFile file(fileName);

    bool fileExists = QFileInfo::exists(fileName);

    if (!fileExists) {
//        qDebug() << "***** readAbbreviations: abbrevs.txt file not found, so making one";
        QString source = QCoreApplication::applicationDirPath() + "/../Resources/abbrevs.txt"; // default abbreviations file location
        QString destination = musicRootPath + "/sd/abbrevs.txt";
        QFile::copy(source, destination);
//        qDebug() << "***** file copied from: " << source << " to: " << destination;
    }

    if ( file.open(QIODevice::ReadOnly) )
    {
        QTextStream in(&file);

        while(!in.atEnd()) {
            QString line = in.readLine();

            static QRegularExpression commentDelimiter("^\\s*#");
            if (!line.contains(commentDelimiter)) {
                // if it's NOT a comment...
                static QRegularExpression whitespace("\\s+");
                QStringList list = line.split(whitespace);  // tokenize it

                if (list.count() >= 2) { // ignore malformed lines
                        QString abbrev = list[0];                             // first item is the key
                        QString call   = list.last(list.count()-1).join(" "); // last N items concatenated is the value
                        abbrevs[abbrev] = call.toLower();  // add to the table (lower case it first to make it case insensitive
                }
            } else {
//                qDebug() << "Skipping comment: " << line;
            }
        }
        file.close();  // close the file when done reading
    } else {
        qDebug() << "ERROR: COULD NOT OPEN ABBREVS.TXT, EVEN AFTER COPY.";
    }
//    qDebug() << "abbrevs: " << abbrevs;
//    qDebug() << "DONE reading abbreviations.";
}

QString MainWindow::expandAbbreviations(QString s) {
    // expands a string based on the current abbreviations table

//    qDebug() << "expandAbbreviations: " << s;

    static QRegularExpression whitespace("\\s+");
    QStringList tokens = s.replace("[", " [ ").replace("]", " ] ").split(whitespace); // Note special handling for brackets
    QStringList result;
    for (const auto &token : tokens) {
        if (abbrevs.contains(token)) {
            result << abbrevs[token]; // if a match is found, replace token with replacement string
        } else {
            result << token;          // if no match is found, just use the token itself, no replacement
        }
    }

    QString r = result.join(" ").replace(" [ ", " [").replace(" ] ", "] ").simplified();
//    qDebug() << "FINAL RESULT: " << r;

    return(r);
}


QString toCamelCase(const QString& s)
{
    QString s2 = s;
    s2.replace("[", "[ ");
    QStringList parts = s2.split(' ', Qt::SkipEmptyParts);
    for (int i = 0; i < parts.size(); ++i)
        parts[i].replace(0, 1, parts[i][0].toUpper());
    QString s3 = parts.join(" ");
    s3.replace("[ ", "[");  // handle the "explode and [right and left thru]" case
    return s3;
}

QRegularExpression who("(Center Box |Center Lady |That Boy |That Girl |Those Girls |Those Boys |Points |On Each Side |Center Line Of 4 |New Outsides |Each Wave |Outside Boys |Lines Of 3 Boys |Side Boys |Side Ladies |Out-Facing Girls |Line Of 8 |Line Of 3 |Lead Boy |Lead Girl |Lead Boys |Just The Boys |Heads In Your Box |Sides In Your Box |All Four Ladies |Four Ladies |Four Girls |Four Boys |Center Girls |Center Four |All 8 |Both |Side Position |Same Girl |Couples 1 and 2 |Head Men and Corner |Outer 4 |Outer 6 |Couples |New Couples 1 and 3 |New Couples 1 and 4 |Couples 1 & 2 |Ladies |Head Man |Head Men |Lead Couple |Men |Those Who Can |New Ends |End Ladies |Other Ladies |Lines Of 3 |Waves Of 3 |All 4 Girls |All 4 Ladies |Each Side Boys |Those Boys |Each Side Centers |Center 4 |Center 6 |Center Boys |Center Couples |Center Diamond |Center Boy |Center Girl |Center Wave |Center Line |All Eight |Other Boy |Other Girl |Centers Only |Ends Only |Outside Boy |All The Boys |All The Girls |Centers |Ends |All 8 |Boys Only |Girls Only |Boys |Girls |Heads |Sides |All |New Centers |Wave Of 6 |Others |Outsides |Leaders |Side Boy |4 Girls |4 Ladies |Very Center Boy |Very Center Boys |Very End Boys |Very Centers |Very Center Girls |Those Facing |Those Boys |Head Position |Head Boys |Head Ladies |End Boy |End Girl |Everybody |Each Side |4 Boys |4 Girls |Same 4 )",
                              QRegularExpression::CaseInsensitiveOption);

QString MainWindow::upperCaseWHO(QString call) {
    QString call1 = call;

    // from Mike's process_V1.5.R
    // ALL CAPS the who of each line (the following explicitly defined terms, at the beginning of a line)
    // This matches up with what Mike is doing for Ceder cards.
    QRegularExpressionMatch match = who.match(call1);
    if (match.hasMatch()) {
        QString matched = match.captured(0);
        call1.replace(match.capturedStart(), match.capturedLength(), matched.toUpper());  // replace the match with the toUpper of the match
    }
    return (call1);
}

QString MainWindow::prettify(QString call) {
    return(SDOutputToUserOutput(call));
}
