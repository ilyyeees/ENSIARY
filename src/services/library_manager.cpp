#include "library_manager.h"
#include "../models/resource.h"
#include "../models/book.h"
#include "../models/article.h"
#include "../models/thesis.h"
#include "../models/digitalcontent.h"
#include "../models/user.h"
#include "../models/loan.h"
#include "../models/reservation.h"
#include <algorithm>
#include <QUuid>
#include <QDebug>
#include <QHash>
#include <QSet>
#include <set>
LibraryManager::LibraryManager(QObject* parent)
    : QObject(parent), m_libraryName("ENSIARY Library Management System"),
      m_operatingHours("Monday-Friday: 8:00 AM - 8:00 PM, Saturday-Sunday: 10:00 AM - 6:00 PM"),
      m_defaultLoanPeriodDays(14) {
}
void LibraryManager::addResource(std::unique_ptr<Resource> resource) {
    if (!resource) {
        throw LibraryManagerException("Cannot add null resource");
    }
    validateResourceData(*resource);
    if (findResourceById(resource->getId()) != nullptr) {
        throw LibraryManagerException("Resource with ID " + resource->getId() + " already exists");
    }
    QString resourceId = resource->getId();
    m_resources.push_back(std::move(resource));
    emit resourceAdded(resourceId);
}
bool LibraryManager::updateResource(std::unique_ptr<Resource> resource) {
    if (!resource) {
        throw LibraryManagerException("Cannot update a resource with null data");
    }
    validateResourceData(*resource);
    auto it = findResourceIterator(resource->getId());
    if (it == m_resources.end()) {
        return false;
    }
    if ((*it)->getResourceType() != resource->getResourceType()) {
        throw LibraryManagerException("An update cannot change a resource's concrete type");
    }
    const QString resourceId = resource->getId();
    resource->m_dateAdded = (*it)->m_dateAdded;
    const bool hasActiveLoan = hasActiveLoanForResource(resourceId);
    Reservation* headReservation = getHeadReservation(resourceId);
    if (!hasActiveLoan && !headReservation &&
        (resource->getStatus() == Resource::Status::Borrowed ||
         resource->getStatus() == Resource::Status::Reserved)) {
        throw LibraryManagerException(
            "Borrowed/reserved status cannot be set without a matching active relationship");
    }
    if (hasActiveLoan) {
        resource->setStatus(Resource::Status::Borrowed);
    } else if (headReservation) {
        resource->setStatus(Resource::Status::Reserved);
    }
    const QString title = resource->getTitle();
    for (const auto& loan : m_activeLoans) {
        if (loan->getResourceId() == resourceId) {
            loan->setResourceTitle(title);
        }
    }
    for (const auto& loan : m_loanHistory) {
        if (loan->getResourceId() == resourceId) {
            loan->setResourceTitle(title);
        }
    }
    for (const auto& reservation : m_activeReservations) {
        if (reservation->getResourceId() == resourceId) {
            reservation->setResourceTitle(title);
        }
    }
    for (const auto& reservation : m_reservationHistory) {
        if (reservation->getResourceId() == resourceId) {
            reservation->setResourceTitle(title);
        }
    }
    *it = std::move(resource);
    rebuildUserLoanCaches();
    return true;
}
bool LibraryManager::removeResource(const QString& resourceId) {
    auto it = findResourceIterator(resourceId);
    if (it == m_resources.end()) {
        return false;
    }
    if (hasAnyRelationshipForResource(resourceId)) {
        throw LibraryManagerException("Cannot remove a resource referenced by loans or reservations");
    }
    m_resources.erase(it);
    emit resourceRemoved(resourceId);
    return true;
}
Resource* LibraryManager::findResourceById(const QString& resourceId) {
    auto it = std::find_if(m_resources.begin(), m_resources.end(),
                          [&resourceId](const std::unique_ptr<Resource>& resource) {
                              return resource->getId() == resourceId;
                          });
    return (it != m_resources.end()) ? it->get() : nullptr;
}
const Resource* LibraryManager::findResourceById(const QString& resourceId) const {
    auto it = std::find_if(m_resources.begin(), m_resources.end(),
                          [&resourceId](const std::unique_ptr<Resource>& resource) {
                              return resource->getId() == resourceId;
                          });
    return (it != m_resources.end()) ? it->get() : nullptr;
}
std::vector<Resource*> LibraryManager::getAllResources() {
    std::vector<Resource*> resources;
    for (const auto& resource : m_resources) {
        resources.push_back(resource.get());
    }
    return resources;
}
std::vector<const Resource*> LibraryManager::getAllResources() const {
    std::vector<const Resource*> resources;
    for (const auto& resource : m_resources) {
        resources.push_back(resource.get());
    }
    return resources;
}
std::vector<Resource*> LibraryManager::searchResources(const QString& query) {
    std::vector<Resource*> results;
    for (const auto& resource : m_resources) {
        if (matchesSearchQuery(*resource, query)) {
            results.push_back(resource.get());
        }
    }
    return results;
}
std::vector<Resource*> LibraryManager::filterResourcesByCategory(Resource::Category category) {
    std::vector<Resource*> results;
    for (const auto& resource : m_resources) {
        if (resource->getCategory() == category) {
            results.push_back(resource.get());
        }
    }
    return results;
}
std::vector<Resource*> LibraryManager::filterResourcesByStatus(Resource::Status status) {
    std::vector<Resource*> results;
    for (const auto& resource : m_resources) {
        if (resource->getStatus() == status) {
            results.push_back(resource.get());
        }
    }
    return results;
}
std::vector<Resource*> LibraryManager::getAvailableResources() {
    return filterResourcesByStatus(Resource::Status::Available);
}
void LibraryManager::addUser(std::unique_ptr<User> user) {
    if (!user) {
        throw LibraryManagerException("Cannot add null user");
    }
    validateUserData(*user);
    if (findUserById(user->getUserId()) != nullptr) {
        throw LibraryManagerException("User with ID " + user->getUserId() + " already exists");
    }
    if (findUserByEmail(user->getEmail()) != nullptr) {
        throw LibraryManagerException("User with email " + user->getEmail() + " already exists");
    }
    QString userId = user->getUserId();
    user->clearLoanRecords();
    m_users.push_back(std::move(user));
    emit userAdded(userId);
}
bool LibraryManager::updateUser(const User& user) {
    validateUserData(user);
    auto it = findUserIterator(user.getUserId());
    if (it == m_users.end()) {
        return false;
    }
    for (const auto& existing : m_users) {
        if (existing->getUserId() != user.getUserId() &&
            existing->getEmail().compare(user.getEmail(), Qt::CaseInsensitive) == 0) {
            throw LibraryManagerException("User with email " + user.getEmail() + " already exists");
        }
    }
    auto replacement = std::make_unique<User>(**it);
    replacement->clearLoanRecords();
    replacement->setFirstName(user.getFirstName());
    replacement->setLastName(user.getLastName());
    replacement->setEmail(user.getEmail());
    replacement->setPhoneNumber(user.getPhoneNumber());
    replacement->setAddress(user.getAddress());
    replacement->setUserType(user.getUserType());
    replacement->setStatus(user.getStatus());
    replacement->setMaxBorrowLimit(user.getMaxBorrowLimit());
    replacement->setNotes(user.getNotes());
    if (user.getUserType() == User::UserType::Student) {
        replacement->setYear(user.getYear());
    }
    int activeLoanCount = 0;
    for (const auto& loan : m_activeLoans) {
        if (loan->getUserId() == user.getUserId()) {
            ++activeLoanCount;
        }
    }
    if (activeLoanCount > replacement->getMaxBorrowLimit()) {
        throw LibraryManagerException("Updated borrow limit is below the user's active loan count");
    }
    for (const auto& loan : m_activeLoans) {
        if (loan->getUserId() == user.getUserId()) {
            replacement->synchronizeCurrentLoan(*loan);
        }
    }
    for (const auto& loan : m_loanHistory) {
        if (loan->getUserId() == user.getUserId()) {
            replacement->synchronizeLoanHistory(*loan);
        }
    }
    *it = std::move(replacement);
    return true;
}
bool LibraryManager::removeUser(const QString& userId) {
    auto it = findUserIterator(userId);
    if (it == m_users.end()) {
        return false;
    }
    if (hasAnyRelationshipForUser(userId)) {
        throw LibraryManagerException("Cannot remove a user referenced by loans or reservations");
    }
    m_users.erase(it);
    emit userRemoved(userId);
    return true;
}
User* LibraryManager::findUserById(const QString& userId) {
    auto it = std::find_if(m_users.begin(), m_users.end(),
                          [&userId](const std::unique_ptr<User>& user) {
                              return user->getUserId() == userId;
                          });
    return (it != m_users.end()) ? it->get() : nullptr;
}
const User* LibraryManager::findUserById(const QString& userId) const {
    auto it = std::find_if(m_users.begin(), m_users.end(),
                          [&userId](const std::unique_ptr<User>& user) {
                              return user->getUserId() == userId;
                          });
    return (it != m_users.end()) ? it->get() : nullptr;
}
User* LibraryManager::findUserByEmail(const QString& email) {
    auto it = std::find_if(m_users.begin(), m_users.end(),
                          [&email](const std::unique_ptr<User>& user) {
                              return user->getEmail().compare(email, Qt::CaseInsensitive) == 0;
                          });
    return (it != m_users.end()) ? it->get() : nullptr;
}
std::vector<User*> LibraryManager::getAllUsers() {
    std::vector<User*> users;
    for (const auto& user : m_users) {
        users.push_back(user.get());
    }
    return users;
}
std::vector<const User*> LibraryManager::getAllUsers() const {
    std::vector<const User*> users;
    for (const auto& user : m_users) {
        users.push_back(user.get());
    }
    return users;
}
std::vector<User*> LibraryManager::searchUsers(const QString& query) {
    std::vector<User*> results;
    for (const auto& user : m_users) {
        if (matchesSearchQuery(*user, query)) {
            results.push_back(user.get());
        }
    }
    return results;
}
std::vector<User*> LibraryManager::getUsersWithOverdueItems() {
    std::vector<User*> results;
    for (const auto& user : m_users) {
        if (user->hasOverdueItems()) {        results.push_back(user.get());
        }
    }
    return results;
}
QString LibraryManager::borrowResource(const QString& userId, const QString& resourceId) {
    processExpiredReservations();
    User* user = findUserById(userId);
    if (!user) {
        throw LibraryManagerException("User not found: " + userId);
    }
    Resource* resource = findResourceById(resourceId);
    if (!resource) {
        throw LibraryManagerException("Resource not found: " + resourceId);
    }
    if (!user->canBorrow()) {
        throw LibraryManagerException("User cannot borrow items at this time");
    }
    if (hasActiveLoanForResource(resourceId)) {
        throw LibraryManagerException("Resource is already on loan");
    }
    if (resource->getStatus() == Resource::Status::Maintenance ||
        resource->getStatus() == Resource::Status::Lost) {
        throw LibraryManagerException("Resource is not available for borrowing");
    }
    for (const auto& activeLoan : m_activeLoans) {
        if (activeLoan->getUserId() == userId && activeLoan->getResourceId() == resourceId) {
            throw LibraryManagerException("User already has an active loan for this resource");
        }
    }
    Reservation* headReservation = getHeadReservation(resourceId);
    if (headReservation && headReservation->getUserId() != userId) {
        throw LibraryManagerException("Resource is reserved for another user");
    }
    if (!headReservation && !resource->isAvailable()) {
        updateResourceAvailability();
        if (!resource->isAvailable()) {
            throw LibraryManagerException("Resource is not available for borrowing");
        }
    }
    QString loanId = generateLoanId();
    QDateTime borrowDate = QDateTime::currentDateTime();
    QDateTime dueDate = calculateDueDate();
    auto loan = std::make_unique<Loan>(loanId, userId, resourceId, resource->getTitle(),
                                      borrowDate, dueDate);
    auto userLoan = std::make_unique<Loan>(*loan);
    m_activeLoans.reserve(m_activeLoans.size() + 1);
    user->m_currentLoans.reserve(user->m_currentLoans.size() + 1);
    if (headReservation) {
        m_reservationHistory.reserve(m_reservationHistory.size() + 1);
    }
    user->addCurrentLoan(std::move(userLoan));
    m_activeLoans.push_back(std::move(loan));
    if (headReservation) {
        moveReservationToHistory(headReservation->getReservationId(), Reservation::Status::Fulfilled);
    }
    resource->setStatus(Resource::Status::Borrowed);
    emit resourceBorrowed(loanId, userId, resourceId);
    return loanId;
}
bool LibraryManager::returnResource(const QString& loanId) {
    auto it = findLoanIterator(loanId);
    if (it == m_activeLoans.end()) {
        return false;
    }
    Loan* loan = it->get();
    QString resourceId = loan->getResourceId();
    if (!findResourceById(resourceId)) {
        throw LibraryManagerException("Loan references a missing resource: " + resourceId);
    }
    m_loanHistory.reserve(m_loanHistory.size() + 1);
    processLoanReturn(*loan);
    moveLoanToHistory(loanId);
    updateResourceAvailability();
    emit resourceReturned(loanId, loan->getUserId(), resourceId);
    notifyWhenResourceAvailable(resourceId);
    return true;
}
QDateTime LibraryManager::renewLoan(const QString& loanId, int additionalDays) {
    auto it = findLoanIterator(loanId);
    if (it == m_activeLoans.end()) {
        return QDateTime();
    }
    Loan* loan = it->get();
    if (additionalDays <= 0) {
        throw LibraryManagerException("Renewal period must be greater than zero days");
    }
    if (getHeadReservation(loan->getResourceId()) != nullptr) {
        throw LibraryManagerException("Loan cannot be renewed while another user is waiting");
    }
    if (!loan->canBeRenewed()) {
        throw LibraryManagerException("Loan cannot be renewed");
    }
    Loan renewedLoan(*loan);
    if (renewedLoan.renewLoan(additionalDays)) {
        synchronizeUserLoan(renewedLoan);
        *loan = std::move(renewedLoan);
        emit loanRenewed(loanId, loan->getDueDate());
        return loan->getDueDate();
    }
    return QDateTime();
}
std::vector<Loan*> LibraryManager::getActiveLoans() {
    std::vector<Loan*> loans;
    for (const auto& loan : m_activeLoans) {
        loans.push_back(loan.get());
    }
    return loans;
}
std::vector<const Loan*> LibraryManager::getActiveLoans() const {
    std::vector<const Loan*> loans;
    for (const auto& loan : m_activeLoans) {
        loans.push_back(loan.get());
    }
    return loans;
}
std::vector<Loan*> LibraryManager::getOverdueLoans() {
    std::vector<Loan*> overdueLoans;
    for (const auto& loan : m_activeLoans) {
        if (loan->isOverdue()) {
            overdueLoans.push_back(loan.get());
        }
    }
    return overdueLoans;
}
std::vector<Loan*> LibraryManager::getLoanHistory() {
    std::vector<Loan*> loans;
    for (const auto& loan : m_loanHistory) {
        loans.push_back(loan.get());
    }
    return loans;
}
std::vector<const Loan*> LibraryManager::getLoanHistory() const {
    std::vector<const Loan*> loans;
    for (const auto& loan : m_loanHistory) {
        loans.push_back(loan.get());
    }
    return loans;
}
std::vector<Reservation*> LibraryManager::getReservationHistory() {
    std::vector<Reservation*> reservations;
    for (const auto& reservation : m_reservationHistory) {
        reservations.push_back(reservation.get());
    }
    return reservations;
}
std::vector<const Reservation*> LibraryManager::getReservationHistory() const {
    std::vector<const Reservation*> reservations;
    for (const auto& reservation : m_reservationHistory) {
        reservations.push_back(reservation.get());
    }
    return reservations;
}
std::vector<Loan*> LibraryManager::getUserLoans(const QString& userId) {
    std::vector<Loan*> userLoans;
    for (const auto& loan : m_activeLoans) {
        if (loan->getUserId() == userId) {
            userLoans.push_back(loan.get());
        }
    }
    for (const auto& loan : m_loanHistory) {
        if (loan->getUserId() == userId) {
            userLoans.push_back(loan.get());
        }
    }
    return userLoans;
}
std::vector<Loan*> LibraryManager::getResourceLoans(const QString& resourceId) {
    std::vector<Loan*> resourceLoans;
    for (const auto& loan : m_activeLoans) {
        if (loan->getResourceId() == resourceId) {
            resourceLoans.push_back(loan.get());
        }
    }
    for (const auto& loan : m_loanHistory) {
        if (loan->getResourceId() == resourceId) {
            resourceLoans.push_back(loan.get());
        }
    }
    return resourceLoans;
}
QString LibraryManager::reserveResource(const QString& userId, const QString& resourceId, int expirationDays) {
    if (expirationDays <= 0) {
        throw LibraryManagerException("Reservation duration must be greater than zero days");
    }
    processExpiredReservations();
    User* user = findUserById(userId);
    if (!user) {
        throw LibraryManagerException("User not found: " + userId);
    }
    Resource* resource = findResourceById(resourceId);
    if (!resource) {
        throw LibraryManagerException("Resource not found: " + resourceId);
    }
    if (!user->canBorrow()) {
        throw LibraryManagerException("User cannot make reservations");
    }
    if (resource->getStatus() == Resource::Status::Maintenance ||
        resource->getStatus() == Resource::Status::Lost) {
        throw LibraryManagerException("Maintenance or lost resources cannot be reserved");
    }
    for (const auto& loan : m_activeLoans) {
        if (loan->getUserId() == userId && loan->getResourceId() == resourceId) {
            throw LibraryManagerException("User already has this resource on loan");
        }
    }
    for (const auto& reservation : m_activeReservations) {
        if (reservation->getUserId() == userId && reservation->getResourceId() == resourceId && 
            reservation->isActive()) {
            throw LibraryManagerException("User already has an active reservation for this resource");
        }
    }
    if (resource->isAvailable() && getHeadReservation(resourceId) == nullptr) {
        throw LibraryManagerException("Resource is available for immediate borrowing - no reservation needed");
    }
    auto reservation = std::make_unique<Reservation>(userId, resourceId, resource->getTitle(), expirationDays);
    QString reservationId = reservation->getReservationId();
    m_activeReservations.push_back(std::move(reservation));
    if (!hasActiveLoanForResource(resourceId)) {
        resource->setStatus(Resource::Status::Reserved);
    }
    emit resourceReserved(reservationId, userId, resourceId);
    return reservationId;
}
bool LibraryManager::cancelReservation(const QString& reservationId) {
    processExpiredReservations();
    auto it = findReservationIterator(reservationId);
    if (it != m_activeReservations.end()) {
        QString userId = (*it)->getUserId();
        QString resourceId = (*it)->getResourceId();
        m_reservationHistory.reserve(m_reservationHistory.size() + 1);
        (*it)->cancelReservation();
        m_reservationHistory.push_back(std::move(*it));
        m_activeReservations.erase(it);
        updateResourceAvailability();
        emit reservationCancelled(reservationId, userId, resourceId);
        notifyWhenResourceAvailable(resourceId);
        return true;
    }
    return false;
}
bool LibraryManager::cancelUserReservation(const QString& userId, const QString& resourceId) {
    auto it = std::find_if(m_activeReservations.begin(), m_activeReservations.end(),
                          [&userId, &resourceId](const std::unique_ptr<Reservation>& reservation) {
                              return reservation->getUserId() == userId && 
                                     reservation->getResourceId() == resourceId &&
                                     reservation->isActive();
                          });
    if (it != m_activeReservations.end()) {
        QString reservationId = (*it)->getReservationId();
        return cancelReservation(reservationId);
    }
    return false;
}
std::vector<Reservation*> LibraryManager::getActiveReservations() {
    std::vector<Reservation*> reservations;
    for (const auto& reservation : m_activeReservations) {
        if (reservation->isActive()) {
            reservations.push_back(reservation.get());
        }
    }
    return reservations;
}
std::vector<const Reservation*> LibraryManager::getActiveReservations() const {
    std::vector<const Reservation*> reservations;
    for (const auto& reservation : m_activeReservations) {
        if (reservation->isActive()) {
            reservations.push_back(reservation.get());
        }
    }
    return reservations;
}
std::vector<Reservation*> LibraryManager::getUserReservations(const QString& userId) {
    std::vector<Reservation*> reservations;
    for (const auto& reservation : m_activeReservations) {
        if (reservation->getUserId() == userId && reservation->isActive()) {
            reservations.push_back(reservation.get());
        }
    }
    return reservations;
}
std::vector<Reservation*> LibraryManager::getResourceReservations(const QString& resourceId) {
    std::vector<Reservation*> reservations;
    for (const auto& reservation : m_activeReservations) {
        if (reservation->getResourceId() == resourceId && reservation->canBeFulfilled()) {
            reservations.push_back(reservation.get());
        }
    }
    std::stable_sort(reservations.begin(), reservations.end(),
                     [](const Reservation* a, const Reservation* b) {
                         return a->getReservationDate() < b->getReservationDate();
                     });
    return reservations;
}
std::vector<Reservation*> LibraryManager::getExpiredReservations() {
    std::vector<Reservation*> reservations;
    for (const auto& reservation : m_activeReservations) {
        if (reservation->isExpired()) {
            reservations.push_back(reservation.get());
        }
    }
    return reservations;
}
Reservation* LibraryManager::findReservationById(const QString& reservationId) {
    auto it = std::find_if(m_activeReservations.begin(), m_activeReservations.end(),
                          [&reservationId](const std::unique_ptr<Reservation>& reservation) {
                              return reservation->getReservationId() == reservationId;
                          });
    return (it != m_activeReservations.end()) ? it->get() : nullptr;
}
bool LibraryManager::processExpiredReservations() {
    bool hasExpired = false;
    QSet<QString> affectedResources;
    struct ExpiredReservationEvent {
        QString reservationId;
        QString userId;
        QString resourceId;
    };
    std::vector<ExpiredReservationEvent> expiredEvents;
    size_t expiredCount = 0;
    for (const auto& reservation : m_activeReservations) {
        if (reservation->isExpired()) {
            ++expiredCount;
        }
    }
    m_reservationHistory.reserve(m_reservationHistory.size() + expiredCount);
    expiredEvents.reserve(expiredCount);
    auto it = m_activeReservations.begin();
    while (it != m_activeReservations.end()) {
        if ((*it)->isExpired()) {
            QString reservationId = (*it)->getReservationId();
            QString userId = (*it)->getUserId();
            QString resourceId = (*it)->getResourceId();
            (*it)->setStatus(Reservation::Status::Expired);
            m_reservationHistory.push_back(std::move(*it));
            it = m_activeReservations.erase(it);
            affectedResources.insert(resourceId);
            expiredEvents.push_back({reservationId, userId, resourceId});
            hasExpired = true;
        } else {
            ++it;
        }
    }
    if (hasExpired) {
        updateResourceAvailability();
        for (const auto& event : expiredEvents) {
            emit reservationExpired(event.reservationId, event.userId, event.resourceId);
        }
        for (const QString& resourceId : affectedResources) {
            notifyWhenResourceAvailable(resourceId);
        }
    }
    return hasExpired;
}
void LibraryManager::notifyWhenResourceAvailable(const QString& resourceId) {
    Resource* resource = findResourceById(resourceId);
    Reservation* firstReservation = getHeadReservation(resourceId);
    if (resource && resource->getStatus() == Resource::Status::Reserved &&
        !hasActiveLoanForResource(resourceId) && firstReservation) {
        emit reservedResourceAvailable(firstReservation->getReservationId(),
                                       firstReservation->getUserId(),
                                       resourceId);
    }
}
std::vector<Loan*> LibraryManager::getCompletedLoans() {
    std::vector<Loan*> loans;
    for (const auto& loan : m_loanHistory) {
        loans.push_back(loan.get());
    }
    return loans;
}
int LibraryManager::getTotalResourceCount() const {
    return static_cast<int>(m_resources.size());
}
int LibraryManager::getAvailableResourceCount() const {
    return static_cast<int>(std::count_if(m_resources.begin(), m_resources.end(),
                                         [](const std::unique_ptr<Resource>& resource) {
                                             return resource->isAvailable();
                                         }));
}
int LibraryManager::getTotalUserCount() const {
    return static_cast<int>(m_users.size());
}
int LibraryManager::getActiveUserCount() const {
    return static_cast<int>(std::count_if(m_users.begin(), m_users.end(),
                                         [](const std::unique_ptr<User>& user) {
                                             return user->getStatus() == User::Status::Active;
                                         }));
}
int LibraryManager::getTotalActiveLoans() const {
    return static_cast<int>(m_activeLoans.size());
}
int LibraryManager::getTotalOverdueLoans() const {
    return static_cast<int>(std::count_if(m_activeLoans.begin(), m_activeLoans.end(),
                                         [](const std::unique_ptr<Loan>& loan) {
                                             return loan->isOverdue();
                                         }));
}
std::vector<Resource*> LibraryManager::getMostBorrowedResources(int count) {
    if (count <= 0) {
        return {};
    }
    QHash<QString, int> loanCounts;
    for (const auto& loan : m_activeLoans) {
        loanCounts[loan->getResourceId()]++;
    }
    for (const auto& loan : m_loanHistory) {
        loanCounts[loan->getResourceId()]++;
    }
    std::vector<Resource*> resources = getAllResources();
    std::stable_sort(resources.begin(), resources.end(),
                     [&loanCounts](const Resource* left, const Resource* right) {
                         const int leftCount = loanCounts.value(left->getId());
                         const int rightCount = loanCounts.value(right->getId());
                         if (leftCount != rightCount) {
                             return leftCount > rightCount;
                         }
                         return left->getTitle().compare(right->getTitle(), Qt::CaseInsensitive) < 0;
                     });
    resources.resize(std::min(resources.size(), static_cast<size_t>(count)));
    return resources;
}
std::vector<User*> LibraryManager::getMostActiveUsers(int count) {
    if (count <= 0) {
        return {};
    }
    QHash<QString, int> loanCounts;
    for (const auto& loan : m_activeLoans) {
        loanCounts[loan->getUserId()]++;
    }
    for (const auto& loan : m_loanHistory) {
        loanCounts[loan->getUserId()]++;
    }
    std::vector<User*> users = getAllUsers();
    std::stable_sort(users.begin(), users.end(),
                     [&loanCounts](const User* left, const User* right) {
                         const int leftCount = loanCounts.value(left->getUserId());
                         const int rightCount = loanCounts.value(right->getUserId());
                         if (leftCount != rightCount) {
                             return leftCount > rightCount;
                         }
                         return left->getFullName().compare(right->getFullName(), Qt::CaseInsensitive) < 0;
                     });
    users.resize(std::min(users.size(), static_cast<size_t>(count)));
    return users;
}
void LibraryManager::addUpcomingEvent(const QString& event) {
    const QString normalizedEvent = event.trimmed();
    if (!normalizedEvent.isEmpty() &&
        std::find(m_upcomingEvents.begin(), m_upcomingEvents.end(), normalizedEvent) == m_upcomingEvents.end()) {
        m_upcomingEvents.push_back(normalizedEvent);
    }
}
void LibraryManager::setLibraryName(const QString& name) {
    const QString normalizedName = name.trimmed();
    if (normalizedName.isEmpty()) {
        throw LibraryManagerException("Library name cannot be empty");
    }
    m_libraryName = normalizedName;
}
void LibraryManager::setOperatingHours(const QString& hours) {
    const QString normalizedHours = hours.trimmed();
    if (normalizedHours.isEmpty()) {
        throw LibraryManagerException("Operating hours cannot be empty");
    }
    m_operatingHours = normalizedHours;
}
void LibraryManager::removeUpcomingEvent(const QString& event) {
    m_upcomingEvents.erase(std::remove(m_upcomingEvents.begin(), m_upcomingEvents.end(), event),
                          m_upcomingEvents.end());
}
bool LibraryManager::isValidResourceId(const QString& resourceId) const {
    return findResourceById(resourceId) != nullptr;
}
bool LibraryManager::isValidUserId(const QString& userId) const {
    return findUserById(userId) != nullptr;
}
bool LibraryManager::isValidLoanId(const QString& loanId) const {
    return std::find_if(m_activeLoans.begin(), m_activeLoans.end(),
                       [&loanId](const std::unique_ptr<Loan>& loan) {
                           return loan->getLoanId() == loanId;
                       }) != m_activeLoans.end();
}
bool LibraryManager::canUserBorrow(const QString& userId) const {
    const User* user = findUserById(userId);
    return user ? user->canBorrow() : false;
}
bool LibraryManager::isResourceAvailable(const QString& resourceId) const {
    const Resource* resource = findResourceById(resourceId);
    return resource ? resource->isAvailable() : false;
}
QString LibraryManager::generateResourceId(const QString& prefix) {
    return prefix + "_" + QUuid::createUuid().toString(QUuid::WithoutBraces);
}
QString LibraryManager::generateUserId(const QString& prefix) {
    return prefix + "_" + QUuid::createUuid().toString(QUuid::WithoutBraces);
}
QString LibraryManager::generateLoanId() {
    return Loan::generateLoanId();
}
void LibraryManager::setDefaultLoanPeriod(int days) {
    if (days <= 0 || days > 3650) {
        throw LibraryManagerException("Default loan period must be between 1 and 3650 days");
    }
    m_defaultLoanPeriodDays = days;
}
void LibraryManager::performDailyMaintenance() {
    processExpiredReservations();
    for (const auto& loan : m_activeLoans) {
        if (loan->refreshOverdueStatus()) {
            synchronizeUserLoan(*loan);
            emit itemOverdue(loan->getLoanId(), loan->getUserId(), loan->getResourceId());
        }
    }
    updateResourceAvailability();
}
void LibraryManager::updateResourceAvailability() {
    for (const auto& resource : m_resources) {
        const QString resourceId = resource->getId();
        if (hasActiveLoanForResource(resourceId)) {
            resource->setStatus(Resource::Status::Borrowed);
            continue;
        }
        if (getHeadReservation(resourceId) != nullptr) {
            resource->setStatus(Resource::Status::Reserved);
            continue;
        }
        if (resource->getStatus() == Resource::Status::Borrowed ||
            resource->getStatus() == Resource::Status::Reserved) {
            resource->setStatus(Resource::Status::Available);
        }
    }
}
std::vector<std::unique_ptr<Resource>>::iterator LibraryManager::findResourceIterator(const QString& resourceId) {
    return std::find_if(m_resources.begin(), m_resources.end(),
                       [&resourceId](const std::unique_ptr<Resource>& resource) {
                           return resource->getId() == resourceId;
                       });
}
std::vector<std::unique_ptr<User>>::iterator LibraryManager::findUserIterator(const QString& userId) {
    return std::find_if(m_users.begin(), m_users.end(),
                       [&userId](const std::unique_ptr<User>& user) {
                           return user->getUserId() == userId;
                       });
}
std::vector<std::unique_ptr<Loan>>::iterator LibraryManager::findLoanIterator(const QString& loanId) {
    return std::find_if(m_activeLoans.begin(), m_activeLoans.end(),
                       [&loanId](const std::unique_ptr<Loan>& loan) {
                           return loan->getLoanId() == loanId;
                       });
}
std::vector<std::unique_ptr<Reservation>>::iterator LibraryManager::findReservationIterator(
    const QString& reservationId) {
    return std::find_if(m_activeReservations.begin(), m_activeReservations.end(),
                        [&reservationId](const std::unique_ptr<Reservation>& reservation) {
                            return reservation->getReservationId() == reservationId;
                        });
}
bool LibraryManager::matchesSearchQuery(const Resource& resource, const QString& query) const {
    QString lowerQuery = query.toLower();
    return resource.getTitle().toLower().contains(lowerQuery) ||
           resource.getAuthor().toLower().contains(lowerQuery) ||
           resource.getDescription().toLower().contains(lowerQuery);
}
bool LibraryManager::matchesSearchQuery(const User& user, const QString& query) const {
    QString lowerQuery = query.toLower();
    return user.getFirstName().toLower().contains(lowerQuery) ||
           user.getLastName().toLower().contains(lowerQuery) ||
           user.getEmail().toLower().contains(lowerQuery) ||
           user.getUserId().toLower().contains(lowerQuery);
}
QDateTime LibraryManager::calculateDueDate(int loanPeriodDays) const {
    int days = (loanPeriodDays > 0) ? loanPeriodDays : m_defaultLoanPeriodDays;
    return QDateTime::currentDateTime().addDays(days);
}
void LibraryManager::processLoanReturn(Loan& loan) {
    Loan returnedLoan(loan);
    returnedLoan.returnItem();
    synchronizeUserLoan(returnedLoan);
    loan = std::move(returnedLoan);
}
void LibraryManager::moveLoanToHistory(const QString& loanId) {
    auto it = findLoanIterator(loanId);
    if (it != m_activeLoans.end()) {
        m_loanHistory.push_back(std::move(*it));
        m_activeLoans.erase(it);
    }
}
void LibraryManager::moveReservationToHistory(const QString& reservationId,
                                              Reservation::Status status) {
    auto it = findReservationIterator(reservationId);
    if (it == m_activeReservations.end()) {
        throw LibraryManagerException("Active reservation not found: " + reservationId);
    }
    m_reservationHistory.reserve(m_reservationHistory.size() + 1);
    (*it)->setStatus(status);
    m_reservationHistory.push_back(std::move(*it));
    m_activeReservations.erase(it);
}
void LibraryManager::synchronizeUserLoan(const Loan& loan) {
    User* user = findUserById(loan.getUserId());
    if (!user) {
        throw LibraryManagerException("Loan references missing user: " + loan.getUserId());
    }
    if (loan.isActive()) {
        user->synchronizeCurrentLoan(loan);
    } else {
        user->synchronizeLoanHistory(loan);
    }
}
void LibraryManager::rebuildUserLoanCaches() {
    for (const auto& user : m_users) {
        user->clearLoanRecords();
    }
    for (const auto& loan : m_activeLoans) {
        synchronizeUserLoan(*loan);
    }
    for (const auto& loan : m_loanHistory) {
        if (User* user = findUserById(loan->getUserId())) {
            user->synchronizeLoanHistory(*loan);
        }
    }
}
bool LibraryManager::hasActiveLoanForResource(const QString& resourceId) const {
    return std::any_of(m_activeLoans.begin(), m_activeLoans.end(),
                       [&resourceId](const std::unique_ptr<Loan>& loan) {
                           return loan->getResourceId() == resourceId && loan->isActive();
                       });
}
bool LibraryManager::hasAnyRelationshipForResource(const QString& resourceId) const {
    const auto loanReferencesResource = [&resourceId](const std::unique_ptr<Loan>& loan) {
        return loan->getResourceId() == resourceId;
    };
    const auto reservationReferencesResource = [&resourceId](const std::unique_ptr<Reservation>& reservation) {
        return reservation->getResourceId() == resourceId;
    };
    return std::any_of(m_activeLoans.begin(), m_activeLoans.end(), loanReferencesResource) ||
           std::any_of(m_loanHistory.begin(), m_loanHistory.end(), loanReferencesResource) ||
           std::any_of(m_activeReservations.begin(), m_activeReservations.end(), reservationReferencesResource) ||
           std::any_of(m_reservationHistory.begin(), m_reservationHistory.end(), reservationReferencesResource);
}
bool LibraryManager::hasAnyRelationshipForUser(const QString& userId) const {
    const auto loanReferencesUser = [&userId](const std::unique_ptr<Loan>& loan) {
        return loan->getUserId() == userId;
    };
    const auto reservationReferencesUser = [&userId](const std::unique_ptr<Reservation>& reservation) {
        return reservation->getUserId() == userId;
    };
    return std::any_of(m_activeLoans.begin(), m_activeLoans.end(), loanReferencesUser) ||
           std::any_of(m_loanHistory.begin(), m_loanHistory.end(), loanReferencesUser) ||
           std::any_of(m_activeReservations.begin(), m_activeReservations.end(), reservationReferencesUser) ||
           std::any_of(m_reservationHistory.begin(), m_reservationHistory.end(), reservationReferencesUser);
}
Reservation* LibraryManager::getHeadReservation(const QString& resourceId) {
    Reservation* head = nullptr;
    for (const auto& reservation : m_activeReservations) {
        if (reservation->getResourceId() != resourceId || !reservation->canBeFulfilled()) {
            continue;
        }
        if (!head || reservation->getReservationDate() < head->getReservationDate()) {
            head = reservation.get();
        }
    }
    return head;
}
void LibraryManager::validateResourceData(const Resource& resource) const {
    if (resource.getId().trimmed().isEmpty()) {
        throw LibraryManagerException("Resource ID cannot be empty");
    }
    if (resource.getTitle().trimmed().isEmpty()) {
        throw LibraryManagerException("Resource title cannot be empty");
    }
    if (resource.getAuthor().trimmed().isEmpty()) {
        throw LibraryManagerException("Resource author cannot be empty");
    }
    if (Resource::categoryToString(resource.getCategory()) != resource.getResourceType()) {
        throw LibraryManagerException("Resource category does not match its concrete type");
    }
    if (const auto* thesis = dynamic_cast<const Thesis*>(&resource); thesis && !thesis->isValidThesis()) {
        throw LibraryManagerException("Thesis requires a supervisor, university, and department");
    }
    if (const auto* digital = dynamic_cast<const DigitalContent*>(&resource);
        digital && !digital->isValidDigitalContent()) {
        throw LibraryManagerException("Digital content has invalid access information");
    }
}
void LibraryManager::validateUserData(const User& user) const {
    if (user.getUserId().trimmed().isEmpty()) {
        throw LibraryManagerException("User ID cannot be empty");
    }
    if (user.getFirstName().trimmed().isEmpty()) {
        throw LibraryManagerException("User first name cannot be empty");
    }
    if (user.getLastName().trimmed().isEmpty()) {
        throw LibraryManagerException("User last name cannot be empty");
    }
    if (!User::isValidEmail(user.getEmail())) {
        throw LibraryManagerException("User email is invalid");
    }
    if (user.getMaxBorrowLimit() < 0) {
        throw LibraryManagerException("User borrow limit cannot be negative");
    }
    if (user.getUserType() == User::UserType::Student &&
        (user.getYear() < 1 || user.getYear() > 5)) {
        throw LibraryManagerException("Student year must be between 1 and 5");
    }
}
void LibraryManager::validateLoanData(const Loan& loan) const {
    if (loan.getLoanId().trimmed().isEmpty()) {
        throw LibraryManagerException("Loan ID cannot be empty");
    }
    if (loan.getUserId().trimmed().isEmpty()) {
        throw LibraryManagerException("Loan user ID cannot be empty");
    }
    if (loan.getResourceId().trimmed().isEmpty()) {
        throw LibraryManagerException("Loan resource ID cannot be empty");
    }
    if (!loan.getBorrowDate().isValid() || !loan.getDueDate().isValid() ||
        loan.getDueDate() <= loan.getBorrowDate()) {
        throw LibraryManagerException("Loan due date must be after its borrow date");
    }
    if (loan.getRenewalCount() < 0 || loan.getRenewalCount() > loan.getMaxRenewals()) {
        throw LibraryManagerException("Loan renewal count is invalid");
    }
    if (loan.getFineAmount() < 0.0) {
        throw LibraryManagerException("Loan fine cannot be negative");
    }
}
void LibraryManager::validateReservationData(const Reservation& reservation) const {
    if (reservation.getReservationId().trimmed().isEmpty() ||
        reservation.getUserId().trimmed().isEmpty() ||
        reservation.getResourceId().trimmed().isEmpty()) {
        throw LibraryManagerException("Reservation IDs cannot be empty");
    }
    if (!reservation.getReservationDate().isValid() || !reservation.getExpirationDate().isValid() ||
        reservation.getExpirationDate() <= reservation.getReservationDate()) {
        throw LibraryManagerException("Reservation expiration date must be after its creation date");
    }
}
void LibraryManager::addActiveLoan(std::unique_ptr<Loan> loan) {
    if (!loan) {
        throw LibraryManagerException("Cannot add null active loan");
    }
    validateLoanData(*loan);
    if (!loan->isActive()) {
        throw LibraryManagerException("Active-loan collection only accepts active loans");
    }
    User* user = findUserById(loan->getUserId());
    Resource* resource = findResourceById(loan->getResourceId());
    if (!user || !resource) {
        throw LibraryManagerException("Active loan references a missing user or resource");
    }
    if (resource->getStatus() == Resource::Status::Maintenance ||
        resource->getStatus() == Resource::Status::Lost) {
        throw LibraryManagerException("Maintenance or lost resources cannot have active loans");
    }
    if (isValidLoanId(loan->getLoanId()) ||
        std::any_of(m_loanHistory.begin(), m_loanHistory.end(), [&loan](const auto& existing) {
            return existing->getLoanId() == loan->getLoanId();
        })) {
        throw LibraryManagerException("Duplicate loan ID: " + loan->getLoanId());
    }
    if (hasActiveLoanForResource(loan->getResourceId())) {
        throw LibraryManagerException("Resource already has an active loan");
    }
    int userActiveLoans = 0;
    for (const auto& existing : m_activeLoans) {
        if (existing->getUserId() == user->getUserId()) {
            ++userActiveLoans;
        }
    }
    if (userActiveLoans >= user->getMaxBorrowLimit()) {
        throw LibraryManagerException("User has reached the maximum active-loan limit");
    }
    loan->setResourceTitle(resource->getTitle());
    m_activeLoans.reserve(m_activeLoans.size() + 1);
    user->synchronizeCurrentLoan(*loan);
    m_activeLoans.push_back(std::move(loan));
    resource->setStatus(Resource::Status::Borrowed);
}
void LibraryManager::addLoanHistory(std::unique_ptr<Loan> loan) {
    if (!loan) {
        throw LibraryManagerException("Cannot add null historical loan");
    }
    validateLoanData(*loan);
    if (loan->isActive()) {
        throw LibraryManagerException("Loan history only accepts completed loans");
    }
    User* user = findUserById(loan->getUserId());
    Resource* resource = findResourceById(loan->getResourceId());
    if (isValidLoanId(loan->getLoanId()) ||
        std::any_of(m_loanHistory.begin(), m_loanHistory.end(), [&loan](const auto& existing) {
            return existing->getLoanId() == loan->getLoanId();
        })) {
        throw LibraryManagerException("Duplicate loan ID: " + loan->getLoanId());
    }
    if (resource) {
        loan->setResourceTitle(resource->getTitle());
    }
    m_loanHistory.reserve(m_loanHistory.size() + 1);
    if (user) {
        user->synchronizeLoanHistory(*loan);
    }
    m_loanHistory.push_back(std::move(loan));
}
void LibraryManager::addActiveReservation(std::unique_ptr<Reservation> reservation) {
    if (!reservation) {
        throw LibraryManagerException("Cannot add null active reservation");
    }
    validateReservationData(*reservation);
    if (reservation->isExpired()) {
        reservation->setStatus(Reservation::Status::Expired);
        addReservationHistory(std::move(reservation));
        return;
    }
    if (!reservation->isActive()) {
        throw LibraryManagerException("Active-reservation collection only accepts active reservations");
    }
    User* user = findUserById(reservation->getUserId());
    Resource* resource = findResourceById(reservation->getResourceId());
    if (!user || !resource) {
        throw LibraryManagerException("Active reservation references a missing user or resource");
    }
    if (resource->getStatus() == Resource::Status::Maintenance ||
        resource->getStatus() == Resource::Status::Lost) {
        throw LibraryManagerException("Maintenance or lost resources cannot have active reservations");
    }
    for (const auto& existing : m_activeReservations) {
        if (existing->getReservationId() == reservation->getReservationId()) {
            throw LibraryManagerException("Duplicate reservation ID: " + reservation->getReservationId());
        }
        if (existing->getUserId() == reservation->getUserId() &&
            existing->getResourceId() == reservation->getResourceId() && existing->isActive()) {
            throw LibraryManagerException("Duplicate active reservation for user and resource");
        }
    }
    if (std::any_of(m_reservationHistory.begin(), m_reservationHistory.end(),
                    [&reservation](const auto& existing) {
                        return existing->getReservationId() == reservation->getReservationId();
                    })) {
        throw LibraryManagerException("Duplicate reservation ID: " + reservation->getReservationId());
    }
    reservation->setResourceTitle(resource->getTitle());
    m_activeReservations.push_back(std::move(reservation));
    updateResourceAvailability();
}
void LibraryManager::addReservationHistory(std::unique_ptr<Reservation> reservation) {
    if (!reservation) {
        throw LibraryManagerException("Cannot add null historical reservation");
    }
    validateReservationData(*reservation);
    if (reservation->getStatus() == Reservation::Status::Active) {
        throw LibraryManagerException("Reservation history only accepts completed reservations");
    }
    Resource* resource = findResourceById(reservation->getResourceId());
    const auto duplicateInActive = std::any_of(
        m_activeReservations.begin(), m_activeReservations.end(), [&reservation](const auto& existing) {
            return existing->getReservationId() == reservation->getReservationId();
        });
    const auto duplicateInHistory = std::any_of(
        m_reservationHistory.begin(), m_reservationHistory.end(), [&reservation](const auto& existing) {
            return existing->getReservationId() == reservation->getReservationId();
        });
    if (duplicateInActive || duplicateInHistory) {
        throw LibraryManagerException("Duplicate reservation ID: " + reservation->getReservationId());
    }
    if (resource) {
        reservation->setResourceTitle(resource->getTitle());
    }
    m_reservationHistory.push_back(std::move(reservation));
}
void LibraryManager::replaceAllData(
    std::vector<std::unique_ptr<Resource>> resources,
    std::vector<std::unique_ptr<User>> users,
    std::vector<std::unique_ptr<Loan>> activeLoans,
    std::vector<std::unique_ptr<Loan>> loanHistory,
    std::vector<std::unique_ptr<Reservation>> activeReservations,
    std::vector<std::unique_ptr<Reservation>> reservationHistory,
    const QString& libraryName,
    const QString& operatingHours,
    std::vector<QString> upcomingEvents,
    int defaultLoanPeriodDays) {
    const QString normalizedLibraryName = libraryName.trimmed();
    const QString normalizedOperatingHours = operatingHours.trimmed();
    if (normalizedLibraryName.isEmpty()) {
        throw LibraryManagerException("Library name cannot be empty");
    }
    if (normalizedOperatingHours.isEmpty()) {
        throw LibraryManagerException("Operating hours cannot be empty");
    }
    if (defaultLoanPeriodDays <= 0 || defaultLoanPeriodDays > 3650) {
        throw LibraryManagerException("Default loan period must be between 1 and 3650 days");
    }

    LibraryManager staged;
    staged.m_libraryName = normalizedLibraryName;
    staged.m_operatingHours = normalizedOperatingHours;
    staged.m_defaultLoanPeriodDays = defaultLoanPeriodDays;
    for (QString& event : upcomingEvents) {
        staged.addUpcomingEvent(event);
    }
    for (auto& resource : resources) {
        staged.addResource(std::move(resource));
    }
    for (auto& user : users) {
        staged.addUser(std::move(user));
    }
    for (auto& loan : activeLoans) {
        if (loan) {
            loan->refreshOverdueStatus();
            if (loan->getStatus() == Loan::Status::Overdue && !loan->isOverdue()) {
                throw LibraryManagerException("Loan is marked overdue but its due date is in the future");
            }
        }
        staged.addActiveLoan(std::move(loan));
    }
    for (auto& loan : loanHistory) {
        staged.addLoanHistory(std::move(loan));
    }
    for (auto& reservation : activeReservations) {
        staged.addActiveReservation(std::move(reservation));
    }
    for (auto& reservation : reservationHistory) {
        staged.addReservationHistory(std::move(reservation));
    }
    staged.processExpiredReservations();
    staged.updateResourceAvailability();
    staged.rebuildUserLoanCaches();

    m_resources.swap(staged.m_resources);
    m_users.swap(staged.m_users);
    m_activeLoans.swap(staged.m_activeLoans);
    m_loanHistory.swap(staged.m_loanHistory);
    m_activeReservations.swap(staged.m_activeReservations);
    m_reservationHistory.swap(staged.m_reservationHistory);
    m_upcomingEvents.swap(staged.m_upcomingEvents);
    m_libraryName = std::move(staged.m_libraryName);
    m_operatingHours = std::move(staged.m_operatingHours);
    m_defaultLoanPeriodDays = staged.m_defaultLoanPeriodDays;
}
