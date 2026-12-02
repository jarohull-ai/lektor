#pragma once

#include <QObject>
#include <QProcess>
#include <QStringList>
#include <QTemporaryDir>
#include <QVariantList>
#include <memory>

class FilePicker;

struct GenerationTask {
    QString text;
    QString finalMp3;
    QString finalSrt;
};

class Backend : public QObject {
    Q_OBJECT

    Q_PROPERTY(QString outputDir READ outputDir WRITE setOutputDir NOTIFY settingsChanged)
    Q_PROPERTY(QString voice READ voice WRITE setVoice NOTIFY settingsChanged)
    Q_PROPERTY(bool currentVoiceIsPiper READ currentVoiceIsPiper NOTIFY settingsChanged)
    Q_PROPERTY(int ratePercent READ ratePercent WRITE setRatePercent NOTIFY settingsChanged)
    Q_PROPERTY(int pitchHz READ pitchHz WRITE setPitchHz NOTIFY settingsChanged)
    Q_PROPERTY(bool splitForShorts READ splitForShorts WRITE setSplitForShorts NOTIFY settingsChanged)
    Q_PROPERTY(int shortsMaxChars READ shortsMaxChars WRITE setShortsMaxChars NOTIFY settingsChanged)
    Q_PROPERTY(bool writeSubtitles READ writeSubtitles WRITE setWriteSubtitles NOTIFY settingsChanged)

    Q_PROPERTY(bool busy READ busy NOTIFY stateChanged)
    Q_PROPERTY(double progress READ progress NOTIFY stateChanged)
    Q_PROPERTY(QString statusText READ statusText NOTIFY stateChanged)
    Q_PROPERTY(QString errorText READ errorText NOTIFY stateChanged)

    Q_PROPERTY(QVariantList voices READ voices NOTIFY voicesChanged)
    Q_PROPERTY(QVariantList clips READ clips NOTIFY clipsChanged)
    Q_PROPERTY(int selectedClipCount READ selectedClipCount NOTIFY clipsChanged)
    Q_PROPERTY(QString nextPartTitle READ nextPartTitle NOTIFY clipsChanged)
    Q_PROPERTY(QString playingPath READ playingPath WRITE setPlayingPath NOTIFY playingPathChanged)

public:
    explicit Backend(const QString &configDir = {}, FilePicker *picker = nullptr,
                     const QString &voicesDir = {}, QObject *parent = nullptr);
    ~Backend() override;

    QString outputDir() const { return m_outputDir; }
    void setOutputDir(const QString &dir);

    QString voice() const { return m_voice; }
    void setVoice(const QString &voice);
    bool currentVoiceIsPiper() const { return isPiperVoice(m_voice); }

    int ratePercent() const { return m_ratePercent; }
    void setRatePercent(int percent);

    int pitchHz() const { return m_pitchHz; }
    void setPitchHz(int hz);

    bool splitForShorts() const { return m_splitForShorts; }
    void setSplitForShorts(bool enabled);

    int shortsMaxChars() const { return m_shortsMaxChars; }
    void setShortsMaxChars(int chars);

    bool writeSubtitles() const { return m_writeSubtitles; }
    void setWriteSubtitles(bool enabled);

    bool busy() const { return m_busy; }
    double progress() const { return m_progress; }
    QString statusText() const { return m_statusText; }
    QString errorText() const { return m_errorText; }

    QVariantList voices() const { return m_voices; }
    QVariantList clips() const { return m_clips; }
    int selectedClipCount() const;
    QString nextPartTitle() const;

    QString playingPath() const { return m_playingPath; }
    void setPlayingPath(const QString &path);

    Q_INVOKABLE void generate(const QString &title, const QString &text);
    Q_INVOKABLE void cancelWork();
    Q_INVOKABLE void mergeSelected(const QString &bookTitle, const QString &format);
    Q_INVOKABLE void refreshClips();
    Q_INVOKABLE void toggleClipSelected(int index);
    Q_INVOKABLE void selectAllClips(bool selected);
    Q_INVOKABLE void moveClip(int index, int delta);
    Q_INVOKABLE void deleteClip(int index);
    Q_INVOKABLE void chooseOutputDir();
    Q_INVOKABLE void importTextFile();
    Q_INVOKABLE void openOutputDir();
    Q_INVOKABLE void clearError();

    Q_INVOKABLE int previewChunkCount(const QString &text) const;
    Q_INVOKABLE QString previewDuration(const QString &text) const;
    Q_INVOKABLE int countWords(const QString &text) const;
    Q_INVOKABLE QString formatRateLabel(int percent) const;
    Q_INVOKABLE QString formatPitchLabel(int hz) const;
    Q_INVOKABLE QString formatTimeMs(qint64 ms) const;

    // Pure helpers tested directly by unit tests.
    static bool isPiperVoice(const QString &voiceId);
    static double piperLengthScale(int ratePercent);
    static QString sanitizeFileName(const QString &raw);
    static QStringList splitTextIntoChunks(const QString &text, int maxChars);
    static int estimateDurationSeconds(const QString &text, int ratePercent);
    static QString formatDuration(double seconds);
    static QStringList buildEdgeTtsArgs(const QString &textFile, const QString &voice,
                                        int ratePercent, int pitchHz,
                                        const QString &mediaFile, const QString &subtitleFile);
    static QStringList buildPiperArgs(const QString &modelPath, const QString &configPath,
                                      const QString &textFile, const QString &wavFile,
                                      int ratePercent);
    static QString buildChapterMetadata(const QList<QPair<QString, double>> &chapters,
                                        const QString &bookTitle);
    static QString findExecutable(const QString &name);

signals:
    void settingsChanged();
    void stateChanged();
    void voicesChanged();
    void clipsChanged();
    void playingPathChanged();
    void textImported(const QString &title, const QString &content);
    void generationFinished(const QString &firstFilePath);

private:
    void loadVoices();
    void loadSettings();
    void saveSettings();
    void setError(const QString &msg);
    void setStatus(const QString &msg);
    void runNextTask();
    void completeCurrentTask();
    void finishGeneration(bool ok, const QString &message);
    void finishMerge(bool ok, const QString &finalPath, const QString &errorMsg);
    double probeDuration(const QString &path) const;
    QString uniqueTargetPath(const QString &baseName, const QString &ext) const;
    QString piperModelPathForVoice(const QString &voiceId) const;

    QString m_configDir;
    QString m_voicesDir;
    FilePicker *m_picker = nullptr;

    QString m_outputDir;
    QString m_voice = "pl-PL-MarekNeural";
    int m_ratePercent = 0;
    int m_pitchHz = 0;
    bool m_splitForShorts = false;
    int m_shortsMaxChars = 750;
    bool m_writeSubtitles = true;

    bool m_busy = false;
    double m_progress = 0.0;
    QString m_statusText;
    QString m_errorText;

    QVariantList m_voices;
    QVariantList m_clips;
    QString m_playingPath;

    // Active generation / merge job state.
    QProcess m_process;
    std::unique_ptr<QTemporaryDir> m_tempDir;
    QList<GenerationTask> m_queue;
    int m_totalTasks = 0;
    int m_completedTasks = 0;
    QString m_currentTempWav;
    QString m_currentTempMp3;
    QString m_currentTempSrt;
    QString m_firstGeneratedPath;
    bool m_piperEncoding = false;
    bool m_merging = false;
    QString m_mergeTempOut;
    QString m_mergeFinalOut;
};
