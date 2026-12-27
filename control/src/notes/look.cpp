#include "look.h"
#include "text.h"

#include <QAbstractTextDocumentLayout>
#include <QClipboard>
#include <QGuiApplication>
#include <QImageReader>
#include <QMimeData>
#include <QPageSize>
#include <QPainter>
#include <QPalette>
#include <QPdfWriter>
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
    if (m_find.size() > 1) for (int at : places(text, m_find)) mix(at, int(m_find.size()), [](QTextCharFormat &c) { c.setBackground(QColor(255, 200, 0, 110)); });
}

static void dress(QTextDocument *d, const QString &markdown, const QUrl &base, const QVariantMap &colors, const QString &mono, int size, int widest = 720) {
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
                if (const QSize is = QImageReader(u.toLocalFile()).size(); is.width() > widest) m.setWidth(widest);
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
void Paper::write(QQuickTextDocument *to, const QString &markdown, const QUrl &base, const QVariantMap &colors, const QString &mono, int size) const {
    if (to && to->textDocument()) dress(to->textDocument(), markdown, base, colors, mono, size);
}
static const QVariantMap onPaper{{"accent", QColor("#1a5fb4")}, {"faint", QColor("#666666")}, {"code", QColor("#7a3e00")}, {"under", QColor("#f3f3f3")}};
QString Paper::print(const QString &markdown, const QUrl &base, const QString &to, const QString &title) const {
    QTextDocument d;
    QFont f("Noto Sans");
    f.setPixelSize(14);
    d.setDefaultFont(f);
    dress(&d, markdown, base, onPaper, "Monaspace Neon", 14, 620);
    QPdfWriter pdf(to);
    pdf.setPageSize(QPageSize(QPageSize::A4));
    pdf.setPageMargins(QMarginsF(18, 16, 18, 16), QPageLayout::Millimeter);
    pdf.setResolution(300);
    pdf.setTitle(title);
    pdf.setCreator("BArch Notes");
    QPainter p;
    if (!p.begin(&pdf)) return "The file could not be written";
    const double k = 300 / 96.0;          // the document is laid out as on the screen
    const QRectF all(0, 0, pdf.width() / k, pdf.height() / k);
    const double foot = 26;
    d.setPageSize(QSizeF(all.width(), all.height() - foot));
    d.setDocumentMargin(0);
    const int pages = d.pageCount();
    for (int i = 0; i < pages; ++i) {
        if (i && !pdf.newPage()) return "The file could not be written";
        p.save();
        p.scale(k, k);
        if (pages > 1) { QFont small = f; small.setPixelSize(11); p.setFont(small); p.setPen(QColor("#777777")); p.drawText(QRectF(0, all.height() - 16, all.width(), 16), Qt::AlignCenter, QString("%1 / %2").arg(i + 1).arg(pages)); }
        p.translate(0, -i * d.pageSize().height());
        QAbstractTextDocumentLayout::PaintContext c;
        c.clip = QRectF(0, i * d.pageSize().height(), all.width(), d.pageSize().height());
        c.palette.setColor(QPalette::Text, Qt::black);
        p.setClipRect(c.clip);
        d.documentLayout()->draw(&p, c);
        p.restore();
    }
    return p.end() ? QString() : "The file could not be written";
}
void Paper::copy(const QString &markdown, const QUrl &base) const {
    QTextDocument d;
    dress(&d, markdown, base, onPaper, "monospace", 14);
    auto *m = new QMimeData;
    m->setHtml(d.toHtml());
    m->setText(d.toPlainText());
    QGuiApplication::clipboard()->setMimeData(m);
}

}  // namespace notes
