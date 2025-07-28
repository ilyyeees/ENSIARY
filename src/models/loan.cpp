#include "loan.h"
#include <QUuid>
#include <QJsonObject>
#include <QStringList>
#include <cmath>
Loan::Loan(const QString& loanId, const QString& userId, const QString& resourceId,
           const QString& resourceTitle, const QDateTime& borrowDate,
           const QDateTime& dueDate, int maxRenewals)
    : m_loanId(loanId.trimmed()), m_userId(userId.trimmed()), m_resourceId(resourceId.trimmed()),
      m_resourceTitle(resourceTitle.trimmed()), m_borrowDate(borrowDate), m_dueDate(dueDate),
      m_status(Status::Active), m_renewalCount(0), m_maxRenewals(maxRenewals),
      m_fineAmount(0.0) {
    validateLoanData();
    updateStatus();
}
void Loan::setDueDate(const QDateTime& dueDate) {
    if (!dueDate.isValid() || dueDate <= m_borrowDate) {
        throw LoanException("Due date must be after borrow date");
    }
    m_dueDate = dueDate;
    updateStatus();
}
void Loan::setResourceTitle(const QString& title) {
    const QString normalizedTitle = title.trimmed();
    if (normalizedTitle.isEmpty()) {
        throw LoanException("Resource title cannot be empty");
    }
    m_resourceTitle = normalizedTitle;
}
void Loan::setReturnDate(const QDateTime& returnDate) {
    if (returnDate.isValid() && returnDate < m_borrowDate) {
        throw LoanException("Return date cannot be before borrow date");
    }
    m_returnDate = returnDate;
}
void Loan::setStatus(Status status) {
    if (status == m_status) {
        return;
    }
    const bool validTransition =
        ((m_status == Status::Active || m_status == Status::Renewed) &&
         (status == Status::Renewed || status == Status::Overdue ||
          status == Status::Returned || status == Status::Lost)) ||
        (m_status == Status::Overdue &&
         (status == Status::Returned || status == Status::Lost));
    if (!validTransition) {
        throw LoanException(QString("Invalid loan status transition from %1 to %2")
                                .arg(statusToString(m_status), statusToString(status)));
    }
    m_status = status;
}
void Loan::setFineAmount(double amount) {
    if (!std::isfinite(amount) || amount < 0.0) {
        throw LoanException("Fine amount cannot be negative");
    }
    m_fineAmount = amount;
}
void Loan::setNotes(const QString& notes) {
    m_notes = notes;
}
bool Loan::renewLoan(int daysToExtend) {
    if (daysToExtend <= 0) {
        throw LoanException("Renewal period must be greater than zero days");
    }
    if (!canBeRenewed()) {
        return false;
    }
    const QDateTime renewedDueDate = m_dueDate.addDays(daysToExtend);
    if (!renewedDueDate.isValid() || renewedDueDate <= m_dueDate) {
        throw LoanException("Renewal would produce an invalid due date");
    }
    m_dueDate = renewedDueDate;
    m_renewalCount++;
    m_status = Status::Renewed;
    return true;
}
void Loan::returnItem() {
    if (!isActive()) {
        throw LoanException("Only an active loan can be returned");
    }
    m_returnDate = QDateTime::currentDateTime();
    if (m_returnDate > m_dueDate) {
        calculateFine();
    }
    m_status = Status::Returned;
}
void Loan::markAsLost() {
    if (m_status == Status::Lost) {
        return;
    }
    if (!isActive()) {
        throw LoanException("Only an active loan can be marked as lost");
    }
    m_status = Status::Lost;
    m_fineAmount += 50.0; 
}
void Loan::calculateFine(double dailyFineRate) {
    if (!std::isfinite(dailyFineRate) || dailyFineRate < 0.0) {
        throw LoanException("Daily fine rate cannot be negative");
    }
    const QDateTime calculationDate = m_returnDate.isValid()
                                          ? m_returnDate
                                          : QDateTime::currentDateTime();
    const qint64 secondsOverdue = m_dueDate.secsTo(calculationDate);
    if (secondsOverdue > 0) {
        const qint64 daysOverdue = (secondsOverdue + 86399) / 86400;
        m_fineAmount = static_cast<double>(daysOverdue) * dailyFineRate;
    }
}
bool Loan::refreshOverdueStatus() {
    if ((m_status == Status::Active || m_status == Status::Renewed) && isOverdue()) {
        m_status = Status::Overdue;
        return true;
    }
    return false;
}
bool Loan::isOverdue() const {
    if (!isActive()) {
        return false; 
    }
    return QDateTime::currentDateTime() > m_dueDate;
}
bool Loan::canBeRenewed() const {
    return (m_status == Status::Active || m_status == Status::Renewed) &&
           m_renewalCount < m_maxRenewals &&
           !isOverdue();
}
int Loan::getDaysOverdue() const {
    if (!isOverdue()) {
        return 0;
    }
    const qint64 secondsOverdue = m_dueDate.secsTo(QDateTime::currentDateTime());
    return static_cast<int>((secondsOverdue + 86399) / 86400);
}
int Loan::getDaysUntilDue() const {
    if (m_status == Status::Returned || m_status == Status::Lost) {
        return 0;
    }
    int daysUntil = QDateTime::currentDateTime().daysTo(m_dueDate);
    return qMax(0, daysUntil);
}
QJsonObject Loan::toJson() const {
    QJsonObject json;
    json["loanId"] = m_loanId;
    json["userId"] = m_userId;
    json["resourceId"] = m_resourceId;
    json["resourceTitle"] = m_resourceTitle;
    json["borrowDate"] = m_borrowDate.toString(Qt::ISODate);
    json["dueDate"] = m_dueDate.toString(Qt::ISODate);
    json["returnDate"] = m_returnDate.toString(Qt::ISODate);
    json["status"] = statusToString(m_status);
    json["renewalCount"] = m_renewalCount;
    json["maxRenewals"] = m_maxRenewals;
    json["fineAmount"] = m_fineAmount;
    json["notes"] = m_notes;
    return json;
}
void Loan::fromJson(const QJsonObject& json) {
    const QString statusString = json["status"].toString();
    const QStringList validStatuses = {"Active", "Returned", "Overdue", "Renewed", "Lost"};
    if (!validStatuses.contains(statusString)) {
        throw LoanException("Unknown loan status: " + statusString);
    }
    Loan parsed(
        json["loanId"].toString(),
        json["userId"].toString(),
        json["resourceId"].toString(),
        json["resourceTitle"].toString(),
        QDateTime::fromString(json["borrowDate"].toString(), Qt::ISODate),
        QDateTime::fromString(json["dueDate"].toString(), Qt::ISODate),
        json["maxRenewals"].toInt(3));
    parsed.m_returnDate = QDateTime::fromString(json["returnDate"].toString(), Qt::ISODate);
    parsed.m_status = stringToStatus(statusString);
    parsed.m_renewalCount = json["renewalCount"].toInt();
    parsed.m_fineAmount = json["fineAmount"].toDouble();
    parsed.m_notes = json["notes"].toString();
    parsed.validateLoanData();
    parsed.updateStatus();
    *this = std::move(parsed);
}
QString Loan::getFormattedInfo() const {
    QString info = QString("%1 - %2")
                   .arg(m_resourceTitle)
                   .arg(getStatusString());
    if (m_status == Status::Active || m_status == Status::Renewed) {
        info += QString(" (Due: %1)").arg(m_dueDate.toString("yyyy-MM-dd"));
        if (isOverdue()) {
            info += QString(" - OVERDUE by %1 days").arg(getDaysOverdue());
        }
    } else if (m_status == Status::Returned) {
        info += QString(" (Returned: %1)").arg(m_returnDate.toString("yyyy-MM-dd"));
    }
    if (m_fineAmount > 0.0) {
        info += QString(" - Fine: $%1").arg(m_fineAmount, 0, 'f', 2);
    }
    return info;
}
QString Loan::getStatusString() const {
    return statusToString(m_status);
}
QString Loan::getDurationString() const {
    if (m_status == Status::Returned) {
        int days = m_borrowDate.daysTo(m_returnDate);
        return QString("%1 days").arg(days);
    } else {
        int days = m_borrowDate.daysTo(QDateTime::currentDateTime());
        return QString("%1 days (ongoing)").arg(days);
    }
}
QString Loan::statusToString(Status status) {
    switch (status) {
        case Status::Active: return "Active";
        case Status::Returned: return "Returned";
        case Status::Overdue: return "Overdue";
        case Status::Renewed: return "Renewed";
        case Status::Lost: return "Lost";
        default: return "Unknown";
    }
}
Loan::Status Loan::stringToStatus(const QString& statusStr) {
    if (statusStr == "Active") return Status::Active;
    if (statusStr == "Returned") return Status::Returned;
    if (statusStr == "Overdue") return Status::Overdue;
    if (statusStr == "Renewed") return Status::Renewed;
    if (statusStr == "Lost") return Status::Lost;
    return Status::Active; 
}
QString Loan::generateLoanId() {
    return "LOAN_" + QUuid::createUuid().toString(QUuid::WithoutBraces);
}
bool Loan::operator==(const Loan& other) const {
    return m_loanId == other.m_loanId;
}
bool Loan::operator<(const Loan& other) const {
    return m_dueDate < other.m_dueDate;
}
void Loan::validateLoanData() const {
    if (m_loanId.trimmed().isEmpty()) {
        throw LoanException("Loan ID cannot be empty");
    }
    if (m_userId.trimmed().isEmpty()) {
        throw LoanException("User ID cannot be empty");
    }
    if (m_resourceId.trimmed().isEmpty()) {
        throw LoanException("Resource ID cannot be empty");
    }
    if (m_resourceTitle.trimmed().isEmpty()) {
        throw LoanException("Resource title cannot be empty");
    }
    if (!m_borrowDate.isValid() || !m_dueDate.isValid() || m_dueDate <= m_borrowDate) {
        throw LoanException("Due date must be after borrow date");
    }
    if (m_maxRenewals < 0) {
        throw LoanException("Maximum renewals cannot be negative");
    }
    if (m_renewalCount < 0 || m_renewalCount > m_maxRenewals) {
        throw LoanException("Renewal count is outside the allowed range");
    }
    if (m_status == Status::Renewed && m_renewalCount == 0) {
        throw LoanException("Renewed loans require a positive renewal count");
    }
    if (m_status == Status::Overdue && QDateTime::currentDateTime() <= m_dueDate) {
        throw LoanException("Loan cannot be marked overdue before its due date");
    }
    if (!std::isfinite(m_fineAmount) || m_fineAmount < 0.0) {
        throw LoanException("Fine amount cannot be negative");
    }
    if (m_status == Status::Returned &&
        (!m_returnDate.isValid() || m_returnDate < m_borrowDate)) {
        throw LoanException("Returned loans require a valid return date");
    }
}
void Loan::updateStatus() {
    refreshOverdueStatus();
}
