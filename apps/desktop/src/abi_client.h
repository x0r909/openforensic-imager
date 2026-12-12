#pragma once

#include <QJsonObject>
#include <QString>

struct ofi_job_manager;

/// The service calls the desktop app needs. AbiClient is the shipped
/// implementation; tests substitute their own so request bookkeeping is
/// exercised without the native service.
class JobBackend {
public:
    virtual ~JobBackend() = default;

    /// Queues `request` and returns its job id, or an empty string with the
    /// reason in `error`.
    virtual QString submit(const QJsonObject &request, QString *error) = 0;
    /// Returns the job envelope once the job has a state, or an empty object
    /// while it has none.
    virtual QJsonObject snapshot(const QString &jobId, QString *error) = 0;
    virtual bool cancel(const QString &jobId) = 0;
    /// Runs the case calls that bypass the job queue.
    virtual QJsonObject createCase(const QJsonObject &request, QString *error) = 0;
    virtual QJsonObject addEvidence(const QJsonObject &request, QString *error) = 0;

    virtual bool isValid() const = 0;
    virtual QString errorString() const = 0;
};

/// Calls the native ofi_* service through libnative_bindings.
class AbiClient : public JobBackend {
public:
    AbiClient();
    ~AbiClient() override;

    AbiClient(const AbiClient &) = delete;
    AbiClient &operator=(const AbiClient &) = delete;

    bool isValid() const override;
    QString errorString() const override;

    QString submit(const QJsonObject &request, QString *error) override;
    QJsonObject snapshot(const QString &jobId, QString *error) override;
    bool cancel(const QString &jobId) override;
    QJsonObject createCase(const QJsonObject &request, QString *error) override;
    QJsonObject addEvidence(const QJsonObject &request, QString *error) override;

private:
    ofi_job_manager *m_manager = nullptr;
    QString m_error;
};
