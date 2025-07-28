#include "user.h"
#include "loan.h"
#include <QJsonObject>
#include <QJsonArray>
#include <QRegularExpression>
#include <QSet>
#include <QStringList>
#include <algorithm>
User::User(const QString& userId, const QString& firstName, const QString& lastName,
           const QString& email, UserType userType)    : m_userId(userId.trimmed()), m_firstName(firstName.trimmed()), m_lastName(lastName.trimmed()),
      m_email(email.trimmed()), m_userType(userType), m_status(Status::Active),
      m_registrationDate(QDateTime::currentDateTime()),
      m_lastActivity(QDateTime::currentDateTime()), 
      m_year(userType == UserType::Student ? 1 : -1) { 
    setDefaultBorrowLimit();
    validateUserData();
    updateLastActivity();
}
User::User(const User& other)    : m_userId(other.m_userId), m_firstName(other.m_firstName), m_lastName(other.m_lastName),
      m_email(other.m_email), m_phoneNumber(other.m_phoneNumber), m_address(other.m_address),
      m_userType(other.m_userType), m_status(other.m_status),
      m_registrationDate(other.m_registrationDate), m_lastActivity(other.m_lastActivity),
      m_maxBorrowLimit(other.m_maxBorrowLimit), m_notes(other.m_notes), m_year(other.m_year) {
    for (const auto& loan : other.m_currentLoans) {
        m_currentLoans.push_back(cloneLoan(*loan));
    }
    for (const auto& loan : other.m_loanHistory) {
        m_loanHistory.push_back(cloneLoan(*loan));
    }
}
User& User::operator=(const User& other) {
    if (this != &other) {
        m_userId = other.m_userId;
        m_firstName = other.m_firstName;        m_lastName = other.m_lastName;
        m_email = other.m_email;
        m_phoneNumber = other.m_phoneNumber;
        m_address = other.m_address;
        m_userType = other.m_userType;
        m_status = other.m_status;
        m_registrationDate = other.m_registrationDate;        m_lastActivity = other.m_lastActivity;
        m_maxBorrowLimit = other.m_maxBorrowLimit;
        m_notes = other.m_notes;
        m_year = other.m_year;
        m_currentLoans.clear();
        m_loanHistory.clear();
        for (const auto& loan : other.m_currentLoans) {
            m_currentLoans.push_back(cloneLoan(*loan));
        }
        for (const auto& loan : other.m_loanHistory) {
            m_loanHistory.push_back(cloneLoan(*loan));
        }
    }
    return *this;
}
void User::setFirstName(const QString& firstName) {
    const QString normalizedFirstName = firstName.trimmed();
    if (normalizedFirstName.isEmpty()) {
        throw UserException("First name cannot be empty");
    }
    m_firstName = normalizedFirstName;
}
void User::setLastName(const QString& lastName) {
    const QString normalizedLastName = lastName.trimmed();
    if (normalizedLastName.isEmpty()) {
        throw UserException("Last name cannot be empty");
    }
    m_lastName = normalizedLastName;
}
void User::setEmail(const QString& email) {
    const QString normalizedEmail = email.trimmed();
    if (!isValidEmail(normalizedEmail)) {
        throw UserException("Invalid email format");
    }
    m_email = normalizedEmail;
}
void User::setPhoneNumber(const QString& phoneNumber) {
    m_phoneNumber = phoneNumber.trimmed();
}
void User::setAddress(const QString& address) {
    m_address = address.trimmed();
}
void User::setUserType(UserType userType) {
    switch (userType) {
        case UserType::Student:
        case UserType::Teacher:
        case UserType::Staff:
        case UserType::Administrator:
        case UserType::Guest:
            break;
        default:
            throw UserException("Invalid user type");
    }
    const UserType previousType = m_userType;
    const int previousYear = m_year;
    const int previousLimit = m_maxBorrowLimit;
    m_userType = userType;
    if (m_userType == UserType::Student) {
        if (m_year < 1 || m_year > 5) {
            m_year = 1;
        }
    } else {
        m_year = -1;
    }
    setDefaultBorrowLimit();
    if (m_maxBorrowLimit < getCurrentLoanCount()) {
        m_userType = previousType;
        m_year = previousYear;
        m_maxBorrowLimit = previousLimit;
        throw UserException("User type's default limit is below the current active-loan count");
    }
}
void User::setStatus(Status status) {
    switch (status) {
        case Status::Active:
        case Status::Inactive:
        case Status::Suspended:
        case Status::Expired:
            break;
        default:
            throw UserException("Invalid user status");
    }
    m_status = status;
}
void User::setMaxBorrowLimit(int limit) {
    if (limit < 0) {
        throw UserException("Borrow limit cannot be negative");
    }
    if (limit < getCurrentLoanCount()) {
        throw UserException("Borrow limit cannot be below the current active-loan count");
    }
    m_maxBorrowLimit = limit;
}
void User::setNotes(const QString& notes) {
    m_notes = notes;
}
void User::setYear(int year) {
    if (m_userType == UserType::Student) {
        if (year < 1 || year > 5) {
            throw UserException("Student year must be between 1 and 5");
        }
        m_year = year;
    } else {
        m_year = -1; 
    }
}
void User::updateLastActivity() {
    m_lastActivity = QDateTime::currentDateTime();
}
void User::addCurrentLoan(std::unique_ptr<Loan> loan) {
    if (!loan) {
        throw UserException("Cannot add null loan");
    }
    if (hasMaxLoansReached()) {
        throw UserException("User has reached maximum loan limit");
    }
    if (loan->getUserId() != m_userId) {
        throw UserException("Loan belongs to a different user");
    }
    if (!loan->isActive()) {
        throw UserException("Only active loans can be added to current loans");
    }
    const QString loanId = loan->getLoanId();
    if (findCurrentLoan(loanId) != nullptr || findLoanInHistory(loanId) != nullptr) {
        throw UserException("Duplicate loan ID: " + loanId);
    }
    m_currentLoans.push_back(std::move(loan));
    updateLastActivity();
}
void User::moveLoanToHistory(const QString& loanId) {
    auto it = std::find_if(m_currentLoans.begin(), m_currentLoans.end(),
                          [&loanId](const std::unique_ptr<Loan>& loan) {
                              return loan->getLoanId() == loanId;
                          });
    if (it != m_currentLoans.end()) {
        m_loanHistory.push_back(std::move(*it));
        m_currentLoans.erase(it);
        updateLastActivity();
    }
}
std::vector<Loan*> User::getCurrentLoans() const {
    std::vector<Loan*> loans;
    for (const auto& loan : m_currentLoans) {
        loans.push_back(loan.get());
    }
    return loans;
}
std::vector<Loan*> User::getLoanHistory() const {
    std::vector<Loan*> loans;
    for (const auto& loan : m_loanHistory) {
        loans.push_back(loan.get());
    }
    return loans;
}
Loan* User::findCurrentLoan(const QString& loanId) {
    auto it = std::find_if(m_currentLoans.begin(), m_currentLoans.end(),
                          [&loanId](const std::unique_ptr<Loan>& loan) {
                              return loan->getLoanId() == loanId;
                          });
    return (it != m_currentLoans.end()) ? it->get() : nullptr;
}
Loan* User::findLoanInHistory(const QString& loanId) {
    auto it = std::find_if(m_loanHistory.begin(), m_loanHistory.end(),
                          [&loanId](const std::unique_ptr<Loan>& loan) {
                              return loan->getLoanId() == loanId;
                          });
    return (it != m_loanHistory.end()) ? it->get() : nullptr;
}
bool User::canBorrow() const {
    return m_status == Status::Active && 
           !hasMaxLoansReached() &&
           !hasOverdueItems();
}
bool User::hasOverdueItems() const {
    return std::any_of(m_currentLoans.begin(), m_currentLoans.end(),
                      [](const std::unique_ptr<Loan>& loan) {
                          return loan->isOverdue();
                      });
}
bool User::hasMaxLoansReached() const {
    return static_cast<int>(m_currentLoans.size()) >= m_maxBorrowLimit;
}
int User::getCurrentLoanCount() const {
    return static_cast<int>(m_currentLoans.size());
}
QJsonObject User::toJson() const {
    QJsonObject json;
    json["userId"] = m_userId;
    json["firstName"] = m_firstName;
    json["lastName"] = m_lastName;
    json["email"] = m_email;
    json["phoneNumber"] = m_phoneNumber;
    json["address"] = m_address;
    json["userType"] = userTypeToString(m_userType);
    json["status"] = statusToString(m_status);
    json["registrationDate"] = m_registrationDate.toString(Qt::ISODate);    json["lastActivity"] = m_lastActivity.toString(Qt::ISODate);    json["maxBorrowLimit"] = m_maxBorrowLimit;
    json["notes"] = m_notes;
    json["year"] = m_year;
    QJsonArray currentLoansArray;
    for (const auto& loan : m_currentLoans) {
        currentLoansArray.append(loan->toJson());
    }
    json["currentLoans"] = currentLoansArray;
    QJsonArray loanHistoryArray;
    for (const auto& loan : m_loanHistory) {
        loanHistoryArray.append(loan->toJson());
    }
    json["loanHistory"] = loanHistoryArray;
    return json;
}
void User::fromJson(const QJsonObject& json) {
    const QString userTypeString = json["userType"].toString();
    const QString statusString = json["status"].toString();
    const QStringList validUserTypes = {"Student", "Teacher", "Staff", "Administrator", "Guest"};
    const QStringList validStatuses = {"Active", "Inactive", "Suspended", "Expired"};
    if (!validUserTypes.contains(userTypeString)) {
        throw UserException("Unknown user type: " + userTypeString);
    }
    if (!validStatuses.contains(statusString)) {
        throw UserException("Unknown user status: " + statusString);
    }
    User parsed(json["userId"].toString(),
                json["firstName"].toString(),
                json["lastName"].toString(),
                json["email"].toString(),
                stringToUserType(userTypeString));
    parsed.setPhoneNumber(json["phoneNumber"].toString());
    parsed.setAddress(json["address"].toString());
    parsed.m_status = stringToStatus(statusString);
    parsed.m_registrationDate = QDateTime::fromString(json["registrationDate"].toString(), Qt::ISODate);
    parsed.m_lastActivity = QDateTime::fromString(json["lastActivity"].toString(), Qt::ISODate);
    if (json.contains("maxBorrowLimit")) {
        parsed.setMaxBorrowLimit(json["maxBorrowLimit"].toInt(-1));
    }
    parsed.m_notes = json["notes"].toString();
    if (parsed.m_userType == UserType::Student) {
        parsed.setYear(json["year"].toInt(1));
    } else {
        parsed.m_year = -1;
    }
    QSet<QString> loanIds;
    if (json.contains("currentLoans") && !json["currentLoans"].isArray()) {
        throw UserException("currentLoans must be a JSON array");
    }
    QJsonArray currentLoansArray = json["currentLoans"].toArray();
    for (const QJsonValue& value : currentLoansArray) {
        if (!value.isObject()) {
            throw UserException("Current-loan entry must be a JSON object");
        }
        const QJsonObject loanJson = value.toObject();
        auto loan = std::make_unique<Loan>(
            loanJson["loanId"].toString(),
            loanJson["userId"].toString(),
            loanJson["resourceId"].toString(),
            loanJson["resourceTitle"].toString(),
            QDateTime::fromString(loanJson["borrowDate"].toString(), Qt::ISODate),
            QDateTime::fromString(loanJson["dueDate"].toString(), Qt::ISODate),
            loanJson["maxRenewals"].toInt(3)
        );
        loan->fromJson(loanJson);
        if (loan->getUserId() != parsed.m_userId || !loan->isActive()) {
            throw UserException("Current loan has invalid ownership or status");
        }
        if (loanIds.contains(loan->getLoanId())) {
            throw UserException("Duplicate embedded loan ID: " + loan->getLoanId());
        }
        loanIds.insert(loan->getLoanId());
        parsed.addCurrentLoan(std::move(loan));
    }
    if (json.contains("loanHistory") && !json["loanHistory"].isArray()) {
        throw UserException("loanHistory must be a JSON array");
    }
    QJsonArray loanHistoryArray = json["loanHistory"].toArray();
    for (const QJsonValue& value : loanHistoryArray) {
        if (!value.isObject()) {
            throw UserException("Loan-history entry must be a JSON object");
        }
        const QJsonObject loanJson = value.toObject();
        auto loan = std::make_unique<Loan>(
            loanJson["loanId"].toString(),
            loanJson["userId"].toString(),
            loanJson["resourceId"].toString(),
            loanJson["resourceTitle"].toString(),
            QDateTime::fromString(loanJson["borrowDate"].toString(), Qt::ISODate),
            QDateTime::fromString(loanJson["dueDate"].toString(), Qt::ISODate),
            loanJson["maxRenewals"].toInt(3)
        );
        loan->fromJson(loanJson);
        if (loan->getUserId() != parsed.m_userId || loan->isActive()) {
            throw UserException("Historical loan has invalid ownership or status");
        }
        if (loanIds.contains(loan->getLoanId())) {
            throw UserException("Duplicate embedded loan ID: " + loan->getLoanId());
        }
        loanIds.insert(loan->getLoanId());
        parsed.synchronizeLoanHistory(*loan);
    }
    parsed.validateUserData();
    if (!parsed.m_registrationDate.isValid() || !parsed.m_lastActivity.isValid() ||
        parsed.m_lastActivity < parsed.m_registrationDate) {
        throw UserException("User registration/activity timestamps are invalid");
    }
    *this = std::move(parsed);
}
QString User::getFormattedInfo() const {
    QString info;
    info += QString("Name: %1\n").arg(getFullName());    info += QString("Email: %1\n").arg(m_email);
    info += QString("User Type: %1\n").arg(getUserTypeString());
    info += QString("Status: %1\n").arg(getStatusString());
    info += QString("Current Loans: %1/%2\n").arg(getCurrentLoanCount()).arg(m_maxBorrowLimit);
    if (hasOverdueItems()) {
        info += "Has overdue items\n";
    }
    return info;
}
QString User::getUserTypeString() const {
    return userTypeToString(m_userType);
}
QString User::getStatusString() const {
    return statusToString(m_status);
}
QString User::userTypeToString(UserType type) {
    switch (type) {
        case UserType::Student: return "Student";
        case UserType::Teacher: return "Teacher";
        case UserType::Staff: return "Staff";
        case UserType::Administrator: return "Administrator";
        case UserType::Guest: return "Guest";
        default: return "Unknown";
    }
}
User::UserType User::stringToUserType(const QString& typeStr) {
    if (typeStr == "Student") return UserType::Student;
    if (typeStr == "Teacher") return UserType::Teacher;
    if (typeStr == "Staff") return UserType::Staff;
    if (typeStr == "Administrator") return UserType::Administrator;
    if (typeStr == "Guest") return UserType::Guest;
    return UserType::Student; 
}
QString User::statusToString(Status status) {
    switch (status) {
        case Status::Active: return "Active";
        case Status::Inactive: return "Inactive";
        case Status::Suspended: return "Suspended";
        case Status::Expired: return "Expired";
        default: return "Unknown";
    }
}
User::Status User::stringToStatus(const QString& statusStr) {
    if (statusStr == "Active") return Status::Active;
    if (statusStr == "Inactive") return Status::Inactive;
    if (statusStr == "Suspended") return Status::Suspended;
    if (statusStr == "Expired") return Status::Expired;
    return Status::Active; 
}
bool User::isValidEmail(const QString& email) {
    const QString normalizedEmail = email.trimmed();
    if (normalizedEmail.isEmpty()) return false;
    const QRegularExpression emailRegex(
        R"(^[a-zA-Z0-9.!#$%&'*+/=?^_`{|}~-]+@[a-zA-Z0-9](?:[a-zA-Z0-9-]{0,61}[a-zA-Z0-9])?(?:\.[a-zA-Z0-9](?:[a-zA-Z0-9-]{0,61}[a-zA-Z0-9])?)+$)");
    return emailRegex.match(normalizedEmail).hasMatch();
}
bool User::operator==(const User& other) const {
    return m_userId == other.m_userId;
}
bool User::operator<(const User& other) const {
    if (m_lastName != other.m_lastName) {
        return m_lastName < other.m_lastName;
    }
    return m_firstName < other.m_firstName;
}
void User::validateUserData() const {
    if (m_userId.trimmed().isEmpty()) {
        throw UserException("User ID cannot be empty");
    }
    if (m_firstName.trimmed().isEmpty()) {
        throw UserException("First name cannot be empty");
    }
    if (m_lastName.trimmed().isEmpty()) {
        throw UserException("Last name cannot be empty");
    }
    if (!isValidEmail(m_email)) {
        throw UserException("Invalid email format");
    }
    if (m_maxBorrowLimit < 0 || m_maxBorrowLimit < getCurrentLoanCount()) {
        throw UserException("Borrow limit is inconsistent with current loans");
    }
    if (m_userType == UserType::Student && (m_year < 1 || m_year > 5)) {
        throw UserException("Student year must be between 1 and 5");
    }
    if (m_userType != UserType::Student && m_year != -1) {
        throw UserException("Only students may have an academic year");
    }
}
void User::setDefaultBorrowLimit() {
    switch (m_userType) {        case UserType::Student:
            m_maxBorrowLimit = 5;
            break;
        case UserType::Teacher:
            m_maxBorrowLimit = 20;
            break;
        case UserType::Staff:
            m_maxBorrowLimit = 10;
            break;
        case UserType::Administrator:
            m_maxBorrowLimit = 15;
            break;
        case UserType::Guest:
            m_maxBorrowLimit = 2;
            break;
    }
}
std::unique_ptr<Loan> User::cloneLoan(const Loan& loan) const {
    return std::make_unique<Loan>(loan);
}
void User::clearLoanRecords() {
    m_currentLoans.clear();
    m_loanHistory.clear();
}
void User::synchronizeCurrentLoan(const Loan& loan) {
    if (loan.getUserId() != m_userId) {
        throw UserException("Cannot synchronize a loan owned by another user");
    }
    if (!loan.isActive()) {
        throw UserException("Current-loan synchronization requires an active loan");
    }
    auto historyIt = std::find_if(m_loanHistory.begin(), m_loanHistory.end(),
                                  [&loan](const std::unique_ptr<Loan>& candidate) {
                                      return candidate->getLoanId() == loan.getLoanId();
                                  });
    if (historyIt != m_loanHistory.end()) {
        m_loanHistory.erase(historyIt);
    }
    auto currentIt = std::find_if(m_currentLoans.begin(), m_currentLoans.end(),
                                  [&loan](const std::unique_ptr<Loan>& candidate) {
                                      return candidate->getLoanId() == loan.getLoanId();
                                  });
    if (currentIt != m_currentLoans.end()) {
        **currentIt = loan;
    } else {
        if (hasMaxLoansReached()) {
            throw UserException("User has reached maximum loan limit");
        }
        m_currentLoans.push_back(cloneLoan(loan));
    }
}
void User::synchronizeLoanHistory(const Loan& loan) {
    if (loan.getUserId() != m_userId) {
        throw UserException("Cannot synchronize a loan owned by another user");
    }
    if (loan.isActive()) {
        throw UserException("Active loans cannot be synchronized into loan history");
    }
    auto historyIt = std::find_if(m_loanHistory.begin(), m_loanHistory.end(),
                                  [&loan](const std::unique_ptr<Loan>& candidate) {
                                      return candidate->getLoanId() == loan.getLoanId();
                                  });
    if (historyIt != m_loanHistory.end()) {
        removeCurrentLoan(loan.getLoanId());
        **historyIt = loan;
    } else {
        auto historyCopy = cloneLoan(loan);
        m_loanHistory.reserve(m_loanHistory.size() + 1);
        removeCurrentLoan(loan.getLoanId());
        m_loanHistory.push_back(std::move(historyCopy));
    }
}
bool User::removeCurrentLoan(const QString& loanId) {
    auto it = std::find_if(m_currentLoans.begin(), m_currentLoans.end(),
                           [&loanId](const std::unique_ptr<Loan>& loan) {
                               return loan->getLoanId() == loanId;
                           });
    if (it == m_currentLoans.end()) {
        return false;
    }
    m_currentLoans.erase(it);
    return true;
}
