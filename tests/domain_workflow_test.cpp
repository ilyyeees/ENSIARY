#include <QtTest>

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSignalSpy>
#include <QTemporaryDir>

#include <memory>

#include "book.h"
#include "digitalcontent.h"
#include "library_manager.h"
#include "loan.h"
#include "persistence_service.h"
#include "user.h"

namespace {

std::unique_ptr<Book> makeBook(const QString& id = QStringLiteral("BOOK-001"))
{
    return std::make_unique<Book>(
        id,
        QStringLiteral("Effective C++"),
        QStringLiteral("Scott Meyers"),
        2005,
        QStringLiteral("0321334876"),
        QStringLiteral("Addison-Wesley"),
        320,
        QStringLiteral("English"),
        QStringLiteral("Programming"),
        false);
}

std::unique_ptr<User> makeUser(
    const QString& id = QStringLiteral("USER-001"),
    const QString& email = QStringLiteral("reader@example.com"))
{
    return std::make_unique<User>(
        id,
        QStringLiteral("Ada"),
        QStringLiteral("Lovelace"),
        email,
        User::UserType::Student);
}

} // namespace

class DomainWorkflowTest final : public QObject
{
    Q_OBJECT

private slots:
    void resourceJsonRoundTripPreservesFields();
    void borrowRenewReturnKeepsAggregateConsistent();
    void overdueReturnCalculatesFine();
    void returningReservedResourceNotifiesFirstRequester();
    void reservationQueueEnforcesOwnershipAndFulfillsInOrder();
    void updatesPreserveActiveLoanLifecycle();
    void negativeRenewalLeavesLoanUnchanged();
    void persistenceRoundTripPreservesLibraryState();
    void legacyLibraryPreservesCatalogAndHistory();
    void missingDataLoadReplacesLiveState();
    void corruptPersistenceFileDoesNotMutateLiveState();
    void unavailableSnapshotRecoversPreviousSnapshot_data();
    void unavailableSnapshotRecoversPreviousSnapshot();
    void savingOverCorruptPrimaryPreservesValidBackup();
    void expiredActiveReservationMovesToHistoryOnLoad();
};

void DomainWorkflowTest::resourceJsonRoundTripPreservesFields()
{
    auto source = makeBook();
    source->setDescription(QStringLiteral("Second edition"));
    source->setStatus(Resource::Status::Maintenance);

    auto restored = PersistenceService::createResourceFromJson(source->toJson());
    QVERIFY(restored != nullptr);

    const auto* restoredBook = dynamic_cast<const Book*>(restored.get());
    QVERIFY(restoredBook != nullptr);
    QCOMPARE(restoredBook->getId(), source->getId());
    QCOMPARE(restoredBook->getTitle(), source->getTitle());
    QCOMPARE(restoredBook->getDescription(), source->getDescription());
    QCOMPARE(restoredBook->getStatus(), Resource::Status::Maintenance);
    QCOMPARE(restoredBook->getIsbn(), source->getIsbn());
    QCOMPARE(restoredBook->getPageCount(), source->getPageCount());
}

void DomainWorkflowTest::borrowRenewReturnKeepsAggregateConsistent()
{
    LibraryManager library;
    library.addResource(makeBook());
    library.addUser(makeUser());

    const QString loanId = library.borrowResource(
        QStringLiteral("USER-001"), QStringLiteral("BOOK-001"));
    QVERIFY(!loanId.isEmpty());
    QCOMPARE(library.getTotalActiveLoans(), 1);
    QCOMPARE(library.findUserById(QStringLiteral("USER-001"))->getCurrentLoanCount(), 1);
    QCOMPARE(
        library.findResourceById(QStringLiteral("BOOK-001"))->getStatus(),
        Resource::Status::Borrowed);

    Loan* managerLoan = library.getActiveLoans().front();
    const QDateTime originalDueDate = managerLoan->getDueDate();
    const QDateTime renewedDueDate = library.renewLoan(loanId, 7);
    QCOMPARE(renewedDueDate, originalDueDate.addDays(7));

    const Loan* userLoan =
        library.findUserById(QStringLiteral("USER-001"))->findCurrentLoan(loanId);
    QVERIFY(userLoan != nullptr);
    QCOMPARE(userLoan->getDueDate(), renewedDueDate);
    QCOMPARE(userLoan->getRenewalCount(), managerLoan->getRenewalCount());

    QVERIFY(library.returnResource(loanId));
    QCOMPARE(library.getTotalActiveLoans(), 0);
    QCOMPARE(library.getLoanHistory().size(), std::size_t{1});
    QCOMPARE(library.findUserById(QStringLiteral("USER-001"))->getCurrentLoanCount(), 0);
    QCOMPARE(
        library.findResourceById(QStringLiteral("BOOK-001"))->getStatus(),
        Resource::Status::Available);
}

void DomainWorkflowTest::overdueReturnCalculatesFine()
{
    const QDateTime now = QDateTime::currentDateTime();
    Loan loan(
        QStringLiteral("LOAN-OVERDUE"),
        QStringLiteral("USER-001"),
        QStringLiteral("BOOK-001"),
        QStringLiteral("Effective C++"),
        now.addDays(-10),
        now.addDays(-3).addSecs(1));

    QVERIFY(loan.isOverdue());
    loan.returnItem();

    QVERIFY(loan.isReturned());
    QCOMPARE(loan.getFineAmount(), 1.5);
}

void DomainWorkflowTest::returningReservedResourceNotifiesFirstRequester()
{
    LibraryManager library;
    library.addResource(makeBook());
    library.addUser(makeUser(QStringLiteral("BORROWER"), QStringLiteral("borrower@example.com")));
    library.addUser(makeUser(QStringLiteral("WAITER"), QStringLiteral("waiter@example.com")));

    const QString loanId =
        library.borrowResource(QStringLiteral("BORROWER"), QStringLiteral("BOOK-001"));
    const QString reservationId =
        library.reserveResource(QStringLiteral("WAITER"), QStringLiteral("BOOK-001"));

    QSignalSpy notificationSpy(&library, &LibraryManager::reservedResourceAvailable);
    QVERIFY(library.returnResource(loanId));

    QCOMPARE(notificationSpy.count(), 1);
    const QList<QVariant> arguments = notificationSpy.takeFirst();
    QCOMPARE(arguments.at(0).toString(), reservationId);
    QCOMPARE(arguments.at(1).toString(), QStringLiteral("WAITER"));
    QCOMPARE(arguments.at(2).toString(), QStringLiteral("BOOK-001"));
}

void DomainWorkflowTest::reservationQueueEnforcesOwnershipAndFulfillsInOrder()
{
    LibraryManager library;
    library.addResource(makeBook());
    library.addUser(makeUser(QStringLiteral("BORROWER"), QStringLiteral("borrower@example.com")));
    library.addUser(makeUser(QStringLiteral("FIRST"), QStringLiteral("first@example.com")));
    library.addUser(makeUser(QStringLiteral("SECOND"), QStringLiteral("second@example.com")));

    const QString initialLoan =
        library.borrowResource(QStringLiteral("BORROWER"), QStringLiteral("BOOK-001"));
    const QString firstReservation =
        library.reserveResource(QStringLiteral("FIRST"), QStringLiteral("BOOK-001"));
    const QString secondReservation =
        library.reserveResource(QStringLiteral("SECOND"), QStringLiteral("BOOK-001"));

    QVERIFY(library.returnResource(initialLoan));
    QCOMPARE(
        library.findResourceById(QStringLiteral("BOOK-001"))->getStatus(),
        Resource::Status::Reserved);

    QVERIFY_EXCEPTION_THROWN(
        library.borrowResource(QStringLiteral("SECOND"), QStringLiteral("BOOK-001")),
        LibraryManagerException);
    QCOMPARE(library.findUserById(QStringLiteral("SECOND"))->getCurrentLoanCount(), 0);

    const QString firstLoan =
        library.borrowResource(QStringLiteral("FIRST"), QStringLiteral("BOOK-001"));
    QVERIFY(!firstLoan.isEmpty());
    QCOMPARE(library.getActiveReservations().size(), std::size_t{1});
    QCOMPARE(library.getActiveReservations().front()->getReservationId(), secondReservation);
    QCOMPARE(library.getReservationHistory().back()->getReservationId(), firstReservation);
    QCOMPARE(
        library.getReservationHistory().back()->getStatus(),
        Reservation::Status::Fulfilled);

    QVERIFY(library.returnResource(firstLoan));
    const QString secondLoan =
        library.borrowResource(QStringLiteral("SECOND"), QStringLiteral("BOOK-001"));
    QVERIFY(!secondLoan.isEmpty());
    QCOMPARE(library.getActiveReservations().size(), std::size_t{0});
    QCOMPARE(library.getReservationHistory().size(), std::size_t{2});
    QCOMPARE(library.getReservationHistory().back()->getReservationId(), secondReservation);
    QCOMPARE(
        library.getReservationHistory().back()->getStatus(),
        Reservation::Status::Fulfilled);
}

void DomainWorkflowTest::updatesPreserveActiveLoanLifecycle()
{
    LibraryManager library;
    library.addResource(makeBook());
    library.addUser(makeUser());

    const QDateTime originalDateAdded =
        library.findResourceById(QStringLiteral("BOOK-001"))->getDateAdded();
    const QDateTime originalRegistration =
        library.findUserById(QStringLiteral("USER-001"))->getRegistrationDate();
    const QString loanId =
        library.borrowResource(QStringLiteral("USER-001"), QStringLiteral("BOOK-001"));
    const QDateTime dueDate = library.getActiveLoans().front()->getDueDate();

    auto updatedBook = makeBook();
    updatedBook->setTitle(QStringLiteral("More Effective C++"));
    updatedBook->setStatus(Resource::Status::Available);
    QVERIFY(library.updateResource(std::move(updatedBook)));

    const Resource* resource = library.findResourceById(QStringLiteral("BOOK-001"));
    QCOMPARE(resource->getTitle(), QStringLiteral("More Effective C++"));
    QCOMPARE(resource->getDateAdded(), originalDateAdded);
    QCOMPARE(resource->getStatus(), Resource::Status::Borrowed);
    QCOMPARE(library.getActiveLoans().front()->getResourceTitle(), resource->getTitle());

    User updatedUser(
        QStringLiteral("USER-001"),
        QStringLiteral("Grace"),
        QStringLiteral("Hopper"),
        QStringLiteral("grace@example.com"),
        User::UserType::Student);
    updatedUser.setMaxBorrowLimit(8);
    updatedUser.setNotes(QStringLiteral("Updated profile"));
    QVERIFY(library.updateUser(updatedUser));

    User* user = library.findUserById(QStringLiteral("USER-001"));
    QCOMPARE(user->getFullName(), QStringLiteral("Grace Hopper"));
    QCOMPARE(user->getRegistrationDate(), originalRegistration);
    QCOMPARE(user->getCurrentLoanCount(), 1);
    const Loan* cachedLoan = user->findCurrentLoan(loanId);
    QVERIFY(cachedLoan != nullptr);
    QCOMPARE(cachedLoan->getDueDate(), dueDate);
    QCOMPARE(cachedLoan->getResourceTitle(), QStringLiteral("More Effective C++"));
}

void DomainWorkflowTest::negativeRenewalLeavesLoanUnchanged()
{
    LibraryManager library;
    library.addResource(makeBook());
    library.addUser(makeUser());

    const QString loanId =
        library.borrowResource(QStringLiteral("USER-001"), QStringLiteral("BOOK-001"));
    const QDateTime originalDueDate = library.getActiveLoans().front()->getDueDate();

    QVERIFY_EXCEPTION_THROWN(library.renewLoan(loanId, -7), LibraryManagerException);
    QCOMPARE(library.getActiveLoans().front()->getDueDate(), originalDueDate);
    QCOMPARE(library.getActiveLoans().front()->getRenewalCount(), 0);
    QCOMPARE(
        library.findUserById(QStringLiteral("USER-001"))->findCurrentLoan(loanId)->getDueDate(),
        originalDueDate);
}

void DomainWorkflowTest::persistenceRoundTripPreservesLibraryState()
{
    QTemporaryDir dataDirectory;
    QVERIFY(dataDirectory.isValid());

    LibraryManager source;
    source.setLibraryName(QStringLiteral("Test Library"));
    source.addUpcomingEvent(QStringLiteral("C++ study group"));
    source.addResource(makeBook());
    source.addUser(makeUser());
    source.borrowResource(QStringLiteral("USER-001"), QStringLiteral("BOOK-001"));

    PersistenceService persistence(dataDirectory.path());
    QVERIFY2(
        persistence.saveLibraryData(source),
        qPrintable(persistence.getLastError()));

    LibraryManager restored;
    QVERIFY2(
        persistence.loadLibraryData(restored),
        qPrintable(persistence.getLastError()));

    QCOMPARE(restored.getLibraryName(), QStringLiteral("Test Library"));
    QCOMPARE(restored.getTotalResourceCount(), 1);
    QCOMPARE(restored.getTotalUserCount(), 1);
    QCOMPARE(restored.getTotalActiveLoans(), 1);
    QCOMPARE(restored.getUpcomingEvents().size(), std::size_t{1});
    QCOMPARE(
        restored.findResourceById(QStringLiteral("BOOK-001"))->getStatus(),
        Resource::Status::Borrowed);
    QCOMPARE(
        restored.findUserById(QStringLiteral("USER-001"))->getCurrentLoanCount(),
        1);
}

void DomainWorkflowTest::legacyLibraryPreservesCatalogAndHistory()
{
    QTemporaryDir dataDirectory;
    QVERIFY(dataDirectory.isValid());

    auto legacyBook = makeBook()->toJson();
    legacyBook[QStringLiteral("category")] = QStringLiteral("Other");
    DigitalContent digital(
        QStringLiteral("DIGITAL-001"), QStringLiteral("Campus recording"),
        QStringLiteral("Media desk"), 2020);
    digital.setAccessType(DigitalContent::AccessType::Streaming);
    digital.setFileFormat(QStringLiteral("MP4"));
    const QUrl legacyUrl(QStringLiteral("archive/campus-recording"));
    auto legacyDigital = digital.toJson();
    legacyDigital[QStringLiteral("category")] = QStringLiteral("Book");
    legacyDigital[QStringLiteral("url")] = legacyUrl.toString();
    const QJsonObject legacyResources = {
        {QStringLiteral("type"), QStringLiteral("resources")},
        {QStringLiteral("version"), QStringLiteral("1.0")},
        {QStringLiteral("count"), 2},
        {QStringLiteral("data"), QJsonArray{legacyBook, legacyDigital}}
    };

    std::vector<std::unique_ptr<User>> users;
    users.push_back(makeUser());

    const QString removedResource = QStringLiteral("REMOVED-BOOK");
    const QString removedUser = QStringLiteral("REMOVED-USER");
    const QString removedTitle = QStringLiteral("Withdrawn manual");
    const QDateTime now = QDateTime::currentDateTime();
    std::vector<std::unique_ptr<Loan>> loanHistory;
    auto returned = std::make_unique<Loan>(
        QStringLiteral("LEGACY-LOAN"), QStringLiteral("USER-001"), removedResource,
        removedTitle, now.addDays(-3), now.addDays(11));
    returned->returnItem();
    loanHistory.push_back(std::move(returned));
    auto formerUserLoan = std::make_unique<Loan>(
        QStringLiteral("FORMER-USER-LOAN"), removedUser, QStringLiteral("BOOK-001"),
        QStringLiteral("Effective C++"), now.addDays(-5), now.addDays(9));
    formerUserLoan->returnItem();
    loanHistory.push_back(std::move(formerUserLoan));

    std::vector<std::unique_ptr<Reservation>> activeReservations;
    activeReservations.push_back(std::make_unique<Reservation>(
        removedUser, removedResource, removedTitle, 7));

    PersistenceService persistence(dataDirectory.path());
    QFile resourcesFile(persistence.getResourcesFilePath());
    QVERIFY(resourcesFile.open(QIODevice::WriteOnly));
    QVERIFY(resourcesFile.write(QJsonDocument(legacyResources).toJson()) > 0);
    resourcesFile.close();
    QVERIFY(persistence.saveUsers(users));
    QVERIFY(persistence.saveLoans({}, loanHistory));
    QVERIFY(persistence.saveReservations(activeReservations, {}));

    LibraryManager migrated;
    QVERIFY2(persistence.loadLibraryData(migrated), qPrintable(persistence.getLastError()));
    QVERIFY2(persistence.saveLibraryData(migrated), qPrintable(persistence.getLastError()));
    QVERIFY(QFile::exists(persistence.getLibraryFilePath()));

    LibraryManager reopened;
    QVERIFY2(persistence.loadLibraryData(reopened), qPrintable(persistence.getLastError()));
    QCOMPARE(reopened.getTotalResourceCount(), 2);
    QCOMPARE(reopened.getTotalUserCount(), 1);
    const auto* reopenedBook = reopened.findResourceById(QStringLiteral("BOOK-001"));
    QVERIFY(reopenedBook);
    QCOMPARE(reopenedBook->getCategory(), Resource::Category::Book);
    const auto* reopenedDigital = dynamic_cast<const DigitalContent*>(
        reopened.findResourceById(QStringLiteral("DIGITAL-001")));
    QVERIFY(reopenedDigital);
    QCOMPARE(reopenedDigital->getCategory(), Resource::Category::DigitalContent);
    QCOMPARE(reopenedDigital->getUrl(), legacyUrl);

    const auto userLoans = reopened.getUserLoans(QStringLiteral("USER-001"));
    QCOMPARE(userLoans.size(), std::size_t{1});
    QCOMPARE(userLoans.front()->getResourceTitle(), removedTitle);
    QVERIFY(userLoans.front()->isReturned());
    QCOMPARE(reopened.getLoanHistory().size(), std::size_t{2});
    QVERIFY(reopened.getActiveReservations().empty());
    const auto reservationHistory = reopened.getReservationHistory();
    QCOMPARE(reservationHistory.size(), std::size_t{1});
    QCOMPARE(reservationHistory.front()->getStatus(), Reservation::Status::Cancelled);
    QCOMPARE(reservationHistory.front()->getResourceTitle(), removedTitle);
}

void DomainWorkflowTest::missingDataLoadReplacesLiveState()
{
    QTemporaryDir dataDirectory;
    QVERIFY(dataDirectory.isValid());

    LibraryManager liveState;
    liveState.setLibraryName(QStringLiteral("Unsaved state"));
    liveState.addResource(makeBook(QStringLiteral("UNSAVED-001")));

    PersistenceService persistence(dataDirectory.path());
    QVERIFY2(
        persistence.loadLibraryData(liveState),
        qPrintable(persistence.getLastError()));

    QCOMPARE(liveState.getLibraryName(), QStringLiteral("ENSIARY Library Management System"));
    QCOMPARE(liveState.getTotalResourceCount(), 0);
    QCOMPARE(liveState.getTotalUserCount(), 0);
    QVERIFY(!persistence.getLastWarning().isEmpty());
}

void DomainWorkflowTest::corruptPersistenceFileDoesNotMutateLiveState()
{
    QTemporaryDir dataDirectory;
    QVERIFY(dataDirectory.isValid());

    PersistenceService persistence(dataDirectory.path());
    LibraryManager source;
    source.addResource(makeBook());
    QVERIFY2(
        persistence.saveLibraryData(source),
        qPrintable(persistence.getLastError()));

    QFile libraryFile(persistence.getLibraryFilePath());
    QVERIFY(libraryFile.open(QIODevice::WriteOnly | QIODevice::Truncate));
    const QByteArray invalidJson("{not valid json");
    QCOMPARE(libraryFile.write(invalidJson), qint64{invalidJson.size()});
    libraryFile.close();

    LibraryManager restored;
    restored.setLibraryName(QStringLiteral("Keep this state"));
    restored.addResource(makeBook(QStringLiteral("KEEP-001")));
    QVERIFY2(
        !persistence.loadLibraryData(restored),
        "A corrupt component must reject the complete library snapshot");
    QCOMPARE(restored.getLibraryName(), QStringLiteral("Keep this state"));
    QCOMPARE(restored.getTotalResourceCount(), 1);
    QVERIFY(restored.findResourceById(QStringLiteral("KEEP-001")) != nullptr);
}

void DomainWorkflowTest::unavailableSnapshotRecoversPreviousSnapshot_data()
{
    QTest::addColumn<bool>("missingPrimary");
    QTest::newRow("corrupt primary") << false;
    QTest::newRow("missing primary") << true;
}

void DomainWorkflowTest::unavailableSnapshotRecoversPreviousSnapshot()
{
    QFETCH(bool, missingPrimary);
    QTemporaryDir dataDirectory;
    QVERIFY(dataDirectory.isValid());

    PersistenceService persistence(dataDirectory.path());
    LibraryManager source;
    source.setLibraryName(QStringLiteral("First snapshot"));
    source.addResource(makeBook(QStringLiteral("FIRST-001")));
    QVERIFY2(
        persistence.saveLibraryData(source),
        qPrintable(persistence.getLastError()));

    source.setLibraryName(QStringLiteral("Second snapshot"));
    source.addResource(makeBook(QStringLiteral("SECOND-001")));
    QVERIFY2(
        persistence.saveLibraryData(source),
        qPrintable(persistence.getLastError()));
    // A no-op save must not erase the older recovery point.
    QVERIFY2(
        persistence.saveLibraryData(source),
        qPrintable(persistence.getLastError()));

    QFile libraryFile(persistence.getLibraryFilePath());
    if (missingPrimary) {
        QVERIFY(libraryFile.remove());
    } else {
        QVERIFY(libraryFile.open(QIODevice::WriteOnly | QIODevice::Truncate));
        QVERIFY(libraryFile.write("{broken") > 0);
        libraryFile.close();
    }

    LibraryManager restored;
    QVERIFY2(
        persistence.loadLibraryData(restored),
        qPrintable(persistence.getLastError()));
    QCOMPARE(restored.getLibraryName(), QStringLiteral("First snapshot"));
    QCOMPARE(restored.getTotalResourceCount(), 1);
    QVERIFY(restored.findResourceById(QStringLiteral("FIRST-001")) != nullptr);
    QVERIFY(restored.findResourceById(QStringLiteral("SECOND-001")) == nullptr);
    QVERIFY(!persistence.getLastWarning().isEmpty());
}

void DomainWorkflowTest::savingOverCorruptPrimaryPreservesValidBackup()
{
    QTemporaryDir dataDirectory;
    QVERIFY(dataDirectory.isValid());

    PersistenceService persistence(dataDirectory.path());
    LibraryManager source;
    source.setLibraryName(QStringLiteral("Known-good backup"));
    source.addResource(makeBook(QStringLiteral("FIRST-001")));
    QVERIFY2(persistence.saveLibraryData(source), qPrintable(persistence.getLastError()));

    source.setLibraryName(QStringLiteral("Second snapshot"));
    source.addResource(makeBook(QStringLiteral("SECOND-001")));
    QVERIFY2(persistence.saveLibraryData(source), qPrintable(persistence.getLastError()));

    QFile libraryFile(persistence.getLibraryFilePath());
    QVERIFY(libraryFile.open(QIODevice::WriteOnly | QIODevice::Truncate));
    QVERIFY(libraryFile.write("{damaged before save") > 0);
    libraryFile.close();

    source.setLibraryName(QStringLiteral("Repaired snapshot"));
    QVERIFY2(persistence.saveLibraryData(source), qPrintable(persistence.getLastError()));

    QVERIFY(libraryFile.open(QIODevice::WriteOnly | QIODevice::Truncate));
    QVERIFY(libraryFile.write("{damaged again") > 0);
    libraryFile.close();

    LibraryManager restored;
    QVERIFY2(persistence.loadLibraryData(restored), qPrintable(persistence.getLastError()));
    QCOMPARE(restored.getLibraryName(), QStringLiteral("Known-good backup"));
    QCOMPARE(restored.getTotalResourceCount(), 1);
    QVERIFY(restored.findResourceById(QStringLiteral("FIRST-001")) != nullptr);
}

void DomainWorkflowTest::expiredActiveReservationMovesToHistoryOnLoad()
{
    QTemporaryDir dataDirectory;
    QVERIFY(dataDirectory.isValid());

    LibraryManager source;
    source.addResource(makeBook());
    source.addUser(makeUser(QStringLiteral("BORROWER"), QStringLiteral("borrower@example.com")));
    source.addUser(makeUser(QStringLiteral("WAITER"), QStringLiteral("waiter@example.com")));
    source.borrowResource(QStringLiteral("BORROWER"), QStringLiteral("BOOK-001"));
    source.reserveResource(QStringLiteral("WAITER"), QStringLiteral("BOOK-001"));

    PersistenceService persistence(dataDirectory.path());
    QVERIFY2(
        persistence.saveLibraryData(source),
        qPrintable(persistence.getLastError()));

    QFile libraryFile(persistence.getLibraryFilePath());
    QVERIFY(libraryFile.open(QIODevice::ReadOnly));
    QJsonDocument document = QJsonDocument::fromJson(libraryFile.readAll());
    libraryFile.close();
    QVERIFY(document.isObject());

    QJsonObject root = document.object();
    QJsonArray activeReservations = root.value(QStringLiteral("activeReservations")).toArray();
    QCOMPARE(activeReservations.size(), 1);
    QJsonObject expiredReservation = activeReservations.at(0).toObject();
    const QDateTime now = QDateTime::currentDateTime();
    expiredReservation[QStringLiteral("reservationDate")] =
        now.addDays(-2).toString(Qt::ISODate);
    expiredReservation[QStringLiteral("expirationDate")] =
        now.addDays(-1).toString(Qt::ISODate);
    activeReservations[0] = expiredReservation;
    root[QStringLiteral("activeReservations")] = activeReservations;

    QVERIFY(libraryFile.open(QIODevice::WriteOnly | QIODevice::Truncate));
    QVERIFY(libraryFile.write(QJsonDocument(root).toJson()) > 0);
    libraryFile.close();

    LibraryManager restored;
    QVERIFY2(
        persistence.loadLibraryData(restored),
        qPrintable(persistence.getLastError()));
    QCOMPARE(restored.getActiveReservations().size(), std::size_t{0});
    QCOMPARE(restored.getReservationHistory().size(), std::size_t{1});
    QCOMPARE(
        restored.getReservationHistory().front()->getStatus(),
        Reservation::Status::Expired);
    QCOMPARE(restored.getTotalActiveLoans(), 1);
    QCOMPARE(
        restored.findResourceById(QStringLiteral("BOOK-001"))->getStatus(),
        Resource::Status::Borrowed);
}

QTEST_APPLESS_MAIN(DomainWorkflowTest)

#include "domain_workflow_test.moc"
