// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
#include "document.h"

#include "searchcontroller.h"

#include "core/highlighter.h"
#include "core/linefileindex.h"
#include "core/plainlayout.h"
#include "core/textstats.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QMimeDatabase>
#include <QPointer>
#include <QTextBlock>
#include <QTextDocument>
#include <QThread>
#include <QThreadPool>
#include <QUrl>

#include <KSyntaxHighlighting/Definition>
#include <KSyntaxHighlighting/Repository>
#include <KSyntaxHighlighting/Theme>

struct Document::LoadOutput {
    FileIO::LoadResult result;
    QTextDocument *doc = nullptr;
    std::shared_ptr<LineFileIndex> index;
    bool binaryView = false;
    int longest = 0;
    QByteArray head;
    QString viewerEncoding;
    bool viewerBom = false;
    bool viewerUncertain = false;
};

namespace {

KSyntaxHighlighting::Repository *g_repository = nullptr;

QByteArray readHead(const QString &path, qint64 bytes)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return QByteArray();
    return f.read(bytes);
}

int measureLongestLine(const QString &text)
{
    int longest = 0, start = 0;
    const int n = int(text.size());
    for (int i = 0; i < n; ++i) {
        if (text[i] == u'\n') {
            longest = qMax(longest, i - start);
            start = i + 1;
        }
    }
    return qMax(longest, n - start);
}

}   // namespace

KSyntaxHighlighting::Repository *Document::repository()
{
    if (!g_repository)
        g_repository = new KSyntaxHighlighting::Repository;
    return g_repository;
}

Document::Document(int uid, QObject *parent)
    : QObject(parent)
    , m_uid(uid)
{
    m_search = new SearchController(this);
    m_statsTimer.setSingleShot(true);
    connect(&m_statsTimer, &QTimer::timeout, this, &Document::updateStats);
}

Document::~Document()
{
    if (m_cancelLoad)
        m_cancelLoad->store(true);
}

// ---------- Propriedades ----------

QString Document::fileName() const
{
    if (!m_path.isEmpty())
        return QFileInfo(m_path).fileName();
    return m_untitledNumber > 1 ? tr("Sem título %1").arg(m_untitledNumber) : tr("Sem título");
}

QString Document::directory() const
{
    if (m_path.isEmpty())
        return QString();
    QString dir = QFileInfo(m_path).absolutePath();
    const QString home = QDir::homePath();
    if (dir == home) return QStringLiteral("~");
    if (dir.startsWith(home + QLatin1Char('/'))) return QStringLiteral("~") + dir.mid(home.size());
    return dir;
}

QString Document::iconName() const
{
    if (m_path.isEmpty())
        return QStringLiteral("text-x-generic");
    const QString icon = QMimeDatabase().mimeTypeForFile(m_path, QMimeDatabase::MatchExtension).iconName();
    return icon.isEmpty() || icon == QLatin1String("application-octet-stream") ? QStringLiteral("text-x-generic") : icon;
}

bool Document::modified() const
{
    return (m_text && m_text->isModified()) || m_formatDirty;
}

int Document::revision() const
{
    return m_text ? m_text->revision() : 0;
}

QString Document::language() const
{
    return m_languageName;
}

QString Document::languageLabel() const
{
    if (m_state == QLatin1String("viewer") || m_state == QLatin1String("binary") || m_languageName.isEmpty())
        return tr("Texto simples");
    const KSyntaxHighlighting::Definition def = repository()->definitionForName(m_languageName);
    return def.isValid() ? def.translatedName() : tr("Texto simples");
}

bool Document::highlightActive() const
{
    return m_highlighter && m_highlighter->isActive();
}

bool Document::readOnly() const
{
    return m_state != QLatin1String("ready");
}

QString Document::readOnlyReason() const
{
    if (m_lossy)
        return m_lossReason;
    if (!m_path.isEmpty() && !m_writable && QFileInfo::exists(m_path))
        return tr("Arquivo somente leitura. Para guardar as alterações, use «Salvar como…».");
    return QString();
}

bool Document::canEditAnyway() const
{
    return m_state == QLatin1String("viewer") && m_index && !m_binary && m_fileSize <= kEditHardLimit;
}

int Document::lineCount() const
{
    if (m_state == QLatin1String("viewer") && m_index)
        return m_index->lineCount();
    return m_text ? m_text->blockCount() : 0;
}

bool Document::isEmptyUntitled() const
{
    return m_path.isEmpty() && !modified() && m_text && m_text->isEmpty() && m_state == QLatin1String("ready");
}

void Document::setState(const QString &s)
{
    if (s == m_state)
        return;
    m_state = s;
    emit stateChanged();
    emit readOnlyChanged();
    emit languageChanged();
}

// ---------- Texto ----------

void Document::setTextDocument(QTextDocument *doc)
{
    QTextDocument *old = m_text;
    m_text = doc;
    doc->setParent(this);
    m_layout = new PlainLayout(doc);
    doc->setDocumentLayout(m_layout);
    m_highlighter = new Highlighter(doc, repository(), doc);
    Highlighter *h = m_highlighter;
    m_layout->setFormatProvider([h](const QTextBlock &b, QList<QTextLayout::FormatRange> &out) {
        h->formatsFor(b, out);
    });
    const KSyntaxHighlighting::Theme theme = repository()->defaultTheme(
        m_dark ? KSyntaxHighlighting::Repository::DarkTheme : KSyntaxHighlighting::Repository::LightTheme);
    h->setTheme(theme);

    connect(doc, &QTextDocument::modificationChanged, this, &Document::modifiedChanged);
    connect(doc, &QTextDocument::contentsChange, this, [this](int pos, int, int added) {
        // Linha mais longa (para a rolagem horizontal) e estatísticas
        QTextBlock b = m_text->findBlock(pos);
        const QTextBlock last = m_text->findBlock(pos + added);
        for (int n = 0; b.isValid() && n < 64; b = b.next(), ++n) {
            noteLineLength(b.length() - 1);
            if (b == last) break;
        }
        scheduleStats();
    });
    doc->setUndoRedoEnabled(true);
    doc->setModified(false);
    m_search->documentReplaced();
    emit textDocumentChanged();
    if (old)
        old->deleteLater();
}

void Document::setTheme(bool dark, const QColor &normalText)
{
    m_dark = dark;
    if (!m_highlighter)
        return;
    m_highlighter->setNormalTextColor(normalText);
    m_highlighter->setTheme(repository()->defaultTheme(
        dark ? KSyntaxHighlighting::Repository::DarkTheme : KSyntaxHighlighting::Repository::LightTheme));
    if (m_layout)
        m_layout->invalidateAll();
}

void Document::setHighlightingAllowed(bool on)
{
    if (on == m_highlightAllowed)
        return;
    m_highlightAllowed = on;
    applyLanguage();
}

void Document::initUntitled(int number, const QString &encoding, Encoding::LineEnding eol)
{
    m_untitledNumber = number;
    m_encoding = Encoding::canonicalName(encoding);
    m_eol = eol;
    auto *doc = new QTextDocument;
    setTextDocument(doc);
    m_languageName.clear();
    applyLanguage();
    setState(QStringLiteral("ready"));
    emit fileChanged();
    emit formatChanged();
    updateStats();
}

void Document::scheduleStats()
{
    m_statsTimer.start(m_largeFile ? 1500 : 250);
}

void Document::updateStats()
{
    if (m_state == QLatin1String("viewer") && m_index) {
        m_words = -1;
        m_chars = m_index->fileSize();
    } else if (m_text) {
        m_words = TextStats::documentWords(m_text);
        m_chars = TextStats::documentCharacters(m_text);
    }
    emit statsChanged();
}

QString Document::contentForRecovery() const
{
    if (!m_text)
        return QString();
    QString t = m_text->toRawText();
    t.replace(QChar::ParagraphSeparator, QLatin1Char('\n'));
    return t;
}

// ---------- Linguagem ----------

void Document::detectLanguage(const QByteArray &head)
{
    KSyntaxHighlighting::Repository *repo = repository();
    KSyntaxHighlighting::Definition def;
    if (!m_path.isEmpty())
        def = repo->definitionForFileName(m_path);
    if (!def.isValid() && !head.isEmpty()) {
        // Sem extensão conhecida: pelo conteúdo (ex.: script com "#!/bin/bash")
        const QMimeType mime = QMimeDatabase().mimeTypeForFileNameAndData(m_path, head);
        def = repo->definitionForMimeType(mime.name());
        if (!def.isValid()) {
            const QStringList parents = mime.allAncestors();
            for (const QString &p : parents) {
                if (p == QLatin1String("text/plain")) break;
                def = repo->definitionForMimeType(p);
                if (def.isValid()) break;
            }
        }
    }
    m_languageName = def.isValid() ? def.name() : QString();
    applyLanguage();
}

void Document::applyLanguage()
{
    if (m_highlighter) {
        const KSyntaxHighlighting::Definition def = m_languageName.isEmpty()
            ? KSyntaxHighlighting::Definition() : repository()->definitionForName(m_languageName);
        m_highlighter->setDefinition(def);
        m_highlighter->setEnabled(m_highlightAllowed && !m_largeFile);
    }
    emit languageChanged();
}

void Document::setLanguageName(const QString &name)
{
    if (name.isEmpty()) {
        m_languageAuto = true;
        detectLanguage(m_head);
        return;
    }
    m_languageAuto = false;
    m_languageName = name == QLatin1String("None") ? QString() : name;
    applyLanguage();
}

// ---------- Abrir ----------

void Document::open(const QString &path, const QString &encoding)
{
    m_path = QFileInfo(path).absoluteFilePath();
    emit fileChanged();
    startLoad(m_path, encoding, kViewerThreshold, false);
}

void Document::setNewFilePath(const QString &path)
{
    m_path = QFileInfo(path).absoluteFilePath();
    m_untitledNumber = 0;
    m_disk = FileIO::DiskState();
    emit fileChanged();
    if (m_languageAuto)
        detectLanguage(QByteArray());
}

void Document::startLoad(const QString &path, const QString &encoding, qint64 limit, bool keepView)
{
    const int gen = ++m_loadGeneration;
    if (m_cancelLoad)
        m_cancelLoad->store(true);
    auto cancel = std::make_shared<std::atomic_bool>(false);
    m_cancelLoad = cancel;
    auto progress = std::make_shared<std::atomic_int>(0);
    m_progress = 0;
    emit progressChanged();
    setState(QStringLiteral("loading"));

    // O progresso (só no índice de arquivos grandes) é lido daqui de tempos em tempos
    auto *poll = new QTimer(this);
    poll->setInterval(120);
    connect(poll, &QTimer::timeout, this, [this, progress, gen, poll] {
        if (gen != m_loadGeneration || m_state != QLatin1String("loading")) {
            poll->deleteLater();
            return;
        }
        m_progress = progress->load() / 1000.0;
        emit progressChanged();
    });
    poll->start();

    QPointer<Document> self(this);
    QThread *mainThread = thread();
    const bool binaryView = encoding == QLatin1String("binary");
    QThreadPool::globalInstance()->start([=] {
        auto out = std::make_shared<LoadOutput>();
        out->binaryView = binaryView;
        const QString enc = binaryView ? QString::fromLatin1(Encoding::Latin1) : encoding;
        out->result = FileIO::load(path, enc, binaryView ? -1 : limit);
        out->head = readHead(path, 8192);
        FileIO::LoadResult &r = out->result;
        if (r.error == FileIO::Error::None && r.tooLarge) {
            // Modo de visualização: só o índice de linhas
            Encoding::Detection d;
            if (binaryView) {
                d.encoding = QString::fromLatin1(Encoding::Latin1);
            } else if (!enc.isEmpty()) {
                d.encoding = Encoding::canonicalName(enc);
            } else {
                d = Encoding::detect(readHead(path, 1 << 20));
            }
            if (d.binary && !binaryView) {
                r.detection = d;
            } else {
                auto index = std::make_shared<LineFileIndex>();
                if (index->build(path, d.encoding, d.bom, cancel.get(), progress.get()))
                    out->index = index;
                else if (!cancel->load()) {
                    r.error = FileIO::Error::ReadFailed;
                    r.errorText = FileIO::errorMessage(r.error, path);
                }
                out->viewerEncoding = d.encoding;
                out->viewerBom = d.bom;
                out->viewerUncertain = !d.confident;
            }
        } else if (r.error == FileIO::Error::None && !(r.detection.binary)) {
            out->longest = measureLongestLine(r.text);
            auto *doc = new QTextDocument;
            doc->setUndoRedoEnabled(false);
            doc->setPlainText(r.text);
            r.text.clear();
            r.text.squeeze();
            doc->moveToThread(mainThread);
            out->doc = doc;
        }
        if (cancel->load()) {
            delete out->doc;
            return;
        }
        QMetaObject::invokeMethod(qApp, [self, out, gen, keepView] {
            if (!self || self->m_loadGeneration != gen) {
                delete out->doc;
                return;
            }
            self->finishLoad(out, keepView);
        }, Qt::QueuedConnection);
    });
}

void Document::finishLoad(const std::shared_ptr<LoadOutput> &out, bool keepView)
{
    const FileIO::LoadResult &r = out->result;
    m_cancelLoad.reset();
    if (r.error != FileIO::Error::None) {
        m_error = r.errorText;
        setState(QStringLiteral("error"));
        return;
    }
    m_fileSize = r.size;
    m_writable = r.writable;
    m_disk = r.disk;
    m_head = out->head;
    m_external.clear();
    m_formatDirty = false;
    m_binary = false;

    if (out->index || r.tooLarge) {
        if (!out->index) {                   // grande e binário: pergunta antes
            m_binary = true;
            m_encoding = r.detection.encoding;
            setState(QStringLiteral("binary"));
            emit externalChangeChanged();
            return;
        }
        m_index = out->index;
        m_binary = out->binaryView;
        m_encoding = out->binaryView ? QString::fromLatin1(Encoding::Latin1) : out->viewerEncoding;
        m_bom = out->viewerBom;
        m_encodingUncertain = out->viewerUncertain && !out->binaryView;
        m_eol = Encoding::lineEndingFromName(m_index->eolName());
        m_mixedEol = false;
        m_largeFile = true;
        m_lossy = false;
        m_languageName.clear();
        setState(QStringLiteral("viewer"));
        m_search->documentReplaced();
        emit formatChanged();
        emit externalChangeChanged();
        emit modifiedChanged();
        updateStats();
        emit loaded();
        return;
    }

    if (r.detection.binary && !out->doc) {
        m_binary = true;
        m_encoding = r.detection.encoding;
        setState(QStringLiteral("binary"));
        emit externalChangeChanged();
        return;
    }

    m_index.reset();
    const ViewState previous = m_view;
    m_encoding = r.detection.encoding;
    m_bom = r.detection.bom;
    m_encodingUncertain = !r.detection.confident;
    m_eol = r.lines.dominant;
    m_mixedEol = r.lines.mixed;
    m_largeFile = r.size > kHighlightLimit;
    m_longestLine = out->longest;
    m_lossy = !r.lossless || r.unsafeCharacters;
    if (!r.lossless)
        m_lossReason = tr("O arquivo tem bytes que não existem em %1. Para não perder dados, ele não pode ser "
                          "salvo por cima: escolha a codificação certa na barra inferior ou use «Salvar como…».")
                           .arg(Encoding::displayName(m_encoding));
    else if (r.unsafeCharacters)
        m_lossReason = tr("O arquivo tem caracteres especiais de separação (U+2029) que o editor trataria como "
                          "quebra de linha. Para não alterar o arquivo, use «Salvar como…».");
    else
        m_lossReason.clear();

    setTextDocument(out->doc);
    if (m_languageAuto)
        detectLanguage(m_head);
    else
        applyLanguage();
    if (keepView) {
        // Recarregar: o cursor fica na mesma linha
        const int maxPos = m_text->characterCount() - 1;
        m_view.anchor = m_view.position = qMin(previous.position, maxPos);
    } else {
        m_view = ViewState();
    }
    setState(QStringLiteral("ready"));
    emit formatChanged();
    emit externalChangeChanged();
    emit readOnlyChanged();
    emit modifiedChanged();
    updateStats();
    emit loaded();
}

void Document::restoreFromRecovery(const QString &path, const QString &title, const QString &content,
                                   const QString &encoding, bool bom, const QString &eol, const QString &language,
                                   const FileIO::DiskState &disk)
{
    Q_UNUSED(title)
    m_path = path;
    m_encoding = Encoding::isSupported(encoding) ? Encoding::canonicalName(encoding) : QString::fromLatin1(Encoding::Utf8);
    m_bom = bom;
    m_eol = Encoding::lineEndingFromName(eol);
    m_disk = disk;
    m_writable = path.isEmpty() || !QFileInfo::exists(path) || QFileInfo(path).isWritable();
    auto *doc = new QTextDocument;
    doc->setPlainText(content);
    m_longestLine = measureLongestLine(content);
    setTextDocument(doc);
    m_text->setModified(true);
    if (!language.isEmpty()) {
        m_languageAuto = false;
        m_languageName = language == QLatin1String("None") ? QString() : language;
        applyLanguage();
    } else {
        m_languageAuto = true;
        detectLanguage(content.left(4096).toUtf8());
    }
    setState(QStringLiteral("ready"));
    emit fileChanged();
    emit formatChanged();
    emit modifiedChanged();
    updateStats();
    if (!path.isEmpty())
        checkDisk();
}

void Document::reload()
{
    if (m_path.isEmpty())
        return;
    startLoad(m_path, QString(), m_state == QLatin1String("ready") && m_fileSize > kViewerThreshold
                                     ? kEditHardLimit : kViewerThreshold, true);
}

void Document::reloadWithEncoding(const QString &encoding)
{
    if (m_path.isEmpty())
        return;
    const qint64 limit = m_state == QLatin1String("ready") && m_fileSize > kViewerThreshold ? kEditHardLimit : kViewerThreshold;
    startLoad(m_path, Encoding::canonicalName(encoding), limit, true);
}

void Document::editAnyway()
{
    if (m_path.isEmpty())
        return;
    startLoad(m_path, m_encodingUncertain ? QString() : m_encoding, kEditHardLimit, false);
}

void Document::openBinaryAnyway()
{
    if (m_path.isEmpty())
        return;
    startLoad(m_path, QStringLiteral("binary"), kViewerThreshold, false);
}

// ---------- Formato ----------

QString Document::setSaveEncoding(const QString &encoding, bool bom)
{
    const QString enc = Encoding::canonicalName(encoding);
    if (!Encoding::isSupported(enc))
        return tr("Codificação não suportada: %1").arg(encoding);
    if (m_text) {
        qsizetype bad = -1;
        const QString text = contentForRecovery();
        if (!Encoding::canEncode(text, enc, &bad)) {
            const int line = int(text.left(bad).count(QLatin1Char('\n'))) + 1;
            const QChar c = bad >= 0 && bad < text.size() ? text[bad] : QChar();
            return tr("O caractere «%1» (linha %2) não existe em %3. Escolha outra codificação; o UTF-8 aceita todos.")
                .arg(c).arg(line).arg(Encoding::displayName(enc));
        }
    }
    const bool unicode = enc.startsWith(QLatin1String("UTF-"));
    if (enc == m_encoding && (bom && unicode) == m_bom)
        return QString();
    m_encoding = enc;
    m_bom = bom && unicode;
    m_encodingUncertain = false;
    m_formatDirty = true;
    emit formatChanged();
    emit modifiedChanged();
    return QString();
}

void Document::setLineEndingName(const QString &eol)
{
    const Encoding::LineEnding e = Encoding::lineEndingFromName(eol);
    if (e == m_eol && !m_mixedEol)
        return;
    m_eol = e;
    m_mixedEol = false;
    m_formatDirty = true;
    emit formatChanged();
    emit modifiedChanged();
}

// ---------- Salvar ----------

void Document::save()
{
    startSave(m_path, false);
}

void Document::forceSave()
{
    startSave(m_path, true);
}

void Document::saveAs(const QString &pathOrUrl)
{
    QString path = pathOrUrl;
    if (path.startsWith(QLatin1String("file:")))
        path = QUrl(pathOrUrl).toLocalFile();
    if (path.isEmpty()) {
        emit saveFinished(false, QStringLiteral("error"), tr("Caminho inválido."));
        return;
    }
    startSave(QFileInfo(path).absoluteFilePath(), true);
}

void Document::startSave(const QString &path, bool force)
{
    if (m_saving)
        return;
    if (m_state != QLatin1String("ready") || !m_text) {
        emit saveFinished(false, QStringLiteral("error"), tr("Este documento não pode ser salvo agora."));
        return;
    }
    if (path.isEmpty()) {
        emit saveFinished(false, QStringLiteral("needPath"), QString());
        return;
    }
    const bool samePath = path == m_path;
    if (samePath && m_lossy) {
        emit saveFinished(false, QStringLiteral("lossy"), m_lossReason);
        return;
    }
    const QFileInfo target(FileIO::writeTarget(path));
    if (target.exists() && !target.isWritable()) {
        emit saveFinished(false, QStringLiteral("readonly"), FileIO::errorMessage(FileIO::Error::ReadOnly, path));
        return;
    }
    if (samePath && !force && m_disk.exists) {
        FileIO::DiskState now = FileIO::stat(path);
        if (now.exists && !now.sameAs(m_disk)) {
            now = FileIO::stat(path, true);
            if (now.hash != m_disk.hash) {
                emit saveFinished(false, QStringLiteral("conflict"),
                                  tr("«%1» foi alterado por outro programa desde que foi aberto.").arg(fileName()));
                return;
            }
        }
    }

    const QString textLF = contentForRecovery();
    qsizetype bad = -1;
    QByteArray bytes;
    if (!Encoding::encode(Encoding::fromLF(textLF, m_eol), m_encoding, m_bom, &bytes)) {
        Encoding::canEncode(textLF, m_encoding, &bad);
        const int line = bad >= 0 ? int(textLF.left(bad).count(QLatin1Char('\n'))) + 1 : 0;
        const QChar c = bad >= 0 && bad < textLF.size() ? textLF[bad] : QChar(u'?');
        emit saveFinished(false, QStringLiteral("encoding"),
                          tr("O caractere «%1» (linha %2) não existe em %3. Escolha outra codificação na barra "
                             "inferior (o UTF-8 aceita todos) e salve de novo.")
                              .arg(c).arg(line).arg(Encoding::displayName(m_encoding)));
        return;
    }

    const int rev = m_text->revision();
    m_saving = true;
    emit savingChanged();
    QPointer<Document> self(this);
    const QByteArray head = bytes.left(8192);
    const qint64 size = bytes.size();
    QThreadPool::globalInstance()->start([self, path, bytes, rev, head, size] {
        const FileIO::SaveResult r = FileIO::save(path, bytes);
        QMetaObject::invokeMethod(qApp, [self, r, path, rev, head, size] {
            if (!self)
                return;
            Document *d = self;
            d->m_saving = false;
            emit d->savingChanged();
            if (r.error != FileIO::Error::None) {
                emit d->saveFinished(false, QStringLiteral("error"), r.errorText);
                return;
            }
            const bool pathChanged = path != d->m_path;
            d->m_path = path;
            d->m_disk = r.disk;
            d->m_writable = true;
            d->m_lossy = false;
            d->m_lossReason.clear();
            d->m_fileSize = size;
            d->m_untitledNumber = 0;
            d->m_mixedEol = false;
            d->m_external.clear();
            d->m_formatDirty = false;
            if (d->m_text && d->m_text->revision() == rev)
                d->m_text->setModified(false);
            if (pathChanged) {
                d->m_head = head;
                emit d->fileChanged();
                if (d->m_languageAuto)
                    d->detectLanguage(head);
            }
            emit d->formatChanged();
            emit d->externalChangeChanged();
            emit d->readOnlyChanged();
            emit d->modifiedChanged();
            emit d->saved(path);
            emit d->saveFinished(true, QStringLiteral("ok"), QString());
        }, Qt::QueuedConnection);
    });
}

// ---------- Disco ----------

void Document::keepLocalVersion()
{
    if (m_path.isEmpty())
        return;
    m_disk = FileIO::stat(m_path, true);
    m_external.clear();
    m_formatDirty = true;           // o texto do editor não é mais o do disco
    emit externalChangeChanged();
    emit modifiedChanged();
}

void Document::checkDisk()
{
    if (m_path.isEmpty() || m_saving || m_state == QLatin1String("loading"))
        return;
    const bool writable = QFileInfo(FileIO::writeTarget(m_path)).isWritable();
    if (writable != m_writable && QFileInfo::exists(m_path)) {
        m_writable = writable;
        emit readOnlyChanged();
    }
    FileIO::DiskState now = FileIO::stat(m_path);
    QString ext;
    if (!now.exists) {
        if (m_disk.exists)
            ext = QStringLiteral("deleted");
    } else if (!now.sameAs(m_disk)) {
        now = FileIO::stat(m_path, true);
        if (!m_disk.hash.isEmpty() && now.hash == m_disk.hash) {
            m_disk = now;                   // só mudou a data (ex.: "touch")
        } else {
            ext = QStringLiteral("modified");
        }
    }
    if (ext == m_external)
        return;
    if (ext.isEmpty() && m_external == QLatin1String("deleted")) {
        // O arquivo voltou igual ao que tínhamos
        m_external.clear();
        emit externalChangeChanged();
        return;
    }
    m_external = ext;
    if (ext == QLatin1String("deleted") && m_state == QLatin1String("ready")) {
        m_formatDirty = true;           // fechar sem salvar perderia o texto
        emit modifiedChanged();
    }
    emit externalChangeChanged();
}
