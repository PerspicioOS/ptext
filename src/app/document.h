// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
#pragma once

#include "core/encoding.h"
#include "core/fileio.h"
#include "searchcontroller.h"

#include <QObject>
#include <QPointer>
#include <QQmlEngine>
#include <QTimer>

#include <memory>

class QTextDocument;
class PlainLayout;
class Highlighter;
class LineFileIndex;
class SearchController;
namespace KSyntaxHighlighting { class Repository; }

// Um documento aberto (uma aba): o texto, o arquivo de origem, a codificação, os finais de
// linha, a linguagem do destaque e o estado em relação ao disco.
//
// Abrir e salvar acontecem em threads de trabalho: a janela nunca congela, nem com arquivos
// grandes ou discos lentos. O texto fica num QTextDocument (desfazer/refazer, cursores) com o
// PlainLayout (layout leve) e o Highlighter (cores incrementais).
class Document : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Criado pelo DocumentManager")

    Q_PROPERTY(int uid READ uid CONSTANT)
    Q_PROPERTY(QString filePath READ filePath NOTIFY fileChanged)
    Q_PROPERTY(QString fileName READ fileName NOTIFY fileChanged)
    Q_PROPERTY(QString directory READ directory NOTIFY fileChanged)
    Q_PROPERTY(QString iconName READ iconName NOTIFY fileChanged)
    Q_PROPERTY(bool untitled READ untitled NOTIFY fileChanged)
    Q_PROPERTY(bool modified READ modified NOTIFY modifiedChanged)
    Q_PROPERTY(QString state READ state NOTIFY stateChanged)            // loading, ready, viewer, binary, error
    Q_PROPERTY(qreal progress READ progress NOTIFY progressChanged)
    Q_PROPERTY(QString errorText READ errorText NOTIFY stateChanged)
    Q_PROPERTY(bool saving READ saving NOTIFY savingChanged)

    Q_PROPERTY(QString encoding READ encoding NOTIFY formatChanged)
    Q_PROPERTY(bool bom READ bom NOTIFY formatChanged)
    Q_PROPERTY(QString encodingLabel READ encodingLabel NOTIFY formatChanged)
    Q_PROPERTY(bool encodingUncertain READ encodingUncertain NOTIFY formatChanged)
    Q_PROPERTY(QString lineEnding READ lineEnding NOTIFY formatChanged)
    Q_PROPERTY(bool mixedLineEndings READ mixedLineEndings NOTIFY formatChanged)

    Q_PROPERTY(QString language READ language NOTIFY languageChanged)          // nome da definição
    Q_PROPERTY(QString languageLabel READ languageLabel NOTIFY languageChanged)
    Q_PROPERTY(bool languageAutomatic READ languageAutomatic NOTIFY languageChanged)
    Q_PROPERTY(bool highlightActive READ highlightActive NOTIFY languageChanged)

    Q_PROPERTY(bool readOnly READ readOnly NOTIFY readOnlyChanged)              // edição bloqueada
    Q_PROPERTY(QString readOnlyReason READ readOnlyReason NOTIFY readOnlyChanged)
    Q_PROPERTY(bool fileWritable READ fileWritable NOTIFY readOnlyChanged)
    Q_PROPERTY(bool lossy READ lossy NOTIFY readOnlyChanged)                    // salvar por cima perderia dados
    Q_PROPERTY(bool largeFile READ largeFile NOTIFY stateChanged)               // recursos reduzidos
    Q_PROPERTY(bool canEditAnyway READ canEditAnyway NOTIFY stateChanged)
    Q_PROPERTY(qint64 fileSize READ fileSize NOTIFY stateChanged)
    Q_PROPERTY(QString externalChange READ externalChange NOTIFY externalChangeChanged)   // "", modified, deleted

    Q_PROPERTY(qint64 wordCount READ wordCount NOTIFY statsChanged)
    Q_PROPERTY(qint64 characterCount READ characterCount NOTIFY statsChanged)
    Q_PROPERTY(int lineCount READ lineCount NOTIFY statsChanged)
    Q_PROPERTY(SearchController *search READ search CONSTANT)

public:
    // Limites (bytes)
    static constexpr qint64 kViewerThreshold = 32ll * 1024 * 1024;     // acima: modo de visualização
    static constexpr qint64 kEditHardLimit = 256ll * 1024 * 1024;      // "Editar mesmo assim" até aqui
    static constexpr qint64 kHighlightLimit = 8ll * 1024 * 1024;       // acima: sem destaque
    static constexpr qint64 kRecoveryLimit = 32ll * 1024 * 1024;       // cópias de recuperação até aqui

    explicit Document(int uid, QObject *parent = nullptr);
    ~Document() override;

    static KSyntaxHighlighting::Repository *repository();

    int uid() const { return m_uid; }
    QString filePath() const { return m_path; }
    QString fileName() const;
    QString directory() const;
    QString iconName() const;
    bool untitled() const { return m_path.isEmpty(); }
    bool modified() const;
    QString state() const { return m_state; }
    qreal progress() const { return m_progress; }
    QString errorText() const { return m_error; }
    bool saving() const { return m_saving; }

    QString encoding() const { return m_encoding; }
    bool bom() const { return m_bom; }
    QString encodingLabel() const { return Encoding::displayName(m_encoding, m_bom); }
    bool encodingUncertain() const { return m_encodingUncertain; }
    QString lineEnding() const { return Encoding::lineEndingName(m_eol); }
    bool mixedLineEndings() const { return m_mixedEol; }

    QString language() const;
    QString languageLabel() const;
    bool languageAutomatic() const { return m_languageAuto; }
    bool highlightActive() const;

    bool readOnly() const;
    QString readOnlyReason() const;
    bool fileWritable() const { return m_writable; }
    bool lossy() const { return m_lossy; }
    bool largeFile() const { return m_largeFile; }
    bool canEditAnyway() const;
    qint64 fileSize() const { return m_fileSize; }
    QString externalChange() const { return m_external; }

    qint64 wordCount() const { return m_words; }
    qint64 characterCount() const { return m_chars; }
    int lineCount() const;
    SearchController *search() const { return m_search; }

    QTextDocument *textDocument() const { return m_text; }
    PlainLayout *layout() const { return m_layout; }
    Highlighter *highlighter() const { return m_highlighter; }
    std::shared_ptr<LineFileIndex> lineIndex() const { return m_index; }
    int longestLine() const { return m_longestLine; }
    void noteLineLength(int chars) { if (chars > m_longestLine) m_longestLine = chars; }

    // Estado da vista (guardado ao trocar de aba)
    struct ViewState { int anchor = 0; int position = 0; int topBlock = 0; qreal topOffset = 0; qreal hScroll = 0; };
    ViewState viewState() const { return m_view; }
    void setViewState(const ViewState &s) { m_view = s; }

    // Arquivo
    void initUntitled(int number, const QString &encoding, Encoding::LineEnding eol);
    void open(const QString &path, const QString &encoding = QString());
    void setNewFilePath(const QString &path);       // arquivo ainda inexistente (criado ao salvar)
    void restoreFromRecovery(const QString &path, const QString &title, const QString &content,
                             const QString &encoding, bool bom, const QString &eol, const QString &language,
                             const FileIO::DiskState &disk);
    Q_INVOKABLE void save();                         // resultado em saveFinished
    Q_INVOKABLE void saveAs(const QString &pathOrUrl);
    Q_INVOKABLE void forceSave();                    // salva mesmo com o arquivo alterado no disco
    Q_INVOKABLE void reload();                       // descarta as alterações
    Q_INVOKABLE void reloadWithEncoding(const QString &encoding);
    Q_INVOKABLE QString setSaveEncoding(const QString &encoding, bool bom);   // "" = ok; senão o motivo
    Q_INVOKABLE void setLineEndingName(const QString &eol);
    Q_INVOKABLE void setLanguageName(const QString &name);   // "" = automático
    Q_INVOKABLE void editAnyway();                   // arquivo grande: carregar para edição
    Q_INVOKABLE void openBinaryAnyway();             // arquivo binário: ver (só leitura)
    Q_INVOKABLE void keepLocalVersion();             // arquivo mudou no disco: ficar com o texto do editor
    Q_INVOKABLE void checkDisk();
    Q_INVOKABLE bool isEmptyUntitled() const;

    void setHighlightingAllowed(bool on);
    void setTheme(bool dark, const QColor &normalText);
    QString contentForRecovery() const;
    int revision() const;
    int untitledNumber() const { return m_untitledNumber; }
    FileIO::DiskState diskState() const { return m_disk; }
    QString displayTitle() const { return fileName(); }

signals:
    void fileChanged();
    void modifiedChanged();
    void stateChanged();
    void progressChanged();
    void savingChanged();
    void formatChanged();
    void languageChanged();
    void readOnlyChanged();
    void externalChangeChanged();
    void statsChanged();
    void textDocumentChanged();
    void loaded();
    // status: ok, needPath, conflict, encoding, readonly, lossy, error
    void saveFinished(bool ok, const QString &status, const QString &message);
    void saved(const QString &path);

private:
    struct LoadOutput;
    void startLoad(const QString &path, const QString &encoding, qint64 limit, bool keepView);
    void finishLoad(const std::shared_ptr<LoadOutput> &out, bool keepView);
    void setTextDocument(QTextDocument *doc);
    void setState(const QString &s);
    void startSave(const QString &path, bool force);
    void detectLanguage(const QByteArray &head);
    void applyLanguage();
    void scheduleStats();
    void updateStats();

    int m_uid;
    int m_untitledNumber = 0;
    QString m_path;
    QString m_state = QStringLiteral("ready");
    qreal m_progress = 0;
    QString m_error;
    bool m_saving = false;
    int m_loadGeneration = 0;

    QString m_encoding = QString::fromLatin1(Encoding::Utf8);
    bool m_bom = false;
    bool m_encodingUncertain = false;
    Encoding::LineEnding m_eol = Encoding::LineEnding::LF;
    bool m_mixedEol = false;

    QString m_languageName;              // definição em uso ("" = nenhuma)
    bool m_languageAuto = true;
    bool m_highlightAllowed = true;
    bool m_dark = false;

    bool m_writable = true;
    bool m_lossy = false;
    QString m_lossReason;
    bool m_binary = false;
    bool m_largeFile = false;
    qint64 m_fileSize = 0;
    QString m_external;
    bool m_formatDirty = false;          // codificação/final de linha mudados (conta como alteração)

    FileIO::DiskState m_disk;
    QTextDocument *m_text = nullptr;
    PlainLayout *m_layout = nullptr;
    Highlighter *m_highlighter = nullptr;
    std::shared_ptr<LineFileIndex> m_index;
    std::shared_ptr<std::atomic_bool> m_cancelLoad;
    int m_longestLine = 0;
    QByteArray m_head;                   // começo do arquivo (detecção de linguagem por conteúdo)

    qint64 m_words = 0;
    qint64 m_chars = 0;
    QTimer m_statsTimer;
    SearchController *m_search = nullptr;
    ViewState m_view;
};
