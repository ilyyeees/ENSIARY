#include "reservation.h"
#include <QUuid>
#include <QStringList>
Reservation::Reservation(const QString& userId, const QString& resourceId, 
                        const QString& resourceTitle, int expirationDays)
    : m_userId(userId.trimmed()), m_resourceId(resourceId.trimmed()), m_resourceTitle(resourceTitle.trimmed()),
      m_reservationDate(QDateTime::currentDateTime()), m_status(Status::Active) {
    if (expirationDays <= 0) {
        throw ReservationException("Reservation duration must be greater than zero days");
    }
    m_reservationId = generateReservationId();
    m_expirationDate = m_reservationDate.addDays(expirationDays);
    validateReservationData();
}
void Reservation::setStatus(Status status) {
    switch (status) {
        case Status::Active:
        case Status::Fulfilled:
        case Status::Expired:
        case Status::Cancelled:
            break;
        default:
            throw ReservationException("Invalid reservation status");
    }
    if (status == m_status) {
        return;
    }
    if (m_status != Status::Active || status == Status::Active) {
        throw ReservationException(QString("Invalid reservation status transition from %1 to %2")
                                       .arg(statusToString(m_status), statusToString(status)));
    }
    m_status = status;
}
void Reservation::setNotes(const QString& notes) {
    m_notes = notes.trimmed();
}
void Reservation::setResourceTitle(const QString& resourceTitle) {
    const QString normalizedTitle = resourceTitle.trimmed();
    if (normalizedTitle.isEmpty()) {
        throw ReservationException("Resource title cannot be empty");
    }
    m_resourceTitle = normalizedTitle;
}
void Reservation::setExpirationDate(const QDateTime& expirationDate) {
    if (!expirationDate.isValid() || expirationDate <= m_reservationDate) {
        throw ReservationException("Expiration date must be after the reservation date");
    }
    if (m_status != Status::Active || isExpired()) {
        throw ReservationException("Only active, unexpired reservations can be rescheduled");
    }
    m_expirationDate = expirationDate;
}
bool Reservation::isActive() const {
    return m_status == Status::Active;
}
bool Reservation::isExpired() const {
    return QDateTime::currentDateTime() > m_expirationDate && m_status == Status::Active;
}
bool Reservation::canBeFulfilled() const {
    return m_status == Status::Active && !isExpired();
}
void Reservation::fulfillReservation() {
    if (!canBeFulfilled()) {
        throw ReservationException("Cannot fulfill reservation: either expired or not active");
    }
    m_status = Status::Fulfilled;
}
void Reservation::cancelReservation() {
    if (!isActive() || isExpired()) {
        throw ReservationException("Only an active, unexpired reservation can be cancelled");
    }
    m_status = Status::Cancelled;
}
void Reservation::extendReservation(int additionalDays) {
    if (additionalDays <= 0) {
        throw ReservationException("Extension must be greater than zero days");
    }
    if (!isActive() || isExpired()) {
        throw ReservationException("Can only extend an active, unexpired reservation");
    }
    const QDateTime extendedExpiration = m_expirationDate.addDays(additionalDays);
    if (!extendedExpiration.isValid() || extendedExpiration <= m_expirationDate) {
        throw ReservationException("Extension would produce an invalid expiration date");
    }
    m_expirationDate = extendedExpiration;
}
int Reservation::getDaysUntilExpiration() const {
    QDateTime now = QDateTime::currentDateTime();
    return now.daysTo(m_expirationDate);
}
QString Reservation::getFormattedInfo() const {
    QString info;
    info += QString("Reservation ID: %1\n").arg(m_reservationId);
    info += QString("Resource: %1\n").arg(m_resourceTitle);
    info += QString("Reserved Date: %1\n").arg(m_reservationDate.toString("yyyy-MM-dd hh:mm"));
    info += QString("Expires: %1\n").arg(m_expirationDate.toString("yyyy-MM-dd hh:mm"));
    info += QString("Status: %1\n").arg(statusToString(m_status));
    if (m_status == Status::Active) {
        int daysLeft = getDaysUntilExpiration();
        if (daysLeft >= 0) {
            info += QString("Days until expiration: %1\n").arg(daysLeft);
        } else {
            info += "Expired\n";
        }
    }
    if (!m_notes.isEmpty()) {
        info += QString("Notes: %1\n").arg(m_notes);
    }
    return info;
}
QJsonObject Reservation::toJson() const {
    QJsonObject json;
    json["reservationId"] = m_reservationId;
    json["userId"] = m_userId;
    json["resourceId"] = m_resourceId;
    json["resourceTitle"] = m_resourceTitle;
    json["reservationDate"] = m_reservationDate.toString(Qt::ISODate);
    json["expirationDate"] = m_expirationDate.toString(Qt::ISODate);
    json["status"] = statusToString(m_status);
    json["notes"] = m_notes;
    return json;
}
void Reservation::fromJson(const QJsonObject& json) {
    const QString statusString = json["status"].toString();
    const QStringList validStatuses = {"Active", "Fulfilled", "Expired", "Cancelled"};
    if (!validStatuses.contains(statusString)) {
        throw ReservationException("Unknown reservation status: " + statusString);
    }
    Reservation parsed(json["userId"].toString(),
                       json["resourceId"].toString(),
                       json["resourceTitle"].toString(),
                       1);
    parsed.m_reservationId = json["reservationId"].toString().trimmed();
    parsed.m_reservationDate = QDateTime::fromString(json["reservationDate"].toString(), Qt::ISODate);
    parsed.m_expirationDate = QDateTime::fromString(json["expirationDate"].toString(), Qt::ISODate);
    parsed.m_status = stringToStatus(statusString);
    parsed.m_notes = json["notes"].toString().trimmed();
    parsed.validateReservationData();
    *this = std::move(parsed);
}
QString Reservation::generateReservationId() {
    return "RES_" + QUuid::createUuid().toString(QUuid::WithoutBraces);
}
QString Reservation::statusToString(Status status) {
    switch (status) {
        case Status::Active: return "Active";
        case Status::Fulfilled: return "Fulfilled";
        case Status::Expired: return "Expired";
        case Status::Cancelled: return "Cancelled";
        default: return "Unknown";
    }
}
Reservation::Status Reservation::stringToStatus(const QString& statusStr) {
    if (statusStr == "Active") return Status::Active;
    if (statusStr == "Fulfilled") return Status::Fulfilled;
    if (statusStr == "Expired") return Status::Expired;
    if (statusStr == "Cancelled") return Status::Cancelled;
    return Status::Active; 
}
bool Reservation::operator==(const Reservation& other) const {
    return m_reservationId == other.m_reservationId;
}
bool Reservation::operator<(const Reservation& other) const {
    return m_reservationDate < other.m_reservationDate;
}
void Reservation::validateReservationData() const {
    if (m_reservationId.trimmed().isEmpty()) {
        throw ReservationException("Reservation ID cannot be empty");
    }
    if (m_userId.trimmed().isEmpty()) {
        throw ReservationException("Reservation user ID cannot be empty");
    }
    if (m_resourceId.trimmed().isEmpty()) {
        throw ReservationException("Reservation resource ID cannot be empty");
    }
    if (m_resourceTitle.trimmed().isEmpty()) {
        throw ReservationException("Reservation resource title cannot be empty");
    }
    if (!m_reservationDate.isValid() || !m_expirationDate.isValid() ||
        m_expirationDate <= m_reservationDate) {
        throw ReservationException("Reservation expiration date must be after its creation date");
    }
}
