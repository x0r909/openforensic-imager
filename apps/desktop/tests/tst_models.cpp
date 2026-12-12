#include <QCryptographicHash>
#include <QFile>
#include <QJsonArray>
#include <QLabel>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSignalSpy>
#include <QStatusBar>
#include <QTemporaryDir>
#include <QUuid>
#include <QtTest>

#include "app_controller.h"
#include "main_window.h"
#include "models.h"

namespace {

QString writeRawImage(const QTemporaryDir &directory, const QByteArray &bytes) {
    const QString path = directory.filePath(QStringLiteral("disk.raw"));
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly)
        || file.write(bytes) != qint64(bytes.size())) {
        return {};
    }
    return path;
}

/// Records the requests the desktop app submits and lets the test decide when a
/// job reaches a terminal state, so the file panel is exercised without the
/// native service.
class FakeBackend : public JobBackend {
public:
    QString submit(const QJsonObject &request, QString *error) override {
        if (failSubmit) {
            if (error != nullptr) {
                *error = QStringLiteral("Native service unavailable");
            }
            return {};
        }
        const QString jobId = QStringLiteral("job-%1").arg(++m_next);
        m_requests.insert(jobId, request);
        m_order.append(jobId);
        return jobId;
    }

    QJsonObject snapshot(const QString &jobId, QString *error) override {
        Q_UNUSED(error);
        const QJsonObject state = m_states.value(jobId);
        if (state.isEmpty()) {
            return {};
        }
        return QJsonObject{{QStringLiteral("body"), state}};
    }

    bool cancel(const QString &jobId) override {
        Q_UNUSED(jobId);
        return true;
    }

    QJsonObject createCase(const QJsonObject &request, QString *error) override {
        Q_UNUSED(request);
        Q_UNUSED(error);
        return {};
    }

    QJsonObject addEvidence(const QJsonObject &request, QString *error) override {
        Q_UNUSED(request);
        Q_UNUSED(error);
        return {};
    }

    bool isValid() const override { return true; }
    QString errorString() const override { return {}; }

    /// Moves `jobId` to a terminal state that the next poll reads.
    void finish(const QString &jobId, const QString &status,
                const QJsonObject &result = {}, const QString &message = {}) {
        m_states.insert(jobId, QJsonObject{{QStringLiteral("status"), status},
                                           {QStringLiteral("result"), result},
                                           {QStringLiteral("message"), message}});
    }

    /// The job ids in submit order.
    QStringList jobIds() const { return m_order; }
    QJsonObject request(const QString &jobId) const { return m_requests.value(jobId); }
    QString lastJobId() const { return m_order.isEmpty() ? QString() : m_order.last(); }
    QString lastOperation() const {
        return request(lastJobId()).value(QStringLiteral("operation")).toString();
    }

    bool failSubmit = false;

private:
    int m_next = 0;
    QStringList m_order;
    QHash<QString, QJsonObject> m_requests;
    QHash<QString, QJsonObject> m_states;
};

/// The one evidence-tree node whose name matches, for tests that click a row.
QVariantMap evidenceNode(EvidenceTreeModel *model, const QString &name) {
    for (int row = 0; row < model->rowCount(); ++row) {
        const QVariantMap node = model->nodeAt(row);
        if (node.value(QStringLiteral("name")).toString() == name) {
            return node;
        }
    }
    return {};
}

QVariantMap evidencePartition(EvidenceTreeModel *model) {
    for (int row = 0; row < model->rowCount(); ++row) {
        const QVariantMap node = model->nodeAt(row);
        if (node.value(QStringLiteral("partition")).toBool()) {
            return node;
        }
    }
    return {};
}

/// Seeds one image with one partition, as `image_identify` and
/// `partition_analysis` leave the tree.
void seedImageAndPartition(EvidenceTreeModel *evidence, const QString &path) {
    evidence->setImages({QJsonObject{{QStringLiteral("id"), QStringLiteral("image-1")},
                                     {QStringLiteral("name"), QStringLiteral("disk.raw")},
                                     {QStringLiteral("format"), QStringLiteral("raw")},
                                     {QStringLiteral("path"), path},
                                     {QStringLiteral("length"), Q_INT64_C(512)}}});
    evidence->setPartitions(
        QStringLiteral("image-1"),
        {QJsonObject{{QStringLiteral("address"), 1},
                     {QStringLiteral("description"), QStringLiteral("Partition 1")},
                     {QStringLiteral("offset_bytes"), 0},
                     {QStringLiteral("length_bytes"), Q_INT64_C(512)},
                     {QStringLiteral("allocated"), true}}});
}

} // namespace

class ModelTests : public QObject {
    Q_OBJECT

private slots:
    void evidenceTreeStartsEmpty();
    void evidenceTreeShowsImageIdentity();
    void evidenceVerificationTransitions();
    void verificationOutcomesMapToBadgeStates();
    void verificationUpdatesOpenEvidenceBadge();
    void failedVerificationClearsVerifiedBadge();
    void evidenceTreeHidesCollapsedChildren();
    void evidenceTreeShowsPartitionsAndFilesystem();
    void fileListFormatsEntries();
    void fileListMarksDeletedEntries();
    void fileListComposesBreadcrumb();
    void fileListClassifiesStatus();
    void fileListReportsListingStates();
    void fileListBreadcrumbFollowsTheSelectedFilesystem();
    void fileListNamesTheOpenedPartition();
    void filePanelRetriesTheFailedRequest();
    void filePanelKeepsTheNewestRequest();
    void filePanelReportsAnOpenThatNeverStarted();
    void propertiesGroupAFileSelection();
    void propertiesCarryTimestampProvenance();
    void propertiesShowHashesAsMonoBlocks();
    void propertiesEmptyWhenNothingSelected();
    void propertiesFollowTheFilesystemSelection();
    void propertiesRefreshWhenVerificationLands();
    void propertiesNoticeRendersOneGroup();
    void evidenceImageFactsCarryVerification();
    void taskModelUpdatesProgress();
    void taskModelReportsRunningJobText();
    void windowShowsRunningJobAndReadOnlySource();
    void viewerRendersHexRows();
    void viewerRejectsBinaryText();
    void caseCreationWritesAuditLog();
    void evidenceTextBindingsArePlainText();
};

void ModelTests::evidenceTreeStartsEmpty() {
    EvidenceTreeModel model;
    QCOMPARE(model.rowCount(), 0);
    QCOMPARE(model.evidenceCount(), 0);
}

void ModelTests::evidenceTreeShowsImageIdentity() {
    EvidenceTreeModel model;
    model.setImages(
        {QJsonObject{{QStringLiteral("id"), QStringLiteral("image-raw")},
                     {QStringLiteral("name"), QStringLiteral("ws01-cdrive.raw")},
                     {QStringLiteral("format"), QStringLiteral("raw")},
                     {QStringLiteral("path"), QStringLiteral("/evidence/ws01-cdrive.raw")},
                     {QStringLiteral("length"), Q_INT64_C(512000000000)}},
         QJsonObject{{QStringLiteral("id"), QStringLiteral("image-ewf")},
                     {QStringLiteral("name"), QStringLiteral("ws01-ddrive.E01")},
                     {QStringLiteral("format"), QStringLiteral("ewf1_e01")},
                     {QStringLiteral("path"), QStringLiteral("/evidence/ws01-ddrive.E01")},
                     {QStringLiteral("length"), Q_INT64_C(200000000000)}}});

    QCOMPARE(model.rowCount(), 2);
    QCOMPARE(model.data(model.index(0), EvidenceTreeModel::SecondaryRole).toString(),
             QStringLiteral("RAW · 512 GB"));
    QCOMPARE(model.data(model.index(1), EvidenceTreeModel::SecondaryRole).toString(),
             QStringLiteral("EWF1 · 200 GB"));
    QCOMPARE(model.data(model.index(0), EvidenceTreeModel::VerificationRole).toString(),
             QStringLiteral("Unverified"));
    QCOMPARE(model.data(model.index(0), EvidenceTreeModel::VerificationToneRole).toString(),
             QStringLiteral("unverified"));
    QVERIFY(model.nodeAt(0).value(QStringLiteral("expandable")).toBool());
}

void ModelTests::evidenceVerificationTransitions() {
    EvidenceTreeModel model;
    model.setImages({QJsonObject{{QStringLiteral("id"), QStringLiteral("image-1")},
                                 {QStringLiteral("name"), QStringLiteral("disk.raw")},
                                 {QStringLiteral("format"), QStringLiteral("raw")},
                                 {QStringLiteral("path"), QStringLiteral("/tmp/disk.raw")},
                                 {QStringLiteral("length"), Q_INT64_C(512000000)}}});
    model.setPartitions(
        QStringLiteral("image-1"),
        {QJsonObject{{QStringLiteral("address"), 1},
                     {QStringLiteral("description"), QStringLiteral("Linux")},
                     {QStringLiteral("offset_bytes"), 1048576},
                     {QStringLiteral("length_bytes"), 209715200},
                     {QStringLiteral("allocated"), true}}});
    QCOMPARE(model.rowCount(), 2);
    QCOMPARE(model.data(model.index(1), EvidenceTreeModel::VerificationRole).toString(),
             QString());

    QSignalSpy resets(&model, &QAbstractItemModel::modelReset);
    QSignalSpy changed(&model, &QAbstractItemModel::dataChanged);

    model.setVerification(QStringLiteral("image-1"), QStringLiteral("partial"));
    QCOMPARE(changed.count(), 1);
    QCOMPARE(resets.count(), 0);
    QCOMPARE(model.rowCount(), 2);
    QCOMPARE(model.data(model.index(0), EvidenceTreeModel::VerificationRole).toString(),
             QStringLiteral("Partial"));
    QCOMPARE(model.data(model.index(0), EvidenceTreeModel::VerificationToneRole).toString(),
             QStringLiteral("partial"));

    model.setVerification(QStringLiteral("image-1"), QStringLiteral("verified"));
    QCOMPARE(model.data(model.index(0), EvidenceTreeModel::VerificationRole).toString(),
             QStringLiteral("Verified"));
    QCOMPARE(model.data(model.index(0), EvidenceTreeModel::VerificationToneRole).toString(),
             QStringLiteral("verified"));

    model.setVerification(QStringLiteral("image-1"), QStringLiteral("unverified"));
    QCOMPARE(model.data(model.index(0), EvidenceTreeModel::VerificationRole).toString(),
             QStringLiteral("Unverified"));

    // An unknown state is a programming error, not a badge the examiner sees.
    model.setVerification(QStringLiteral("image-1"), QStringLiteral("bogus"));
    QCOMPARE(model.data(model.index(0), EvidenceTreeModel::VerificationRole).toString(),
             QStringLiteral("Unverified"));
    QCOMPARE(changed.count(), 3);
    QCOMPARE(resets.count(), 0);
}

void ModelTests::verificationOutcomesMapToBadgeStates() {
    QCOMPARE(verificationStateFromOutcomes(
                 QJsonObject{{QStringLiteral("sha256"), QStringLiteral("match")},
                             {QStringLiteral("sha1"), QStringLiteral("match")}}),
             QStringLiteral("verified"));
    QCOMPARE(verificationStateFromOutcomes(
                 QJsonObject{{QStringLiteral("sha256"), QStringLiteral("match")},
                             {QStringLiteral("sha1"), QStringLiteral("not_available")}}),
             QStringLiteral("partial"));
    QCOMPARE(verificationStateFromOutcomes(
                 QJsonObject{{QStringLiteral("sha256"), QStringLiteral("mismatch")}}),
             QStringLiteral("unverified"));
    QCOMPARE(verificationStateFromOutcomes(
                 QJsonObject{{QStringLiteral("sha256"), QStringLiteral("match")},
                             {QStringLiteral("sha1"), QStringLiteral("mismatch")}}),
             QStringLiteral("unverified"));
    QCOMPARE(verificationStateFromOutcomes(
                 QJsonObject{{QStringLiteral("sha256"), QStringLiteral("not_available")}}),
             QStringLiteral("unverified"));
    QCOMPARE(verificationStateFromOutcomes(QJsonObject()), QStringLiteral("unverified"));
}

// The service fails a verification for a requested digest with no expected value.
void ModelTests::verificationUpdatesOpenEvidenceBadge() {
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QByteArray image(512, 'A');
    const QString path = writeRawImage(directory, image);
    QVERIFY(!path.isEmpty());

    AppController controller;
    MainWindow window(&controller);
    EvidenceTreeModel *evidence = controller.evidenceModel();
    evidence->setImages({QJsonObject{{QStringLiteral("id"), QStringLiteral("image-1")},
                                     {QStringLiteral("name"), QStringLiteral("ws01-cdrive.raw")},
                                     {QStringLiteral("format"), QStringLiteral("raw")},
                                     {QStringLiteral("path"), path},
                                     {QStringLiteral("length"), Q_INT64_C(512)}}});
    QCOMPARE(evidence->data(evidence->index(0), EvidenceTreeModel::VerificationRole)
                 .toString(),
             QStringLiteral("Unverified"));

    QSignalSpy resets(evidence, &QAbstractItemModel::modelReset);
    QSignalSpy errors(&controller, &AppController::errorRaised);
    controller.setVerificationExpectedSha256(QString::fromLatin1(
        QCryptographicHash::hash(image, QCryptographicHash::Sha256).toHex()));
    controller.startVerification(path);
    QTRY_COMPARE_WITH_TIMEOUT(controller.statusText(),
                              QStringLiteral("Verification completed · Verified"), 20000);

    QCOMPARE(errors.count(), 0);
    QCOMPARE(resets.count(), 0);
    QCOMPARE(evidence->rowCount(), 1);
    QCOMPARE(evidence->data(evidence->index(0), EvidenceTreeModel::VerificationRole)
                 .toString(),
             QStringLiteral("Verified"));
    QCOMPARE(evidence->data(evidence->index(0), EvidenceTreeModel::VerificationToneRole)
                 .toString(),
             QStringLiteral("verified"));
    QCOMPARE(window.statusBar()->currentMessage(),
             QStringLiteral("Verification completed · Verified"));
}

void ModelTests::failedVerificationClearsVerifiedBadge() {
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString path = writeRawImage(directory, QByteArray(512, 'A'));
    QVERIFY(!path.isEmpty());

    AppController controller;
    EvidenceTreeModel *evidence = controller.evidenceModel();
    evidence->setImages({QJsonObject{{QStringLiteral("id"), QStringLiteral("image-1")},
                                     {QStringLiteral("name"), QStringLiteral("disk.raw")},
                                     {QStringLiteral("format"), QStringLiteral("raw")},
                                     {QStringLiteral("path"), path},
                                     {QStringLiteral("length"), Q_INT64_C(512)}}});
    evidence->setVerification(QStringLiteral("image-1"), QStringLiteral("verified"));
    QCOMPARE(evidence->data(evidence->index(0), EvidenceTreeModel::VerificationRole)
                 .toString(),
             QStringLiteral("Verified"));

    QSignalSpy errors(&controller, &AppController::errorRaised);
    controller.setVerificationExpectedSha256(QString(64, QLatin1Char('0')));
    controller.startVerification(path);
    QTRY_COMPARE_WITH_TIMEOUT(controller.statusText(), QStringLiteral("Task failed"),
                              20000);

    QCOMPARE(errors.count(), 1);
    QCOMPARE(evidence->data(evidence->index(0), EvidenceTreeModel::VerificationRole)
                 .toString(),
             QStringLiteral("Unverified"));
    QCOMPARE(evidence->data(evidence->index(0), EvidenceTreeModel::VerificationToneRole)
                 .toString(),
             QStringLiteral("unverified"));
}

void ModelTests::evidenceTreeHidesCollapsedChildren() {
    EvidenceTreeModel model;
    model.setImages({QJsonObject{{QStringLiteral("id"), QStringLiteral("image-1")},
                                 {QStringLiteral("name"), QStringLiteral("disk.raw")},
                                 {QStringLiteral("format"), QStringLiteral("raw")},
                                 {QStringLiteral("path"), QStringLiteral("/tmp/disk.raw")}}});
    model.setPartitions(
        QStringLiteral("image-1"),
        {QJsonObject{{QStringLiteral("address"), 1},
                     {QStringLiteral("description"), QStringLiteral("Linux")},
                     {QStringLiteral("start_sector"), 2048},
                     {QStringLiteral("sector_count"), 4096},
                     {QStringLiteral("offset_bytes"), 1048576},
                     {QStringLiteral("length_bytes"), 2097152},
                     {QStringLiteral("allocated"), true}}});
    QCOMPARE(model.rowCount(), 2);

    model.toggle(0);

    QCOMPARE(model.rowCount(), 1);
    QCOMPARE(model.data(model.index(0), EvidenceTreeModel::NameRole).toString(),
             QStringLiteral("disk.raw"));
}

void ModelTests::evidenceTreeShowsPartitionsAndFilesystem() {
    EvidenceTreeModel model;
    model.setImages({QJsonObject{{QStringLiteral("id"), QStringLiteral("image-1")},
                                 {QStringLiteral("name"), QStringLiteral("disk.raw")},
                                 {QStringLiteral("format"), QStringLiteral("raw")},
                                 {QStringLiteral("path"), QStringLiteral("/tmp/disk.raw")}}});
    model.setPartitions(
        QStringLiteral("image-1"),
        {QJsonObject{{QStringLiteral("address"), 1},
                     {QStringLiteral("description"), QStringLiteral("Linux")},
                     {QStringLiteral("offset_bytes"), 1048576},
                     {QStringLiteral("length_bytes"), 2097152},
                     {QStringLiteral("allocated"), true}}});
    model.setFilesystem(
        QStringLiteral("image-1"), QStringLiteral("image-1:partition:1"),
        QJsonObject{{QStringLiteral("kind"), QStringLiteral("ext4")},
                    {QStringLiteral("root_inode"), 2},
                    {QStringLiteral("path"), QStringLiteral("disk.raw")},
                    {QStringLiteral("offset_bytes"), 1048576}});

    QStringList secondaries;
    for (int row = 0; row < model.rowCount(); ++row) {
        secondaries.append(
            model.data(model.index(row), EvidenceTreeModel::SecondaryRole).toString());
    }
    QVERIFY(secondaries.contains(QStringLiteral("RAW")));
    QVERIFY(secondaries.contains(QStringLiteral("2.1 MB")));
    QVERIFY(secondaries.contains(QStringLiteral("ext4")));

    // The single Filesystem row carries the partition description its
    // breadcrumb must name; the tree itself stays generic.
    bool partitionNamed = false;
    for (int row = 0; row < model.rowCount(); ++row) {
        QVariantMap node = model.nodeAt(row);
        if (node.value(QStringLiteral("name")).toString() == QStringLiteral("Filesystem")) {
            partitionNamed = node.value(QStringLiteral("payload"))
                                 .toMap()
                                 .value(QStringLiteral("partition_description"))
                                 .toString()
                == QStringLiteral("Linux");
        }
    }
    QVERIFY(partitionNamed);
}

void ModelTests::fileListFormatsEntries() {
    FileListModel model;
    model.setEntries(
        {QJsonObject{{QStringLiteral("name"), QStringLiteral("hello.txt")},
                     {QStringLiteral("metadata_address"), 42},
                     {QStringLiteral("size"), 16},
                     {QStringLiteral("metadata_type"), 1},
                     {QStringLiteral("is_directory"), false},
                     {QStringLiteral("deleted"), false}}});

    QCOMPARE(model.rowCount(), 1);
    QCOMPARE(model.data(model.index(0), FileListModel::NameRole).toString(),
             QStringLiteral("hello.txt"));
    QCOMPARE(model.data(model.index(0), FileListModel::TypeTextRole).toString(),
             QStringLiteral("File"));
    QCOMPARE(model.data(model.index(0), FileListModel::StatusTextRole).toString(),
             QStringLiteral("Allocated"));
}

void ModelTests::fileListMarksDeletedEntries() {
    FileListModel model;
    model.setEntries(
        {QJsonObject{{QStringLiteral("name"), QStringLiteral("removed.txt")},
                     {QStringLiteral("metadata_address"), 43},
                     {QStringLiteral("size"), 8},
                     {QStringLiteral("metadata_type"), 1},
                     {QStringLiteral("is_directory"), false},
                     {QStringLiteral("deleted"), true}}});

    QCOMPARE(model.data(model.index(0), FileListModel::DeletedRole).toBool(), true);
    QCOMPARE(model.data(model.index(0), FileListModel::StatusTextRole).toString(),
             QStringLiteral("Deleted"));
}

void ModelTests::fileListComposesBreadcrumb() {
    FileListModel model;
    QCOMPARE(model.breadcrumb(), QString());
    QCOMPARE(model.rowCount(), 0);

    model.setBreadcrumb(QStringLiteral("ws01-cdrive.raw"),
                        QStringLiteral("Partition 1 (NTFS)"), {QStringLiteral("$Root")});
    QCOMPARE(model.breadcrumb(),
             QStringLiteral("ws01-cdrive.raw / Partition 1 (NTFS) / $Root"));

    model.setBreadcrumb(QStringLiteral("ws01-cdrive.raw"),
                        QStringLiteral("Partition 1 (NTFS)"),
                        {QStringLiteral("$Root"), QStringLiteral("Users"),
                         QStringLiteral("examiner")});
    QCOMPARE(model.breadcrumb(), QStringLiteral(
                 "ws01-cdrive.raw / Partition 1 (NTFS) / $Root / Users / examiner"));

    // The trail survives a reload, so a failed or empty listing still says
    // where the examiner is.
    model.setEntries({});
    QCOMPARE(model.breadcrumb(), QStringLiteral(
                 "ws01-cdrive.raw / Partition 1 (NTFS) / $Root / Users / examiner"));

    // A blank part is not a crumb and never leaves a doubled separator.
    model.setBreadcrumb(QStringLiteral("disk.raw"), QString(), {QStringLiteral("Root")});
    QCOMPARE(model.breadcrumb(), QStringLiteral("disk.raw / Root"));

    model.clear();
    QCOMPARE(model.breadcrumb(), QString());
}

void ModelTests::fileListClassifiesStatus() {
    const auto entry = [](const QString &name, int metadataType, bool deleted) {
        return QJsonObject{{QStringLiteral("name"), name},
                           {QStringLiteral("metadata_address"), 42},
                           {QStringLiteral("metadata_type"), metadataType},
                           {QStringLiteral("size"), 16},
                           {QStringLiteral("is_directory"), false},
                           {QStringLiteral("deleted"), deleted}};
    };
    FileListModel model;
    model.setEntries({entry(QStringLiteral("allocated.txt"), 1, false),
                      entry(QStringLiteral("removed.txt"), 1, true),
                      entry(QStringLiteral("orphan.bin"), 0, false),
                      entry(QStringLiteral("removed-orphan.bin"), 0, true)});
    QCOMPARE(model.rowCount(), 4);

    QCOMPARE(model.data(model.index(0), FileListModel::StatusTextRole).toString(),
             QStringLiteral("Allocated"));
    QCOMPARE(model.data(model.index(0), FileListModel::DeletedRole).toBool(), false);
    QCOMPARE(model.data(model.index(0), FileListModel::UnknownMetadataRole).toBool(), false);

    QCOMPARE(model.data(model.index(1), FileListModel::StatusTextRole).toString(),
             QStringLiteral("Deleted"));
    QCOMPARE(model.data(model.index(1), FileListModel::DeletedRole).toBool(), true);
    QCOMPARE(model.data(model.index(1), FileListModel::UnknownMetadataRole).toBool(), false);

    // Type 0 is TSK's undefined metadata type: the badge says so instead of
    // reporting a normal allocation.
    QCOMPARE(model.data(model.index(2), FileListModel::StatusTextRole).toString(),
             QStringLiteral("Unknown metadata"));
    QCOMPARE(model.data(model.index(2), FileListModel::UnknownMetadataRole).toBool(), true);
    QCOMPARE(model.data(model.index(2), FileListModel::DeletedRole).toBool(), false);
    QCOMPARE(model.data(model.index(2), FileListModel::TypeTextRole).toString(),
             QStringLiteral("Unknown"));

    // A deleted entry wins: the destructive state is the one that matters.
    QCOMPARE(model.data(model.index(3), FileListModel::StatusTextRole).toString(),
             QStringLiteral("Deleted"));
    QCOMPARE(model.data(model.index(3), FileListModel::DeletedRole).toBool(), true);
    QCOMPARE(model.data(model.index(3), FileListModel::UnknownMetadataRole).toBool(), false);
}

void ModelTests::fileListReportsListingStates() {
    FileListModel model;
    QVERIFY(!model.loading());
    QVERIFY(!model.failed());
    QVERIFY(!model.empty());

    model.setBreadcrumb(QStringLiteral("disk.raw"), QString(), {QStringLiteral("Root")});
    model.setLoading();
    QVERIFY(model.loading());
    QVERIFY(!model.failed());
    QVERIFY(!model.empty());
    QCOMPARE(model.rowCount(), 0);
    QCOMPARE(model.breadcrumb(), QStringLiteral("disk.raw / Root"));

    model.setError(QStringLiteral("Directory could not be read."));
    QVERIFY(!model.loading());
    QVERIFY(model.failed());
    QCOMPARE(model.failureMessage(), QStringLiteral("Directory could not be read."));
    QCOMPARE(model.breadcrumb(), QStringLiteral("disk.raw / Root"));

    // Retry succeeds once the directory is readable again.
    model.setEntries({QJsonObject{{QStringLiteral("name"), QStringLiteral("hello.txt")},
                                  {QStringLiteral("metadata_address"), 42},
                                  {QStringLiteral("metadata_type"), 1},
                                  {QStringLiteral("size"), 16}}});
    QVERIFY(!model.failed());
    QVERIFY(!model.empty());
    QCOMPARE(model.rowCount(), 1);

    model.setEntries({});
    QVERIFY(model.empty());
    QVERIFY(!model.failed());
    QCOMPARE(model.breadcrumb(), QStringLiteral("disk.raw / Root"));

    model.clear();
    QVERIFY(!model.loading());
    QVERIFY(!model.failed());
    QVERIFY(!model.empty());
    QCOMPARE(model.rowCount(), 0);
    QCOMPARE(model.breadcrumb(), QString());
}

void ModelTests::fileListBreadcrumbFollowsTheSelectedFilesystem() {
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString path = writeRawImage(directory, QByteArray(512, 'A'));
    QVERIFY(!path.isEmpty());

    FakeBackend backend;
    AppController controller(&backend);
    EvidenceTreeModel *evidence = controller.evidenceModel();
    seedImageAndPartition(evidence, path);
    evidence->setFilesystem(
        QStringLiteral("image-1"), QStringLiteral("image-1:partition:1"),
        QJsonObject{{QStringLiteral("kind"), QStringLiteral("ntfs")},
                    {QStringLiteral("root_inode"), 5},
                    {QStringLiteral("path"), path},
                    {QStringLiteral("offset_bytes"), 0}});

    const QVariantMap filesystem = evidenceNode(evidence, QStringLiteral("Filesystem"));
    QVERIFY(!filesystem.isEmpty());
    controller.activateNode(filesystem);

    // The generic Filesystem row still names the partition it came from, and
    // NTFS roots read $Root.
    QCOMPARE(controller.fileModel()->breadcrumb(),
             QStringLiteral("disk.raw / Partition 1 (NTFS) / $Root"));
    QVERIFY(!controller.canNavigateUp());
    QCOMPARE(backend.lastOperation(), QStringLiteral("filesystem_list"));

    backend.finish(backend.lastJobId(), QStringLiteral("succeeded"),
                   QJsonObject{{QStringLiteral("entries"), QJsonArray()}});
    QTRY_VERIFY(controller.fileModel()->empty());

    controller.openFile(QVariantMap{{QStringLiteral("is_directory"), true},
                                    {QStringLiteral("name"), QStringLiteral("Users")},
                                    {QStringLiteral("metadata_address"), 3}});
    QCOMPARE(controller.fileModel()->breadcrumb(),
             QStringLiteral("disk.raw / Partition 1 (NTFS) / $Root / Users"));
    QVERIFY(controller.canNavigateUp());

    controller.navigateUp();
    QCOMPARE(controller.fileModel()->breadcrumb(),
             QStringLiteral("disk.raw / Partition 1 (NTFS) / $Root"));
    QVERIFY(!controller.canNavigateUp());
}

void ModelTests::fileListNamesTheOpenedPartition() {
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString path = writeRawImage(directory, QByteArray(512, 'A'));
    QVERIFY(!path.isEmpty());

    FakeBackend backend;
    AppController controller(&backend);
    EvidenceTreeModel *evidence = controller.evidenceModel();
    seedImageAndPartition(evidence, path);

    const QVariantMap partition = evidencePartition(evidence);
    QVERIFY(!partition.isEmpty());
    controller.activateNode(partition);

    // The trail names the partition as soon as it opens; the root crumb waits
    // for the kind the backend reports.
    QCOMPARE(controller.fileModel()->breadcrumb(), QStringLiteral("disk.raw / Partition 1"));
    QVERIFY(controller.fileModel()->loading());

    // The open names the image and its offset, which is what keys the partition.
    QCOMPARE(backend.lastOperation(), QStringLiteral("filesystem_open"));
    const QJsonObject request = backend.request(backend.lastJobId());
    QCOMPARE(request.value(QStringLiteral("path")).toString(), path);
    QCOMPARE(request.value(QStringLiteral("offset_bytes")).toVariant().toLongLong(), Q_INT64_C(0));
}

void ModelTests::filePanelRetriesTheFailedRequest() {
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString path = writeRawImage(directory, QByteArray(512, 'A'));
    QVERIFY(!path.isEmpty());

    FakeBackend backend;
    AppController controller(&backend);
    EvidenceTreeModel *evidence = controller.evidenceModel();
    seedImageAndPartition(evidence, path);
    QVERIFY(!evidencePartition(evidence).isEmpty());
    controller.activateNode(evidencePartition(evidence));

    backend.finish(backend.lastJobId(), QStringLiteral("failed"), {},
                   QStringLiteral("No filesystem at offset 0"));
    QTRY_VERIFY(controller.fileModel()->failed());
    QVERIFY(!controller.fileModel()->loading());
    QVERIFY(controller.fileModel()->failedBeforeListing());
    QCOMPARE(controller.fileModel()->failureMessage(),
             QStringLiteral("No filesystem at offset 0"));
    QCOMPARE(controller.fileModel()->breadcrumb(), QStringLiteral("disk.raw / Partition 1"));

    // Retry re-runs the open that failed, not a listing of a filesystem that
    // never opened.
    controller.retryPanelRequest();
    QCOMPARE(backend.jobIds().size(), 2);
    QCOMPARE(backend.lastOperation(), QStringLiteral("filesystem_open"));
    QCOMPARE(controller.fileModel()->breadcrumb(), QStringLiteral("disk.raw / Partition 1"));
    QVERIFY(controller.fileModel()->loading());
}

void ModelTests::filePanelKeepsTheNewestRequest() {
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString path = writeRawImage(directory, QByteArray(512, 'A'));
    QVERIFY(!path.isEmpty());

    FakeBackend backend;
    AppController controller(&backend);
    EvidenceTreeModel *evidence = controller.evidenceModel();
    seedImageAndPartition(evidence, path);

    const QVariantMap partition = evidencePartition(evidence);
    QVERIFY(!partition.isEmpty());
    controller.activateNode(partition);
    const QString staleJob = backend.lastJobId();
    controller.activateNode(partition);
    QCOMPARE(backend.jobIds().size(), 2);
    QVERIFY(backend.lastJobId() != staleJob);

    // The request the examiner replaced must not write into the panel.
    backend.finish(staleJob, QStringLiteral("failed"), {},
                   QStringLiteral("Replaced request"));
    QTest::qWait(600);
    QVERIFY(!controller.fileModel()->failed());
    QVERIFY(controller.fileModel()->loading());

    // The request they are waiting on still does.
    backend.finish(backend.lastJobId(), QStringLiteral("failed"), {},
                   QStringLiteral("Current request"));
    QTRY_VERIFY(controller.fileModel()->failed());
    QCOMPARE(controller.fileModel()->failureMessage(), QStringLiteral("Current request"));
}

void ModelTests::filePanelReportsAnOpenThatNeverStarted() {
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString path = writeRawImage(directory, QByteArray(512, 'A'));
    QVERIFY(!path.isEmpty());

    FakeBackend backend;
    backend.failSubmit = true;
    AppController controller(&backend);
    EvidenceTreeModel *evidence = controller.evidenceModel();
    seedImageAndPartition(evidence, path);

    const QVariantMap partition = evidencePartition(evidence);
    QVERIFY(!partition.isEmpty());
    controller.activateNode(partition);

    // A request that never reached the queue ends in the failed state, not a
    // spinner, and keeps the trail that says which partition failed.
    QVERIFY(controller.fileModel()->failed());
    QVERIFY(controller.fileModel()->failedBeforeListing());
    QCOMPARE(controller.fileModel()->failureMessage(),
             QStringLiteral("Native service unavailable"));
    QCOMPARE(controller.fileModel()->breadcrumb(), QStringLiteral("disk.raw / Partition 1"));

    // Retry re-attempts it, so a service that comes back recovers the panel.
    backend.failSubmit = false;
    controller.retryPanelRequest();
    QCOMPARE(backend.jobIds().size(), 1);
    QCOMPARE(backend.lastOperation(), QStringLiteral("filesystem_open"));
    QVERIFY(controller.fileModel()->loading());
}

namespace {

/// The rows of `model` as `group|key|value|provenance|mono|block`, so a test can
/// name the panel's content without walking roles one by one.
QStringList propertyRows(const PropertiesModel &model) {
    QStringList rows;
    for (int row = 0; row < model.rowCount(); ++row) {
        const QModelIndex index = model.index(row);
        rows.append(QStringList{
                        index.data(PropertiesModel::GroupRole).toString(),
                        index.data(PropertiesModel::KeyRole).toString(),
                        index.data(PropertiesModel::ValueRole).toString(),
                        index.data(PropertiesModel::ProvenanceRole).toString(),
                        index.data(PropertiesModel::MonospaceRole).toBool() ? "mono" : "",
                        index.data(PropertiesModel::BlockRole).toBool() ? "block" : ""}
                        .join(QLatin1Char('|')));
    }
    return rows;
}

/// The first row named `key`, restricted to `group` when one is given: `Size`
/// appears under both `SELECTION` and `EVIDENCE`.
QString propertyRow(const PropertiesModel &model, const QString &key,
                    const QString &group = {}) {
    for (const QString &row : propertyRows(model)) {
        if (row.section(QLatin1Char('|'), 1, 1) != key) {
            continue;
        }
        if (group.isEmpty() || row.section(QLatin1Char('|'), 0, 0) == group) {
            return row;
        }
    }
    return {};
}

QJsonObject utcTimestamp(qint64 seconds) {
    return QJsonObject{{QStringLiteral("seconds_since_epoch"), seconds},
                       {QStringLiteral("nanoseconds"), 0},
                       {QStringLiteral("semantics"), QStringLiteral("utc")}};
}

QJsonObject localTimestamp(qint64 seconds) {
    return QJsonObject{{QStringLiteral("seconds_since_epoch"), seconds},
                       {QStringLiteral("nanoseconds"), 0},
                       {QStringLiteral("semantics"), QStringLiteral("local_wall_clock")}};
}

QJsonObject entryFixture(const QJsonObject &mtime) {
    return QJsonObject{
        {QStringLiteral("name"), QStringLiteral("IMG_2041.jpg")},
        {QStringLiteral("metadata_address"), 42},
        {QStringLiteral("parent_address"), 2},
        {QStringLiteral("size"), 4200000},
        {QStringLiteral("metadata_type"), 1},
        {QStringLiteral("deleted"), false},
        {QStringLiteral("mtime"), mtime},
    };
}

ImageFacts imageFixture() {
    ImageFacts facts;
    facts.name = QStringLiteral("ws01-cdrive.raw");
    facts.format = QStringLiteral("raw");
    facts.length = 512000000000ULL;
    facts.path = QStringLiteral("/evidence/ws01-cdrive.raw");
    facts.verification = QStringLiteral("verified");
    facts.verifiedAt = QDateTime::fromSecsSinceEpoch(1700000000, QTimeZone::UTC);
    facts.digests = {{QStringLiteral("md5"), QStringLiteral("d41d8cd98f00b204e9800998ecf8427e")},
                     {QStringLiteral("sha256"),
                      QStringLiteral("9f2c1d3e4b5a60718293a4b5c6d7e8f90112233445566778899aabbccddeeff0")}};
    return facts;
}

} // namespace

void ModelTests::propertiesGroupAFileSelection() {
    PropertiesModel model;
    PropertiesModel::Selection selection;
    selection.kind = PropertiesModel::Selection::Kind::File;
    selection.payload = entryFixture(utcTimestamp(1741684462));
    selection.trail = QStringLiteral("ws01-cdrive.raw / Partition 1 (NTFS) / Users / examiner");
    selection.filesystemKind = QStringLiteral("ntfs");
    selection.imageFacts = imageFixture();
    model.show(selection);

    QStringList groups;
    for (const QString &row : propertyRows(model)) {
        const QString group = row.section(QLatin1Char('|'), 0, 0);
        if (groups.isEmpty() || groups.last() != group) {
            groups.append(group);
        }
    }
    QCOMPARE(groups, QStringList({QStringLiteral("SELECTION"), QStringLiteral("TIMESTAMPS"),
                                  QStringLiteral("EVIDENCE"), QStringLiteral("SOURCE")}));

    QCOMPARE(propertyRow(model, QStringLiteral("Name")).section(QLatin1Char('|'), 2, 2),
             QStringLiteral("IMG_2041.jpg"));
    QCOMPARE(propertyRow(model, QStringLiteral("Path")).section(QLatin1Char('|'), 2, 2),
             QStringLiteral("ws01-cdrive.raw / Partition 1 (NTFS) / Users / examiner/IMG_2041.jpg"));
    QCOMPARE(propertyRow(model, QStringLiteral("Status")).section(QLatin1Char('|'), 2, 2),
             QStringLiteral("Allocated"));
    QCOMPARE(propertyRow(model, QStringLiteral("Size"), QStringLiteral("SELECTION"))
                 .section(QLatin1Char('|'), 2, 2),
             QStringLiteral("4.2 MB"));
}

void ModelTests::propertiesCarryTimestampProvenance() {
    // NTFS reports UTC, so the panel names the attribute and the zone.
    PropertiesModel model;
    PropertiesModel::Selection selection;
    selection.kind = PropertiesModel::Selection::Kind::File;
    selection.payload = entryFixture(utcTimestamp(1741684462));
    selection.filesystemKind = QStringLiteral("ntfs");
    model.show(selection);
    const QString modified = propertyRow(model, QStringLiteral("Modified"));
    QVERIFY(modified.contains(QStringLiteral("2025-03-11 09:14:22 UTC")));
    QVERIFY(modified.contains(QStringLiteral("NTFS $STANDARD_INFORMATION (UTC)")));

    // FAT stores local wall-clock time, and the panel says so instead of
    // presenting it as UTC (ADR-007).
    selection.filesystemKind = QStringLiteral("fat32");
    selection.payload = entryFixture(localTimestamp(1741684462));
    model.show(selection);
    const QString assumed = propertyRow(model, QStringLiteral("Modified"));
    QVERIFY(assumed.contains(QStringLiteral("2025-03-11 09:14:22 (local)")));
    QVERIFY(assumed.contains(QStringLiteral("FAT32 local time (assumed)")));

    // A seconds value the calendar cannot hold stays explicit, and names the
    // field that overflowed rather than blaming the fraction.
    selection.filesystemKind = QStringLiteral("ext4");
    selection.payload = entryFixture(utcTimestamp(std::numeric_limits<qint64>::max()));
    model.show(selection);
    const QString outOfRange = propertyRow(model, QStringLiteral("Modified"));
    QVERIFY(outOfRange.contains(QStringLiteral("Out of range")));
    QVERIFY(outOfRange.contains(QStringLiteral("Out of range (ext4 seconds)")));

    // A fractional second outside [0, 1e9) is its own out-of-range case.
    selection.payload = entryFixture(
        QJsonObject{{QStringLiteral("seconds_since_epoch"), 1741684462},
                    {QStringLiteral("nanoseconds"), 2000000000},
                    {QStringLiteral("semantics"), QStringLiteral("utc")}});
    model.show(selection);
    const QString badFraction = propertyRow(model, QStringLiteral("Modified"));
    QVERIFY(badFraction.contains(QStringLiteral("Out of range (ext4 nanoseconds)")));

    // Every timestamp row carries a provenance, including the missing ones.
    selection.payload = entryFixture(utcTimestamp(1741684462));
    model.show(selection);
    for (const QString &key : {QStringLiteral("Created"), QStringLiteral("Modified"),
                               QStringLiteral("Accessed"), QStringLiteral("Entry modified")}) {
        const QString row = propertyRow(model, key);
        QVERIFY2(!row.section(QLatin1Char('|'), 3, 3).isEmpty(), qPrintable(key));
    }
}

void ModelTests::propertiesShowHashesAsMonoBlocks() {
    PropertiesModel model;
    PropertiesModel::Selection selection;
    selection.kind = PropertiesModel::Selection::Kind::File;
    selection.payload = entryFixture(utcTimestamp(1741684462));
    selection.filesystemKind = QStringLiteral("ntfs");
    selection.imageFacts = imageFixture();
    model.show(selection);

    const QString sha256 = propertyRow(model, QStringLiteral("SHA-256"));
    QCOMPARE(sha256.section(QLatin1Char('|'), 0, 0), QStringLiteral("EVIDENCE"));
    QCOMPARE(sha256.section(QLatin1Char('|'), 2, 2), imageFixture().digests.value(QStringLiteral("sha256")));
    QVERIFY(sha256.endsWith(QStringLiteral("|mono|block")));

    const QString md5 = propertyRow(model, QStringLiteral("MD5"));
    QVERIFY(md5.endsWith(QStringLiteral("|mono|")));

    QCOMPARE(propertyRow(model, QStringLiteral("State")).section(QLatin1Char('|'), 2, 2),
             QStringLiteral("Verified"));
    QVERIFY(propertyRow(model, QStringLiteral("Verified"))
                .contains(QStringLiteral("22:13 UTC · match")));
    QCOMPARE(propertyRow(model, QStringLiteral("Format")).section(QLatin1Char('|'), 2, 2),
             QStringLiteral("RAW"));
    QCOMPARE(propertyRow(model, QStringLiteral("Size"), QStringLiteral("EVIDENCE"))
                 .section(QLatin1Char('|'), 2, 2),
             QStringLiteral("512 GB"));
    QCOMPARE(propertyRow(model, QStringLiteral("Access")).section(QLatin1Char('|'), 2, 2),
             QStringLiteral("Read-only"));
    QVERIFY(propertyRow(model, QStringLiteral("Path")).endsWith(QStringLiteral("|mono|")));
}

void ModelTests::propertiesFollowTheFilesystemSelection() {
    // The Filesystem row's id is a child of the image, not the image id itself;
    // a selection made under it must still describe the evidence.
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString path = writeRawImage(directory, QByteArray(512, 'A'));
    QVERIFY(!path.isEmpty());

    FakeBackend backend;
    AppController controller(&backend);
    EvidenceTreeModel *evidence = controller.evidenceModel();
    seedImageAndPartition(evidence, path);
    evidence->setFilesystem(
        QStringLiteral("image-1"), QStringLiteral("image-1:partition:1"),
        QJsonObject{{QStringLiteral("kind"), QStringLiteral("ntfs")},
                    {QStringLiteral("root_inode"), 5},
                    {QStringLiteral("block_size"), 4096},
                    {QStringLiteral("path"), path},
                    {QStringLiteral("offset_bytes"), 1048576}});
    controller.activateNode(evidenceNode(evidence, QStringLiteral("Filesystem")));

    // The volume selection names itself and carries the volume facts.
    QStringList rows = propertyRows(*controller.propertiesModel());
    QVERIFY2(rows.contains(QStringLiteral("SELECTION|Name|Filesystem|||")),
             qPrintable(rows.join(QLatin1Char('\n'))));
    QVERIFY2(rows.contains(QStringLiteral("SELECTION|Block size|4096||mono|")),
             qPrintable(rows.join(QLatin1Char('\n'))));
    QVERIFY2(rows.contains(QStringLiteral("EVIDENCE|Name|disk.raw|||")),
             qPrintable(rows.join(QLatin1Char('\n'))));

    // A file selected under that filesystem keeps EVIDENCE and SOURCE.
    controller.selectFile(QVariantMap{
        {QStringLiteral("name"), QStringLiteral("hello.txt")},
        {QStringLiteral("metadata_address"), 42},
        {QStringLiteral("size"), 16},
        {QStringLiteral("metadata_type"), 1},
        {QStringLiteral("is_directory"), false}});
    rows = propertyRows(*controller.propertiesModel());
    QVERIFY2(rows.contains(QStringLiteral("EVIDENCE|Name|disk.raw|||")),
             qPrintable(rows.join(QLatin1Char('\n'))));
    QVERIFY2(rows.contains(QStringLiteral("EVIDENCE|State|Unverified|||")),
             qPrintable(rows.join(QLatin1Char('\n'))));
    QVERIFY2(rows.contains(QStringLiteral("SOURCE|Access|Read-only|||")),
             qPrintable(rows.join(QLatin1Char('\n'))));
}

void ModelTests::propertiesRefreshWhenVerificationLands() {
    PropertiesModel model;
    PropertiesModel::Selection selection;
    selection.kind = PropertiesModel::Selection::Kind::File;
    selection.payload = entryFixture(utcTimestamp(1741684462));
    selection.filesystemKind = QStringLiteral("ntfs");
    model.show(selection);
    QVERIFY(propertyRow(model, QStringLiteral("State")).isEmpty());

    // The panel keeps the selection and gains the run's facts.
    model.setImageFacts(imageFixture());
    QCOMPARE(propertyRow(model, QStringLiteral("State"), QStringLiteral("EVIDENCE"))
                 .section(QLatin1Char('|'), 2, 2),
             QStringLiteral("Verified"));
    QVERIFY(propertyRow(model, QStringLiteral("Verified"))
                .contains(QStringLiteral("22:13 UTC · match")));
    QVERIFY(!propertyRow(model, QStringLiteral("SHA-256")).isEmpty());
    QCOMPARE(propertyRow(model, QStringLiteral("Name")).section(QLatin1Char('|'), 2, 2),
             QStringLiteral("IMG_2041.jpg"));
}

void ModelTests::propertiesNoticeRendersOneGroup() {
    PropertiesModel model;
    model.showNotice(QStringLiteral("CANCELLED"),
                     {{QStringLiteral("Retained output"), QStringLiteral("/evidence/acq")}});
    QCOMPARE(propertyRows(model),
             QStringList({QStringLiteral("CANCELLED|Retained output|/evidence/acq||mono|")}));
}

void ModelTests::evidenceImageFactsCarryVerification() {
    EvidenceTreeModel model;
    model.setImages({QJsonObject{{QStringLiteral("id"), QStringLiteral("image-1")},
                                 {QStringLiteral("name"), QStringLiteral("disk.raw")},
                                 {QStringLiteral("format"), QStringLiteral("raw")},
                                 {QStringLiteral("path"), QStringLiteral("/evidence/disk.raw")},
                                 {QStringLiteral("length"), 512}}});
    const QDateTime at = QDateTime::fromSecsSinceEpoch(1700000000, QTimeZone::UTC);
    model.setVerification(QStringLiteral("image-1"), QStringLiteral("verified"),
                          {{QStringLiteral("sha256"), QStringLiteral("9f2c")}}, at);
    const ImageFacts facts = model.imageFacts(QStringLiteral("image-1"));
    QCOMPARE(facts.verification, QStringLiteral("verified"));
    QCOMPARE(facts.verifiedAt, at);
    QCOMPARE(facts.digests.value(QStringLiteral("sha256")), QStringLiteral("9f2c"));
    QCOMPARE(facts.length, quint64(512));

    // A failed run clears the digests it would otherwise keep claiming.
    model.setVerification(QStringLiteral("image-1"), QStringLiteral("unverified"));
    QVERIFY(model.imageFacts(QStringLiteral("image-1")).digests.isEmpty());
    QVERIFY(!model.imageFacts(QStringLiteral("image-1")).verifiedAt.isValid());
}

void ModelTests::propertiesEmptyWhenNothingSelected() {
    PropertiesModel model;
    QCOMPARE(model.rowCount(), 0);
    model.show({});
    QCOMPARE(model.rowCount(), 0);

    // A verification that lands with nothing selected must not invent a panel.
    model.setImageFacts(imageFixture());
    QCOMPARE(model.rowCount(), 0);
}

void ModelTests::taskModelUpdatesProgress() {
    TaskModel model;
    model.addOrUpdate(QStringLiteral("job-1"), QStringLiteral("Acquire"),
                      QJsonObject{{QStringLiteral("status"), QStringLiteral("running")},
                                  {QStringLiteral("completed_bytes"), 50},
                                  {QStringLiteral("total_bytes"), 100}});
    QCOMPARE(model.rowCount(), 1);
    QCOMPARE(model.data(model.index(0), TaskModel::ProgressRole).toDouble(), 0.5);
    QCOMPARE(model.data(model.index(0), TaskModel::CancellableRole).toBool(), true);

    model.addOrUpdate(QStringLiteral("job-1"), QStringLiteral("Acquire"),
                      QJsonObject{{QStringLiteral("status"), QStringLiteral("succeeded")},
                                  {QStringLiteral("completed_bytes"), 100},
                                  {QStringLiteral("total_bytes"), 100}});
    QCOMPARE(model.data(model.index(0), TaskModel::CancellableRole).toBool(), false);
}

void ModelTests::taskModelReportsRunningJobText() {
    TaskModel model;
    QCOMPARE(model.runningJobText(), QString());

    model.addOrUpdate(QStringLiteral("job-1"), QStringLiteral("Acquire image"),
                      QJsonObject{{QStringLiteral("status"), QStringLiteral("running")},
                                  {QStringLiteral("completed_bytes"), 50},
                                  {QStringLiteral("total_bytes"), 100}});
    QCOMPARE(model.runningJobText(), QStringLiteral("Acquire image running · 50%"));

    model.addOrUpdate(QStringLiteral("job-1"), QStringLiteral("Acquire image"),
                      QJsonObject{{QStringLiteral("status"), QStringLiteral("succeeded")},
                                  {QStringLiteral("completed_bytes"), 100},
                                  {QStringLiteral("total_bytes"), 100}});
    QCOMPARE(model.runningJobText(), QString());

    model.addOrUpdate(QStringLiteral("job-2"), QStringLiteral("Verify image"),
                      QJsonObject{{QStringLiteral("status"), QStringLiteral("pending")}});
    QCOMPARE(model.runningJobText(), QString());
}

void ModelTests::windowShowsRunningJobAndReadOnlySource() {
    AppController controller;
    MainWindow window(&controller);

    QCOMPARE(window.findChildren<QStatusBar *>().size(), 1);
    auto *source = window.findChild<QLabel *>(QStringLiteral("sourceReadOnly"));
    QVERIFY(source != nullptr);
    QCOMPARE(source->text(), QStringLiteral("Source: read-only"));

    controller.taskModel()->addOrUpdate(
        QStringLiteral("job-1"), QStringLiteral("Acquire image"),
        QJsonObject{{QStringLiteral("status"), QStringLiteral("running")},
                    {QStringLiteral("completed_bytes"), 62},
                    {QStringLiteral("total_bytes"), 100}});
    QCOMPARE(window.statusBar()->currentMessage(),
             QStringLiteral("Acquire image running · 62%"));

    controller.taskModel()->addOrUpdate(
        QStringLiteral("job-1"), QStringLiteral("Acquire image"),
        QJsonObject{{QStringLiteral("status"), QStringLiteral("succeeded")},
                    {QStringLiteral("completed_bytes"), 100},
                    {QStringLiteral("total_bytes"), 100}});
    QCOMPARE(window.statusBar()->currentMessage(), controller.statusText());
}

void ModelTests::viewerRendersHexRows() {
    ViewerModel model;
    model.setHex(QJsonObject{{QStringLiteral("offset"), 16},
                             {QStringLiteral("bytes"), QJsonArray{65, 66, 67}},
                             {QStringLiteral("truncated"), true}});

    QCOMPARE(model.hexRows().size(), 1);
    const QVariantMap row = model.hexRows().first().toMap();
    QCOMPARE(row.value(QStringLiteral("offset")).toString(), QStringLiteral("00000010"));
    QCOMPARE(row.value(QStringLiteral("ascii")).toString(), QStringLiteral("ABC"));
}

void ModelTests::viewerRejectsBinaryText() {
    ViewerModel model;
    model.setText(QJsonObject{{QStringLiteral("content"), QStringLiteral("binary")},
                              {QStringLiteral("text"), QString()}});

    QVERIFY(model.text().contains(QStringLiteral("Binary content")));
}

void ModelTests::caseCreationWritesAuditLog() {
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    AppController controller;
    QSignalSpy errors(&controller, &AppController::errorRaised);
    controller.setCaseDatabasePath(directory.filePath(QStringLiteral("case.db")));
    controller.setCaseId(QUuid::createUuid().toString(QUuid::WithoutBraces));

    controller.createCase();

    QCOMPARE(errors.count(), 0);
    QFile audit(directory.filePath(QStringLiteral("audit.jsonl")));
    QVERIFY(audit.open(QIODevice::ReadOnly));
    QVERIFY(audit.readAll().contains("case.created"));
}

// UI-011 / VIEW-009: evidence-controlled text must render literally. Every Text
// element bound to model data must pin Text.PlainText; the Qt default is
// AutoText, which interprets markup as rich text and can load local resources.
void ModelTests::evidenceTextBindingsArePlainText() {
    const QStringList sources{
        QStringLiteral(":/qml/FileList.qml"),
        QStringLiteral(":/qml/EvidenceTree.qml"),
        QStringLiteral(":/qml/PropertiesPanel.qml"),
    };
    const QRegularExpression textElement(QStringLiteral("Text\\s*\\{"));
    // Expand/collapse glyphs and other computed chrome are not evidence text.
    const QRegularExpression evidenceBinding(QStringLiteral(
        "text:\\s*(row|propertyRow|model|entry)\\.(name|secondary|sizeText|typeText|metadataText|statusText|kind|group|key|value|provenance)\\b"));

    int checked = 0;
    for (const QString &path : sources) {
        QFile file(path);
        QVERIFY2(file.open(QIODevice::ReadOnly), qPrintable(path));
        const QStringList lines = QString::fromUtf8(file.readAll()).split(u'\n');
        for (int index = 0; index < lines.size(); ++index) {
            bool inlineElement = textElement.match(lines.at(index)).hasMatch()
                && evidenceBinding.match(lines.at(index)).hasMatch();
            bool blockElement = evidenceBinding.match(lines.at(index)).hasMatch();
            if (!inlineElement && !blockElement) {
                continue;
            }
            // The binding and its textFormat may sit on the same line or in the
            // element block that follows; check a bounded window either way.
            QString window = lines.at(index);
            for (int look = index + 1; look < lines.size() && look <= index + 6; ++look) {
                window += u'\n' + lines.at(look);
                if (lines.at(look).contains(u'}' ) && !inlineElement) {
                    break;
                }
            }
            QVERIFY2(window.contains(QStringLiteral("Text.PlainText")),
                     qPrintable(QStringLiteral("%1:%2 binds evidence text without Text.PlainText")
                                    .arg(path)
                                    .arg(index + 1)));
            ++checked;
        }
    }

    // Guard against the matcher silently matching nothing.
    QVERIFY2(checked >= 11, qPrintable(QStringLiteral("only %1 evidence bindings found").arg(checked)));
}

QTEST_MAIN(ModelTests)
#include "tst_models.moc"
