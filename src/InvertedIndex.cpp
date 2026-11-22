#include "InvertedIndex.h"
#include <utility>

void InvertedIndex::addDocument(DocumentId documentId, TermPositions termPositions)
{
    for (auto& [term, positions] : termPositions)
    {
        index_.addPosting(term, Posting{documentId, std::move(positions)});
    }
    ++documentsCount_;
}

std::vector<Posting> InvertedIndex::getPostings(const std::string& term) const
{
    return index_.getPostings(term);
}

std::vector<DocumentId> InvertedIndex::getDocumentIds(const std::string& term) const
{
    return index_.getDocumentIds(term);
}

std::size_t InvertedIndex::getDocumentsCount() const
{
    return documentsCount_.load();
}
