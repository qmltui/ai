#include "SampleMetrics.h"

#include <algorithm>

ServiceListModel::ServiceListModel(QObject* parent) : QAbstractListModel(parent) {}

int ServiceListModel::rowCount(const QModelIndex& parent) const {
    if (parent.isValid()) return 0;
    return static_cast<int>(m_rows.size());
}

QVariant ServiceListModel::data(const QModelIndex& index, int role) const {
    if (!index.isValid() || index.row() < 0 || index.row() >= m_rows.size()) return {};
    const ServiceRow& row = m_rows.at(index.row());
    switch (role) {
    case Qt::DisplayRole:
    case ServiceNameRole:
        return row.name;
    case StatusRole:
        return row.status;
    case LatencyMsRole:
        return row.latencyMs;
    case CpuPctRole:
        return row.cpuPct;
    case RpsRole:
        return row.rps;
    default:
        return {};
    }
}

QHash<int, QByteArray> ServiceListModel::roleNames() const {
    return {
        {ServiceNameRole, QByteArrayLiteral("serviceName")},
        {StatusRole, QByteArrayLiteral("status")},
        {LatencyMsRole, QByteArrayLiteral("latencyMs")},
        {CpuPctRole, QByteArrayLiteral("cpuPct")},
        {RpsRole, QByteArrayLiteral("rps")},
    };
}

void ServiceListModel::setRows(QList<ServiceRow> rows) {
    beginResetModel();
    m_rows = std::move(rows);
    endResetModel();
    emit countChanged();
}

void ServiceListModel::recomputeStatuses(int thresholdMs) {
    if (m_rows.isEmpty()) return;
    for (ServiceRow& row : m_rows) {
        row.status = (row.latencyMs > thresholdMs) ? QStringLiteral("WARN") : QStringLiteral("OK");
    }
    emit dataChanged(index(0), index(static_cast<int>(m_rows.size()) - 1), {StatusRole});
}

SampleMetrics::SampleMetrics(QObject* parent)
    : QObject(parent), m_services(new ServiceListModel(this)) {
    resetMetrics();
}

void SampleMetrics::setAlertThresholdMs(int ms) {
    const int clamped = std::clamp(ms, 10, 250);
    if (m_alertThresholdMs == clamped) return;
    m_alertThresholdMs = clamped;
    m_services->recomputeStatuses(m_alertThresholdMs);
    emit alertThresholdMsChanged();
    recomputeSummary();
}

void SampleMetrics::simulateSpike() {
    QList<ServiceListModel::ServiceRow> rows = m_services->rows();
    for (ServiceListModel::ServiceRow& r : rows) {
        if (r.name == QLatin1String("auth-api") || r.name == QLatin1String("search-idx")) {
            r.latencyMs = std::min(190, r.latencyMs + 42);
            r.cpuPct = std::min(98, r.cpuPct + 18);
        }
    }
    m_services->setRows(std::move(rows));
    m_services->recomputeStatuses(m_alertThresholdMs);
    m_latencyHistory.append(96);
    if (m_latencyHistory.size() > 16) m_latencyHistory.removeFirst();
    recomputeSummary();
    recordAction(QStringLiteral("Simulated latency spike"));
}

void SampleMetrics::ackAlerts() {
    QList<ServiceListModel::ServiceRow> rows = m_services->rows();
    for (ServiceListModel::ServiceRow& r : rows) {
        if (r.latencyMs > m_alertThresholdMs) {
            r.latencyMs = std::max(18, m_alertThresholdMs - 14);
            r.cpuPct = std::max(22, r.cpuPct - 15);
        }
    }
    m_services->setRows(std::move(rows));
    m_services->recomputeStatuses(m_alertThresholdMs);
    m_latencyHistory.append(m_avgLatencyMs);
    if (m_latencyHistory.size() > 16) m_latencyHistory.removeFirst();
    recomputeSummary();
    recordAction(QStringLiteral("Acknowledged & mitigated alerts"));
}

void SampleMetrics::resetMetrics() {
    m_services->setRows({
        {QStringLiteral("api-gateway"), QStringLiteral("OK"), 24, 31, 410},
        {QStringLiteral("auth-api"), QStringLiteral("OK"), 68, 54, 195},
        {QStringLiteral("billing-svc"), QStringLiteral("OK"), 37, 26, 88},
        {QStringLiteral("search-idx"), QStringLiteral("WARN"), 94, 77, 142},
        {QStringLiteral("worker-pool"), QStringLiteral("OK"), 41, 45, 260},
    });
    m_services->recomputeStatuses(m_alertThresholdMs);
    recomputeSummary();
    recordAction(QStringLiteral("Metrics refreshed"));
}

void SampleMetrics::recordAction(const QString& summary) {
    if (m_lastAction == summary) return;
    m_lastAction = summary;
    emit lastActionChanged();
}

void SampleMetrics::recomputeSummary() {
    int healthy = 0;
    int degraded = 0;
    int sumLatency = 0;
    const auto& rows = m_services->rows();
    for (const auto& r : rows) {
        if (r.status == QLatin1String("OK"))
            ++healthy;
        else
            ++degraded;
        sumLatency += r.latencyMs;
    }
    m_healthyCount = healthy;
    m_degradedCount = degraded;
    m_avgLatencyMs = rows.isEmpty() ? 0 : (sumLatency / static_cast<int>(rows.size()));
    emit summaryChanged();
}

QString AppConfig::s_providerName = QStringLiteral("mock");
QString AppConfig::s_modelName;
QString AppConfig::s_url;
QString AppConfig::s_acpCommand;
QStringList AppConfig::s_acpArgs;
QString AppConfig::s_cwd;
bool AppConfig::s_allowFs = false;
bool AppConfig::s_allowTerminal = false;

AppConfig::AppConfig(QObject* parent) : QObject(parent) {}

void AppConfig::setCliArgs(QString providerName, QString modelName, QString url, QString acpCommand,
                           QStringList acpArgs, QString cwd, bool allowFs, bool allowTerminal) {
    s_providerName = providerName.isEmpty() ? QStringLiteral("mock") : std::move(providerName);
    s_modelName = std::move(modelName);
    s_url = std::move(url);
    s_acpCommand = std::move(acpCommand);
    s_acpArgs = std::move(acpArgs);
    s_cwd = std::move(cwd);
    s_allowFs = allowFs;
    s_allowTerminal = allowTerminal;
}
