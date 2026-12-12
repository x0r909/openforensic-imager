#include "app_controller.h"

#include <QDateTime>
#include <QFileDialog>
#include <QFileInfo>
#include <QJsonArray>
#include <QUuid>

#include <utility>

namespace {

/// The partition crumb names the filesystem it holds, so two partitions of one
/// image stay distinguishable: `Partition 1 (NTFS)`.
QString partitionLabel(const QString &name, const QString &kind) {
    if (kind.isEmpty()) {
        return name;
    }
    const QString type = kind.toUpper();
    return name.isEmpty() ? type
                          : name + QStringLiteral(" (") + type + QLatin1Char(')');
}

} // namespace

AppController::AppController(QObject *parent) : QObject(parent) {
    m_pollTimer.setInterval(250);
    connect(&m_pollTimer, &QTimer::timeout, this, &AppController::pollJobs);
    if (!m_abi.isValid()) {
        m_statusText = QStringLiteral("Native service unavailable: ") + m_abi.errorString();
    }
}

void AppController::setDark(bool dark) {
    if (m_dark == dark) {
        return;
    }
    m_dark = dark;
    emit darkChanged();
}

void AppController::setCaseDatabasePath(const QString &path) {
    if (m_caseDatabasePath == path) {
        return;
    }
    m_caseDatabasePath = path;
    emit caseDatabasePathChanged();
}

void AppController::setCaseId(const QString &id) {
    if (m_caseId == id) {
        return;
    }
    m_caseId = id;
    emit caseIdChanged();
}

void AppController::setEvidenceDescription(const QString &description) {
    if (m_evidenceDescription == description) {
        return;
    }
    m_evidenceDescription = description;
    emit evidenceDescriptionChanged();
}

void AppController::setAcquisitionDestination(const QString &path) {
    if (m_acquisitionDestination == path) {
        return;
    }
    m_acquisitionDestination = path;
    emit acquisitionDestinationChanged();
}

void AppController::setAcquisitionBaseName(const QString &name) {
    if (m_acquisitionBaseName == name) {
        return;
    }
    m_acquisitionBaseName = name;
    emit acquisitionBaseNameChanged();
}

void AppController::setAcquisitionFormat(const QString &format) {
    if (m_acquisitionFormat == format) {
        return;
    }
    m_acquisitionFormat = format;
    emit acquisitionFormatChanged();
}

void AppController::setVerificationExpectedSha256(const QString &hash) {
    if (m_verificationExpectedSha256 == hash) {
        return;
    }
    m_verificationExpectedSha256 = hash;
    emit verificationExpectedSha256Changed();
}

void AppController::setVerificationPath(const QString &path) {
    if (m_verificationPath == path) {
        return;
    }
    m_verificationPath = path;
    emit verificationPathChanged();
}

void AppController::setReportsDirectory(const QString &path) {
    if (m_reportsDirectory == path) {
        return;
    }
    m_reportsDirectory = path;
    emit reportsDirectoryChanged();
}

void AppController::requestAcquisitionSource() {
    emit acquisitionSourceRequested();
}

void AppController::requestVerificationImage() {
    emit verificationImageRequested();
}

void AppController::requestAcquisitionDestination() {
    emit acquisitionDestinationRequested();
}

void AppController::requestReportsDirectory() {
    emit reportsDirectoryRequested();
}

void AppController::requestCaseDatabase() {
    emit caseDatabaseRequested();
}

void AppController::requestCasePanel() {
    emit casePanelRequested();
}

void AppController::createCase() {
    if (m_caseDatabasePath.isEmpty() || m_caseId.isEmpty()) {
        emit errorRaised(QStringLiteral(
            "Choose a case database and enter a case UUID before creating a case."));
        return;
    }
    const QString caseId = m_caseId;
    QString error;
    const QJsonObject response = m_abi.createCase(
        {{QStringLiteral("db_path"), m_caseDatabasePath},
         {QStringLiteral("id"), caseId},
         {QStringLiteral("title"), m_evidenceDescription.isEmpty()
                                       ? QStringLiteral("Forensic case")
                                       : m_evidenceDescription},
         {QStringLiteral("examiner"), QStringLiteral("Examiner")},
         {QStringLiteral("audit_path"), caseAuditPath()}},
        &error);
    if (response.isEmpty()) {
        emit errorRaised(error);
        return;
    }
    setStatus(QStringLiteral("Case created"));
}

void AppController::addEvidenceToCase() {
    if (m_caseDatabasePath.isEmpty() || m_caseId.isEmpty()
        || m_selectedImagePath.isEmpty()) {
        emit errorRaised(QStringLiteral(
            "Open an image and provide a case database plus case UUID first."));
        return;
    }
    QString error;
    const QString jobId = m_abi.submit(
        {{QStringLiteral("operation"), QStringLiteral("source_snapshot")},
         {QStringLiteral("path"), m_selectedImagePath}},
        &error);
    if (jobId.isEmpty()) {
        emit errorRaised(error);
        return;
    }
    trackJob(jobId,
             {QStringLiteral("Capture source identity"),
              QStringLiteral("source_snapshot_for_case"), m_selectedImageId,
              m_selectedImagePath, 0, 0, {}});
}

void AppController::startAcquisition(const QString &sourcePath) {
    if (sourcePath.isEmpty() || m_acquisitionDestination.isEmpty()) {
        emit errorRaised(QStringLiteral(
            "Choose a source and destination directory before acquisition."));
        return;
    }
    QString error;
    QJsonObject request{
        {QStringLiteral("operation"), QStringLiteral("acquisition")},
        {QStringLiteral("source_path"), sourcePath},
        {QStringLiteral("destination_dir"), m_acquisitionDestination},
        {QStringLiteral("base_name"), m_acquisitionBaseName},
        {QStringLiteral("format"), m_acquisitionFormat},
        {QStringLiteral("options"),
         QJsonObject{{QStringLiteral("block_size"), 1024 * 1024},
                     {QStringLiteral("maximum_segment_size"), 1024 * 1024 * 1024},
                     {QStringLiteral("compression"),
                      m_acquisitionFormat == QStringLiteral("ewf1_e01")
                          ? QStringLiteral("fast") : QStringLiteral("none")},
                     {QStringLiteral("verify_after"), true}}},
    };
    if (!m_reportsDirectory.isEmpty()) {
        request.insert(QStringLiteral("reports_dir"), m_reportsDirectory);
        request.insert(QStringLiteral("report_base_name"), m_acquisitionBaseName);
    }
    const QString jobId = m_abi.submit(request, &error);
    if (jobId.isEmpty()) {
        emit errorRaised(error);
        return;
    }
    trackJob(jobId,
             {QStringLiteral("Acquire image"), QStringLiteral("acquisition"),
              m_selectedImageId, sourcePath, 0, 0, {}});
    setStatus(QStringLiteral("Acquisition running"));
}

void AppController::startVerification(const QString &imagePath) {
    if (imagePath.isEmpty()) {
        emit errorRaised(QStringLiteral("Choose an image to verify."));
        return;
    }
    QJsonObject expected;
    QJsonArray algorithms;
    if (!m_verificationExpectedSha256.isEmpty()) {
        expected.insert(QStringLiteral("sha256"), m_verificationExpectedSha256);
        algorithms.append(QStringLiteral("sha256"));
    } else {
        // Nothing to compare against. The worker rejects a report whose outcome
        // is not a match, so this job can only fail; both digests are still
        // requested so the failure names what was hashed.
        algorithms.append(QStringLiteral("sha256"));
        algorithms.append(QStringLiteral("sha1"));
    }
    QString error;
    QJsonObject request{
        {QStringLiteral("operation"), QStringLiteral("verification")},
        {QStringLiteral("path"), imagePath},
        {QStringLiteral("algorithms"), algorithms},
        {QStringLiteral("expected"), expected},
    };
    if (!m_reportsDirectory.isEmpty()) {
        request.insert(QStringLiteral("reports_dir"), m_reportsDirectory);
        request.insert(QStringLiteral("report_base_name"),
                       QStringLiteral("verification"));
    }
    const QString jobId = m_abi.submit(request, &error);
    if (jobId.isEmpty()) {
        emit errorRaised(error);
        return;
    }
    trackJob(jobId,
             {QStringLiteral("Verify image"), QStringLiteral("verification"), {}, imagePath,
              0, 0, {}});
    setStatus(QStringLiteral("Verification running"));
}

bool AppController::canNavigateUp() const {
    return !m_directoryStack.isEmpty();
}

void AppController::setStatus(const QString &text) {
    if (m_statusText == text) {
        return;
    }
    m_statusText = text;
    emit statusTextChanged();
}

void AppController::addImage() {
    emit imageRequested();
}

void AppController::openImage(const QString &path) {
    if (path.isEmpty()) {
        return;
    }
    identifyImage(path);
}

void AppController::identifyImage(const QString &path) {
    QString error;
    const QString jobId = m_abi.submit(
        {{QStringLiteral("operation"), QStringLiteral("image_identify")},
         {QStringLiteral("path"), path}},
        &error);
    if (jobId.isEmpty()) {
        emit errorRaised(error);
        setStatus(QStringLiteral("Unable to open image"));
        return;
    }
    trackJob(jobId,
             {QStringLiteral("Identify image"), QStringLiteral("image_identify"),
              QUuid::createUuid().toString(QUuid::WithoutBraces), path, 0, 0, {}});
    setStatus(QStringLiteral("Opening image"));
}

void AppController::analyzePartitions(const QString &imageId, const QString &path) {
    QString error;
    const QString jobId = m_abi.submit(
        {{QStringLiteral("operation"), QStringLiteral("partition_analysis")},
         {QStringLiteral("path"), path}},
        &error);
    if (jobId.isEmpty()) {
        emit errorRaised(error);
        return;
    }
    trackJob(jobId,
             {QStringLiteral("Analyze partitions"), QStringLiteral("partition_analysis"),
              imageId, path, 0, 0, {}});
}

void AppController::openFilesystem(const QString &imageId, const QString &partitionId,
                                   const QString &path, quint64 offset) {
    m_retry = {RetryRequest::Kind::OpenFilesystem, imageId, partitionId, path, offset, 0};
    QString error;
    const QString jobId = m_abi.submit(
        {{QStringLiteral("operation"), QStringLiteral("filesystem_open")},
         {QStringLiteral("path"), path},
         {QStringLiteral("offset_bytes"), static_cast<qint64>(offset)}},
        &error);
    if (jobId.isEmpty()) {
        // A request that never started must not leave the panel spinning.
        m_files.setError(error);
        emit errorRaised(error);
        setStatus(QStringLiteral("Unable to open the partition"));
        return;
    }
    trackJob(jobId,
             {QStringLiteral("Open filesystem"), QStringLiteral("filesystem_open"),
              imageId, path, offset, 0, partitionId});
}

void AppController::listDirectory(quint64 inode) {
    if (m_currentFilesystemPath.isEmpty()) {
        return;
    }
    m_currentDirectoryInode = inode;
    m_retry = {RetryRequest::Kind::ListDirectory, m_selectedImageId, {},
               m_currentFilesystemPath, m_currentFilesystemOffset, inode};
    QStringList directories{rootCrumb()};
    for (const DirectoryLevel &level : std::as_const(m_directoryStack)) {
        directories.append(level.name);
    }
    m_files.setBreadcrumb(QFileInfo(m_selectedImagePath).fileName(), m_partitionCrumb,
                          directories);
    m_files.setLoading();
    QString error;
    const QString jobId = m_abi.submit(
        {{QStringLiteral("operation"), QStringLiteral("filesystem_list")},
         {QStringLiteral("path"), m_currentFilesystemPath},
         {QStringLiteral("offset_bytes"), static_cast<qint64>(m_currentFilesystemOffset)},
         {QStringLiteral("inode"), static_cast<qint64>(inode)}},
        &error);
    if (jobId.isEmpty()) {
        m_files.setError(error);
        return;
    }
    trackJob(jobId,
             {QStringLiteral("List directory"), QStringLiteral("filesystem_list"),
              m_selectedImageId, m_currentFilesystemPath, m_currentFilesystemOffset, inode,
              {}});
}

void AppController::resetFilesystem() {
    m_currentFilesystemPath.clear();
    m_currentFilesystemOffset = 0;
    m_currentDirectoryInode = 0;
    m_directoryStack.clear();
    m_partitionDescription.clear();
    m_partitionCrumb.clear();
    m_filesystemKind.clear();
    m_retry = {};
    m_files.clear();
    emit navigationChanged();
}

void AppController::retryListing() {
    switch (m_retry.kind) {
    case RetryRequest::Kind::OpenFilesystem:
        m_files.setLoading();
        openFilesystem(m_retry.imageId, m_retry.partitionId, m_retry.path, m_retry.offset);
        break;
    case RetryRequest::Kind::ListDirectory:
        listDirectory(m_retry.inode);
        break;
    case RetryRequest::Kind::None:
        break;
    }
}

void AppController::focusEvidence() {
    emit evidenceFocusRequested();
}

QString AppController::rootCrumb() const {
    return m_filesystemKind == QStringLiteral("ntfs") ? QStringLiteral("$Root")
                                                      : QStringLiteral("Root");
}

void AppController::activateNode(const QVariantMap &node) {
    if (node.isEmpty()) {
        return;
    }
    const QString id = node.value(QStringLiteral("id")).toString();
    const QString path = node.value(QStringLiteral("path")).toString();
    const quint64 offset = node.value(QStringLiteral("offset")).toULongLong();
    const QVariantMap payload = node.value(QStringLiteral("payload")).toMap();
    m_selectedImageId = id;
    m_selectedImagePath = path;
    if (node.value(QStringLiteral("image")).toBool()) {
        resetFilesystem();
        m_properties.setFromImage(path);
        setStatus(QStringLiteral("Image selected"));
        analyzePartitions(id, path);
        return;
    }
    if (node.value(QStringLiteral("partition")).toBool()) {
        resetFilesystem();
        m_selectedImageId = node.value(QStringLiteral("parentId")).toString();
        m_partitionDescription = node.value(QStringLiteral("name")).toString();
        // The filesystem has not been read yet, so the trail stops at the
        // partition: the root crumb needs the kind the backend has not reported.
        m_files.setBreadcrumb(QFileInfo(m_selectedImagePath).fileName(),
                              m_partitionDescription, {});
        m_files.setLoading();
        m_properties.setFromPartition(QJsonObject::fromVariantMap(payload));
        openFilesystem(m_selectedImageId, id, path, offset);
        setStatus(QStringLiteral("Opening partition"));
        return;
    }
    if (payload.value(QStringLiteral("kind")).toString().length() > 0) {
        m_filesystemKind = payload.value(QStringLiteral("kind")).toString();
        m_partitionDescription =
            payload.value(QStringLiteral("partition_description")).toString();
        m_partitionCrumb = partitionLabel(m_partitionDescription, m_filesystemKind);
        m_currentFilesystemPath = path;
        m_currentFilesystemOffset = offset;
        m_currentDirectoryInode = payload.value(QStringLiteral("root_inode")).toULongLong();
        m_directoryStack.clear();
        listDirectory(m_currentDirectoryInode);
        emit navigationChanged();
    }
}

void AppController::selectFile(const QVariantMap &entry) {
    m_properties.setFromEntry(QJsonObject::fromVariantMap(entry));
    if (!entry.value(QStringLiteral("is_directory")).toBool()) {
        m_viewer.setLoading(QStringLiteral("Loading preview"));
        loadPreview(entry, QStringLiteral("hex"));
    }
    setStatus(QStringLiteral("File selected"));
}

void AppController::openFile(const QVariantMap &entry) {
    if (entry.value(QStringLiteral("is_directory")).toBool()) {
        m_directoryStack.append(
            {m_currentDirectoryInode, entry.value(QStringLiteral("name")).toString()});
        listDirectory(entry.value(QStringLiteral("metadata_address")).toULongLong());
        emit navigationChanged();
    }
}

void AppController::navigateUp() {
    if (m_directoryStack.isEmpty()) {
        return;
    }
    m_currentDirectoryInode = m_directoryStack.takeLast().inode;
    listDirectory(m_currentDirectoryInode);
    emit navigationChanged();
}

void AppController::cancelJob(const QString &jobId) {
    m_abi.cancel(jobId);
}

void AppController::clearCompletedTasks() {
    m_tasks.removeCompleted();
}

void AppController::trackJob(const QString &jobId, const PendingJob &pending) {
    m_pending.insert(jobId, pending);
    m_tasks.addOrUpdate(jobId, pending.title, {{QStringLiteral("status"), QStringLiteral("pending")}});
    if (!m_pollTimer.isActive()) {
        m_pollTimer.start();
    }
}

void AppController::pollJobs() {
    if (m_pending.isEmpty()) {
        m_pollTimer.stop();
        return;
    }
    const QStringList ids = m_pending.keys();
    for (const QString &jobId : ids) {
        QString error;
        const QJsonObject envelope = m_abi.snapshot(jobId, &error);
        if (envelope.isEmpty()) {
            continue;
        }
        handleJobUpdate(jobId, envelope.value(QStringLiteral("body")).toObject());
    }
}

void AppController::handleJobUpdate(const QString &jobId, const QJsonObject &snapshot) {
    const PendingJob pending = m_pending.value(jobId);
    m_tasks.addOrUpdate(jobId, pending.title, snapshot);
    // A listing for a directory the examiner has already left must not
    // overwrite the current trail or rows.
    const auto isCurrentListing = [this](const PendingJob &job) {
        return job.path == m_currentFilesystemPath
            && job.offset == m_currentFilesystemOffset
            && job.inode == m_currentDirectoryInode;
    };
    // A job the examiner already replaced must not write into the panel.
    const auto isCurrentRequest = [this](const PendingJob &job) {
        return job.path == m_retry.path && job.offset == m_retry.offset
            && job.inode == m_retry.inode && job.partitionId == m_retry.partitionId;
    };
    const QString status = snapshot.value(QStringLiteral("status")).toString();
    const bool terminal = status == QStringLiteral("succeeded")
        || status == QStringLiteral("partial")
        || status == QStringLiteral("failed")
        || status == QStringLiteral("cancelled");
    if (!terminal) {
        return;
    }
    m_pending.remove(jobId);
    if (status == QStringLiteral("failed")) {
        // A failed verification proves nothing, so clear a stale Verified badge.
        if (pending.operation == QStringLiteral("verification")) {
            m_evidence.setVerification(m_evidence.imageIdForPath(pending.path),
                                       QStringLiteral("unverified"));
        }
        // A failed open or listing keeps the examiner where they are and offers
        // Retry; a stale job for a request they already replaced does not
        // overwrite the current panel.
        const bool panelRequest = pending.operation == QStringLiteral("filesystem_list")
            || pending.operation == QStringLiteral("filesystem_open");
        if (panelRequest && isCurrentRequest(pending)) {
            m_files.setError(snapshot.value(QStringLiteral("message")).toString());
        }
        emit errorRaised(snapshot.value(QStringLiteral("message")).toString());
        setStatus(QStringLiteral("Task failed"));
        return;
    }
    if (status == QStringLiteral("cancelled")) {
        // ACQ-011: a cancelled acquisition retains its partial output, so show
        // the examiner where it is instead of discarding the information.
        const QJsonObject retained = snapshot.value(QStringLiteral("result")).toObject();
        const QString staging = retained.value(QStringLiteral("staging_path")).toString();
        if (!staging.isEmpty() && retained.value(QStringLiteral("retained")).toBool()) {
            m_properties.clear();
            m_properties.append(QStringLiteral("Cancelled"), QStringLiteral("Retained output"),
                                staging, {}, true);
            setStatus(QStringLiteral("Task cancelled; partial output retained"));
        } else {
            setStatus(QStringLiteral("Task cancelled"));
        }
        return;
    }
    const QJsonObject result = snapshot.value(QStringLiteral("result")).toObject();
    if (pending.operation == QStringLiteral("image_identify")) {
        const QString format = result.value(QStringLiteral("format")).toString().toUpper();
        const quint64 length =
            result.value(QStringLiteral("logical_length")).toVariant().toULongLong();
        const QString imageId = pending.imageId;
        const QJsonArray images = {
            QJsonObject{{QStringLiteral("id"), imageId},
                        {QStringLiteral("name"), QFileInfo(pending.path).fileName()},
                        {QStringLiteral("format"), format},
                        {QStringLiteral("path"), pending.path},
                        {QStringLiteral("length"), static_cast<qint64>(length)}}};
        m_evidence.setImages(images);
        m_selectedImageId = imageId;
        m_selectedImagePath = pending.path;
        resetFilesystem();
        m_properties.setFromImage(pending.path);
        analyzePartitions(imageId, pending.path);
        setStatus(QStringLiteral("Image opened read-only"));
    } else if (pending.operation == QStringLiteral("partition_analysis")) {
        m_evidence.setPartitions(pending.imageId,
                                 result.value(QStringLiteral("partitions")).toArray());
    } else if (pending.operation == QStringLiteral("filesystem_open")) {
        if (!isCurrentRequest(pending)) {
            return;
        }
        QJsonObject filesystem = result;
        filesystem.insert(QStringLiteral("path"), pending.path);
        filesystem.insert(QStringLiteral("offset_bytes"),
                          static_cast<qint64>(pending.offset));
        m_evidence.setFilesystem(pending.imageId, pending.partitionId, filesystem);
        m_currentFilesystemPath = pending.path;
        m_currentFilesystemOffset = pending.offset;
        m_currentDirectoryInode =
            result.value(QStringLiteral("root_inode")).toVariant().toULongLong();
        m_directoryStack.clear();
        m_filesystemKind = result.value(QStringLiteral("kind")).toString();
        m_partitionCrumb = partitionLabel(m_partitionDescription, m_filesystemKind);
        listDirectory(m_currentDirectoryInode);
        emit navigationChanged();
    } else if (pending.operation == QStringLiteral("filesystem_list")) {
        if (!isCurrentListing(pending)) {
            return;
        }
        m_files.setEntries(result.value(QStringLiteral("entries")).toArray());
        setStatus(QStringLiteral("Directory loaded"));
    } else if (pending.operation == QStringLiteral("hex_preview")) {
        m_viewer.setHex(result);
    } else if (pending.operation == QStringLiteral("text_preview")) {
        m_viewer.setText(result);
    } else if (pending.operation == QStringLiteral("file_signature")) {
        m_viewer.setSignature(result);
    } else if (pending.operation == QStringLiteral("acquisition")) {
        const QJsonObject manifest = result.value(QStringLiteral("manifest")).toObject();
        const QString status = manifest.value(QStringLiteral("status")).toString();
        setStatus(status == QStringLiteral("succeeded")
                      ? QStringLiteral("Acquisition succeeded and was verified")
                      : QStringLiteral("Acquisition is %1").arg(status));
        const QJsonArray artifacts = manifest.value(QStringLiteral("artifacts")).toArray();
        if (!artifacts.isEmpty()) {
            const QString path = QFileInfo(pending.path).absolutePath()
                + QLatin1Char('/')
                + artifacts.first().toObject().value(QStringLiteral("path")).toString();
            setVerificationPath(path);
        }
    } else if (pending.operation == QStringLiteral("verification")) {
        const QJsonObject report = result.value(QStringLiteral("report")).toObject();
        const QJsonObject outcomes = report.value(QStringLiteral("outcomes")).toObject();
        const QString state = verificationStateFromOutcomes(outcomes);
        QStringList parts;
        for (auto it = outcomes.begin(); it != outcomes.end(); ++it) {
            parts.append(it.key().toUpper() + QStringLiteral(": ")
                         + it.value().toString());
        }
        m_properties.clear();
        m_properties.append(QStringLiteral("Verification"), QStringLiteral("Image"),
                            report.value(QStringLiteral("path")).toString(), {}, true);
        for (const QString &part : parts) {
            const int split = part.indexOf(QStringLiteral(": "));
            m_properties.append(QStringLiteral("Verification"), part.left(split),
                                part.mid(split + 2));
        }
        // The open image may have been reopened while the job ran.
        m_evidence.setVerification(m_evidence.imageIdForPath(pending.path), state);
        if (state == QStringLiteral("verified")) {
            setStatus(QStringLiteral("Verification completed · Verified"));
        } else if (state == QStringLiteral("partial")) {
            setStatus(QStringLiteral("Verification partial"));
        } else {
            setStatus(QStringLiteral("Verification not performed"));
        }
    } else if (pending.operation == QStringLiteral("source_snapshot_for_case")) {
        const QJsonObject snapshot = result.value(QStringLiteral("source")).toObject();
        QString error;
        const QJsonObject response = m_abi.addEvidence(
            {{QStringLiteral("db_path"), m_caseDatabasePath},
             {QStringLiteral("id"), QUuid::createUuid().toString(QUuid::WithoutBraces)},
             {QStringLiteral("case_id"), m_caseId},
             {QStringLiteral("description"),
              m_evidenceDescription.isEmpty() ? QStringLiteral("Evidence")
                                              : m_evidenceDescription},
             {QStringLiteral("source_path"), pending.path},
             {QStringLiteral("source"), snapshot},
             {QStringLiteral("audit_path"), caseAuditPath()}},
            &error);
        if (response.isEmpty()) {
            emit errorRaised(error);
        } else {
            setStatus(QStringLiteral("Evidence added to case"));
        }
    }
}

void AppController::loadPreview(const QVariantMap &entry, const QString &tab) {
    Q_UNUSED(tab)
    const quint64 metadataAddress =
        entry.value(QStringLiteral("metadata_address")).toULongLong();
    if (m_currentFilesystemPath.isEmpty() || metadataAddress == 0) {
        return;
    }
    QString error;
    const QString hexJob = m_abi.submit(
        {{QStringLiteral("operation"), QStringLiteral("hex_preview")},
         {QStringLiteral("path"), m_currentFilesystemPath},
         {QStringLiteral("offset_bytes"),
          static_cast<qint64>(m_currentFilesystemOffset)},
         {QStringLiteral("metadata_address"), static_cast<qint64>(metadataAddress)},
         {QStringLiteral("file_offset"), 0},
         {QStringLiteral("length"), 4096}},
        &error);
    if (!hexJob.isEmpty()) {
        trackJob(hexJob, {QStringLiteral("Hex preview"), QStringLiteral("hex_preview"),
                          m_selectedImageId, m_currentFilesystemPath,
                          m_currentFilesystemOffset, metadataAddress, {}});
    }
    const QString textJob = m_abi.submit(
        {{QStringLiteral("operation"), QStringLiteral("text_preview")},
         {QStringLiteral("path"), m_currentFilesystemPath},
         {QStringLiteral("offset_bytes"),
          static_cast<qint64>(m_currentFilesystemOffset)},
         {QStringLiteral("metadata_address"), static_cast<qint64>(metadataAddress)},
         {QStringLiteral("file_offset"), 0},
         {QStringLiteral("max_bytes"), 65536}},
        &error);
    if (!textJob.isEmpty()) {
        trackJob(textJob, {QStringLiteral("Text preview"), QStringLiteral("text_preview"),
                           m_selectedImageId, m_currentFilesystemPath,
                           m_currentFilesystemOffset, metadataAddress, {}});
    }
    const QString signatureJob = m_abi.submit(
        {{QStringLiteral("operation"), QStringLiteral("file_signature")},
         {QStringLiteral("path"), m_currentFilesystemPath},
         {QStringLiteral("offset_bytes"),
          static_cast<qint64>(m_currentFilesystemOffset)},
         {QStringLiteral("metadata_address"), static_cast<qint64>(metadataAddress)}},
        &error);
    if (!signatureJob.isEmpty()) {
        trackJob(signatureJob, {QStringLiteral("Identify file signature"),
                                QStringLiteral("file_signature"), m_selectedImageId,
                                m_currentFilesystemPath, m_currentFilesystemOffset,
                                metadataAddress, {}});
    }
    m_viewer.setMetadata(QStringLiteral("Metadata address: %1\nPath: %2")
                             .arg(metadataAddress)
                             .arg(entry.value(QStringLiteral("name")).toString()));
}

QString AppController::caseAuditPath() const {
    return QFileInfo(m_caseDatabasePath).absolutePath()
        + QStringLiteral("/audit.jsonl");
}

QString AppController::currentImageId() const {
    return m_selectedImageId;
}
