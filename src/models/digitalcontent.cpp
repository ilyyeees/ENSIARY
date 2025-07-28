#include "digitalcontent.h"
#include <QJsonObject>
#include <QJsonArray>
#include <QStringList>
#include <algorithm>
DigitalContent::DigitalContent(const QString& id, const QString& title, const QString& author, int publicationYear)
    : Resource(id, title, author, publicationYear, Resource::Category::DigitalContent), 
      m_contentType(ContentType::EBook), m_accessType(AccessType::Online), 
      m_requiresAuthentication(false), m_simultaneousUsers(1) {
    initializeDigitalContent();
}
DigitalContent::DigitalContent(const DigitalContent& other)
    : Resource(other), m_contentType(other.m_contentType), m_accessType(other.m_accessType),
      m_fileFormat(other.m_fileFormat), m_fileSize(other.m_fileSize), m_url(other.m_url),
      m_platform(other.m_platform), m_requiresAuthentication(other.m_requiresAuthentication),
      m_simultaneousUsers(other.m_simultaneousUsers), m_systemRequirements(other.m_systemRequirements) {
}
DigitalContent& DigitalContent::operator=(const DigitalContent& other) {
    if (this != &other) {
        Resource::operator=(other);
        m_contentType = other.m_contentType;
        m_accessType = other.m_accessType;
        m_fileFormat = other.m_fileFormat;
        m_fileSize = other.m_fileSize;
        m_url = other.m_url;
        m_platform = other.m_platform;
        m_requiresAuthentication = other.m_requiresAuthentication;
        m_simultaneousUsers = other.m_simultaneousUsers;
        m_systemRequirements = other.m_systemRequirements;
    }
    return *this;
}
void DigitalContent::setContentType(ContentType type) {
    switch (type) {
        case ContentType::EBook:
        case ContentType::AudioBook:
        case ContentType::Video:
        case ContentType::Document:
        case ContentType::Software:
        case ContentType::Database:
        case ContentType::WebResource:
            break;
        default:
            throw DigitalContentException("Invalid digital content type");
    }
    m_contentType = type;
}
void DigitalContent::setAccessType(AccessType type) {
    switch (type) {
        case AccessType::Online:
        case AccessType::Download:
        case AccessType::Streaming:
            break;
        default:
            throw DigitalContentException("Invalid digital access type");
    }
    m_accessType = type;
}
void DigitalContent::setFileFormat(const QString& format) {
    if (format.trimmed().isEmpty()) {
        throw DigitalContentException("File format cannot be empty");
    }
    m_fileFormat = format.trimmed().toUpper();
}
void DigitalContent::setFileSize(const QString& size) {
    m_fileSize = size.trimmed();
}
void DigitalContent::setUrl(const QUrl& url) {
    if (!url.isEmpty() && !url.isValid()) {
        throw DigitalContentException("Invalid digital content URL");
    }
    if (m_accessType == AccessType::Online || m_accessType == AccessType::Streaming) {
        const QString scheme = url.scheme().toLower();
        if (url.isEmpty() || (scheme != "http" && scheme != "https") || url.host().isEmpty()) {
            throw DigitalContentException("Online and streaming content require an absolute HTTP(S) URL");
        }
    }
    m_url = url;
}
void DigitalContent::setPlatform(const QString& platform) {
    m_platform = platform.trimmed();
}
void DigitalContent::setRequiresAuthentication(bool requiresAuth) {
    m_requiresAuthentication = requiresAuth;
}
void DigitalContent::setSimultaneousUsers(int users) {
    if (users < 1) {
        throw DigitalContentException("Simultaneous users must be at least 1");
    }
    m_simultaneousUsers = users;
}
void DigitalContent::setSystemRequirements(const QString& requirements) {
    m_systemRequirements = requirements.trimmed();
}
QString DigitalContent::getDetails() const {
    QString details;
    details += QString("Title: %1\n").arg(getTitle());
    details += QString("Author: %1\n").arg(getAuthor());
    details += QString("Type: %1 (%2)\n").arg(getResourceType(), contentTypeToString(m_contentType));
    details += QString("Access: %1\n").arg(accessTypeToString(m_accessType));
    details += QString("Publication Year: %1\n").arg(getPublicationYear());
    details += QString("Status: %1\n").arg(statusToString(getStatus()));
    if (!m_fileFormat.isEmpty()) {
        details += QString("Format: %1\n").arg(m_fileFormat);
    }
    if (!m_fileSize.isEmpty()) {
        details += QString("Size: %1\n").arg(m_fileSize);
    }
    if (!m_platform.isEmpty()) {
        details += QString("Platform: %1\n").arg(m_platform);
    }
    if (m_simultaneousUsers > 1) {
        details += QString("Simultaneous Users: %1\n").arg(m_simultaneousUsers);
    }
    if (m_requiresAuthentication) {
        details += "Requires Authentication: Yes\n";
    }
    if (!m_systemRequirements.isEmpty()) {
        details += QString("System Requirements: %1\n").arg(m_systemRequirements);
    }
    if (!getDescription().isEmpty()) {
        details += QString("Description: %1\n").arg(getDescription());
    }
    return details;
}
bool DigitalContent::canAccommodateSimultaneousLoans() const {
    return m_simultaneousUsers > 1 || m_accessType == AccessType::Online;
}
bool DigitalContent::isCurrentlyAvailable() const {
    return isAvailable() && (canAccommodateSimultaneousLoans() || !isBorrowed());
}
QJsonObject DigitalContent::toJson() const {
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
    json["contentType"] = contentTypeToString(m_contentType);
    json["accessType"] = accessTypeToString(m_accessType);
    json["fileFormat"] = m_fileFormat;
    json["fileSize"] = m_fileSize;
    json["url"] = m_url.toString();
    json["platform"] = m_platform;
    json["requiresAuthentication"] = m_requiresAuthentication;
    json["simultaneousUsers"] = m_simultaneousUsers;
    json["systemRequirements"] = m_systemRequirements;
    return json;
}
void DigitalContent::fromJson(const QJsonObject& json) {
    const QString statusString = json["status"].toString();
    const QString contentTypeString = json["contentType"].toString();
    const QString accessTypeString = json["accessType"].toString();
    const QStringList validStatuses = {"Available", "Borrowed", "Reserved", "Maintenance", "Lost"};
    const QStringList validContentTypes = {
        "E-Book", "Audio Book", "Video", "Document", "Software", "Database", "Web Resource"};
    const QStringList validAccessTypes = {"Online", "Download", "Streaming"};
    if (json["type"].toString() != "Digital Content" ||
        json["category"].toString() != "Digital Content") {
        throw DigitalContentException("Digital-content JSON has an incompatible type or category");
    }
    if (!validStatuses.contains(statusString)) {
        throw DigitalContentException("Unknown resource status: " + statusString);
    }
    if (!validContentTypes.contains(contentTypeString)) {
        throw DigitalContentException("Unknown digital content type: " + contentTypeString);
    }
    if (!validAccessTypes.contains(accessTypeString)) {
        throw DigitalContentException("Unknown digital access type: " + accessTypeString);
    }
    DigitalContent parsed(json["id"].toString(),
                          json["title"].toString(),
                          json["author"].toString(),
                          json["publicationYear"].toInt());
    parsed.setContentType(stringToContentType(contentTypeString));
    parsed.setFileFormat(json["fileFormat"].toString());
    parsed.setFileSize(json["fileSize"].toString());
    parsed.setAccessType(stringToAccessType(accessTypeString));
    // Preserve older links when loading saved catalog entries.
    parsed.m_url = QUrl(json["url"].toString());
    parsed.setPlatform(json["platform"].toString());
    parsed.setRequiresAuthentication(json["requiresAuthentication"].toBool());
    parsed.setSimultaneousUsers(json["simultaneousUsers"].toInt(0));
    parsed.setSystemRequirements(json["systemRequirements"].toString());
    parsed.setStatus(stringToStatus(statusString));
    parsed.m_dateAdded = QDateTime::fromString(json["dateAdded"].toString(), Qt::ISODate);
    if (!parsed.m_dateAdded.isValid()) {
        throw DigitalContentException("Digital content dateAdded is invalid");
    }
    parsed.setDescription(json["description"].toString());
    parsed.validateDigitalContentData();
    *this = parsed;
}
QString DigitalContent::contentTypeToString(ContentType type) {
    switch (type) {
        case ContentType::EBook: return "E-Book";
        case ContentType::AudioBook: return "Audio Book";
        case ContentType::Video: return "Video";
        case ContentType::Document: return "Document";
        case ContentType::Software: return "Software";
        case ContentType::Database: return "Database";
        case ContentType::WebResource: return "Web Resource";
        default: return "E-Book";
    }
}
DigitalContent::ContentType DigitalContent::stringToContentType(const QString& typeStr) {
    if (typeStr == "Audio Book") return ContentType::AudioBook;
    if (typeStr == "Video") return ContentType::Video;
    if (typeStr == "Document") return ContentType::Document;
    if (typeStr == "Software") return ContentType::Software;
    if (typeStr == "Database") return ContentType::Database;
    if (typeStr == "Web Resource") return ContentType::WebResource;
    return ContentType::EBook; 
}
QString DigitalContent::accessTypeToString(AccessType type) {
    switch (type) {
        case AccessType::Online: return "Online";
        case AccessType::Download: return "Download";
        case AccessType::Streaming: return "Streaming";
        default: return "Online";
    }
}
DigitalContent::AccessType DigitalContent::stringToAccessType(const QString& typeStr) {
    if (typeStr == "Download") return AccessType::Download;
    if (typeStr == "Streaming") return AccessType::Streaming;
    return AccessType::Online; 
}
bool DigitalContent::isValidDigitalContent() const {
    try {
        validateDigitalContentData();
    } catch (const DigitalContentException&) {
        return false;
    }
    return true;
}
void DigitalContent::initializeDigitalContent() {
    m_simultaneousUsers = 1;
    m_requiresAuthentication = false;
}
void DigitalContent::validateDigitalContentData() const {
    if (m_fileFormat.trimmed().isEmpty()) {
        throw DigitalContentException("File format cannot be empty");
    }
    if (m_simultaneousUsers < 1) {
        throw DigitalContentException("Simultaneous users must be at least 1");
    }
    if (!m_url.isEmpty() && !m_url.isValid()) {
        throw DigitalContentException("Invalid digital content URL");
    }
}
