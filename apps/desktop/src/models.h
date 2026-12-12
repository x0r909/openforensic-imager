#pragma once

#include <QAbstractListModel>
#include <QJsonArray>
#include <QJsonObject>
#include <QList>
#include <QString>
#include <QStringList>

/// Maps verification `outcomes` to `verified`, `partial`, or `unverified`:
/// every digest matched, some matched and none failed, otherwise none.
QString verificationStateFromOutcomes(const QJsonObject &outcomes);

/// One file row's status. Deletion is the destructive state and outranks
/// metadata the parser could not type; the list row and the properties panel
/// spell it the same way.
enum class FileStatus { Allocated, Deleted, UnknownMetadata };

/// What the properties panel can say about an image without guessing: identity
/// the backend reported, plus the digests and time of the last verification the
/// desktop app observed.
struct ImageFacts {
    QString name;
    QString format;
    quint64 length = 0;
    QString path;
    QString verification;
    QDateTime verifiedAt;
    QHash<QString, QString> digests;
};

/// Classifies one backend entry by its deletion flag and TSK metadata type.
FileStatus fileStatusOf(const QJsonObject &entry);
/// The words a row and the properties panel show for `status`.
QString fileStatusText(FileStatus status);

class EvidenceTreeModel : public QAbstractListModel {
    Q_OBJECT
    Q_PROPERTY(int evidenceCount READ evidenceCount NOTIFY countChanged)

public:
    enum Role {
        NameRole = Qt::UserRole + 1,
        DepthRole,
        ExpandableRole,
        ExpandedRole,
        NodeIdRole,
        SecondaryRole,
        VerificationRole,
        VerificationToneRole,
    };

    explicit EvidenceTreeModel(QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    int evidenceCount() const;
    Q_INVOKABLE QVariantMap nodeAt(int row) const;
    Q_INVOKABLE void toggle(int row);
    Q_INVOKABLE void clear();

    void setImages(const QJsonArray &images);
    void setPartitions(const QString &imageId, const QJsonArray &partitions);
    /// Adds or replaces the Filesystem row under `imageId`, carrying the name of
    /// the partition `partitionId` it was opened from.
    void setFilesystem(const QString &imageId, const QString &partitionId,
                       const QJsonObject &filesystem);
    /// Returns the id of the open image whose source resolves to `path`, or empty.
    QString imageIdForPath(const QString &path) const;
    /// Updates one image's badge and digests in place, without a model reset, so
    /// the open row keeps its expansion and selection. Unknown ids and states are
    /// ignored.
    void setVerification(const QString &imageId, const QString &state,
                         const QHash<QString, QString> &digests = {},
                         const QDateTime &verifiedAt = {});
    /// The facts the properties panel shows for the image `imageId`; empty when
    /// no such image is open.
    ImageFacts imageFacts(const QString &imageId) const;

signals:
    void countChanged();

private:
    struct Node {
        QString id;
        QString parentId;
        QString name;
        QString kind;
        QString secondary;
        QString verification;
        int depth = 0;
        bool expandable = false;
        bool expanded = false;
        bool image = false;
        bool partition = false;
        QString path;
        quint64 offset = 0;
        QHash<QString, QString> digests;
        QDateTime verifiedAt;
        QJsonObject payload;
    };

    void rebuild();
    int indexOf(const QString &id) const;

    QList<Node> m_nodes;
    QList<Node> m_visible;
};

class FileListModel : public QAbstractListModel {
    Q_OBJECT
    /// The image / partition / directory trail, joined for display.
    Q_PROPERTY(QString breadcrumb READ breadcrumb NOTIFY breadcrumbChanged)
    /// The backend message a failed listing shows; empty in every other state.
    Q_PROPERTY(QString failureMessage READ failureMessage NOTIFY failureMessageChanged)
    /// Whether the failure happened before any directory was read, so the panel
    /// does not claim a directory could not be read.
    Q_PROPERTY(bool failedBeforeListing READ failedBeforeListing NOTIFY stateChanged)
    Q_PROPERTY(bool loading READ loading NOTIFY stateChanged)
    Q_PROPERTY(bool failed READ failed NOTIFY stateChanged)
    Q_PROPERTY(bool empty READ empty NOTIFY stateChanged)

public:
    enum Role {
        NameRole = Qt::UserRole + 1,
        SizeTextRole,
        TypeTextRole,
        MetadataTextRole,
        StatusTextRole,
        DeletedRole,
        UnknownMetadataRole,
        IsDirectoryRole,
    };

    explicit FileListModel(QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    /// The image / partition / directory trail currently shown.
    QString breadcrumb() const;
    /// The backend message for the failed state; empty otherwise.
    QString failureMessage() const;
    bool failedBeforeListing() const;
    bool loading() const;
    bool failed() const;
    /// Whether the last listing succeeded with no entries.
    bool empty() const;

    /// The raw entry for `row`, or an empty map.
    Q_INVOKABLE QVariantMap entryAt(int row) const;
    /// Returns to the no-filesystem state and drops the trail.
    void clear();
    /// Sets the image / partition / directory trail; blank parts are dropped.
    void setBreadcrumb(const QString &image, const QString &partition,
                       const QStringList &directories);
    /// Clears the rows and shows the loading state until setEntries/setError.
    void setLoading();
    /// Replaces the rows and classifies each entry's status.
    void setEntries(const QJsonArray &entries);
    /// Shows the failed state with the backend's message, keeping the trail.
    /// `beforeListing` marks a failure that happened before any directory was
    /// read, such as a filesystem that could not be opened.
    void setError(const QString &message, bool beforeListing = false);

signals:
    void breadcrumbChanged();
    void failureMessageChanged();
    void stateChanged();

private:
    enum class State { NoFilesystem, Loading, Empty, Ready, Failed };
    struct Entry {
        QJsonObject raw;
        QString name;
        QString sizeText;
        QString typeText;
        QString metadataText;
        FileStatus status = FileStatus::Allocated;
        bool directory = false;
    };

    void setState(State state);
    /// Drops the failed message, notifying only when it held one.
    void clearFailure();

    QList<Entry> m_entries;
    QString m_breadcrumb;
    QString m_failureMessage;
    bool m_failedBeforeListing = false;
    State m_state = State::NoFilesystem;
};

class PropertiesModel : public QAbstractListModel {
    Q_OBJECT

public:
    /// What the examiner has selected, plus the image it belongs to. One record
    /// so the panel renders every selection the same way.
    struct Selection {
        enum class Kind { None, Image, Partition, Filesystem, File };

        Kind kind = Kind::None;
        /// The backend's fields for the selected node.
        QJsonObject payload;
        /// The image / partition / directory trail the selection sits in.
        QString trail;
        /// The filesystem kind the entry came from, spelling timestamp semantics.
        QString filesystemKind;
        /// The facts of the image the selection belongs to; empty when the
        /// selection is not inside an open image.
        ImageFacts imageFacts;
    };

    enum Role {
        GroupRole = Qt::UserRole + 1,
        GroupStartRole,
        KeyRole,
        ValueRole,
        ProvenanceRole,
        MonospaceRole,
        BlockRole,
    };

    explicit PropertiesModel(QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    /// Renders the custom `SELECTION` / `TIMESTAMPS` / `EVIDENCE` / `SOURCE`
    /// rows for `selection`; Kind::None leaves the panel empty.
    void show(const Selection &selection);
    /// Replaces the image facts of the current selection and recomposes the
    /// panel, so a verification that finishes while a file is selected updates
    /// `EVIDENCE`. Does nothing when no selection is shown.
    void setImageFacts(const ImageFacts &facts);
    /// Renders a single labelled group, for a panel that reports an event
    /// instead of a selection. Every value renders mono: these are paths,
    /// digests, and counts, never prose.
    void showNotice(const QString &group,
                    const QList<QPair<QString, QString>> &facts);

private:
    struct Row {
        QString group;
        bool groupStart = false;
        QString key;
        QString value;
        QString provenance;
        bool monospace = false;
        bool block = false;
    };

    /// Appends one row to `m_rows` without notifying; the caller resets the
    /// model around the whole composition.
    void appendRow(const QString &group, const QString &key, const QString &value,
                   const QString &provenance = {}, bool monospace = false,
                   bool block = false);
    /// Appends the `EVIDENCE` and `SOURCE` rows for the selection's image; draws
    /// nothing when the selection has no image facts.
    void appendImageFacts();

    QList<Row> m_rows;
    Selection m_selection;
};

class TaskModel : public QAbstractListModel {
    Q_OBJECT
    Q_PROPERTY(QString runningJobText READ runningJobText NOTIFY runningJobChanged)

public:
    enum Role {
        JobIdRole = Qt::UserRole + 1,
        TitleRole,
        StatusRole,
        DetailRole,
        ProgressRole,
        CancellableRole,
    };

    explicit TaskModel(QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    void addOrUpdate(const QString &jobId, const QString &title,
                     const QJsonObject &snapshot);
    void removeCompleted();
    /// Returns the first queued or running job as status-bar text, or empty.
    QString runningJobText() const;

signals:
    void runningJobChanged();

private:
    void notifyRunningJobChanged(const QString &previousText);

    struct Row {
        QString jobId;
        QString title;
        QString status;
        QString detail;
        double progress = 0.0;
        bool cancellable = false;
    };

    QList<Row> m_rows;
};

class ViewerModel : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantList hexRows READ hexRows NOTIFY changed)
    Q_PROPERTY(QString text READ text NOTIFY changed)
    Q_PROPERTY(QString metadata READ metadata NOTIFY changed)
    Q_PROPERTY(QString signature READ signature NOTIFY changed)
    Q_PROPERTY(QString status READ status NOTIFY changed)
    Q_PROPERTY(bool loading READ loading NOTIFY changed)

public:
    explicit ViewerModel(QObject *parent = nullptr);

    QVariantList hexRows() const { return m_hexRows; }
    QString text() const { return m_text; }
    QString metadata() const { return m_metadata; }
    QString signature() const { return m_signature; }
    QString status() const { return m_status; }
    bool loading() const { return m_loading; }

    void setLoading(const QString &what);
    void setHex(const QJsonObject &page);
    void setText(const QJsonObject &preview);
    void setSignature(const QJsonObject &signature);
    void setMetadata(const QString &metadata);
    void setError(const QString &message);
    void clear();

signals:
    void changed();

private:
    QVariantList m_hexRows;
    QString m_text;
    QString m_metadata;
    QString m_signature;
    QString m_status;
    bool m_loading = false;
};
