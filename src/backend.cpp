#include "backend.h"
#include "filepicker.h"

#include <QDateTime>
#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSet>
#include <QStandardPaths>
#include <QUrl>
#include <algorithm>
#include <cmath>

Backend::Backend(const QString &configDir, FilePicker *picker, const QString &voicesDir, QObject *parent)
    : QObject(parent),
      m_configDir(configDir.isEmpty() ? QDir::homePath() + "/.config/lektor" : configDir),
      m_voicesDir(voicesDir.isEmpty() ? QDir::homePath() + "/.local/share/lektor/voices" : voicesDir),
      m_picker(picker),
      m_outputDir(QDir::homePath() + "/Audio/Lektor") {
    loadVoices();
    loadSettings();
    QDir().mkpath(m_outputDir);
    refreshClips();

    connect(&m_process, &QProcess::finished, this, [this](int exitCode, QProcess::ExitStatus exitStatus) {
        const QString errOut = QString::fromUtf8(m_process.readAllStandardError()).trimmed();
        if (m_merging) {
            if (exitStatus == QProcess::NormalExit && exitCode == 0 && QFileInfo::exists(m_mergeTempOut)) {
                QFile::remove(m_mergeFinalOut);
                if (QFile::rename(m_mergeTempOut, m_mergeFinalOut)) {
                    finishMerge(true, m_mergeFinalOut, {});
                } else {
                    finishMerge(false, {}, tr("Could not move merged file into output folder."));
                }
            } else {
                finishMerge(false, {}, errOut.isEmpty() ? tr("ffmpeg failed to merge audio.") : errOut);
            }
            return;
        }

        if (m_queue.isEmpty())
            return;

        // Piper generates WAV first; transcode to high-quality MP3 before moving into place.
        if (isPiperVoice(m_voice) && !m_piperEncoding) {
            if (exitStatus != QProcess::NormalExit || exitCode != 0 || !QFileInfo::exists(m_currentTempWav)) {
                QString detail = errOut;
                if (detail.size() > 300)
                    detail = detail.right(300);
                finishGeneration(false, detail.isEmpty() ? tr("piper failed to generate audio.") : detail);
                return;
            }
            const QString ffmpeg = findExecutable("ffmpeg");
            if (ffmpeg.isEmpty()) {
                finishGeneration(false, tr("ffmpeg was not found. Install ffmpeg to convert Piper WAV to MP3."));
                return;
            }
            m_piperEncoding = true;
            m_process.start(ffmpeg, {"-y", "-i", m_currentTempWav, "-c:a", "libmp3lame", "-q:a", "2", m_currentTempMp3});
            return;
        }

        if (m_piperEncoding) {
            QFile::remove(m_currentTempWav);
            m_currentTempWav.clear();
            m_piperEncoding = false;
        }

        if (exitStatus != QProcess::NormalExit || exitCode != 0 || !QFileInfo::exists(m_currentTempMp3)) {
            QString detail = errOut;
            if (detail.size() > 300)
                detail = detail.right(300);
            finishGeneration(false, detail.isEmpty() ? tr("Audio generation failed.") : detail);
            return;
        }

        completeCurrentTask();
    });

    connect(&m_process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError err) {
        if (!m_busy)
            return;
        if (err == QProcess::FailedToStart) {
            QString msg;
            if (m_merging || m_piperEncoding) {
                msg = tr("ffmpeg was not found. Install ffmpeg to process audio files.");
            } else if (isPiperVoice(m_voice)) {
                msg = tr("piper was not found. Install it with: uv tool install piper-tts");
            } else {
                msg = tr("edge-tts was not found. Install it with: uv tool install edge-tts");
            }
            if (m_merging)
                finishMerge(false, {}, msg);
            else
                finishGeneration(false, msg);
        }
    });
}

Backend::~Backend() {
    if (m_process.state() != QProcess::NotRunning) {
        m_process.kill();
        m_process.waitForFinished(1000);
    }
}

void Backend::loadVoices() {
    QVariantList list;

    // Auto-discover any local offline Piper ONNX models in ~/.local/share/lektor/voices/.
    QDir vdir(m_voicesDir);
    const QFileInfoList onnxFiles = vdir.entryInfoList({"*.onnx"}, QDir::Files | QDir::Readable, QDir::Name);
    QVariantList localPiper;
    for (const QFileInfo &fi : onnxFiles) {
        const QString fileName = fi.fileName();
        QString label;
        if (fileName == "bass_high.onnx")
            label = "Polski — Bass High (Piper offline ♂)";
        else if (fileName == "bass.onnx")
            label = "Polski — Bass Medium (Piper offline ♂)";
        else
            label = QString("Piper (offline) — %1").arg(fi.completeBaseName());

        QVariantMap entry{
            {"id", "piper:" + fileName},
            {"label", label},
            {"lang", "pl"},
            {"engine", "piper"},
        };
        if (fileName == "bass_high.onnx")
            localPiper.prepend(entry);
        else
            localPiper.append(entry);
    }

    list << QVariantMap{{"id", "pl-PL-MarekNeural"}, {"label", "Polski — Marek (Edge Neural ♂)"}, {"lang", "pl"}, {"engine", "edge"}}
         << QVariantMap{{"id", "pl-PL-ZofiaNeural"}, {"label", "Polski — Zofia (Edge Neural ♀)"}, {"lang", "pl"}, {"engine", "edge"}};
    list.append(localPiper);
    list << QVariantMap{{"id", "en-US-AndrewMultilingualNeural"}, {"label", "Multilingual — Andrew (EN/PL ♂)"}, {"lang", "multi"}, {"engine", "edge"}}
         << QVariantMap{{"id", "en-US-EmmaMultilingualNeural"}, {"label", "Multilingual — Emma (EN/PL ♀)"}, {"lang", "multi"}, {"engine", "edge"}}
         << QVariantMap{{"id", "en-US-BrianMultilingualNeural"}, {"label", "Multilingual — Brian (EN/PL ♂)"}, {"lang", "multi"}, {"engine", "edge"}}
         << QVariantMap{{"id", "en-US-AvaMultilingualNeural"}, {"label", "Multilingual — Ava (EN/PL ♀)"}, {"lang", "multi"}, {"engine", "edge"}}
         << QVariantMap{{"id", "en-GB-RyanNeural"}, {"label", "English (UK) — Ryan (♂)"}, {"lang", "en"}, {"engine", "edge"}}
         << QVariantMap{{"id", "en-GB-SoniaNeural"}, {"label", "English (UK) — Sonia (♀)"}, {"lang", "en"}, {"engine", "edge"}}
         << QVariantMap{{"id", "de-DE-ConradNeural"}, {"label", "Deutsch — Conrad (♂)"}, {"lang", "de"}, {"engine", "edge"}}
         << QVariantMap{{"id", "de-DE-KatjaNeural"}, {"label", "Deutsch — Katja (♀)"}, {"lang", "de"}, {"engine", "edge"}};

    if (list != m_voices) {
        m_voices = list;
        emit voicesChanged();
    }
}

void Backend::setOutputDir(const QString &dir) {
    const QString cleaned = QDir::cleanPath(dir.trimmed());
    if (cleaned.isEmpty() || cleaned == m_outputDir)
        return;
    m_outputDir = cleaned;
    QDir().mkpath(m_outputDir);
    saveSettings();
    emit settingsChanged();
    refreshClips();
}

void Backend::setVoice(const QString &voice) {
    const QString cleaned = voice.trimmed();
    if (cleaned.isEmpty() || cleaned == m_voice)
        return;
    m_voice = cleaned;
    saveSettings();
    emit settingsChanged();
}

void Backend::setRatePercent(int percent) {
    const int clamped = std::clamp(percent, -30, 40);
    if (clamped == m_ratePercent)
        return;
    m_ratePercent = clamped;
    saveSettings();
    emit settingsChanged();
}

void Backend::setPitchHz(int hz) {
    const int clamped = std::clamp(hz, -20, 20);
    if (clamped == m_pitchHz)
        return;
    m_pitchHz = clamped;
    saveSettings();
    emit settingsChanged();
}

void Backend::setSplitForShorts(bool enabled) {
    if (enabled == m_splitForShorts)
        return;
    m_splitForShorts = enabled;
    saveSettings();
    emit settingsChanged();
}

void Backend::setShortsMaxChars(int chars) {
    const int clamped = std::clamp(chars, 300, 1500);
    if (clamped == m_shortsMaxChars)
        return;
    m_shortsMaxChars = clamped;
    saveSettings();
    emit settingsChanged();
}

void Backend::setWriteSubtitles(bool enabled) {
    if (enabled == m_writeSubtitles)
        return;
    m_writeSubtitles = enabled;
    saveSettings();
    emit settingsChanged();
}

void Backend::setPlayingPath(const QString &path) {
    if (path == m_playingPath)
        return;
    m_playingPath = path;
    emit playingPathChanged();
}

int Backend::selectedClipCount() const {
    int count = 0;
    for (const QVariant &v : m_clips) {
        if (v.toMap().value("selected").toBool())
            ++count;
    }
    return count;
}

QString Backend::nextPartTitle() const {
    int maxNum = 0;
    static const QRegularExpression leadingNum("^(\\d+)[_\\-\\s]");
    for (const QVariant &v : m_clips) {
        const QString name = v.toMap().value("name").toString();
        const auto m = leadingNum.match(name);
        if (m.hasMatch())
            maxNum = std::max(maxNum, m.captured(1).toInt());
    }
    const int next = maxNum > 0 ? maxNum + 1 : m_clips.size() + 1;
    return QString("%1_rozdzial").arg(next, 2, 10, QLatin1Char('0'));
}

bool Backend::isPiperVoice(const QString &voiceId) {
    return voiceId.startsWith("piper:");
}

double Backend::piperLengthScale(int ratePercent) {
    const double speed = std::max(0.5, 1.0 + static_cast<double>(ratePercent) / 100.0);
    return std::clamp(1.0 / speed, 0.5, 2.0);
}

QString Backend::piperModelPathForVoice(const QString &voiceId) const {
    if (!isPiperVoice(voiceId))
        return {};
    const QString rel = voiceId.mid(6);
    if (rel.contains('/') || rel.contains(".."))
        return {};
    return m_voicesDir + "/" + rel;
}

QString Backend::findExecutable(const QString &name) {
    const QString found = QStandardPaths::findExecutable(name);
    if (!found.isEmpty())
        return found;
    // Desktop launchers often omit ~/.local/bin where uv tool installs edge-tts and piper.
    const QString localBin = QDir::homePath() + "/.local/bin/" + name;
    if (QFileInfo(localBin).isExecutable())
        return localBin;
    return {};
}

void Backend::generate(const QString &title, const QString &text) {
    if (m_busy)
        return;
    clearError();

    const QString cleanedText = text.trimmed();
    if (cleanedText.isEmpty()) {
        setError(tr("Paste chapter text before generating audio."));
        return;
    }

    const bool usePiper = isPiperVoice(m_voice);
    if (usePiper) {
        if (findExecutable("piper").isEmpty()) {
            setError(tr("piper was not found. Install it with: uv tool install piper-tts"));
            return;
        }
        if (findExecutable("ffmpeg").isEmpty()) {
            setError(tr("ffmpeg was not found. Install ffmpeg to convert Piper WAV to MP3."));
            return;
        }
        const QString modelPath = piperModelPathForVoice(m_voice);
        if (!QFileInfo::exists(modelPath)) {
            setError(tr("Piper voice model not found: %1").arg(modelPath));
            return;
        }
    } else if (findExecutable("edge-tts").isEmpty()) {
        setError(tr("edge-tts was not found. Install it with: uv tool install edge-tts"));
        return;
    }

    QDir().mkpath(m_outputDir);
    const QString baseSlug = sanitizeFileName(title.trimmed().isEmpty() ? nextPartTitle() : title);
    const QStringList chunks = m_splitForShorts
        ? splitTextIntoChunks(cleanedText, m_shortsMaxChars)
        : QStringList{cleanedText};

    if (chunks.isEmpty()) {
        setError(tr("No readable text found."));
        return;
    }

    m_queue.clear();
    for (int i = 0; i < chunks.size(); ++i) {
        const QString partBase = chunks.size() == 1
            ? baseSlug
            : QString("%1_cz%2").arg(baseSlug).arg(i + 1, 2, 10, QLatin1Char('0'));
        const QString finalMp3 = uniqueTargetPath(partBase, "mp3");
        const QString finalSrt = (!usePiper && m_writeSubtitles)
            ? finalMp3.left(finalMp3.size() - 4) + ".srt"
            : QString();
        m_queue.append({chunks.at(i), finalMp3, finalSrt});
    }

    m_tempDir = std::make_unique<QTemporaryDir>();
    if (!m_tempDir->isValid()) {
        setError(tr("Could not create a temporary working directory."));
        return;
    }

    m_merging = false;
    m_piperEncoding = false;
    m_busy = true;
    m_totalTasks = m_queue.size();
    m_completedTasks = 0;
    m_progress = 0.0;
    m_firstGeneratedPath.clear();
    emit stateChanged();

    runNextTask();
}

void Backend::runNextTask() {
    if (m_queue.isEmpty() || !m_tempDir)
        return;

    const GenerationTask &task = m_queue.first();
    const int idx = m_completedTasks + 1;
    setStatus(tr("Generating part %1 of %2...").arg(idx).arg(m_totalTasks));

    const QString txtPath = m_tempDir->filePath(QString("part_%1.txt").arg(idx));
    QFile txtFile(txtPath);
    if (!txtFile.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        finishGeneration(false, tr("Could not write temporary text file."));
        return;
    }
    txtFile.write((task.text + "\n").toUtf8());
    txtFile.close();

    // Write temp output in the target directory so rename() is atomic on the same filesystem.
    m_currentTempMp3 = task.finalMp3 + ".tmp.mp3";
    m_currentTempSrt = task.finalSrt.isEmpty() ? QString() : task.finalSrt + ".tmp.srt";
    m_currentTempWav.clear();
    m_piperEncoding = false;

    if (isPiperVoice(m_voice)) {
        m_currentTempWav = m_tempDir->filePath(QString("part_%1.wav").arg(idx));
        const QString modelPath = piperModelPathForVoice(m_voice);
        const QString configPath = QFileInfo::exists(modelPath + ".json") ? modelPath + ".json" : QString();
        const QStringList args = buildPiperArgs(modelPath, configPath, txtPath, m_currentTempWav, m_ratePercent);
        m_process.start(findExecutable("piper"), args);
    } else {
        const QStringList args = buildEdgeTtsArgs(txtPath, m_voice, m_ratePercent, m_pitchHz,
                                                  m_currentTempMp3, m_currentTempSrt);
        m_process.start(findExecutable("edge-tts"), args);
    }
}

void Backend::completeCurrentTask() {
    const GenerationTask done = m_queue.takeFirst();
    QFile::remove(done.finalMp3);
    if (!QFile::rename(m_currentTempMp3, done.finalMp3)) {
        finishGeneration(false, tr("Could not save %1.").arg(QFileInfo(done.finalMp3).fileName()));
        return;
    }
    if (!done.finalSrt.isEmpty() && QFileInfo::exists(m_currentTempSrt)) {
        QFile::remove(done.finalSrt);
        QFile::rename(m_currentTempSrt, done.finalSrt);
    }

    if (m_firstGeneratedPath.isEmpty())
        m_firstGeneratedPath = done.finalMp3;

    ++m_completedTasks;
    m_progress = m_totalTasks > 0 ? static_cast<double>(m_completedTasks) / m_totalTasks : 1.0;
    emit stateChanged();

    if (m_queue.isEmpty()) {
        finishGeneration(true, tr("Generated %n audio parts", "", m_completedTasks));
    } else {
        runNextTask();
    }
}

void Backend::finishGeneration(bool ok, const QString &message) {
    if (!ok) {
        if (!m_currentTempWav.isEmpty())
            QFile::remove(m_currentTempWav);
        QFile::remove(m_currentTempMp3);
        if (!m_currentTempSrt.isEmpty())
            QFile::remove(m_currentTempSrt);
        m_queue.clear();
        setError(message);
        setStatus({});
    } else {
        setStatus(message);
    }

    m_tempDir.reset();
    m_piperEncoding = false;
    m_busy = false;
    if (ok)
        m_progress = 1.0;
    emit stateChanged();
    refreshClips();

    if (ok && !m_firstGeneratedPath.isEmpty()) {
        setPlayingPath(m_firstGeneratedPath);
        emit generationFinished(m_firstGeneratedPath);
    }
}

void Backend::cancelWork() {
    if (!m_busy)
        return;

    m_queue.clear();
    if (m_process.state() != QProcess::NotRunning) {
        m_process.kill();
        m_process.waitForFinished(1000);
    }
    if (!m_currentTempWav.isEmpty())
        QFile::remove(m_currentTempWav);
    if (!m_currentTempMp3.isEmpty())
        QFile::remove(m_currentTempMp3);
    if (!m_currentTempSrt.isEmpty())
        QFile::remove(m_currentTempSrt);
    if (!m_mergeTempOut.isEmpty())
        QFile::remove(m_mergeTempOut);

    m_tempDir.reset();
    m_piperEncoding = false;
    m_busy = false;
    m_merging = false;
    m_progress = 0.0;
    setStatus(tr("Cancelled."));
    emit stateChanged();
}

void Backend::mergeSelected(const QString &bookTitle, const QString &format) {
    if (m_busy)
        return;
    clearError();

    const QString ffmpeg = findExecutable("ffmpeg");
    if (ffmpeg.isEmpty()) {
        setError(tr("ffmpeg was not found. Install ffmpeg to merge audio files."));
        return;
    }

    QList<QVariantMap> chosen;
    for (const QVariant &v : m_clips) {
        const QVariantMap m = v.toMap();
        if (m.value("selected").toBool())
            chosen.append(m);
    }
    if (chosen.size() < 2) {
        setError(tr("Select at least 2 audio parts to combine."));
        return;
    }

    m_tempDir = std::make_unique<QTemporaryDir>();
    if (!m_tempDir->isValid()) {
        setError(tr("Could not create a temporary working directory."));
        return;
    }

    const QString concatPath = m_tempDir->filePath("concat.txt");
    QFile concatFile(concatPath);
    if (!concatFile.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        setError(tr("Could not prepare merge list."));
        return;
    }

    QList<QPair<QString, double>> chapters;
    for (const QVariantMap &clip : chosen) {
        QString escaped = clip.value("path").toString();
        escaped.replace('\'', "'\\''");
        concatFile.write(QString("file '%1'\n").arg(escaped).toUtf8());

        const QString chapterName = QFileInfo(clip.value("name").toString()).completeBaseName();
        double dur = clip.value("durationSec").toDouble();
        if (dur <= 0.0)
            dur = probeDuration(clip.value("path").toString());
        chapters.append({chapterName, dur});
    }
    concatFile.close();

    const QString ext = (format.toLower() == "mp3") ? "mp3" : "m4b";
    const QString slug = sanitizeFileName(bookTitle.trimmed().isEmpty() ? "audiobook" : bookTitle);
    m_mergeFinalOut = uniqueTargetPath(slug, ext);
    m_mergeTempOut = m_mergeFinalOut + ".tmp." + ext;

    QStringList args;
    args << "-y" << "-f" << "concat" << "-safe" << "0" << "-i" << concatPath;

    if (ext == "m4b") {
        const QString metaPath = m_tempDir->filePath("chapters.txt");
        QFile metaFile(metaPath);
        if (metaFile.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
            metaFile.write(buildChapterMetadata(chapters, bookTitle.trimmed().isEmpty() ? slug : bookTitle.trimmed()).toUtf8());
            metaFile.close();
            args << "-i" << metaPath << "-map_metadata" << "1" << "-map_chapters" << "1";
        }
        args << "-map" << "0:a" << "-c:a" << "aac" << "-b:a" << "96k" << "-movflags" << "+faststart" << "-f" << "mp4" << m_mergeTempOut;
    } else {
        args << "-c:a" << "libmp3lame" << "-q:a" << "3" << m_mergeTempOut;
    }

    m_merging = true;
    m_busy = true;
    m_progress = 0.5;
    setStatus(tr("Combining %n parts into %1...", "", chosen.size()).arg(QFileInfo(m_mergeFinalOut).fileName()));
    emit stateChanged();

    m_process.start(ffmpeg, args);
}

void Backend::finishMerge(bool ok, const QString &finalPath, const QString &errorMsg) {
    if (!ok) {
        QFile::remove(m_mergeTempOut);
        setError(errorMsg);
        setStatus({});
    } else {
        setStatus(tr("Saved %1").arg(QFileInfo(finalPath).fileName()));
    }

    m_tempDir.reset();
    m_merging = false;
    m_busy = false;
    m_progress = ok ? 1.0 : 0.0;
    emit stateChanged();
    refreshClips();

    if (ok && !finalPath.isEmpty())
        setPlayingPath(finalPath);
}

void Backend::refreshClips() {
    loadVoices();

    // Preserve custom user order and selection state across refreshes.
    QHash<QString, bool> previousSelected;
    QStringList previousOrder;
    for (const QVariant &v : m_clips) {
        const QVariantMap m = v.toMap();
        const QString p = m.value("path").toString();
        previousSelected.insert(p, m.value("selected").toBool());
        previousOrder.append(p);
    }

    QDir dir(m_outputDir);
    const QFileInfoList entries = dir.entryInfoList(
        {"*.mp3", "*.m4b"}, QDir::Files | QDir::Readable, QDir::Name);

    QHash<QString, QVariantMap> byPath;
    QStringList diskOrder;
    for (const QFileInfo &fi : entries) {
        if (fi.fileName().contains(".tmp."))
            continue;
        const QString path = fi.absoluteFilePath();
        const QString ext = fi.suffix().toLower();
        const QString srtPath = fi.absolutePath() + "/" + fi.completeBaseName() + ".srt";
        const double dur = probeDuration(path);
        const bool defaultSelected = (ext == "mp3");
        const bool selected = previousSelected.contains(path) ? previousSelected.value(path) : defaultSelected;

        QVariantMap item;
        item.insert("name", fi.fileName());
        item.insert("path", path);
        item.insert("ext", ext.toUpper());
        item.insert("srtPath", srtPath);
        item.insert("hasSrt", QFileInfo::exists(srtPath));
        item.insert("durationSec", dur);
        item.insert("durationText", dur > 0.0 ? formatDuration(dur) : "--:--");
        item.insert("sizeText", QString::number(fi.size() / 1024.0 / 1024.0, 'f', 2) + " MB");
        item.insert("selected", selected);
        byPath.insert(path, item);
        diskOrder.append(path);
    }

    QVariantList nextList;
    QSet<QString> added;
    for (const QString &p : previousOrder) {
        if (byPath.contains(p)) {
            nextList.append(byPath.value(p));
            added.insert(p);
        }
    }
    for (const QString &p : diskOrder) {
        if (!added.contains(p))
            nextList.append(byPath.value(p));
    }

    m_clips = nextList;
    emit clipsChanged();
}

void Backend::toggleClipSelected(int index) {
    if (index < 0 || index >= m_clips.size())
        return;
    QVariantMap item = m_clips.at(index).toMap();
    item.insert("selected", !item.value("selected").toBool());
    m_clips[index] = item;
    emit clipsChanged();
}

void Backend::selectAllClips(bool selected) {
    for (int i = 0; i < m_clips.size(); ++i) {
        QVariantMap item = m_clips.at(i).toMap();
        if (selected && item.value("ext").toString() == "M4B") {
            item.insert("selected", false);
        } else {
            item.insert("selected", selected);
        }
        m_clips[i] = item;
    }
    emit clipsChanged();
}

void Backend::moveClip(int index, int delta) {
    const int target = index + delta;
    if (index < 0 || index >= m_clips.size() || target < 0 || target >= m_clips.size())
        return;
    m_clips.swapItemsAt(index, target);
    emit clipsChanged();
}

void Backend::deleteClip(int index) {
    if (index < 0 || index >= m_clips.size())
        return;
    const QVariantMap item = m_clips.at(index).toMap();
    const QString path = item.value("path").toString();
    const QString srtPath = item.value("srtPath").toString();
    if (m_playingPath == path)
        setPlayingPath({});
    QFile::remove(path);
    if (!srtPath.isEmpty() && QFileInfo::exists(srtPath))
        QFile::remove(srtPath);
    refreshClips();
}

void Backend::chooseOutputDir() {
    if (!m_picker)
        return;
    m_picker->pickDirectory(tr("Choose output folder"), m_outputDir, [this](const QString &picked) {
        if (!picked.isEmpty())
            setOutputDir(picked);
    });
}

void Backend::importTextFile() {
    if (!m_picker)
        return;
    m_picker->pickTextFile(tr("Import text chapter"), QDir::homePath(), [this](const QString &picked) {
        if (picked.isEmpty())
            return;
        QFile file(picked);
        if (!file.open(QIODevice::ReadOnly)) {
            setError(tr("Could not read %1.").arg(QFileInfo(picked).fileName()));
            return;
        }
        clearError();
        const QString content = QString::fromUtf8(file.readAll());
        const QString title = QFileInfo(picked).completeBaseName();
        emit textImported(title, content);
    });
}

void Backend::openOutputDir() {
    QDir().mkpath(m_outputDir);
    QDesktopServices::openUrl(QUrl::fromLocalFile(m_outputDir));
}

void Backend::clearError() {
    if (m_errorText.isEmpty())
        return;
    m_errorText.clear();
    emit stateChanged();
}

int Backend::previewChunkCount(const QString &text) const {
    const QString trimmed = text.trimmed();
    if (trimmed.isEmpty())
        return 0;
    if (!m_splitForShorts)
        return 1;
    return splitTextIntoChunks(trimmed, m_shortsMaxChars).size();
}

QString Backend::previewDuration(const QString &text) const {
    const int sec = estimateDurationSeconds(text, m_ratePercent);
    return formatDuration(sec);
}

int Backend::countWords(const QString &text) const {
    const QString trimmed = text.trimmed();
    if (trimmed.isEmpty())
        return 0;
    static const QRegularExpression ws("\\s+");
    return trimmed.split(ws, Qt::SkipEmptyParts).size();
}

QString Backend::formatRateLabel(int percent) const {
    return (percent >= 0 ? "+" : "") + QString::number(percent) + "%";
}

QString Backend::formatPitchLabel(int hz) const {
    return (hz >= 0 ? "+" : "") + QString::number(hz) + "Hz";
}

QString Backend::formatTimeMs(qint64 ms) const {
    if (ms < 0)
        return "0:00";
    return formatDuration(static_cast<double>(ms) / 1000.0);
}

QString Backend::sanitizeFileName(const QString &raw) {
    QString s = raw.trimmed();
    static const QList<QPair<QString, QString>> map = {
        {"ą", "a"}, {"ć", "c"}, {"ę", "e"}, {"ł", "l"}, {"ń", "n"}, {"ó", "o"}, {"ś", "s"}, {"ź", "z"}, {"ż", "z"},
        {"Ą", "A"}, {"Ć", "C"}, {"Ę", "E"}, {"Ł", "L"}, {"Ń", "N"}, {"Ó", "O"}, {"Ś", "S"}, {"Ź", "Z"}, {"Ż", "Z"},
    };
    for (const auto &pair : map)
        s.replace(pair.first, pair.second);

    s.replace(QRegularExpression("[^A-Za-z0-9_\\-]+"), "_");
    s.replace(QRegularExpression("_+"), "_");
    s.remove(QRegularExpression("^_+|_+$"));
    if (s.isEmpty())
        return "rozdzial";
    return s.left(80);
}

QStringList Backend::splitTextIntoChunks(const QString &text, int maxChars) {
    const QString cleaned = text.trimmed();
    if (cleaned.isEmpty())
        return {};
    const int limit = std::max(100, maxChars);
    if (cleaned.size() <= limit)
        return {cleaned};

    QStringList result;
    const QStringList paragraphs = cleaned.split(QRegularExpression("\\n\\s*\\n+"), Qt::SkipEmptyParts);
    QString current;

    auto flush = [&]() {
        const QString t = current.trimmed();
        if (!t.isEmpty())
            result.append(t);
        current.clear();
    };

    static const QRegularExpression sentenceSplit("(?<=[.!?…])\\s+");

    for (const QString &paraRaw : paragraphs) {
        const QString para = paraRaw.trimmed();
        if (para.isEmpty())
            continue;

        if (!current.isEmpty() && current.size() + 2 + para.size() <= limit) {
            current += "\n\n" + para;
            continue;
        }

        if (para.size() <= limit) {
            flush();
            current = para;
            continue;
        }

        const QStringList sentences = para.split(sentenceSplit, Qt::SkipEmptyParts);
        for (const QString &sentRaw : sentences) {
            const QString sent = sentRaw.trimmed();
            if (sent.isEmpty())
                continue;

            if (!current.isEmpty() && current.size() + 1 + sent.size() <= limit) {
                current += " " + sent;
                continue;
            }
            if (sent.size() <= limit) {
                flush();
                current = sent;
                continue;
            }

            flush();
            const QStringList words = sent.split(QRegularExpression("\\s+"), Qt::SkipEmptyParts);
            for (const QString &w : words) {
                if (!current.isEmpty() && current.size() + 1 + w.size() > limit)
                    flush();
                current = current.isEmpty() ? w : current + " " + w;
            }
            flush();
        }
    }
    flush();
    return result;
}

int Backend::estimateDurationSeconds(const QString &text, int ratePercent) {
    const QString trimmed = text.trimmed();
    if (trimmed.isEmpty())
        return 0;
    const double speedFactor = std::max(0.5, 1.0 + static_cast<double>(ratePercent) / 100.0);
    const double charsPerSec = 14.5 * speedFactor;
    return std::max(1, static_cast<int>(std::round(trimmed.size() / charsPerSec)));
}

QString Backend::formatDuration(double seconds) {
    const int total = std::max(0, static_cast<int>(std::round(seconds)));
    const int h = total / 3600;
    const int m = (total % 3600) / 60;
    const int s = total % 60;
    if (h > 0)
        return QString("%1:%2:%3").arg(h).arg(m, 2, 10, QLatin1Char('0')).arg(s, 2, 10, QLatin1Char('0'));
    return QString("%1:%2").arg(m).arg(s, 2, 10, QLatin1Char('0'));
}

QStringList Backend::buildEdgeTtsArgs(const QString &textFile, const QString &voice,
                                      int ratePercent, int pitchHz,
                                      const QString &mediaFile, const QString &subtitleFile) {
    const QString rate = QString("%1%2%").arg(ratePercent >= 0 ? "+" : "").arg(ratePercent);
    const QString pitch = QString("%1%2Hz").arg(pitchHz >= 0 ? "+" : "").arg(pitchHz);

    QStringList args{
        "--file", textFile,
        "--voice", voice,
        "--rate=" + rate,
        "--pitch=" + pitch,
        "--write-media", mediaFile,
        "--no-progress",
    };
    if (!subtitleFile.isEmpty())
        args << "--write-subtitles" << subtitleFile;
    return args;
}

QStringList Backend::buildPiperArgs(const QString &modelPath, const QString &configPath,
                                    const QString &textFile, const QString &wavFile,
                                    int ratePercent) {
    QStringList args{
        "-m", modelPath,
        "-i", textFile,
        "-f", wavFile,
        "--length-scale", QString::number(piperLengthScale(ratePercent), 'f', 3),
        "--sentence-silence", "0.25",
    };
    if (!configPath.isEmpty())
        args << "-c" << configPath;
    return args;
}

QString Backend::buildChapterMetadata(const QList<QPair<QString, double>> &chapters,
                                      const QString &bookTitle) {
    auto escapeMeta = [](QString v) {
        v.replace('\\', "\\\\");
        v.replace('=', "\\=");
        v.replace(';', "\\;");
        v.replace('#', "\\#");
        v.replace('\n', " ");
        return v;
    };

    QString out = ";FFMETADATA1\n";
    out += "title=" + escapeMeta(bookTitle) + "\n";
    qint64 cursorMs = 0;
    for (const auto &ch : chapters) {
        const qint64 durMs = std::max<qint64>(1000, static_cast<qint64>(std::round(ch.second * 1000.0)));
        out += "\n[CHAPTER]\n";
        out += "TIMEBASE=1/1000\n";
        out += QString("START=%1\n").arg(cursorMs);
        out += QString("END=%1\n").arg(cursorMs + durMs);
        out += "title=" + escapeMeta(ch.first) + "\n";
        cursorMs += durMs;
    }
    return out;
}

double Backend::probeDuration(const QString &path) const {
    const QString ffprobe = findExecutable("ffprobe");
    if (ffprobe.isEmpty())
        return 0.0;
    QProcess proc;
    proc.start(ffprobe, {"-v", "error", "-show_entries", "format=duration",
                         "-of", "default=noprint_wrappers=1:nokey=1", path});
    if (!proc.waitForFinished(2000) || proc.exitCode() != 0)
        return 0.0;
    bool ok = false;
    const double val = QString::fromUtf8(proc.readAllStandardOutput()).trimmed().toDouble(&ok);
    return ok && std::isfinite(val) ? val : 0.0;
}

QString Backend::uniqueTargetPath(const QString &baseName, const QString &ext) const {
    QString candidate = m_outputDir + "/" + baseName + "." + ext;
    if (!QFileInfo::exists(candidate))
        return candidate;
    for (int i = 2; i < 1000; ++i) {
        candidate = QString("%1/%2_%3.%4").arg(m_outputDir, baseName).arg(i).arg(ext);
        if (!QFileInfo::exists(candidate))
            return candidate;
    }
    return m_outputDir + "/" + baseName + "_" + QString::number(QDateTime::currentSecsSinceEpoch()) + "." + ext;
}

void Backend::loadSettings() {
    QFile file(m_configDir + "/settings.json");
    if (!file.open(QIODevice::ReadOnly))
        return;
    const QJsonObject obj = QJsonDocument::fromJson(file.readAll()).object();
    if (obj.contains("outputDir") && !obj.value("outputDir").toString().isEmpty())
        m_outputDir = obj.value("outputDir").toString();
    if (obj.contains("voice") && !obj.value("voice").toString().isEmpty())
        m_voice = obj.value("voice").toString();
    if (obj.contains("ratePercent"))
        m_ratePercent = std::clamp(obj.value("ratePercent").toInt(0), -30, 40);
    if (obj.contains("pitchHz"))
        m_pitchHz = std::clamp(obj.value("pitchHz").toInt(0), -20, 20);
    if (obj.contains("splitForShorts"))
        m_splitForShorts = obj.value("splitForShorts").toBool(false);
    if (obj.contains("shortsMaxChars"))
        m_shortsMaxChars = std::clamp(obj.value("shortsMaxChars").toInt(750), 300, 1500);
    if (obj.contains("writeSubtitles"))
        m_writeSubtitles = obj.value("writeSubtitles").toBool(true);
}

void Backend::saveSettings() {
    QDir().mkpath(m_configDir);
    QSaveFile file(m_configDir + "/settings.json");
    if (!file.open(QIODevice::WriteOnly))
        return;
    QJsonObject obj;
    obj.insert("outputDir", m_outputDir);
    obj.insert("voice", m_voice);
    obj.insert("ratePercent", m_ratePercent);
    obj.insert("pitchHz", m_pitchHz);
    obj.insert("splitForShorts", m_splitForShorts);
    obj.insert("shortsMaxChars", m_shortsMaxChars);
    obj.insert("writeSubtitles", m_writeSubtitles);
    file.write(QJsonDocument(obj).toJson(QJsonDocument::Indented));
    file.commit();
}

void Backend::setError(const QString &msg) {
    m_errorText = msg;
    emit stateChanged();
}

void Backend::setStatus(const QString &msg) {
    m_statusText = msg;
    emit stateChanged();
}
