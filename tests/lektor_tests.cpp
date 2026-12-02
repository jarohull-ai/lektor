#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QtTest>

#include "backend.h"
#include "theme.h"
#include "translator.h"

class LektorTests : public QObject {
    Q_OBJECT

private slots:
    void sanitizesPolishFileNames() {
        QCOMPARE(Backend::sanitizeFileName("Rozdział 01 — Żółć i Źródło!"), QString("Rozdzial_01_Zolc_i_Zrodlo"));
        QCOMPARE(Backend::sanitizeFileName("   "), QString("rozdzial"));
    }

    void splitsLongTextOnSentenceBoundaries() {
        const QString text =
            "Pierwsze zdanie jest krótkie i jasne. "
            "Drugie zdanie zawiera trochę więcej treści, żeby przetestować podział. "
            "Trzecie zdanie również powinno trafić do kolejnego fragmentu pod Shorts. "
            "Czwarte zdanie zamyka cały akapit bez ucinania słów.";

        const QStringList chunks = Backend::splitTextIntoChunks(text, 120);
        QVERIFY(chunks.size() >= 2);
        for (const QString &c : chunks) {
            QVERIFY(c.size() <= 120);
            QVERIFY(!c.isEmpty());
        }
        QVERIFY(chunks.first().endsWith('.'));
    }

    void estimatesAndFormatsDuration() {
        QCOMPARE(Backend::estimateDurationSeconds("", 0), 0);
        const int baseSec = Backend::estimateDurationSeconds(QString(725, 'a'), 0);
        const int fasterSec = Backend::estimateDurationSeconds(QString(725, 'a'), 25);
        QVERIFY(baseSec >= 45 && baseSec <= 55);
        QVERIFY(fasterSec < baseSec);
        QCOMPARE(Backend::formatDuration(65), QString("1:05"));
        QCOMPARE(Backend::formatDuration(3665), QString("1:01:05"));
    }

    void buildsSafeNegativeRateAndPitchArgs() {
        const QStringList args = Backend::buildEdgeTtsArgs(
            "/tmp/in.txt", "pl-PL-MarekNeural", -15, -6, "/tmp/out.mp3", "/tmp/out.srt");
        QVERIFY(args.contains("--rate=-15%"));
        QVERIFY(args.contains("--pitch=-6Hz"));
        QVERIFY(args.contains("--write-subtitles"));
        QVERIFY(args.contains("/tmp/out.srt"));
    }

    void supportsPiperVoicesAndLengthScale() {
        QVERIFY(Backend::isPiperVoice("piper:bass_high.onnx"));
        QVERIFY(!Backend::isPiperVoice("pl-PL-MarekNeural"));
        QCOMPARE(Backend::piperLengthScale(0), 1.0);
        QVERIFY(Backend::piperLengthScale(25) < 1.0);
        QVERIFY(Backend::piperLengthScale(-20) > 1.0);

        const QStringList args = Backend::buildPiperArgs(
            "/voices/bass_high.onnx", "/voices/bass_high.onnx.json", "/tmp/in.txt", "/tmp/out.wav", 20);
        QVERIFY(args.contains("-m"));
        QVERIFY(args.contains("/voices/bass_high.onnx"));
        QVERIFY(args.contains("-c"));
        QVERIFY(args.contains("/voices/bass_high.onnx.json"));
        QVERIFY(args.contains("--length-scale"));
        QVERIFY(args.contains("0.833"));

        QTemporaryDir cfgDir, voicesDir;
        write(voicesDir.filePath("bass_high.onnx"), "dummy");
        write(voicesDir.filePath("bass.onnx"), "dummy");
        Backend b(cfgDir.path(), nullptr, voicesDir.path());
        bool foundHigh = false;
        bool foundMed = false;
        for (const QVariant &v : b.voices()) {
            const QString id = v.toMap().value("id").toString();
            if (id == "piper:bass_high.onnx") foundHigh = true;
            if (id == "piper:bass.onnx") foundMed = true;
        }
        QVERIFY(foundHigh);
        QVERIFY(foundMed);
    }

    void buildsChapterMetadata() {
        const QList<QPair<QString, double>> chapters = {
            {"01_wstep", 12.5},
            {"02_rozdzial", 30.0},
        };
        const QString meta = Backend::buildChapterMetadata(chapters, "Moja Ksiazka");
        QVERIFY(meta.startsWith(";FFMETADATA1\n"));
        QVERIFY(meta.contains("title=Moja Ksiazka"));
        QVERIFY(meta.contains("START=0\nEND=12500\ntitle=01_wstep"));
        QVERIFY(meta.contains("START=12500\nEND=42500\ntitle=02_rozdzial"));
    }

    void persistsSettingsAtomically() {
        QTemporaryDir dir;
        {
            Backend b(dir.path());
            b.setVoice("pl-PL-ZofiaNeural");
            b.setRatePercent(10);
            b.setPitchHz(-4);
            b.setSplitForShorts(true);
            b.setShortsMaxChars(650);
            b.setWriteSubtitles(false);
        }
        Backend reloaded(dir.path());
        QCOMPARE(reloaded.voice(), QString("pl-PL-ZofiaNeural"));
        QCOMPARE(reloaded.ratePercent(), 10);
        QCOMPARE(reloaded.pitchHz(), -4);
        QCOMPARE(reloaded.splitForShorts(), true);
        QCOMPARE(reloaded.shortsMaxChars(), 650);
        QCOMPARE(reloaded.writeSubtitles(), false);
    }

    void themeFallsBack() {
        QTemporaryDir dir;
        Theme theme(dir.path());
        QCOMPARE(theme.accent(), QString("#FFD60A"));
        QCOMPARE(theme.accentForeground(), QString("black"));
    }

    void themeReadsAccent() {
        QTemporaryDir dir;
        QDir(dir.path()).mkpath("theme");
        write(dir.path() + "/theme/colors.toml", "accent = \"#112233\"\n");

        Theme theme(dir.path());
        QCOMPARE(theme.accent(), QString("#112233"));
        QCOMPARE(theme.accentForeground(), QString("white"));
    }

    void themeFollowsHyprlandRounding() {
        QTemporaryDir dir;
        const QString response = dir.filePath("response.json"), command = dir.filePath("hyprctl");
        write(command, "#!/bin/sh\ncat '" + response.toUtf8() + "'\n");
        QVERIFY(QFile::setPermissions(command, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));
        write(response, "{\"int\":0}");

        Theme theme(dir.path(), nullptr, command);
        QCOMPARE(theme.radius(), 0);
        write(response, "{\"int\":8}");
        QTRY_COMPARE(theme.radius(), 8);
    }

    void translatorFallsBackAndTranslatesPolishPlurals() {
        QTemporaryDir dir;
        Translator fallback(dir.path() + "/language", dir.path());
        QCOMPARE(fallback.language(), QString("en"));
        QVERIFY(fallback.translate("Main", "Generate Audio").isNull());

        write(dir.path() + "/language", "pl\n");
        write(dir.path() + "/pl.json",
              R"({"Generate Audio":"Generuj audio","%n saved parts":{"one":"%n zapisana część","few":"%n zapisane części","many":"%n zapisanych części","other":"%n zapisanych części"}})");

        Translator pl(dir.path() + "/language", dir.path());
        QCOMPARE(pl.language(), QString("pl"));
        QCOMPARE(pl.translate("Main", "Generate Audio"), QString("Generuj audio"));
        QCOMPARE(pl.translate("Main", "%n saved parts", nullptr, 1), QString("%n zapisana część"));
        QCOMPARE(pl.translate("Main", "%n saved parts", nullptr, 3), QString("%n zapisane części"));
        QCOMPARE(pl.translate("Main", "%n saved parts", nullptr, 5), QString("%n zapisanych części"));
    }

private:
    static void write(const QString &path, const QByteArray &contents) {
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(contents);
    }
};

QTEST_MAIN(LektorTests)
#include "lektor_tests.moc"
