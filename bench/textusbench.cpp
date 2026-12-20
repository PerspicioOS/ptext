// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
//
// textusbench: medições do motor do Textus sem a janela (o mesmo código do aplicativo).
// Cada medição roda N vezes e mostra a mediana. Uso: textusbench [repetições]
#include "core/encoding.h"
#include "core/fileio.h"
#include "core/highlighter.h"
#include "core/plainlayout.h"
#include "core/searchengine.h"

#include <QElapsedTimer>
#include <QFile>
#include <QGuiApplication>
#include <QImage>
#include <QPainter>
#include <QTemporaryDir>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextDocument>

#include <KSyntaxHighlighting/Definition>
#include <KSyntaxHighlighting/Repository>
#include <KSyntaxHighlighting/Theme>

#include <algorithm>
#include <cstdio>
#include <functional>

namespace {

int g_runs = 5;

double median(QList<double> v)
{
    std::sort(v.begin(), v.end());
    return v.isEmpty() ? 0 : v.at(v.size() / 2);
}

double measure(const std::function<void()> &setup, const std::function<void()> &work)
{
    QList<double> times;
    for (int i = 0; i < g_runs; ++i) {
        if (setup) setup();
        QElapsedTimer t;
        t.start();
        work();
        times << t.nsecsElapsed() / 1e6;
    }
    return median(times);
}

long rssKb()
{
    QFile f(QStringLiteral("/proc/self/status"));
    f.open(QIODevice::ReadOnly);
    for (const QByteArray &l : f.readAll().split('\n'))
        if (l.startsWith("VmRSS"))
            return l.simplified().split(' ').value(1).toLong();
    return 0;
}

// Código C++ de verdade (repetido) para os testes com destaque
QByteArray makeCode(qint64 bytes)
{
    const QByteArray unit =
        "// Comentário com acentuação: ação, coração\n"
        "static int calcular(const QString &nome, int valor) {\n"
        "    if (valor > 10 && !nome.isEmpty()) { return valor * 2; }  /* bloco */\n"
        "    const char *texto = \"cadeia de caracteres\"; // fim\n"
        "    return valor + 0x1F;\n"
        "}\n\n";
    QByteArray out;
    out.reserve(bytes + unit.size());
    while (out.size() < bytes) out += unit;
    out.truncate(bytes);
    return out;
}

void install(QTextDocument *doc, PlainLayout **layout)
{
    *layout = new PlainLayout(doc);
    doc->setDocumentLayout(*layout);
    QFont f(QStringLiteral("DejaVu Sans Mono"));
    f.setPointSize(10);
    (*layout)->setFont(f);
}

}   // namespace

int main(int argc, char **argv)
{
    QGuiApplication app(argc, argv);
    if (argc > 1) g_runs = qMax(1, atoi(argv[1]));
    QTemporaryDir dir;
    std::printf("Textus %s - textusbench (mediana de %d execuções)\n\n", TEXTUS_VERSION, g_runs);

    // 1. Abrir arquivos: ler + decodificar + montar o documento
    for (qint64 mb : {1, 10, 50}) {
        const QString path = dir.filePath(QStringLiteral("f%1.cpp").arg(mb));
        QFile f(path);
        f.open(QIODevice::WriteOnly);
        f.write(makeCode(mb * 1024 * 1024));
        f.close();
        long rssBefore = 0, rssAfter = 0;
        const double ms = measure(nullptr, [&] {
            rssBefore = rssKb();
            const FileIO::LoadResult r = FileIO::load(path, QString(), 300ll << 20);
            QTextDocument doc;
            doc.setUndoRedoEnabled(false);
            doc.setPlainText(r.text);
            PlainLayout *l;
            install(&doc, &l);
            QTextBlock b = doc.firstBlock();
            for (int i = 0; i < 45 && b.isValid(); ++i, b = b.next()) l->layoutBlock(b);
            rssAfter = rssKb();
        });
        Q_UNUSED(rssBefore) Q_UNUSED(rssAfter)
        std::printf("Abrir %3lld MB (ler, decodificar, montar, medir a 1a tela): %8.1f ms\n", mb, ms);
    }

    // 2. Pesquisa e substituição em documento de 10 MB
    const QString big = QString::fromUtf8(makeCode(10 * 1024 * 1024));
    {
        const QRegularExpression plain = Search::build({QStringLiteral("valor"), false, false, false});
        qint64 total = 0;
        double ms = measure(nullptr, [&] { total = Search::findAll(big, plain, nullptr).total; });
        std::printf("\nPesquisa simples em 10 MB (\"valor\", %lld ocorrências): %8.1f ms\n", total, ms);
        const QRegularExpression rx = Search::build({QStringLiteral("\\b0x[0-9A-F]+\\b"), true, false, true});
        ms = measure(nullptr, [&] { total = Search::findAll(big, rx, nullptr).total; });
        std::printf("Expressão regular em 10 MB (%lld ocorrências):          %8.1f ms\n", total, ms);
        const QRegularExpression ww = Search::build({QStringLiteral("nome"), false, true, false});
        ms = measure(nullptr, [&] { total = Search::findAll(big, ww, nullptr).total; });
        std::printf("Palavra completa em 10 MB (%lld ocorrências):           %8.1f ms\n", total, ms);
    }
    {
        // Substituir todas: 20 000 ocorrências num documento de ~1 MB, um passo de desfazer
        const QString text = QString::fromUtf8(makeCode(1024 * 1024));
        QTextDocument doc;
        PlainLayout *l = nullptr;
        int count = 0;
        const double ms = measure([&] { doc.setPlainText(text); if (!l) install(&doc, &l); }, [&] {
            QString snap = doc.toRawText();
            snap.replace(QChar::ParagraphSeparator, QLatin1Char('\n'));
            const Search::Result r = Search::findAll(snap, Search::build({QStringLiteral("valor"), false, false, false}), nullptr);
            QTextCursor c(&doc);
            c.beginEditBlock();
            for (int i = int(r.matches.size()) - 1; i >= 0; --i) {
                c.setPosition(r.matches[i].start);
                c.setPosition(r.matches[i].start + r.matches[i].length, QTextCursor::KeepAnchor);
                c.insertText(QStringLiteral("quantia"));
            }
            c.endEditBlock();
            count = int(r.matches.size());
        });
        std::printf("Substituir todas (%d ocorrências em 1 MB):              %8.1f ms\n", count, ms);
    }

    // 3. Destaque de sintaxe
    KSyntaxHighlighting::Repository *repo = nullptr;
    const double repoMs = measure([&] { delete repo; repo = nullptr; }, [&] { repo = new KSyntaxHighlighting::Repository; });
    std::printf("\nCarregar o repositório de linguagens do KSyntaxHighlighting: %8.1f ms (%d linguagens)\n",
                repoMs, int(repo->definitions().size()));
    for (qint64 mb : {1, 8}) {
        const QString text = QString::fromUtf8(makeCode(mb * 1024 * 1024));
        QTextDocument doc;
        PlainLayout *l = nullptr;
        Highlighter *h = nullptr;
        double firstScreen = 0;
        int maxSlice = 0;
        const double ms = measure([&] {
            doc.setPlainText(text);
            if (!l) install(&doc, &l);
            delete h;
            h = new Highlighter(&doc, repo);
            h->setTheme(repo->defaultTheme());
        }, [&] {
            QElapsedTimer t;
            t.start();
            h->setDefinition(repo->definitionForName(QStringLiteral("C++")));
            h->ensureHighlighted(60);                 // a primeira tela
            firstScreen = t.nsecsElapsed() / 1e6;
            while (!h->isIdle()) {                    // o resto, em fatias de 6 ms
                QElapsedTimer s;
                s.start();
                h->process(6);
                maxSlice = qMax(maxSlice, int(s.elapsed()));
            }
        });
        std::printf("Destaque de %lld MB de C++: primeira tela %5.1f ms; documento todo %8.1f ms em fatias (maior fatia: %d ms)\n",
                    mb, firstScreen, ms, maxSlice);
        // Digitar com destaque: tecla + recolorir o que mudou
        QTextCursor c(doc.findBlockByNumber(doc.blockCount() / 2));
        QList<double> keys;
        for (int i = 0; i < 200; ++i) {
            QElapsedTimer t;
            t.start();
            c.insertText(i % 40 == 0 ? QStringLiteral("/*") : QStringLiteral("x"));
            h->ensureHighlighted(c.blockNumber() + 50);
            keys << t.nsecsElapsed() / 1e6;
        }
        std::printf("   tecla + recolorir a tela (200 teclas, inclui abrir comentários): mediana %.3f ms, pior %.2f ms\n",
                    median(keys), *std::max_element(keys.begin(), keys.end()));
    }

    // 4. Desenho de uma tela (1366×768) e tecla com desenho, em documento de 10 MB
    {
        QTextDocument doc;
        PlainLayout *l = nullptr;
        doc.setPlainText(big);
        install(&doc, &l);
        QImage img(1366, 700, QImage::Format_ARGB32_Premultiplied);
        auto paintScreen = [&](int top) {
            img.fill(Qt::transparent);
            QPainter p(&img);
            qreal y = 0;
            for (QTextBlock b = doc.findBlockByNumber(top); b.isValid() && y < img.height(); b = b.next()) {
                const int lines = l->layoutBlock(b);
                b.layout()->draw(&p, QPointF(50, y));
                y += lines * l->lineHeight();
            }
        };
        QList<double> frames;
        for (int i = 0; i < 60; ++i) {
            QElapsedTimer t;
            t.start();
            paintScreen(i * doc.blockCount() / 60);
            frames << t.nsecsElapsed() / 1e6;
        }
        std::printf("\nDesenhar uma tela em lugares diferentes de 10 MB (rolagem): mediana %.2f ms, pior %.2f ms\n",
                    median(frames), *std::max_element(frames.begin(), frames.end()));
        QTextCursor c(doc.findBlockByNumber(doc.blockCount() / 2));
        QList<double> keys;
        for (int i = 0; i < 200; ++i) {
            QElapsedTimer t;
            t.start();
            c.insertText(QStringLiteral("x"));
            paintScreen(c.blockNumber() - 10);
            keys << t.nsecsElapsed() / 1e6;
        }
        std::printf("Tecla + desenhar a tela em 10 MB (200 teclas): mediana %.2f ms, pior %.2f ms\n",
                    median(keys), *std::max_element(keys.begin(), keys.end()));
    }
    std::printf("\nMemória do processo no fim: %ld MB\n", rssKb() / 1024);
    return 0;
}
