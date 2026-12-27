#include "look.h"

#include <QImageReader>
#include <QRegularExpression>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextDocument>
#include <QTextFrame>
#include <QTextList>
#include <QTextTable>

namespace notes {

using Re = QRegularExpression;

Look::Look(QObject *parent) : QSyntaxHighlighter(parent) { connect(this, &Look::changed, this, &QSyntaxHighlighter::rehighlight, Qt::QueuedConnection); }

void Look::highlightBlock(const QString &text) {
    QTextCharFormat faint, code;
    faint.setForeground(m_faint);
    code.setForeground(m_code);
    code.setBackground(m_under);
    code.setFontFamilies({m_mono});

    // ``` to ```
    const bool fence = text.trimmed().startsWith("```"), in = previousBlockState() == 1;
    setCurrentBlockState(fence ? !in : in);
    if (fence || in) { setFormat(0, int(text.size()), code); if (fence) setFormat(0, int(text.size()), faint); return; }

    const auto each = [&](const Re &re, auto &&f) { for (auto i = re.globalMatch(text); i.hasNext();) f(i.next()); };
    const auto mix = [&](int from, int n, const std::function<void(QTextCharFormat &)> &f) { for (int i = from; i < from + n; ++i) { QTextCharFormat c = format(i); f(c); setFormat(i, 1, c); } };

    static const Re head("^(#{1,6}) (.*)$"), quote("^\\s*(>+)\\s?(.*)$"), item("^\\s*([-*+]|\\d+[.)]) "), task("^\\s*[-*+] (\\[[ xX]\\])(.*)$"), rule("^\\s*([-*_])(\\s*\\1){2,}\\s*$");
    if (const auto m = head.match(text); m.hasMatch()) {
        static const double grow[] = {1.7, 1.4, 1.2, 1.1, 1, 1};
        QTextCharFormat h;
        h.setFontWeight(QFont::Bold);
        h.setProperty(QTextFormat::FontPixelSize, int(m_size * grow[m.capturedLength(1) - 1]));
        setFormat(0, int(text.size()), h);
        mix(0, int(m.capturedLength(1)), [&](QTextCharFormat &c) { c.setForeground(m_faint); });
    } else if (rule.match(text).hasMatch()) { setFormat(0, int(text.size()), faint); return; }
    else if (const auto q = quote.match(text); q.hasMatch()) { QTextCharFormat f; f.setFontItalic(true); f.setForeground(m_faint); setFormat(0, int(text.size()), f); }
    if (const auto t = task.match(text); t.hasMatch()) {
        const bool done = t.captured(1) != "[ ]";
        QTextCharFormat box;
        box.setForeground(done ? m_good : m_accent);
        box.setFontFamilies({m_mono});
        box.setFontWeight(QFont::Bold);
        setFormat(int(t.capturedStart(1)), 3, box);
        if (done) { QTextCharFormat f; f.setFontStrikeOut(true); f.setForeground(m_faint); setFormat(int(t.capturedStart(2)), int(t.capturedLength(2)), f); }
    } else if (const auto i = item.match(text); i.hasMatch()) { QTextCharFormat f; f.setForeground(m_accent); f.setFontWeight(QFont::Bold); setFormat(int(i.capturedStart(1)), int(i.capturedLength(1)), f); }

    static const Re bold("(\\*\\*|__)(?=\\S)(.+?)(?<=\\S)\\1"), italic("(?<![*\\w])([*_])(?=[^\\s*_])([^*_]+?)(?<=\\S)\\1(?![*\\w])"), strike("(~~)(.+?)~~"), tick("`[^`]+`"), wiki("\\[\\[[^\\]]+\\]\\]"), link("(!?\\[)([^\\]]*)(\\]\\([^)]*\\))"), url("(?<!\\()https?://[^\\s)>]+"), tag("(?<![\\w#/&\\]\\)])#[\\p{L}][\\p{L}\\p{N}_/-]*", Re::UseUnicodePropertiesOption);
    const auto marked = [&](const Re &re, int n, const std::function<void(QTextCharFormat &)> &f) {
        each(re, [&](const QRegularExpressionMatch &m) {
            const int a = int(m.capturedStart()), l = int(m.capturedLength());
            mix(a, l, f);
            mix(a, n, [&](QTextCharFormat &c) { c.setForeground(m_faint); });
            mix(a + l - n, n, [&](QTextCharFormat &c) { c.setForeground(m_faint); });
        });
    };
    marked(bold, 2, [](QTextCharFormat &c) { c.setFontWeight(QFont::Bold); });
    marked(italic, 1, [](QTextCharFormat &c) { c.setFontItalic(true); });
    marked(strike, 2, [](QTextCharFormat &c) { c.setFontStrikeOut(true); });
    marked(wiki, 2, [&](QTextCharFormat &c) { c.setForeground(m_accent); });
    each(link, [&](const QRegularExpressionMatch &m) {
        setFormat(int(m.capturedStart(1)), int(m.capturedLength(1)), faint);
        mix(int(m.capturedStart(2)), int(m.capturedLength(2)), [&](QTextCharFormat &c) { c.setForeground(m_accent); });
        setFormat(int(m.capturedStart(3)), int(m.capturedLength(3)), faint);
    });
    each(url, [&](const QRegularExpressionMatch &m) { mix(int(m.capturedStart()), int(m.capturedLength()), [&](QTextCharFormat &c) { c.setForeground(m_accent); c.setFontUnderline(true); }); });
    each(tag, [&](const QRegularExpressionMatch &m) { mix(int(m.capturedStart()), int(m.capturedLength()), [&](QTextCharFormat &c) { c.setForeground(m_good); }); });
    each(tick, [&](const QRegularExpressionMatch &m) { setFormat(int(m.capturedStart()), int(m.capturedLength()), code); });
    if (m_find.size() > 1) for (qsizetype at = text.indexOf(m_find, 0, Qt::CaseInsensitive); at >= 0; at = text.indexOf(m_find, at + m_find.size(), Qt::CaseInsensitive)) mix(int(at), int(m_find.size()), [](QTextCharFormat &c) { c.setBackground(QColor(255, 200, 0, 110)); });
}

void Paper::write(QQuickTextDocument *to, const QString &markdown, const QUrl &base, const QVariantMap &colors, const QString &mono, int size) const {
    QTextDocument *d = to ? to->textDocument() : nullptr;
    if (!d) return;
    const auto color = [&](const char *k) { return colors[k].value<QColor>(); };
    d->setUndoRedoEnabled(false);
    d->setBaseUrl(base);
    d->setMarkdown(QString(markdown).replace("![](", "![picture]("), QTextDocument::MarkdownDialectGitHub);          // Qt drops a picture with no name
    for (QTextFrame *f : d->rootFrame()->childFrames()) if (auto *table = qobject_cast<QTextTable *>(f)) {          // Qt leaves an empty line in the first cell, and its text plain
        QTextCursor c = table->cellAt(0, 0).firstCursorPosition();
        if (c.block().length() == 1 && table->cellAt(0, 0).lastCursorPosition().block() != c.block()) c.deleteChar();
        for (int i = 0; i < table->columns(); ++i) { QTextCursor k = table->cellAt(0, i).firstCursorPosition(); k.setPosition(table->cellAt(0, i).lastCursorPosition().position(), QTextCursor::KeepAnchor); QTextCharFormat bold; bold.setFontWeight(QFont::Bold); k.mergeCharFormat(bold); }
    }
    static const double grow[] = {1.75, 1.4, 1.2, 1.1, 1, 1};
    for (QTextBlock b = d->begin(); b.isValid(); b = b.next()) {
        QTextBlockFormat f = b.blockFormat();
        const bool code = f.hasProperty(QTextFormat::BlockCodeFence) || f.hasProperty(QTextFormat::BlockCodeLanguage), quote = f.hasProperty(QTextFormat::BlockQuoteLevel), cell = QTextCursor(b).currentTable();
        const int head = f.headingLevel();
        const QTextBlock next = b.next();
        const bool goesOn = code && next.isValid() && (next.blockFormat().hasProperty(QTextFormat::BlockCodeFence) || next.blockFormat().hasProperty(QTextFormat::BlockCodeLanguage));
        f.setTopMargin(cell ? 0 : head ? size * 1.1 : 0);
        f.setBottomMargin(cell || goesOn ? 0 : head ? size * 0.45 : b.textList() ? size * 0.25 : size * 0.8);
        if (code) { f.setBackground(color("under")); f.setLeftMargin(8); f.setNonBreakableLines(false); }
        if (quote) f.setLeftMargin(size * 1.4);
        f.setLineHeight(125, QTextBlockFormat::ProportionalHeight);
        QTextCursor(b).setBlockFormat(f);
        for (auto i = b.begin(); !i.atEnd(); ++i) {
            const QTextFragment t = i.fragment();
            QTextCharFormat c = t.charFormat();
            if (c.isImageFormat()) {          // from its place on the disk, and no wider than the text
                QTextImageFormat m = c.toImageFormat();
                const QUrl u = base.resolved(QUrl(m.name()));
                m.setName(u.toString());
                if (const QSize is = QImageReader(u.toLocalFile()).size(); is.width() > 720) m.setWidth(720);
                QTextCursor k(b);
                k.setPosition(t.position());
                k.setPosition(t.position() + t.length(), QTextCursor::KeepAnchor);
                k.setCharFormat(m);
                continue;
            }
            if (c.isAnchor()) { c.setForeground(color("accent")); c.setFontUnderline(false); }
            else if (quote) { c.setForeground(color("faint")); c.setFontItalic(true); }
            if (code || c.fontFixedPitch()) { c.setFontFamilies({mono}); c.setForeground(color("code")); if (!code) c.setBackground(color("under")); }
            if (head) { c.setProperty(QTextFormat::FontPixelSize, int(size * grow[std::min(head, 6) - 1])); c.clearProperty(QTextFormat::FontSizeAdjustment); }
            QTextCursor k(b);
            k.setPosition(t.position());
            k.setPosition(t.position() + t.length(), QTextCursor::KeepAnchor);
            k.setCharFormat(c);
        }
    }
    const auto frames = d->rootFrame()->childFrames();
    for (QTextFrame *f : frames) if (auto *table = qobject_cast<QTextTable *>(f)) { QTextTableFormat t = table->format(); t.setCellPadding(7); t.setCellSpacing(0); t.setBorder(1); t.setBorderBrush(color("faint")); t.setBorderCollapse(true); t.setBottomMargin(size); table->setFormat(t); }
}

}  // namespace notes
