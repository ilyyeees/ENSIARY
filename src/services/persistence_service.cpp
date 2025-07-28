#include "persistence_service.h"
#include "library_manager.h"
#include "../models/resource.h"
#include "../models/book.h"
#include "../models/article.h"
#include "../models/thesis.h"
#include "../models/digitalcontent.h"
#include "../models/user.h"
#include "../models/loan.h"
#include "../models/reservation.h"
#include <QDir>
#include <QFile>
#include <QSaveFile>
#include <QStandardPaths>
#include <QDateTime>
#include <QDebug>
#include <QRegularExpression>
#include <QSet>
#include <algorithm>
#include <limits>

namespace {
constexpr qint64 kMaximumDataFileSize = 64LL * 1024LL * 1024LL;
const QString kSnapshotVersion = QStringLiteral("2.0");

bool isNonEmptyString(const QJsonObject& object, const QString& key)
{
    return object.value(key).isString() && !object.value(key).toString().trimmed().isEmpty();
}

bool isIsoDateTime(const QJsonValue& value, bool allowEmpty = false)
{
    if (!value.isString()) {
        return false;
    }
    if (allowEmpty && value.toString().isEmpty()) {
        return true;
    }
    return QDateTime::fromString(value.toString(), Qt::ISODate).isValid();
}
}

PersistenceService::PersistenceService(const QString& dataDirectory)
    : m_dataDirectory(dataDirectory.isEmpty()
                          ? QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + "/data"
                          : dataDirectory) {
    m_libraryFile = m_dataDirectory + "/library.json";
    m_resourcesFile = m_dataDirectory + "/resources.json";
    m_usersFile = m_dataDirectory + "/users.json";
    m_loansFile = m_dataDirectory + "/loans.json";
    m_reservationsFile = m_dataDirectory + "/reservations.json";
    m_configFile = m_dataDirectory + "/config.json";
    initializeDataDirectory();
}
bool PersistenceService::saveLibraryData(const LibraryManager& libraryManager) {
    clearError();
    try {
        if (!initializeDataDirectory()) {
            return false;
        }

        QJsonObject config;
        config["libraryName"] = libraryManager.getLibraryName();
        config["operatingHours"] = libraryManager.getOperatingHours();
        config["defaultLoanPeriod"] = libraryManager.getDefaultLoanPeriod();
        QJsonArray eventsArray;
        for (const QString& event : libraryManager.getUpcomingEvents()) {
            eventsArray.append(event);
        }
        config["upcomingEvents"] = eventsArray;

        QJsonArray resourcesArray;
        const auto resources = libraryManager.getAllResources();
        for (const Resource* resource : resources) {
            if (!resource) {
                throw PersistenceException("Cannot save a null resource");
            }
            resourcesArray.append(resource->toJson());
        }

        QJsonArray usersArray;
        const auto users = libraryManager.getAllUsers();
        for (const User* user : users) {
            if (!user) {
                throw PersistenceException("Cannot save a null user");
            }
            QJsonObject userJson = user->toJson();
            // Loans are aggregate-owned by LibraryManager. Keeping another serialized
            // copy inside each user would create two competing sources of truth.
            userJson.remove("currentLoans");
            userJson.remove("loanHistory");
            usersArray.append(userJson);
        }

        QJsonArray activeLoansArray;
        const auto activeLoans = libraryManager.getActiveLoans();
        for (const Loan* loan : activeLoans) {
            if (!loan) {
                throw PersistenceException("Cannot save a null active loan");
            }
            activeLoansArray.append(loan->toJson());
        }

        QJsonArray loanHistoryArray;
        const auto loanHistory = libraryManager.getLoanHistory();
        for (const Loan* loan : loanHistory) {
            if (!loan) {
                throw PersistenceException("Cannot save a null historical loan");
            }
            loanHistoryArray.append(loan->toJson());
        }

        QJsonArray activeReservationsArray;
        const auto activeReservations = libraryManager.getActiveReservations();
        for (const Reservation* reservation : activeReservations) {
            if (!reservation) {
                throw PersistenceException("Cannot save a null active reservation");
            }
            activeReservationsArray.append(reservation->toJson());
        }

        QJsonArray reservationHistoryArray;
        const auto reservationHistory = libraryManager.getReservationHistory();
        for (const Reservation* reservation : reservationHistory) {
            if (!reservation) {
                throw PersistenceException("Cannot save a null historical reservation");
            }
            reservationHistoryArray.append(reservation->toJson());
        }

        QJsonObject root;
        root["version"] = kSnapshotVersion;
        root["type"] = "library";
        root["savedAt"] = QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs);
        root["configuration"] = config;
        root["resources"] = resourcesArray;
        root["users"] = usersArray;
        root["activeLoans"] = activeLoansArray;
        root["loanHistory"] = loanHistoryArray;
        root["activeReservations"] = activeReservationsArray;
        root["reservationHistory"] = reservationHistoryArray;

        const QString previousSnapshot = m_libraryFile + ".backup_previous";
        if (QFile::exists(m_libraryFile) && !m_recoveredFromBackup) {
            QJsonDocument currentDocument;
            LibraryManager validatedCurrentState;
            const bool currentSnapshotIsValid =
                readJsonFromFile(m_libraryFile, currentDocument) &&
                loadSnapshot(currentDocument, validatedCurrentState);
            if (currentSnapshotIsValid) {
                QJsonObject currentRoot = currentDocument.object();
                QJsonObject proposedRoot = root;
                currentRoot.remove("savedAt");
                proposedRoot.remove("savedAt");
                if (currentRoot == proposedRoot) {
                    clearError();
                    return true;
                }
                if (!writeJsonToFile(previousSnapshot, currentDocument)) {
                    setError("Cannot preserve the previous valid snapshot before saving: " +
                             m_lastError);
                    return false;
                }
            }
            // An externally damaged current file must not replace a known-good backup.
            // Saving the in-memory state can still repair the primary snapshot.
            clearError();
        }

        const bool saved = writeJsonToFile(m_libraryFile, QJsonDocument(root));
        if (saved) {
            m_recoveredFromBackup = false;
        }
        return saved;
    } catch (const std::exception& e) {
        setError(QString("Failed to save library data: %1").arg(e.what()));
        return false;
    }
}
bool PersistenceService::loadLibraryData(LibraryManager& libraryManager) {
    clearError();
    try {
        const QString previousSnapshot = m_libraryFile + ".backup_previous";
        if (QFile::exists(m_libraryFile) || QFile::exists(previousSnapshot)) {
            QJsonDocument document;
            if (readJsonFromFile(m_libraryFile, document) && loadSnapshot(document, libraryManager)) {
                m_recoveredFromBackup = false;
                return true;
            }

            const QString primaryError = m_lastError;
            if (QFile::exists(previousSnapshot)) {
                clearError();
                if (readJsonFromFile(previousSnapshot, document) && loadSnapshot(document, libraryManager)) {
                    m_recoveredFromBackup = true;
                    m_lastWarning = "The current data snapshot could not be read. The previous valid snapshot was loaded.";
                    qWarning() << "PersistenceService:" << m_lastWarning << "Primary error:" << primaryError;
                    return true;
                }
                setError(QString("Current snapshot failed (%1); recovery snapshot also failed (%2)")
                             .arg(primaryError, m_lastError));
            } else {
                setError(primaryError);
            }
            return false;
        }

        const QStringList legacyFiles = {
            m_resourcesFile, m_usersFile, m_loansFile, m_reservationsFile, m_configFile
        };
        const bool hasLegacyData = std::any_of(legacyFiles.cbegin(), legacyFiles.cend(),
                                               [](const QString& path) { return QFile::exists(path); });
        if (!hasLegacyData) {
            LibraryManager defaults;
            libraryManager.replaceAllData(
                {}, {}, {}, {}, {}, {}, defaults.getLibraryName(),
                defaults.getOperatingHours(), {}, defaults.getDefaultLoanPeriod());
            m_recoveredFromBackup = false;
            m_lastWarning = "No saved data was found. An empty library was loaded.";
            return true;
        }
        const bool loaded = loadLegacyData(libraryManager);
        if (loaded) {
            m_recoveredFromBackup = false;
        }
        return loaded;
    } catch (const std::exception& e) {
        setError(QString("Failed to load library data: %1").arg(e.what()));
        return false;
    }
}

bool PersistenceService::loadSnapshot(const QJsonDocument& document, LibraryManager& libraryManager)
{
    try {
        if (!validateJsonStructure(document, "library")) {
            return false;
        }

        const QJsonObject root = document.object();
        const QStringList arrayFields = {
            "resources", "users", "activeLoans", "loanHistory",
            "activeReservations", "reservationHistory"
        };
        for (const QString& field : arrayFields) {
            if (!root.value(field).isArray()) {
                setError(QString("Invalid library snapshot: '%1' must be an array").arg(field));
                return false;
            }
        }
        if (!root.value("configuration").isObject()) {
            setError("Invalid library snapshot: 'configuration' must be an object");
            return false;
        }

        std::vector<std::unique_ptr<Resource>> resources;
        std::vector<std::unique_ptr<User>> users;
        std::vector<std::unique_ptr<Loan>> activeLoans;
        std::vector<std::unique_ptr<Loan>> loanHistory;
        std::vector<std::unique_ptr<Reservation>> activeReservations;
        std::vector<std::unique_ptr<Reservation>> reservationHistory;

        if (!jsonArrayToResources(root.value("resources").toArray(), resources) ||
            !jsonArrayToUsers(root.value("users").toArray(), users) ||
            !jsonArrayToLoans(root.value("activeLoans").toArray(), activeLoans) ||
            !jsonArrayToLoans(root.value("loanHistory").toArray(), loanHistory) ||
            !jsonArrayToReservations(root.value("activeReservations").toArray(), activeReservations) ||
            !jsonArrayToReservations(root.value("reservationHistory").toArray(), reservationHistory)) {
            return false;
        }

        if (!validateCrossReferences(resources, users, activeLoans, loanHistory,
                                     activeReservations, reservationHistory)) {
            return false;
        }

        const QJsonObject config = root.value("configuration").toObject();
        const QString libraryName = config.value("libraryName")
                                        .toString("ENSIARY Library Management System").trimmed();
        const QString operatingHours = config.value("operatingHours")
                                          .toString("Monday-Friday: 8:00 AM - 8:00 PM").trimmed();
        const int defaultLoanPeriod = config.value("defaultLoanPeriod").toInt(14);
        if (libraryName.isEmpty() || operatingHours.isEmpty()) {
            setError("Invalid configuration: library name and operating hours cannot be empty");
            return false;
        }
        if (defaultLoanPeriod < 1 || defaultLoanPeriod > 3650) {
            setError("Invalid configuration: default loan period must be between 1 and 3650 days");
            return false;
        }

        std::vector<QString> events;
        QSet<QString> eventKeys;
        const QJsonValue eventsValue = config.value("upcomingEvents");
        if (!eventsValue.isUndefined() && !eventsValue.isArray()) {
            setError("Invalid configuration: upcomingEvents must be an array");
            return false;
        }
        for (const QJsonValue& value : eventsValue.toArray()) {
            if (!value.isString() || value.toString().trimmed().isEmpty()) {
                setError("Invalid configuration: events must be non-empty strings");
                return false;
            }
            const QString event = value.toString().trimmed();
            const QString key = event.toCaseFolded();
            if (!eventKeys.contains(key)) {
                eventKeys.insert(key);
                events.push_back(event);
            }
        }

        libraryManager.replaceAllData(
            std::move(resources), std::move(users), std::move(activeLoans), std::move(loanHistory),
            std::move(activeReservations), std::move(reservationHistory), libraryName,
            operatingHours, std::move(events), defaultLoanPeriod);
        return true;
    } catch (const std::exception& e) {
        setError(QString("Invalid library snapshot: %1").arg(e.what()));
        return false;
    }
}

bool PersistenceService::loadLegacyData(LibraryManager& libraryManager)
{
    try {
        std::vector<std::unique_ptr<Resource>> resources;
        std::vector<std::unique_ptr<User>> users;
        std::vector<std::unique_ptr<Loan>> activeLoans;
        std::vector<std::unique_ptr<Loan>> loanHistory;
        std::vector<std::unique_ptr<Reservation>> activeReservations;
        std::vector<std::unique_ptr<Reservation>> reservationHistory;
        QJsonObject config;

        if (QFile::exists(m_resourcesFile) && !loadResources(resources)) {
            return false;
        }
        if (QFile::exists(m_usersFile) && !loadUsers(users)) {
            return false;
        }
        if (QFile::exists(m_loansFile) && !loadLoans(activeLoans, loanHistory)) {
            return false;
        }
        if (QFile::exists(m_reservationsFile) &&
            !loadReservations(activeReservations, reservationHistory)) {
            return false;
        }
        if (QFile::exists(m_configFile) && !loadConfiguration(config)) {
            return false;
        }

        // Older versions allowed deletion of records that still had pending reservations.
        QSet<QString> userIds;
        for (const auto& user : users) {
            userIds.insert(user->getUserId());
        }
        QSet<QString> reservableResourceIds;
        for (const auto& resource : resources) {
            if (resource->getStatus() != Resource::Status::Maintenance &&
                resource->getStatus() != Resource::Status::Lost) {
                reservableResourceIds.insert(resource->getId());
            }
        }
        std::vector<std::unique_ptr<Reservation>> queuedReservations;
        queuedReservations.reserve(activeReservations.size());
        for (auto& reservation : activeReservations) {
            const bool canBeFulfilled = userIds.contains(reservation->getUserId()) &&
                                        reservableResourceIds.contains(reservation->getResourceId());
            if (reservation->getStatus() == Reservation::Status::Active && !canBeFulfilled) {
                reservation->setStatus(reservation->isExpired() ? Reservation::Status::Expired
                                                                : Reservation::Status::Cancelled);
                reservationHistory.push_back(std::move(reservation));
            } else {
                queuedReservations.push_back(std::move(reservation));
            }
        }
        if (!validateCrossReferences(resources, users, activeLoans, loanHistory,
                                     queuedReservations, reservationHistory)) {
            return false;
        }

        const QString libraryName = config.value("libraryName")
                                        .toString(libraryManager.getLibraryName()).trimmed();
        const QString operatingHours = config.value("operatingHours")
                                          .toString(libraryManager.getOperatingHours()).trimmed();
        const int defaultLoanPeriod = config.value("defaultLoanPeriod")
                                          .toInt(libraryManager.getDefaultLoanPeriod());
        std::vector<QString> events;
        QSet<QString> eventKeys;
        for (const QJsonValue& value : config.value("upcomingEvents").toArray()) {
            const QString event = value.toString().trimmed();
            if (!event.isEmpty() && !eventKeys.contains(event.toCaseFolded())) {
                eventKeys.insert(event.toCaseFolded());
                events.push_back(event);
            }
        }

        libraryManager.replaceAllData(
            std::move(resources), std::move(users), std::move(activeLoans), std::move(loanHistory),
            std::move(queuedReservations), std::move(reservationHistory), libraryName,
            operatingHours, std::move(events), defaultLoanPeriod);
        m_lastWarning = "Legacy component data was loaded and will be migrated to an atomic snapshot on the next save.";
        return true;
    } catch (const std::exception& e) {
        setError(QString("Failed to import legacy data: %1").arg(e.what()));
        return false;
    }
}

bool PersistenceService::validateCrossReferences(
    const std::vector<std::unique_ptr<Resource>>& resources,
    const std::vector<std::unique_ptr<User>>& users,
    const std::vector<std::unique_ptr<Loan>>& activeLoans,
    const std::vector<std::unique_ptr<Loan>>& loanHistory,
    const std::vector<std::unique_ptr<Reservation>>& activeReservations,
    const std::vector<std::unique_ptr<Reservation>>& reservationHistory)
{
    QSet<QString> resourceIds;
    for (const auto& resource : resources) {
        if (!resource) {
            setError("Invalid data: null resource");
            return false;
        }
        const QString id = resource->getId();
        if (resourceIds.contains(id)) {
            setError("Invalid data: duplicate resource ID " + id);
            return false;
        }
        resourceIds.insert(id);
    }

    QSet<QString> userIds;
    QSet<QString> emails;
    for (const auto& user : users) {
        if (!user) {
            setError("Invalid data: null user");
            return false;
        }
        const QString id = user->getUserId();
        const QString email = user->getEmail().trimmed().toCaseFolded();
        if (userIds.contains(id)) {
            setError("Invalid data: duplicate user ID " + id);
            return false;
        }
        if (emails.contains(email)) {
            setError("Invalid data: duplicate user email " + user->getEmail());
            return false;
        }
        userIds.insert(id);
        emails.insert(email);
    }

    QSet<QString> loanIds;
    QSet<QString> loanedResourceIds;
    const auto validateLoan = [&](const std::unique_ptr<Loan>& loan, bool active) {
        if (!loan) {
            setError("Invalid data: null loan");
            return false;
        }
        if (loanIds.contains(loan->getLoanId())) {
            setError("Invalid data: duplicate loan ID " + loan->getLoanId());
            return false;
        }
        if (active && (!userIds.contains(loan->getUserId()) || !resourceIds.contains(loan->getResourceId()))) {
            setError("Invalid data: active loan " + loan->getLoanId() + " references a missing user or resource");
            return false;
        }
        if (active && (loan->isReturned() || loan->getStatus() == Loan::Status::Lost)) {
            setError("Invalid data: completed loan appears in the active-loan collection");
            return false;
        }
        if (active && loanedResourceIds.contains(loan->getResourceId())) {
            setError("Invalid data: resource " + loan->getResourceId() + " has multiple active loans");
            return false;
        }
        loanIds.insert(loan->getLoanId());
        if (active) {
            loanedResourceIds.insert(loan->getResourceId());
        }
        return true;
    };
    for (const auto& loan : activeLoans) {
        if (!validateLoan(loan, true)) {
            return false;
        }
    }
    for (const auto& loan : loanHistory) {
        if (!validateLoan(loan, false)) {
            return false;
        }
    }

    QSet<QString> reservationIds;
    QSet<QString> activeReservationPairs;
    const auto validateReservation = [&](const std::unique_ptr<Reservation>& reservation, bool active) {
        if (!reservation) {
            setError("Invalid data: null reservation");
            return false;
        }
        if (reservationIds.contains(reservation->getReservationId())) {
            setError("Invalid data: duplicate reservation ID " + reservation->getReservationId());
            return false;
        }
        if (active && (!userIds.contains(reservation->getUserId()) ||
                       !resourceIds.contains(reservation->getResourceId()))) {
            setError("Invalid data: active reservation " + reservation->getReservationId() +
                     " references a missing user or resource");
            return false;
        }
        if (active && reservation->getStatus() != Reservation::Status::Active) {
            setError("Invalid data: completed reservation appears in the active collection");
            return false;
        }
        const QString pair = reservation->getUserId() + QChar(0x1f) + reservation->getResourceId();
        if (active && activeReservationPairs.contains(pair)) {
            setError("Invalid data: duplicate active reservation for a user and resource");
            return false;
        }
        reservationIds.insert(reservation->getReservationId());
        if (active) {
            activeReservationPairs.insert(pair);
        }
        return true;
    };
    for (const auto& reservation : activeReservations) {
        if (!validateReservation(reservation, true)) {
            return false;
        }
    }
    for (const auto& reservation : reservationHistory) {
        if (!validateReservation(reservation, false)) {
            return false;
        }
    }
    return true;
}
bool PersistenceService::saveResources(const std::vector<std::unique_ptr<Resource>>& resources) {
    clearError();
    try {
        QJsonArray resourcesArray = resourcesToJsonArray(resources);
        QJsonObject root;
        root["version"] = "1.0";
        root["type"] = "resources";
        root["timestamp"] = QDateTime::currentDateTime().toString(Qt::ISODate);
        root["count"] = resourcesArray.size();
        root["data"] = resourcesArray;
        QJsonDocument document(root);
        return writeJsonToFile(m_resourcesFile, document);
    } catch (const std::exception& e) {
        setError(QString("Failed to save resources: %1").arg(e.what()));
        return false;
    }
}
bool PersistenceService::loadResources(std::vector<std::unique_ptr<Resource>>& resources) {
    clearError();
    try {
        QJsonDocument document;
        if (!readJsonFromFile(m_resourcesFile, document)) {
            return false;
        }
        if (!validateJsonStructure(document, "resources")) {
            return false;
        }
        const QJsonObject root = document.object();
        if (!root.value("data").isArray()) {
            setError("Invalid resources file: data must be an array");
            return false;
        }
        const QJsonArray resourcesArray = root.value("data").toArray();
        if (root.contains("count") && root.value("count").toInt(-1) != resourcesArray.size()) {
            setError("Invalid resources file: count does not match data");
            return false;
        }
        return jsonArrayToResources(resourcesArray, resources, true);
    } catch (const std::exception& e) {
        setError(QString("Failed to load resources: %1").arg(e.what()));
        return false;
    }
}
bool PersistenceService::saveUsers(const std::vector<std::unique_ptr<User>>& users) {
    clearError();
    try {
        QJsonArray usersArray = usersToJsonArray(users);
        QJsonObject root;
        root["version"] = "1.0";
        root["type"] = "users";
        root["timestamp"] = QDateTime::currentDateTime().toString(Qt::ISODate);
        root["count"] = usersArray.size();
        root["data"] = usersArray;
        QJsonDocument document(root);
        return writeJsonToFile(m_usersFile, document);
    } catch (const std::exception& e) {
        setError(QString("Failed to save users: %1").arg(e.what()));
        return false;
    }
}
bool PersistenceService::loadUsers(std::vector<std::unique_ptr<User>>& users) {
    clearError();
    try {
        QJsonDocument document;
        if (!readJsonFromFile(m_usersFile, document)) {
            return false;
        }
        if (!validateJsonStructure(document, "users")) {
            return false;
        }
        const QJsonObject root = document.object();
        if (!root.value("data").isArray()) {
            setError("Invalid users file: data must be an array");
            return false;
        }
        const QJsonArray usersArray = root.value("data").toArray();
        if (root.contains("count") && root.value("count").toInt(-1) != usersArray.size()) {
            setError("Invalid users file: count does not match data");
            return false;
        }
        return jsonArrayToUsers(usersArray, users);
    } catch (const std::exception& e) {
        setError(QString("Failed to load users: %1").arg(e.what()));
        return false;
    }
}
bool PersistenceService::saveLoans(const std::vector<std::unique_ptr<Loan>>& activeLoans,
                                  const std::vector<std::unique_ptr<Loan>>& loanHistory) {
    clearError();
    try {
        QJsonArray activeLoansArray = loansToJsonArray(activeLoans);
        QJsonArray loanHistoryArray = loansToJsonArray(loanHistory);
        QJsonObject root;
        root["version"] = "1.0";
        root["type"] = "loans";
        root["timestamp"] = QDateTime::currentDateTime().toString(Qt::ISODate);
        root["activeLoansCount"] = activeLoansArray.size();
        root["loanHistoryCount"] = loanHistoryArray.size();
        root["activeLoans"] = activeLoansArray;
        root["loanHistory"] = loanHistoryArray;
        QJsonDocument document(root);
        return writeJsonToFile(m_loansFile, document);
    } catch (const std::exception& e) {
        setError(QString("Failed to save loans: %1").arg(e.what()));
        return false;
    }
}
bool PersistenceService::loadLoans(std::vector<std::unique_ptr<Loan>>& activeLoans,
                                  std::vector<std::unique_ptr<Loan>>& loanHistory) {
    clearError();
    try {
        QJsonDocument document;
        if (!readJsonFromFile(m_loansFile, document)) {
            return false;
        }
        if (!validateJsonStructure(document, "loans")) {
            return false;
        }
        const QJsonObject root = document.object();
        if (!root.value("activeLoans").isArray() || !root.value("loanHistory").isArray()) {
            setError("Invalid loans file: loan collections must be arrays");
            return false;
        }
        std::vector<std::unique_ptr<Loan>> parsedActive;
        std::vector<std::unique_ptr<Loan>> parsedHistory;
        if (!jsonArrayToLoans(root.value("activeLoans").toArray(), parsedActive) ||
            !jsonArrayToLoans(root.value("loanHistory").toArray(), parsedHistory)) {
            return false;
        }
        activeLoans = std::move(parsedActive);
        loanHistory = std::move(parsedHistory);
        return true;
    } catch (const std::exception& e) {
        setError(QString("Failed to load loans: %1").arg(e.what()));
        return false;
    }
}
bool PersistenceService::saveReservations(const std::vector<std::unique_ptr<Reservation>>& activeReservations,
                                          const std::vector<std::unique_ptr<Reservation>>& reservationHistory) {
    clearError();
    try {
        QJsonArray activeReservationsArray = reservationsToJsonArray(activeReservations);
        QJsonArray reservationHistoryArray = reservationsToJsonArray(reservationHistory);
        QJsonObject root;
        root["version"] = "1.0";
        root["type"] = "reservations";
        root["timestamp"] = QDateTime::currentDateTime().toString(Qt::ISODate);
        root["activeReservationsCount"] = activeReservationsArray.size();
        root["reservationHistoryCount"] = reservationHistoryArray.size();
        root["activeReservations"] = activeReservationsArray;
        root["reservationHistory"] = reservationHistoryArray;
        QJsonDocument document(root);
        return writeJsonToFile(m_reservationsFile, document);
    } catch (const std::exception& e) {
        setError(QString("Failed to save reservations: %1").arg(e.what()));
        return false;
    }
}
bool PersistenceService::loadReservations(std::vector<std::unique_ptr<Reservation>>& activeReservations,
                                          std::vector<std::unique_ptr<Reservation>>& reservationHistory) {
    clearError();
    try {
        QJsonDocument document;
        if (!readJsonFromFile(m_reservationsFile, document)) {
            return false;
        }
        if (!validateJsonStructure(document, "reservations")) {
            return false;
        }
        const QJsonObject root = document.object();
        if (!root.value("activeReservations").isArray() ||
            !root.value("reservationHistory").isArray()) {
            setError("Invalid reservations file: reservation collections must be arrays");
            return false;
        }
        std::vector<std::unique_ptr<Reservation>> parsedActive;
        std::vector<std::unique_ptr<Reservation>> parsedHistory;
        if (!jsonArrayToReservations(root.value("activeReservations").toArray(), parsedActive) ||
            !jsonArrayToReservations(root.value("reservationHistory").toArray(), parsedHistory)) {
            return false;
        }
        activeReservations = std::move(parsedActive);
        reservationHistory = std::move(parsedHistory);
        return true;
    } catch (const std::exception& e) {
        setError(QString("Failed to load reservations: %1").arg(e.what()));
        return false;
    }
}
bool PersistenceService::saveConfiguration(const QJsonObject& config) {
    clearError();
    try {
        QJsonObject root;
        root["version"] = "1.0";
        root["type"] = "configuration";
        root["timestamp"] = QDateTime::currentDateTime().toString(Qt::ISODate);
        root["data"] = config;
        QJsonDocument document(root);
        return writeJsonToFile(m_configFile, document);
    } catch (const std::exception& e) {
        setError(QString("Failed to save configuration: %1").arg(e.what()));
        return false;
    }
}
bool PersistenceService::loadConfiguration(QJsonObject& config) {
    clearError();
    try {
        QJsonDocument document;
        if (!readJsonFromFile(m_configFile, document)) {
            return false;
        }
        if (!validateJsonStructure(document, "configuration")) {
            return false;
        }
        const QJsonObject root = document.object();
        if (!root.value("data").isObject()) {
            setError("Invalid configuration file: data must be an object");
            return false;
        }
        config = root.value("data").toObject();
        return true;
    } catch (const std::exception& e) {
        setError(QString("Failed to load configuration: %1").arg(e.what()));
        return false;
    }
}
bool PersistenceService::initializeDataDirectory() {
    QDir dir;
    if (!dir.exists(m_dataDirectory)) {
        if (!dir.mkpath(m_dataDirectory)) {
            setError("Failed to create data directory: " + m_dataDirectory);
            return false;
        }
    }
    return true;
}
bool PersistenceService::backupData(const QString& backupSuffix) {
    clearError();
    const QString suffix = backupSuffix.isEmpty()
                               ? QDateTime::currentDateTimeUtc().toString("yyyyMMdd_HHmmss_zzz")
                               : backupSuffix;
    if (!isValidBackupSuffix(suffix)) {
        setError("Invalid backup suffix");
        return false;
    }
    const QStringList filesToBackup = {
        m_libraryFile, m_resourcesFile, m_usersFile, m_loansFile, m_reservationsFile, m_configFile
    };
    QStringList createdBackups;
    for (const QString& file : filesToBackup) {
        if (QFile::exists(file)) {
            const QString backupFile = file + ".backup_" + suffix;
            if (QFile::exists(backupFile)) {
                setError("Backup already exists: " + backupFile);
                for (const QString& created : createdBackups) {
                    QFile::remove(created);
                }
                return false;
            }
            if (!QFile::copy(file, backupFile)) {
                QFile::remove(backupFile);
                setError("Failed to backup file: " + file);
                for (const QString& created : createdBackups) {
                    QFile::remove(created);
                }
                return false;
            }
            createdBackups.append(backupFile);
        }
    }
    if (createdBackups.isEmpty()) {
        setError("No data files exist to back up");
        return false;
    }
    return true;
}
bool PersistenceService::restoreFromBackup(const QString& backupSuffix) {
    clearError();
    if (!isValidBackupSuffix(backupSuffix)) {
        setError("Invalid backup suffix");
        return false;
    }
    const QStringList filesToRestore = {
        m_libraryFile, m_resourcesFile, m_usersFile, m_loansFile, m_reservationsFile, m_configFile
    };
    bool restoredAny = false;
    for (const QString& file : filesToRestore) {
        const QString backupFile = file + ".backup_" + backupSuffix;
        if (QFile::exists(backupFile)) {
            QJsonDocument document;
            if (!readJsonFromFile(backupFile, document) || !writeJsonToFile(file, document)) {
                setError("Failed to restore " + file + ": " + m_lastError);
                return false;
            }
            restoredAny = true;
            if (file == m_libraryFile) {
                return true;
            }
        }
    }
    if (!restoredAny) {
        setError("No backup files found for suffix: " + backupSuffix);
        return false;
    }
    return true;
}
bool PersistenceService::validateJsonStructure(const QJsonDocument& doc, const QString& expectedType) {
    if (!doc.isObject()) {
        setError("Invalid JSON document: not an object");
        return false;
    }
    QJsonObject root = doc.object();
    if (!root.contains("type") || root["type"].toString() != expectedType) {
        setError("Invalid JSON type: expected " + expectedType);
        return false;
    }
    if (!root.contains("version") ||
        (!root.value("version").isString() && !root.value("version").isDouble())) {
        setError("Missing version information");
        return false;
    }
    const QString version = root.value("version").toVariant().toString();
    if (version.trimmed().isEmpty()) {
        setError("Invalid empty version information");
        return false;
    }
    if (expectedType == "library" && !version.startsWith("2.")) {
        setError("Unsupported library snapshot version: " + version);
        return false;
    }
    return true;
}
bool PersistenceService::attemptDataRecovery() {
    QDir dataDir(m_dataDirectory);
    QStringList backupFiles = dataDir.entryList(QStringList() << "library.json.backup_*",
                                                QDir::Files, QDir::Time);
    if (backupFiles.isEmpty()) {
        backupFiles = dataDir.entryList(QStringList() << "config.json.backup_*",
                                        QDir::Files, QDir::Time);
    }
    if (backupFiles.isEmpty()) {
        setError("No backup files found for recovery");
        return false;
    }
    const QString backup = backupFiles.first();
    const QString mostRecentBackup = backup.mid(backup.indexOf("backup_") + 7);
    if (mostRecentBackup.isEmpty()) {
        setError("Could not determine backup suffix");
        return false;
    }
    return restoreFromBackup(mostRecentBackup);
}
bool PersistenceService::validateResourceJson(const QJsonObject& json) {
    const QStringList stringFields = {"id", "title", "type", "author", "category", "status"};
    for (const QString& field : stringFields) {
        if (!isNonEmptyString(json, field)) {
            setError(QString("Invalid or missing resource field: %1").arg(field));
            return false;
        }
    }
    const QString type = json.value("type").toString();
    const QSet<QString> types = {"Book", "Article", "Thesis", "Digital Content"};
    const QSet<QString> categories = {"Book", "Article", "Thesis", "Digital Content", "Other"};
    const QSet<QString> statuses = {"Available", "Borrowed", "Reserved", "Maintenance", "Lost"};
    if (!types.contains(type) || !categories.contains(json.value("category").toString()) ||
        !statuses.contains(json.value("status").toString())) {
        setError("Invalid resource type, category, or status");
        return false;
    }
    if (!json.value("publicationYear").isDouble()) {
        setError("Invalid or missing resource publicationYear");
        return false;
    }
    const int year = json.value("publicationYear").toInt();
    if (year < 1000 || year > QDate::currentDate().year()) {
        setError("Resource publication year is outside the supported range");
        return false;
    }
    if (!isIsoDateTime(json.value("dateAdded"))) {
        setError("Invalid or missing resource dateAdded");
        return false;
    }
    if (type == "Book" && !isNonEmptyString(json, "publisher")) {
        setError("Book publisher cannot be empty");
        return false;
    }
    if (type == "Article" && !isNonEmptyString(json, "journal")) {
        setError("Article journal cannot be empty");
        return false;
    }
    return true;
}
bool PersistenceService::validateUserJson(const QJsonObject& json) {
    const QStringList fields = {"userId", "firstName", "lastName", "email", "userType", "status"};
    for (const QString& field : fields) {
        if (!isNonEmptyString(json, field)) {
            setError(QString("Invalid or missing user field: %1").arg(field));
            return false;
        }
    }
    const QSet<QString> types = {"Student", "Teacher", "Staff", "Administrator", "Guest"};
    const QSet<QString> statuses = {"Active", "Inactive", "Suspended", "Expired"};
    if (!types.contains(json.value("userType").toString()) ||
        !statuses.contains(json.value("status").toString()) ||
        !User::isValidEmail(json.value("email").toString())) {
        setError("Invalid user type, status, or email");
        return false;
    }
    if (!isIsoDateTime(json.value("registrationDate")) ||
        !isIsoDateTime(json.value("lastActivity"))) {
        setError("Invalid user registration or activity date");
        return false;
    }
    if (!json.value("maxBorrowLimit").isDouble() || json.value("maxBorrowLimit").toInt() < 0) {
        setError("Invalid user borrowing limit");
        return false;
    }
    const QString userId = json.value("userId").toString();
    QSet<QString> embeddedIds;
    for (const QString& collectionName : {QStringLiteral("currentLoans"), QStringLiteral("loanHistory")}) {
        const QJsonValue collection = json.value(collectionName);
        if (!collection.isUndefined() && !collection.isArray()) {
            setError(QString("Invalid user %1 collection").arg(collectionName));
            return false;
        }
        for (const QJsonValue& loanValue : collection.toArray()) {
            if (!loanValue.isObject() || !validateLoanJson(loanValue.toObject())) {
                return false;
            }
            const QJsonObject loan = loanValue.toObject();
            const QString loanId = loan.value("loanId").toString();
            if (loan.value("userId").toString() != userId || embeddedIds.contains(loanId)) {
                setError("Invalid or duplicate embedded user loan");
                return false;
            }
            embeddedIds.insert(loanId);
        }
    }
    return true;
}
bool PersistenceService::validateLoanJson(const QJsonObject& json) {
    const QStringList fields = {"loanId", "userId", "resourceId", "resourceTitle", "status"};
    for (const QString& field : fields) {
        if (!isNonEmptyString(json, field)) {
            setError(QString("Invalid or missing loan field: %1").arg(field));
            return false;
        }
    }
    const QSet<QString> statuses = {"Active", "Returned", "Overdue", "Renewed", "Lost"};
    if (!statuses.contains(json.value("status").toString()) ||
        !isIsoDateTime(json.value("borrowDate")) || !isIsoDateTime(json.value("dueDate")) ||
        !isIsoDateTime(json.value("returnDate"), true)) {
        setError("Invalid loan status or date");
        return false;
    }
    const QDateTime borrowed = QDateTime::fromString(json.value("borrowDate").toString(), Qt::ISODate);
    const QDateTime due = QDateTime::fromString(json.value("dueDate").toString(), Qt::ISODate);
    if (due <= borrowed || json.value("maxRenewals").toInt(-1) < 0 ||
        json.value("renewalCount").toInt(-1) < 0 || json.value("fineAmount").toDouble(-1.0) < 0.0) {
        setError("Invalid loan period, renewal count, or fine amount");
        return false;
    }
    return true;
}
bool PersistenceService::validateReservationJson(const QJsonObject& json) {
    const QStringList fields = {"reservationId", "userId", "resourceId", "resourceTitle", "status"};
    for (const QString& field : fields) {
        if (!isNonEmptyString(json, field)) {
            setError(QString("Invalid or missing reservation field: %1").arg(field));
            return false;
        }
    }
    const QSet<QString> statuses = {"Active", "Fulfilled", "Expired", "Cancelled"};
    if (!statuses.contains(json.value("status").toString()) ||
        !isIsoDateTime(json.value("reservationDate")) ||
        !isIsoDateTime(json.value("expirationDate"))) {
        setError("Invalid reservation status or date");
        return false;
    }
    const QDateTime reserved = QDateTime::fromString(json.value("reservationDate").toString(), Qt::ISODate);
    const QDateTime expires = QDateTime::fromString(json.value("expirationDate").toString(), Qt::ISODate);
    if (expires <= reserved) {
        setError("Reservation expiration must be after its creation date");
        return false;
    }
    return true;
}
bool PersistenceService::writeJsonToFile(const QString& filePath, const QJsonDocument& document) {
    if (!initializeDataDirectory()) {
        return false;
    }
    const QByteArray payload = document.toJson(QJsonDocument::Indented);
    if (payload.isEmpty() || payload.size() > kMaximumDataFileSize) {
        setError(QString("Refusing to write invalid data-file size (%1 bytes): %2")
                     .arg(payload.size())
                     .arg(filePath));
        return false;
    }
    QSaveFile file(filePath);
    file.setDirectWriteFallback(false);
    if (!file.open(QIODevice::WriteOnly)) {
        setError("Cannot open file for atomic writing: " + filePath + " (" + file.errorString() + ")");
        return false;
    }
#ifndef Q_OS_WIN
    if (!file.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner)) {
        file.cancelWriting();
        setError("Cannot secure data-file permissions: " + filePath + " (" + file.errorString() + ")");
        return false;
    }
#endif
    const qint64 bytesWritten = file.write(payload);
    if (bytesWritten != payload.size()) {
        file.cancelWriting();
        setError("Failed to write complete data to file: " + filePath + " (" + file.errorString() + ")");
        return false;
    }
    if (!file.commit()) {
        setError("Failed to commit data file atomically: " + filePath + " (" + file.errorString() + ")");
        return false;
    }
    return true;
}
bool PersistenceService::readJsonFromFile(const QString& filePath, QJsonDocument& document) {
    QFile file(filePath);
    if (!file.exists()) {
        setError("File does not exist: " + filePath);
        return false;
    }
    if (!file.open(QIODevice::ReadOnly)) {
        setError("Cannot open file for reading: " + filePath);
        return false;
    }
    if (file.size() <= 0) {
        setError("Data file is empty: " + filePath);
        return false;
    }
    if (file.size() > kMaximumDataFileSize) {
        setError(QString("Data file is too large (%1 bytes): %2").arg(file.size()).arg(filePath));
        return false;
    }
    const QByteArray data = file.readAll();
    if (data.size() != file.size()) {
        setError("Could not read the complete data file: " + filePath);
        return false;
    }
    QJsonParseError error;
    document = QJsonDocument::fromJson(data, &error);
    if (error.error != QJsonParseError::NoError) {
        setError("JSON parse error: " + error.errorString());
        return false;
    }
    return true;
}

bool PersistenceService::isValidBackupSuffix(const QString& suffix) const
{
    static const QRegularExpression pattern(QStringLiteral("^[A-Za-z0-9_-]{1,80}$"));
    return pattern.match(suffix).hasMatch();
}
QJsonArray PersistenceService::resourcesToJsonArray(const std::vector<std::unique_ptr<Resource>>& resources) {
    QJsonArray array;
    for (const auto& resource : resources) {
        if (!resource) {
            throw PersistenceException("Cannot serialize a null resource");
        }
        array.append(resource->toJson());
    }
    return array;
}
bool PersistenceService::jsonArrayToResources(const QJsonArray& jsonArray,
                                              std::vector<std::unique_ptr<Resource>>& resources,
                                              bool legacyFormat) {
    std::vector<std::unique_ptr<Resource>> parsed;
    parsed.reserve(static_cast<size_t>(jsonArray.size()));
    try {
        for (qsizetype index = 0; index < jsonArray.size(); ++index) {
            const QJsonValue value = jsonArray.at(index);
            if (!value.isObject() || !validateResourceJson(value.toObject())) {
                if (m_lastError.isEmpty()) {
                    setError(QString("Invalid resource at index %1").arg(index));
                }
                return false;
            }
            QJsonObject resourceJson = value.toObject();
            if (legacyFormat) {
                resourceJson["category"] = resourceJson.value("type");
            }
            auto resource = createResourceFromJson(resourceJson);
            if (!resource) {
                setError(QString("Unsupported resource type at index %1").arg(index));
                return false;
            }
            parsed.push_back(std::move(resource));
        }
    } catch (const std::exception& e) {
        setError(QString("Failed to decode resource data: %1").arg(e.what()));
        return false;
    }
    resources = std::move(parsed);
    return true;
}
QJsonArray PersistenceService::usersToJsonArray(const std::vector<std::unique_ptr<User>>& users) {
    QJsonArray array;
    for (const auto& user : users) {
        if (!user) {
            throw PersistenceException("Cannot serialize a null user");
        }
        array.append(user->toJson());
    }
    return array;
}
bool PersistenceService::jsonArrayToUsers(const QJsonArray& jsonArray, std::vector<std::unique_ptr<User>>& users) {
    std::vector<std::unique_ptr<User>> parsed;
    parsed.reserve(static_cast<size_t>(jsonArray.size()));
    try {
        for (qsizetype index = 0; index < jsonArray.size(); ++index) {
            const QJsonValue value = jsonArray.at(index);
            if (!value.isObject() || !validateUserJson(value.toObject())) {
                if (m_lastError.isEmpty()) {
                    setError(QString("Invalid user at index %1").arg(index));
                }
                return false;
            }
            auto user = createUserFromJson(value.toObject());
            if (!user) {
                setError(QString("Failed to create user at index %1").arg(index));
                return false;
            }
            parsed.push_back(std::move(user));
        }
    } catch (const std::exception& e) {
        setError(QString("Failed to decode user data: %1").arg(e.what()));
        return false;
    }
    users = std::move(parsed);
    return true;
}
QJsonArray PersistenceService::loansToJsonArray(const std::vector<std::unique_ptr<Loan>>& loans) {
    QJsonArray array;
    for (const auto& loan : loans) {
        if (!loan) {
            throw PersistenceException("Cannot serialize a null loan");
        }
        array.append(loan->toJson());
    }
    return array;
}
bool PersistenceService::jsonArrayToLoans(const QJsonArray& jsonArray, std::vector<std::unique_ptr<Loan>>& loans) {
    std::vector<std::unique_ptr<Loan>> parsed;
    parsed.reserve(static_cast<size_t>(jsonArray.size()));
    try {
        for (qsizetype index = 0; index < jsonArray.size(); ++index) {
            const QJsonValue value = jsonArray.at(index);
            if (!value.isObject() || !validateLoanJson(value.toObject())) {
                if (m_lastError.isEmpty()) {
                    setError(QString("Invalid loan at index %1").arg(index));
                }
                return false;
            }
            auto loan = createLoanFromJson(value.toObject());
            if (!loan) {
                setError(QString("Failed to create loan at index %1").arg(index));
                return false;
            }
            parsed.push_back(std::move(loan));
        }
    } catch (const std::exception& e) {
        setError(QString("Failed to decode loan data: %1").arg(e.what()));
        return false;
    }
    loans = std::move(parsed);
    return true;
}
QJsonArray PersistenceService::reservationsToJsonArray(const std::vector<std::unique_ptr<Reservation>>& reservations) {
    QJsonArray array;
    for (const auto& reservation : reservations) {
        if (!reservation) {
            throw PersistenceException("Cannot serialize a null reservation");
        }
        array.append(reservation->toJson());
    }
    return array;
}
bool PersistenceService::jsonArrayToReservations(const QJsonArray& jsonArray, std::vector<std::unique_ptr<Reservation>>& reservations) {
    std::vector<std::unique_ptr<Reservation>> parsed;
    parsed.reserve(static_cast<size_t>(jsonArray.size()));
    try {
        for (qsizetype index = 0; index < jsonArray.size(); ++index) {
            const QJsonValue value = jsonArray.at(index);
            if (!value.isObject() || !validateReservationJson(value.toObject())) {
                if (m_lastError.isEmpty()) {
                    setError(QString("Invalid reservation at index %1").arg(index));
                }
                return false;
            }
            auto reservation = createReservationFromJson(value.toObject());
            if (!reservation) {
                setError(QString("Failed to create reservation at index %1").arg(index));
                return false;
            }
            parsed.push_back(std::move(reservation));
        }
    } catch (const std::exception& e) {
        setError(QString("Failed to decode reservation data: %1").arg(e.what()));
        return false;
    }
    reservations = std::move(parsed);
    return true;
}
QJsonObject PersistenceService::createResourceJson(const Resource& resource) {
    return resource.toJson();
}
std::unique_ptr<Resource> PersistenceService::createResourceFromJson(const QJsonObject& json) {
    QString type = json["type"].toString();
    const QString id = json["id"].toString();
    const QString title = json["title"].toString();
    const QString author = json["author"].toString();
    const int publicationYear = json["publicationYear"].toInt(2000);

    if (type == "Book") {
        auto book = std::make_unique<Book>(
            id,
            title,
            author,
            publicationYear,
            json["isbn"].toString(),
            json["publisher"].toString(),
            json["pageCount"].toInt(),
            json["language"].toString("English"),
            json["genre"].toString(),
            json["isHardcover"].toBool()
        );
        book->fromJson(json);
        return book;
    } else if (type == "Article") {
        auto article = std::make_unique<Article>(
            id,
            title,
            author,
            publicationYear,
            json["journal"].toString(),
            json["volume"].toInt(),
            json["issue"].toInt(),
            json["pageRange"].toString(),
            json["doi"].toString(),
            json["researchField"].toString()
        );
        article->fromJson(json);
        return article;
    } else if (type == "Thesis") {
        auto thesis = std::make_unique<Thesis>(id, title, author, publicationYear);
        thesis->fromJson(json);
        return thesis;
    } else if (type == "Digital Content") {
        auto digitalContent = std::make_unique<DigitalContent>(id, title, author, publicationYear);
        digitalContent->fromJson(json);
        return digitalContent;
    }
    return nullptr;
}
QJsonObject PersistenceService::createUserJson(const User& user) {
    return user.toJson();
}
std::unique_ptr<User> PersistenceService::createUserFromJson(const QJsonObject& json) {
    auto user = std::make_unique<User>(
        json["userId"].toString(),
        json["firstName"].toString(),
        json["lastName"].toString(),
        json["email"].toString()
    );
    user->fromJson(json);
    return user;
}
QJsonObject PersistenceService::createLoanJson(const Loan& loan) {
    return loan.toJson();
}
std::unique_ptr<Loan> PersistenceService::createLoanFromJson(const QJsonObject& json) {
    auto loan = std::make_unique<Loan>(
        json["loanId"].toString(),
        json["userId"].toString(),
        json["resourceId"].toString(),
        json["resourceTitle"].toString(),
        QDateTime::fromString(json["borrowDate"].toString(), Qt::ISODate),
        QDateTime::fromString(json["dueDate"].toString(), Qt::ISODate),
        json["maxRenewals"].toInt(3)
    );
    loan->fromJson(json);
    return loan;
}
QJsonObject PersistenceService::createReservationJson(const Reservation& reservation) {
    return reservation.toJson();
}
std::unique_ptr<Reservation> PersistenceService::createReservationFromJson(const QJsonObject& json) {
    auto reservation = std::make_unique<Reservation>(
        json["userId"].toString(),
        json["resourceId"].toString(),
        json["resourceTitle"].toString(),
        7
    );
    reservation->fromJson(json);
    return reservation;
}
void PersistenceService::setError(const QString& error) {
    m_lastError = error;
    qWarning() << "PersistenceService Error:" << error;
}
void PersistenceService::clearError() {
    m_lastError.clear();
    m_lastWarning.clear();
}
