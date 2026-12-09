#include "MarkdownPanel.h"

#include <QVBoxLayout>
#include <QWebEngineView>
#include <QWebEnginePage>
#include <QFile>
#include <QFileInfo>
#include <QTextStream>
#include <QDebug>
#include <QRegularExpression>
#include <QTextDocument>

namespace c11 {

MarkdownPanel::MarkdownPanel(const QUuid &workspaceId,
                             const QString &filePath,
                             QObject *parent)
    : Panel(PanelType::Markdown, parent)
    , m_workspaceId(workspaceId)
{
    m_container = new QWidget();
    auto *layout = new QVBoxLayout(m_container);
    layout->setContentsMargins(0, 0, 0, 0);

    m_webView = new QWebEngineView(m_container);
    layout->addWidget(m_webView);

    m_watcher = new QFileSystemWatcher(this);
    connect(m_watcher, &QFileSystemWatcher::fileChanged,
            this, &MarkdownPanel::onFileChanged);

    if (!filePath.isEmpty()) {
        setFilePath(filePath);
    }
}

MarkdownPanel::~MarkdownPanel()
{
    delete m_container;
}

void MarkdownPanel::focus()
{
    m_webView->setFocus();
}

void MarkdownPanel::unfocus() {}

void MarkdownPanel::close()
{
    emit closed();
}

void MarkdownPanel::setFilePath(const QString &path)
{
    if (!m_filePath.isEmpty()) {
        m_watcher->removePath(m_filePath);
    }

    m_filePath = path;

    if (!path.isEmpty()) {
        m_watcher->addPath(path);
        QFileInfo fi(path);
        m_displayTitle = fi.fileName();
        emit titleChanged(m_displayTitle);
    }

    loadFile();
}

void MarkdownPanel::setContent(const QString &markdown)
{
    m_content = markdown;
    render();
    emit contentChanged();
}

void MarkdownPanel::loadFile()
{
    if (m_filePath.isEmpty()) return;

    QFile file(m_filePath);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        qWarning() << "MarkdownPanel: cannot open" << m_filePath;
        return;
    }

    QTextStream stream(&file);
    m_content = stream.readAll();
    render();
    emit contentChanged();
}

void MarkdownPanel::onFileChanged(const QString &path)
{
    Q_UNUSED(path);
    loadFile();
    // Re-watch in case the file was replaced (atomic save)
    if (!m_filePath.isEmpty() && !m_watcher->files().contains(m_filePath)) {
        m_watcher->addPath(m_filePath);
    }
}

void MarkdownPanel::render()
{
    QString html = htmlTemplate(markdownToHtml(m_content));
    // Base the page on the file's folder so relative images and links resolve.
    const QUrl base = m_filePath.isEmpty()
        ? QUrl("about:markdown")
        : QUrl::fromLocalFile(QFileInfo(m_filePath).absolutePath() + "/");
    m_webView->setHtml(html, base);
}

void MarkdownPanel::findText(const QString &text, bool forward)
{
    if (text.isEmpty()) {
        clearFind();
        return;
    }
    QWebEnginePage::FindFlags flags;
    if (!forward) flags |= QWebEnginePage::FindBackward;
    m_webView->findText(text, flags);
}

void MarkdownPanel::clearFind()
{
    m_webView->findText(QString());
}

QString MarkdownPanel::markdownToHtml(const QString &markdown)
{
    // Qt's GitHub-flavoured markdown parser: links, tables, images, ordered and
    // task lists, and inline HTML. The result goes back out through Qt's rich
    // text model, which has no notion of <script> or event handlers, so active
    // content in an untrusted document is dropped rather than rendered.
    // Qt appends an HTML block to the block before it, so HTML right after a
    // heading (the usual README banner) came out heading-sized. A zero-width
    // paragraph in between gives it a normal block to land in.
    static const QRegularExpression headingThenHtml(
        QStringLiteral("^(#{1,6} [^\\n]*\\n)\\s*\\n(?=<)"),
        QRegularExpression::MultilineOption);
    QString source = markdown;
    source.replace(headingThenHtml, QStringLiteral("\\1\n\u200B\n\n"));

    QTextDocument doc;
    doc.setMarkdown(source);
    const QString html = doc.toHtml();

    // Keep only the body; htmlTemplate() supplies the page and the styling.
    static const QRegularExpression bodyRe(
        QStringLiteral("<body[^>]*>(.*)</body>"),
        QRegularExpression::DotMatchesEverythingOption);
    const auto m = bodyRe.match(html);
    return m.hasMatch() ? m.captured(1) : html;
}

QString MarkdownPanel::htmlTemplate(const QString &bodyHtml)
{
    return QStringLiteral(R"(<!DOCTYPE html>
<html>
<head>
<meta charset="utf-8">
<style>
  body {
    font-family: -apple-system, BlinkMacSystemFont, "Segoe UI", Helvetica, Arial, sans-serif;
    font-size: 14px;
    line-height: 1.6;
    padding: 20px 32px;
    max-width: 800px;
    margin: 0 auto;
    color: #e0e0e0;
    background: #1e1e1e;
  }
  h1, h2, h3 { color: #ffffff; margin-top: 1.2em; }
  h1 { font-size: 1.8em; border-bottom: 1px solid #444; padding-bottom: 0.3em; }
  h2 { font-size: 1.4em; border-bottom: 1px solid #333; padding-bottom: 0.2em; }
  h3 { font-size: 1.1em; }
  code { background: #2d2d2d; padding: 2px 6px; border-radius: 3px; font-size: 0.9em; }
  pre { background: #2d2d2d; padding: 12px 16px; border-radius: 6px; overflow-x: auto; }
  pre code { padding: 0; background: none; }
  a { color: #58a6ff; text-decoration: none; }
  a:hover { text-decoration: underline; }
  hr { border: none; border-top: 1px solid #444; margin: 1.5em 0; }
  ul, ol { padding-left: 24px; }
  li { margin: 4px 0; }
  strong { color: #ffffff; }
  /* Qt writes link colour inline; override it for the dark page. */
  a span { color: #58a6ff !important; }
  img { max-width: 100%; }
  table { border-collapse: collapse; }
  td, th { border: 1px solid #444; padding: 4px 10px; }
  @media (prefers-color-scheme: light) {
    body { color: #24292e; background: #ffffff; }
    h1, h2, h3, strong { color: #000000; }
    h1 { border-bottom-color: #ddd; }
    h2 { border-bottom-color: #eee; }
    code { background: #f0f0f0; }
    pre { background: #f6f8fa; }
    a { color: #0366d6; }
    a span { color: #0366d6 !important; }
    td, th { border-color: #ddd; }
    hr { border-top-color: #ddd; }
  }
</style>
</head>
<body>)") + bodyHtml + QStringLiteral("</body></html>");
}

} // namespace c11
