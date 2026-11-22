#ifndef INVERTEDINDEX_H
#define INVERTEDINDEX_H

#include "Document.h"
#include "HashTable.h"
#include "Posting.h"
#include "TermPositions.h"
#include <atomic>
#include <cstddef>
#include <string>
#include <vector>

class InvertedIndex
{
public:
    void addDocument(DocumentId documentId, TermPositions termPositions);
    std::size_t getDocumentsCount() const;
    std::vector<Posting> getPostings(const std::string& term) const;
    std::vector<DocumentId> getDocumentIds(const std::string& term) const;

private:
    HashTable index_;
    std::atomic<std::size_t> documentsCount_{0};
};

#endif
