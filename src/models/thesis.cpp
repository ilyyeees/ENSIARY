#include "thesis.h"
#include <QJsonObject>
#include <QJsonArray>
#include <QStringList>
#include <algorithm>
Thesis::Thesis(const QString& id, const QString& title, const QString& author, int publicationYear)
    : Resource(id, title, author, publicationYear, Resource::Category::Thesis), 
      m_degreeLevel(DegreeLevel::Bachelors) {
    initializeThesis();
}
Thesis::Thesis(const Thesis& other)
    : Resource(other), m_supervisor(other.m_supervisor), m_university(other.m_university),
      m_department(other.m_department), m_degreeLevel(other.m_degreeLevel),
      m_keywords(other.m_keywords) {
}
Thesis& Thesis::operator=(const Thesis& other) {
    if (this != &other) {
        Resource::operator=(other);
        m_supervisor = other.m_supervisor;
        m_university = other.m_university;
        m_department = other.m_department;
        m_degreeLevel = other.m_degreeLevel;
        m_keywords = other.m_keywords;
    }
    return *this;
}
void Thesis::setSupervisor(const QString& supervisor) {
    if (supervisor.trimmed().isEmpty()) {
        throw ThesisException("Supervisor name cannot be empty");
    }
    m_supervisor = supervisor.trimmed();
}
void Thesis::setUniversity(const QString& university) {
    if (university.trimmed().isEmpty()) {
        throw ThesisException("University name cannot be empty");
    }
    m_university = university.trimmed();
}
void Thesis::setDepartment(const QString& department) {
    if (department.trimmed().isEmpty()) {
        throw ThesisException("Department name cannot be empty");
    }
    m_department = department.trimmed();
}
void Thesis::setDegreeLevel(DegreeLevel level) {
    switch (level) {
        case DegreeLevel::Bachelors:
        case DegreeLevel::Masters:
        case DegreeLevel::PhD:
        case DegreeLevel::Postdoc:
            break;
        default:
            throw ThesisException("Invalid thesis degree level");
    }
    m_degreeLevel = level;
}
void Thesis::setKeywords(const QString& keywords) {
    m_keywords = keywords.trimmed();
}
QString Thesis::getDetails() const {
    QString details;
    details += QString("Title: %1\n").arg(getTitle());
    details += QString("Author: %1\n").arg(getAuthor());
    details += QString("Type: Thesis (%1)\n").arg(degreeLevelToString(m_degreeLevel));
    details += QString("Supervisor: %1\n").arg(m_supervisor);
    details += QString("University: %1\n").arg(m_university);
    details += QString("Department: %1\n").arg(m_department);
    details += QString("Publication Year: %1\n").arg(getPublicationYear());
    details += QString("Status: %1\n").arg(statusToString(getStatus()));
    if (!m_keywords.isEmpty()) {
        details += QString("Keywords: %1\n").arg(m_keywords);
    }
    if (!getDescription().isEmpty()) {
        details += QString("Description: %1\n").arg(getDescription());
    }
    return details;
}
QJsonObject Thesis::toJson() const {
    QJsonObject json;
    json["id"] = getId();
    json["type"] = getResourceType();
    json["title"] = getTitle();
    json["author"] = getAuthor();
    json["publicationYear"] = getPublicationYear();
    json["category"] = categoryToString(getCategory());
    json["status"] = statusToString(getStatus());
    json["dateAdded"] = getDateAdded().toString(Qt::ISODate);
    json["description"] = getDescription();
    json["supervisor"] = m_supervisor;
    json["university"] = m_university;
    json["department"] = m_department;
    json["degreeLevel"] = degreeLevelToString(m_degreeLevel);
    json["keywords"] = m_keywords;
    return json;
}
void Thesis::fromJson(const QJsonObject& json) {
    const QString statusString = json["status"].toString();
    const QString degreeString = json["degreeLevel"].toString();
    const QStringList validStatuses = {"Available", "Borrowed", "Reserved", "Maintenance", "Lost"};
    const QStringList validDegrees = {"Bachelor's", "Master's", "PhD", "Postdoc"};
    if (json["type"].toString() != "Thesis" || json["category"].toString() != "Thesis") {
        throw ThesisException("Thesis JSON has an incompatible type or category");
    }
    if (!validStatuses.contains(statusString)) {
        throw ThesisException("Unknown resource status: " + statusString);
    }
    if (!validDegrees.contains(degreeString)) {
        throw ThesisException("Unknown thesis degree level: " + degreeString);
    }
    Thesis parsed(json["id"].toString(),
                  json["title"].toString(),
                  json["author"].toString(),
                  json["publicationYear"].toInt());
    parsed.setSupervisor(json["supervisor"].toString());
    parsed.setUniversity(json["university"].toString());
    parsed.setDepartment(json["department"].toString());
    parsed.setDegreeLevel(stringToDegreeLevel(degreeString));
    parsed.setKeywords(json["keywords"].toString());
    parsed.setStatus(stringToStatus(statusString));
    parsed.m_dateAdded = QDateTime::fromString(json["dateAdded"].toString(), Qt::ISODate);
    if (!parsed.m_dateAdded.isValid()) {
        throw ThesisException("Thesis dateAdded is invalid");
    }
    parsed.setDescription(json["description"].toString());
    parsed.validateThesisData();
    *this = parsed;
}
QString Thesis::degreeLevelToString(DegreeLevel level) {
    switch (level) {
        case DegreeLevel::Bachelors: return "Bachelor's";
        case DegreeLevel::Masters: return "Master's";
        case DegreeLevel::PhD: return "PhD";
        case DegreeLevel::Postdoc: return "Postdoc";
        default: return "Bachelor's";
    }
}
Thesis::DegreeLevel Thesis::stringToDegreeLevel(const QString& levelStr) {
    if (levelStr == "Master's") return DegreeLevel::Masters;
    if (levelStr == "PhD") return DegreeLevel::PhD;
    if (levelStr == "Postdoc") return DegreeLevel::Postdoc;
    return DegreeLevel::Bachelors; 
}
bool Thesis::isValidThesis() const {
    return !m_supervisor.trimmed().isEmpty() &&
           !m_university.trimmed().isEmpty() &&
           !m_department.trimmed().isEmpty();
}
void Thesis::initializeThesis() {
    m_degreeLevel = DegreeLevel::Bachelors;
}
void Thesis::validateThesisData() const {
    if (!isValidThesis()) {
        throw ThesisException("Thesis requires a supervisor, university, and department");
    }
}
