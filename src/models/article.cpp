#include "article.h"
#include <QJsonObject>
#include <QJsonArray>
#include <QRegularExpression>
#include <algorithm>
Article::Article(const QString& id, const QString& title, const QString& author,
                 int publicationYear, const QString& journal, int volume,
                 int issue, const QString& pageRange, const QString& doi,
                 const QString& researchField)
    : Resource(id, title, author, publicationYear, Category::Article),
      m_journal(journal.trimmed()), m_volume(volume), m_issue(issue),
      m_pageRange(pageRange.trimmed()), m_doi(doi.trimmed()), m_researchField(researchField.trimmed()) {
    validateArticleData();
}
QString Article::getDetails() const {
    QString details;
    details += QString("Title: %1\n").arg(getTitle());
    details += QString("Author: %1\n").arg(getAuthor());
    details += QString("Journal: %1\n").arg(m_journal);
    details += QString("Publication Year: %1\n").arg(getPublicationYear());
    if (m_volume > 0) {
        details += QString("Volume: %1\n").arg(m_volume);
    }
    if (m_issue > 0) {
        details += QString("Issue: %1\n").arg(m_issue);
    }
    if (!m_pageRange.isEmpty()) {
        details += QString("Pages: %1\n").arg(m_pageRange);
    }
    if (!m_doi.isEmpty()) {
        details += QString("DOI: %1\n").arg(m_doi);
    }
    if (!m_researchField.isEmpty()) {
        details += QString("Research Field: %1\n").arg(m_researchField);
    }
    if (!m_keywords.isEmpty()) {
        details += QString("Keywords: %1\n").arg(m_keywords.join(", "));
    }
    details += QString("Status: %1\n").arg(statusToString(getStatus()));
    if (!m_abstract.isEmpty()) {
        details += QString("Abstract: %1\n").arg(m_abstract);
    }
    if (!getDescription().isEmpty()) {
        details += QString("Description: %1\n").arg(getDescription());
    }
    return details;
}
QString Article::getResourceType() const {
    return "Article";
}
QJsonObject Article::toJson() const {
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
    json["journal"] = m_journal;
    json["volume"] = m_volume;
    json["issue"] = m_issue;
    json["pageRange"] = m_pageRange;
    json["doi"] = m_doi;
    json["abstract"] = m_abstract;
    json["researchField"] = m_researchField;
    QJsonArray keywordsArray;
    for (const QString& keyword : m_keywords) {
        keywordsArray.append(keyword);
    }
    json["keywords"] = keywordsArray;
    return json;
}
void Article::fromJson(const QJsonObject& json) {
    const QString statusString = json["status"].toString();
    const QStringList validStatuses = {"Available", "Borrowed", "Reserved", "Maintenance", "Lost"};
    if (json["type"].toString() != "Article" || json["category"].toString() != "Article") {
        throw ResourceException("Article JSON has an incompatible type or category");
    }
    if (!validStatuses.contains(statusString)) {
        throw ResourceException("Unknown resource status: " + statusString);
    }
    const QJsonValue keywordsValue = json["keywords"];
    if (!keywordsValue.isUndefined() && !keywordsValue.isArray()) {
        throw ResourceException("Article keywords must be an array");
    }
    QStringList keywords;
    for (const QJsonValue& value : keywordsValue.toArray()) {
        if (!value.isString() || value.toString().trimmed().isEmpty()) {
            throw ResourceException("Article keywords must be non-empty strings");
        }
        const QString keyword = value.toString().trimmed();
        const bool duplicate = std::any_of(keywords.cbegin(), keywords.cend(),
                                           [&keyword](const QString& existing) {
                                               return existing.compare(keyword, Qt::CaseInsensitive) == 0;
                                           });
        if (!duplicate) {
            keywords.append(keyword);
        }
    }
    Article parsed(json["id"].toString(),
                   json["title"].toString(),
                   json["author"].toString(),
                   json["publicationYear"].toInt(),
                   json["journal"].toString(),
                   json["volume"].toInt(),
                   json["issue"].toInt(),
                   json["pageRange"].toString(),
                   json["doi"].toString(),
                   json["researchField"].toString());
    parsed.setStatus(stringToStatus(statusString));
    parsed.m_dateAdded = QDateTime::fromString(json["dateAdded"].toString(), Qt::ISODate);
    if (!parsed.m_dateAdded.isValid()) {
        throw ResourceException("Article dateAdded is invalid");
    }
    parsed.setDescription(json["description"].toString());
    parsed.setAbstract(json["abstract"].toString());
    parsed.setKeywords(keywords);
    parsed.validateArticleData();
    *this = std::move(parsed);
}
void Article::setJournal(const QString& journal) {
    const QString normalizedJournal = journal.trimmed();
    if (normalizedJournal.isEmpty()) {
        throw ResourceException("Journal name cannot be empty");
    }
    m_journal = normalizedJournal;
}
void Article::setVolume(int volume) {
    if (volume < 0) {
        throw ResourceException("Volume number cannot be negative");
    }
    m_volume = volume;
}
void Article::setIssue(int issue) {
    if (issue < 0) {
        throw ResourceException("Issue number cannot be negative");
    }
    m_issue = issue;
}
void Article::setPageRange(const QString& pageRange) {
    m_pageRange = pageRange.trimmed();
}
void Article::setDoi(const QString& doi) {
    const QString normalizedDoi = doi.trimmed();
    if (!normalizedDoi.isEmpty() && !isValidDoi(normalizedDoi)) {
        throw ResourceException("Invalid DOI format");
    }
    m_doi = normalizedDoi;
}
void Article::setAbstract(const QString& abstract) {
    m_abstract = abstract.trimmed();
}
void Article::setKeywords(const QStringList& keywords) {
    m_keywords.clear();
    for (const QString& value : keywords) {
        addKeyword(value);
    }
}
void Article::addKeyword(const QString& keyword) {
    const QString normalizedKeyword = keyword.trimmed();
    const bool duplicate = std::any_of(m_keywords.cbegin(), m_keywords.cend(),
                                       [&normalizedKeyword](const QString& existing) {
                                           return existing.compare(normalizedKeyword, Qt::CaseInsensitive) == 0;
                                       });
    if (!normalizedKeyword.isEmpty() && !duplicate) {
        m_keywords.append(normalizedKeyword);
    }
}
void Article::removeKeyword(const QString& keyword) {
    m_keywords.removeAll(keyword);
}
void Article::setResearchField(const QString& researchField) {
    m_researchField = researchField.trimmed();
}
QString Article::getFormattedDetails() const {
    QString formatted = QString("%1 by %2").arg(getTitle()).arg(getAuthor());
    if (!m_journal.isEmpty()) {
        formatted += QString(" - %1").arg(m_journal);
    }
    if (m_volume > 0 || m_issue > 0) {
        formatted += " (";
        if (m_volume > 0) {
            formatted += QString("Vol. %1").arg(m_volume);
            if (m_issue > 0) {
                formatted += QString(", No. %1").arg(m_issue);
            }
        } else if (m_issue > 0) {
            formatted += QString("No. %1").arg(m_issue);
        }
        formatted += ")";
    }
    formatted += QString(" - %1").arg(statusToString(getStatus()));
    return formatted;
}
QString Article::getCitation() const {
    QString citation = QString("%1. \"%2.\" %3")
                      .arg(getAuthor())
                      .arg(getTitle())
                      .arg(m_journal);
    if (m_volume > 0) {
        citation += QString(" %1").arg(m_volume);
        if (m_issue > 0) {
            citation += QString(".%1").arg(m_issue);
        }
    }
    citation += QString(" (%1)").arg(getPublicationYear());
    if (!m_pageRange.isEmpty()) {
        citation += QString(": %1").arg(m_pageRange);
    }
    if (!m_doi.isEmpty()) {
        citation += QString(". DOI: %1").arg(m_doi);
    }
    return citation;
}
bool Article::isValidDoi(const QString& doi) const {
    if (doi.isEmpty()) return true; 
    QRegularExpression doiRegex("^10\\.\\d+\\/\\S+$");
    return doiRegex.match(doi).hasMatch();
}
void Article::validateArticleData() const {
    if (m_journal.trimmed().isEmpty()) {
        throw ResourceException("Journal name cannot be empty");
    }
    if (m_volume < 0) {
        throw ResourceException("Volume number cannot be negative");
    }
    if (m_issue < 0) {
        throw ResourceException("Issue number cannot be negative");
    }
    if (!m_doi.isEmpty() && !isValidDoi(m_doi)) {
        throw ResourceException("Invalid DOI format");
    }
}
