#include "apkunpacker.h"
#include "manifest.h"
#include "globals.h"
#include <QElapsedTimer>
#include <QEventLoop>
#include <QGuiApplication>
#include <QProcess>
#include <QTimer>
#include <QDir>
#include <QDomDocument>
#include <QDirIterator>
#include <QFileInfo>
#include <QRegularExpression>
#include <QDebug>

using Apk::Unpacker;

namespace {

static QDomAttr attributeByLocalName(const QDomElement &element, const QString &name)
{
    QDomElement node = element;
    QDomAttr attr = node.attributeNode(name);
    if (!attr.isNull()) {
        return attr;
    }

    const QDomNamedNodeMap attrs = element.attributes();
    for (int i = 0; i < attrs.count(); ++i) {
        const QDomAttr candidate = attrs.item(i).toAttr();
        if (candidate.name().section(':', -1) == name) {
            return candidate;
        }
    }
    return QDomAttr();
}

static QString attributeValue(const QDomElement &element, const QString &name)
{
    const QDomAttr attr = attributeByLocalName(element, name);
    return attr.isNull() ? QString() : attr.value();
}

static QDomElement readManifest(const QString &root)
{
    QFile file(root + "/AndroidManifest.xml");
    QDomDocument doc;
    if (!file.open(QIODevice::ReadOnly) || !doc.setContent(&file)) return {};
    return doc.firstChildElement("manifest");
}

static bool isTruthyManifestValue(const QString &value)
{
    const QString normalized = value.trimmed().toLower();
    return normalized == "true" || normalized == "1";
}

static QStringList xmlResourcePaths(const QString &baseContentsPath, const QString &resourceRef)
{
    const QString prefix = "@xml/";
    if (!resourceRef.startsWith(prefix)) {
        return QStringList();
    }

    const QString name = resourceRef.mid(prefix.length()).trimmed();
    if (name.isEmpty() || name.contains('/')) {
        return QStringList();
    }

    QStringList result;
    const QString resPath = QDir::cleanPath(baseContentsPath + "/res");
    QDirIterator dirs(resPath, {"xml", "xml-*"}, QDir::Dirs | QDir::NoDotAndDotDot);
    while (dirs.hasNext()) {
        const QString path = dirs.next() + "/" + name + ".xml";
        if (QFileInfo::exists(path)) result << path;
    }
    return result;
}

static bool splitsXmlDeclaresNamedSplits(const QString &xmlPath)
{
    QFile file(xmlPath);
    if (!file.open(QFile::ReadOnly | QFile::Text)) {
        return false;
    }

    QDomDocument doc;
    if (!doc.setContent(file.readAll())) {
        return false;
    }

    const QDomNodeList entries = doc.elementsByTagName("entry");
    for (int i = 0; i < entries.count(); ++i) {
        const QDomElement entry = entries.at(i).toElement();
        if (!attributeValue(entry, "split").trimmed().isEmpty()) {
            return true;
        }
    }
    return false;
}

static bool splitsMetadataDeclaresNamedSplits(const QString &baseContentsPath, const QString &resourceRef)
{
    const QStringList paths = xmlResourcePaths(baseContentsPath, resourceRef);
    if (paths.isEmpty()) {
        return false;
    }

    foreach (const QString &path, paths) {
        if (splitsXmlDeclaresNamedSplits(path)) {
            return true;
        }
    }

    qDebug().noquote() << "Split APK metadata ignored: split entries are empty in" << QDir::toNativeSeparators(paths.first());
    return false;
}

} // namespace

bool Unpacker::requestsSplitResources(const QDomElement &manifest, const QString &baseContentsPath)
{
    if (!attributeValue(manifest, "requiredSplitTypes").isEmpty()
        || !attributeValue(manifest, "splitTypes").isEmpty()
        || isTruthyManifestValue(attributeValue(manifest, "isSplitRequired"))
        || isTruthyManifestValue(attributeValue(manifest, "isolatedSplits"))) {
        return true;
    }

    const QDomElement application = manifest.firstChildElement("application");
    if (application.isNull()) {
        return false;
    }

    if (isTruthyManifestValue(attributeValue(application, "isSplitRequired"))
        || isTruthyManifestValue(attributeValue(application, "isolatedSplits"))) {
        return true;
    }

    for (QDomElement meta = application.firstChildElement("meta-data"); !meta.isNull(); meta = meta.nextSiblingElement("meta-data")) {
        const QString name = attributeValue(meta, "name");
        if (name == "com.android.vending.splits.required" && isTruthyManifestValue(attributeValue(meta, "value"))) {
            return true;
        }
        if (name == "com.android.vending.splits") {
            const QString resource = attributeValue(meta, "resource");
            if (!resource.isEmpty()) {
                if (splitsMetadataDeclaresNamedSplits(baseContentsPath, resource)) {
                    return true;
                }
            } else if (!attributeValue(meta, "value").isEmpty()) {
                return true;
            }
        }
    }

    return false;
}

namespace {

static QString safeDirectoryName(const QString &fileName)
{
    QString result = QFileInfo(fileName).completeBaseName();
    result.replace(QRegularExpression("[^A-Za-z0-9._-]+"), "_");
    return result.isEmpty() ? "split" : result;
}

static bool interrupted()
{
    return QThread::currentThread()->isInterruptionRequested();
}

struct DecodeJob {
    QString input;
    QString destination;
    bool success = false;
    bool failedToStart = false;
    QString error;
};

// Runs entirely in the loader thread. Keep process ownership here so a new
// decode cannot reuse the same directory while a cancelled Java process exits.
static void decode(QList<DecodeJob> &jobs, const QString &java, const QString &apktool, const QString &frameworks,
                   bool smali, const std::function<void(int)> &progress = {})
{
    QEventLoop loop;
    QTimer cancellation;
    qsizetype next = 0;
    int completed = 0;
    QList<QProcess *> running;
    std::function<void()> launch;
    launch = [&]() {
        while (!interrupted() && next < jobs.size() && running.size() < 2) {
            const auto index = next++;
            auto *process = new QProcess(&loop);
            running.append(process);
            auto done = [&, process, index](bool success) {
                if (!running.removeOne(process)) return;
                auto &job = jobs[index];
                job.success = success;
                if (!success) {
                    job.error = QString::fromUtf8(process->readAllStandardError()).trimmed();
                    if (job.error.isEmpty()) job.error = process->errorString();
                }
                process->deleteLater();
                ++completed;
                if (!interrupted() && progress) progress(completed);
                if (running.isEmpty() && (interrupted() || next == jobs.size())) loop.quit();
                else QTimer::singleShot(0, &loop, launch);
            };
            QObject::connect(process, &QProcess::finished, &loop, [done](int code, QProcess::ExitStatus status) {
                done(status == QProcess::NormalExit && code == 0);
            });
            QObject::connect(process, &QProcess::errorOccurred, &loop, [&, index, done](QProcess::ProcessError reason) {
                if (reason == QProcess::FailedToStart) {
                    jobs[index].failedToStart = true;
                    done(false);
                }
            });
            process->setStandardOutputFile(QProcess::nullDevice());
            QStringList args{"-jar", apktool, "d", jobs[index].input, "-f", "--res-resolve-mode", "greedy"};
            if (!smali) args << "-s";
            args << "-o" << jobs[index].destination << "-p" << frameworks;
            process->start(java, args);
        }
        if (running.isEmpty()) loop.quit();
    };
    QObject::connect(&cancellation, &QTimer::timeout, &loop, [&]() {
        if (!interrupted()) return;
        const auto processes = running;
        for (auto *process : processes) process->kill();
        if (running.isEmpty()) loop.quit();
    });
    cancellation.start(40);
    QTimer::singleShot(0, &loop, launch);
    loop.exec();
}

static bool isLikelySplitApkName(const QString &fileName)
{
    const QString baseName = QFileInfo(fileName).completeBaseName().toLower();
    return baseName.startsWith("config.")
           || baseName.startsWith("split_config.")
           || baseName.startsWith("split.")
           || baseName.contains(".config.")
           || baseName.contains("_config.")
           || baseName.endsWith(".split")
           || baseName.endsWith("_split");
}

static QStringList unpackCompatibleSplits(const QString &baseApkPath, const QString &baseContentsPath,
                                           const QString &java, const QString &apktoolPath, const QString &frameworks,
                                           const std::function<void(int, int)> &progress)
{
    const auto manifest = readManifest(baseContentsPath);
    const QString basePackage = attributeValue(manifest, "package");
    if (basePackage.isEmpty() || !Unpacker::requestsSplitResources(manifest, baseContentsPath)) {
        qDebug() << "Split APK check skipped: base manifest does not declare split resource metadata.";
        return {};
    }

    const QFileInfo baseInfo(baseApkPath);
    const QString base = baseInfo.canonicalFilePath();
    const auto siblings = baseInfo.dir().entryInfoList({"*.apk"}, QDir::Files, QDir::Name);
    const QString splitsRoot = baseContentsPath + "/_splits";
    QSet<QString> names;
    QList<DecodeJob> jobs;
    for (const auto &candidate : siblings) {
        if (interrupted()) return {};
        if (!isLikelySplitApkName(candidate.fileName()) || candidate.canonicalFilePath() == base) continue;
        const auto baseName = safeDirectoryName(candidate.fileName());
        QString name = baseName;
        for (int n = 1; names.contains(name.toCaseFolded()); ++n) name = baseName + "_" + QString::number(n);
        names.insert(name.toCaseFolded());
        const QString path = splitsRoot + "/" + name;
        jobs.append(DecodeJob{candidate.filePath(), path});
    }
    if (jobs.isEmpty()) {
        qDebug() << "Split APK check skipped: no split-like sibling APK filenames found.";
        return {};
    }
    QDir().mkpath(splitsRoot);
    progress(0, jobs.size());
    decode(jobs, java, apktoolPath, frameworks, false, [&](int count) { progress(count, jobs.size()); });

    // Keep deterministic resource precedence regardless of completion order.
    QStringList result;
    for (const auto &job : std::as_const(jobs)) {
        if (interrupted()) return {};
        const auto split = job.success ? readManifest(job.destination) : QDomElement();
        const QString name = attributeValue(split, "split");
        if (name.isEmpty() || attributeValue(split, "package") != basePackage) {
            qDebug().noquote() << "Skipping incompatible split APK:" << Path::display(job.input) << job.error;
            QDir(job.destination).removeRecursively();
            continue;
        }
        qDebug().noquote() << "Detected split APK:" << name << Path::display(job.input);
        result << job.destination;
    }
    qDebug().noquote() << QString("Split APK summary: %1 checked, %2 compatible, %3 skipped")
                          .arg(jobs.size()).arg(result.size()).arg(jobs.size() - result.size());
    return result;
}

} // namespace

Unpacker::Unpacker(QObject *parent) : QObject(parent)
{
}

Unpacker::~Unpacker()
{
    cancel();
    if (active) {
        active->wait();
        delete active;
    }
}

void Unpacker::cancel()
{
    ++generation;
    pending = {};
    if (active) active->requestInterruption();
}

void Unpacker::schedule(std::function<void()> work, std::function<void()> complete)
{
    const quint64 id = generation;
    auto start = [this, id, work, complete]() {
        active = QThread::create(work);
        active->setParent(this);
        connect(active, &QThread::finished, this, [this, id, complete]() {
            active->deleteLater();
            active = nullptr;
            if (id == generation) complete();
            else if (pending) {
                auto next = std::move(pending);
                pending = {};
                next();
            }
        });
        active->start();
    };
    if (active) pending = start;
    else start();
}

void Unpacker::report(quint64 id, short progress, const QString &message)
{
    QMetaObject::invokeMethod(this, [this, id, progress, message]() {
        if (id == generation) emit loading(progress, message);
    }, Qt::QueuedConnection);
}

void Unpacker::unpack(QString filepath, QString destination, QString apktoolPath, QString frameworks,
                      bool smali, bool disabled)
{
    cancel();
    const quint64 id = generation;
    destination = QDir::cleanPath(QDir::fromNativeSeparators(destination));
    const auto direction = QGuiApplication::layoutDirection();
    struct Result {
        File::Prepared data;
        QString message;
        QString error;
    };
    const auto result = std::make_shared<Result>();
    emit loading(50, tr("Unpacking APK..."));
    if (id != generation) return;
    schedule([=]() {
        QElapsedTimer timer;
        timer.start();
        const auto java = getJavaPath(JRE);
        if (java.isEmpty()) {
            result->message = Apk::NOJAVA + "<br>" + Apk::GETJAVA;
            return;
        }
        QList<DecodeJob> jobs{{filepath, destination}};
        decode(jobs, java, apktoolPath, frameworks, smali);
        if (interrupted()) return;
        if (!jobs.first().success) {
            result->message = (jobs.first().failedToStart ? Apk::ERRORSTART : Apk::ERROR).arg("Apktool");
            result->error = jobs.first().error;
            return;
        }
        qDebug() << "APK load: base decode (ms):" << timer.restart();
        report(id, 70, tr("Reading AndroidManifest.xml..."));
        const auto splits = unpackCompatibleSplits(filepath, destination, java, apktoolPath, frameworks,
            [this, id](int n, int total) {
                report(id, 72 + 11 * n / total, tr("Checking split APK resources...") + QString(" (%1/%2)").arg(n).arg(total));
            });
        if (interrupted()) return;
        qDebug() << "APK load: split check (ms):" << timer.restart();
        report(id, 84, tr("Building icon list..."));
        result->data = File::prepare(destination, splits, direction, disabled);
    }, [=]() {
        if (!result->data) {
            qWarning().noquote() << "Apktool:" << result->error;
            emit error(result->message, result->error);
            return;
        }
        QElapsedTimer timer;
        timer.start();
        auto file = std::make_unique<File>(result->data);
        file->setFilePath(filepath);
        qDebug() << "APK load: GUI models (ms):" << timer.elapsed();
        emit loading(100, tr("APK successfully loaded"));
        if (id == generation) emit unpacked(file.release());
    });
}

void Unpacker::preview(const Apk::File *file, ResourceConfiguration configuration, bool disabled)
{
    cancel();
    const auto path = file->getContentsPath();
    const auto splits = file->splitPaths();
    const auto direction = QGuiApplication::layoutDirection();
    const auto result = std::make_shared<File::Prepared>();
    schedule([=]() {
        *result = File::prepare(path, splits, direction, disabled, configuration);
    }, [this, result]() {
        emit previewReady(*result);
    });
}

void Unpacker::loadDisabled(Apk::File *file)
{
    const auto request = file->disabledRequest();
    if (!request) return;
    cancel();
    schedule([request]() { File::prepareDisabled(request); }, [this, file, request]() {
        file->applyDisabled(request);
        emit disabledLoaded();
    });
}
