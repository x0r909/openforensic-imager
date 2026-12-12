#include "models.h"

#include <QDateTime>
#include <QFileInfo>
#include <QLocale>
#include <QTimeZone>

#include <cmath>

namespace {

/// Decimal units, as the design writes sizes: a 512 GB drive reads `512 GB`
/// rather than 476.8 GiB, and a whole value keeps no decimal.
QString humanBytes(quint64 bytes) {
    static const char *units[] = {"B", "KB", "MB", "GB", "TB"};
    double value = static_cast<double>(bytes);
    int unit = 0;
    while (value >= 1000.0 && unit < 4) {
        value /= 1000.0;
        unit++;
    }
    if (unit == 0) {
        return QString::number(bytes) + QStringLiteral(" B");
    }
    double rounded = std::round(value * 10.0) / 10.0;
    if (rounded >= 1000.0 && unit < 4) {
        rounded /= 1000.0;
        unit++;
    }
    if (rounded == std::round(rounded)) {
        return QString::number(static_cast<quint64>(rounded)) + QLatin1Char(' ')
            + units[unit];
    }
    return QString::number(rounded, 'f', 1) + QLatin1Char(' ') + units[unit];
}

/// The row label for an image format: upper case, with the EWF container's
/// `EWF1_E01` parser label shown as the `EWF1` the examiner reads.
QString formatLabel(const QString &format) {
    const QString upper = format.trimmed().toUpper();
    return upper == QStringLiteral("EWF1_E01") ? QStringLiteral("EWF1") : upper;
}

/// The badge words for a verification state. An empty state draws no badge,
/// and any state this build does not name reads as unverified rather than
/// silently passing for a verified image.
QString verificationText(const QString &state) {
    if (state == QStringLiteral("verified")) {
        return QStringLiteral("Verified");
    }
    if (state == QStringLiteral("partial")) {
        return QStringLiteral("Partial");
    }
    return state.isEmpty() ? QString() : QStringLiteral("Unverified");
}

/// Whether `state` is one the evidence row draws a badge for.
bool isVerificationState(const QString &state) {
    return state == QStringLiteral("verified") || state == QStringLiteral("partial")
        || state == QStringLiteral("unverified");
}

QString objectType(quint32 metadataType) {
    switch (metadataType) {
    case 1: return QStringLiteral("File");
    case 2: return QStringLiteral("Directory");
    case 3: return QStringLiteral("FIFO");
    case 4: return QStringLiteral("Character device");
    case 5: return QStringLiteral("Block device");
    case 6: return QStringLiteral("Symlink");
    case 8: return QStringLiteral("Socket");
    default: return QStringLiteral("Unknown");
    }
}

/// Joins the trail with " / ", dropping blanks so a missing partition or image
/// never leaves a doubled separator.
QString composeBreadcrumb(const QStringList &segments) {
    QStringList parts;
    for (const QString &raw : segments) {
        const QString segment = raw.trimmed();
        if (!segment.isEmpty()) {
            parts.append(segment);
        }
    }
    return parts.join(QStringLiteral(" / "));
}

/// The filesystem as the design names it in a provenance line: `NTFS`, `FAT32`,
/// `exFAT`, `Ext4`, or the backend's own token when this build does not know it.
QString systemLabel(const QString &kind) {
    if (kind == QStringLiteral("ntfs")) {
        return QStringLiteral("NTFS");
    }
    if (kind == QStringLiteral("fat32")) {
        return QStringLiteral("FAT32");
    }
    if (kind == QStringLiteral("fat16")) {
        return QStringLiteral("FAT16");
    }
    if (kind == QStringLiteral("fat12")) {
        return QStringLiteral("FAT12");
    }
    if (kind == QStringLiteral("exfat")) {
        return QStringLiteral("exFAT");
    }
    if (kind == QStringLiteral("ext2")) {
        return QStringLiteral("Ext2");
    }
    if (kind == QStringLiteral("ext3")) {
        return QStringLiteral("Ext3");
    }
    if (kind == QStringLiteral("ext4")) {
        return QStringLiteral("Ext4");
    }
    return kind.isEmpty() ? QStringLiteral("Unknown filesystem") : kind;
}

/// A timestamp as `value` and `provenance`: the source semantics are shown, never
/// normalized, so an assumed or truncated value can be read as such (ADR-007).
struct TimestampRow {
    QString value;
    QString provenance;
};

TimestampRow timestampRow(const QString &filesystemKind, const QJsonValue &value) {
    if (!value.isObject()) {
        return {QStringLiteral("Unavailable"), QStringLiteral("Not recorded")};
    }
    const QJsonObject object = value.toObject();
    const qint64 seconds =
        object.value(QStringLiteral("seconds_since_epoch")).toVariant().toLongLong();
    const qint64 nanoseconds =
        object.value(QStringLiteral("nanoseconds")).toVariant().toLongLong();
    const QString semantics = object.value(QStringLiteral("semantics")).toString();
    const QString system = systemLabel(filesystemKind);
    const QDateTime utc = QDateTime::fromSecsSinceEpoch(seconds, QTimeZone::UTC);
    // The field that cannot hold the value is the one named, so an examiner can
    // tell a truncated year from a fractional second that does not exist.
    if (!utc.isValid()) {
        return {QStringLiteral("Out of range"),
                QStringLiteral("Out of range (%1 seconds)").arg(system.toLower())};
    }
    if (nanoseconds < 0 || nanoseconds >= 1000000000) {
        return {QStringLiteral("Out of range"),
                QStringLiteral("Out of range (%1 nanoseconds)").arg(system.toLower())};
    }
    const QString rendered = utc.toString(QStringLiteral("yyyy-MM-dd HH:mm:ss"));
    if (semantics == QStringLiteral("utc")) {
        const QString provenance =
            filesystemKind == QStringLiteral("ntfs")
            ? QStringLiteral("NTFS $STANDARD_INFORMATION (UTC)")
            : QStringLiteral("%1 (UTC)").arg(system);
        return {rendered + QStringLiteral(" UTC"), provenance};
    }
    if (semantics == QStringLiteral("local_wall_clock")) {
        return {rendered + QStringLiteral(" (local)"),
                QStringLiteral("%1 local time (assumed)").arg(system)};
    }
    return {rendered, QStringLiteral("%1 semantics unknown").arg(system)};
}

} // namespace

FileStatus fileStatusOf(const QJsonObject &entry) {
    if (entry.value(QStringLiteral("deleted")).toBool()) {
        return FileStatus::Deleted;
    }
    // TSK's undefined metadata type (0) is what "Unknown metadata" means here.
    return entry.value(QStringLiteral("metadata_type")).toVariant().toUInt() == 0
        ? FileStatus::UnknownMetadata
        : FileStatus::Allocated;
}

QString fileStatusText(FileStatus status) {
    switch (status) {
    case FileStatus::Deleted: return QStringLiteral("Deleted");
    case FileStatus::UnknownMetadata: return QStringLiteral("Unknown metadata");
    case FileStatus::Allocated: return QStringLiteral("Allocated");
    }
    return QStringLiteral("Allocated");
}

QString verificationStateFromOutcomes(const QJsonObject &outcomes) {
    if (outcomes.isEmpty()) {
        return QStringLiteral("unverified");
    }
    bool allMatched = true;
    bool anyMatched = false;
    bool anyFailed = false;
    for (auto it = outcomes.begin(); it != outcomes.end(); ++it) {
        const QString outcome = it.value().toString();
        if (outcome == QStringLiteral("match")) {
            anyMatched = true;
        } else {
            allMatched = false;
            if (outcome != QStringLiteral("not_available")) {
                anyFailed = true;
            }
        }
    }
    if (allMatched) {
        return QStringLiteral("verified");
    }
    if (anyFailed) {
        return QStringLiteral("unverified");
    }
    return anyMatched ? QStringLiteral("partial") : QStringLiteral("unverified");
}

EvidenceTreeModel::EvidenceTreeModel(QObject *parent) : QAbstractListModel(parent) {}

int EvidenceTreeModel::rowCount(const QModelIndex &parent) const {
    return parent.isValid() ? 0 : m_visible.size();
}

QVariant EvidenceTreeModel::data(const QModelIndex &index, int role) const {
    if (!index.isValid() || index.row() < 0 || index.row() >= m_visible.size()) {
        return {};
    }
    const Node &node = m_visible.at(index.row());
    switch (role) {
    case NameRole: return node.name;
    case DepthRole: return node.depth;
    case ExpandableRole: return node.expandable;
    case ExpandedRole: return node.expanded;
    case NodeIdRole: return node.id;
    case SecondaryRole: return node.secondary;
    case VerificationRole: return verificationText(node.verification);
    case VerificationToneRole: return node.verification;
    default: return {};
    }
}

QHash<int, QByteArray> EvidenceTreeModel::roleNames() const {
    return {
        {NameRole, "name"},
        {DepthRole, "depth"},
        {ExpandableRole, "expandable"},
        {ExpandedRole, "expanded"},
        {NodeIdRole, "nodeId"},
        {SecondaryRole, "secondary"},
        {VerificationRole, "verification"},
        {VerificationToneRole, "verificationTone"},
    };
}

int EvidenceTreeModel::evidenceCount() const {
    return static_cast<int>(std::count_if(m_nodes.begin(), m_nodes.end(),
                                          [](const Node &node) { return node.image; }));
}

QVariantMap EvidenceTreeModel::nodeAt(int row) const {
    if (row < 0 || row >= m_visible.size()) {
        return {};
    }
    const Node &node = m_visible.at(row);
    return {
        {QStringLiteral("id"), node.id},
        {QStringLiteral("parentId"), node.parentId},
        {QStringLiteral("name"), node.name},
        {QStringLiteral("image"), node.image},
        {QStringLiteral("partition"), node.partition},
        {QStringLiteral("expandable"), node.expandable},
        {QStringLiteral("path"), node.path},
        {QStringLiteral("offset"), QVariant::fromValue(node.offset)},
        {QStringLiteral("payload"), node.payload.toVariantMap()},
    };
}

void EvidenceTreeModel::toggle(int row) {
    if (row < 0 || row >= m_visible.size()) {
        return;
    }
    const QString id = m_visible.at(row).id;
    const int stored = indexOf(id);
    if (stored < 0) {
        return;
    }
    m_nodes[stored].expanded = !m_nodes[stored].expanded;
    rebuild();
}

void EvidenceTreeModel::clear() {
    beginResetModel();
    m_nodes.clear();
    m_visible.clear();
    endResetModel();
    emit countChanged();
}

void EvidenceTreeModel::setImages(const QJsonArray &images) {
    beginResetModel();
    m_nodes.clear();
    for (const QJsonValue &value : images) {
        const QJsonObject object = value.toObject();
        Node node;
        node.id = object.value(QStringLiteral("id")).toString();
        node.name = object.value(QStringLiteral("name")).toString();
        node.kind = formatLabel(object.value(QStringLiteral("format")).toString());
        const quint64 length =
            object.value(QStringLiteral("length")).toVariant().toULongLong();
        node.secondary = node.kind;
        if (length > 0) {
            node.secondary = node.kind.isEmpty()
                ? humanBytes(length)
                : node.kind + QStringLiteral(" · ") + humanBytes(length);
        }
        node.depth = 0;
        node.expandable = true;
        node.expanded = true;
        node.image = true;
        node.verification = QStringLiteral("unverified");
        node.path = object.value(QStringLiteral("path")).toString();
        node.payload = object;
        m_nodes.append(node);
    }
    endResetModel();
    rebuild();
    emit countChanged();
}

void EvidenceTreeModel::setPartitions(const QString &imageId, const QJsonArray &partitions) {
    QList<Node> retained;
    for (const Node &node : std::as_const(m_nodes)) {
        if (!(node.parentId == imageId && node.partition)) {
            retained.append(node);
        }
    }
    const int imageIndex = indexOf(imageId);
    const QString imagePath = imageIndex >= 0 ? m_nodes.at(imageIndex).path : QString();
    for (const QJsonValue &value : partitions) {
        const QJsonObject object = value.toObject();
        if (object.value(QStringLiteral("allocated")).toBool() == false) {
            continue;
        }
        Node node;
        node.id = imageId + QStringLiteral(":partition:")
            + QString::number(object.value(QStringLiteral("address")).toVariant().toULongLong());
        node.parentId = imageId;
        node.name = object.value(QStringLiteral("description")).toString();
        if (node.name.isEmpty()) {
            node.name = QStringLiteral("Partition");
        }
        node.kind = humanBytes(object.value(QStringLiteral("length_bytes")).toVariant().toULongLong());
        node.secondary = node.kind;
        node.depth = 1;
        node.expandable = true;
        node.partition = true;
        node.path = imagePath;
        node.offset = object.value(QStringLiteral("offset_bytes")).toVariant().toULongLong();
        node.payload = object;
        retained.append(node);
    }
    beginResetModel();
    m_nodes = retained;
    endResetModel();
    rebuild();
}

void EvidenceTreeModel::setFilesystem(const QString &imageId, const QString &partitionId,
                                      const QJsonObject &filesystem) {
    QList<Node> retained;
    for (const Node &node : std::as_const(m_nodes)) {
        if (node.id != imageId + QStringLiteral(":filesystem")) {
            retained.append(node);
        }
    }
    Node node;
    node.id = imageId + QStringLiteral(":filesystem");
    node.parentId = imageId;
    node.name = QStringLiteral("Filesystem");
    node.kind = filesystem.value(QStringLiteral("kind")).toString();
    node.secondary = node.kind;
    node.depth = 1;
    node.path = filesystem.value(QStringLiteral("path")).toString();
    node.offset = filesystem.value(QStringLiteral("offset_bytes")).toVariant().toULongLong();
    // The tree shows one Filesystem row, so carry the partition it was opened
    // from: the file list breadcrumb names the partition, not this generic row.
    QJsonObject payload = filesystem;
    const int partitionIndex = indexOf(partitionId);
    if (partitionIndex >= 0 && m_nodes.at(partitionIndex).partition) {
        payload.insert(QStringLiteral("partition_description"),
                       m_nodes.at(partitionIndex).name);
    }
    node.payload = payload;
    retained.append(node);
    beginResetModel();
    m_nodes = retained;
    endResetModel();
    rebuild();
}

void EvidenceTreeModel::rebuild() {
    beginResetModel();
    m_visible.clear();
    for (const Node &node : std::as_const(m_nodes)) {
        bool parentVisible = true;
        if (!node.parentId.isEmpty()) {
            const int parentIndex = indexOf(node.parentId);
            parentVisible = parentIndex >= 0 && m_nodes.at(parentIndex).expanded;
        }
        if (parentVisible) {
            m_visible.append(node);
        }
    }
    endResetModel();
}

int EvidenceTreeModel::indexOf(const QString &id) const {
    for (int i = 0; i < m_nodes.size(); ++i) {
        if (m_nodes.at(i).id == id) {
            return i;
        }
    }
    return -1;
}

QString EvidenceTreeModel::imageIdForPath(const QString &path) const {
    const QString canonical = QFileInfo(path).canonicalFilePath();
    if (canonical.isEmpty()) {
        return {};
    }
    for (const Node &node : m_nodes) {
        if (node.image && QFileInfo(node.path).canonicalFilePath() == canonical) {
            return node.id;
        }
    }
    return {};
}

ImageFacts EvidenceTreeModel::imageFacts(const QString &imageId) const {
    const int stored = indexOf(imageId);
    if (stored < 0 || !m_nodes.at(stored).image) {
        return {};
    }
    const Node &node = m_nodes.at(stored);
    ImageFacts facts;
    facts.name = node.name;
    facts.format = node.payload.value(QStringLiteral("format")).toString();
    facts.length = node.payload.value(QStringLiteral("length")).toVariant().toULongLong();
    facts.path = node.path;
    facts.verification = node.verification;
    facts.verifiedAt = node.verifiedAt;
    facts.digests = node.digests;
    return facts;
}

void EvidenceTreeModel::setVerification(const QString &imageId, const QString &state,
                                        const QHash<QString, QString> &digests,
                                        const QDateTime &verifiedAt) {
    if (!isVerificationState(state)) {
        return;
    }
    const int stored = indexOf(imageId);
    if (stored < 0 || !m_nodes.at(stored).image) {
        return;
    }
    if (m_nodes.at(stored).verification == state && m_nodes.at(stored).digests == digests
        && m_nodes.at(stored).verifiedAt == verifiedAt) {
        return;
    }
    m_nodes[stored].digests = digests;
    m_nodes[stored].verifiedAt = verifiedAt;
    m_nodes[stored].verification = state;
    for (int row = 0; row < m_visible.size(); ++row) {
        if (m_visible.at(row).id == imageId) {
            // data() reads the visible copy, not m_nodes.
            m_visible[row].verification = state;
            const QModelIndex changed = index(row, 0);
            emit dataChanged(changed, changed,
                             {VerificationRole, VerificationToneRole});
            return;
        }
    }
}

FileListModel::FileListModel(QObject *parent) : QAbstractListModel(parent) {}

int FileListModel::rowCount(const QModelIndex &parent) const {
    return parent.isValid() ? 0 : m_entries.size();
}

QVariant FileListModel::data(const QModelIndex &index, int role) const {
    if (!index.isValid() || index.row() < 0 || index.row() >= m_entries.size()) {
        return {};
    }
    const Entry &entry = m_entries.at(index.row());
    switch (role) {
    case NameRole: return entry.name;
    case SizeTextRole: return entry.sizeText;
    case TypeTextRole: return entry.typeText;
    case MetadataTextRole: return entry.metadataText;
    case StatusTextRole: return fileStatusText(entry.status);
    case DeletedRole: return entry.status == FileStatus::Deleted;
    case UnknownMetadataRole: return entry.status == FileStatus::UnknownMetadata;
    case IsDirectoryRole: return entry.directory;
    default: return {};
    }
}

QHash<int, QByteArray> FileListModel::roleNames() const {
    return {
        {NameRole, "name"},
        {SizeTextRole, "sizeText"},
        {TypeTextRole, "typeText"},
        {MetadataTextRole, "metadataText"},
        {StatusTextRole, "statusText"},
        {DeletedRole, "deleted"},
        {UnknownMetadataRole, "unknownMetadata"},
        {IsDirectoryRole, "isDirectory"},
    };
}

QString FileListModel::breadcrumb() const { return m_breadcrumb; }
QString FileListModel::failureMessage() const { return m_failureMessage; }
bool FileListModel::failedBeforeListing() const { return m_failedBeforeListing; }
bool FileListModel::loading() const { return m_state == State::Loading; }
bool FileListModel::failed() const { return m_state == State::Failed; }
bool FileListModel::empty() const { return m_state == State::Empty; }

QVariantMap FileListModel::entryAt(int row) const {
    if (row < 0 || row >= m_entries.size()) {
        return {};
    }
    return m_entries.at(row).raw.toVariantMap();
}

void FileListModel::setState(State state) {
    if (m_state == state) {
        return;
    }
    m_state = state;
    emit stateChanged();
}

void FileListModel::clearFailure() {
    if (m_failureMessage.isEmpty()) {
        return;
    }
    m_failureMessage.clear();
    emit failureMessageChanged();
}

void FileListModel::clear() {
    beginResetModel();
    m_entries.clear();
    endResetModel();
    clearFailure();
    m_failedBeforeListing = false;
    if (!m_breadcrumb.isEmpty()) {
        m_breadcrumb.clear();
        emit breadcrumbChanged();
    }
    setState(State::NoFilesystem);
}

void FileListModel::setBreadcrumb(const QString &image, const QString &partition,
                                  const QStringList &directories) {
    QStringList segments{image, partition};
    segments.append(directories);
    const QString breadcrumb = composeBreadcrumb(segments);
    if (m_breadcrumb == breadcrumb) {
        return;
    }
    m_breadcrumb = breadcrumb;
    emit breadcrumbChanged();
}

void FileListModel::setLoading() {
    beginResetModel();
    m_entries.clear();
    endResetModel();
    clearFailure();
    m_failedBeforeListing = false;
    setState(State::Loading);
}

void FileListModel::setEntries(const QJsonArray &entries) {
    beginResetModel();
    m_entries.clear();
    for (const QJsonValue &value : entries) {
        const QJsonObject object = value.toObject();
        Entry entry;
        entry.raw = object;
        entry.name = object.value(QStringLiteral("name")).toString();
        entry.directory = object.value(QStringLiteral("is_directory")).toBool();
        const quint32 metadataType =
            object.value(QStringLiteral("metadata_type")).toVariant().toUInt();
        entry.status = fileStatusOf(object);
        const quint64 size = object.value(QStringLiteral("size")).toVariant().toULongLong();
        entry.sizeText = entry.directory ? QStringLiteral("—") : humanBytes(size);
        entry.typeText = objectType(metadataType);
        entry.metadataText = QString::number(
            object.value(QStringLiteral("metadata_address")).toVariant().toULongLong());
        m_entries.append(entry);
    }
    endResetModel();
    clearFailure();
    m_failedBeforeListing = false;
    setState(entries.isEmpty() ? State::Empty : State::Ready);
}

void FileListModel::setError(const QString &message, bool beforeListing) {
    beginResetModel();
    m_entries.clear();
    endResetModel();
    m_failedBeforeListing = beforeListing;
    if (m_failureMessage != message) {
        m_failureMessage = message;
        emit failureMessageChanged();
    }
    setState(State::Failed);
}

PropertiesModel::PropertiesModel(QObject *parent) : QAbstractListModel(parent) {}

int PropertiesModel::rowCount(const QModelIndex &parent) const {
    return parent.isValid() ? 0 : m_rows.size();
}

QVariant PropertiesModel::data(const QModelIndex &index, int role) const {
    if (!index.isValid() || index.row() < 0 || index.row() >= m_rows.size()) {
        return {};
    }
    const Row &row = m_rows.at(index.row());
    switch (role) {
    case GroupRole: return row.group;
    case GroupStartRole: return row.groupStart;
    case KeyRole: return row.key;
    case ValueRole: return row.value;
    case ProvenanceRole: return row.provenance;
    case MonospaceRole: return row.monospace;
    case BlockRole: return row.block;
    default: return {};
    }
}

QHash<int, QByteArray> PropertiesModel::roleNames() const {
    return {
        {GroupRole, "group"},
        {GroupStartRole, "groupStart"},
        {KeyRole, "key"},
        {ValueRole, "value"},
        {ProvenanceRole, "provenance"},
        {MonospaceRole, "monospace"},
        {BlockRole, "block"},
    };
}

void PropertiesModel::appendRow(const QString &group, const QString &key,
                                const QString &value, const QString &provenance,
                                bool monospace, bool block) {
    Row row;
    row.group = group;
    row.groupStart = m_rows.isEmpty() || m_rows.last().group != group;
    row.key = key;
    row.value = value;
    row.provenance = provenance;
    row.monospace = monospace;
    row.block = block;
    m_rows.append(row);
}

void PropertiesModel::show(const Selection &selection) {
    beginResetModel();
    m_selection = selection;
    m_rows.clear();
    const QJsonObject &payload = m_selection.payload;
    switch (m_selection.kind) {
    case Selection::Kind::None:
        break;
    case Selection::Kind::Image:
        appendRow(QStringLiteral("SELECTION"), QStringLiteral("Name"),
                  payload.value(QStringLiteral("name")).toString());
        appendRow(QStringLiteral("SELECTION"), QStringLiteral("Format"),
                  formatLabel(payload.value(QStringLiteral("format")).toString()));
        appendRow(QStringLiteral("SELECTION"), QStringLiteral("Size"),
                  humanBytes(payload.value(QStringLiteral("length")).toVariant().toULongLong()));
        break;
    case Selection::Kind::Partition:
        appendRow(QStringLiteral("SELECTION"), QStringLiteral("Name"),
                  payload.value(QStringLiteral("description")).toString());
        appendRow(QStringLiteral("SELECTION"), QStringLiteral("Kind"),
                  systemLabel(payload.value(QStringLiteral("kind")).toString()));
        appendRow(QStringLiteral("SELECTION"), QStringLiteral("Offset"),
                  humanBytes(payload.value(QStringLiteral("offset_bytes"))
                                 .toVariant().toULongLong()),
                  {}, true);
        appendRow(QStringLiteral("SELECTION"), QStringLiteral("Length"),
                  humanBytes(payload.value(QStringLiteral("length_bytes"))
                                 .toVariant().toULongLong()));
        if (payload.contains(QStringLiteral("block_size"))) {
            appendRow(QStringLiteral("SELECTION"), QStringLiteral("Block size"),
                      QString::number(payload.value(QStringLiteral("block_size"))
                                          .toVariant().toULongLong()),
                      {}, true);
        }
        appendRow(QStringLiteral("SELECTION"), QStringLiteral("Start sector"),
                  QString::number(payload.value(QStringLiteral("start_sector"))
                                      .toVariant().toULongLong()),
                  {}, true);
        appendRow(QStringLiteral("SELECTION"), QStringLiteral("Sectors"),
                  QString::number(payload.value(QStringLiteral("sector_count"))
                                      .toVariant().toULongLong()),
                  {}, true);
        break;
    case Selection::Kind::Filesystem:
        // The node the examiner opened to list entries: the volume, not a
        // partition table row, so it names itself and carries the volume facts.
        appendRow(QStringLiteral("SELECTION"), QStringLiteral("Name"),
                  QStringLiteral("Filesystem"));
        appendRow(QStringLiteral("SELECTION"), QStringLiteral("Kind"),
                  systemLabel(payload.value(QStringLiteral("kind")).toString()));
        appendRow(QStringLiteral("SELECTION"), QStringLiteral("Offset"),
                  humanBytes(payload.value(QStringLiteral("offset_bytes"))
                                 .toVariant().toULongLong()),
                  {}, true);
        appendRow(QStringLiteral("SELECTION"), QStringLiteral("Block size"),
                  QString::number(payload.value(QStringLiteral("block_size"))
                                      .toVariant().toULongLong()),
                  {}, true);
        break;
    case Selection::Kind::File: {
        const QString name = payload.value(QStringLiteral("name")).toString();
        appendRow(QStringLiteral("SELECTION"), QStringLiteral("Name"), name);
        if (!m_selection.trail.isEmpty()) {
            appendRow(QStringLiteral("SELECTION"), QStringLiteral("Path"),
                      m_selection.trail + QLatin1Char('/') + name, {}, true);
        }
        appendRow(QStringLiteral("SELECTION"), QStringLiteral("Size"),
                  humanBytes(payload.value(QStringLiteral("size")).toVariant().toULongLong()));
        appendRow(QStringLiteral("SELECTION"), QStringLiteral("Status"),
                  fileStatusText(fileStatusOf(payload)));
        appendRow(QStringLiteral("SELECTION"), QStringLiteral("Metadata"),
                  QString::number(payload.value(QStringLiteral("metadata_address"))
                                      .toVariant().toULongLong()),
                  {}, true);
        // The design's order: created, modified, accessed, entry modified. Each
        // timestamp carries its own provenance rather than one shared note.
        const struct {
            const char *key;
            const char *field;
        } timestamps[] = {
            {"Created", "crtime"},
            {"Modified", "mtime"},
            {"Accessed", "atime"},
            {"Entry modified", "ctime"},
        };
        for (const auto &timestamp : timestamps) {
            const TimestampRow row = timestampRow(
                m_selection.filesystemKind,
                payload.value(QLatin1String(timestamp.field)));
            // A timestamp is a technical value, so it reads in mono like a path.
            appendRow(QStringLiteral("TIMESTAMPS"), QLatin1String(timestamp.key),
                      row.value, row.provenance, true);
        }
        break;
    }
    }
    appendImageFacts();
    endResetModel();
}

void PropertiesModel::setImageFacts(const ImageFacts &facts) {
    if (m_selection.kind == Selection::Kind::None) {
        return;
    }
    // Recompose the whole panel through `show`, so `EVIDENCE` cannot drift from
    // the selection rows it sits under.
    Selection selection = m_selection;
    selection.imageFacts = facts;
    show(selection);
}

void PropertiesModel::showNotice(const QString &group,
                                 const QList<QPair<QString, QString>> &facts) {
    beginResetModel();
    m_selection = {};
    m_rows.clear();
    for (const auto &fact : facts) {
        appendRow(group, fact.first, fact.second, {}, true);
    }
    endResetModel();
}

void PropertiesModel::appendImageFacts() {
    const ImageFacts &image = m_selection.imageFacts;
    if (image.name.isEmpty() && image.path.isEmpty()) {
        return;
    }
    appendRow(QStringLiteral("EVIDENCE"), QStringLiteral("Name"), image.name);
    appendRow(QStringLiteral("EVIDENCE"), QStringLiteral("Format"),
              formatLabel(image.format));
    appendRow(QStringLiteral("EVIDENCE"), QStringLiteral("Size"),
              humanBytes(image.length));
    appendRow(QStringLiteral("EVIDENCE"), QStringLiteral("State"),
              image.verification.isEmpty() ? QStringLiteral("Not verified")
                                           : verificationText(image.verification));
    if (image.verifiedAt.isValid()) {
        // `14:41 UTC · match`, as the reference frame writes it: the time the
        // verification finished beside the word for its outcome.
        const QString outcome = image.verification == QStringLiteral("verified")
            ? QStringLiteral("match")
            : verificationText(image.verification).toLower();
        appendRow(QStringLiteral("EVIDENCE"), QStringLiteral("Verified"),
                  image.verifiedAt.toString(QStringLiteral("HH:mm UTC"))
                      + QStringLiteral(" · ") + outcome);
    }
    // Digests read in the order an examiner checks them; SHA-256 is the block the
    // design gives its own lines, because it is the one written in reports.
    static const struct {
        const char *algorithm;
        const char *label;
    } algorithms[] = {
        {"md5", "MD5"},
        {"sha1", "SHA-1"},
        {"sha256", "SHA-256"},
        {"sha512", "SHA-512"},
    };
    for (const auto &algorithm : algorithms) {
        const QString digest = image.digests.value(QLatin1String(algorithm.algorithm));
        if (digest.isEmpty()) {
            continue;
        }
        const QString label = QLatin1String(algorithm.label);
        appendRow(QStringLiteral("EVIDENCE"), label, digest, {}, true,
                  label == QStringLiteral("SHA-256"));
    }
    appendRow(QStringLiteral("SOURCE"), QStringLiteral("Path"), image.path, {}, true);
    appendRow(QStringLiteral("SOURCE"), QStringLiteral("Device"),
              QStringLiteral("Not recorded"), {}, true);
    appendRow(QStringLiteral("SOURCE"), QStringLiteral("Access"),
              QStringLiteral("Read-only"));
}

TaskModel::TaskModel(QObject *parent) : QAbstractListModel(parent) {}

int TaskModel::rowCount(const QModelIndex &parent) const {
    return parent.isValid() ? 0 : m_rows.size();
}

QVariant TaskModel::data(const QModelIndex &index, int role) const {
    if (!index.isValid() || index.row() < 0 || index.row() >= m_rows.size()) {
        return {};
    }
    const Row &row = m_rows.at(index.row());
    switch (role) {
    case JobIdRole: return row.jobId;
    case TitleRole: return row.title;
    case StatusRole: return row.status;
    case DetailRole: return row.detail;
    case ProgressRole: return row.progress;
    case CancellableRole: return row.cancellable;
    default: return {};
    }
}

QHash<int, QByteArray> TaskModel::roleNames() const {
    return {
        {JobIdRole, "jobId"},
        {TitleRole, "title"},
        {StatusRole, "status"},
        {DetailRole, "detail"},
        {ProgressRole, "progress"},
        {CancellableRole, "cancellable"},
    };
}

QString TaskModel::runningJobText() const {
    for (const Row &row : m_rows) {
        if (row.status != QStringLiteral("running")) {
            continue;
        }
        QString text = row.title + QStringLiteral(" running");
        if (row.progress > 0.0) {
            text += QStringLiteral(" · %1%").arg(qRound(row.progress * 100.0));
        }
        return text;
    }
    return {};
}

void TaskModel::notifyRunningJobChanged(const QString &previousText) {
    if (previousText != runningJobText()) {
        emit runningJobChanged();
    }
}

void TaskModel::addOrUpdate(const QString &jobId, const QString &title,
                            const QJsonObject &snapshot) {
    const QString previousJobText = runningJobText();
    const QString status = snapshot.value(QStringLiteral("status")).toString();
    const quint64 completed =
        snapshot.value(QStringLiteral("completed_bytes")).toVariant().toULongLong();
    const quint64 total =
        snapshot.value(QStringLiteral("total_bytes")).toVariant().toULongLong();
    const QString detail = snapshot.value(QStringLiteral("message")).toString();
    const bool cancellable = status == QStringLiteral("pending")
        || status == QStringLiteral("running");
    const double progress = total == 0 ? 0.0
        : qBound(0.0, static_cast<double>(completed) / static_cast<double>(total), 1.0);

    for (int i = 0; i < m_rows.size(); ++i) {
        if (m_rows.at(i).jobId == jobId) {
            m_rows[i].status = status;
            m_rows[i].detail = detail;
            m_rows[i].progress = progress;
            m_rows[i].cancellable = cancellable;
            emit dataChanged(index(i), index(i));
            notifyRunningJobChanged(previousJobText);
            return;
        }
    }
    Row row;
    row.jobId = jobId;
    row.title = title;
    row.status = status;
    row.detail = detail;
    row.progress = progress;
    row.cancellable = cancellable;
    beginInsertRows({}, m_rows.size(), m_rows.size());
    m_rows.append(row);
    endInsertRows();
    notifyRunningJobChanged(previousJobText);
}

void TaskModel::removeCompleted() {
    const QString previousJobText = runningJobText();
    for (int i = m_rows.size() - 1; i >= 0; --i) {
        const QString &status = m_rows.at(i).status;
        if (status == QStringLiteral("succeeded")
            || status == QStringLiteral("failed")
            || status == QStringLiteral("cancelled")
            || status == QStringLiteral("partial")) {
            beginRemoveRows({}, i, i);
            m_rows.removeAt(i);
            endRemoveRows();
        }
    }
    notifyRunningJobChanged(previousJobText);
}

ViewerModel::ViewerModel(QObject *parent) : QObject(parent) {}

void ViewerModel::setLoading(const QString &what) {
    m_loading = true;
    m_status = what;
    emit changed();
}

void ViewerModel::setHex(const QJsonObject &page) {
    m_hexRows.clear();
    const QJsonArray bytes = page.value(QStringLiteral("bytes")).toArray();
    const quint64 base = page.value(QStringLiteral("offset")).toVariant().toULongLong();
    for (int start = 0; start < bytes.size(); start += 16) {
        QString hex;
        QString ascii;
        for (int i = start; i < qMin(start + 16, bytes.size()); ++i) {
            const int value = bytes.at(i).toInt();
            if (!hex.isEmpty()) {
                hex += QLatin1Char(' ');
            }
            hex += QStringLiteral("%1").arg(value, 2, 16, QLatin1Char('0'));
            ascii += (value >= 32 && value < 127) ? QChar(value) : QLatin1Char('.');
        }
        m_hexRows.append(QVariantMap{
            {QStringLiteral("offset"),
             QStringLiteral("%1").arg(base + static_cast<quint64>(start), 8, 16, QLatin1Char('0'))},
            {QStringLiteral("hex"), hex},
            {QStringLiteral("ascii"), ascii},
        });
    }
    m_loading = false;
    m_status = page.value(QStringLiteral("truncated")).toBool()
        ? QStringLiteral("Preview is limited to the requested page.")
        : QStringLiteral("Hex page loaded.");
    emit changed();
}

void ViewerModel::setText(const QJsonObject &preview) {
    const QString content = preview.value(QStringLiteral("content")).toString();
    if (content == QStringLiteral("binary")) {
        m_text = QStringLiteral("Binary content is not rendered as text. Use the hex viewer.");
    } else {
        m_text = preview.value(QStringLiteral("text")).toString();
    }
    m_loading = false;
    emit changed();
}

void ViewerModel::setSignature(const QJsonObject &signature) {
    const QString kind = signature.value(QStringLiteral("kind")).toString();
    const QString category = signature.value(QStringLiteral("category")).toString();
    m_signature = kind.isEmpty()
        ? QStringLiteral("Unknown")
        : kind.toUpper() + QStringLiteral(" (") + category + QLatin1Char(')');
    emit changed();
}

void ViewerModel::setMetadata(const QString &metadata) {
    m_metadata = metadata;
    emit changed();
}

void ViewerModel::setError(const QString &message) {
    m_loading = false;
    m_status = message;
    emit changed();
}

void ViewerModel::clear() {
    m_hexRows.clear();
    m_text.clear();
    m_metadata.clear();
    m_signature.clear();
    m_status.clear();
    m_loading = false;
    emit changed();
}
